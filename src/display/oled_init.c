/*
 * split54tp: OLED の初期設定を、できるまでやり直す (★ 2026-12-30 ユーザー決定、keyboard-project/docs/rev7-修正計画.md 手順 597)
 *
 *   ・きっかけ (手順 593〜596): 左の電源を切ってすぐ入れ直したら、起動のときに OLED の初期設定が失敗した。Zephyr の
 *     ドライバ (ssd1306.c) は初期設定を起動のときに 1 回しか送らず、失敗すると ZMK は画面を作らない。そのあと ZMK が
 *     「点ける」コマンドだけを送ったので、OLED に残っていた中身が乱れて見え、電源を入れ直すまで直らなかった。
 *   ・ここでの直し方:
 *       ① 起動のとき: OLED のノードに zephyr,deferred-init を付けて (左右の .overlay)、Zephyr に任せずここから初期設定する。
 *          失敗したら BOOT_GAP_MS おきに、BOOT_MAX_MS までやり直す。1 回でできれば、前と同じ時刻・同じ中身 (待ちは無い)。
 *       ② それでもだめなとき: 「使える」ことにして LVGL と ZMK に画面を作らせておき (書き込みは失敗するだけ)、
 *          表示の列で LATE_GAP_MS おきに LATE_MAX 回まで裏でやり直す。できたら画面全体を書き直す。
 *   ・分かっていないこと: なぜ失敗したか。OLED が I2C に返事をしない状態のままなら、やり直しても直らない
 *     (そのときは電源を切って 10 秒待つ。手順 565)。
 *   ・やり直したときだけ、記録 (O) を本体に残す (src/pointing/tplog.c。読み出しは keyboard-project/docs/tplog_read.py)。
 *   ⚠ .overlay の zephyr,deferred-init とこのファイルは組。片方だけにすると OLED が点かない (下の BUILD_ASSERT)。
 *
 *   https://github.com/zmkfirmware/zephyr/blob/v4.1.0%2Bzmk-fixes/drivers/display/ssd1306.c
 *   https://github.com/zmkfirmware/zephyr/blob/v4.1.0%2Bzmk-fixes/kernel/init.c (z_impl_device_init)
 *   https://github.com/zmkfirmware/zmk/blob/641514a97db345f499dd50b0360e594270f008fe/app/src/display/main.c
 */

#include <errno.h>
#include <stdbool.h>
#include <stdint.h>

#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/display.h>
#include <zephyr/init.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/util.h>

#include <zmk/activity.h>
#include <zmk/display.h>
#if IS_ENABLED(CONFIG_USB_DEVICE_STACK)
#include <zmk/usb.h>
#endif

#include <split54tp/lpps_raw.h>
#include <split54tp/oled_init.h>
#include <split54tp/tplog.h>

LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);

#define OLED_NODE DT_CHOSEN(zephyr_display)
BUILD_ASSERT(DT_PROP(OLED_NODE, zephyr_deferred_init),
             "OLED node needs zephyr,deferred-init (src/display/oled_init.c initializes it)");

/* SPLIT54TP_OLED_INIT_CORE_BEGIN (Mac でこの部分だけを試すときの目印) */
#define BOOT_GAP_MS 20    /* 起動のとき: 失敗してから次まで */
#define BOOT_MAX_MS 300   /* 起動のとき: ここまで (これより長く、キーの始まりを遅らせない) */
#define LATE_GAP_MS 1000  /* 裏: 失敗してから次まで */
#define LATE_MAX 60       /* 裏: ここまで (約 1 分) */
#define LATE_QUIET_MS 500 /* 裏: TP を最後に押していた値を読んでから、これだけたつまで待つ (手順 508 と同じ理由) */
#define LATE_WAIT_MS 100  /* 裏: TP を待つときの見直しの間隔 */

static const struct device *const oled = DEVICE_DT_GET(OLED_NODE);

static bool late_todo;       /* 裏でやり直す。起動が済んだあとは、表示の列だけが触る */
static uint32_t first_ms;    /* 最初に試した時刻 */
static uint32_t tries;       /* 試した回数 (起動のときの分も) */
static uint32_t late_tries;  /* そのうち裏で試した回数 */

/* 1 回試す。0 = できた、ほかはエラー番号 (正) */
static int try_init(void) {
    /* device_init は失敗のしるし (init_res) を入れるだけで、できたときに消さない → 先に消しておく */
    oled->state->init_res = 0;
    tries++;

    const int ret = device_init(oled);

    return ret < 0 ? -ret : ret;
}

static int oled_init_boot(void) {
    int err;

    first_ms = k_uptime_get_32();
    for (;;) {
        err = try_init();
        if (err == 0 || k_uptime_get_32() - first_ms >= BOOT_MAX_MS) {
            break;
        }
        k_msleep(BOOT_GAP_MS);
    }
    if (err == EIO) {
        /* OLED に届かなかった。「使える」ことにして画面を作らせ、裏でやり直す */
        oled->state->init_res = 0;
        late_todo = true;
    }
    split54tp_tplog_oled_init(tries, k_uptime_get_32() - first_ms, err, false);
    return 0; /* 失敗しても起動は続ける (キーは使える) */
}

/* 前 (Zephyr に任せていたとき) と同じ段階・同じ順番 */
SYS_INIT(oled_init_boot, POST_KERNEL, CONFIG_DISPLAY_INIT_PRIORITY);

static void late_cb(struct k_work *work);
static K_WORK_DELAYABLE_DEFINE(late_work, late_cb);

static void late_cb(struct k_work *work) {
    ARG_UNUSED(work);
    if (!late_todo) {
        return;
    }
#if IS_ENABLED(CONFIG_SPLIT54TP_LPPS)
    if (split54tp_lpps_since_active_ms() < LATE_QUIET_MS) {
        k_work_reschedule_for_queue(zmk_display_work_q(), &late_work, K_MSEC(LATE_WAIT_MS));
        return;
    }
#endif
    late_tries++;

    const int err = try_init();

    oled->state->init_res = 0; /* だめでも「使える」扱いのまま (上の ②) */
    if (err != 0 && late_tries < LATE_MAX) {
        k_work_reschedule_for_queue(zmk_display_work_q(), &late_work, K_MSEC(LATE_GAP_MS));
        return;
    }
    late_todo = false;
    split54tp_tplog_oled_init(tries, k_uptime_get_32() - first_ms, err, true);
    if (err != 0) {
        LOG_ERR("OLED: init still fails after %u tries (err %d)", (unsigned int)tries, err);
        return;
    }

    /* 初期設定の最後に点く。使っていない間 (ZMK が消している) なら消しておく。USB の給電中は点けたまま (oled_usb_awake.c) */
    bool keep_on = zmk_activity_get_state() == ZMK_ACTIVITY_ACTIVE;
#if IS_ENABLED(CONFIG_USB_DEVICE_STACK)
    keep_on = keep_on || zmk_usb_is_powered();
#endif
    if (!keep_on) {
        display_blanking_on(oled);
    }
    split54tp_status_redraw_all();
}

void split54tp_oled_init_late_start(void) {
    if (late_todo) {
        k_work_reschedule_for_queue(zmk_display_work_q(), &late_work, K_MSEC(LATE_GAP_MS));
    }
}
/* SPLIT54TP_OLED_INIT_CORE_END */

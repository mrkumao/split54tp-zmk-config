/*
 * split54tp: TP 復旧のキー (試し、2026-11-11)
 *
 *   ・背景: 電源を入れたまま置いておくと TP が止まることがある (多いのは右)。
 *     マイコンだけを再起動しても戻らず、LPPS の電源を切ると戻った (keyboard-project/docs/rev7-修正計画.md 手順 161〜163)。
 *     LPPS 本体のソースは公開されておらず、止まる理由も、電源を切らずに戻す方法も分からない。
 *   ・このキーは、押した側の LPPS に、ドライバ (zmk-driver-lpps 7a4a67c の src/lpps.c の lpps_motion_work_handler) が
 *     MOTION のたびにするのと同じ読み取りを送る: i2c_read_dt で 3 バイト → バスを閉じるために 1 バイト。
 *     止まったときに押して、TP が戻るか・LPPS が I2C に答えるかを見るためのもの。
 *   ・結果 (前後の MOTION の線の状態と、2 回の読み取りの結果) はイベント split54tp_tp_fix_done で知らせ、
 *     押した側の OLED の TP の行に 10 秒出す (src/display/status_screen.c)。ログにも出す。
 *   ・読み取りは system work queue で行う。ドライバの motion_work も同じ queue (k_work_submit) なので、
 *     ドライバの読み取りと同時には走らない。左では behavior が BT の受信のスレッドで呼ばれるので、そこでは I2C を使わない。
 *     ★ 2026-12-02 (手順 337) 読み取りは LPPS 専用の列 (split54tp_lpps_work_q()、src/pointing/lpps_wq.c) で行う。
 *     ドライバの作業・2 秒の読み直しも同じ列なので、今までどおり同時には走らない。LPPS が SCL を押さえて待たされても、
 *     system work queue (キーの読み取り) は止まらない。結果のイベントは、前と同じく system work queue から出す (tp_fix_report_work)。
 *   ・locality は BEHAVIOR_LOCALITY_EVENT_SOURCE (押した側で動く。&tpcalib と同じ)。
 *     ⚠ ペリフェラルで動かす behavior のノード名は 8 文字以内 (ZMK_SPLIT_RUN_BEHAVIOR_DEV_LEN = 9)。キーマップでは "tpfix"。
 *   ・2026-11-11 止まった右でこのキーを押したら戻った (FIX H>H 0 -5)。同じ読み取りを自動で行う仕組みを
 *     src/pointing/lpps_rescue.c に作り、読み取りの中身はそちら (split54tp_lpps_reread) に移した。このキーは確かめる用に残す。
 *   https://github.com/sekigon-gonnoc/zmk-driver-lpps
 */

#define DT_DRV_COMPAT zmk_behavior_tp_fix

#include <zephyr/device.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <drivers/behavior.h>

#include <zmk/behavior.h>
#include <split54tp/lpps_rescue.h>
#include <split54tp/lpps_wq.h> /* ★ 2026-12-02 (手順 337) */
#include <split54tp/stuck_watch.h> /* ★ 2026-12-31 (手順 609) */
#include <split54tp/tp_fix.h>
#include <split54tp/tplog.h> /* ★ 2026-12-13 (手順 440) TP の記録 (n なら何もしない) */

LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);

ZMK_EVENT_IMPL(split54tp_tp_fix_done);

#if DT_HAS_COMPAT_STATUS_OKAY(DT_DRV_COMPAT) && DT_HAS_COMPAT_STATUS_OKAY(lpps)

/*
 * ★ 2026-12-02 (手順 337) 結果のイベントは system work queue から出す (前と同じスレッド。表示の受け口などが前と同じ所で動く)。
 *   読み直し (LPPS の列) で作った結果をここに置き、tp_fix_report_work で渡す。続けて押されたら新しい方で上書きする。
 */
static struct split54tp_tp_fix_done fix_result;
static struct k_spinlock fix_result_lock;

static void tp_fix_report_cb(struct k_work *work) {
    k_spinlock_key_t key = k_spin_lock(&fix_result_lock);
    struct split54tp_tp_fix_done ev = fix_result;

    k_spin_unlock(&fix_result_lock, key);
    raise_split54tp_tp_fix_done(ev);
}

K_WORK_DEFINE(tp_fix_report_work, tp_fix_report_cb);

/* ドライバの motion_work と同じ列で読む (★ 2026-12-02 手順 337: system work queue → LPPS 専用の列) */
static void tp_fix_work_cb(struct k_work *work) {
    struct split54tp_lpps_reread_result rr;
    uint32_t zero, move, max_value, keys, sensors, inputs, stuck, low;
    struct split54tp_lpps_watch_counts wc;

    /* 数は読む前に取る (この読み取りで出る通知は、次に押したときの数に入る) */
    split54tp_lpps_take_counts(&zero, &move, &max_value);
    split54tp_activity_take_counts(&keys, &sensors, &inputs);
    split54tp_lpps_take_stuck_counts(&stuck, &low); /* ★ 2026-11-18 R / A (手順 232) */
    split54tp_lpps_take_watch_counts(&wc); /* ★ 2026-11-27 L / H / E (手順 293)、診断の数 (手順 296) */
    split54tp_lpps_reread(&rr, true);
    split54tp_tplog_fix(&rr); /* ★ 2026-12-13 (手順 440) TP の記録: 押した前後を本体に残し、すぐ保存する */

    LOG_INF("TP fix: motion %d -> %d, read %d, close %d, events zero %u move %u max %u",
            rr.motion_before, rr.motion_after, rr.read_ret, rr.close_ret, (unsigned int)zero,
            (unsigned int)move, (unsigned int)max_value);

    const struct split54tp_tp_fix_done ev = {
        .motion_before = rr.motion_before,
        .motion_after = rr.motion_after,
        .read_ret = rr.read_ret,
        .close_ret = rr.close_ret,
        .zero_events = zero,
        .move_events = move,
        .max_value = max_value,
        .key_events = keys,
        .sensor_events = sensors,
        .input_events = inputs,
        .stuck_reads = stuck,
        .keepalive_low = low,
        .watch = wc,
    };
    k_spinlock_key_t key = k_spin_lock(&fix_result_lock);

    fix_result = ev;
    k_spin_unlock(&fix_result_lock, key);
    k_work_submit(&tp_fix_report_work); /* ★ 2026-12-02 (手順 337) イベントは system work queue から */
}

K_WORK_DEFINE(tp_fix_work, tp_fix_work_cb);

static int on_tp_fix_pressed(struct zmk_behavior_binding *binding,
                             struct zmk_behavior_binding_event event) {
    k_work_submit_to_queue(split54tp_lpps_work_q(), &tp_fix_work); /* ★ 2026-12-02 (手順 337) */
    /* ★ 2026-12-31 (手順 609) 列・PC への送信・接続先の様子も残す (右だけ。TP の読み取りの列が止まっていても残るように、ここから呼ぶ) */
    split54tp_stuck_snapshot();
    return ZMK_BEHAVIOR_OPAQUE;
}

static int on_tp_fix_released(struct zmk_behavior_binding *binding,
                              struct zmk_behavior_binding_event event) {
    return ZMK_BEHAVIOR_OPAQUE;
}

static const struct behavior_driver_api behavior_tp_fix_driver_api = {
    .binding_pressed = on_tp_fix_pressed,
    .binding_released = on_tp_fix_released,
    .locality = BEHAVIOR_LOCALITY_EVENT_SOURCE,
#if IS_ENABLED(CONFIG_ZMK_BEHAVIOR_METADATA)
    .get_parameter_metadata = zmk_behavior_get_empty_param_metadata,
#endif // IS_ENABLED(CONFIG_ZMK_BEHAVIOR_METADATA)
};

BEHAVIOR_DT_INST_DEFINE(0, NULL, NULL, NULL, NULL, POST_KERNEL,
                        CONFIG_KERNEL_INIT_PRIORITY_DEFAULT, &behavior_tp_fix_driver_api);

#endif /* DT_HAS_COMPAT_STATUS_OKAY(DT_DRV_COMPAT) && DT_HAS_COMPAT_STATUS_OKAY(lpps) */

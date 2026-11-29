/*
 * split54tp: USB の給電中は OLED を消さない (★ 2026-11-29 ユーザー決定、keyboard-project/docs/rev7-修正計画.md 手順 306)
 *
 *   ・ねらい: 持ち運び用の函に入れて充電している間も、窓から電池の % (⚡93% / ⚡FULL) が見えるように。
 *   ・ZMK (641514a) は「使っていない」(CONFIG_ZMK_IDLE_TIMEOUT、既定 30 秒) になると画面を消し、
 *     表示の定期処理 (LVGL を回すタイマ) も止める (app/src/display/main.c の blank_display_cb。
 *     CONFIG_ZMK_DISPLAY_BLANK_ON_IDLE)。使い始める (ACTIVE) と ZMK が点けてタイマを動かし直す。
 *   ・ここでは、USB の給電中に「使っていない」になったときだけ、ZMK が消したあとで点け直し、
 *     ZMK の代わりに LVGL を回す (表示専用のスレッド = ZMK・status_screen.c と同じスレッド)。
 *       使っていない + USB が来た   → 点けて回す
 *       使っていない + USB が抜けた → 消して止める (ZMK が消したときと同じにする)
 *       使い始めた                  → ZMK が点けて回すので、こちらは止めるだけ
 *       深い眠り (SLEEP、USB が無いときだけ ZMK が入る) → すぐ消す (眠ったあとも OLED が点いたままにならないように)
 *   ・USB が無いときは、今までと同じ (電池の使い方は変わらない)。
 *   ・左右とも入る (CMakeLists.txt: CONFIG_ZMK_DISPLAY・CONFIG_ZMK_DISPLAY_BLANK_ON_IDLE・CONFIG_USB_DEVICE_STACK)。
 *     USB の給電かどうかは ZMK 標準の電池の表示と同じ zmk_usb_is_powered()。
 *   https://github.com/zmkfirmware/zmk/blob/641514a97db345f499dd50b0360e594270f008fe/app/src/display/main.c
 *   https://github.com/zmkfirmware/zmk/blob/641514a97db345f499dd50b0360e594270f008fe/app/src/activity.c
 */

#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/display.h>
#include <lvgl.h>

#include <zmk/display.h>
#include <zmk/activity.h>
#include <zmk/usb.h>
#include <zmk/event_manager.h>
#include <zmk/events/activity_state_changed.h>
#include <zmk/events/usb_conn_state_changed.h>

/* ZMK が画面を消す処理 (同じスレッドに先に積まれる) のあとに点け直すための待ち */
#define AWAKE_DELAY_MS 5
/* 念のためもう一度確かめる (ZMK の消す処理が遅れて積まれたときに、点け直し損ねないように) */
#define AWAKE_CONFIRM_MS 200

static const struct device *const oled = DEVICE_DT_GET(DT_CHOSEN(zephyr_display));

/* true = こちらが点けて LVGL を回している。表示専用のスレッドだけが触る */
static bool awake;

static void tick_cb(struct k_work *work);
K_WORK_DELAYABLE_DEFINE(tick_work, tick_cb);

/* ZMK の display_tick_cb と同じ (止まっている ZMK のタイマの代わり) */
static void tick_cb(struct k_work *work) {
    ARG_UNUSED(work);
    if (!awake) {
        return;
    }
    lv_task_handler();
    k_work_reschedule_for_queue(zmk_display_work_q(), &tick_work, K_MSEC(CONFIG_ZMK_DISPLAY_TICK_PERIOD_MS));
}

/* 今どうあるべきかを見て合わせる (何度呼んでも同じ結果になる) */
static void eval_cb(struct k_work *work) {
    ARG_UNUSED(work);
    if (!zmk_display_is_initialized() || !device_is_ready(oled)) {
        return;
    }
    bool idle = zmk_activity_get_state() != ZMK_ACTIVITY_ACTIVE;
    bool want = idle && zmk_usb_is_powered();

    if (want) {
        display_blanking_off(oled); /* 点いていても送る (1 バイトのコマンド) */
        if (!awake) {
            awake = true;
            k_work_reschedule_for_queue(zmk_display_work_q(), &tick_work, K_NO_WAIT);
        }
    } else if (awake) {
        awake = false;
        k_work_cancel_delayable(&tick_work);
        if (idle) {
            display_blanking_on(oled); /* USB が抜けた: ZMK が消したときと同じにする */
        }
        /* 使い始めたとき (ACTIVE) は ZMK が点けてタイマを動かしているので、消さない */
    }
}

K_WORK_DELAYABLE_DEFINE(eval_work, eval_cb);
K_WORK_DELAYABLE_DEFINE(confirm_work, eval_cb);

static int oled_usb_awake_listener(const zmk_event_t *eh) {
    const struct zmk_activity_state_changed *aev = as_zmk_activity_state_changed(eh);
    if (aev != NULL) {
        if (aev->state == ZMK_ACTIVITY_SLEEP) {
            /* このあとすぐ ZMK が電源を切る (sys_poweroff)。表示のスレッドは動く間がないので、ここで消す */
            if (zmk_display_is_initialized() && device_is_ready(oled)) {
                display_blanking_on(oled);
            }
            return ZMK_EV_EVENT_BUBBLE;
        }
        /* ZMK の表示の処理 (消す / 点ける) が先に動くよう、少し待つ */
        k_work_reschedule_for_queue(zmk_display_work_q(), &eval_work, K_MSEC(AWAKE_DELAY_MS));
        k_work_reschedule_for_queue(zmk_display_work_q(), &confirm_work, K_MSEC(AWAKE_CONFIRM_MS));
        return ZMK_EV_EVENT_BUBBLE;
    }
    if (as_zmk_usb_conn_state_changed(eh) != NULL) {
        /* USB の給電が来た / 抜けた (ZMK の表示は USB を見ていないので、待たずに合わせる) */
        k_work_reschedule_for_queue(zmk_display_work_q(), &eval_work, K_NO_WAIT);
    }
    return ZMK_EV_EVENT_BUBBLE;
}

ZMK_LISTENER(split54tp_oled_usb_awake, oled_usb_awake_listener);
ZMK_SUBSCRIPTION(split54tp_oled_usb_awake, zmk_activity_state_changed);
ZMK_SUBSCRIPTION(split54tp_oled_usb_awake, zmk_usb_conn_state_changed);

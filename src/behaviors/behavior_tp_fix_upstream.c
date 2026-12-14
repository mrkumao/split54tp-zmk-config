/*
 * split54tp: TP 復旧のキー (&tpfix) — 上流のドライバ用 = 何もしない (2026-12-14)
 *
 * ★ 2026-12-14 (keyboard-project/docs/rev7-修正計画.md 手順 457、作者の構成) 上流のドライバ (zmk-driver-lpps 7a4a67c、
 *   CONFIG_LPPS=y) に戻した間の受け口。LPPS の作者 (sekigon さん) の答え: LPPS は MOTION が Low の間だけ I2C の相手として動くので、
 *   High のときには (復旧のためでも) 読まない (https://github.com/sekigon-gonnoc/zmk-driver-lpps/issues/2 )。
 *   → TP 復旧の読み直しはしない。キーマップを変えずに済むように、同じ compatible の「何もしない」behavior を置く。
 *   取り込んだドライバ用の本物は src/behaviors/behavior_tp_fix.c (CONFIG_SPLIT54TP_TP_FIX)。どちらか一方だけがビルドに入る
 *   (こちらは CONFIG_SPLIT54TP_TP_KEYS_UPSTREAM)。
 *   locality は本物と同じ (押した側で動く)。ペリフェラルで動かす behavior のノード名は 8 文字以内 (キーマップは "tpfix")。
 */

#define DT_DRV_COMPAT zmk_behavior_tp_fix

#include <zephyr/device.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <drivers/behavior.h>

#include <zmk/behavior.h>

LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);

#if DT_HAS_COMPAT_STATUS_OKAY(DT_DRV_COMPAT)

static int on_tp_fix_pressed(struct zmk_behavior_binding *binding,
                             struct zmk_behavior_binding_event event) {
    ARG_UNUSED(binding);
    ARG_UNUSED(event);
    LOG_INF("TP fix: not used with the upstream LPPS driver (no read while MOTION is high)");
    return ZMK_BEHAVIOR_OPAQUE;
}

static int on_tp_fix_released(struct zmk_behavior_binding *binding,
                              struct zmk_behavior_binding_event event) {
    ARG_UNUSED(binding);
    ARG_UNUSED(event);
    return ZMK_BEHAVIOR_OPAQUE;
}

static const struct behavior_driver_api behavior_tp_fix_upstream_driver_api = {
    .binding_pressed = on_tp_fix_pressed,
    .binding_released = on_tp_fix_released,
    .locality = BEHAVIOR_LOCALITY_EVENT_SOURCE,
#if IS_ENABLED(CONFIG_ZMK_BEHAVIOR_METADATA)
    .get_parameter_metadata = zmk_behavior_get_empty_param_metadata,
#endif // IS_ENABLED(CONFIG_ZMK_BEHAVIOR_METADATA)
};

BEHAVIOR_DT_INST_DEFINE(0, NULL, NULL, NULL, NULL, POST_KERNEL,
                        CONFIG_KERNEL_INIT_PRIORITY_DEFAULT, &behavior_tp_fix_upstream_driver_api);

#endif /* DT_HAS_COMPAT_STATUS_OKAY(DT_DRV_COMPAT) */

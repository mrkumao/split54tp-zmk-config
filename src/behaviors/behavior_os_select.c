/*
 * split54tp: OS を選ぶ behavior (&os_sel MAC など)。2026-12-01
 *
 *   すぐその OS のレイヤーにして、今の接続先 (USB で使っていれば USB、そうでなければ選んでいる BT の番号) の OS として覚える。
 *   中身は src/os_layers.c の split54tp_os_select_layer()。キーマップを持つセントラル (右) でだけコンパイルする (CMakeLists.txt)。
 *   キーマップでは L2 / L3 + Ctrl + 1〜5 (os_1〜os_5 の mod-morph) から使う。keyboard-project/docs/rev7-修正計画.md 手順 324
 *
 *   書き方は ZMK の &to (app/src/behaviors/behavior_to_layer.c) と同じ (引数 = レイヤーの番号)。
 */

#define DT_DRV_COMPAT zmk_behavior_split54tp_os_select

#include <zephyr/device.h>
#include <zephyr/logging/log.h>
#include <drivers/behavior.h>

#include <zmk/behavior.h>

#include <split54tp/os_layers.h>

LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);

#if DT_HAS_COMPAT_STATUS_OKAY(DT_DRV_COMPAT)

#if IS_ENABLED(CONFIG_ZMK_BEHAVIOR_METADATA)

static const struct behavior_parameter_value_metadata os_select_values[] = {
    {
        .display_name = "Layer",
        .type = BEHAVIOR_PARAMETER_VALUE_TYPE_LAYER_ID,
    },
};

static const struct behavior_parameter_metadata_set os_select_set = {
    .param1_values = os_select_values,
    .param1_values_len = ARRAY_SIZE(os_select_values),
};

static const struct behavior_parameter_metadata os_select_metadata = {
    .sets_len = 1,
    .sets = &os_select_set,
};

#endif // IS_ENABLED(CONFIG_ZMK_BEHAVIOR_METADATA)

static int on_os_select_pressed(struct zmk_behavior_binding *binding,
                                struct zmk_behavior_binding_event event) {
    const int err = split54tp_os_select_layer((uint8_t)binding->param1);
    if (err) {
        LOG_ERR("os_sel: %d is not an OS layer (%d)", (int)binding->param1, err);
    }
    return ZMK_BEHAVIOR_OPAQUE;
}

static int on_os_select_released(struct zmk_behavior_binding *binding,
                                 struct zmk_behavior_binding_event event) {
    return ZMK_BEHAVIOR_OPAQUE;
}

static const struct behavior_driver_api behavior_os_select_driver_api = {
    .binding_pressed = on_os_select_pressed,
    .binding_released = on_os_select_released,
#if IS_ENABLED(CONFIG_ZMK_BEHAVIOR_METADATA)
    .parameter_metadata = &os_select_metadata,
#endif // IS_ENABLED(CONFIG_ZMK_BEHAVIOR_METADATA)
};

BEHAVIOR_DT_INST_DEFINE(0, NULL, NULL, NULL, NULL, POST_KERNEL, CONFIG_KERNEL_INIT_PRIORITY_DEFAULT,
                        &behavior_os_select_driver_api);

#endif /* DT_HAS_COMPAT_STATUS_OKAY(DT_DRV_COMPAT) */

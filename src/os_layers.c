/*
 * split54tp: 接続先 (BT の番号 / USB) ごとに OS のレイヤーを覚えて合わせる
 *
 * ★ 2026-12-01 BT の番号と OS を別々に選べるようにした (ユーザー指定。keyboard-project/docs/rev7-修正計画.md 手順 324)。
 *   ユーザー: 「任意の機種とペアリングして、プロファイル (Win / Mac / iOS / Android / Linux 用) を選べるように」
 *     例: BT3 = iPad (iOS)、BT4 = iPhone (iOS)。Linux (Ubuntu・Kali・Parrot) は Mac / Windows の上の VM で、
 *     キーボードは Mac / Windows につないだまま使う → BT の番号はそのままで OS だけ切り替える。
 *   決めたこと (ユーザー確認済み):
 *     ・BT を選ぶ = L1 + Ctrl + 1〜5 (今までどおり)。選ぶと、その番号で覚えている OS になる。
 *     ・OS を選ぶ = L2 (L3) + Ctrl + 1〜5 (1 Mac / 2 Win / 3 iOS / 4 Android / 5 Linux。キーマップの os_1〜os_5 → &os_sel)。
 *       すぐその OS にして、今の接続先の OS として覚える (電源を切っても残る)。
 *     ・USB も BT とは別に 1 つ覚える。まだ選んでいなければ、今までどおり USB に切り替えても OS は変えない。
 *     ・BT の番号 1〜5 の最初の OS は今までと同じ (BT1 Mac / BT2 Win / BT3 iOS / BT4 Android / BT5 Linux)。
 *     ・ペアリングのキー (設定レイヤーの数字) は OS を決めない (その番号で覚えている OS のまま)。
 *     ・BT の数は 5 のまま (増やすなら CONFIG_BT_MAX_PAIRED。ZMK の app/include/zmk/ble.h の ZMK_BLE_PROFILE_COUNT)。
 *
 *   キーマップの os_layers ノード (compatible "zmk,split54tp-os-layers") の profile-layers が「OS のレイヤーの並び」。
 *     並びの位置 = OS の番号 (0 = Mac … 4 = Linux)。BT の番号 i (0 から) の最初の OS = i 番目。
 *     覚えるのは OS の番号なので、キーマップにレイヤーを足してレイヤーの番号が変わっても、覚えた内容はずれない。
 *     並びの順番を変えると、覚えた内容と OLED の名前 (status_screen.c の OS_SHORT_NAMES) がずれるので、変えないこと。
 *
 *   保存: Zephyr の settings に "split54tp_os/slots" で保存する (ZMK が "ble/active_profile" を保存するのと同じ仕組み)。
 *     OS を選んでから OS_SAVE_DELAY_MS あとに書く (続けて押しても書き込みは 1 回)。それより早く電源を切ると残らない。
 *     中身: [0] = 形式 (1)、[1] = BT の番号の数 n、[2〜] = BT の番号ごとの OS の番号 n 個、最後 = USB の OS の番号。
 *     OS_UNSET (0xFF) = 決めていない (OS を変えない)。
 *
 *   合わせるとき (前と同じ): ほかの OS のレイヤーだけを外して、その OS のレイヤーを有効にする
 *     (&to と違い、L1〜L3・設定レイヤーなどは触らない)。もう有効なら何もしない。
 *   合わせるきっかけ:
 *     ・zmk_ble_active_profile_changed (BT の番号を選んだ・その相手とつながった・切れた) — USB で使っているときは何もしない
 *     ・zmk_endpoint_changed (★ 2026-12-01 追加。USB と BT の切り替え、使っている BT の番号が変わった)
 *
 * ★ 2026-11-15 最初の版: BT1〜5 と OS を 1 対 1 で合わせた (手順 222)。
 *   なぜ要るか: ZMK はレイヤーの状態を保存しないので、電源を入れた直後は Base だけになる。
 *
 *   ZMK 641514a: app/include/zmk/keymap.h (zmk_keymap_layer_activate / deactivate / active)、
 *   app/include/zmk/endpoints.h (zmk_endpoint_get_selected)、app/include/zmk/ble.h (ZMK_BLE_PROFILE_COUNT・
 *   zmk_ble_active_profile_index)、app/src/endpoints.c (zmk_endpoint_changed)、app/src/ble.c (settings の使い方)
 */

#define DT_DRV_COMPAT zmk_split54tp_os_layers

#include <errno.h>
#include <string.h>

#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/settings/settings.h>

#include <zmk/ble.h>
#include <zmk/endpoints.h>
#include <zmk/event_manager.h>
#include <zmk/events/ble_active_profile_changed.h>
#include <zmk/events/endpoint_changed.h>
#include <zmk/keymap.h>

#include <split54tp/os_layers.h>

LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);

#if DT_HAS_COMPAT_STATUS_OKAY(DT_DRV_COMPAT)

/* OS のレイヤーの並び (位置 = OS の番号) */
static const uint8_t os_layers[] = DT_INST_PROP(0, profile_layers);
#define OS_COUNT ARRAY_SIZE(os_layers)

#define BLE_SLOTS ZMK_BLE_PROFILE_COUNT
#define SLOT_USB BLE_SLOTS
#define SLOT_COUNT (BLE_SLOTS + 1)
#define OS_UNSET 0xFF

#define OS_SAVE_DELAY_MS 5000
#define OS_SETTINGS_FORMAT 1
#define OS_SETTINGS_MAX_BLE 16 /* 読み込むときの BT の番号の数の上限 (BT を増やしても読めるように余裕を持たせた) */

/* 接続先ごとの OS の番号 (OS_UNSET = 決めていない) */
static uint8_t slots[SLOT_COUNT];
static bool slots_ready;

static void ensure_defaults(void) {
    if (slots_ready) {
        return;
    }
    for (size_t i = 0; i < BLE_SLOTS; i++) {
        slots[i] = (i < OS_COUNT) ? (uint8_t)i : OS_UNSET;
    }
    slots[SLOT_USB] = OS_UNSET;
    slots_ready = true;
}

static bool os_valid(uint8_t os) { return os < OS_COUNT; }

static int os_of_layer(uint8_t layer) {
    for (size_t i = 0; i < OS_COUNT; i++) {
        if (os_layers[i] == layer) {
            return (int)i;
        }
    }
    return -1;
}

/* その OS のレイヤーにする (ほかの OS のレイヤーだけ外す)。決めていなければ何もしない */
static void apply_os(uint8_t os) {
    if (!os_valid(os)) {
        return;
    }
    const zmk_keymap_layer_id_t target = os_layers[os];
    if (zmk_keymap_layer_active(target)) {
        return;
    }
    for (size_t i = 0; i < OS_COUNT; i++) {
        if (os_layers[i] != target && zmk_keymap_layer_active(os_layers[i])) {
            zmk_keymap_layer_deactivate(os_layers[i], false);
        }
    }
    zmk_keymap_layer_activate(target, false);
    LOG_INF("os_layers: OS %u -> layer %u", (unsigned int)os, (unsigned int)target);
}

/* 今の接続先: USB で使っていれば USB、そうでなければ選んでいる BT の番号。分からなければ SLOT_COUNT */
static size_t current_slot(void) {
    if (zmk_endpoint_get_selected().transport == ZMK_TRANSPORT_USB) {
        return SLOT_USB;
    }
    const int profile = zmk_ble_active_profile_index();
    return (profile >= 0 && profile < BLE_SLOTS) ? (size_t)profile : SLOT_COUNT;
}

/* ---------------------------------------------------------------- 保存 */

#if IS_ENABLED(CONFIG_SETTINGS)

static void os_save_work_cb(struct k_work *work) {
    uint8_t buf[2 + BLE_SLOTS + 1];
    buf[0] = OS_SETTINGS_FORMAT;
    buf[1] = BLE_SLOTS;
    memcpy(&buf[2], slots, BLE_SLOTS);
    buf[2 + BLE_SLOTS] = slots[SLOT_USB];
    const int err = settings_save_one("split54tp_os/slots", buf, sizeof(buf));
    if (err) {
        LOG_ERR("os_layers: save failed (%d)", err);
    }
}

/* status_screen.c の fix_clear_work と同じ書き方 (static を付けない) */
K_WORK_DELAYABLE_DEFINE(split54tp_os_save_work, os_save_work_cb);

static void schedule_save(void) {
    k_work_reschedule(&split54tp_os_save_work, K_MSEC(OS_SAVE_DELAY_MS));
}

static int os_settings_set(const char *name, size_t len, settings_read_cb read_cb, void *cb_arg) {
    const char *next;
    if (!settings_name_steq(name, "slots", &next) || next != NULL) {
        return -ENOENT;
    }

    uint8_t buf[2 + OS_SETTINGS_MAX_BLE + 1];
    if (len < 3 || len > sizeof(buf)) {
        LOG_WRN("os_layers: saved data has unexpected size %u", (unsigned int)len);
        return -EINVAL;
    }
    const ssize_t got = read_cb(cb_arg, buf, len);
    if (got < 0 || (size_t)got != len) {
        return (got < 0) ? (int)got : -EINVAL;
    }
    const size_t stored_ble = buf[1];
    if (buf[0] != OS_SETTINGS_FORMAT || len != 2 + stored_ble + 1) {
        LOG_WRN("os_layers: saved data has unknown format");
        return -EINVAL;
    }

    ensure_defaults();
    for (size_t i = 0; i < stored_ble && i < BLE_SLOTS; i++) {
        if (os_valid(buf[2 + i]) || buf[2 + i] == OS_UNSET) {
            slots[i] = buf[2 + i];
        }
    }
    const uint8_t usb = buf[2 + stored_ble];
    if (os_valid(usb) || usb == OS_UNSET) {
        slots[SLOT_USB] = usb;
    }
    return 0;
}

SETTINGS_STATIC_HANDLER_DEFINE(split54tp_os, "split54tp_os", NULL, os_settings_set, NULL, NULL);

#else
static void schedule_save(void) {}
#endif /* IS_ENABLED(CONFIG_SETTINGS) */

/* ---------------------------------------------------------------- 外から呼ぶ */

int split54tp_os_select_layer(uint8_t layer) {
    ensure_defaults();
    const int os = os_of_layer(layer);
    if (os < 0) {
        LOG_ERR("os_layers: layer %u is not an OS layer", (unsigned int)layer);
        return -EINVAL;
    }

    apply_os((uint8_t)os);

    const size_t slot = current_slot();
    if (slot < SLOT_COUNT && slots[slot] != (uint8_t)os) {
        slots[slot] = (uint8_t)os;
        schedule_save();
        LOG_INF("os_layers: slot %u (%s) remembers OS %u", (unsigned int)slot,
                slot == SLOT_USB ? "USB" : "BT", (unsigned int)os);
    }
    return 0;
}

int split54tp_os_current(void) {
    for (size_t i = 0; i < OS_COUNT; i++) {
        if (zmk_keymap_layer_active(os_layers[i])) {
            return (int)i;
        }
    }
    return -1;
}

/* ---------------------------------------------------------------- 知らせを受ける */

static int os_layers_listener(const zmk_event_t *eh) {
    ensure_defaults();

    const struct zmk_ble_active_profile_changed *pev = as_zmk_ble_active_profile_changed(eh);
    if (pev != NULL) {
        /* USB で使っているときは何もしない。preferred (USB / BT の設定) ではなく、今使っている出力で見る:
         * ZMK の preferred の初期値は USB で、BT だけで使っていても USB のままのことがある (app/src/endpoints.c)。
         * つながった直後は selected がまだ NONE のことがあるが、USB でなければ合わせる */
        if (zmk_endpoint_get_selected().transport != ZMK_TRANSPORT_USB && pev->index < BLE_SLOTS) {
            apply_os(slots[pev->index]);
        }
        return ZMK_EV_EVENT_BUBBLE;
    }

    const struct zmk_endpoint_changed *eev = as_zmk_endpoint_changed(eh);
    if (eev != NULL) {
        switch (eev->endpoint.transport) {
        case ZMK_TRANSPORT_USB:
            apply_os(slots[SLOT_USB]);
            break;
        case ZMK_TRANSPORT_BLE: {
            /* ZMK 641514a の endpoints_types.h では profile_index は int */
            const int profile = eev->endpoint.ble.profile_index;
            if (profile >= 0 && profile < BLE_SLOTS) {
                apply_os(slots[profile]);
            }
            break;
        }
        default:
            break;
        }
    }
    return ZMK_EV_EVENT_BUBBLE;
}

ZMK_LISTENER(split54tp_os_layers, os_layers_listener);
ZMK_SUBSCRIPTION(split54tp_os_layers, zmk_ble_active_profile_changed);
ZMK_SUBSCRIPTION(split54tp_os_layers, zmk_endpoint_changed);

#endif

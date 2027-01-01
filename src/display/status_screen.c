/*
 * split54tp: OLED の自作の画面 (2026-11-08 右 / 2026-11-09 左にも)
 *
 *   128 x 64 の配置 (y は上から):
 *     y  0〜   1 行目 (Montserrat 12)  左 = BT の番号と接続 / 中 = CAPS (点灯中だけ白抜き) / 右 = 電池 %
 *     y 13〜41 大きく (Montserrat 26)  接続先の名前 (Mac / Win / iOS / Andr / Linux / USB。2026-11-15)。右に今のレイヤー名
 *                                       ★ 2026-12-01 今の OS の名前 (Mac / Win / iOS / Andr / Linux)。1 行目の USB のときは「USB ✓」
 *     y 44〜54 修飾キー 4 つ (UNSCII 8) Sft / Ctl / Alt / Win (Mac・iOS のレイヤーのときは Opt / Cmd)。押している間だけ白抜き
 *     y 55〜63 TP の感度 (UNSCII 8)     左・右の % と、スクロールの速さの段 (★ 2026-11-11 「L100% R100% S5」)
 *
 *   ・右 (セントラル) は自分で状態を集めて画面に出し、同じ内容を左へ送る。
 *     送り方: ZMK の「左で behavior を動かす」仕組み (zmk_split_central_invoke_behavior) で、
 *     左の受け口 "oledsync" (src/behaviors/behavior_oled_sync.c) に 2 つの数を渡す (include/split54tp/status_sync.h)。
 *     変わったときに送るほか、BT がつながったとき (左がつながり直したときを含む) に 3 回送り直す。
 *   ・左 (ペリフェラル) は右から届いた内容を出す。電池 % は左自身のもの。右とつながっていないときは「R ✕」と「----」。
 *     USB の給電中 (⚡) は左右とも出す。条件は ZMK 標準の電池の表示 (widgets/battery_status.c) と同じ
 *     CONFIG_USB_DEVICE_STACK (★ 2026-11-09 修正: 最初は CONFIG_ZMK_USB (右だけ) にしていて、左で ⚡ が出なかった)。
 *   ・(2026-11-15〜11-30) 接続先の名前は BT のプロファイル番号から決めていた (1 = Mac、2 = Win、3 = iOS、4 = Android、5 = Linux)。
 *   ★ 2026-12-01 大きい文字は「今有効な OS のレイヤー」の名前にした (BT の番号と OS を別々に選べるようにしたため。
 *     keyboard-project/docs/rev7-修正計画.md 手順 324)。右が src/os_layers.c の split54tp_os_current() で OS の番号を調べ、
 *     左へも送る (OLEDSYNC_OP_STATE の param2 の bit 28〜30)。名前は OS_SHORT_NAMES (並びはキーマップの os_layers の
 *     profile-layers と同じ: Mac / Win / iOS / Andr / Linux)。USB のときも OS の名前を出す (USB は 1 行目の USB の印で分かる)。
 *     どの OS のレイヤーも有効でない (電源を入れて相手とつながる前など) ときは、前と同じく「USB」/「BTn」。
 *     ⚠ 左右で送り方が変わったので、左右とも書き込む (片方だけだと左の大きい文字が出ないか古い形になる)。
 *   ・Opt / Cmd にするかは「Mac」「iOS」という名前のレイヤーが有効かで決める (キーマップの display-name)。
 *   ・Caps Lock はパソコンから届くランプの状態 (右の CONFIG_ZMK_HID_INDICATORS)。選んでいる接続先の分を出す。
 *   ・修飾キーは左右どちらでも同じ枠が光る。
 *   ・I2C は LPPS と同じ線なので、表示が変わったときだけ書き直す (ふつうの文字のキーでは書かない)。
 *
 *   ★ 2026-11-09 右: 左とつながっていないとき、大きい文字の右上 (レイヤー名の上、y 12) に「L ✕」を出す。
 *     右が BT の central 側になっている接続 = 左との接続 (パソコンとの接続では右は peripheral 側) を数えて判断する。
 *     1 行目は「BT5 ⚙ L✕」(約 57) と電池「⚡100%」(約 38) の間が 33 しかなく CAPS (36) と重なるので、ここに置いた。
 *     レイヤー名は y 24 → 26 に下げた。
 *
 *   ★ 2026-11-09 右端の太い白い縦線を直した: TP の行の文字 (UNSCII 8) は高さが 9 ドットで、y 56 に置くと画面の下を
 *     1 ドットはみ出し、画面がスクロールできる扱いになって白黒テーマのスクロールバー (白い太線) が出ていた。
 *     TP の行を y 55 に上げ、画面のスクロールとスクロールバーを止めた。
 *
 *   ★ 2026-11-11 TP 復旧のキー (src/behaviors/behavior_tp_fix.c、設定レイヤーの F / J) を押すと、押した側の
 *     TP の行に結果を 10 秒出す: 「前>後 ok Z数 M数」または「前>後 読み取り バスを閉じる Z数 M数」(エラー番号)。
 *     前 / 後 = 読み取りの前後の MOTION の線 (L = Low = LPPS が「読んで」と言っている / H = High / ? = 読めない)。
 *     Z / M = 前に押してから今までの LPPS の入力の通知の数 (Z = 値が 0、M = 動き。★ 2026-11-11 (2 回目) 追加。最初は先頭に "FIX " があった)。
 *     1 行 16 文字 (UNSCII 8 で 128 ドット) を超えないように切る。この表示は左へは送らない (押した側だけ)。
 *
 *   ★ 2026-11-21 右の画面の「BT2 ✓ / Win」が、Mac (BT1) につなぎ直したあとも残った (keyboard-project/docs/rev7-修正計画.md 手順 244)。
 *     右の中の状態は BT1 / Mac だった (右から送った内容で左は「BT1 ✓ Mac」、右のレイヤー名と Opt / Cmd は Mac に変わっていた。
 *     キーを打つたびに状態は集め直すので、状態が古いまま残ったのではない)。
 *     この画面は変わった所だけを書くので、その所の書き込みが OLED に届かなかったら、その所がまた変わるまで直らない
 *     (届かなかった理由は不明。I2C は LPPS と同じ線。ログが無いので確かめていない)。
 *     → 左右とも、FULL_REDRAW_MS ごとに全部の項目を出し直し、画面全体を書き直す (届かなかった分は 1 分以内に直る)。
 *       画面が消えている間 (BLANK_ON_IDLE) は LVGL が書かないので、I2C は使わない (点いたときにまとめて書く)。
 *
 *   ★ 2026-11-26 充電の状態 (keyboard-project/docs/rev7-修正計画.md 手順 292、案 1)。左右とも自分の XIAO の分。
 *     電池の % は電圧だけから出す (ZMK: 4.193V 以上で 100%) ので、満充電でも 90% 台に出る。そこで USB の給電中は
 *     充電 IC (BQ25101) の CHG (P0.17、split54tp.dtsi の zephyr,user の chg-gpios) を CHG_POLL_MS ごとに読み、
 *       充電中 (CHG が Low)              → 今までどおり「⚡93%」
 *       終わった (CHG が続けて切れている) → % が CHG_FULL_MIN_PERCENT 以上なら「⚡FULL」、低ければ「⚡STOP」
 *         (STOP = 10 時間の打ち切りなどで止まった見込み。USB を挿し直すと充電し直す)
 *     USB が来てすぐ (CHG_SETTLE_MS) と、終わったかを確かめている間 (CHG_DONE_READS 回) は「⚡%」のまま。
 *     USB が無いときは読まない (電池を使わない)。パソコンへ送る電池の % (BAS) は今までどおり。
 *     ⚠ スイッチ OFF で USB を挿すと (電池がつながっていない) BQ25101 が電池を探して出力を切り替えるので、
 *       FULL / STOP は当てにならない (前の「⚡%」も同じ)。
 *     文字の幅 (Montserrat 12、詰めを除く): 「⚡100%」38.1・「⚡FULL」38.9・「⚡STOP」40.8 ドット。
 *     右寄せで左端は 87 以上 → 真ん中の CAPS (46〜82) とは重ならない。
 *
 *   ★ 2026-12-13 試し B (keyboard-project/docs/rev7-修正計画.md 手順 434)。CONFIG_SPLIT54TP_RIGHT_OLED_QUIET = y なら、
 *     右 (セントラル) の OLED は起動のときに「TEST B」「QUIET」を 1 回書いたあと、TP 復旧・TP 校正の結果 (下の 2 行) が
 *     変わったときだけ書く (下の OLED_QUIET)。修飾キー・電池・レイヤーなどは出さず、1 分ごとの全部の書き直しもしない。
 *     状態を集めて左へ送るのは今までどおり (左の OLED は変わらない)。消灯・点灯の命令は ZMK (display/main.c) が送る。
 *     ねらい: LPPS と同じ I2C の線の OLED の通信が、TP の止まりの引き金かを切り分ける (LPPS の作者の答え、
 *     https://github.com/sekigon-gonnoc/zmk-driver-lpps/issues/2 )。
 *
 *   ★ 2026-12-15 (keyboard-project/docs/rev7-修正計画.md 手順 488) TP を使っている間は OLED に書かない (下の OLED_TP_HOLD)。
 *     OLED と LPPS は同じ I2C の線。右の TP の記録 (手順 486) で、OLED に書いた直後 (28ms・118ms) に始まった動きで、
 *     TP の読み取りが 0.46 秒・0.11 秒空いた (止まった)。クリック (L1・L2 の &dragclk) やレイヤーの切り替えで表示が変わると、
 *     ちょうど TP を動かしている所に OLED の書き込みが重なる (ユーザー: Edge のポップアップ・NetSuite・Power Automate でよく止まる)。
 *     そこで、この側の LPPS をドライバが最後に読んでから CONFIG_SPLIT54TP_OLED_TP_HOLD_MS たつまで、描き直し (render_work) と
 *     1 分ごとの全部の書き直し (full_redraw_work) を待たせる。最長 CONFIG_SPLIT54TP_OLED_TP_HOLD_MAX_MS まで待ったら書く
 *     (TP に指を置いたままでも、表示がいつまでも古いままにならないように)。待たせたときは TP の記録に D を残す。左右とも
 *     (左は左の LPPS を見る)。画面の消灯・点灯の命令 (ZMK の display/main.c) は対象外。0 で止める (前と同じ)。
 *
 *   ★ 2026-12-27 (keyboard-project/docs/rev7-修正計画.md 手順 573) レイヤーが変わってから CONFIG_SPLIT54TP_OLED_LAYER_HOLD_MS たつまで
 *     OLED に書かない (下の OLED_LAYER_HOLD。今は右だけ 500。0 で前と同じ)。
 *     手順 512・572: L2 を押したとき TP の読み取りが 0.1 秒空いていると、すぐ OLED に「L2」を書く。そこへ TP の押し始めが重なると、
 *     LPPS が合図を出さなくなることがある (推定。12/17 の 18 秒・3.7 秒、12/27 の 14.4 秒)。
 *     ・TP を使っているときは、最後に押していた (引く量を超えた) 値を読んでからも同じ時間たつまで待つ。L2 を押したままのスクロールの
 *       合間 (0.2〜0.6 秒) に書くと、次の押し始めと重なるため。そのあとは上の OLED_TP_HOLD のとおり (読み取りが 0.1 秒空いたら書く)。
 *     ・待っている間に元のレイヤーに戻ったら (短く押して離した、スクロールを終えて離したなど)、何も書かない。
 *     ・左へ送るのは待たせない (左の OLED は今までどおり)。
 *
 *   作り方は ZMK 標準の画面 (app/src/display/status_screen.c と widgets/) と同じ:
 *   ZMK のイベントで状態を集め、表示の作業は表示専用のスレッド (zmk_display_work_q) で行う。
 *   https://github.com/zmkfirmware/zmk/tree/main/app/src/display
 */

#include <string.h>
#include <stdio.h>

#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/sys/util.h>
#include <zephyr/sys/atomic.h>
#include <lvgl.h>

#include <zephyr/logging/log.h>
LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);

#include <dt-bindings/zmk/hid_usage.h>
#include <dt-bindings/zmk/hid_usage_pages.h>
#include <dt-bindings/zmk/modifiers.h>

#include <zmk/display.h>
#include <zmk/display/status_screen.h>
#include <zmk/event_manager.h>
#include <zmk/endpoints_types.h>

#include <split54tp/oled_init.h> /* ★ 2026-12-30 (手順 597) */
#include <split54tp/status_sync.h>

/* 右 (セントラル) か、左 (ペリフェラル) か */
#define STATUS_CENTRAL (!IS_ENABLED(CONFIG_ZMK_SPLIT) || IS_ENABLED(CONFIG_ZMK_SPLIT_ROLE_CENTRAL))
#define STATUS_PERIPHERAL (IS_ENABLED(CONFIG_ZMK_SPLIT) && !IS_ENABLED(CONFIG_ZMK_SPLIT_ROLE_CENTRAL))
/* 右が左へ送る */
#define STATUS_SENDS_TO_PERIPHERAL (IS_ENABLED(CONFIG_ZMK_SPLIT) && IS_ENABLED(CONFIG_ZMK_SPLIT_ROLE_CENTRAL))

#if STATUS_CENTRAL
#include <zmk/endpoints.h>
#include <zmk/keymap.h>
#include <zmk/hid.h>
#include <zmk/events/endpoint_changed.h>
#include <zmk/events/layer_state_changed.h>
#include <zmk/events/keycode_state_changed.h>
#if IS_ENABLED(CONFIG_ZMK_BLE)
#include <zmk/ble.h>
#include <zmk/events/ble_active_profile_changed.h>
#endif
#if IS_ENABLED(CONFIG_ZMK_HID_INDICATORS)
#include <zmk/hid_indicators.h>
#include <zmk/events/hid_indicators_changed.h>
#endif
#endif /* STATUS_CENTRAL */

#if STATUS_SENDS_TO_PERIPHERAL
#include <zephyr/bluetooth/conn.h>
#include <zmk/behavior.h>
#include <zmk/split/central.h>
#endif

#if STATUS_PERIPHERAL
#include <zmk/split/bluetooth/peripheral.h>
#include <zmk/events/split_peripheral_status_changed.h>
#endif

#if IS_ENABLED(CONFIG_USB_DEVICE_STACK)
#include <zmk/usb.h>
#include <zmk/events/usb_conn_state_changed.h>
#endif

#if IS_ENABLED(CONFIG_ZMK_BATTERY_REPORTING)
#include <zmk/battery.h>
#include <zmk/events/battery_state_changed.h>
#endif

/* TP の感度 (src/pointing/input_processor_tp_speed.c、右だけ)。split54tp.dtsi の tp_speed_l / tp_speed_r */
#define TP_SPEED_SHOWN                                                                             \
    (STATUS_CENTRAL && IS_ENABLED(CONFIG_SPLIT54TP_TP_SPEED) &&                                    \
     DT_NODE_HAS_STATUS(DT_NODELABEL(tp_speed_l), okay) &&                                         \
     DT_NODE_HAS_STATUS(DT_NODELABEL(tp_speed_r), okay))

#if TP_SPEED_SHOWN
#include <split54tp/tp_speed.h>
static const struct device *const tp_dev_l = DEVICE_DT_GET(DT_NODELABEL(tp_speed_l));
static const struct device *const tp_dev_r = DEVICE_DT_GET(DT_NODELABEL(tp_speed_r));
#if DT_NODE_HAS_STATUS(DT_NODELABEL(tp_scroll_speed), okay)
#define SCROLL_SPEED_SHOWN 1
/* ★ 2026-11-11 スクロールの速さ (split54tp.dtsi の tp_scroll_speed)。段の番号を TP の行に出す */
static const struct device *const tp_dev_s = DEVICE_DT_GET(DT_NODELABEL(tp_scroll_speed));
#endif
#if DT_NODE_HAS_STATUS(DT_NODELABEL(enc_scroll_speed), okay)
#define WHEEL_SPEED_SHOWN 1
/* ★ 2026-11-15 ホイール (エンコーダ) のスクロールの速さ (split54tp.dtsi の enc_scroll_speed)。段の番号を TP の行に W で出す */
static const struct device *const tp_dev_w = DEVICE_DT_GET(DT_NODELABEL(enc_scroll_speed));
#endif
#endif

/* TP 復旧のキー (2026-11-11)。押した側で動き、結果をイベントで知らせる */
#if IS_ENABLED(CONFIG_SPLIT54TP_TP_FIX)
#include <split54tp/tp_fix.h>
#endif
/* ★ 2026-11-27 (手順 296) TP の診断に、OLED へ書いた時刻を知らせる (src/pointing/lpps_rescue.c) */
#if IS_ENABLED(CONFIG_SPLIT54TP_LPPS_RESCUE)
#include <split54tp/lpps_rescue.h>
#define NOTE_DISPLAY_WRITE() split54tp_display_note_write()
#else
#define NOTE_DISPLAY_WRITE() do { } while (0)
#endif
/* ★ 2026-11-11 (5 回目) TP 校正のキーの結果 (src/behaviors/behavior_tp_calib_local.c)。TP 復旧と同じ場所 (fix_text) に出す */
#define TP_CALIB_SHOWN (IS_ENABLED(CONFIG_SPLIT54TP_TP_CALIB_LOCAL) && IS_ENABLED(CONFIG_SPLIT54TP_TP_FIX))
#if TP_CALIB_SHOWN
#include <split54tp/tp_calib.h>
#endif
#define TP_LINE_CHARS 16      /* TP の行に出せる文字数 (UNSCII 8 は 1 文字 8 ドット × 16 = 128) */
#define TP_FIX_SHOW_MS 10000 /* TP 復旧の結果を出しておく時間 (★ 2026-12-09 から TP 校正の結果だけ。TP 復旧は下の 2 ページ) */
/* ★ 2026-12-09 (手順 388) TP 復旧の結果は 2 ページにし、それぞれこの時間ずつ出す (1 ページ目 → 2 ページ目 → 消す)。
 *   ユーザー: 「写真撮るタイミングが大変なのでもう少し長くしてください。15秒15秒ぐらいで」 */
#define TP_FIX_PAGE_MS 15000
/* ★ 2026-12-09 (手順 396、診断の版 3) 案 A (止まっている間も読み続ける、src/pointing/lpps.c の「変えた所 16」) が入っている版か。
 *   入っていれば 2 ページ目の 2 行目に u・c・s・m・f を、入っていなければ (案 L 以降) 読み直しの内訳 p・r を出す */
#if IS_ENABLED(CONFIG_SPLIT54TP_LPPS_WATCH_HIGH_REREAD) && defined(CONFIG_SPLIT54TP_LPPS_STALL_POLL_MS) && \
    (CONFIG_SPLIT54TP_LPPS_STALL_POLL_MS > 0)
#define TP_SHOW_POLL 1
#else
#define TP_SHOW_POLL 0
#endif
/* ★ 2026-12-01 (手順 327) 見回りはあるが、H で読み直さない版 (config/split54tp.conf) → TP 復旧の表示の X を「X-」にする */
#if defined(CONFIG_SPLIT54TP_LPPS_WATCH_MS) && !IS_ENABLED(CONFIG_SPLIT54TP_LPPS_WATCH_HIGH_REREAD)
#define TP_X_NO_REREAD 1
#else
#define TP_X_NO_REREAD 0
#endif
/* ★ 2026-12-13 (手順 434、試し B) 右 (セントラル) の OLED を描き直さない版 (上の「★ 2026-12-13 試し B」)。左では 0 */
#define OLED_QUIET (STATUS_CENTRAL && IS_ENABLED(CONFIG_SPLIT54TP_RIGHT_OLED_QUIET))
/* ★ 2026-12-15 (手順 488) TP を使っている間は OLED に書かない (上の「★ 2026-12-15」)。Kconfig の SPLIT54TP_OLED_TP_HOLD_MS */
#if defined(CONFIG_SPLIT54TP_OLED_TP_HOLD_MS) && (CONFIG_SPLIT54TP_OLED_TP_HOLD_MS > 0)
#define OLED_TP_HOLD 1
#include <split54tp/lpps_raw.h>
#include <split54tp/tplog.h>
#else
#define OLED_TP_HOLD 0
#endif
/* ★ 2026-12-27 (手順 573) レイヤーが変わってから少しの間は OLED に書かない (上の「★ 2026-12-27」)。待つ仕組みは OLED_TP_HOLD と同じものを使う */
#if OLED_TP_HOLD && !OLED_QUIET && defined(CONFIG_SPLIT54TP_OLED_LAYER_HOLD_MS)
#if CONFIG_SPLIT54TP_OLED_LAYER_HOLD_MS > 0
#define OLED_LAYER_HOLD 1
#endif
#endif
#ifndef OLED_LAYER_HOLD
#define OLED_LAYER_HOLD 0
#endif

/* ★ 2026-12-01 OS の番号 (0 から) → 大きく出す名前 (前は BT のプロファイル番号 → 名前の PROFILE_NAMES。手順 324)。
 *   並びはキーマップの os_layers の profile-layers (MAC WIN IOS ANDROID LINUX) = src/os_layers.c の OS の番号と同じにする */
/* ★ 2026-11-15 BT5 を使い、iPad → iOS、予備 → Android、BT5 = Linux。"Android" は大きい文字で幅が足りない見込み (字の幅からの見積もりで約 95 ドット。
 *   右のレイヤー名と重なる。実機では未確認) ので "Andr" */
static const char *const OS_SHORT_NAMES[] = {"Mac", "Win", "iOS", "Pxmx", "Linux"};   /* ★ 2027-01-01 Andr → Pxmx (Proxmox 用) */

#if STATUS_CENTRAL && IS_ENABLED(CONFIG_SPLIT54TP_OS_LAYERS)
#include <split54tp/os_layers.h>
#define OS_SHOWN 1
#endif

#if STATUS_CENTRAL
/* Opt / Cmd の表記にするレイヤーの名前 (キーマップの display-name) */
static const char *const MAC_LAYER_NAMES[] = {"Mac", "iOS"};   /* ★ 2026-11-15 iPad → iOS (キーマップの ios_layer の display-name) */
#endif

/* Caps Lock のランプのビット (HID の LED のページ: ビット 0 = Num Lock、ビット 1 = Caps Lock) */
#define CAPS_LOCK_BIT BIT(HID_USAGE_LED_CAPS_LOCK - 1)

/* ★ 2026-11-26 充電の状態 (上の「★ 2026-11-26」)。chg-gpios が無ければ今までどおり「⚡%」だけ */
#define CHG_NODE DT_PATH(zephyr_user)
#define CHG_SHOWN (IS_ENABLED(CONFIG_USB_DEVICE_STACK) && DT_NODE_HAS_PROP(CHG_NODE, chg_gpios))

enum chg_status {
    CHG_UNKNOWN = 0, /* USB が来ていない / 来てすぐ / 確かめている途中 / 読めない → 「⚡%」 */
    CHG_CHARGING,    /* CHG が Low = 充電中 → 「⚡%」 */
    CHG_DONE,        /* CHG が続けて切れている = 充電が終わった (または打ち切られた) */
};

/*
 * 充電が終わったときに「FULL」と出す % の下限。これより低ければ「STOP」。
 * 満充電で 91〜93% と出ていた (2026-11-05、rev7-修正計画.md 手順 122) ので、80% (ZMK の式で約 4.05V) とした。
 * 測る側の誤差は ADC ±3% と分圧抵抗 1% (最悪で約 ±0.18V) なので、XIAO を替えたら満充電の % を見て合わせ直す。
 */
#define CHG_FULL_MIN_PERCENT 80

/* ---------------------------------------------------------------- 状態 */

struct status_state {
    /* 右で集める (左は右から受け取る) */
    uint8_t transport;        /* enum zmk_transport。つながっていなければ、つなごうとしている出力先 */
    bool transport_connected; /* 出力先がつながっている */
    uint8_t profile;          /* BT のプロファイル番号 (0 から) */
    bool ble_connected;
    bool ble_bonded; /* 登録済み (false = ペアリング待ち) */
    uint8_t mods;    /* MOD_LCTL など */
    bool caps;
    bool mac_style;
    uint16_t tp_l; /* 0 = 不明 */
    uint16_t tp_r;
    uint8_t scroll; /* スクロールの速さの段 + 1 (1〜10。0 = 不明)。2026-11-11 */
    uint8_t wheel;  /* ホイールの速さの段 + 1 (1〜9。0 = 不明)。2026-11-15 */
    uint8_t os;     /* 今有効な OS の番号 + 1 (1〜7。0 = 不明 = どの OS のレイヤーも有効でない)。★ 2026-12-01 */
    char layer_name[OLEDSYNC_LAYER_NAME_LEN + 1];
    /* 自分の */
    uint8_t battery;
    bool usb_powered;
    uint8_t charge; /* enum chg_status (★ 2026-11-26)。USB が無ければ CHG_UNKNOWN */
    /* 左だけ */
    bool link_connected; /* 右とつながっている */
    bool remote_valid;   /* 右から内容が届いている */
    /* 自分の: TP 復旧のキーの結果 (出している間だけ fix_active) */
    bool fix_active;
    char fix_text[TP_LINE_CHARS + 1];
    char fix_text2[TP_LINE_CHARS + 1]; /* 2 行目 (修飾キーの段): K / S / I の数 */
};

/* 右から左へ送る項目が同じか */
static bool shared_equal(const struct status_state *a, const struct status_state *b) {
    return a->transport == b->transport && a->transport_connected == b->transport_connected &&
           a->profile == b->profile && a->ble_connected == b->ble_connected &&
           a->ble_bonded == b->ble_bonded && a->mods == b->mods && a->caps == b->caps &&
           a->mac_style == b->mac_style && a->tp_l == b->tp_l && a->tp_r == b->tp_r &&
           a->scroll == b->scroll && a->wheel == b->wheel && a->os == b->os;
}

static bool state_equal(const struct status_state *a, const struct status_state *b) {
    return shared_equal(a, b) && strcmp(a->layer_name, b->layer_name) == 0 &&
           a->battery == b->battery && a->usb_powered == b->usb_powered &&
           a->charge == b->charge &&
           a->link_connected == b->link_connected && a->remote_valid == b->remote_valid &&
           a->fix_active == b->fix_active && strcmp(a->fix_text, b->fix_text) == 0 &&
           strcmp(a->fix_text2, b->fix_text2) == 0;
}

#if STATUS_PERIPHERAL
/* 左: 右から届いた内容 */
K_MUTEX_DEFINE(remote_mutex);
static struct status_state remote;
static bool remote_valid;
#endif

#if STATUS_SENDS_TO_PERIPHERAL
/* 右: 左とつながっている数 (右が BT の central 側になっている接続の数) */
static atomic_t left_links;
#endif

static void status_refresh(const zmk_event_t *eh);

/* ---------------------------------------------------------------- 充電の状態 (★ 2026-11-26) */

#if CHG_SHOWN
#include <zephyr/drivers/gpio.h>

#define CHG_SETTLE_MS 3000 /* USB が来て (抜けて) から最初に読むまで。BQ25101 が充電を始めるのを待つ */
#define CHG_POLL_MS 5000   /* USB の給電中に読む間隔 (USB が無いときは読まない = 電池を使わない) */
#define CHG_DONE_READS 2   /* 続けてこの回数「切れている」を読んだら「終わった」とする */

static const struct gpio_dt_spec chg_gpio = GPIO_DT_SPEC_GET(CHG_NODE, chg_gpios);
static atomic_t chg_status;  /* enum chg_status。gather_state が読む */
static atomic_t chg_restart; /* 1 = USB が変わった → 数え直す */
/* 下の 2 つは chg_poll_work (表示専用のスレッド) だけが触る */
static bool chg_ready;
static uint8_t chg_off_reads;

static void chg_poll_cb(struct k_work *work);
K_WORK_DELAYABLE_DEFINE(chg_poll_work, chg_poll_cb);

static void chg_poll_cb(struct k_work *work) {
    if (atomic_cas(&chg_restart, 1, 0)) {
        chg_off_reads = 0;
    }

    atomic_val_t next = CHG_UNKNOWN;
    if (chg_ready && zmk_usb_is_powered()) {
        int v = gpio_pin_get_dt(&chg_gpio); /* 1 = 充電中 (Low)、0 = 切れている、負 = 読めない */
        if (v > 0) {
            chg_off_reads = 0;
            next = CHG_CHARGING;
        } else if (v == 0) {
            if (chg_off_reads < CHG_DONE_READS) {
                chg_off_reads++;
            }
            /* 確かめ終わるまでは前の状態のまま (充電中 → すぐには FULL にしない) */
            next = (chg_off_reads >= CHG_DONE_READS) ? CHG_DONE : atomic_get(&chg_status);
        } else {
            chg_off_reads = 0;
        }
        k_work_reschedule_for_queue(zmk_display_work_q(), &chg_poll_work, K_MSEC(CHG_POLL_MS));
    } else {
        chg_off_reads = 0; /* USB が無い → 読むのをやめる (次は USB が来たときのイベントから) */
    }

    if (atomic_set(&chg_status, next) != next) {
        status_refresh(NULL);
    }
}

/*
 * USB の状態が変わった (イベントの処理の中で呼ばれる)。
 * 給電が来た / 抜けたときだけ数え直す (パソコンのスリープなどで USB の状態だけが変わったときは、そのまま)
 */
static atomic_t chg_last_powered;

static void chg_usb_changed(void) {
    atomic_val_t powered = zmk_usb_is_powered() ? 1 : 0;
    if (atomic_set(&chg_last_powered, powered) == powered) {
        return;
    }
    atomic_set(&chg_status, CHG_UNKNOWN);
    atomic_set(&chg_restart, 1);
    if (zmk_display_is_initialized()) {
        k_work_reschedule_for_queue(zmk_display_work_q(), &chg_poll_work, K_MSEC(CHG_SETTLE_MS));
    }
}

/* 表示の初期化のとき (表示専用のスレッド) に 1 回。プルアップ付きの入力にする (split54tp.dtsi の chg-gpios の flags) */
static void chg_init(void) {
    if (!gpio_is_ready_dt(&chg_gpio)) {
        LOG_WRN("CHG gpio is not ready");
        return;
    }
    int err = gpio_pin_configure_dt(&chg_gpio, GPIO_INPUT);
    if (err != 0) {
        LOG_WRN("CHG gpio configure failed: %d", err);
        return;
    }
    chg_ready = true;
    k_work_reschedule_for_queue(zmk_display_work_q(), &chg_poll_work, K_MSEC(CHG_SETTLE_MS));
}
#endif /* CHG_SHOWN */

/* TP 復旧のキーの結果 (押した側の画面にだけ、TP_FIX_SHOW_MS の間出す) */
K_MUTEX_DEFINE(fix_mutex);
static bool fix_active;
static char fix_text[TP_LINE_CHARS + 1];
static char fix_text2[TP_LINE_CHARS + 1];

#if IS_ENABLED(CONFIG_SPLIT54TP_TP_FIX)
/* ★ 2026-12-09 (手順 388) TP 復旧の 2 ページ目 (TP_FIX_PAGE_MS たったら fix_text / fix_text2 に移す。fix_mutex で守る) */
static bool fix_page2_pending;
static char fix_page2_text[TP_LINE_CHARS + 1];
static char fix_page2_text2[TP_LINE_CHARS + 1];

static void fix_clear_work_cb(struct k_work *work) {
    k_mutex_lock(&fix_mutex, K_FOREVER);
    fix_active = false;
    fix_page2_pending = false; /* ★ 2026-12-09 (手順 388) */
    k_mutex_unlock(&fix_mutex);
    status_refresh(NULL);
}

K_WORK_DELAYABLE_DEFINE(fix_clear_work, fix_clear_work_cb);

/* ★ 2026-12-09 (手順 388) 1 ページ目を TP_FIX_PAGE_MS 出したら、2 ページ目に替える (その間に TP 校正の結果が出ていれば替えない) */
static void fix_page_work_cb(struct k_work *work) {
    k_mutex_lock(&fix_mutex, K_FOREVER);
    if (fix_active && fix_page2_pending) {
        memcpy(fix_text, fix_page2_text, sizeof(fix_text));
        memcpy(fix_text2, fix_page2_text2, sizeof(fix_text2));
    }
    fix_page2_pending = false;
    k_mutex_unlock(&fix_mutex);
    status_refresh(NULL);
}

K_WORK_DELAYABLE_DEFINE(fix_page_work, fix_page_work_cb);

static char motion_char(int8_t level) { return (level < 0) ? '?' : (level ? 'H' : 'L'); }

/*
 * 例: "H>L ok Z12 M0" / "H>H -5 -5 Z3 M0" (16 文字に収める)
 * ★ 2026-11-11 (2 回目) 先頭の "FIX " をやめ、前に押してから今までの入力の通知の数を足した
 *   (Z = 値が 0 の通知、M = 動きの通知。99 で止める)。16 文字に入らなければ M、Z の順に省く。
 * ★ 2026-11-11 (3 回目) ドリフトの確かめに使うので、Z / M は 999 まで出す ("H>H ok Z999 M999" でちょうど 16 文字)。
 * ★ 2026-11-14 Z / M / V は、取り込んだドライバ (src/pointing/lpps.c) から受けた「読み取り」の生の値で数える
 *   (Z = X も Y も 0 の読み取り、M = どちらかが 0 でない読み取り、V = 引く前の最大)。前は X / Y の知らせを別々に数えていた。
 *   入力の知らせ (= ZMK の「操作」) の数は、2 行目の I (activity_count.c) で分かる。
 */
static void fix_store(const struct split54tp_tp_fix_done *f) {
    char text[40];
    const struct split54tp_lpps_watch_counts *w = &f->watch;

    /*
     * ★ 2026-11-30 (手順 323、診断の版 2)。表示は 2 行 (どちらも 16 文字まで)。数は前に TP 復旧を押してからの分
     *   (src/pointing/lpps_rescue.c)。手順 296 の D・T・E・H・L・A は出さない (数えるのは続けている)。
     * 1 行目の例 "H G12 S7r P127 N68":
     *   先頭 = この TP 復旧で読み直す前の MOTION (H / L / ?)。読み直しが失敗したら後ろに ! (前の "H>H ok" の代わり)。
     *   G = 押した時点で、ドライバが最後に読めてから何秒か (- = まだ読めていない)。数秒以上なら、押す直前まで読めていなかった。
     *   S = 止まりの長さ (秒、切り捨て) と終わり方の 1 文字。今止まっていれば その止まりと * 、でなければ閉じた止まりの最長。
     *       終わり方: r = 離していた / p = 押していた / h = 読み直しの直後 / f = 読み取りの失敗 / s = suspend。止まりがなければ S-。
     *   P = その止まりの直前の値 (生の値の大きさ。普段の最大は 61〜64、上限 127)。N = 止まりの数 (入れば)。
     *   16 文字に入らなければ N、P の順に省く。
     */
    char head[4];
    char gstr[8];
    char sstr[8];
    const bool reread_failed = (f->read_ret < 0 || f->close_ret < 0);

    snprintf(head, sizeof(head), "%c%s", motion_char(f->motion_before), reread_failed ? "!" : "");
    if (w->since_read_ms < 0) {
        snprintf(gstr, sizeof(gstr), "-");
    } else {
        snprintf(gstr, sizeof(gstr), "%u", (unsigned int)MIN((uint32_t)w->since_read_ms / 1000U, 999U));
    }
    if (w->show_end == 0) {
        snprintf(sstr, sizeof(sstr), "-");
    } else {
        snprintf(sstr, sizeof(sstr), "%u%c", (unsigned int)MIN(w->show_ms / 1000U, 999U), w->show_end);
    }
    unsigned int pv = MIN(w->show_p, 999U);
    unsigned int n = MIN(w->stalls, 99U);
    if (w->show_end == 0) {
        if (snprintf(text, sizeof(text), "%s G%s S%s N%u", head, gstr, sstr, n) > TP_LINE_CHARS) {
            snprintf(text, sizeof(text), "%s G%s S%s", head, gstr, sstr);
        }
    } else if (snprintf(text, sizeof(text), "%s G%s S%s P%u N%u", head, gstr, sstr, pv, n) > TP_LINE_CHARS &&
               snprintf(text, sizeof(text), "%s G%s S%s P%u", head, gstr, sstr, pv) > TP_LINE_CHARS) {
        snprintf(text, sizeof(text), "%s G%s S%s", head, gstr, sstr);
    }

    /*
     * 2 行目の例 "K5 U4 r3p1h1 X127":
     *   K = 1 秒以上の止まり (閉じたもの) の数 / U = そのうち止まる直前の値 P が 100 以上だった数 /
     *   r・p・h (と、あれば f・s) = K の終わり方の内訳 / X = 見回りの読み直しで読めた値の大きさの最大 (入れば。読み直さない版は「X-」、手順 327)。
     *   16 文字に入らなければ X、U の順に省く。
     * ★ 2026-12-10 (手順 406、診断の版 4) U の場所に Q を出す (U は手順 323 からずっと 0。数えるのは続ける)。例 "K1 Q2/4p r0p1h0 X63":
     *   Q = 動かし始めの止まり (src/pointing/lpps.c の「変えた所 17」) の 見つけた数/長さ (秒、見つけてから) と終わり方。
     *   長さと終わり方は、今続いていればその長さと「*」、でなければ閉じたものの最長。見つけていなければ「Q0」だけ。
     *   終わり方: p = 押していて LPPS が合図を出し直した / r = 離していた / h = 成功した読み直しの直後 / f = 読み取りの失敗 /
     *   s = suspend / n = 読み直しで離している値が読めた (最後まで合図なし) / z = 30 秒たった。
     *   16 文字に入らなければ X、終わり方の内訳 (r・p・h) の順に省く。
     */
    char text2[40];
    char ends[32];
    unsigned int k = MIN(w->long_stalls, 99U);
    /* ★ 2026-12-10 (手順 406) U (w->long_hard) は表示しない。代わりに Q */
    char qstr[16];
    if (w->q_stalls == 0 && w->q_show_end == 0) {
        snprintf(qstr, sizeof(qstr), "0");
    } else {
        snprintf(qstr, sizeof(qstr), "%u/%u%c", (unsigned int)MIN(w->q_stalls, 99U),
                 (unsigned int)MIN(w->q_show_ms / 1000U, 99U), w->q_show_end ? w->q_show_end : '-');
    }
    unsigned int xv = MIN(w->value_max, 999U);
    /* ★ 2026-12-01 (手順 327) 見回りの H の読み直しを止めた版 (CONFIG_SPLIT54TP_LPPS_WATCH_HIGH_REREAD=n) は、
     *   読み直さないので X は無い → 「X-」を出す (書き込んだ版の見分けにも使う) */
    char xstr[8];
    if (TP_X_NO_REREAD) {
        snprintf(xstr, sizeof(xstr), "-");
    } else {
        snprintf(xstr, sizeof(xstr), "%u", xv);
    }
    int len = snprintf(ends, sizeof(ends), "r%up%uh%u", (unsigned int)MIN(w->long_end_r, 99U),
                       (unsigned int)MIN(w->long_end_p, 99U), (unsigned int)MIN(w->long_end_h, 99U));
    if (w->long_end_f > 0 && len > 0 && len < (int)sizeof(ends)) {
        len += snprintf(ends + len, sizeof(ends) - len, "f%u", (unsigned int)MIN(w->long_end_f, 99U));
    }
    if (w->long_end_s > 0 && len > 0 && len < (int)sizeof(ends)) {
        snprintf(ends + len, sizeof(ends) - len, "s%u", (unsigned int)MIN(w->long_end_s, 99U));
    }
    /* ★ 2026-12-10 (手順 406) U → Q。省く順は X → r・p・h */
    if (snprintf(text2, sizeof(text2), "K%u Q%s %s X%s", k, qstr, ends, xstr) > TP_LINE_CHARS &&
        snprintf(text2, sizeof(text2), "K%u Q%s %s", k, qstr, ends) > TP_LINE_CHARS) {
        snprintf(text2, sizeof(text2), "K%u Q%s", k, qstr);
    }

    /*
     * ★ 2026-12-09 (手順 388、診断) 2 ページ目。数は 1 ページ目と同じく、前に TP 復旧を押してからの分。
     * 1 行目の例 "R980 E12 T3": 見回りの H で読み直した回数 R (案 A で続けて読んだ分も入る)・そのうち失敗 E・1 回の最長 T (ms、999 まで)。
     * 2 行目の例 "u700 c650 s3 m0 f1": 止まっている間に読んだ値を 使った u・前と変わった c・押している値が変わらず使わなかった s・
     *   大きすぎて使わなかった m・失敗で続けて読むのをやめた f (src/pointing/lpps.c の lpps_stall_poll_use)。
     *   16 文字に入らなければ、すき間を詰め、それでも入らなければ f を省く。
     * ★ 2026-12-09 (手順 396、診断の版 3) 案 A を止めた版 (TP_SHOW_POLL = 0) では、2 行目を読み直しの内訳にする。例 "p52/9/2 r5":
     *   p = 押している途中 (止まり) の読み直しの 回数/失敗/遅い (1 回 400ms 以上。★ 2026-12-10 手順 400 から 150ms 以上)、
     *   r = 離したあとの読み直しのうち遅い。
     *   離したあとの回数・失敗は、1 行目の R・E から p の分を引けば出る。16 文字に入らなければ、すき間を詰める。
     */
    char p2a[40];
    char p2b[40];

    snprintf(p2a, sizeof(p2a), "R%u E%u T%u", (unsigned int)MIN(w->high, 9999U), (unsigned int)MIN(w->err, 9999U),
             (unsigned int)MIN(w->read_max_ms, 999U));
#if TP_SHOW_POLL
    {
        const unsigned int pu = MIN(w->poll_used, 999U);
        const unsigned int pc = MIN(w->poll_changes, 999U);
        const unsigned int ps = MIN(w->poll_same_cut, 999U);
        const unsigned int pm = MIN(w->poll_max_cut, 99U);
        const unsigned int pf = MIN(w->poll_fail_stop, 99U);

        if (snprintf(p2b, sizeof(p2b), "u%u c%u s%u m%u f%u", pu, pc, ps, pm, pf) > TP_LINE_CHARS &&
            snprintf(p2b, sizeof(p2b), "u%uc%us%um%uf%u", pu, pc, ps, pm, pf) > TP_LINE_CHARS) {
            snprintf(p2b, sizeof(p2b), "u%uc%us%um%u", pu, pc, ps, pm);
        }
    }
#else
    {
        const unsigned int hp = MIN(w->high_pushed, 999U);
        const unsigned int ep = MIN(w->err_pushed, 999U);
        const unsigned int sp = MIN(w->slow_pushed, 99U);
        const unsigned int sr = MIN(w->slow_released, 99U);

        if (snprintf(p2b, sizeof(p2b), "p%u/%u/%u r%u", hp, ep, sp, sr) > TP_LINE_CHARS) {
            snprintf(p2b, sizeof(p2b), "p%u/%u/%ur%u", hp, ep, sp, sr);
        }
    }
#endif

    k_mutex_lock(&fix_mutex, K_FOREVER);
    strncpy(fix_text, text, TP_LINE_CHARS);
    fix_text[TP_LINE_CHARS] = '\0';
    strncpy(fix_text2, text2, TP_LINE_CHARS);
    fix_text2[TP_LINE_CHARS] = '\0';
    /* ★ 2026-12-09 (手順 388) 2 ページ目 (上の行 = 2 行目の段 = fix_text2 の場所に R/E/T、下の行 = fix_text の場所に u/c/s/m/f) */
    strncpy(fix_page2_text2, p2a, TP_LINE_CHARS);
    fix_page2_text2[TP_LINE_CHARS] = '\0';
    strncpy(fix_page2_text, p2b, TP_LINE_CHARS);
    fix_page2_text[TP_LINE_CHARS] = '\0';
    fix_page2_pending = true;
    fix_active = true;
    k_mutex_unlock(&fix_mutex);

    /* ★ 2026-12-09 (手順 388) 1 ページ目 15 秒 → 2 ページ目 15 秒 → 消す (前は 1 ページだけ 10 秒) */
    k_work_reschedule(&fix_page_work, K_MSEC(TP_FIX_PAGE_MS));
    k_work_reschedule(&fix_clear_work, K_MSEC(2 * TP_FIX_PAGE_MS));
}
#endif /* CONFIG_SPLIT54TP_TP_FIX */

#if TP_CALIB_SHOWN
/*
 * ★ 2026-11-11 (5 回目) TP 校正の結果。1 行目 "CAL ok" (校正した) / "CAL skip" (ドリフトが来ないので何もしない) /
 *   "CAL wait!" (頼んだがまだ。次に力がかかると校正されるので、電源を入れ直す) / "CAL err"。
 *   2 行目 "V数 n数" = 待つ間に来た値の最大 (生の値) と、0 でない値の数。
 */
static void calib_store(const struct split54tp_tp_calib_done *c) {
    static const char *const names[] = {"CAL ok", "CAL skip", "CAL wait!", "CAL err"};
    const char *name = (c->result < ARRAY_SIZE(names)) ? names[c->result] : "CAL ?";
    char text2[40];

    snprintf(text2, sizeof(text2), "V%u n%u", (unsigned int)c->peak, (unsigned int)c->count);

    k_mutex_lock(&fix_mutex, K_FOREVER);
    strncpy(fix_text, name, TP_LINE_CHARS);
    fix_text[TP_LINE_CHARS] = '\0';
    strncpy(fix_text2, text2, TP_LINE_CHARS);
    fix_text2[TP_LINE_CHARS] = '\0';
    fix_page2_pending = false; /* ★ 2026-12-09 (手順 388) TP 復旧の 2 ページ目に替えない */
    fix_active = true;
    k_mutex_unlock(&fix_mutex);

    k_work_cancel_delayable(&fix_page_work); /* ★ 2026-12-09 (手順 388) */
    k_work_reschedule(&fix_clear_work, K_MSEC(TP_FIX_SHOW_MS));
}
#endif /* TP_CALIB_SHOWN */

#if STATUS_CENTRAL
static bool mac_layer_active(void) {
    for (zmk_keymap_layer_index_t i = 0; i < ZMK_KEYMAP_LAYERS_LEN; i++) {
        zmk_keymap_layer_id_t id = zmk_keymap_layer_index_to_id(i);
        if (id == ZMK_KEYMAP_LAYER_ID_INVAL || !zmk_keymap_layer_active(id)) {
            continue;
        }
        const char *name = zmk_keymap_layer_name(id);
        if (name == NULL) {
            continue;
        }
        for (size_t n = 0; n < ARRAY_SIZE(MAC_LAYER_NAMES); n++) {
            if (strcmp(name, MAC_LAYER_NAMES[n]) == 0) {
                return true;
            }
        }
    }
    return false;
}

/*
 * ★ 2026-12-17 (keyboard-project/docs/rev7-修正計画.md 手順 513) OLED に出すレイヤー = いちばん上の有効なレイヤー。
 *   ただし、クリックを押している間だけ重なる DRAG レイヤー (キーマップの display-name "Drag"。中身はすべて &trans) は飛ばし、
 *   その下のレイヤー (L1・L2 など) を出す。クリックのたびに OLED に書かないため (手順 512: OLED に書いた直後の TP の止まり)。
 *   ZMK 641514a の zmk_keymap_highest_layer_active と同じく、上 (大きい番号) から探す (番号 = index、有効かと名前は id で聞く)
 */
#define DRAG_LAYER_NAME "Drag"

static zmk_keymap_layer_index_t shown_layer_index(void) {
    const zmk_keymap_layer_index_t top = zmk_keymap_highest_layer_active();

    for (int i = (int)top; i >= 0; i--) {
        const zmk_keymap_layer_id_t id = zmk_keymap_layer_index_to_id((zmk_keymap_layer_index_t)i);

        if (id == ZMK_KEYMAP_LAYER_ID_INVAL || !zmk_keymap_layer_active(id)) {
            continue;
        }
        const char *name = zmk_keymap_layer_name(id);

        if (name != NULL && strcmp(name, DRAG_LAYER_NAME) == 0) {
            continue;
        }
        return (zmk_keymap_layer_index_t)i;
    }
    return top;
}
#endif

/*
 * 今の状態を集める (イベントの処理の中、または表示専用のスレッドで呼ばれる)。
 * 右の修飾キーは、ZMK 本体が HID の状態を直すのと、この画面がイベントを受けるのと、どちらが先か決まっていないので、
 * 今の HID の状態に、受けたイベントの修飾キーの押す / 離すを重ねる (どちらの順でも同じ結果になる)。
 */
static struct status_state gather_state(const zmk_event_t *eh) {
    struct status_state s;
    memset(&s, 0, sizeof(s));

#if STATUS_CENTRAL
    struct zmk_endpoint_instance selected = zmk_endpoint_get_selected();
    s.transport_connected = selected.transport != ZMK_TRANSPORT_NONE;
    s.transport = (uint8_t)(s.transport_connected ? selected.transport
                                                  : zmk_endpoint_get_preferred_transport());

#if IS_ENABLED(CONFIG_ZMK_BLE)
    s.profile = (uint8_t)zmk_ble_active_profile_index();
    s.ble_connected = zmk_ble_active_profile_is_connected();
    s.ble_bonded = !zmk_ble_active_profile_is_open();
#endif

    zmk_keymap_layer_index_t layer_index = shown_layer_index(); /* ★ 2026-12-17 (手順 513) Drag は飛ばす */
    const char *layer_name = zmk_keymap_layer_name(zmk_keymap_layer_index_to_id(layer_index));
    if (layer_name != NULL && layer_name[0] != '\0') {
        strncpy(s.layer_name, layer_name, OLEDSYNC_LAYER_NAME_LEN);
    } else {
        snprintf(s.layer_name, sizeof(s.layer_name), "L%u", (unsigned int)layer_index);
    }
    s.mac_style = mac_layer_active();
#if defined(OS_SHOWN)
    /* ★ 2026-12-01 今有効な OS (src/os_layers.c)。番号 + 1、無ければ 0 */
    {
        const int os = split54tp_os_current();
        s.os = (os >= 0 && os < (int)ARRAY_SIZE(OS_SHORT_NAMES)) ? (uint8_t)(os + 1) : 0;
    }
#endif

    s.mods = zmk_hid_get_explicit_mods();
    const struct zmk_keycode_state_changed *kev =
        (eh != NULL) ? as_zmk_keycode_state_changed(eh) : NULL;
    if (kev != NULL && kev->usage_page == HID_USAGE_KEY &&
        kev->keycode >= HID_USAGE_KEY_KEYBOARD_LEFTCONTROL &&
        kev->keycode <= HID_USAGE_KEY_KEYBOARD_RIGHT_GUI) {
        WRITE_BIT(s.mods, kev->keycode - HID_USAGE_KEY_KEYBOARD_LEFTCONTROL, kev->state);
    }

#if IS_ENABLED(CONFIG_ZMK_HID_INDICATORS)
    s.caps = (zmk_hid_indicators_get_current_profile() & CAPS_LOCK_BIT) != 0;
#endif

#if TP_SPEED_SHOWN
    s.tp_l = (uint16_t)tp_speed_get_percent(tp_dev_l);
    s.tp_r = (uint16_t)tp_speed_get_percent(tp_dev_r);
#if defined(SCROLL_SPEED_SHOWN)
    s.scroll = (uint8_t)(tp_speed_get_level(tp_dev_s) + 1);
#endif
#if defined(WHEEL_SPEED_SHOWN)
    s.wheel = (uint8_t)(tp_speed_get_level(tp_dev_w) + 1);
#endif
#endif

#if STATUS_SENDS_TO_PERIPHERAL
    s.link_connected = atomic_get(&left_links) > 0;
#else
    s.link_connected = true;
#endif
#endif /* STATUS_CENTRAL */

#if STATUS_PERIPHERAL
    k_mutex_lock(&remote_mutex, K_FOREVER);
    if (remote_valid) {
        s.transport = remote.transport;
        s.transport_connected = remote.transport_connected;
        s.profile = remote.profile;
        s.ble_connected = remote.ble_connected;
        s.ble_bonded = remote.ble_bonded;
        s.mods = remote.mods;
        s.caps = remote.caps;
        s.mac_style = remote.mac_style;
        s.tp_l = remote.tp_l;
        s.tp_r = remote.tp_r;
        s.scroll = remote.scroll;
        s.wheel = remote.wheel;
        s.os = remote.os;
        memcpy(s.layer_name, remote.layer_name, sizeof(s.layer_name));
    }
    s.remote_valid = remote_valid;
    k_mutex_unlock(&remote_mutex);

    const struct zmk_split_peripheral_status_changed *pev =
        (eh != NULL) ? as_zmk_split_peripheral_status_changed(eh) : NULL;
    s.link_connected = (pev != NULL) ? pev->connected : zmk_split_bt_peripheral_is_connected();
#endif /* STATUS_PERIPHERAL */

#if IS_ENABLED(CONFIG_ZMK_BATTERY_REPORTING)
    const struct zmk_battery_state_changed *bev =
        (eh != NULL) ? as_zmk_battery_state_changed(eh) : NULL;
    s.battery = (bev != NULL) ? bev->state_of_charge : zmk_battery_state_of_charge();
#endif

#if IS_ENABLED(CONFIG_USB_DEVICE_STACK)
    s.usb_powered = zmk_usb_is_powered();
#endif
#if CHG_SHOWN
    s.charge = s.usb_powered ? (uint8_t)atomic_get(&chg_status) : CHG_UNKNOWN;
#endif

    k_mutex_lock(&fix_mutex, K_FOREVER);
    s.fix_active = fix_active;
    if (fix_active) {
        memcpy(s.fix_text, fix_text, sizeof(s.fix_text));
        memcpy(s.fix_text2, fix_text2, sizeof(s.fix_text2));
    }
    k_mutex_unlock(&fix_mutex);

    return s;
}

/* ---------------------------------------------------------------- 画面 */

#define MOD_BOX_COUNT 4
#define MOD_BOX_W 30
#define MOD_BOX_H 11 /* 枠 1 + 上の余白 1 + 文字 8 + 枠 1。y 44〜54 */
#define MOD_BOX_GAP 2
#define MOD_BOX_Y 44
#define TP_Y 55 /* UNSCII 8 の行の高さは 9 → y 55〜63 (64 を超えないこと) */

static lv_obj_t *conn_label;
static lv_obj_t *caps_label;
static lv_obj_t *battery_label;
static lv_obj_t *name_label;
static lv_obj_t *layer_label;
static lv_obj_t *link_label; /* 右だけ: 左とつながっていないときの「L ✕」 */
static lv_obj_t *mod_labels[MOD_BOX_COUNT];
static lv_obj_t *tp_label;
static lv_obj_t *diag_label; /* TP 復旧のキーの 2 行目 (修飾キーの段に、出している間だけ) */

static lv_color_t color_fg; /* 点灯する色 (テーマの文字の色) */
static lv_color_t color_bg; /* 背景の色 (テーマの画面の色) */

static bool screen_ready;
static bool rendered_once;
static struct status_state shown; /* 画面に出している状態 */

/* 白抜き (点灯した四角の上に背景の色の文字) と、ふつう (枠だけ) を切り替える */
static void set_inverted(lv_obj_t *obj, bool on, bool keep_border) {
    lv_obj_set_style_bg_color(obj, color_fg, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(obj, on ? LV_OPA_COVER : LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_text_color(obj, on ? color_bg : color_fg, LV_PART_MAIN);
    lv_obj_set_style_border_color(obj, color_fg, LV_PART_MAIN);
    lv_obj_set_style_border_width(obj, keep_border ? 1 : 0, LV_PART_MAIN);
}

static void render_connection(const struct status_state *s) {
    char text[24];

#if STATUS_PERIPHERAL
    if (!s->link_connected) {
        lv_label_set_text(conn_label, "R " LV_SYMBOL_CLOSE);
        lv_label_set_text(name_label, "----");
        return;
    }
    if (!s->remote_valid) {
        lv_label_set_text(conn_label, "R " LV_SYMBOL_OK);
        lv_label_set_text(name_label, "...");
        return;
    }
#endif

    /* ★ 2026-12-01 大きい文字 = 今有効な OS の名前 (手順 324)。分からなければ前と同じ「USB」/「BTn」 */
    const char *os_name = (s->os >= 1 && (size_t)s->os <= ARRAY_SIZE(OS_SHORT_NAMES))
                              ? OS_SHORT_NAMES[s->os - 1]
                              : NULL;

    switch (s->transport) {
    case ZMK_TRANSPORT_USB:
        /* ★ 2026-12-01 大きい文字が OS の名前になったので、1 行目を「USB ✓」(つながっていなければ「USB ✕」) にした。
         *   前は USB の印だけ (大きい文字が「USB」だった) */
        snprintf(text, sizeof(text), "USB %s",
                 s->transport_connected ? LV_SYMBOL_OK : LV_SYMBOL_CLOSE);
        lv_label_set_text(name_label, os_name != NULL ? os_name : "USB");
        break;

    case ZMK_TRANSPORT_BLE: {
        const char *mark = !s->ble_bonded ? LV_SYMBOL_SETTINGS
                           : s->ble_connected ? LV_SYMBOL_OK
                                              : LV_SYMBOL_CLOSE;
        snprintf(text, sizeof(text), "BT%d %s", s->profile + 1, mark);
        if (os_name != NULL) {
            lv_label_set_text(name_label, os_name);
        } else {
            lv_label_set_text_fmt(name_label, "BT%d", s->profile + 1);
        }
        break;
    }

    default:
        snprintf(text, sizeof(text), "%s", LV_SYMBOL_CLOSE);
        lv_label_set_text(name_label, "----");
        break;
    }

    lv_label_set_text(conn_label, text);
}

static void render_mods(const struct status_state *s) {
    static const char *const names_win[MOD_BOX_COUNT] = {"Sft", "Ctl", "Alt", "Win"};
    static const char *const names_mac[MOD_BOX_COUNT] = {"Sft", "Ctl", "Opt", "Cmd"};
    const uint8_t masks[MOD_BOX_COUNT] = {
        MOD_LSFT | MOD_RSFT,
        MOD_LCTL | MOD_RCTL,
        MOD_LALT | MOD_RALT,
        MOD_LGUI | MOD_RGUI,
    };
    const char *const *names = s->mac_style ? names_mac : names_win;

    for (int i = 0; i < MOD_BOX_COUNT; i++) {
        lv_label_set_text(mod_labels[i], names[i]);
        set_inverted(mod_labels[i], (s->mods & masks[i]) != 0, true);
    }
}

/* 電池 (1 行目の右)。★ 2026-11-26 充電が終わったら「⚡FULL」、終わったのに % が低ければ「⚡STOP」 */
static void render_battery(const struct status_state *s) {
    if (s->usb_powered && s->charge == CHG_DONE) {
        lv_label_set_text(battery_label, s->battery >= CHG_FULL_MIN_PERCENT
                                             ? LV_SYMBOL_CHARGE "FULL"
                                             : LV_SYMBOL_CHARGE "STOP");
        return;
    }
    lv_label_set_text_fmt(battery_label, "%s%u%%", s->usb_powered ? LV_SYMBOL_CHARGE : "",
                          (unsigned int)s->battery);
}

/*
 * 状態を画面に出す。変わった所だけ書き直す (表示専用のスレッドで呼ばれる)
 * ★ 2026-12-13 (手順 434) 戻り値: 画面の項目を変えた (このあと LVGL が I2C で書く) かもしれなければ true。
 *   ふつうの版はいつも true (前と同じ)。試し B (OLED_QUIET) は、TP 復旧・TP 校正の結果が変わったときと最初だけ true。
 */
static bool render(const struct status_state *s) {
    if (!screen_ready) {
        return false;
    }

    bool all = !rendered_once;

#if OLED_QUIET
    /* ★ 2026-12-13 (手順 434、試し B) 最初に 1 回だけ、試し B と分かる表示を書く。ほかの項目は空にして隠す
     *   (描き直さないので、古い値が残って見えないように)。修飾キーの枠も隠したまま */
    bool wrote = all;

    if (all) {
        lv_label_set_text(conn_label, "TEST B");
        lv_label_set_text(battery_label, "");
        lv_obj_add_flag(caps_label, LV_OBJ_FLAG_HIDDEN);
        lv_label_set_text(name_label, "QUIET");
        lv_label_set_text(layer_label, "");
        if (link_label != NULL) {
            lv_obj_add_flag(link_label, LV_OBJ_FLAG_HIDDEN);
        }
        for (int i = 0; i < MOD_BOX_COUNT; i++) {
            lv_obj_add_flag(mod_labels[i], LV_OBJ_FLAG_HIDDEN);
        }
    }

    /* TP 復旧・TP 校正の結果 (出している間だけ)。2 行目 = 修飾キーの段、1 行目 = TP の行 (ふつうの版と同じ場所) */
    if (all || s->fix_active != shown.fix_active || strcmp(s->fix_text2, shown.fix_text2) != 0) {
        if (s->fix_active) {
            lv_label_set_text(diag_label, s->fix_text2);
            lv_obj_remove_flag(diag_label, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(diag_label, LV_OBJ_FLAG_HIDDEN);
        }
        wrote = true;
    }
    if (all || s->fix_active != shown.fix_active || strcmp(s->fix_text, shown.fix_text) != 0) {
        lv_label_set_text(tp_label, s->fix_active ? s->fix_text : "");
        wrote = true;
    }

    shown = *s;
    rendered_once = true;
    return wrote;
#endif /* OLED_QUIET */

    /* ★ 2026-12-01 s->os も見る (手順 329)。大きい文字 (OS の名前) は render_connection が書くが、ここに os が無かったので、
     *   OS だけを変えたとき (L2 + Ctrl + 1〜5) は 1 分ごとの書き直し (FULL_REDRAW_MS) まで前の名前のままだった
     *   (実機: 右が「Mac」のまま、左は「iOS」。しばらくして両方「iOS」)。 */
    if (all || s->transport != shown.transport ||
        s->transport_connected != shown.transport_connected || s->profile != shown.profile ||
        s->ble_connected != shown.ble_connected || s->ble_bonded != shown.ble_bonded ||
        s->link_connected != shown.link_connected || s->remote_valid != shown.remote_valid ||
        s->os != shown.os) {
        render_connection(s);
    }

    if (all || s->battery != shown.battery || s->usb_powered != shown.usb_powered ||
        s->charge != shown.charge) {
        render_battery(s);
    }

    if (all || s->caps != shown.caps) {
        if (s->caps) {
            lv_obj_remove_flag(caps_label, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(caps_label, LV_OBJ_FLAG_HIDDEN);
        }
    }

    if (all || strcmp(s->layer_name, shown.layer_name) != 0) {
        lv_label_set_text(layer_label, s->layer_name);
    }

    if (link_label != NULL && (all || s->link_connected != shown.link_connected)) {
        if (s->link_connected) {
            lv_obj_add_flag(link_label, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_remove_flag(link_label, LV_OBJ_FLAG_HIDDEN);
        }
    }

    if (all || s->mods != shown.mods || s->mac_style != shown.mac_style ||
        s->fix_active != shown.fix_active || strcmp(s->fix_text2, shown.fix_text2) != 0) {
        if (s->fix_active) {
            /* TP 復旧のキーの結果を出している間は、修飾キーの段に K / S / I の数 */
            for (int i = 0; i < MOD_BOX_COUNT; i++) {
                lv_obj_add_flag(mod_labels[i], LV_OBJ_FLAG_HIDDEN);
            }
            lv_label_set_text(diag_label, s->fix_text2);
            lv_obj_remove_flag(diag_label, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(diag_label, LV_OBJ_FLAG_HIDDEN);
            for (int i = 0; i < MOD_BOX_COUNT; i++) {
                lv_obj_remove_flag(mod_labels[i], LV_OBJ_FLAG_HIDDEN);
            }
            render_mods(s);
        }
    }

    if (all || s->tp_l != shown.tp_l || s->tp_r != shown.tp_r || s->scroll != shown.scroll ||
        s->wheel != shown.wheel || s->fix_active != shown.fix_active ||
        strcmp(s->fix_text, shown.fix_text) != 0) {
        if (s->fix_active) {
            lv_label_set_text(tp_label, s->fix_text); /* TP 復旧のキーの結果 (10 秒) */
        } else if (s->tp_l == 0 || s->tp_r == 0) {
            lv_label_set_text(tp_label, "");
        } else {
            /* ★ 2026-11-11 スクロールの段 (S1〜S10) を足したので、先頭の "TP " をやめた (16 文字に収める)
             * ★ 2026-11-15 ホイールの段 (W1〜W9) を足したので、% をやめた (いちばん長くて "L300 R300 S10 W9" = 16 文字) */
            if (s->scroll > 0 || s->wheel > 0) {
                char text[32];
                int n = snprintf(text, sizeof(text), "L%u R%u", (unsigned int)s->tp_l,
                                 (unsigned int)s->tp_r);

                if (s->scroll > 0 && n >= 0 && n < (int)sizeof(text)) {
                    n += snprintf(text + n, sizeof(text) - n, " S%u", (unsigned int)s->scroll);
                }
                if (s->wheel > 0 && n >= 0 && n < (int)sizeof(text)) {
                    snprintf(text + n, sizeof(text) - n, " W%u", (unsigned int)s->wheel);
                }
                text[TP_LINE_CHARS] = '\0'; /* 16 文字を超えた分は出さない */
                lv_label_set_text(tp_label, text);
            } else {
                lv_label_set_text_fmt(tp_label, "TP L%3u%% R%3u%%", (unsigned int)s->tp_l,
                                      (unsigned int)s->tp_r);
            }
        }
    }

    shown = *s;
    rendered_once = true;
    return true;
}

/* ---------------------------------------------------------------- 右から左へ送る */

#if STATUS_SENDS_TO_PERIPHERAL

#define SYNC_DELAY_MS 10       /* 変わってから送るまで (続けて変わったときにまとめる) */
#define SYNC_RESEND_COUNT 3    /* つながったときに送り直す回数 */
#define SYNC_RESEND_FIRST_MS 2000
#define SYNC_RESEND_INTERVAL_MS 3000
/*
 * ★ 2026-11-15 左の OLED が「BT1 ✕」のまま (右は ✓、キーは打てる) になった (keyboard-project/docs/rev7-修正計画.md 手順 206)。
 *   前は、送るのに失敗しても「送った」と覚えていたので、左とつながったまま送信だけが失敗すると、
 *   右の状態がまた変わるまで左は古いままだった (推測。どの送信が失敗したかは記録がなく不明)。
 *   → 失敗したら覚えず、左とつながっていれば SYNC_RETRY_MS ごとに SYNC_RETRY_MAX 回まで送り直す。
 *   → さらに、左とつながっている間は SYNC_PERIODIC_MS ごとに全部を送り直す (届かずに消えた分も 1 分で直る)。
 *     左では behavior を動かすだけで、キーやスティックの「操作」にはならない (ZMK の activity.c が数えるのは
 *     キー・ホイール・入力の知らせ) ので、左右とも眠りは妨げない見込み。
 */
#define SYNC_RETRY_MS 1000
#define SYNC_RETRY_MAX 10
#define SYNC_PERIODIC_MS 60000

static atomic_t sync_force;
static struct status_state sync_sent;
static bool sync_sent_valid;
static uint8_t sync_retries; /* 表示専用のスレッドだけが触る */

/* ★ 2026-11-15 戻り値: すべての相手に送れたら true */
static bool sync_send(uint32_t param1, uint32_t param2) {
    struct zmk_behavior_binding binding = {
        .behavior_dev = OLEDSYNC_BEHAVIOR_NAME,
        .param1 = param1,
        .param2 = param2,
    };
    struct zmk_behavior_binding_event event = {
        .position = 0,
        .timestamp = k_uptime_get(),
    };

    bool ok = true;

    for (uint8_t source = 0; source < ZMK_SPLIT_CENTRAL_PERIPHERAL_COUNT; source++) {
        int err = zmk_split_central_invoke_behavior(source, &binding, event, true);
        if (err < 0) {
            LOG_DBG("oledsync to %d failed: %d", source, err);
            ok = false;
        }
    }
    return ok;
}

static bool sync_send_state(const struct status_state *s) {
    uint32_t p1 = ((uint32_t)OLEDSYNC_OP_STATE << 24) | ((uint32_t)(s->transport & 0x3)) |
                  ((uint32_t)s->transport_connected << 2) | ((uint32_t)(s->profile & 0x7) << 3) |
                  ((uint32_t)s->ble_connected << 6) | ((uint32_t)s->ble_bonded << 7) |
                  ((uint32_t)s->mods << 8) | ((uint32_t)s->caps << 16) |
                  ((uint32_t)s->mac_style << 17) | ((uint32_t)(s->scroll & 0xF) << 18);
    /* ★ 2026-11-15 ホイールの段を足すため、TP の % を 12 bit ずつにした (いちばん大きい 300% も 4095 に収まる) */
    /* ★ 2026-12-01 bit 28〜30 = OS の番号 + 1 (0 = 不明。手順 324) */
    uint32_t p2 = ((uint32_t)s->tp_l & 0xFFF) | (((uint32_t)s->tp_r & 0xFFF) << 12) |
                  (((uint32_t)s->wheel & 0xF) << 24) | (((uint32_t)s->os & 0x7) << 28);

    return sync_send(p1, p2);
}

static bool sync_send_layer(const struct status_state *s) {
    const uint8_t *c = (const uint8_t *)s->layer_name; /* 8 バイト (後ろは 0 で埋まっている) */
    uint32_t p1 = ((uint32_t)OLEDSYNC_OP_LAYER << 24) | (uint32_t)c[0] | ((uint32_t)c[1] << 8) |
                  ((uint32_t)c[2] << 16);
    uint32_t p2 = (uint32_t)c[3] | ((uint32_t)c[4] << 8) | ((uint32_t)c[5] << 16) |
                  ((uint32_t)c[6] << 24);

    return sync_send(p1, p2);
}

/* 表示専用のスレッドで動かす (ZMK の送信の待ち行列が詰まって待たされても、キーの処理を止めないため) */
static void sync_work_cb(struct k_work *work);
K_WORK_DELAYABLE_DEFINE(sync_work, sync_work_cb);

static void sync_work_cb(struct k_work *work) {
    struct status_state s = gather_state(NULL);
    bool force = atomic_get(&sync_force) > 0;
    bool ok = true;

    if (force || !sync_sent_valid || !shared_equal(&s, &sync_sent)) {
        if (!sync_send_state(&s)) {
            ok = false;
        }
    }
    if (force || !sync_sent_valid || strcmp(s.layer_name, sync_sent.layer_name) != 0) {
        if (!sync_send_layer(&s)) {
            ok = false;
        }
    }

    if (ok) {
        sync_sent = s;
        sync_sent_valid = true;
        sync_retries = 0;
    } else {
        /* ★ 2026-11-15 送れなかった。「送った」と覚えず、次は全部送る */
        sync_sent_valid = false;
    }

    if (force && atomic_dec(&sync_force) > 1) {
        k_work_reschedule_for_queue(zmk_display_work_q(), &sync_work,
                                    K_MSEC(SYNC_RESEND_INTERVAL_MS));
    } else if (!ok && atomic_get(&left_links) > 0 && sync_retries < SYNC_RETRY_MAX) {
        /* ★ 2026-11-15 左とつながっているのに送れなかった (つながった直後の準備中など) → 少し待って送り直す */
        sync_retries++;
        k_work_reschedule_for_queue(zmk_display_work_q(), &sync_work, K_MSEC(SYNC_RETRY_MS));
    }
}

/* ★ 2026-11-15 左とつながっている間は、1 分ごとに全部を送り直す (届かずに消えた分を直す) */
static void sync_periodic_cb(struct k_work *work);
K_WORK_DELAYABLE_DEFINE(sync_periodic_work, sync_periodic_cb);

static void sync_periodic_cb(struct k_work *work) {
    if (atomic_get(&left_links) > 0) {
        sync_sent_valid = false; /* sync_work と同じ表示専用のスレッドで動くので、同時には触らない */
        k_work_reschedule_for_queue(zmk_display_work_q(), &sync_work, K_MSEC(SYNC_DELAY_MS));
    }
    k_work_reschedule_for_queue(zmk_display_work_q(), &sync_periodic_work,
                                K_MSEC(SYNC_PERIODIC_MS));
}

static void sync_request(void) {
    k_work_reschedule_for_queue(zmk_display_work_q(), &sync_work, K_MSEC(SYNC_DELAY_MS));
}

/* BT がつながったら (左がつながり直したときも) 少し待って送り直す。どの相手かは区別しない */
static void sync_resend_soon(void) {
    atomic_set(&sync_force, SYNC_RESEND_COUNT);
    k_work_reschedule_for_queue(zmk_display_work_q(), &sync_work, K_MSEC(SYNC_RESEND_FIRST_MS));
}

/* 右が BT の central 側の接続 = 左との接続 (パソコンとの接続では右は peripheral 側) */
static bool is_link_to_left(struct bt_conn *conn) {
    struct bt_conn_info info;
    return bt_conn_get_info(conn, &info) == 0 && info.role == BT_CONN_ROLE_CENTRAL;
}

/* 左とのつながりが変わったら画面を直す (ZMK のほかの処理と同じ system work queue で) */
static void link_refresh_work_cb(struct k_work *work) { status_refresh(NULL); }
K_WORK_DEFINE(link_refresh_work, link_refresh_work_cb);

static void status_bt_connected(struct bt_conn *conn, uint8_t err) {
    if (err != 0) {
        return;
    }
    if (is_link_to_left(conn)) {
        atomic_inc(&left_links);
        k_work_submit(&link_refresh_work);
    }
    if (zmk_display_is_initialized()) {
        sync_resend_soon();
    }
}

static void status_bt_disconnected(struct bt_conn *conn, uint8_t reason) {
    if (is_link_to_left(conn)) {
        if (atomic_dec(&left_links) <= 0) {
            atomic_set(&left_links, 0);
        }
        k_work_submit(&link_refresh_work);
    }
}

BT_CONN_CB_DEFINE(split54tp_status_conn_cb) = {
    .connected = status_bt_connected,
    .disconnected = status_bt_disconnected,
};

#endif /* STATUS_SENDS_TO_PERIPHERAL */

/* ---------------------------------------------------------------- 左: 右から届いた内容 */

#if STATUS_PERIPHERAL
void split54tp_status_apply_remote(uint32_t param1, uint32_t param2) {
    k_mutex_lock(&remote_mutex, K_FOREVER);
    switch (OLEDSYNC_OP(param1)) {
    case OLEDSYNC_OP_STATE:
        remote.transport = param1 & 0x3;
        remote.transport_connected = (param1 >> 2) & 0x1;
        remote.profile = (param1 >> 3) & 0x7;
        remote.ble_connected = (param1 >> 6) & 0x1;
        remote.ble_bonded = (param1 >> 7) & 0x1;
        remote.mods = (param1 >> 8) & 0xFF;
        remote.caps = (param1 >> 16) & 0x1;
        remote.mac_style = (param1 >> 17) & 0x1;
        remote.scroll = (param1 >> 18) & 0xF;
        remote.tp_l = param2 & 0xFFF;
        remote.tp_r = (param2 >> 12) & 0xFFF;
        remote.wheel = (param2 >> 24) & 0xF;
        remote.os = (param2 >> 28) & 0x7; /* ★ 2026-12-01 (前の右から届くと 0 = 不明 →「BTn」/「USB」) */
        remote_valid = true;
        break;

    case OLEDSYNC_OP_LAYER:
        remote.layer_name[0] = param1 & 0xFF;
        remote.layer_name[1] = (param1 >> 8) & 0xFF;
        remote.layer_name[2] = (param1 >> 16) & 0xFF;
        remote.layer_name[3] = param2 & 0xFF;
        remote.layer_name[4] = (param2 >> 8) & 0xFF;
        remote.layer_name[5] = (param2 >> 16) & 0xFF;
        remote.layer_name[6] = (param2 >> 24) & 0xFF;
        remote.layer_name[OLEDSYNC_LAYER_NAME_LEN] = '\0';
        break;

    default:
        k_mutex_unlock(&remote_mutex);
        return;
    }
    k_mutex_unlock(&remote_mutex);

    status_refresh(NULL);
}
#endif /* STATUS_PERIPHERAL */

/* ---------------------------------------------------------------- イベント */

K_MUTEX_DEFINE(pending_mutex);
static struct status_state pending;
static bool pending_valid;

#if OLED_LAYER_HOLD
/* SPLIT54TP_OLED_LAYER_HOLD_CORE_BEGIN (手順 573。Mac でこの部分だけを試すときの目印) */
/* ★ 2026-12-27 (手順 573) pending のレイヤー名が最後に変わった時刻。どちらも pending_mutex を持って触る */
static uint32_t layer_change_ms;
static bool layer_change_on; /* 変わってから、まだ HOLD_MS たっていない (たったあと、時刻が一周しても待たないように消す) */

/*
 * OLED に書くまで、あと何 ms 待つか (0 = 待たない)。pending_mutex を持って呼ぶ。
 *   レイヤーが変わってからと、TP を最後に押していた値を読んでから (since_active。まだ無い・見ないなら UINT32_MAX) の、長いほう
 */
static uint32_t oled_layer_hold_left(uint32_t now, uint32_t since_active) {
    const uint32_t hold = (uint32_t)CONFIG_SPLIT54TP_OLED_LAYER_HOLD_MS;
    uint32_t left = 0;

    if (layer_change_on) {
        const uint32_t since = now - layer_change_ms;

        if (since >= hold) {
            layer_change_on = false;
        } else {
            left = hold - since;
        }
    }
    if (since_active < hold) {
        left = MAX(left, hold - since_active);
    }
    return left;
}
/* SPLIT54TP_OLED_LAYER_HOLD_CORE_END */
#endif

#if OLED_TP_HOLD
/* SPLIT54TP_OLED_HOLD_CORE_BEGIN (手順 488。Mac でこの部分だけを試すときの目印) */
/*
 * ★ 2026-12-15 (手順 488) 今 OLED に書いてよければ 0、待つなら待つ ms (1 以上) を返す。
 *   表示の列 (zmk_display_work_q) の中だけで呼ぶ (描き直しと 1 分ごとの書き直しは同じ列なので、同時には走らない。
 *   手順 520 から hold_on・hold_first は描き直しと書き直しで別々)。
 *   待たせていたのを書くときに D を残す (what = 'r' 描き直し / 'f' 1 分ごとの全部の書き直し)。
 */
/*
 * ★ 2026-12-17 (keyboard-project/docs/rev7-修正計画.md 手順 520) 描き直し ('r') と 1 分ごとの全部の書き直し ('f') で、
 *   待つ長さと hold_on・hold_first を分けた ([0] = 'r'、[1] = 'f')。
 *   'f' は、読み取りが CONFIG_SPLIT54TP_OLED_TP_HOLD_FULL_MS (0 なら HOLD_MS と同じ) 空くまで待つ。'r' は前と同じく HOLD_MS。
 *   手順 517: 読み取りが 0.1 秒空いたので 'f' (1024 バイト) を書き始めた 24 ms 後に押し始め、書き込みと重なって約 8 秒止まった。
 *   'f' は届かなかった書き込みを直すための保険なので、TP の操作が本当に途切れるまで遅らせてよい。
 */
#if defined(CONFIG_SPLIT54TP_OLED_TP_HOLD_FULL_MS) && (CONFIG_SPLIT54TP_OLED_TP_HOLD_FULL_MS > 0)
#define OLED_HOLD_FULL_QUIET_MS CONFIG_SPLIT54TP_OLED_TP_HOLD_FULL_MS
#else
#define OLED_HOLD_FULL_QUIET_MS CONFIG_SPLIT54TP_OLED_TP_HOLD_MS
#endif
static bool hold_on[2];
static uint32_t hold_first[2];
/*
 * ★ 2026-12-18 (keyboard-project/docs/rev7-修正計画.md 手順 536) 待ちが CONFIG_SPLIT54TP_TPLOG_OLED_HOLD_KEEP_MS (左 5 秒。右は 0 = しない) を超えたら、
 *   書く前にも記録 (D、b = 2) を 1 件、本体に残す (待ちが終わらないまま電源を切っても分かるように)。待ち 1 回につき 1 度。
 *   手順 533・534: 左の OLED が止まって見えた (左の TP はさわっていない)。左の TP が合図を出し続けて待たせたのかを確かめる
 * ★ 2026-12-18 (手順 543) 左は 60 秒にした。この b = 2 は RAM だけに残す (src/pointing/tplog.c。本体の枠を使いすぎたので)
 */
#if defined(CONFIG_SPLIT54TP_TPLOG_OLED_HOLD_KEEP_MS) && (CONFIG_SPLIT54TP_TPLOG_OLED_HOLD_KEEP_MS > 0)
#define OLED_HOLD_LONG 1 /* #if で使う (下の OLED_HOLD_LONG_MS は型を付けたので #if では使えない) */
#define OLED_HOLD_LONG_MS ((uint32_t)CONFIG_SPLIT54TP_TPLOG_OLED_HOLD_KEEP_MS)
static bool hold_long[2];
#else
#define OLED_HOLD_LONG 0
#endif

static uint32_t oled_tp_hold_wait(char what) {
    const int k = (what == 'f') ? 1 : 0;
    const uint32_t quiet =
        (k == 1) ? (uint32_t)OLED_HOLD_FULL_QUIET_MS : (uint32_t)CONFIG_SPLIT54TP_OLED_TP_HOLD_MS;
    const uint32_t now = k_uptime_get_32();
    const uint32_t since = split54tp_lpps_since_read_ms(); /* 記録 (D の v1) には、今までどおりこちらを残す */
#if IS_ENABLED(CONFIG_SPLIT54TP_OLED_TP_HOLD_ACTIVE_ONLY)
    /* ★ 2026-12-18 (keyboard-project/docs/rev7-修正計画.md 手順 543) 待たせるのは「押していた値 (引く量を超えた値) を読んでから」で測る。
     *   手順 541: 左はさわっていないのにドライバが弱い値を読み続け、描き直しが最長 78 秒 (起動 32 では 465 秒)、
     *   1 分ごとの書き直しが最長 328 秒待たされた (待ちの記録の「最後に押していた値を読んでから」は、ほとんど 65 秒以上)。
     *   押していた値は読み取りの一部なので、gate は since 以上 (待つ時間は今までと同じか短い)。押していない間は UINT32_MAX → すぐ書く。
     *   危うい所 (不明): 手順 511・512 では、弱い値を読み続けている最中に書いた直後にも LPPS が MOTION を出さなくなった (右)。 */
    const uint32_t gate = split54tp_lpps_since_active_ms();
#else
    const uint32_t gate = since;
#endif

    if (gate >= quiet) {
        if (hold_on[k]) {
            hold_on[k] = false;
            split54tp_tplog_oled_hold(now - hold_first[k], since, false, what);
        }
        return 0;
    }
    if (!hold_on[k]) {
        hold_on[k] = true;
        hold_first[k] = now;
#if OLED_HOLD_LONG
        hold_long[k] = false;
#endif
    }
#if OLED_HOLD_LONG
    /* ★ 2026-12-18 (手順 536) 上の「待ちが長くなったら、書く前にも 1 件残す」 */
    if (!hold_long[k] && now - hold_first[k] >= OLED_HOLD_LONG_MS) {
        hold_long[k] = true;
        split54tp_tplog_oled_hold_long(now - hold_first[k], since, what);
    }
#endif

    const uint32_t quiet_left = quiet - gate;

#if CONFIG_SPLIT54TP_OLED_TP_HOLD_MAX_MS == 0
    /* ★ 2026-12-17 (手順 513) 最長を設けない: ドライバが読み続けている間 (読み取りの空きが HOLD_MS 未満) は、いつまでも書かない。
     *   手順 511・512: 押していても弱い値でも、読み続けている最中に書いた直後に LPPS が MOTION を出さなくなった (10〜18 秒)。
     *   指を TP に乗せている間は OLED の表示が変わらない (離して 0.1 秒たてば書く) */
    return MAX(quiet_left, 1U);
#else
    const uint32_t waited = now - hold_first[k];

    if (waited >= (uint32_t)CONFIG_SPLIT54TP_OLED_TP_HOLD_MAX_MS) {
        /* ★ 2026-12-17 (手順 509) TP を動かしている途中 (押していた読み取りから HOLD_MS たっていない) は、まだ書かない。
         *   待ち始めから最長 HOLD_MOTION_MAX_MS まで。弱い値の読み取りだけが続くとき (指を乗せているだけ) は前と同じくここで書く。
         *   手順 508: 動かしている途中に待ちきれずに書いた直後に、LPPS が MOTION を出さなくなった */
        const uint32_t since_act = split54tp_lpps_since_active_ms();

        if (since_act < (uint32_t)CONFIG_SPLIT54TP_OLED_TP_HOLD_MS &&
            waited < (uint32_t)CONFIG_SPLIT54TP_OLED_TP_HOLD_MOTION_MAX_MS) {
            const uint32_t act_left = (uint32_t)CONFIG_SPLIT54TP_OLED_TP_HOLD_MS - since_act;
            const uint32_t motion_left = (uint32_t)CONFIG_SPLIT54TP_OLED_TP_HOLD_MOTION_MAX_MS - waited;

            return MAX(MIN(act_left, motion_left), 1U);
        }
        hold_on[k] = false;
        split54tp_tplog_oled_hold(waited, since, true, what); /* 待ちきれずに書く (TP の動きと重なる) */
        return 0;
    }

    const uint32_t max_left = (uint32_t)CONFIG_SPLIT54TP_OLED_TP_HOLD_MAX_MS - waited;

    return MAX(MIN(quiet_left, max_left), 1U);
#endif
}
/* SPLIT54TP_OLED_HOLD_CORE_END */

static void render_hold_cb(struct k_work *work);
K_WORK_DELAYABLE_DEFINE(render_hold_work, render_hold_cb);
#endif /* OLED_TP_HOLD */

static void render_work_cb(struct k_work *work) {
#if OLED_LAYER_HOLD
    /* ★ 2026-12-27 (手順 573) 画面に出ているのとレイヤー名が違うときは、変わってからと TP を押し終えてから、HOLD_MS たつまで待つ */
    k_mutex_lock(&pending_mutex, K_FOREVER);
    const bool same = rendered_once && state_equal(&pending, &shown);
    const bool same_layer = rendered_once && strcmp(pending.layer_name, shown.layer_name) == 0;
    const uint32_t layer_left =
        same_layer ? 0 : oled_layer_hold_left(k_uptime_get_32(), split54tp_lpps_since_active_ms());
    k_mutex_unlock(&pending_mutex);

    if (same) {
        /* 待っている間に元に戻った (L2 を短く押して離したなど)。書く所が無いので、待たせていた分もやめる */
        (void)k_work_cancel_delayable(&render_hold_work);
        hold_on[0] = false;
        return;
    }
    if (layer_left > 0) {
        k_work_reschedule_for_queue(zmk_display_work_q(), &render_hold_work, K_MSEC(layer_left));
        return;
    }
#endif
#if OLED_TP_HOLD
    /* ★ 2026-12-15 (手順 488) TP を使っている間は待たせる。待っている間に状態が変わっても、pending は最新なので 1 回書けばよい */
    const uint32_t wait = oled_tp_hold_wait('r');

    if (wait > 0) {
        k_work_reschedule_for_queue(zmk_display_work_q(), &render_hold_work, K_MSEC(wait));
        return;
    }
    (void)k_work_cancel_delayable(&render_hold_work); /* 待たせていた分も、ここで書く */
#endif
    k_mutex_lock(&pending_mutex, K_FOREVER);
    struct status_state s = pending;
    k_mutex_unlock(&pending_mutex);

    /* ★ 2026-12-13 (手順 434) 試し B では、項目を変えたときだけ「書いた」と知らせる (ふつうの版は前と同じく毎回) */
    if (render(&s)) {
        NOTE_DISPLAY_WRITE(); /* ★ 2026-11-27 (手順 296) 変わった所を、このあと LVGL が I2C で書く */
    }
}

K_WORK_DEFINE(render_work, render_work_cb);

#if OLED_TP_HOLD
static void render_hold_cb(struct k_work *work) { render_work_cb(NULL); }
#endif

/*
 * ★ 2026-11-21 画面全体を FULL_REDRAW_MS ごとに書き直す (上の「★ 2026-11-21」)。
 *   表示専用のスレッドで動く (render_work と同じスレッドなので、render と同時には走らない)。
 *   1 回の量は 128 × 64 の 1 ビット = 1024 バイト (I2C 400kHz で約 25ms の見込み)。その間、LPPS の読み取りは待たされる。
 */
#define FULL_REDRAW_MS 60000
static lv_obj_t *status_screen_obj;

static void full_redraw_cb(struct k_work *work);
K_WORK_DELAYABLE_DEFINE(full_redraw_work, full_redraw_cb);

static void full_redraw_cb(struct k_work *work) {
#if OLED_LAYER_HOLD
    /* ★ 2026-12-27 (手順 573) レイヤーが変わった直後は、1 分ごとの書き直し (いちばん長い書き込み) も待たせる。
     *   TP のほうは、下の oled_tp_hold_wait('f') が見る (読み取りが HOLD_FULL_MS 空くまで) */
    k_mutex_lock(&pending_mutex, K_FOREVER);
    const uint32_t layer_left = oled_layer_hold_left(k_uptime_get_32(), UINT32_MAX);
    k_mutex_unlock(&pending_mutex);

    if (layer_left > 0) {
        k_work_reschedule_for_queue(zmk_display_work_q(), &full_redraw_work, K_MSEC(layer_left));
        return;
    }
#endif
#if OLED_TP_HOLD
    /* ★ 2026-12-15 (手順 488) TP を使っている間は待たせる (1024 バイトで、いちばん長い書き込み) */
    if (screen_ready && status_screen_obj != NULL) {
        const uint32_t wait = oled_tp_hold_wait('f');

        if (wait > 0) {
            k_work_reschedule_for_queue(zmk_display_work_q(), &full_redraw_work, K_MSEC(wait));
            return;
        }
    }
#endif
    if (screen_ready && status_screen_obj != NULL) {
        status_refresh(NULL); /* 状態も今のものに (変わっていなければ何もしない) */
        k_mutex_lock(&pending_mutex, K_FOREVER);
        struct status_state s = pending;
        k_mutex_unlock(&pending_mutex);
        rendered_once = false; /* render がすべての項目を出し直す */
        render(&s);
        lv_obj_invalidate(status_screen_obj); /* 枠なども含めて、画面全体を書く */
        NOTE_DISPLAY_WRITE(); /* ★ 2026-11-27 (手順 296) このあと LVGL が 1024 バイトを I2C で書く */
    }
    k_work_reschedule_for_queue(zmk_display_work_q(), &full_redraw_work, K_MSEC(FULL_REDRAW_MS));
}

/* ★ 2026-12-30 (手順 597) 画面全体を今すぐ書き直す (OLED の初期設定を裏でやり直せたあと。src/display/oled_init.c) */
void split54tp_status_redraw_all(void) {
    k_work_reschedule_for_queue(zmk_display_work_q(), &full_redraw_work, K_NO_WAIT);
}

static void status_refresh(const zmk_event_t *eh) {
    if (!zmk_display_is_initialized()) {
        return;
    }

    struct status_state s = gather_state(eh);

    k_mutex_lock(&pending_mutex, K_FOREVER);
    bool changed = !pending_valid || !state_equal(&s, &pending);
#if OLED_LAYER_HOLD
    if (pending_valid && strcmp(s.layer_name, pending.layer_name) != 0) {
        layer_change_ms = k_uptime_get_32(); /* ★ 2026-12-27 (手順 573) */
        layer_change_on = true;
    }
#endif
    pending = s;
    pending_valid = true;
    k_mutex_unlock(&pending_mutex);

    /* 何も変わっていなければ書き直さない (ふつうの文字のキーでは I2C を使わない) */
    if (changed) {
        k_work_submit_to_queue(zmk_display_work_q(), &render_work);
#if STATUS_SENDS_TO_PERIPHERAL
        sync_request();
#endif
    }
}

static int split54tp_status_listener(const zmk_event_t *eh) {
#if IS_ENABLED(CONFIG_SPLIT54TP_TP_FIX)
    const struct split54tp_tp_fix_done *fev = as_split54tp_tp_fix_done(eh);
    if (fev != NULL) {
        fix_store(fev);
    }
#endif
#if TP_CALIB_SHOWN
    const struct split54tp_tp_calib_done *cev = as_split54tp_tp_calib_done(eh);
    if (cev != NULL) {
        calib_store(cev);
    }
#endif

#if CHG_SHOWN
    /* ★ 2026-11-26 USB の給電が来た / 抜けた → 少し待ってから充電 IC の CHG を読み直す */
    if (as_zmk_usb_conn_state_changed(eh) != NULL) {
        chg_usb_changed();
    }
#endif

#if STATUS_PERIPHERAL
    /* 右と切れたら、届いていた内容は古いので使わない (つながり直すと右が送り直す) */
    const struct zmk_split_peripheral_status_changed *pev = as_zmk_split_peripheral_status_changed(eh);
    if (pev != NULL && !pev->connected) {
        k_mutex_lock(&remote_mutex, K_FOREVER);
        remote_valid = false;
        k_mutex_unlock(&remote_mutex);
    }
#endif

    status_refresh(eh);
    return ZMK_EV_EVENT_BUBBLE;
}

ZMK_LISTENER(split54tp_status, split54tp_status_listener);
#if STATUS_CENTRAL
ZMK_SUBSCRIPTION(split54tp_status, zmk_endpoint_changed);
ZMK_SUBSCRIPTION(split54tp_status, zmk_layer_state_changed);
ZMK_SUBSCRIPTION(split54tp_status, zmk_keycode_state_changed);
#if IS_ENABLED(CONFIG_ZMK_BLE)
ZMK_SUBSCRIPTION(split54tp_status, zmk_ble_active_profile_changed);
#endif
#if IS_ENABLED(CONFIG_ZMK_HID_INDICATORS)
ZMK_SUBSCRIPTION(split54tp_status, zmk_hid_indicators_changed);
#endif
#if TP_SPEED_SHOWN
ZMK_SUBSCRIPTION(split54tp_status, split54tp_tp_speed_changed);
#endif
#endif /* STATUS_CENTRAL */
#if STATUS_PERIPHERAL
ZMK_SUBSCRIPTION(split54tp_status, zmk_split_peripheral_status_changed);
#endif
#if IS_ENABLED(CONFIG_USB_DEVICE_STACK)
ZMK_SUBSCRIPTION(split54tp_status, zmk_usb_conn_state_changed);
#endif
#if IS_ENABLED(CONFIG_ZMK_BATTERY_REPORTING)
ZMK_SUBSCRIPTION(split54tp_status, zmk_battery_state_changed);
#endif
#if IS_ENABLED(CONFIG_SPLIT54TP_TP_FIX)
ZMK_SUBSCRIPTION(split54tp_status, split54tp_tp_fix_done);
#endif
#if TP_CALIB_SHOWN
ZMK_SUBSCRIPTION(split54tp_status, split54tp_tp_calib_done);
#endif

/* ---------------------------------------------------------------- 画面を作る */

static lv_obj_t *make_label(lv_obj_t *parent, const lv_font_t *font) {
    lv_obj_t *label = lv_label_create(parent);
    lv_obj_set_style_text_font(label, font, LV_PART_MAIN);
    lv_label_set_text(label, "");
    return label;
}

/* ZMK 本体の display/main.c が、表示の初期化のときに (表示専用のスレッドで) 1 回だけ呼ぶ */
lv_obj_t *zmk_display_status_screen(void) {
    lv_obj_t *screen = lv_obj_create(NULL);

    /* はみ出してもスクロールさせない (白黒テーマのスクロールバーは右端の太い白線になる) */
    lv_obj_remove_flag(screen, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scrollbar_mode(screen, LV_SCROLLBAR_MODE_OFF);

    /* テーマ (白黒) の色をそのまま使う。ZMK_DISPLAY_INVERT で反転しても合うように */
    color_fg = lv_obj_get_style_text_color(screen, LV_PART_MAIN);
    color_bg = lv_obj_get_style_bg_color(screen, LV_PART_MAIN);

    /* 1 行目 */
    conn_label = make_label(screen, &lv_font_montserrat_12);
    lv_obj_align(conn_label, LV_ALIGN_TOP_LEFT, 0, 0);

    battery_label = make_label(screen, &lv_font_montserrat_12);
    lv_obj_align(battery_label, LV_ALIGN_TOP_RIGHT, 0, 0);

    caps_label = make_label(screen, &lv_font_unscii_8);
    lv_label_set_text(caps_label, "CAPS");
    lv_obj_set_style_pad_left(caps_label, 2, LV_PART_MAIN);
    lv_obj_set_style_pad_right(caps_label, 2, LV_PART_MAIN);
    lv_obj_set_style_pad_top(caps_label, 1, LV_PART_MAIN);
    lv_obj_set_style_pad_bottom(caps_label, 1, LV_PART_MAIN);
    set_inverted(caps_label, true, false);
    lv_obj_align(caps_label, LV_ALIGN_TOP_MID, 0, 1);
    lv_obj_add_flag(caps_label, LV_OBJ_FLAG_HIDDEN);

    /* 接続先 (大きく) とレイヤー名 */
    name_label = make_label(screen, &lv_font_montserrat_26);
    lv_obj_align(name_label, LV_ALIGN_TOP_LEFT, 0, 13);

    layer_label = make_label(screen, &lv_font_montserrat_12);
    lv_obj_align(layer_label, LV_ALIGN_TOP_RIGHT, 0, 26);

#if STATUS_SENDS_TO_PERIPHERAL
    /* 左とつながっていないときだけ出す (レイヤー名の上。文字は y 15〜23 あたり) */
    link_label = make_label(screen, &lv_font_montserrat_12);
    lv_label_set_text(link_label, "L " LV_SYMBOL_CLOSE);
    lv_obj_align(link_label, LV_ALIGN_TOP_RIGHT, 0, 12);
    lv_obj_add_flag(link_label, LV_OBJ_FLAG_HIDDEN);
#endif

    /* 修飾キー 4 つ */
    for (int i = 0; i < MOD_BOX_COUNT; i++) {
        lv_obj_t *box = make_label(screen, &lv_font_unscii_8);
        lv_obj_set_size(box, MOD_BOX_W, MOD_BOX_H);
        lv_obj_set_style_text_align(box, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
        lv_obj_set_style_pad_top(box, 1, LV_PART_MAIN);
        lv_obj_set_pos(box, i * (MOD_BOX_W + MOD_BOX_GAP), MOD_BOX_Y);
        set_inverted(box, false, true);
        mod_labels[i] = box;
    }

    /* TP の感度 */
    tp_label = make_label(screen, &lv_font_unscii_8);
    lv_obj_set_pos(tp_label, 0, TP_Y);

    /* ★ 2026-11-11 TP 復旧のキーの 2 行目 (修飾キーの段。y 45〜53)。ふだんは隠す */
    diag_label = make_label(screen, &lv_font_unscii_8);
    lv_obj_set_pos(diag_label, 0, MOD_BOX_Y + 1);
    lv_obj_add_flag(diag_label, LV_OBJ_FLAG_HIDDEN);

    screen_ready = true;
    status_screen_obj = screen; /* ★ 2026-11-21 */

    struct status_state s = gather_state(NULL);
    k_mutex_lock(&pending_mutex, K_FOREVER);
    pending = s;
    pending_valid = true;
    k_mutex_unlock(&pending_mutex);
    render(&s);

    /* ★ 2026-11-21 画面全体の書き直しを始める (左右とも)
     * ★ 2026-12-13 (手順 434、試し B) OLED_QUIET では始めない (I2C で 1024 バイトを 1 分ごとに書くのを止める) */
#if !OLED_QUIET
    k_work_reschedule_for_queue(zmk_display_work_q(), &full_redraw_work, K_MSEC(FULL_REDRAW_MS));
#endif

    split54tp_oled_init_late_start(); /* ★ 2026-12-30 (手順 597) 起動のときに初期設定ができていなければ、裏でやり直す */

#if CHG_SHOWN
    /* ★ 2026-11-26 充電の状態を読み始める (USB の給電中だけ CHG_POLL_MS ごと) */
    chg_init();
#endif

#if STATUS_SENDS_TO_PERIPHERAL
    /* 起動のときは、左がもうつながっているかもしれないので送っておく */
    sync_resend_soon();
    /* ★ 2026-11-15 1 分ごとの送り直しを始める */
    k_work_reschedule_for_queue(zmk_display_work_q(), &sync_periodic_work,
                                K_MSEC(SYNC_PERIODIC_MS));
#endif

    return screen;
}

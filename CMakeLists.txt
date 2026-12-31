# split54tp 用の自作機能 (2026-11-04)
#   zephyr/module.yml の cmake: . でここが読まれる。
#   GitHub Actions では zephyr/module.yml があると -DZMK_EXTRA_MODULES にこのリポジトリが渡される
#   (zmkfirmware/zmk の .github/workflows/build-user-config.yml)。

# ★ 2026-11-14 取り込んだ LPPS のドライバ (zmk-driver-lpps 7a4a67c をもとに手を入れたもの。上流は CONFIG_LPPS=n で外す)。左右とも
#   ライセンスは src/pointing/lpps.c の先頭と src/pointing/lpps.LICENSE.txt
target_sources_ifdef(CONFIG_SPLIT54TP_LPPS app PRIVATE src/pointing/lpps.c)
# ★ 2026-12-02 (手順 337) LPPS の I2C を使う作業の列 (CONFIG_SPLIT54TP_LPPS_OWN_WORK_QUEUE=n なら system work queue を返すだけ)
target_sources_ifdef(CONFIG_SPLIT54TP_LPPS app PRIVATE src/pointing/lpps_wq.c)

# ★ 2026-11-23 ゴーストを捨てる charlieplex のキースキャン (ZMK 641514a の kscan_gpio_charlieplex.c をもとに手を入れたもの)。左右とも
#   判定は include/split54tp/charlieplex_ghost.h。keyboard-project/docs/rev7-修正計画.md 手順 276
target_sources_ifdef(CONFIG_SPLIT54TP_KSCAN_CHARLIEPLEX app PRIVATE src/kscan/kscan_charlieplex_noghost.c)

# 押した側の LPPS を校正する behavior。ペリフェラル (左) でも実行されるので左右ともコンパイルする
target_sources_ifdef(CONFIG_SPLIT54TP_TP_CALIB_LOCAL app PRIVATE src/behaviors/behavior_tp_calib_local.c)

# ★ 2026-11-11 TP 復旧のキー (試し)。押した側の LPPS を読み直す。これも左右とも
target_sources_ifdef(CONFIG_SPLIT54TP_TP_FIX app PRIVATE src/behaviors/behavior_tp_fix.c)
# ★ 2026-11-11 ZMK が「操作」と数えるもの (キー・ホイール・入力) の数。TP 復旧のキーで OLED に出す (確認用)
target_sources_ifdef(CONFIG_SPLIT54TP_TP_FIX app PRIVATE src/display/activity_count.c)

# ★ 2026-12-14 (keyboard-project/docs/rev7-修正計画.md 手順 457、作者の構成) 上流のドライバ (CONFIG_LPPS=y) のときの
#   TP 校正 (&tpcalib、上流の校正を押した側で頼む) と TP 復旧 (&tpfix、何もしない) の受け口。左右とも
target_sources_ifdef(CONFIG_SPLIT54TP_TP_KEYS_UPSTREAM app PRIVATE
    src/behaviors/behavior_tp_calib_upstream.c
    src/behaviors/behavior_tp_fix_upstream.c
)

# ★ 2026-11-11 LPPS の読み直し (TP 復旧のキーが使う) と、止まったときの自動の読み直し。LPPS がある半身で左右とも
target_sources_ifdef(CONFIG_SPLIT54TP_LPPS_RESCUE app PRIVATE src/pointing/lpps_rescue.c)
# ★ 2026-12-13 TP の記録。本体に記録して、USB で Mac から読み出す (keyboard-project/docs/rev7-修正計画.md 手順 440)
target_sources_ifdef(CONFIG_SPLIT54TP_TPLOG app PRIVATE src/pointing/tplog.c)
# ★ 2026-12-31 止まった場所の見張り (右だけ。keyboard-project/docs/rev7-修正計画.md 手順 609)
#   --wrap: ZMK の app/src/hog.c などが呼ぶ bt_gatt_notify_cb を、stuck_watch.c の __wrap_bt_gatt_notify_cb に向ける (時間と結果を数えて、
#   そのまま元の関数を呼ぶ)。書き方は Zephyr 4.1 の tests/bsim/bluetooth/host/iso/frag/CMakeLists.txt と同じ
if (CONFIG_SPLIT54TP_STUCK_WATCH)
    target_sources(app PRIVATE src/stuck_watch.c)
    target_link_options(app PUBLIC -Wl,--wrap=bt_gatt_notify_cb)
endif()

# 自作の宣言 (include/split54tp/)。★ 2026-11-09 左の画面でも使うので左右とも
target_include_directories(app PRIVATE ${CMAKE_CURRENT_LIST_DIR}/include)

# 感度の変更はキーマップと左右のスティックの受信があるセントラル (右) だけ
if ((NOT CONFIG_ZMK_SPLIT) OR CONFIG_ZMK_SPLIT_ROLE_CENTRAL)
    target_sources_ifdef(CONFIG_SPLIT54TP_TP_SPEED app PRIVATE
        src/pointing/input_processor_tp_speed.c
        src/behaviors/behavior_tp_speed.c
    )
    # ★ 2026-11-11 スティックのドリフトを捨てる「門」(左右のスティックの受信がある右だけ)
    target_sources_ifdef(CONFIG_SPLIT54TP_TP_DRIFT app PRIVATE src/pointing/input_processor_tp_drift.c)
    # ★ 2026-12-05 エンコーダの慣性スクロール (&msc の受け口がある右だけ。keyboard-project/docs/rev7-修正計画.md 手順 352)
    target_sources_ifdef(CONFIG_SPLIT54TP_SCROLL_INERTIA app PRIVATE src/pointing/input_processor_scroll_inertia.c)
    # ★ 2026-12-05 ホイールの目盛りを 1 つずつに分けて送る (手順 362)
    target_sources_ifdef(CONFIG_SPLIT54TP_WHEEL_SPREAD app PRIVATE src/pointing/input_processor_wheel_spread.c)
    # ★ 2026-11-15 BT のプロファイルごとに OS のレイヤーを合わせる (キーマップがある右だけ)
    # ★ 2026-12-01 接続先 (BT の番号 / USB) ごとに OS を覚える + OS を選ぶ behavior (&os_sel)。手順 324
    target_sources_ifdef(CONFIG_SPLIT54TP_OS_LAYERS app PRIVATE
        src/os_layers.c
        src/behaviors/behavior_os_select.c
    )
endif()

# ★ 2026-11-08 OLED の自作の画面 (接続先・レイヤー・修飾キー・Caps Lock・TP の感度)。
#   左右の .conf の CONFIG_ZMK_DISPLAY_STATUS_SCREEN_CUSTOM=y のときだけ。
# ★ 2026-11-09 左にも出す。右は自分で状態を集めて左へ送り、左は受け口 (behavior_oled_sync.c) で受ける
if (CONFIG_ZMK_DISPLAY AND CONFIG_ZMK_DISPLAY_STATUS_SCREEN_CUSTOM)
    target_sources(app PRIVATE src/display/status_screen.c)
    # ★ 2026-12-30 OLED の初期設定を、できるまでやり直す (左右とも。.overlay の zephyr,deferred-init と組。手順 597)
    target_sources(app PRIVATE src/display/oled_init.c)
    if (CONFIG_ZMK_SPLIT AND NOT CONFIG_ZMK_SPLIT_ROLE_CENTRAL)
        target_sources(app PRIVATE src/behaviors/behavior_oled_sync.c)
    endif()
endif()

# ★ 2026-11-29 USB の給電中は OLED を消さない (左右とも。keyboard-project/docs/rev7-修正計画.md 手順 306)
if (CONFIG_ZMK_DISPLAY AND CONFIG_ZMK_DISPLAY_BLANK_ON_IDLE AND CONFIG_USB_DEVICE_STACK)
    target_sources(app PRIVATE src/display/oled_usb_awake.c)
endif()

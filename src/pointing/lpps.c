/*
 * Copyright 2025 sekigon-gonnoc
 * SPDX-License-Identifier: GPL-2.0 or later
 */

/*
 * split54tp: LPPS のドライバ (zmk-driver-lpps を取り込んで手を入れたもの)
 *
 *   取り込み元: https://github.com/sekigon-gonnoc/zmk-driver-lpps の src/lpps.c (コミット 7a4a67c)
 *   ライセンス: このファイルの先頭の表示 (GPL-2.0 or later) のまま。リポジトリの LICENSE は MIT。
 *     どちらが優先かは不明なので、条件の厳しい GPL に合わせて、元の表示を残し、変えた所と日付を書く。
 *     詳しくは src/pointing/lpps.LICENSE.txt。
 *   上流のドライバは config/split54tp.conf の CONFIG_LPPS=n でビルドから外し、こちらを CONFIG_SPLIT54TP_LPPS で使う。
 *   devicetree の compatible "lpps" と、その binding (上流の dts/bindings/lpps-calibration.yaml) はそのまま使う。
 *
 * ★ 2026-11-14 変えた所 (split54tp, keyboard-project/docs/rev7-修正計画.md 手順 204・205)
 *   1. 差し引く形 (dead-zone) をここで行い、X も Y も 0 になった読み取りは入力の知らせを出さない。
 *      背景: ZMK は値が 0 の知らせも「操作」と数え (app/src/activity.c)、Mac へ動き 0 のマウスの報告も送る
 *      (app/src/pointing/input_listener.c)。読み直しや小さなドリフトのたびに知らせが出て、キーボードも Mac も眠らなかった。
 *      引く量は CONFIG_SPLIT54TP_LPPS_DEAD_ZONE (左 2 = 既定 / 右 6 = split54tp_right.conf)。
 *      右の input processor (tp_drift_l / tp_drift_r) の dead-zone は 0 にした (二重に引かないように)。
 *   2. 3 バイトの読み取りに失敗しても、バスを閉じる 1 バイトの読み取りを行う (元は飛ばしていた)。
 *      LPPS が合図 (MOTION) を出さなくなる原因の候補 (手順 166)。未確認。
 *   3. 読み取りのたびに生の値を split54tp の口に渡す (引く前の値。OLED の V / Z / M と、TP 校正のドリフトの判定に使う)。
 *      校正 (レジスタ 0x04 への書き込み) のあとにも結果を渡す (校正のキーの OLED の表示に使う)。
 *   4. 読み取りの前に、受け取る配列を 0 にした (失敗したときのログに古い値が出ないように)。
 *
 * ★ 2026-11-15 変えた所 (keyboard-project/docs/rev7-修正計画.md 手順 209)
 *   5. 差し引く形を「X / Y 別々」から「力の大きさ (X と Y を合わせた長さ)」に変えた。向きはそのまま。
 *      ユーザー: 「円を描くように操作したのに四角になる」。X / Y 別々に引くと、横に近い向きでは縦の力が 0 になり
 *      真横にだけ動く (縦も同じ) ので、円の上下左右が平らになっていた。
 *      長さ m = √(x² + y²) から CONFIG_SPLIT54TP_LPPS_DEAD_ZONE を引き、x / y を (m − 引く量) / m 倍する。
 *      割り算の端数は次の読み取りへ繰り越す (ゆっくり動かしたときに動きが消えないように。止まったら捨てる)。
 *   6. 止まっている状態から動き始めるときは、引く量を超えた読み取りが CONFIG_SPLIT54TP_LPPS_START_READS 回
 *      続いてから知らせる (1 回だけ跳ねた値を捨てる)。間が LPPS_START_GAP_MS より空いたら数え直す。
 *      実測 (手順 208・209): 触らずに 3 分で左は最大 31 / 8 の値がときどき出て、Mac へ動きを送り続け、画面が消えなかった。
 *      動かしている間の読み取りは 1 秒に約 140 回 (右、3 秒で 419 回) なので、3 回で約 0.02 秒の遅れ。
 *
 * ★ 2026-11-15 (2 回目) 変えた所 (手順 211)
 *   7. 止まっているときの 0 の位置 (基準) を、ゆっくり自動で合わせ直す。
 *      実測 (手順 210): 5・6 のあとも、触らずに 3 分で右は最大 10 の値が 6 を超えて 3 回以上続き、約 20 回 Mac へ動きを送った
 *      (右の OLED が点き、Mac の画面も消えなかった)。1 回だけの跳ねではなく、ゆっくりしたずれも混じる。
 *      止まっているときの読み取りは 1 秒に約 18 回 (右、10 秒で 176 回)、動かしているときは約 140 回。
 *      やり方: 基準からの力の大きさが LPPS_BASE_TRACK_MAX (引く量の 2 倍、右左とも 12) 以下のとき、
 *      基準を今の値へ寄せる (引く量以下 = 止まっているときは時定数 4 秒、それを超えて 12 以下は 60 秒でゆっくり)。
 *      引く量・動き始めの判定・知らせる値は、基準を引いた値で行う。
 *      ゆっくりしたずれは基準が追いかけるので、引く量を超えにくくなる。12 を超えて押したときは合わせ直さない。
 *      欠点: 力 7〜12 の弱い力で押し続けると、だんだん遅くなる (手元の計算で、力 9 を 3 秒で約 1 割)。
 *      止まっているときに急に 10 ほどずれると、基準が追いつくまでの 30 秒ほど、少しずつ動く。
 *      止まっているときの読み取りは、左も 1 秒に約 17 回 (10 秒で 165 回)。
 *      校正 (レジスタ 0x04) を書いたら、LPPS の 0 が変わるので基準を 0 に戻す。
 *
 * ★ 2026-11-15 (3 回目) 変えた所 (手順 214)
 *   8. 速さの曲線に「弱い力の幅の中は同じ速さ」の平らな所を入れた (CONFIG_SPLIT54TP_LPPS_PLATEAU、既定 6)。
 *      ユーザー: 「弱い力では動き始めはいい感じだが、途中で急に速くなることがある。スムーズとは言えない」。
 *      前は引いたあとの力にそのまま比例していたので、弱い力ほど指の力の揺れで速さが大きく変わった (力 8 → 10 で 2 → 4)。
 *      TrackPoint の考え方 (IBM の Rutledge・Selker): 弱い力の広い幅を、一定のごく遅い速さに対応させる ("dead slow" の平らな所)。
 *      ここでは、引く量を超えて 1 までは 0 → 1、そこから平らな幅 6 の間は 1 (1 回の読み取りで 1 = 1 秒に約 140)、
 *      その先は前と同じ傾きで速くなる (前より平らな幅の分だけ遅い。強く押したときの速さは感度で上げられる)。
 *
 * ★ 2026-11-18 変えた所 (手順 232)
 *   9. 読み取りのあと MOTION が CONFIG_SPLIT54TP_LPPS_STUCK_MS (既定 10) たっても Low のままなら、もう一度読む
 *      (lpps_irq_reenable_work_handler)。上流は High に戻るまで割り込みを入れずに待つだけなので、
 *      High の間を見逃すと、LPPS は読まれるのを、ドライバは High を待ち続けて止まる見込み (未確認)。
 *      ユーザー: 「突然 TP カーソルが止まる (特に右)。TP 復旧でだいたい戻る」。そのときの表示は「L>H ok」。
 *
 * ★ 2026-11-27 変えた所 (手順 293)
 *  10. 使っている間の見回り (lpps_watch_work_handler)。押している (引く量を超えた) 読み取りから
 *      CONFIG_SPLIT54TP_LPPS_WATCH_WINDOW_MS (既定 5 秒) の間、CONFIG_SPLIT54TP_LPPS_WATCH_MS (既定 20ms) ごとに見る。
 *      ユーザー: 「よく止まる。止まると数秒カーソルが動かず、そのあと一応また動く」。9 のあとも続いた (手順 280)。
 *      止まったときに戻す道が、ここまでは 9 (読んだ直後の 10ms) と、lpps_rescue.c の 2 秒の読み直ししかなく、
 *      9 で拾えない止まり方は最短でも 2 秒止まっていた。
 *      L: 割り込みを入れて待っているのに MOTION が Low のまま、続けて 2 回見えた (その間にドライバの読み取りなし)
 *         → 合図の取りこぼしとみて、ドライバに読ませる (値も使う)。約 20〜40ms で戻る見込み。
 *         どこも待っていない (割り込みも 9 の見回りも読み取りの予約もない。起きないはず) ときも、待ち直させて L に数える。
 *      H: 割り込みを入れて待っていて MOTION が High のまま、CONFIG_SPLIT54TP_LPPS_WATCH_REREAD_MS (既定 250ms) 読み取りがない
 *         → LPPS が合図を出さなくなったとみて、TP 復旧と同じ読み直しをする (値は捨てる。手順 168 では、これで戻った)。
 *         LPPS の README では I2C で話せるのは MOTION が Low のときなので、High で読むと失敗する (-5) ことがある → E に数える。
 *         戻らなければ、窓の間は 250ms ごとに読み直す。窓が過ぎたら、前と同じ 2 秒の読み直し (lpps_rescue.c) だけになる。
 *         最後に読めた値が「離していた」(引く量以下) なら、待つのは 4 倍 (1 秒)。手を離したあとは LPPS の読み取りが
 *         間遠くなる (手順 211・213) ので、止まっていないのに読み直さないように。
 *      置いている間は見回らない (電池は前とほぼ同じ。使っている間は、もともと 1 秒に約 140 回読んでいる)。
 *      数 (L / H / E) は TP 復旧の表示の 2 行目に出す (src/pointing/lpps_rescue.c → src/display/status_screen.c)。
 *      https://github.com/sekigon-gonnoc/low-power-pointing-stick
 *
 * ★ 2026-11-27 (2 回目) 変えた所 (手順 296、診断だけ。動きは 10 と同じ)
 *  11. 実機 (手順 295): 10 秒以上止まり、そのときの表示は L0 H50 E19 A0 / H>H ok → 止まり方は H (LPPS が合図を出さない) で、
 *      H の読み直しでは戻らなかった。次を決めるため、次を数えて TP 復旧の表示に出す (src/pointing/lpps_rescue.c):
 *      ・動かしている途中に止まった回数 (H の読み直しを始めた回数) と、そのうち H の読み直しの直後 (50ms 以内) に戻った回数
 *      ・止まっていた長さの最長 (続いている止まりも含む)
 *      ・H の読み直しで読めた値の大きさの最大 (止まっている間も LPPS が力を測っているか。測っていれば、読んで動かせるかもしれない)
 *      ・H の読み直し 1 回 (3 バイト + 閉じる 1 バイト) にかかった時間の最長 (2026-10-03 の確かめでは、High のときに話しかけると
 *        LPPS が SCL を押さえる。失敗するまで押さえると、その間 system work queue と I2C が止まる)
 *      ・止まりの始まりと、OLED への書き込み (src/display/status_screen.c) の近さの最小 (OLED の書き込みがきっかけかを見る)
 *
 * ★ 2026-11-30 変えた所 (手順 323、診断の版 2。動きは 10 と同じ)
 *  12. 実機 (手順 319・321): `S7 X127 D16 E35` / `N7/1 T999`、`S7 X127 D11 E119` / `N68/25`。X127 (8 ビットの上限) が 2 回続いたが、
 *      「強く押して値が上限に張り付くと合図が止まる」のか「止まったので強く押した」のかが分けられなかった。また、止まりは
 *      ドライバの読み取り 1 回で終わる (値は見ない) ので、H を押して戻ったのかも分からなかった (手順 322)。そこで:
 *      ・止まる直前に読めた生の値の大きさ P (max(|x|, |y|)) を、止まりの始まりと一緒に渡す (last_mag)
 *      ・止まりを閉じるのを、読み取りの前から、読んだ結果を見たあと (lpps_watch_stall_close) に移し、終わり方を渡す:
 *        r = 読めて離していた (引く量以下) / p = 読めて押していた / f = 読み取りが失敗した / s = PM の suspend
 *        (h = 成功した読み直しの直後は lpps_rescue.c が決める。見回りの H の読み直しの成功は split54tp_lpps_note_reread で知らせる)
 *      数え方と表示は src/pointing/lpps_rescue.c と src/display/status_screen.c。
 *
 * ★ 2026-12-01 変えた所 (手順 327)
 *  13. 見回りの H で読み直すかを CONFIG_SPLIT54TP_LPPS_WATCH_HIGH_REREAD で選べるようにした (y = 10 と同じ / n = 止まりを数えるだけ)。
 *      実機 (手順 325): 1 秒以上の止まり 4 回 (終わり方は p 2・r 2) のどれも、読み直しの直後 (h) には戻らず、
 *      数秒〜9 秒たって LPPS が自分で合図を出し直して終わった。止まっている最中に TP 復旧で読み直しても (成功)、直後には戻らなかった。
 *      High のときの読み直しは、失敗すると 1 回で最大約 1 秒 I2C と system work queue を止める (手順 319 の T999)。
 *      読み直しが止まりを長くしているかを比べるため、config/split54tp.conf で n にした。L (合図の取りこぼし) の見回り、
 *      止まりの数え方、2 秒の読み直し (lpps_rescue.c)、TP 復旧は変えていない。
 *      (2026-12-02 手順 335・336: n では止まりの多くが 1 秒以上に延びたので、y に戻した)
 *
 * ★ 2026-12-02 変えた所 (手順 337、根本対策 B)
 *  14. ドライバの作業 (motion_work・irq_reenable_work・watch_work) を、system work queue ではなく LPPS 専用の列
 *      (src/pointing/lpps_wq.c、split54tp_lpps_work_q()) に出す。LPPS が SCL を押さえると I2C は 1 回の読み取りで最大約 1 秒待ち
 *      (手順 319)、そのあいだ同じ system work queue のキーの読み取りが止まって、キーがくり返された見込み (手順 307・337)。
 *      列が別のスレッドになったので、PM の suspend (ZMK の眠り。system work queue で呼ばれる) と同時に動くことがある。
 *      そこで suspend は、先に印 (suspended) を立てて新しく始まる作業を止め (どの作業も最初に見て、何もせずに戻る。割り込みも入れない)、
 *      動いている作業が終わるのを待ってから (k_work_cancel_sync)、割り込みと線を切る。resume で印を下ろす。
 *      読み取りの中身・見回り・止まりの数え方は変えていない。CONFIG_SPLIT54TP_LPPS_OWN_WORK_QUEUE=n で前と同じ列に戻る。
 *
 * ★ 2026-12-08 変えた所 (手順 374。案 1 = 手順 351・373)
 *  15. 押している間は基準 (7.) を動かさない。基準を寄せるのは、離している (引く量以下) 読み取りが続き、
 *      最後に引く量を超えてから LPPS_BASE_HOLD_MS (0.5 秒) たったときだけ (時定数 4 秒は前と同じ)。
 *      引く量を超えて 12 以下のときに 60 秒でゆっくり寄せるのはやめた。
 *      ユーザー: 「ゆっくりスクロールで、数秒押し続けたあと止まる」(手順 351・352)、「Windows でスクロールの端まで行くと止まる」(手順 372)、
 *      「右が止まったとき右をいくら触っても動かないが、左を少し触ると右が動く」(手順 373)。
 *      計算 (手順 373): 弱い力で長く押すと基準が押した向きへ寄り、そのあと軽く触っても基準から見た力が引く量以下で動かない。
 *      動かない間は基準が 4 秒で触っている位置へ寄るので、触り続けるほど動かない。左を触りに行く = 右から指が離れる → 基準が戻る。
 *      力 7 前後で ±1 揺れる押しでは、揺れて引く量以下になった読み取りで基準が 4 秒の速さで寄り、約 3 秒で止まった。
 *      欠点: 触っていないのに 0 の位置が急に 7 以上ずれたまま残ると、追いつかずに動き続ける (前は 30 秒ほどで追いついた)。
 *      手元の計算 (ホストの C、止まっているときの読み取り 1 秒に 18 回): ずれ 8 で前は約 24 秒で追いつき (送った動き 226)、
 *      今は追いつかない (2 分で 2180)。ずれ 6 以下は前と同じく追いつく (約 8 秒)。
 *      そのときは設定レイヤーの TP 校正 (&tpcalib、behavior_tp_calib_local.c。値が来続けるので校正され、基準も 0 に戻る) で直す。
 *      どれくらい起きるかは不明。
 *
 * ★ 2026-12-09 変えた所 (手順 386。案 A = 手順 383・385。試し)
 *  16. 止まっている間も読みに行き、読めた値を使う (lpps_stall_poll_use)。CONFIG_SPLIT54TP_LPPS_STALL_POLL_MS = 0 なら前と同じ。
 *      ユーザー: 「止まった長さは数秒以上。自然に戻る。スクロールで多い」「単純なカーソル移動でも止まった」(手順 383・384)。
 *      実機 (手順 385、右の TP 復旧の表示 K5 U0 r0p5h0 / H! G0 S7p P7 N23): 1 秒以上の止まり 5 回は、どれも押したまま LPPS が
 *      自分で合図を出し直して戻り (p5・h0)、最長 7 秒台、その直前の力は 7 (弱い)。見回りの読み直しでは 100 以上の値が返っていた
 *      (X が省かれた) → 止まっている間も LPPS は値を返しているが、今までは捨てていた。
 *      見回りの H (10.) で読み直した値を、次のときは捨てずにドライバの読み取りと同じに使い (lpps_filter → 入力の知らせ)、
 *      続けて CONFIG_SPLIT54TP_LPPS_STALL_POLL_MS (既定 7ms = ふだん動かしている間の読み取りと同じ約 140 回/秒。速さが同じになる) ごとに読む:
 *        ・数えている止まりの途中 (in_stall)、または、読めた値が引く量を超えていた (離していたあとに押したのに合図が来ない → 止まりの始まりとして数える)
 *      使わない (ふだんの読み直しの間隔に戻す) のは:
 *        ・|x| か |y| が CONFIG_SPLIT54TP_LPPS_STALL_POLL_MAX (既定 80) を超える (ふだんの最大は 61〜64。手順 319・321 の 127 のような値は疑う)
 *        ・押している値 (引く量を超える) が CONFIG_SPLIT54TP_LPPS_STALL_POLL_SAME_MS (既定 300ms) 少しも変わらない (x・y・z の 3 つとも)
 *          (古い値が返り続けているおそれ。離しても動き続けるのを防ぐ。値が変わればまた使う)
 *        ・読み取りの失敗が LPPS_STALL_POLL_FAIL_MAX (8) 回続いた、または失敗 1 回に 50ms 以上かかった (SCL を押さえられた見込み)
 *      合図が来て (MOTION が Low) ドライバが読めたら、止まりを閉じて (lpps_watch_stall_close) ふだんに戻る。
 *      診断の数の意味は変えない: 止まりの長さ S・終わり方は「LPPS が合図を出さなかった長さ」のまま。G (最後に読めてから) と
 *      Z / M / V は、合図で読んだ分だけ (ここで読んだ値は split54tp_lpps_raw_rescue に渡さない)。
 *      h (読み直しの直後に戻った) は、止まりを見つけた最初の読み直しだけで判定する (続けて読む分は数えない)。X には、ここで読んだ値も入る。
 *      危うい所 (未確認): 返る値が本当の力でない (古い・でたらめ) と、勝手に動く・跳ねる。High のときの読み取りは失敗することがあり
 *      (手順 295 で 50 回中 19 回)、1 回で最大約 1 秒 I2C を待つ (キーの読み取りは手順 337 で別の列なので止まらない見込み)。
 *      読みに行く回数が増えることで LPPS の中に何が起きるかは不明。
 *      ★ 同日 (手順 387・388) 書き込んですぐ 7 秒止まった (K1 r1p0h0 X63 / H G0 S7r P12 N2)。値を使えたかが表示で分からないので、
 *      使った・変わった・同じで使わない・大きすぎ・失敗でやめた、を数えて (LPPS_POLL_NOTE → src/pointing/lpps_rescue.c)、
 *      TP 復旧の表示の 2 ページ目に出す (src/display/status_screen.c)。動きは変えていない。
 *
 * ★ 2026-12-10 変えた所 (手順 406。診断の版 4 と案 Q = 手順 404・405)
 *  17. 動かし始めの止まりを数え (lpps_start_stall_seen)、見つけたら短い間隔で読み直す。CONFIG_SPLIT54TP_LPPS_START_STALL = n なら前と同じ。
 *      ユーザー (手順 404・405): 右で 4〜5 秒止まったのに、その間を含む数が K0・S0p だった。「動かし始めから動かなかったように思います」
 *      「キーは打てた」。11. の止まりは、最後に読めた値が押していたとき (last_read_active) だけ数えるので、指を離していたあとに
 *      押し始めて LPPS が最初から合図を出さないと数えない (見回りも、最後に押してから 5 秒で止まる)。
 *      見回りの離したあとの読み直し (10. の H、CONFIG_SPLIT54TP_LPPS_WATCH_REREAD_RELEASED_MS ごと) と、2 秒ごとの自動の読み直し
 *      (src/pointing/lpps_rescue.c の keepalive → split54tp_lpps_seen_while_high) で、MOTION が High なのに押している値
 *      (lpps_filter と同じく基準を引いた力の大きさが引く量を超え、|x| と |y| が CONFIG_SPLIT54TP_LPPS_START_STALL_MAX 以下) が
 *      読めたら、「動かし始めの止まり」を始める (診断の版 4)。終わりは:
 *        ・ドライバが読めた ('p' = 押していた / 'r' = 離していた。成功した読み直しから 50ms 以内なら lpps_rescue.c が 'h' にする)
 *        ・ドライバの読み取りが失敗した ('f')・PM の suspend ('s')
 *        ・読み直しで離している値が読めた ('n' = LPPS は最後まで合図を出さなかった)
 *        ・見つけてから LPPS_START_STALL_GIVEUP_MS (30 秒) たった ('z'。古い押している値が返り続けるとき、長さが延び続けないように)
 *      長さは見つけてからなので、本当の止まりより短い (押し始めから見つけるまで、最大で 1 秒か 2 秒)。
 *      案 Q: 見つけたら CONFIG_SPLIT54TP_LPPS_START_STALL_FAST_MS (既定 5 秒) の間、押している途中の止まりと同じ間隔
 *      (CONFIG_SPLIT54TP_LPPS_WATCH_REREAD_MS、今は 100ms) で読み直す (見回りが止まっていれば動かす)。読んだ値は捨てる。
 *      この読み直しは、診断の版 3 の数では「押している途中」(p) に入れる。0 なら数えるだけ。
 *      押している途中の止まりは、読み直しを 250 → 100ms にしたら最長 6〜9 秒台 → 1 秒台になった (手順 394・399・402)。
 *      ただし読み直しの直後に戻ったことはなく (h0)、効く仕組みは不明。動かし始めの止まりにも効くかは不明。
 *
 * ★ 2026-12-18 変えた所 (keyboard-project/docs/rev7-修正計画.md 手順 543)
 *  18. 眠っている間 (ZMK が ACTIVE でない間) は、動き始めを厳しくする (lpps_filter。CONFIG_SPLIT54TP_LPPS_IDLE_START_MIN = 0 なら前と同じ)。
 *      手順 542: 左は眠って OLED を消した 3〜50 秒後に、さわっていないのに 31 が 1 回出て、約 4 秒後の読み直しで 6〜9 の値が続き、
 *      知らせが出て起きていた (約 5.5 分おき)。ZMK の activity.c は、どの入力機器の知らせも「操作」と数えて ACTIVE に戻す。
 *
 * ★ 2026-12-27 変えた所 (keyboard-project/docs/rev7-修正計画.md 手順 568)
 *  19. スクロールの間は、動き出したあと力が引く量以下に落ちても、すぐには止めない (lpps_filter の hold。
 *      CONFIG_SPLIT54TP_LPPS_HOLD_MIN = 0 なら前と同じ)。力が HOLD_MIN より大きく、最後に引く量を超えてから HOLD_MS たっていない間だけ、
 *      読めた値をそのまま知らせ続ける。効くのは CONFIG_SPLIT54TP_LPPS_HOLD_LAYERS のレイヤーが有効なときだけ
 *      (HOLD_SKIP_LAYERS のレイヤーが重なっていれば効かない = ドラッグはカーソルの動き)。カーソルの動きは今までどおり。
 *      手順 567: L2 で弱く倒してスクロールすると、力が引く量 6 の境目を行き来して、約 80 秒の間に 50 回切れた (49 回は 0.5 秒未満)。
 *
 * ★ 2026-12-28 変えた所 (keyboard-project/docs/rev7-修正計画.md 手順 581)
 *  20. 読み取り 1 回ごとの受け渡しの時間を記録に渡す (CONFIG_SPLIT54TP_TPLOG があるときだけ。src/pointing/tplog.c の H・#HS)。
 *      割り込みから読み始めまで・3 バイト・3 バイトの終わりから閉じる 1 バイトまでの間・閉じる 1 バイトの時間と、閉じる 1 バイトの
 *      直前と直後の MOTION、結果。閉じる 1 バイトは今まで結果を見ていなかった (上流も同じ)。読む順番・回数は変えていない。
 *      手順 577・578: 押している途中に、直前の 3 バイトは読めているのに LPPS が次の合図を出さない。記録に無いのは閉じる 1 バイトだけ。
 *  21. 動きを知らせている途中で、MOTION が High のまま CONFIG_SPLIT54TP_LPPS_EARLY_REREAD_MS たっても読み取りがなければ、1 回だけ
 *      読んで LPPS を起こす (0 = しない = 前と同じ)。値は捨てる。1 つの止まりで 1 回だけ。読めたら、2 秒ごとの読み直しは
 *      そこから 2 秒あとにずらす (src/pointing/lpps_rescue.c の split54tp_lpps_early_reread)。
 *      手順 577: 3.73 秒の止まり 35 回のうち 33 回は、2 秒ごとの読み直しの約 1.73 秒後に戻っていた → 早く読めば早く戻る見込み。
 *      「動きを知らせている途中」= 引く量を超えた読み取りが CONFIG_SPLIT54TP_LPPS_START_READS 回以上続いたあと。さわっていないのに
 *      出る変な値 (31・63・127) は 1 回だけのことが多く、これで外れる。直前の値がちょうど 31・63・127 のときも読まない。
 */

#include <stdint.h>
#include <stdlib.h>

#include <zephyr/device.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/i2c.h>
#include <zephyr/input/input.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/pm/device.h>
#include <zephyr/pm/device_runtime.h>
#include <zephyr/sys/util.h>
#include <zephyr/sys/atomic.h>

#include <split54tp/lpps_raw.h> /* ★ 2026-11-14 */
#include <split54tp/lpps_wq.h>  /* ★ 2026-12-02 (手順 337) */
#include <split54tp/tplog.h>    /* ★ 2026-12-13 (手順 440) TP の記録 (n なら何もしない) */
#if CONFIG_SPLIT54TP_LPPS_IDLE_START_MIN > 0
#include <zmk/activity.h> /* ★ 2026-12-18 (手順 543) 眠っている間の動き始め (lpps_filter) */
#endif
/* ★ 2026-12-27 (手順 568、変えた所 19) スクロールの間は、弱くなってもすぐに止めない (右 = セントラルだけ。レイヤーの状態を見るため) */
#define LPPS_HOLD (CONFIG_SPLIT54TP_LPPS_HOLD_MIN > 0)
#if LPPS_HOLD
#include <zmk/keymap.h>
#endif

LOG_MODULE_REGISTER(lpps, CONFIG_ZMK_LOG_LEVEL);

/* ★ 2026-12-02 (手順 337、変えた所 14) ドライバの作業を出す列 (LPPS 専用。n なら system work queue) */
#define LPPS_WQ split54tp_lpps_work_q()

#define DT_DRV_COMPAT lpps

#if DT_HAS_COMPAT_STATUS_OKAY(DT_DRV_COMPAT)

/* ★ 2026-11-27 (手順 293) 使っている間の見回り (変えた所 10)。CONFIG_SPLIT54TP_LPPS_WATCH_MS = 0 なら入れない (前と同じ) */
#if CONFIG_SPLIT54TP_LPPS_WATCH_MS > 0
#define LPPS_WATCH 1
#else
#define LPPS_WATCH 0
#endif

/* ★ 2026-12-09 (手順 386、変えた所 16) 止まっている間も読みに行き、値を使う。見回り (10.) と、その H の読み直し (13. の y) があるときだけ。
 *   Kconfig の項目は SPLIT54TP_LPPS_WATCH_HIGH_REREAD が n だと無いので、defined も見る */
#if LPPS_WATCH && IS_ENABLED(CONFIG_SPLIT54TP_LPPS_WATCH_HIGH_REREAD) &&                         \
    defined(CONFIG_SPLIT54TP_LPPS_STALL_POLL_MS) && (CONFIG_SPLIT54TP_LPPS_STALL_POLL_MS > 0)
#define LPPS_STALL_POLL 1
/* 読み取りの失敗がこの回数続いたら、続けて読むのをやめて、ふだんの読み直しの間隔に戻す。
 *   失敗 1 回に LPPS_STALL_POLL_FAIL_SLOW_MS 以上かかった (SCL を押さえられた見込み) ときは、すぐやめる
 *   (ホストの計算 (手順 386): 失敗が 4 割で 3 回までだと、止まりの間の動きが 1 割ほどに減った) */
#define LPPS_STALL_POLL_FAIL_MAX 8
#define LPPS_STALL_POLL_FAIL_SLOW_MS 50
#else
#define LPPS_STALL_POLL 0
#endif

/* ★ 2026-12-10 (手順 406、変えた所 17) 動かし始めの止まりを数える (診断の版 4)・見つけたら短い間隔で読み直す (案 Q)。見回り (10.) があるときだけ */
#if LPPS_WATCH && IS_ENABLED(CONFIG_SPLIT54TP_LPPS_START_STALL)
#define LPPS_START_STALL 1
/* 見つけてからこれより長く開いたままなら閉じる ('z')。LPPS が古い押している値を返し続け、合図も出さないとき、長さが延び続けないように */
#define LPPS_START_STALL_GIVEUP_MS 30000
#else
#define LPPS_START_STALL 0
#endif

/* ★ 2026-12-28 (手順 581、変えた所 21) 動かしている途中の止まりで、早めに 1 回だけ読む。見回り (10.) と読み直しの部品があるときだけ。
 *   Kconfig の項目は SPLIT54TP_LPPS_WATCH_HIGH_REREAD が y だと無いので、defined も見る */
#if LPPS_WATCH && IS_ENABLED(CONFIG_SPLIT54TP_LPPS_RESCUE) &&                                      \
    defined(CONFIG_SPLIT54TP_LPPS_EARLY_REREAD_MS) && (CONFIG_SPLIT54TP_LPPS_EARLY_REREAD_MS > 0)
#define LPPS_EARLY_REREAD 1
#else
#define LPPS_EARLY_REREAD 0
#endif

struct lpps_config {
    struct i2c_dt_spec i2c;
    struct gpio_dt_spec irq_gpio;
    struct gpio_dt_spec power_gpio;
};

struct lpps_data {
    const struct device *dev;
    struct k_work motion_work;
    struct k_work_delayable irq_reenable_work;
    struct gpio_callback motion_cb;
    atomic_t behavior_calibration_pending;
    /* ★ 2026-11-15 差し引く形と動き始めの判定 (ドライバの読み取りのスレッドだけが触る) */
    int32_t rem_x;          /* 割り算の端数 (256 倍) */
    int32_t rem_y;
    uint8_t streak;         /* 引く量を超えた読み取りが続いた回数 */
    int64_t last_above_ms;  /* 最後に引く量を超えた時刻 */
#if LPPS_HOLD
    int64_t last_hold_ms;   /* ★ 2026-12-27 (手順 568) 最後に、引く量以下でも動きを続けた時刻 */
#endif
    /* ★ 2026-11-15 (2 回目) 止まっているときの 0 の位置 (基準、65536 倍) と、前の読み取りの時刻 */
    int32_t base_x;
    int32_t base_y;
    int64_t last_read_ms;
    /* ★ 2026-11-18 読み取りのあと、MOTION が High に戻るのを待ち始めた時刻 (lpps_interrupt_enable_when_inactive) */
    int64_t wait_start_ms;
    /* ★ 2026-11-27 (手順 293) 割り込み (Low のレベル) を入れて合図を待っている = 1。割り込みの中でも下ろすので atomic */
    atomic_t armed;
    /* ★ 2026-12-02 (手順 337) PM の suspend の途中・あと = 1。立っていれば、作業は何もせずに戻り、割り込みも入れない */
    atomic_t suspended;
#if LPPS_WATCH
    /* ★ 2026-11-27 (手順 293) 使っている間の見回り。下はどれもドライバの列 (★ 2026-12-02 LPPS_WQ) だけが触る
     *   (PM の suspend は、作業が終わるのを待ってから触る) */
    struct k_work_delayable watch_work;
    bool watching;          /* 見回りが動いている */
    int64_t active_ms;      /* 最後に押していた (引く量を超えた) 読み取りの時刻 */
    int64_t last_io_ms;     /* 最後に I2C で読んだ時刻 (ドライバの読み取り・見回りの読み直し。成功・失敗とも) */
    uint32_t io_count;      /* ドライバが I2C で読んだ回数 (L の判定で、2 回の見回りの間に読んだかを見る) */
    bool low_armed_seen;    /* 前の見回りで「待っているのに Low」だった */
    uint32_t low_armed_io;  /* そのときの io_count */
    bool last_read_active;  /* 最後に読めた値が、押していた (引く量を超えた) = true / 離していた = false */
    /* ★ 2026-11-27 (手順 296) 診断: 動かしている途中に止まった (H の読み直しを始めた) ことと、その始まり・最後に読み直しが成功した時刻 */
    bool in_stall;
    int64_t stall_start_ms;
    /* ★ 2026-11-30 (手順 323、診断の版 2) 最後に読めた生の値の大きさ max(|x|, |y|)。止まりの直前の値 P として渡す */
    uint8_t last_mag;
#if LPPS_EARLY_REREAD
    bool early_done; /* ★ 2026-12-28 (手順 581) この止まりで、もう早めに 1 回読んだ */
#endif
#endif
#if LPPS_START_STALL
    /* ★ 2026-12-10 (手順 406、変えた所 17) 動かし始めの止まり。ドライバの列 (LPPS_WQ) だけが触る
     *   (2 秒ごとの自動の読み直しも同じ列。PM の suspend は、ドライバの作業が終わるのを待ってから触る) */
    bool q_open;          /* 動かし始めの止まりの途中 (見つけてから、ドライバが読むまで) */
    int64_t q_start_ms;   /* 見つけた時刻 */
    int64_t q_fast_until; /* 案 Q: この時刻まで、押している途中の止まりと同じ間隔で読み直す */
#endif
#if LPPS_STALL_POLL
    /* ★ 2026-12-09 (手順 386、変えた所 16) 止まっている間に読んで使う。どれもドライバの列 (LPPS_WQ) だけが触る */
    bool poll_fast;          /* 続けて読んでいる (次の見回りで、間隔を待たずに読む) */
    uint8_t poll_fails;      /* 続けて読む途中の、読み取りの失敗が続いた回数 */
    bool poll_have;          /* 下の値がある */
    int8_t poll_x;           /* 前に読んで使った値 (同じ値が続くかを見る。z も見る) */
    int8_t poll_y;
    int8_t poll_z;
    int64_t poll_same_since; /* その値になった時刻 */
#endif
#if IS_ENABLED(CONFIG_SPLIT54TP_TPLOG)
    /* ★ 2026-12-13 (手順 440) TP の記録 (src/pointing/tplog.c) に渡す。lpps_filter で計算した力の大きさ (256 倍) と、
     *   motion_work を入れた所 (SPLIT54TP_TPLOG_SRC_*。割り込みの中でも入れるので atomic) */
    int32_t tplog_m8;
    atomic_t tplog_src;
    atomic_t tplog_irq_cyc; /* ★ 2026-12-28 (手順 581) 最後に MOTION の割り込みが来た時刻 (k_cycle_get_32) */
#endif
};

/* ★ 2026-12-13 (手順 440) motion_work を入れる所で、読み取りの元を記録用に覚える */
#if IS_ENABLED(CONFIG_SPLIT54TP_TPLOG)
#define LPPS_TPLOG_SRC(data, c) atomic_set(&(data)->tplog_src, (atomic_val_t)(c))
#else
#define LPPS_TPLOG_SRC(data, c) do { } while (0)
#endif

static int lpps_i2c_read_reg(const struct device *dev, uint8_t reg, uint8_t *data, uint8_t len) {
    const struct lpps_config *cfg = dev->config;
    // return i2c_burst_read_dt(&cfg->i2c, reg, data, len);
    // i2c_write_dt(&cfg->i2c, &reg, 1);
    return i2c_read_dt(&cfg->i2c, data, len);
}

static int lpps_i2c_write_reg(const struct device *dev, uint8_t reg, const uint8_t *data,
                              uint8_t len) {
    const struct lpps_config *cfg = dev->config;
    return i2c_burst_write_dt(&cfg->i2c, reg, data, len);
}

static int lpps_interrupt_configure(const struct device *dev, gpio_flags_t flags) {
    const struct lpps_config *cfg = dev->config;

    if (!gpio_is_ready_dt(&cfg->irq_gpio)) {
        return -ENODEV;
    }

    return gpio_pin_interrupt_configure_dt(&cfg->irq_gpio, flags);
}

/*
 * ★ 2026-11-27 (手順 293) armed (割り込みを入れて合図を待っている) を立て下ろしする。
 *   入れるときは先に立てる (入れた直後に Low で割り込みが来ると、割り込みの中の lpps_interrupt_disable で下ろす)。
 *   入れられなかったら下ろす。切るときは切ってから下ろす。
 */
static void lpps_interrupt_enable(const struct device *dev) {
    struct lpps_data *data = dev->data;

    if (atomic_get(&data->suspended)) {
        return; /* ★ 2026-12-02 (手順 337) suspend の途中・あとは入れない (resume で入れ直す) */
    }

    atomic_set(&data->armed, 1);
    int ret = lpps_interrupt_configure(dev, GPIO_INT_LEVEL_LOW);

    if (ret < 0) {
        atomic_set(&data->armed, 0);
        LOG_ERR("Failed to enable IRQ interrupt: %d", ret);
    }
}

static void lpps_interrupt_disable(const struct device *dev) {
    struct lpps_data *data = dev->data;
    int ret = lpps_interrupt_configure(dev, GPIO_INT_DISABLE);

    atomic_set(&data->armed, 0);
    if (ret < 0) {
        LOG_WRN("Failed to disable IRQ interrupt: %d", ret);
    }
}

static bool lpps_irq_is_active(const struct device *dev) {
    const struct lpps_config *cfg = dev->config;

    return gpio_pin_get_dt(&cfg->irq_gpio) == 0;
}

/*
 * ★ 2026-11-18 (手順 232) 読み取りのあと MOTION が High に戻るのを 1ms ごとに見て、戻ったら割り込みを入れる (上流と同じ)。
 *   ただし CONFIG_SPLIT54TP_LPPS_STUCK_MS たっても Low のままなら、もう一度読む (上流は High になるまで待つだけ)。
 *   止まった右で TP 復旧を押すと「L>H」(読む前は Low = LPPS が「読んで」と言っている、読んだら High) だった。
 *   見込み (未確認): High の間を 1ms ごとの見回りが見逃し、LPPS が次の値で Low にすると、
 *   ドライバは「High になるまで割り込みを入れない」、LPPS は「読まれるまで Low のまま」で、互いに待って止まる。
 *   Low は「読んで」の合図なので、もう一度読むのは正しい動き (TP 復旧のキーが手で行っていたことと同じ)。
 *   読んだ回数は OLED の TP 復旧の表示の R で分かる (src/pointing/lpps_rescue.c)。
 */
static void lpps_irq_reenable_work_handler(struct k_work *work) {
    struct k_work_delayable *dwork = k_work_delayable_from_work(work);
    struct lpps_data *data = CONTAINER_OF(dwork, struct lpps_data, irq_reenable_work);
    const struct device *dev = data->dev;

    if (atomic_get(&data->suspended)) {
        return; /* ★ 2026-12-02 (手順 337) */
    }

    if (lpps_irq_is_active(dev)) {
#if CONFIG_SPLIT54TP_LPPS_STUCK_MS > 0
        if (k_uptime_get() - data->wait_start_ms >= CONFIG_SPLIT54TP_LPPS_STUCK_MS) {
#if IS_ENABLED(CONFIG_SPLIT54TP_LPPS_RESCUE)
            split54tp_lpps_stuck_read();
#endif
            /* 割り込みは切ったまま。読み取りの最後で、また lpps_interrupt_enable_when_inactive に来る */
            LPPS_TPLOG_SRC(data, SPLIT54TP_TPLOG_SRC_STUCK); /* ★ 2026-12-13 (手順 440) */
            k_work_submit_to_queue(LPPS_WQ, &data->motion_work); /* ★ 2026-12-02 (手順 337) */
            return;
        }
#endif
        k_work_reschedule_for_queue(LPPS_WQ, &data->irq_reenable_work, K_MSEC(1)); /* ★ 2026-12-02 */
        return;
    }

    lpps_interrupt_enable(dev);
}

static void lpps_interrupt_enable_when_inactive(struct lpps_data *data) {
    const struct device *dev = data->dev;

    if (lpps_irq_is_active(dev)) {
        data->wait_start_ms = k_uptime_get(); /* ★ 2026-11-18 */
        k_work_reschedule_for_queue(LPPS_WQ, &data->irq_reenable_work, K_MSEC(1)); /* ★ 2026-12-02 */
        return;
    }

    lpps_interrupt_enable(dev);
}

static bool lpps_is_ready(const struct device *dev) {
    const struct lpps_config *cfg = dev->config;

    if (!gpio_is_ready_dt(&cfg->irq_gpio)) {
        return true; // Assume ready if no IRQ pin configured
    }

    // RDY pin is active LOW, so device is ready when pin is LOW
    return !gpio_pin_get_dt(&cfg->irq_gpio);
}

/*
 * ★ 2026-12-28 (手順 581、変えた所 20) バスを閉じる 1 バイトの読み取り。することは前と同じで、記録があるときだけ、かかった時間と
 *   前後の MOTION を記録に渡す。c0 / c1 = 3 バイトの読み取りの始まり / 終わり (k_cycle_get_32。nRF52840 では約 30us 刻み)、
 *   read_ret = その結果、src = 読み取りの元。
 */
#if IS_ENABLED(CONFIG_SPLIT54TP_TPLOG)
static uint16_t lpps_cyc_us16(uint32_t from, uint32_t to) {
    return (uint16_t)MIN(k_cyc_to_us_near32(to - from), 0xFFFEU);
}

static void lpps_close_read(const struct device *dev, uint32_t c0, uint32_t c1, int read_ret, char src) {
    struct lpps_data *data = dev->data;
    struct split54tp_tplog_hs hs = {0};
    uint8_t buf[1];

    if (!lpps_irq_is_active(dev)) {
        hs.flags |= SPLIT54TP_HS_MID_HIGH;
    }
    const uint32_t c2 = k_cycle_get_32();
    const int ret = lpps_i2c_read_reg(dev, 0, buf, sizeof(buf));
    const uint32_t c3 = k_cycle_get_32();

    if (lpps_irq_is_active(dev)) {
        hs.flags |= SPLIT54TP_HS_AFTER_LOW;
    }
    if (ret < 0) {
        hs.flags |= SPLIT54TP_HS_CLOSE_FAIL;
    }
    if (read_ret < 0) {
        hs.flags |= SPLIT54TP_HS_READ_FAIL;
    }
    /* 割り込みから読み始めまで。割り込みで始まった読み取りだけ (Low のまま・見回りで始めたものは「なし」= 0xFFFF) */
    hs.wait_us = (src == SPLIT54TP_TPLOG_SRC_IRQ)
                     ? lpps_cyc_us16((uint32_t)atomic_get(&data->tplog_irq_cyc), c0)
                     : 0xFFFF;
    hs.read_us = lpps_cyc_us16(c0, c1);
    hs.gap_us = lpps_cyc_us16(c1, c2);
    hs.close_us = lpps_cyc_us16(c2, c3);
    split54tp_tplog_hs(&hs);
}
#endif

#if LPPS_STALL_POLL
/* ★ 2026-12-09 (手順 386) 止まっている間に読んだ値を、ドライバの読み取りと同じに使う (lpps_filter は下で定義) */
static bool lpps_filter(struct lpps_data *data, int8_t x, int8_t y, int32_t *ox, int32_t *oy);

/* ★ 2026-12-09 (手順 388、診断) 止まっている間に読んだ値をどうしたかを数える (src/pointing/lpps_rescue.c。TP 復旧の表示の 2 ページ目) */
#if IS_ENABLED(CONFIG_SPLIT54TP_LPPS_RESCUE)
#define LPPS_POLL_NOTE(what) split54tp_lpps_poll_note(what)
#else
#define LPPS_POLL_NOTE(what) do { } while (0)
#endif

/* 続けて読むのをやめ、覚えた値も捨てる (合図が来てドライバが読めた・見回りが止まった・suspend) */
static void lpps_stall_poll_reset(struct lpps_data *data) {
    data->poll_fast = false;
    data->poll_fails = 0;
    data->poll_have = false;
}

/*
 * ★ 2026-12-09 (手順 386、変えた所 16) 見回りの H で読み直した結果を受け、使うかと、続けて読むか (poll_fast) を決める。
 *   ok = 3 バイトが読めた。dur_ms = 読み取り (3 バイト + 閉じる 1 バイト) にかかった時間。
 *   使う値は lpps_filter → 入力の知らせ (ドライバの読み取りと同じ)。z (3 バイト目) は使わず、同じ値が続くかを見るのにだけ使う。
 *   診断 (split54tp_lpps_raw_rescue の G・Z・M・V、TP 校正の生の値) には渡さない (合図で読んだ分だけを数える)。
 */
static void lpps_stall_poll_use(struct lpps_data *data, const struct device *dev, bool ok, int8_t x,
                                int8_t y, int8_t z, uint32_t dur_ms, int64_t now) {
    if (!ok) {
        /* 失敗: 続けて読んでいる途中で、すぐ失敗した (SCL を長く押さえられていない) なら、
         *   続けて LPPS_STALL_POLL_FAIL_MAX 回までは続ける */
        if (data->poll_fast && dur_ms < LPPS_STALL_POLL_FAIL_SLOW_MS &&
            ++data->poll_fails < LPPS_STALL_POLL_FAIL_MAX) {
            return;
        }
        if (data->poll_fast) {
            LPPS_POLL_NOTE('f'); /* ★ 2026-12-09 (手順 388) 続けて読んでいたのを、失敗でやめた */
        }
        data->poll_fast = false;
        data->poll_fails = 0;
        return;
    }
    data->poll_fails = 0;

    const int32_t mag = MAX(abs((int32_t)x), abs((int32_t)y));
    const bool pushed = mag > CONFIG_SPLIT54TP_LPPS_DEAD_ZONE;

    if (!data->in_stall && !pushed) {
        /* 止まりの途中でもなく、離している → 前と同じ (値は捨てる) */
        data->poll_fast = false;
        return;
    }
    if (mag > CONFIG_SPLIT54TP_LPPS_STALL_POLL_MAX) {
        /* ふだんの最大 (61〜64) より大きい → 本当の力か疑わしいので使わない */
        LPPS_POLL_NOTE('m'); /* ★ 2026-12-09 (手順 388) */
        data->poll_fast = false;
        return;
    }
#if CONFIG_SPLIT54TP_LPPS_STALL_POLL_SAME_MS > 0
    if (data->poll_have && x == data->poll_x && y == data->poll_y && z == data->poll_z) {
        if (pushed && now - data->poll_same_since >= CONFIG_SPLIT54TP_LPPS_STALL_POLL_SAME_MS) {
            /* 押している値が (z も) 少しも変わらない → 古い値が返り続けているおそれ。使わない (値が変わればまた使う) */
            LPPS_POLL_NOTE('s'); /* ★ 2026-12-09 (手順 388) */
            data->poll_fast = false;
            return;
        }
    } else {
        if (data->poll_have) {
            LPPS_POLL_NOTE('c'); /* ★ 2026-12-09 (手順 388) 前に覚えた値から変わった */
        }
        data->poll_have = true;
        data->poll_x = x;
        data->poll_y = y;
        data->poll_z = z;
        data->poll_same_since = now;
    }
#else
    ARG_UNUSED(z);
    ARG_UNUSED(now);
#endif

    data->poll_fast = true;
    LPPS_POLL_NOTE('u'); /* ★ 2026-12-09 (手順 388) */

    int32_t dx = 0;
    int32_t dy = 0;

    if (lpps_filter(data, x, y, &dx, &dy)) {
        input_report_rel(dev, INPUT_REL_X, dx, false, K_FOREVER);
        input_report_rel(dev, INPUT_REL_Y, dy, true, K_FOREVER);
    }
}
#endif /* LPPS_STALL_POLL */

#if LPPS_START_STALL
static uint64_t lpps_isqrt(uint64_t v); /* 下で定義 */

/* ★ 2026-12-10 (手順 406、変えた所 17) 2 秒ごとの自動の読み直しから呼ぶため、ドライバの値の場所を覚える (lpps_init で入れる。LPPS は 1 台) */
static struct lpps_data *lpps_start_stall_data;

/*
 * ★ 2026-12-10 (手順 406、変えた所 17) 読み直しで読めた値が、押しているか。lpps_filter と同じく、基準を引いた力の大きさが引く量を超えるか。
 *   1 = 押している / 0 = 離している / -1 = |x| か |y| が CONFIG_SPLIT54TP_LPPS_START_STALL_MAX を超える (疑わしいので使わない)
 */
static int lpps_start_stall_judge(const struct lpps_data *data, int8_t x, int8_t y) {
    if (MAX(abs((int32_t)x), abs((int32_t)y)) > CONFIG_SPLIT54TP_LPPS_START_STALL_MAX) {
        return -1;
    }
    /* lpps_filter と同じ計算 (基準は 65536 倍、力の大きさは 256 倍) */
    const int32_t qx = ((int32_t)x * 65536 - data->base_x) / 256;
    const int32_t qy = ((int32_t)y * 65536 - data->base_y) / 256;
    const int32_t m8 = (int32_t)lpps_isqrt((uint64_t)((int64_t)qx * qx + (int64_t)qy * qy));

    return (m8 > CONFIG_SPLIT54TP_LPPS_DEAD_ZONE * 256) ? 1 : 0;
}

/* 案 Q: 今、押している途中の止まりと同じ間隔で読み直す時間の中か */
static bool lpps_start_stall_fast(const struct lpps_data *data, int64_t now) {
    return data->q_open && now < data->q_fast_until;
}

/* 動かし始めの止まりの途中なら閉じて、長さ (見つけてから) と終わり方を lpps_rescue.c へ渡す。kind は先頭の説明の 17. */
static void lpps_start_stall_close(struct lpps_data *data, char kind) {
    if (!data->q_open) {
        return;
    }
    data->q_open = false;
    data->q_fast_until = 0;
#if IS_ENABLED(CONFIG_SPLIT54TP_LPPS_RESCUE)
    split54tp_lpps_qstall_end((uint32_t)(k_uptime_get() - data->q_start_ms), kind);
#else
    ARG_UNUSED(kind);
#endif
}

/*
 * ★ 2026-12-10 (手順 406、変えた所 17) MOTION が High のときの読み直し (見回りの離したあと・2 秒ごとの自動) で 3 バイトが読めた。
 *   押している値なら、動かし始めの止まりを始める。その途中で離している値が読めたら閉じる ('n')。
 *   押している途中の止まり (last_read_active・in_stall) は 11. の数え方で数えるので、ここでは見ない。
 */
static void lpps_start_stall_seen(struct lpps_data *data, int8_t x, int8_t y, int64_t now) {
    if (data->last_read_active || data->in_stall) {
        return;
    }
    const int judge = lpps_start_stall_judge(data, x, y);

    if (data->q_open) {
        if (judge == 0) {
            lpps_start_stall_close(data, 'n'); /* 離したのに、LPPS は最後まで合図を出さなかった */
        } else if (now - data->q_start_ms >= LPPS_START_STALL_GIVEUP_MS) {
            lpps_start_stall_close(data, 'z');
        }
        return;
    }
    if (judge != 1) {
        return;
    }
    data->q_open = true;
    data->q_start_ms = now;
#if IS_ENABLED(CONFIG_SPLIT54TP_LPPS_RESCUE)
    split54tp_lpps_qstall_begin(now);
#endif
    LOG_DBG("start stall: read %d %d (pushed) while MOTION is high", x, y);
#if CONFIG_SPLIT54TP_LPPS_START_STALL_FAST_MS > 0
    /* 案 Q: 押している途中の止まりと同じ間隔で読み直す。見回りが止まっていたら動かす (lpps_watch_note_active と同じ) */
    data->q_fast_until = now + CONFIG_SPLIT54TP_LPPS_START_STALL_FAST_MS;
    if (!data->watching) {
        data->watching = true;
        data->low_armed_seen = false;
        k_work_reschedule_for_queue(LPPS_WQ, &data->watch_work, K_MSEC(CONFIG_SPLIT54TP_LPPS_WATCH_MS));
    }
#endif
}
#endif /* LPPS_START_STALL */

#if LPPS_WATCH
/*
 * ★ 2026-11-27 (手順 293) 使っている間の見回り (先頭の説明の「変えた所 10」)。ドライバの列で動く
 *   (★ 2026-12-02 手順 337: system work queue → LPPS_WQ。ドライバの motion_work・irq_reenable_work と同じ列なので、
 *   ドライバの読み取りと同時には動かない)。
 *   割り込みは、この関数の途中にも入る (割り込みの中で armed を下ろし、motion_work を入れる)。
 *   そのため L は「2 回続けて待っているのに Low、かつその間にドライバが読んでいない」で決める。
 */
static void lpps_watch_work_handler(struct k_work *work) {
    struct k_work_delayable *dwork = k_work_delayable_from_work(work);
    struct lpps_data *data = CONTAINER_OF(dwork, struct lpps_data, watch_work);
    const struct device *dev = data->dev;
    const struct lpps_config *cfg = dev->config;
    const int64_t now = k_uptime_get();

    if (atomic_get(&data->suspended)) {
        data->watching = false; /* ★ 2026-12-02 (手順 337) suspend の途中・あと。見回りを止める */
        data->low_armed_seen = false;
#if LPPS_STALL_POLL
        lpps_stall_poll_reset(data); /* ★ 2026-12-09 (手順 386) */
#endif
        return;
    }

    if (now - data->active_ms > CONFIG_SPLIT54TP_LPPS_WATCH_WINDOW_MS
#if LPPS_START_STALL
        /* ★ 2026-12-10 (手順 406、案 Q) 動かし始めの止まりを見つけたあと CONFIG_SPLIT54TP_LPPS_START_STALL_FAST_MS の間は続ける */
        && !lpps_start_stall_fast(data, now)
#endif
    ) {
        /* しばらく押していない → 見回りを止める (置いている間は見回らない) */
        data->watching = false;
        data->low_armed_seen = false;
#if LPPS_STALL_POLL
        lpps_stall_poll_reset(data); /* ★ 2026-12-09 (手順 386) */
#endif
        return;
    }

    const bool armed = atomic_get(&data->armed) != 0;
    const bool low = lpps_irq_is_active(dev);

    if (armed && low) {
        /* L: 待っているのに Low。前の見回りでも同じで、その間にドライバが読んでいなければ、合図を取りこぼしている */
        if (data->low_armed_seen && data->low_armed_io == data->io_count) {
            data->low_armed_seen = false;
            k_work_cancel_delayable(&data->irq_reenable_work);
            lpps_interrupt_disable(dev);
            LPPS_TPLOG_SRC(data, SPLIT54TP_TPLOG_SRC_WATCH); /* ★ 2026-12-13 (手順 440) */
            k_work_submit_to_queue(LPPS_WQ, &data->motion_work); /* ★ 2026-12-02 (手順 337) */
#if IS_ENABLED(CONFIG_SPLIT54TP_LPPS_RESCUE)
            split54tp_lpps_watch_low();
#endif
        } else {
            data->low_armed_seen = true;
            data->low_armed_io = data->io_count;
        }
    } else {
        data->low_armed_seen = false;

        /* 最後に読めた値が押していた (動かしている途中に止まった) なら REREAD_MS、離していたなら
         * その 4 倍待つ (手を離したあとは LPPS の読み取りが間遠くなるので、要らない読み直しをしないように)
         * ★ 2026-12-10 (手順 400、案 O) 離していたときは別の設定 REREAD_RELEASED_MS (既定 1000 = 前の 250 × 4 と同じ) にした。
         *   案 L で REREAD_MS を 100 にしたら離したあとも 400ms ごとになり、遅い読み直し (約 1 秒) が増えたため
         * ★ 2026-12-10 (手順 406、案 Q) 動かし始めの止まりを見つけたあと (q_fast) も、押している途中と同じ REREAD_MS にする */
#if LPPS_START_STALL
        const bool q_fast = lpps_start_stall_fast(data, now);
#else
        const bool q_fast = false;
#endif
        const int64_t reread_ms = (data->last_read_active || q_fast) ? CONFIG_SPLIT54TP_LPPS_WATCH_REREAD_MS
                                                                     : CONFIG_SPLIT54TP_LPPS_WATCH_REREAD_RELEASED_MS;
#if LPPS_STALL_POLL
        /* ★ 2026-12-09 (手順 386) 続けて読んでいる途中は、間隔を待たずに読む (合図を待っていて High のままのときだけ。
         *   この見回り自体を CONFIG_SPLIT54TP_LPPS_STALL_POLL_MS ごとに入れる = 下の k_work_reschedule_for_queue) */
        const bool was_polling = data->poll_fast;
        const bool poll_now = was_polling && armed && !low;
#else
        const bool poll_now = false;
#endif

        if (poll_now || now - data->last_io_ms >= reread_ms) {
            if (!armed && !k_work_delayable_is_pending(&data->irq_reenable_work) &&
                !k_work_is_pending(&data->motion_work)) {
                /* どこも待っていない (起きないはず)。待ち直させる (Low なら 9 の見回り、High なら割り込みを入れる) */
                lpps_interrupt_enable_when_inactive(data);
#if IS_ENABLED(CONFIG_SPLIT54TP_LPPS_RESCUE)
                split54tp_lpps_watch_low();
#endif
            } else if (armed && !low) {
                /* H: 待っていて High のまま、しばらく読み取りがない → LPPS が合図を出していない。TP 復旧と同じ読み直し (値は捨てる)
                 * ★ 2026-12-09 (手順 386) LPPS_STALL_POLL なら値を使い、続けて読む (lpps_stall_poll_use。変えた所 16) */
                /* ★ 2026-11-27 (手順 296) 診断: 動かしている途中に止まったなら、止まりの始まりとして数える */
                if (!data->in_stall && data->last_read_active) {
                    data->in_stall = true;
                    data->stall_start_ms = data->last_io_ms;
#if LPPS_EARLY_REREAD
                    data->early_done = false; /* ★ 2026-12-28 (手順 581) */
#endif
                    split54tp_tplog_stall_begin(); /* ★ 2026-12-28 (手順 581) 止まる直前の受け渡しを取っておく */
#if IS_ENABLED(CONFIG_SPLIT54TP_LPPS_RESCUE)
                    /* ★ 2026-11-30 (手順 323) 止まる直前の値 P も渡す */
                    split54tp_lpps_stall_begin(data->stall_start_ms, data->last_mag);
#endif
                }

#if LPPS_EARLY_REREAD
                /* ★ 2026-12-28 (手順 581、変えた所 21) 動きを知らせている途中で合図が途切れたら、早めに 1 回だけ読んで起こす。
                 *   読む直前にもう一度 MOTION を見る (Low になっていれば合図が来た = 下の列で待っているドライバが読む) */
                if (data->in_stall && !data->early_done &&
                    now - data->stall_start_ms >= CONFIG_SPLIT54TP_LPPS_EARLY_REREAD_MS &&
                    data->streak >= CONFIG_SPLIT54TP_LPPS_START_READS && data->last_mag != 31 &&
                    data->last_mag != 63 && data->last_mag != 127 && !lpps_irq_is_active(dev)) {
                    data->early_done = true;
                    split54tp_lpps_early_reread(data->last_mag);
                }
#endif

#if IS_ENABLED(CONFIG_SPLIT54TP_LPPS_WATCH_HIGH_REREAD)
                /* ★ 2026-12-01 (手順 327) n なら、ここから下の読み直しをしない (止まりを数えるだけ。変えた所 13) */
                uint8_t vals[3] = {0};
                uint8_t close_buf[1];
                const int64_t t0 = k_uptime_get();
                int r1 = i2c_read_dt(&cfg->i2c, vals, sizeof(vals));
                int r2 = i2c_read_dt(&cfg->i2c, close_buf, 1);
                const int64_t t1 = k_uptime_get();

                data->last_io_ms = t1;
                LOG_DBG("watch: reread while high, read %d, close %d, %d ms", r1, r2, (int)(t1 - t0));
#if IS_ENABLED(CONFIG_SPLIT54TP_LPPS_RESCUE)
                /* ★ 2026-11-30 (手順 323) 読み直しの成功 (3 バイトが読めた。手順 168 は「0 -5」で戻った) を知らせる。終わり方 h の判定
                 * ★ 2026-12-09 (手順 386) 続けて読んでいる途中の分は知らせない (h は、止まりを見つけた最初の読み直しだけで判定する) */
#if LPPS_STALL_POLL
                if (!was_polling) {
                    split54tp_lpps_note_reread(r1 == 0);
                }
#else
                split54tp_lpps_note_reread(r1 == 0);
#endif
                /* ★ 2026-11-27 (手順 296) 診断: 読めた値 (止まっている間も LPPS が力を測っているか) と、かかった時間
                 *   (2026-10-03 の確かめでは、High のときに話しかけると LPPS が SCL を押さえる = クロックストレッチ) */
                /* ★ 2026-12-09 (手順 396、診断の版 3) 押している途中の止まりか (last_read_active)、離したあとかも渡す
                 * ★ 2026-12-10 (手順 406、案 Q) 動かし始めの止まりを見つけたあとの読み直し (q_fast) も「押している途中」に入れる */
                split54tp_lpps_watch_high(r1 < 0 || r2 < 0, (r1 == 0) ? (int8_t)vals[0] : 0,
                                          (r1 == 0) ? (int8_t)vals[1] : 0, (uint32_t)(t1 - t0),
                                          data->last_read_active || q_fast);
#endif
#if LPPS_START_STALL
                /* ★ 2026-12-10 (手順 406、変えた所 17) 離したあとの読み直しで押している値が読めたら、動かし始めの止まり */
                if (r1 == 0) {
                    lpps_start_stall_seen(data, (int8_t)vals[0], (int8_t)vals[1], t1);
                }
#endif
#if LPPS_STALL_POLL
                /* ★ 2026-12-09 (手順 386、変えた所 16) 読めた値を捨てずに使い、続けて読むかを決める */
                lpps_stall_poll_use(data, dev, r1 == 0, (int8_t)vals[0], (int8_t)vals[1], (int8_t)vals[2],
                                    (uint32_t)(t1 - t0), t1);
#endif
#else
                ARG_UNUSED(cfg); /* cfg (I2C) を使うのは、上の読み直しだけ */
#endif /* CONFIG_SPLIT54TP_LPPS_WATCH_HIGH_REREAD */
            }
        }
    }

#if LPPS_STALL_POLL
    /* ★ 2026-12-09 (手順 386) 続けて読んでいる途中は、見回りを短い間隔で入れる */
    k_work_reschedule_for_queue(LPPS_WQ, &data->watch_work,
                                K_MSEC(data->poll_fast ? CONFIG_SPLIT54TP_LPPS_STALL_POLL_MS
                                                       : CONFIG_SPLIT54TP_LPPS_WATCH_MS));
#else
    k_work_reschedule_for_queue(LPPS_WQ, &data->watch_work, K_MSEC(CONFIG_SPLIT54TP_LPPS_WATCH_MS)); /* ★ 2026-12-02 */
#endif
}

/*
 * ★ 2026-11-30 (手順 323、診断の版 2) 止まりの途中なら閉じて、長さと終わり方を lpps_rescue.c へ渡す。
 *   kind: 'r' = 読めて離していた / 'p' = 読めて押していた / 'f' = 読み取りが失敗した / 's' = PM の suspend。
 *   (手順 296 では読み取りの前に閉じていたので、読めたか・どんな値だったかが分からなかった)
 */
static void lpps_watch_stall_close(struct lpps_data *data, char kind) {
#if LPPS_STALL_POLL
    /* ★ 2026-12-09 (手順 386) 合図が来てドライバが読めた (または suspend) → 続けて読むのをやめる (止まりを数えていなくても) */
    lpps_stall_poll_reset(data);
#endif
    if (!data->in_stall) {
        return;
    }
    data->in_stall = false;
#if IS_ENABLED(CONFIG_SPLIT54TP_LPPS_RESCUE)
    split54tp_lpps_stall_end((uint32_t)(k_uptime_get() - data->stall_start_ms), kind);
#else
    ARG_UNUSED(kind);
#endif
}

/* 押している読み取りのたびに呼ぶ (lpps_filter、ドライバの列 = ★ 2026-12-02 LPPS_WQ)。見回りが止まっていたら動かす */
static void lpps_watch_note_active(struct lpps_data *data, int64_t now) {
    data->active_ms = now;
    data->last_read_active = true;
    if (!data->watching) {
        data->watching = true;
        data->low_armed_seen = false;
        k_work_reschedule_for_queue(LPPS_WQ, &data->watch_work, K_MSEC(CONFIG_SPLIT54TP_LPPS_WATCH_MS)); /* ★ 2026-12-02 */
    }
}
#endif /* LPPS_WATCH */

/* ★ 2026-11-15 動き始めの判定: 引く量を超えた読み取りの間がこれより空いたら、数え直す */
#define LPPS_START_GAP_MS 200

/* ★ 2026-12-18 (手順 543) 眠っている間の動き始めに要る回数 (START_READS と IDLE_START_READS の大きいほう) */
#if CONFIG_SPLIT54TP_LPPS_IDLE_START_MIN > 0
#define LPPS_IDLE_NEED MAX(CONFIG_SPLIT54TP_LPPS_START_READS, CONFIG_SPLIT54TP_LPPS_IDLE_START_READS)
#endif

/* ★ 2026-11-15 (2 回目) 基準の合わせ直し: 時定数、合わせ直す範囲 (基準からの力の大きさ)、1 回に数える時間の上限
 *   引く量以下 (止まっている) は LPPS_BASE_TAU_MS、引く量を超えて LPPS_BASE_TRACK_MAX 以下 (弱く押しているかもしれない) は
 *   LPPS_BASE_TAU_SLOW_MS でゆっくり。どちらも 4 秒にすると、力 9 で押し続けたとき 2 秒ほどで止まった (手元の計算)。
 *   30 秒でも力 9 で 3 秒押すと 24% 遅くなったので 60 秒にした。
 * ★ 2026-12-08 (手順 374、変えた所 15) 引く量を超えたら寄せない (60 秒のほうはやめた)。引く量以下でも、
 *   最後に引く量を超えてから LPPS_BASE_HOLD_MS たつまでは寄せない (押している途中で一瞬弱くなった読み取りで寄せない)。 */
#define LPPS_BASE_TAU_MS 4000
#define LPPS_BASE_HOLD_MS 500
#define LPPS_BASE_DT_MAX_MS 250

#if LPPS_HOLD
/* ★ 2026-12-27 (手順 568、変えた所 19) 動きを続けている間は、基準を寄せない (寄せると、弱く倒している力が 0 とみなされていく) */
BUILD_ASSERT(CONFIG_SPLIT54TP_LPPS_HOLD_MS <= LPPS_BASE_HOLD_MS,
             "LPPS_HOLD_MS must not be longer than LPPS_BASE_HOLD_MS");
BUILD_ASSERT(CONFIG_SPLIT54TP_LPPS_HOLD_MIN < CONFIG_SPLIT54TP_LPPS_DEAD_ZONE,
             "LPPS_HOLD_MIN must be smaller than LPPS_DEAD_ZONE");

/* スクロールのレイヤーか (右の overlay の tp_scroll / tp_hscroll と同じレイヤー)。input_listener.c と同じく、レイヤーの状態を見るだけ */
static bool lpps_hold_layer(void) {
    const uint32_t state = zmk_keymap_layer_state();

    return (state & CONFIG_SPLIT54TP_LPPS_HOLD_LAYERS) != 0 &&
           (state & CONFIG_SPLIT54TP_LPPS_HOLD_SKIP_LAYERS) == 0;
}
#endif

/* ★ 2026-11-15 整数の平方根 (切り捨て)。(2 回目) 256 倍の値の 2 乗の和を入れるので 64 ビットにした */
static uint64_t lpps_isqrt(uint64_t v) {
    uint64_t r = 0;
    uint64_t bit = 1ULL << 62;

    while (bit > v) {
        bit >>= 2;
    }
    while (bit != 0) {
        if (v >= r + bit) {
            v -= r + bit;
            r = (r >> 1) + bit;
        } else {
            r >>= 1;
        }
        bit >>= 2;
    }
    return r;
}

/*
 * ★ 2026-12-17 (keyboard-project/docs/rev7-修正計画.md 手順 509) ドライバが最後に「押していた」(引く量を超えた) 値を読んだ時刻。
 *   src/display/status_screen.c が、TP を動かしている途中は OLED に待ちきれずに書かないのに使う (下の lpps_filter で入れる)。
 *   手順 508: 動かしている途中に OLED に書いた直後に、LPPS が MOTION を出さなくなった。
 */
static atomic_t hold_active_ms;
static atomic_t hold_active_known;

uint32_t split54tp_lpps_since_active_ms(void) {
    if (!atomic_get(&hold_active_known)) {
        return UINT32_MAX;
    }
    return k_uptime_get_32() - (uint32_t)atomic_get(&hold_active_ms);
}

/*
 * ★ 2026-11-15 差し引く (力の大きさで) と、動き始めの判定。知らせる値があれば true を返し、*ox / *oy に入れる。
 *   長さ m が引く量以下 → 0 (止まっている。端数と数を捨てる)。
 *   止まっている状態からは、引く量を超えた読み取りが CONFIG_SPLIT54TP_LPPS_START_READS 回続くまで知らせない。
 *   知らせる値 = (x, y) × (m − 引く量) / m。端数 (256 倍) は次へ繰り越す。
 */
static bool lpps_filter(struct lpps_data *data, int8_t x, int8_t y, int32_t *ox, int32_t *oy) {
    const int32_t dz = CONFIG_SPLIT54TP_LPPS_DEAD_ZONE;
    const int64_t now = k_uptime_get();

    /* ★ 2026-11-15 (2 回目) 基準 (止まっているときの 0 の位置) を引いた値で判断する。
     *   基準は 65536 倍で持つ (256 倍だと、1 秒に 140 回読むときの 1 回分の寄せ幅が切り捨てで 0 になり、ゆっくりのほうが働かなかった) */
    const int32_t rx = (int32_t)x * 65536 - data->base_x;
    const int32_t ry = (int32_t)y * 65536 - data->base_y;
    /* 力の大きさと引き算は 256 倍 (小数点以下 8 ビット) で計算する。整数に切り捨ててから計算すると、
     * 基準が少し動いただけで値が 1 減り (9 → 8)、押し始めてすぐ 3 割遅くなった (手元の計算) */
    const int32_t qx = rx / 256;
    const int32_t qy = ry / 256;
    const int32_t dz8 = dz * 256;
    /* |qx|, |qy| ≤ 256 × 256 なので、2 乗の和は 64 ビットで */
    const int32_t m8 = (int32_t)lpps_isqrt((uint64_t)((int64_t)qx * qx + (int64_t)qy * qy));
#if IS_ENABLED(CONFIG_SPLIT54TP_TPLOG)
    data->tplog_m8 = m8; /* ★ 2026-12-13 (手順 440) 記録用 */
#endif

    /* 基準からの力が小さいときだけ、基準を今の値へ寄せる (ゆっくりしたずれを追いかける)
     * ★ 2026-12-08 (手順 374) 離している (引く量以下) ときだけ。最後に引く量を超えてから LPPS_BASE_HOLD_MS たつまでは寄せない。
     *   last_above_ms は下の動き始めの判定で、引く量を超えた読み取りのたびに入れている (起動直後は 0 = 寄せてよい) */
    int32_t dt = (data->last_read_ms == 0) ? 0 : (int32_t)MIN(now - data->last_read_ms, LPPS_BASE_DT_MAX_MS);
    data->last_read_ms = now;
    if (m8 <= dz8 && dt > 0 && now - data->last_above_ms >= LPPS_BASE_HOLD_MS) {
        /* 寄せるのは基準からの力が引く量以下のときだけなので |rx| ≤ (引く量 + 1) × 65536。引く量の上限 100 でも
         * 101 × 65536 × 250 ms ≈ 16.5 億。int32 (21 億) に収まる */
        data->base_x += rx * dt / LPPS_BASE_TAU_MS;
        data->base_y += ry * dt / LPPS_BASE_TAU_MS;
    }

    /* ★ 2026-12-27 (手順 568、変えた所 19) 動き出したあと (streak が START_READS 以上) に弱くなっただけなら、続ける */
    bool hold = false;
#if LPPS_HOLD
    hold = m8 <= dz8 && m8 > CONFIG_SPLIT54TP_LPPS_HOLD_MIN * 256 &&
           data->streak >= CONFIG_SPLIT54TP_LPPS_START_READS &&
           now - data->last_above_ms < CONFIG_SPLIT54TP_LPPS_HOLD_MS && lpps_hold_layer();
#endif

    if (m8 <= dz8 && !hold) {
        data->streak = 0;
        data->rem_x = 0;
        data->rem_y = 0;
#if LPPS_WATCH
        data->last_read_active = false; /* ★ 2026-11-27 (手順 293) 離している */
#endif
        return false;
    }

    /* ★ 2026-12-17 (手順 509) OLED を待たせるための「最後に押していた時刻」(上の split54tp_lpps_since_active_ms) */
    atomic_set(&hold_active_ms, (atomic_val_t)k_uptime_get_32());
    atomic_set(&hold_active_known, 1);

#if LPPS_HOLD
    /* ★ 2026-12-27 (手順 568) 続けている間は、動き始めの判定を通らずに、読めた値をそのまま知らせる。
     *   OLED は、続けている間も待たせる (上の hold_active_ms。手順 508)。
     *   見回り (止まりの数え方) には、今までどおり「離している」と伝える (last_read_active) */
    if (hold) {
        data->last_hold_ms = now;
#if LPPS_WATCH
        data->last_read_active = false;
#endif
        goto report;
    }
#endif

#if LPPS_WATCH
    /* ★ 2026-11-27 (手順 293) 押している (引く量を超えた) → 見回りの窓をここから測る */
    lpps_watch_note_active(data, now);
#endif

    /* ★ 2026-12-27 (手順 568) 間は、動きを続けた読み取り (last_hold_ms) からも測る (続けたあとに強くなったら、そのまま動く) */
    int64_t last_move_ms = data->last_above_ms;
#if LPPS_HOLD
    last_move_ms = MAX(last_move_ms, data->last_hold_ms);
#endif
    if (data->streak > 0 && now - last_move_ms > LPPS_START_GAP_MS) {
        data->streak = 0;
        data->rem_x = 0;
        data->rem_y = 0;
    }
    data->last_above_ms = now;
#if CONFIG_SPLIT54TP_LPPS_IDLE_START_MIN > 0
    /* ★ 2026-12-18 (keyboard-project/docs/rev7-修正計画.md 手順 543) 眠っている間 (ZMK が ACTIVE でない間) の動き始めは厳しくする。
     *   基準を引いた力が CONFIG_SPLIT54TP_LPPS_IDLE_START_MIN 以上の読み取りが、続けて LPPS_IDLE_NEED 回になるまで知らせない。
     *   それより弱い読み取り (引く量は超えている) が混じったら数え直す。引く量以下・200ms の空きで数え直すのは上と同じ。
     *   手順 542 で起きていた値は 6〜9 が続くか、31・63・127 が 1 回だけ。しっかり押せば、今までより数回分 (5 回で約 0.04 秒) 遅れて起きる。
     *   知らせが出れば ZMK が ACTIVE に戻すので、そのあとは今までどおり。動き始めたあと (streak が LPPS_IDLE_NEED 以上) はここを通らない */
    if (data->streak < LPPS_IDLE_NEED && zmk_activity_get_state() != ZMK_ACTIVITY_ACTIVE) {
        if (m8 < CONFIG_SPLIT54TP_LPPS_IDLE_START_MIN * 256) {
            data->streak = 0;
            data->rem_x = 0;
            data->rem_y = 0;
            return false;
        }
        data->streak++; /* LPPS_IDLE_NEED (20 以下) 未満なので、あふれない */
        if (data->streak < LPPS_IDLE_NEED) {
            return false;
        }
    } else
#endif
    {
        if (data->streak < UINT8_MAX) {
            data->streak++;
        }
        if (data->streak < CONFIG_SPLIT54TP_LPPS_START_READS) {
            return false; /* 動き始め: まだ続いていない (1 回だけ跳ねた値かもしれない) */
        }
    }

#if LPPS_HOLD
report:; /* ★ 2026-12-27 (手順 568) 動きを続けているときは、ここから */
#endif
    /* ★ 2026-11-15 (3 回目) 速さの曲線。e = m − 引く量 (256 倍)。平らな幅 c、上がり始めの幅 r (= c)。
     *   e ≤ 1: 0 → 1 へなめらかに / 1 < e ≤ 1 + c: 1 のまま (弱い力の幅の中は同じ速さ) /
     *   1 + c < e ≤ 1 + c + r: 1 + d² / 2r (d = e − 1 − c。2 次曲線でゆっくり上がり始める) /
     *   その先: 1 + r / 2 + (d − r) (前と同じ傾き。上がり始めの終わりで傾きがちょうど 1 になり、つなぎ目で跳ねない)。
     *   平らな所の終わりで、すぐ前と同じ傾き (1 → 2 → 3) にすると、そこでまた速さが 2 倍に跳ねた (手元の計算)。
     *   CONFIG_SPLIT54TP_LPPS_PLATEAU = 0 なら e のまま (前と同じ)。 */
    /* ★ 2026-12-14 (手順 461) CONFIG_SPLIT54TP_LPPS_DEAD_ZONE_SUBTRACT = n なら引かない (e = m。PLATEAU = 0 と組で使う)。
     *   上の「引く量以下は知らせない」「動き始めは START_READS 回続いてから」はそのまま */
    const int32_t e8 = IS_ENABLED(CONFIG_SPLIT54TP_LPPS_DEAD_ZONE_SUBTRACT) ? (m8 - dz8) : m8;
    int32_t f8 = e8;
#if CONFIG_SPLIT54TP_LPPS_PLATEAU > 0
    {
        const int32_t s0 = 256; /* 平らな所の速さ = 1 回の読み取りで 1 */
        const int32_t c8 = CONFIG_SPLIT54TP_LPPS_PLATEAU * 256;
        const int32_t r8 = c8;
        const int32_t d8 = e8 - s0 - c8;

        if (e8 <= s0) {
            f8 = e8;
        } else if (d8 <= 0) {
            f8 = s0;
        } else if (d8 <= r8) {
            f8 = s0 + d8 * d8 / (2 * r8); /* d8 ≤ 50 × 256 なので d8² ≤ 1.7 億。int32 に収まる */
        } else {
            f8 = s0 + r8 / 2 + (d8 - r8);
        }
    }
#endif

    /* 知らせる値 (256 倍) = (qx, qy) × f / m (向きはそのまま)。qx × f8 は最大 約 6.5 万 × 9.3 万なので 64 ビットで */
    const int32_t nx = (int32_t)((int64_t)qx * f8 / m8) + data->rem_x;
    const int32_t ny = (int32_t)((int64_t)qy * f8 / m8) + data->rem_y;
    const int32_t outx = nx / 256; /* 0 の方へ切り捨て。端数は符号つきで残す */
    const int32_t outy = ny / 256;

    data->rem_x = nx - outx * 256;
    data->rem_y = ny - outy * 256;
    *ox = outx;
    *oy = outy;
    return outx != 0 || outy != 0;
}

/*
 * ★ 2026-12-15 (keyboard-project/docs/rev7-修正計画.md 手順 488) ドライバがこの側の LPPS を最後に読み始めた時刻。
 *   src/display/status_screen.c が、TP を使っている間 (最後に読んでから CONFIG_SPLIT54TP_OLED_TP_HOLD_MS) は OLED に書くのを
 *   待たせるのに使う (OLED と LPPS は同じ I2C の線)。MOTION の割り込み・Low のまま・見回りで読んだもの (下の motion_work) だけを数え、
 *   2 秒ごとの読み直しと TP 復旧のキー (src/pointing/lpps_rescue.c) は数えない。
 */
static atomic_t hold_read_ms;
static atomic_t hold_read_known;

uint32_t split54tp_lpps_since_read_ms(void) {
    if (!atomic_get(&hold_read_known)) {
        return UINT32_MAX;
    }
    return k_uptime_get_32() - (uint32_t)atomic_get(&hold_read_ms);
}

static void lpps_motion_work_handler(struct k_work *work) {
    struct lpps_data *data = CONTAINER_OF(work, struct lpps_data, motion_work);
    const struct device *dev = data->dev;
    int ret;
    int64_t current_time = k_uptime_get();

    if (atomic_get(&data->suspended)) {
        return; /* ★ 2026-12-02 (手順 337) suspend の途中・あと。読まない (割り込みも入れない) */
    }

    // Only read data if device is ready
    if (!lpps_is_ready(dev)) {
        LOG_WRN("Device not ready for motion data");
        lpps_interrupt_enable_when_inactive(data);
        return;
    }

    LOG_DBG("Motion detected at %lld ms", current_time);

    /* If behavior requested a write, perform it here (on the device workqueue) */
    if (atomic_set(&data->behavior_calibration_pending, 0)) {
        uint8_t reg = 0x04;
        uint8_t wdata[1] = {1};
        ret = lpps_i2c_write_reg(dev, reg, wdata, sizeof(wdata));
        if (ret < 0) {
            LOG_ERR("Behavior-requested I2C write failed: %d", ret);
        } else {
            LOG_DBG("Behavior-requested I2C write succeeded");
        }
#if IS_ENABLED(CONFIG_SPLIT54TP_TP_CALIB_LOCAL)
        split54tp_lpps_calib_written(ret); /* ★ 2026-11-14 校正のキーに結果を知らせる */
#endif
        if (ret >= 0) {
            /* ★ 2026-11-15 (2 回目) LPPS の 0 が変わったので、合わせ直した基準と途中の数を捨てる */
            data->base_x = 0;
            data->base_y = 0;
            data->rem_x = 0;
            data->rem_y = 0;
            data->streak = 0;
        }
    }

    uint8_t transfer_bytes[3] = {0}; /* ★ 2026-11-14 0 で初期化 */
    const struct lpps_config *cfg = dev->config;
#if LPPS_WATCH
    /* ★ 2026-11-27 (手順 293) 見回りに「読んだ」ことを知らせる (成功・失敗とも) */
    data->io_count++;
    data->last_io_ms = k_uptime_get();
    /* ★ 2026-11-30 (手順 323) 止まりを閉じるのは、読んだ結果を見てから (下の lpps_watch_stall_close) に移した */
#endif
#if IS_ENABLED(CONFIG_SPLIT54TP_TPLOG)
    /* ★ 2026-12-13 (手順 440) TP の記録: 読み始めた時刻・読み取り (3 バイト) にかかった時間・読み取りの元 */
    const uint32_t tplog_t0 = k_uptime_get_32();
    const char tplog_src = (char)atomic_set(&data->tplog_src, 0);
#endif
    /* ★ 2026-12-15 (手順 488) OLED を待たせるための「最後に読んだ時刻」(上の split54tp_lpps_since_read_ms) */
    atomic_set(&hold_read_ms, (atomic_val_t)k_uptime_get_32());
    atomic_set(&hold_read_known, 1);
#if IS_ENABLED(CONFIG_SPLIT54TP_TPLOG)
    const uint32_t tplog_c0 = k_cycle_get_32(); /* ★ 2026-12-28 (手順 581、変えた所 20) */
#endif
    ret = i2c_read_dt(&cfg->i2c, transfer_bytes, sizeof(transfer_bytes));
#if IS_ENABLED(CONFIG_SPLIT54TP_TPLOG)
    const uint32_t tplog_c1 = k_cycle_get_32(); /* ★ 2026-12-28 (手順 581) */
    const uint32_t tplog_io_ms = k_uptime_get_32() - tplog_t0;
#endif
    LOG_DBG("I2C read: data=%02X %02X %02X", transfer_bytes[0], transfer_bytes[1],
            transfer_bytes[2]);
    int8_t x = (int8_t)transfer_bytes[0];
    int8_t y = (int8_t)transfer_bytes[1];
    int8_t z = (int8_t)transfer_bytes[2];

    if (ret < 0) {
        LOG_ERR("I2C read failed: %d", ret);
        /* ★ 2026-11-14 失敗しても、バスを閉じる 1 バイトの読み取りは行う (元は飛ばしていた) */
#if IS_ENABLED(CONFIG_SPLIT54TP_TPLOG)
        lpps_close_read(dev, tplog_c0, tplog_c1, ret, tplog_src); /* ★ 2026-12-28 (手順 581) */
#else
        (void)lpps_i2c_read_reg(dev, 0, transfer_bytes, 1);
#endif
#if LPPS_WATCH
        lpps_watch_stall_close(data, 'f'); /* ★ 2026-11-30 (手順 323) 止まりのあと最初の読み取りが失敗した */
#endif
#if LPPS_START_STALL
        lpps_start_stall_close(data, 'f'); /* ★ 2026-12-10 (手順 406、変えた所 17) 動かし始めの止まりも同じ */
#endif
#if IS_ENABLED(CONFIG_SPLIT54TP_TPLOG)
        split54tp_tplog_read_fail(tplog_t0, tplog_io_ms, tplog_src, ret); /* ★ 2026-12-13 (手順 440) */
#endif
        lpps_interrupt_enable_when_inactive(data);
        return;
    }

    // close i2c bus of module
#if IS_ENABLED(CONFIG_SPLIT54TP_TPLOG)
    lpps_close_read(dev, tplog_c0, tplog_c1, 0, tplog_src); /* ★ 2026-12-28 (手順 581) */
#else
    ret = lpps_i2c_read_reg(dev, 0, transfer_bytes, 1);
#endif

    LOG_DBG("Movement: x=%4d y=%4d z=%4d", x, y, z);

    /* ★ 2026-11-14 引く前の生の値を渡す (OLED の V / Z / M、TP 校正のドリフトの判定) */
#if IS_ENABLED(CONFIG_SPLIT54TP_LPPS_RESCUE)
    split54tp_lpps_raw_rescue(x, y);
#endif
#if IS_ENABLED(CONFIG_SPLIT54TP_TP_CALIB_LOCAL)
    split54tp_lpps_raw_calib(x, y);
#endif

    /* ★ 2026-11-14 差し引いて、X も Y も 0 なら知らせない (ZMK の「操作」にも、Mac へのマウスの報告にもならない)
     * ★ 2026-11-15 力の大きさで引く・動き始めは続いてから (lpps_filter) */
    int32_t dx = 0;
    int32_t dy = 0;

#if LPPS_WATCH
    /* ★ 2026-11-30 (手順 323) 止まる直前の値 P のために、読めた値の大きさを覚える */
    data->last_mag = (uint8_t)MAX(abs((int32_t)x), abs((int32_t)y));
#endif

#if IS_ENABLED(CONFIG_SPLIT54TP_TPLOG)
    bool tplog_reported = false; /* ★ 2026-12-13 (手順 440) */
#endif
    if (lpps_filter(data, x, y, &dx, &dy)) {
        input_report_rel(dev, INPUT_REL_X, dx, false, K_FOREVER);
        input_report_rel(dev, INPUT_REL_Y, dy, true, K_FOREVER);
#if IS_ENABLED(CONFIG_SPLIT54TP_TPLOG)
        tplog_reported = true;
#endif
    }

#if LPPS_WATCH
    /* ★ 2026-11-30 (手順 323) 止まりのあと最初に読めた。lpps_filter が決めた「押していた / 離していた」で終わり方を分ける */
    lpps_watch_stall_close(data, data->last_read_active ? 'p' : 'r');
#endif
#if LPPS_START_STALL
    /* ★ 2026-12-10 (手順 406、変えた所 17) 動かし始めの止まりのあと最初に読めた。同じく押していた / 離していたで分ける */
    lpps_start_stall_close(data, data->last_read_active ? 'p' : 'r');
#endif
#if IS_ENABLED(CONFIG_SPLIT54TP_TPLOG)
    /* ★ 2026-12-13 (手順 440) TP の記録 (時刻は読み始め。上の知らせが待たされても、読んだ時刻で数える) */
    split54tp_tplog_read_ok(tplog_t0, tplog_io_ms, tplog_src, x, y, data->tplog_m8, tplog_reported,
                            data->base_x, data->base_y);
#endif

    lpps_interrupt_enable_when_inactive(data);
}

/* Public API: request that the driver perform the write on its work handler */
int lpps_request_write(const struct device *dev) {
    if (!dev) {
        return -ENODEV;
    }

    struct lpps_data *data = dev->data;
    if (!data) {
        return -ENODEV;
    }

    atomic_set(&data->behavior_calibration_pending, 1);
    return 0;
}

static void lpps_motion_handler(const struct device *gpio_dev, struct gpio_callback *cb,
                                uint32_t pins) {
    struct lpps_data *data = CONTAINER_OF(cb, struct lpps_data, motion_cb);

    ARG_UNUSED(gpio_dev);
    ARG_UNUSED(pins);

    k_work_cancel_delayable(&data->irq_reenable_work);
    lpps_interrupt_disable(data->dev);
    if (atomic_get(&data->suspended)) {
        return; /* ★ 2026-12-02 (手順 337) suspend の途中。割り込みを切るだけで、読ませない */
    }
#if IS_ENABLED(CONFIG_SPLIT54TP_TPLOG)
    atomic_set(&data->tplog_irq_cyc, (atomic_val_t)k_cycle_get_32()); /* ★ 2026-12-28 (手順 581) */
#endif
    LPPS_TPLOG_SRC(data, SPLIT54TP_TPLOG_SRC_IRQ); /* ★ 2026-12-13 (手順 440) */
    k_work_submit_to_queue(LPPS_WQ, &data->motion_work); /* ★ 2026-12-02 (手順 337) */
}

static int lpps_init(const struct device *dev) {
    const struct lpps_config *cfg = dev->config;
    struct lpps_data *data = dev->data;
    int ret;

    if (!device_is_ready(cfg->i2c.bus)) {
        LOG_ERR("I2C bus %s is not ready", cfg->i2c.bus->name);
        return -ENODEV;
    }

    data->dev = dev;
#if LPPS_START_STALL
    lpps_start_stall_data = data; /* ★ 2026-12-10 (手順 406、変えた所 17) 2 秒ごとの自動の読み直しから使う */
#endif

    k_work_init(&data->motion_work, lpps_motion_work_handler);
    k_work_init_delayable(&data->irq_reenable_work, lpps_irq_reenable_work_handler);
    atomic_set(&data->behavior_calibration_pending, 0);
    atomic_set(&data->armed, 0);
    atomic_set(&data->suspended, 0); /* ★ 2026-12-02 (手順 337) */
#if LPPS_WATCH
    k_work_init_delayable(&data->watch_work, lpps_watch_work_handler); /* ★ 2026-11-27 (手順 293) */
#endif

#if DT_INST_NODE_HAS_PROP(0, power_gpios)
    if (gpio_is_ready_dt(&cfg->power_gpio)) {
        ret = gpio_pin_configure_dt(&cfg->power_gpio, GPIO_OUTPUT_INACTIVE);
        if (ret != 0) {
            LOG_ERR("Power pin configuration failed: %d", ret);
            return ret;
        }

        k_sleep(K_MSEC(500));

        ret = gpio_pin_set_dt(&cfg->power_gpio, 1);
        if (ret != 0) {
            LOG_ERR("Power pin set failed: %d", ret);
            return ret;
        }

        k_sleep(K_MSEC(10));
    }
#endif

    if (gpio_is_ready_dt(&cfg->irq_gpio)) {
        ret = gpio_pin_configure_dt(&cfg->irq_gpio, GPIO_INPUT);
        if (ret != 0) {
            LOG_ERR("IRQ pin configuration failed: %d", ret);
            return ret;
        }

        gpio_init_callback(&data->motion_cb, lpps_motion_handler, BIT(cfg->irq_gpio.pin));

        ret = gpio_add_callback_dt(&cfg->irq_gpio, &data->motion_cb);
        if (ret < 0) {
            LOG_ERR("Could not set motion callback: %d", ret);
            return ret;
        }

        LOG_DBG("IRQ pin configured, pin: %d", cfg->irq_gpio.pin);
    }

    if (gpio_is_ready_dt(&cfg->irq_gpio)) {
        atomic_set(&data->armed, 1); /* ★ 2026-11-27 (手順 293) 先に立てる (lpps_interrupt_enable と同じ) */
        ret = lpps_interrupt_configure(dev, GPIO_INT_LEVEL_LOW);
        if (ret != 0) {
            atomic_set(&data->armed, 0);
            LOG_ERR("Motion interrupt configuration failed: %d", ret);
            return ret;
        }
    }

    ret = pm_device_runtime_enable(dev);
    if (ret < 0) {
        LOG_ERR("Failed to enable runtime power management: %d", ret);
        return ret;
    }

    return 0;
}

#ifdef CONFIG_PM_DEVICE
static int lpps_pm_action(const struct device *dev, enum pm_device_action action) {
    const struct lpps_config *cfg = dev->config;
    struct lpps_data *data = dev->data;
    struct k_work_sync sync; /* ★ 2026-12-02 (手順 337) */
    int ret;

    switch (action) {
    case PM_DEVICE_ACTION_SUSPEND:
        /*
         * ★ 2026-12-02 (手順 337、変えた所 14) ドライバの作業は LPPS 専用の列 (別のスレッド) で動くので、ここ (ZMK の眠り。
         *   system work queue) と同時に動くことがある。先に印を立てて、新しく始まる作業と割り込みを止め (どれも最初に見て戻る)、
         *   動いている作業が終わるのを待ってから (I2C の待ちの途中なら最大約 1 秒)、下で割り込みと線を切る。
         *   列が system work queue のとき (OWN_WORK_QUEUE=n) は、ここと同時には動いていないので、待たずに取り消すだけになる。
         */
        atomic_set(&data->suspended, 1);
        (void)k_work_cancel_sync(&data->motion_work, &sync);
        (void)k_work_cancel_delayable_sync(&data->irq_reenable_work, &sync);
#if LPPS_WATCH
        /* ★ 2026-11-27 (手順 293) 見回りも止める */
        (void)k_work_cancel_delayable_sync(&data->watch_work, &sync); /* ★ 2026-12-02 終わるのを待つ */
        data->watching = false;
        /* ★ 2026-11-27 (手順 296) 止まりの途中なら閉じる。★ 2026-11-30 (手順 323) 終わり方 s */
        lpps_watch_stall_close(data, 's');
#endif
#if LPPS_START_STALL
        lpps_start_stall_close(data, 's'); /* ★ 2026-12-10 (手順 406、変えた所 17) */
#endif
        if (gpio_is_ready_dt(&cfg->irq_gpio)) {
            ret = lpps_interrupt_configure(dev, GPIO_INT_DISABLE);
            atomic_set(&data->armed, 0); /* ★ 2026-11-27 */
            if (ret < 0) {
                LOG_ERR("Failed to disable IRQ interrupt: %d", ret);
                return ret;
            }

            ret = gpio_pin_configure(cfg->irq_gpio.port, cfg->irq_gpio.pin,
                                     GPIO_INPUT | GPIO_PULL_DOWN);
            if (ret < 0) {
                LOG_ERR("Failed to disconnect IRQ GPIO: %d", ret);
                return ret;
            }
        }

#if DT_INST_NODE_HAS_PROP(0, power_gpios)
        if (gpio_is_ready_dt(&cfg->power_gpio)) {
            ret = gpio_pin_configure_dt(&cfg->power_gpio, GPIO_DISCONNECTED);
            if (ret < 0) {
                LOG_ERR("Failed to disconnect power: %d", ret);
                return ret;
            }
        }
#endif
        break;

    case PM_DEVICE_ACTION_RESUME:
        atomic_set(&data->suspended, 0); /* ★ 2026-12-02 (手順 337) 作業と割り込みを、また受け付ける */
#if DT_INST_NODE_HAS_PROP(0, power_gpios)
        if (gpio_is_ready_dt(&cfg->power_gpio)) {
            ret = gpio_pin_configure_dt(&cfg->power_gpio, GPIO_OUTPUT_ACTIVE);
            if (ret < 0) {
                LOG_ERR("Failed to enable power: %d", ret);
                return ret;
            }
            k_sleep(K_MSEC(10));
        }
#endif

        if (gpio_is_ready_dt(&cfg->irq_gpio)) {
            ret = gpio_pin_configure_dt(&cfg->irq_gpio, GPIO_INPUT);
            if (ret < 0) {
                LOG_ERR("Failed to configure IRQ GPIO: %d", ret);
                return ret;
            }

            atomic_set(&data->armed, 1); /* ★ 2026-11-27 (手順 293) */
            ret = lpps_interrupt_configure(dev, GPIO_INT_LEVEL_LOW);
            if (ret < 0) {
                atomic_set(&data->armed, 0);
                LOG_ERR("Failed to enable IRQ interrupt: %d", ret);
                return ret;
            }
        }

        break;

    default:
        return -ENOTSUP;
    }

    return 0;
}
#endif

#define LPPS_INIT(n)                                                                               \
    static const struct lpps_config lpps_cfg_##n = {                                               \
        .i2c = I2C_DT_SPEC_INST_GET(n),                                                            \
        .irq_gpio = GPIO_DT_SPEC_INST_GET(n, irq_gpios),                                           \
        .power_gpio = GPIO_DT_SPEC_INST_GET_OR(n, power_gpios, {0}),                               \
    };                                                                                             \
                                                                                                   \
    static struct lpps_data lpps_data_##n;                                                         \
                                                                                                   \
    PM_DEVICE_DT_INST_DEFINE(n, lpps_pm_action);                                                   \
                                                                                                   \
    DEVICE_DT_INST_DEFINE(n, lpps_init, PM_DEVICE_DT_INST_GET(n), &lpps_data_##n, &lpps_cfg_##n,   \
                          POST_KERNEL, CONFIG_INPUT_INIT_PRIORITY, NULL);

DT_INST_FOREACH_STATUS_OKAY(LPPS_INIT)

/*
 * ★ 2026-12-10 (手順 406、変えた所 17) 2 秒ごとの自動の読み直し (src/pointing/lpps_rescue.c の keepalive) が、MOTION が High のときに
 *   3 バイトを読めたら呼ぶ (lpps_raw.h)。押している値なら、動かし始めの止まりを始める (lpps_start_stall_seen)。
 *   呼ぶのは LPPS 専用の列 (ドライバの読み取り・見回りと同じ列 = split54tp_lpps_work_q()) なので、ドライバの値を触ってよい。
 *   CONFIG_SPLIT54TP_LPPS_START_STALL = n (または見回りが無い) なら何もしない。
 */
void split54tp_lpps_seen_while_high(int8_t x, int8_t y) {
#if LPPS_START_STALL
    struct lpps_data *data = lpps_start_stall_data;

    if (data == NULL || atomic_get(&data->suspended)) {
        return;
    }
    lpps_start_stall_seen(data, x, y, k_uptime_get());
#else
    ARG_UNUSED(x);
    ARG_UNUSED(y);
#endif
}

#endif // DT_HAS_COMPAT_STATUS_OKAY(DT_DRV_COMPAT)

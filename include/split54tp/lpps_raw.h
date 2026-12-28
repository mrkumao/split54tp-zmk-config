/*
 * split54tp: 取り込んだ LPPS のドライバ (src/pointing/lpps.c) と、自作の部分をつなぐ口 (2026-11-14)
 *
 *   ドライバは、入力の知らせ (input_report_rel) を差し引いたあとの値でしか出さない (X も Y も 0 なら出さない)。
 *   ドリフトの大きさの表示や TP 校正の判定には、引く前の生の値が要るので、読み取りのたびにここの関数を呼ぶ。
 *   どれもドライバの読み取り (system work queue) の中から呼ばれる。I2C は使わないこと。
 *   keyboard-project/docs/rev7-修正計画.md 手順 205。
 */

#pragma once

#include <stdbool.h> /* ★ 2026-11-27 split54tp_lpps_watch_high */
#include <stdint.h>

#include <zephyr/device.h>

/* ドライバの公開関数 (上流と同じ)。次にドライバが値を読む直前に、校正 (レジスタ 0x04 に 1) を書く */
int lpps_request_write(const struct device *dev);

/* 読み取りのたびの生の値 (X / Y)。src/pointing/lpps_rescue.c (CONFIG_SPLIT54TP_LPPS_RESCUE) が受ける */
void split54tp_lpps_raw_rescue(int8_t x, int8_t y);

/* 読み取りのたびの生の値 (X / Y)。src/behaviors/behavior_tp_calib_local.c (CONFIG_SPLIT54TP_TP_CALIB_LOCAL) が受ける */
void split54tp_lpps_raw_calib(int8_t x, int8_t y);

/* 校正を書いた結果 (0 = 成功、負 = エラー番号)。src/behaviors/behavior_tp_calib_local.c が受ける */
void split54tp_lpps_calib_written(int ret);

/*
 * ★ 2026-12-15 (keyboard-project/docs/rev7-修正計画.md 手順 488) ドライバがこの側の LPPS を最後に読み始めてからの ms
 *   (まだ一度も読んでいなければ UINT32_MAX)。src/pointing/lpps.c にある。ほかと違い、表示の列 (src/display/status_screen.c) から呼ぶ。
 *   I2C は使わない。MOTION の割り込み・Low のまま・見回りで読んだものだけを数える (2 秒ごとの読み直しと TP 復旧のキーは数えない)
 */
uint32_t split54tp_lpps_since_read_ms(void);

/*
 * ★ 2026-12-17 (keyboard-project/docs/rev7-修正計画.md 手順 509) ドライバが最後に「押していた」(引く量を超えた) 値を読んでからの ms
 *   (まだ一度も無ければ UINT32_MAX)。src/pointing/lpps.c にある。表示の列 (src/display/status_screen.c) から呼ぶ。I2C は使わない。
 *   TP を動かしている途中は、OLED に待ちきれずに書かない (CONFIG_SPLIT54TP_OLED_TP_HOLD_MOTION_MAX_MS) のに使う
 */
uint32_t split54tp_lpps_since_active_ms(void);

/*
 * ★ 2026-11-18 読み取りのあと MOTION が Low のまま CONFIG_SPLIT54TP_LPPS_STUCK_MS たったので、もう一度読んだ。
 * src/pointing/lpps_rescue.c (CONFIG_SPLIT54TP_LPPS_RESCUE) が数え、TP 復旧の表示の R に出す。手順 232
 */
void split54tp_lpps_stuck_read(void);

/*
 * ★ 2026-11-27 使っている間の見回り (src/pointing/lpps.c の lpps_watch_work_handler) が呼ぶ。手順 293
 *   split54tp_lpps_watch_low():  L = 待っているのに MOTION が Low のまま (合図の取りこぼし) → ドライバに読ませた
 *   split54tp_lpps_watch_high(): H = 待っていて High のまま読み取りがない → 読み直した。failed = その読み取りが失敗した (E)
 *   src/pointing/lpps_rescue.c (CONFIG_SPLIT54TP_LPPS_RESCUE) が数え、TP 復旧の表示の 2 行目に出す。
 */
void split54tp_lpps_watch_low(void);
/* ★ 2026-11-27 (手順 296) 診断: x / y = 3 バイトの読み取りで読めた値 (失敗なら 0)、dur_ms = 2 回の読み取りにかかった時間
 * ★ 2026-12-09 (手順 396、診断の版 3) pushed = 最後に読めた値が押していた (= 押している途中の止まりの読み直し)。
 *   false = 離したあとの読み直し。押している間の数・失敗と、遅い読み直し (★ 2026-12-10 から 150ms 以上) を分けて数える */
void split54tp_lpps_watch_high(bool failed, int8_t x, int8_t y, uint32_t dur_ms, bool pushed);

/*
 * ★ 2026-11-27 (手順 296) 診断: 動かしている途中に止まった (H の読み直しを始めた) / また読めた。
 *   start_ms = 止まる前の最後の読み取りの時刻、dur_ms = 止まっていた長さ
 * ★ 2026-11-30 (手順 323、診断の版 2) 引数を変えた:
 *   begin の p = 止まる直前 (最後に読めた) 生の値の大きさ max(|x|, |y|)。
 *   end の kind = 止まりのあと最初のドライバの読み取りの結果:
 *     'r' = 読めて、離していた (引く量以下) / 'p' = 読めて、押していた / 'f' = 読み取りが失敗した / 's' = PM の suspend で閉じた。
 *     'h' (成功した読み直しの直後) は、lpps_rescue.c が split54tp_lpps_note_reread の時刻から決める。
 */
void split54tp_lpps_stall_begin(int64_t start_ms, uint8_t p);
/* ★ 2026-12-28 (手順 581) 動かしている途中の止まりで、早めに 1 回だけ読んで LPPS を起こす (src/pointing/lpps_rescue.c。
 *   ドライバの見回りから呼ぶ。LPPS 専用の列)。CONFIG_SPLIT54TP_LPPS_EARLY_REREAD_MS > 0 のときだけある。p = 止まる直前の値 */
void split54tp_lpps_early_reread(uint8_t p);
void split54tp_lpps_stall_end(uint32_t dur_ms, char kind);

/*
 * ★ 2026-12-10 (手順 406、診断の版 4) 動かし始めの止まり (src/pointing/lpps.c の「変えた所 17」)。
 *   指を離していたあとに押したのに LPPS が合図を出さず、MOTION が High のときの読み直しで押している値が読めた。
 *   begin の start_ms = 見つけた時刻。end の dur_ms = 見つけてからの長さ、kind = 'p' / 'r' / 'f' / 's' (上と同じ)、
 *   'n' = 読み直しで離している値が読めた (LPPS は最後まで合図を出さなかった) / 'z' = 見つけてから 30 秒たった。
 *   'h' (成功した読み直しの直後) は、上と同じく lpps_rescue.c が決める。
 *   src/pointing/lpps_rescue.c が数え、TP 復旧の表示の 1 ページ目 2 行目の Q に出す。
 */
void split54tp_lpps_qstall_begin(int64_t start_ms);
void split54tp_lpps_qstall_end(uint32_t dur_ms, char kind);

/*
 * ★ 2026-12-10 (手順 406、変えた所 17) 2 秒ごとの自動の読み直し (src/pointing/lpps_rescue.c) が、MOTION が High のときに
 *   3 バイトを読めたら呼ぶ。ドライバ (src/pointing/lpps.c) が、押している値かを見て動かし始めの止まりを始める。
 *   LPPS 専用の列 (split54tp_lpps_work_q()) から呼ぶこと (ドライバの値を触るため)。
 */
void split54tp_lpps_seen_while_high(int8_t x, int8_t y);

/*
 * ★ 2026-11-30 (手順 323) LPPS を MOTION と関係なく読み直した (見回りの H・2 秒の読み直し・TP 復旧)。
 *   ok = 3 バイトの読み取りが成功した。止まりの終わり方 'h' の判定に使う (src/pointing/lpps_rescue.c)
 */
void split54tp_lpps_note_reread(bool ok);

/*
 * ★ 2026-12-09 (手順 388、診断) 止まっている間に読んだ値をどうしたか (src/pointing/lpps.c の lpps_stall_poll_use、変えた所 16)。
 *   what: 'u' = 使った (lpps_filter に渡した) / 'c' = 値が前と変わった (x・y・z のどれか) /
 *         's' = 押している値が変わらないので使わなかった / 'm' = 大きすぎて使わなかった /
 *         'f' = 失敗が続いた・遅い失敗で、続けて読むのをやめた
 *   src/pointing/lpps_rescue.c が数え、TP 復旧の表示の 2 ページ目に出す。
 */
void split54tp_lpps_poll_note(char what);

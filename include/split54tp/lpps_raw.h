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
/* ★ 2026-11-27 (手順 296) 診断: x / y = 3 バイトの読み取りで読めた値 (失敗なら 0)、dur_ms = 2 回の読み取りにかかった時間 */
void split54tp_lpps_watch_high(bool failed, int8_t x, int8_t y, uint32_t dur_ms);

/*
 * ★ 2026-11-27 (手順 296) 診断: 動かしている途中に止まった (H の読み直しを始めた) / また読めた。
 *   start_ms = 止まる前の最後の読み取りの時刻、dur_ms = 止まっていた長さ、revived = H の読み直しのすぐあと (50ms 以内) に戻った
 */
void split54tp_lpps_stall_begin(int64_t start_ms);
void split54tp_lpps_stall_end(uint32_t dur_ms, bool revived);

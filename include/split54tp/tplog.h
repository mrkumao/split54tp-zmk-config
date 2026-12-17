/*
 * ★ 2026-12-13 (keyboard-project/docs/rev7-修正計画.md 手順 440) TP の記録 (src/pointing/tplog.c)。
 *   CONFIG_SPLIT54TP_TPLOG = n のときは、下の口はどれも何もしない (呼ぶ側に #if を書かなくてよい)。
 */

#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <zephyr/sys/util.h>

struct split54tp_lpps_reread_result;

/* 読み取りの元 (ドライバの motion_work を入れた所) */
#define SPLIT54TP_TPLOG_SRC_IRQ 'i'   /* MOTION の割り込み */
#define SPLIT54TP_TPLOG_SRC_STUCK 's' /* 読んだあと Low のまま (CONFIG_SPLIT54TP_LPPS_STUCK_MS) */
#define SPLIT54TP_TPLOG_SRC_WATCH 'w' /* 見回りの L (待っているのに Low) */

#if IS_ENABLED(CONFIG_SPLIT54TP_TPLOG)

/* ドライバが LPPS を読むたび (LPPS 専用の列)。t = 読み始めた時刻 (k_uptime_get_32)、io_ms = 読み取りにかかった時間。
 * 読めたとき: x / y = 生の値、m8 = 基準を引いた力の大きさ (256 倍)、reported = 動きとして知らせた、bx / by = 基準 (65536 倍) */
void split54tp_tplog_read_ok(uint32_t t, uint32_t io_ms, char src, int8_t x, int8_t y, int32_t m8,
                             bool reported, int32_t bx, int32_t by);
void split54tp_tplog_read_fail(uint32_t t, uint32_t io_ms, char src, int ret);
/* 押している途中の止まりが終わった (src/pointing/lpps_rescue.c)。kind = 'r' 'p' 'h' 'f' 's'、p = 止まる直前の値 */
void split54tp_tplog_stall(uint32_t dur_ms, char kind, uint8_t p);
/* OLED に書いた (src/pointing/lpps_rescue.c の split54tp_display_note_write) */
void split54tp_tplog_disp(void);
/* TP 復旧のキーで読み直した (src/behaviors/behavior_tp_fix.c)。前後の記録を本体に残し、すぐ保存する */
void split54tp_tplog_fix(const struct split54tp_lpps_reread_result *r);
/* TP 校正のキーを押した (written = false) / 校正を書いた (written = true、ret = 結果) */
void split54tp_tplog_calib(bool written, int ret);
/* ★ 2026-12-13 (手順 449、試し C) 置いている間の 2 秒ごとの読み取り (src/pointing/lpps_rescue.c の keepalive、LPPS 専用の列)。
 * 回数を数え、MOTION が Low だった (ドライバが合図を拾えていなかった) か、High なのに押している値が読めた (合図が出ていない止まり)
 * ときだけ A を残す */
void split54tp_tplog_keepalive(const struct split54tp_lpps_reread_result *r);
/* ★ 2026-12-15 (手順 488) TP を使っている間、OLED に書くのを待たせたあと、書いた (src/display/status_screen.c)。
 * waited_ms = 待った時間、since_read_ms = ドライバが最後に LPPS を読んでから、forced = 待ちきれずに書いた (TP の動きと重なった)、
 * what = 'r' 描き直し / 'f' 1 分ごとの全部の書き直し。D を残す (本体に残すのは forced だけ)
 * ★ 2026-12-16 (手順 497) 本体には残さない (RAM だけ)
 * ★ 2026-12-18 (手順 536) waited_ms が CONFIG_SPLIT54TP_TPLOG_OLED_HOLD_KEEP_MS 以上なら本体にも残す */
void split54tp_tplog_oled_hold(uint32_t waited_ms, uint32_t since_read_ms, bool forced, char what);
/* ★ 2026-12-18 (手順 536) OLED を待たせている途中で、待ちが CONFIG_SPLIT54TP_TPLOG_OLED_HOLD_KEEP_MS を超えた
 * (まだ書いていない)。待ち 1 回につき 1 度だけ呼ぶ。D (b = 2) を本体にも残す */
void split54tp_tplog_oled_hold_long(uint32_t waited_ms, uint32_t since_read_ms, char what);

#else

static inline void split54tp_tplog_read_ok(uint32_t t, uint32_t io_ms, char src, int8_t x,
                                           int8_t y, int32_t m8, bool reported, int32_t bx,
                                           int32_t by) {}
static inline void split54tp_tplog_read_fail(uint32_t t, uint32_t io_ms, char src, int ret) {}
static inline void split54tp_tplog_stall(uint32_t dur_ms, char kind, uint8_t p) {}
static inline void split54tp_tplog_disp(void) {}
static inline void split54tp_tplog_fix(const struct split54tp_lpps_reread_result *r) {}
static inline void split54tp_tplog_calib(bool written, int ret) {}
static inline void split54tp_tplog_keepalive(const struct split54tp_lpps_reread_result *r) {}
static inline void split54tp_tplog_oled_hold(uint32_t waited_ms, uint32_t since_read_ms, bool forced,
                                             char what) {}
static inline void split54tp_tplog_oled_hold_long(uint32_t waited_ms, uint32_t since_read_ms,
                                                  char what) {}

#endif

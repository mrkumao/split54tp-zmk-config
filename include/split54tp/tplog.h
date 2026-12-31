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

/* ★ 2026-12-28 (手順 581) 読み取り 1 回の受け渡し (src/pointing/lpps.c の lpps_close_read)。時間は us (0xFFFF = なし。約 65 ms で頭打ち) */
struct split54tp_tplog_hs {
    uint16_t wait_us;  /* MOTION の割り込みから読み始めまで */
    uint16_t read_us;  /* 3 バイトの読み取り */
    uint16_t gap_us;   /* 3 バイトの終わりから、閉じる 1 バイトの読み始めまで */
    uint16_t close_us; /* 閉じる 1 バイトの読み取り */
    uint8_t flags;     /* 下の 4 つ (4 ビット) */
};
#define SPLIT54TP_HS_MID_HIGH BIT(0)   /* 閉じる 1 バイトの直前に、MOTION がもう High だった */
#define SPLIT54TP_HS_AFTER_LOW BIT(1)  /* 閉じる 1 バイトの直後に、MOTION がまだ Low だった */
#define SPLIT54TP_HS_CLOSE_FAIL BIT(2) /* 閉じる 1 バイトの失敗 */
#define SPLIT54TP_HS_READ_FAIL BIT(3)  /* 3 バイトの失敗 */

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
/* ★ 2026-12-28 (手順 581) ドライバの読み取り 1 回の受け渡し (LPPS 専用の列)。数を数え、直近の 2 回を覚える */
void split54tp_tplog_hs(const struct split54tp_tplog_hs *hs);
/* ★ 2026-12-28 (手順 581) 押している途中の止まりに気づいた (src/pointing/lpps.c の見回り)。直前の 2 回の受け渡しを取っておく */
void split54tp_tplog_stall_begin(void);
/* ★ 2026-12-28 (手順 581) 止まりの途中で、早めに 1 回読んだ (src/pointing/lpps_rescue.c)。p = 止まる直前の値、io_ms = かかった時間 */
void split54tp_tplog_early(const struct split54tp_lpps_reread_result *r, uint8_t p, uint32_t io_ms);
/* ★ 2026-12-30 (手順 597) OLED の初期設定の結果 (src/display/oled_init.c)。tries = 試した回数、ms = 最初に試してから、
 * err = 0 ならできた (ほかはエラー番号)、late = 起動のあとに裏でやり直した。1 回でできたときは記録 (O) を残さない */
void split54tp_tplog_oled_init(uint32_t tries, uint32_t ms, int err, bool late);
/* ★ 2026-12-31 (手順 609) 止まった場所の見張り (src/stuck_watch.c)。Q を 1 件入れる (keep = 本体にも残す)。b と v の中身は stuck_watch.c の頭 */
void split54tp_tplog_stuck(uint8_t b, const uint16_t v[8], bool keep);
/* ★ 2026-12-31 (手順 609) 残した記録を、呼んだスレッドで今すぐ保存する (変わっていなければ書かない。割り込みからは呼ばない) */
void split54tp_tplog_save_now(void);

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
static inline void split54tp_tplog_stall_begin(void) {}
static inline void split54tp_tplog_early(const struct split54tp_lpps_reread_result *r, uint8_t p,
                                         uint32_t io_ms) {}
static inline void split54tp_tplog_oled_init(uint32_t tries, uint32_t ms, int err, bool late) {}
static inline void split54tp_tplog_stuck(uint8_t b, const uint16_t v[8], bool keep) {}
static inline void split54tp_tplog_save_now(void) {}

#endif

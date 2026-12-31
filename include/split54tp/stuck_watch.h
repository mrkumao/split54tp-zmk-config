/*
 * ★ 2026-12-31 (keyboard-project/docs/rev7-修正計画.md 手順 609) 止まった場所の見張り (src/stuck_watch.c)。右 (セントラル) だけ。
 *   CONFIG_SPLIT54TP_STUCK_WATCH = n のときは、下の口はどれも何もしない (呼ぶ側に #if を書かなくてよい)。
 */

#pragma once

#include <stddef.h>
#include <stdint.h>
#include <zephyr/sys/util.h>

/* 記録 Q の b の下 3 ビット = どこ */
#define SPLIT54TP_STUCK_SYS 0    /* system work queue (キーの読み取り・キーマップ・左から届いたキー) */
#define SPLIT54TP_STUCK_HOG 1    /* Bluetooth で PC へ送る列 (キー・音量など・TP。ZMK の app/src/hog.c) */
#define SPLIT54TP_STUCK_LPPS 2   /* TP の読み取りの列 (src/pointing/lpps_wq.c) */
#define SPLIT54TP_STUCK_DISP 3   /* OLED の列 */
#define SPLIT54TP_STUCK_LOW 4    /* ZMK の裏の作業の列 (電池の値など) */
#define SPLIT54TP_STUCK_N 5
#define SPLIT54TP_STUCK_NOTIFY 6 /* 列は動いているが、PC へ送るのが失敗し続けた */
#define SPLIT54TP_STUCK_MANUAL 7 /* TP 復旧のキーを押したときの様子 */
#define SPLIT54TP_STUCK_ENDED 0x80 /* b に足す = 動き出した (送れるようになった) */

#if IS_ENABLED(CONFIG_SPLIT54TP_STUCK_WATCH)

/* 今の様子を Q に残す (TP 復旧のキーから。すぐ戻る。残すのは見張りのスレッド) */
void split54tp_stuck_snapshot(void);
/* 読み出しの見出しの行 (#QW・#QN)。line = 0 から。もう無ければ 0 を返す */
int split54tp_stuck_text(int line, char *b, size_t n);

#else

static inline void split54tp_stuck_snapshot(void) {}
static inline int split54tp_stuck_text(int line, char *b, size_t n) { return 0; }

#endif

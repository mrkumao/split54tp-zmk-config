/*
 * split54tp: スクロールの速さの曲線 (2026-12-04、keyboard-project/docs/rev7-修正計画.md 手順 338)
 *
 *   ・背景: ユーザー「スクロールがじわっと動き始めて急に爆速で動く。もう少しスムーズに」。
 *     ドライバ (src/pointing/lpps.c の lpps_filter) は、1 回の読み取りで知らせる値を
 *     弱い力の幅では 1 のまま (平らな所)、その先は力にほぼ比例して増やす (カーソルを細かく合わせるための曲線)。
 *     スクロールは今までその値に段の倍率 (‰) を掛けるだけだったので、
 *     平らな所 (1) から、少し強く押した 15、強く押した 49 まで、速さがそのまま 15 倍・49 倍になっていた。
 *   ・ここでは 1 回の値 v を √|v| に縮める (向きはそのまま)。1 → 1、4 → 2、15 → 3.9、49 → 7、112 → 10.6。
 *     動き始め (平らな所の 1) の速さは変わらず、強く押したときの速さの伸びが小さくなる。
 *   ・計算は整数。√|v| の 16 倍を返す (√1 = 16 ちょうど)。|v| は 65535 で頭打ち (掛け算があふれないように)。
 *   ・使うのは src/pointing/input_processor_tp_speed.c の sqrt-curve (split54tp.dtsi の tp_scroll_speed)。
 *     手元の確かめ (ホストの C) からも読むので、Zephyr のヘッダは入れない。
 */

#pragma once

#include <stdint.h>

/* split54tp_sqrt_curve16() の 1 (= √1) */
#define SPLIT54TP_CURVE_ONE 16

/* 切り捨ての整数の平方根 (1 桁ずつ求めるやり方。ループは最大 16 回) */
static inline uint32_t split54tp_isqrt_u32(uint32_t n) {
    uint32_t root = 0;
    uint32_t bit = 1u << 30;

    while (bit > n) {
        bit >>= 2;
    }
    while (bit != 0) {
        if (n >= root + bit) {
            n -= root + bit;
            root = (root >> 1) + bit;
        } else {
            root >>= 1;
        }
        bit >>= 2;
    }
    return root;
}

/* √|v| × 16 (切り捨て)。符号は v と同じ。v = 0 なら 0 */
static inline int32_t split54tp_sqrt_curve16(int32_t v) {
    uint32_t a = (v < 0) ? (uint32_t)(-(int64_t)v) : (uint32_t)v;

    if (a > 65535u) {
        a = 65535u;
    }

    const int32_t r = (int32_t)split54tp_isqrt_u32(a * (uint32_t)(SPLIT54TP_CURVE_ONE * SPLIT54TP_CURVE_ONE));

    return (v < 0) ? -r : r;
}

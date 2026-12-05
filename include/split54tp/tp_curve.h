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
 *
 * ★ 2026-12-05 2/3 乗の曲線を足した (rev7-修正計画.md 手順 338 の続き。ユーザーが案 C2 を選んだ)。
 *   ・背景: √ で「爆速」は収まったが、段を S8 に上げて使うと、いちばん遅い速さ (v = 1) も上がり (約 8 刻み/秒)、
 *     ゆっくりスクロールしたいときに速い。√ は v = 1 → 112 で 10.6 倍にしか伸びないので、段で全体を下げると強く押したときが遅くなる。
 *   ・ここでは v を |v|^(2/3) にする。1 → 1、4 → 2.5、15 → 6.1、49 → 13.4、112 → 23.2 (√ より伸びが大きい)。
 *     段を 2 つ下げる (S8 → S6) と、いちばん遅い速さは約半分、強く押したとき (v = 49 前後) は √・S8 とほぼ同じになる。
 *   ・計算は整数。|v|^(2/3) の 16 倍 = 立方根 (|v|² × 16³) を返す (1 → 16 ちょうど。√ と同じ 16 倍なので、割る数の扱いも同じ)。
 *     |v| は 65535 で頭打ち (|v|² × 4096 < 2^45。64 ビットで計算する)。
 *
 * ★ 2026-12-05 (2 回目) 3/4 乗の曲線 split54tp_pow34_curve16() を足した (手順 352。下の説明)。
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

/* ★ 2026-12-05 切り捨ての整数の立方根 (x < 2^45 のとき。答えは 2^15 未満なので、二分探索で 15 回) */
static inline uint32_t split54tp_icbrt_u64(uint64_t x) {
    uint32_t lo = 0;
    uint32_t hi = 1u << 15; /* hi^3 = 2^45 > x */

    while (hi - lo > 1) {
        const uint32_t mid = lo + (hi - lo) / 2;

        if ((uint64_t)mid * mid * mid <= x) {
            lo = mid;
        } else {
            hi = mid;
        }
    }
    return lo;
}

/* ★ 2026-12-05 |v|^(2/3) × 16 (切り捨て)。符号は v と同じ。v = 0 なら 0 */
static inline int32_t split54tp_pow23_curve16(int32_t v) {
    uint64_t a = (v < 0) ? (uint64_t)(-(int64_t)v) : (uint64_t)v;

    if (a > 65535u) {
        a = 65535u;
    }

    const uint64_t one3 = (uint64_t)SPLIT54TP_CURVE_ONE * SPLIT54TP_CURVE_ONE * SPLIT54TP_CURVE_ONE; /* 16³ = 4096 */
    const int32_t r = (int32_t)split54tp_icbrt_u64(a * a * one3);

    return (v < 0) ? -r : r;
}

/*
 * ★ 2026-12-05 (2 回目) 3/4 乗の曲線を足した (rev7-修正計画.md 手順 352。ユーザーが案 D を選んだ)。
 *   ・背景: 2/3 乗を S5 で使って「S4 の速さが少し続き、徐々に上がっていくのがよい」(ユーザー)。
 *     段を S4 にして 3/4 乗にすると、いちばん遅い速さ (v = 1) は S4 のまま、強く押したとき (v = 112) は 2/3 乗・S5 とほぼ同じ (+4%)。
 *     1 → 1、4 → 2.83、15 → 7.6、49 → 18.5、112 → 34.4。
 *   ・計算は整数。|v|^(3/4) の 16 倍 = 4 乗根 (|v|³ × 16⁴) を返す (1 → 16 ちょうど。√ と同じ 16 倍なので、割る数の扱いも同じ)。
 *     |v| は 65535 で頭打ち ((2^16 − 1)³ × 2^16 < 2^64。64 ビットで計算する)。
 */

/* ★ 2026-12-05 切り捨ての整数の 4 乗根 (x < 2^64。答えは 2^16 未満なので、二分探索で 16 回。mid ≤ 65535 なので mid^4 < 2^64) */
static inline uint32_t split54tp_iroot4_u64(uint64_t x) {
    uint32_t lo = 0;
    uint32_t hi = 1u << 16;

    while (hi - lo > 1) {
        const uint32_t mid = lo + (hi - lo) / 2;
        const uint64_t m2 = (uint64_t)mid * mid;

        if (m2 * m2 <= x) {
            lo = mid;
        } else {
            hi = mid;
        }
    }
    return lo;
}

/* ★ 2026-12-05 |v|^(3/4) × 16 (切り捨て)。符号は v と同じ。v = 0 なら 0 */
static inline int32_t split54tp_pow34_curve16(int32_t v) {
    uint64_t a = (v < 0) ? (uint64_t)(-(int64_t)v) : (uint64_t)v;

    if (a > 65535u) {
        a = 65535u;
    }

    const uint64_t one4 = (uint64_t)SPLIT54TP_CURVE_ONE * SPLIT54TP_CURVE_ONE * SPLIT54TP_CURVE_ONE *
                          SPLIT54TP_CURVE_ONE; /* 16⁴ = 65536 */
    const int32_t r = (int32_t)split54tp_iroot4_u64(a * a * a * one4);

    return (v < 0) ? -r : r;
}

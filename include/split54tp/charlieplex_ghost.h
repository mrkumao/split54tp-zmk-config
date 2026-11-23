/*
 * split54tp: charlieplex の 2 キーゴーストを捨てる判定 (2026-11-23 新規)
 *
 * ゴーストの起き方:
 *   charlieplex では RC(駆動, 受信) のキーが「駆動線 → ダイオード → 受信線」の向きにつながる。
 *   キー A = RC(r, j) と B = RC(j, c) を同時に押すと、線 r を駆動したときに
 *   r → A → 線 j → B → 線 c と電流が流れ、押していない RC(r, c) も押されたように読める。
 *   例 (左): 5 = RC(3,2) と 1 = RC(2,6) → Q = RC(3,6)、5 と 2 = RC(2,5) → S = RC(3,5)。
 *
 * 判定:
 *   RC(r, c) が「押された」に変わるとき、「キーがある位置」(配線表 = matrix transform の map) のうち
 *   いまつながって読める位置 (今回か前回のスキャン) だけを道にして、RC(r, c) 自身を使わずに
 *   線 r から線 c へたどり着けるなら、ほかのキーの鎖で説明できる = ゴーストとして送らない。
 *   3 キー以上の鎖も同じ判定で捨てられる。
 *   キーが無い位置を道にしないのは、向きが逆の 2 キー (例: E = RC(1,5) と F = RC(5,1)) を押しているとき、
 *   本物の S = RC(3,5) が「S → F で読める RC(3,1) + E」という S 自身を使った説明で捨てられないため
 *   (RC(3,1) にはキーが無いので、S は本物と分かる)。
 *   送らなかったキーは、ドライバが「離れた」と判定するまで黙らせる (離した知らせも送らない)。
 *   黙らせているキーが、鎖なしで続けて押されて読めたら (既定 5ms)、本物として「押された」を送る。
 *   (鎖が切れて「離れた」と判定される前 = 15ms 以内に、本物のそのキーを押したとき。
 *    これが無いと、そのキーが出ないままになる)
 *
 * 代償 (電気的に区別できないため):
 *   RC(r, j) と RC(j, c) を押したまま本当に RC(r, c) を押しても、鎖が切れるまでは出ない
 *   (例: 5 と 1 を押したまま Q。5 か 1 を離したときに Q をまだ押していれば、そこで出る)。
 *   先に RC(r, c) を押していた場合はそのまま出る。
 *
 * Zephyr に依存しない (Mac 上のテストでもそのまま使う)。
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

/* 線の数の上限 (1 線 = 16 ビットの 1 行)。split54tp は 7 本 */
#define CPLX_GHOST_MAX_LINES 16

struct cplx_ghost {
    /* raw[r] のビット c = 今回のスキャンで RC(r, c) が読めた (デバウンス前) */
    uint16_t raw[CPLX_GHOST_MAX_LINES];
    /* 前回のスキャンの raw (鎖のキーの接点が判定の瞬間だけ跳ねても取りこぼさないため) */
    uint16_t raw_prev[CPLX_GHOST_MAX_LINES];
    /* 押されたと送らなかったキー (ゴースト)。離れたと判定されるまで黙らせる */
    uint16_t muted[CPLX_GHOST_MAX_LINES];
    /* 黙らせているキーが、鎖なしで続けて押されて読めている時間 (ms) */
    uint8_t unexplained_ms[CPLX_GHOST_MAX_LINES][CPLX_GHOST_MAX_LINES];
    /* keys[r] のビット c = RC(r, c) にキーがある。分からないときは全部 1 (安全側 = よけいに捨てる) */
    uint16_t keys[CPLX_GHOST_MAX_LINES];
};

/* キーがある位置を全部「ある」にする (配線表が無いとき) */
static inline void cplx_ghost_keys_all(struct cplx_ghost *g) {
    memset(g->keys, 0xff, sizeof(g->keys));
}

/* キーがある位置を空にする (このあと cplx_ghost_add_key で足す) */
static inline void cplx_ghost_keys_clear(struct cplx_ghost *g) {
    memset(g->keys, 0, sizeof(g->keys));
}

/* RC(r, c) にキーがある */
static inline void cplx_ghost_add_key(struct cplx_ghost *g, int row, int col) {
    if (row >= 0 && row < CPLX_GHOST_MAX_LINES && col >= 0 && col < CPLX_GHOST_MAX_LINES) {
        g->keys[row] |= (uint16_t)(1u << col);
    }
}

/* スキャンを再開するとき (読み取りの記録だけ消す。黙らせているキーは残す) */
static inline void cplx_ghost_reset_raw(struct cplx_ghost *g) {
    memset(g->raw, 0, sizeof(g->raw));
    memset(g->raw_prev, 0, sizeof(g->raw_prev));
}

/* 1 回のスキャンの読み取りを始める前に呼ぶ */
static inline void cplx_ghost_begin_scan(struct cplx_ghost *g) {
    memcpy(g->raw_prev, g->raw, sizeof(g->raw));
    memset(g->raw, 0, sizeof(g->raw));
}

/* 読み取った値 (デバウンス前) を記録する */
static inline void cplx_ghost_set_raw(struct cplx_ghost *g, int row, int col, bool active) {
    if (active) {
        g->raw[row] |= (uint16_t)(1u << col);
    }
}

/*
 * RC(r, c) が、ほかのキーの鎖で説明できるか (= ゴーストの可能性)。
 * 道 = キーがあって、今回か前回のスキャンでつながって読めた位置。RC(r, c) 自身は道にしない。
 */
static inline bool cplx_ghost_is_phantom(const struct cplx_ghost *g, int lines, int row, int col) {
    uint16_t adj[CPLX_GHOST_MAX_LINES];
    for (int j = 0; j < lines; j++) {
        adj[j] = (uint16_t)((g->raw[j] | g->raw_prev[j]) & g->keys[j]);
    }
    adj[row] &= (uint16_t)~(1u << col);

    /* 線 r から道をたどって届く線 */
    uint16_t seen = 0;
    uint16_t frontier = (uint16_t)(1u << row);
    while (frontier) {
        uint16_t next = 0;
        for (int j = 0; j < lines; j++) {
            if (frontier & (1u << j)) {
                next |= adj[j];
            }
        }
        next &= (uint16_t)~seen;
        seen |= next;
        frontier = next;
    }
    return (seen & (1u << col)) != 0;
}

/*
 * デバウンス後の変化 (押された / 離れた) を送ってよいか。false なら送らない。
 * 押された: 鎖で説明できるならゴーストとして黙らせる。
 * 離れた:   黙らせていたキーなら、黙らせるのをやめて何も送らない。
 */
static inline bool cplx_ghost_should_report(struct cplx_ghost *g, int lines, int row, int col,
                                            bool pressed) {
    const uint16_t bit = (uint16_t)(1u << col);

    if (pressed) {
        if (cplx_ghost_is_phantom(g, lines, row, col)) {
            g->muted[row] |= bit;
            g->unexplained_ms[row][col] = 0;
            return false;
        }
        return true;
    }

    if (g->muted[row] & bit) {
        g->muted[row] &= (uint16_t)~bit;
        g->unexplained_ms[row][col] = 0;
        return false;
    }
    return true;
}

/*
 * 変化が無かった「押されている」キーについて、スキャンごとに呼ぶ。
 * 黙らせているキーが、鎖なしで rescue_ms 以上続けて押されて読めたら、黙らせるのをやめて true を返す
 * (= いま「押された」を送る)。鎖が残っている・読めないスキャンがあれば数え直す。
 */
static inline bool cplx_ghost_check_muted(struct cplx_ghost *g, int lines, int row, int col,
                                          int elapsed_ms, int rescue_ms) {
    const uint16_t bit = (uint16_t)(1u << col);

    if (!(g->muted[row] & bit)) {
        return false;
    }

    if ((g->raw[row] & bit) && !cplx_ghost_is_phantom(g, lines, row, col)) {
        int ms = g->unexplained_ms[row][col] + elapsed_ms;
        if (ms >= rescue_ms) {
            g->muted[row] &= (uint16_t)~bit;
            g->unexplained_ms[row][col] = 0;
            return true;
        }
        g->unexplained_ms[row][col] = (uint8_t)(ms > 255 ? 255 : ms);
    } else {
        g->unexplained_ms[row][col] = 0;
    }
    return false;
}

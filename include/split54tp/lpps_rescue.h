/*
 * split54tp: LPPS の読み直し (src/pointing/lpps_rescue.c) の外向けの口 (2026-11-11)
 *
 *   ・split54tp_lpps_reread()  ドライバが MOTION のたびにするのと同じ読み取り (3 バイト → バスを閉じる 1 バイト) をする。
 *     ⚠ system work queue の中から呼ぶこと。ドライバの読み取り (motion_work) と同じ queue にして、同時に読まないようにしている。
 *     TP 復旧のキー (behavior_tp_fix.c) と、自動の読み直し (lpps_rescue.c) が使う。
 *   ・split54tp_lpps_take_counts()  自分の側の LPPS から来た入力の通知の数 (値が 0 / 0 でない) を返し、0 に戻す。
 *     ★ 2026-11-11 OLED が 30 秒で消えない原因 (0 の通知が ZMK に「操作」と数えられているか) を確かめるため。
 *   左右どちらのビルドにも入る。
 */

#pragma once

#include <stdbool.h>
#include <stdint.h>

struct split54tp_lpps_reread_result {
    int8_t motion_before; /* MOTION の線: 0 = Low (LPPS が「読んで」と言っている) / 1 = High / -1 = 読めない */
    int8_t motion_after;  /* 読み取りのあと (check_after が false なら -1) */
    int16_t read_ret;     /* 3 バイトの読み取りの結果 (0 = 成功、負 = エラー番号) */
    int16_t close_ret;    /* バスを閉じる 1 バイトの読み取りの結果 */
    int8_t x;             /* ★ 2026-12-10 (手順 406) 3 バイトで読めた値 (read_ret が 0 のときだけ意味がある) */
    int8_t y;
};

/* check_after = true なら、読み取りのあと少し待ってから MOTION をもう一度読む (表示用) */
void split54tp_lpps_reread(struct split54tp_lpps_reread_result *r, bool check_after);

/*
 * 前に呼んでから今までの、入力の通知の数 (zero = 値が 0、move = 値が 0 でない) と、
 * 動きの値の最大 (max_value = X / Y の絶対値。★ 2026-11-11 (3 回目) ドリフトの大きさの確認用)。呼ぶと 0 に戻す
 */
void split54tp_lpps_take_counts(uint32_t *zero, uint32_t *move, uint32_t *max_value);

/*
 * ★ 2026-11-18 前に呼んでから今までの、止まりかけを読み直した回数。呼ぶと 0 に戻す (手順 232)
 *   stuck = ドライバが「読み取りのあと MOTION が Low のまま」で読み直した回数 (src/pointing/lpps.c、CONFIG_SPLIT54TP_LPPS_STUCK_MS)
 *   keepalive_low = 自動の読み直し (2 秒) が、MOTION が Low のときに読んだ回数 (= ドライバが合図を拾えていなかった見込み)
 */
void split54tp_lpps_take_stuck_counts(uint32_t *stuck, uint32_t *keepalive_low);

/*
 * ★ 2026-11-27 前に呼んでから今までの、使っている間の見回り (src/pointing/lpps.c) の数。呼ぶと 0 に戻す (手順 293)
 *   low = L: 待っているのに MOTION が Low のまま → ドライバに読ませた (合図の取りこぼし)
 *   high = H: 待っていて High のまま読み取りがない → 読み直した (LPPS が合図を出していない)
 *   err = E: H の読み直しのうち、I2C の読み取りが失敗した
 * ★ 2026-11-27 (2 回目、手順 296) 診断の数を足し、構造体で返すようにした
 */
struct split54tp_lpps_watch_counts {
    uint32_t low;            /* L */
    uint32_t high;           /* H */
    uint32_t err;            /* E */
    uint32_t stalls;         /* N: 動かしている途中に止まった (H の読み直しを始めた) 回数 */
    uint32_t revived;        /* そのうち、H の読み直しの直後 (50ms 以内) に戻った回数 */
    uint32_t stall_max_ms;   /* S: 止まっていた長さの最長 (ms)。今も止まっているなら、その長さも入る */
    bool stall_now;          /* 今も止まっている */
    uint32_t value_max;      /* X: H の読み直しで読めた値 (X / Y) の大きさの最大。0 = 止まっている間、LPPS は 0 を返していた */
    uint32_t read_max_ms;    /* T: H の読み直し 1 回 (3 バイト + 閉じる 1 バイト) にかかった時間の最長 (ms) */
    int32_t display_min_ms;  /* D: 止まりの始まりと OLED への書き込みの近さの最小 (ms)。-1 = 止まりがない / OLED の書き込みがまだない */
    /* ★ 2026-11-30 (手順 323、診断の版 2)。stall_max_ms / revived は前と同じ意味で残す (revived = 終わり方 h の数) */
    uint32_t long_stalls;    /* K: 1 秒以上の止まり (閉じたもの) の数 */
    uint32_t long_hard;      /* U: そのうち、止まる直前の値 P が 100 以上だった数 */
    uint32_t long_end_r;     /* K の終わり方: r = 離していた */
    uint32_t long_end_p;     /*               p = 押していた */
    uint32_t long_end_h;     /*               h = 成功した読み直し (見回り・2 秒・TP 復旧) の直後 (50ms 以内) */
    uint32_t long_end_f;     /*               f = 読み取りが失敗した */
    uint32_t long_end_s;     /*               s = PM の suspend */
    uint32_t show_ms;        /* S: 表示する止まりの長さ。今止まっていればその止まり、でなければ閉じた止まりの最長 */
    char show_end;           /* その終わり方。'*' = 今も止まっている / 'r' 'p' 'h' 'f' 's' / 0 = 止まりがない */
    uint32_t show_p;         /* P: その止まりの直前の値 (生の値の大きさ max(|x|, |y|)) */
    int32_t since_read_ms;   /* G: 数を取った時点で、ドライバが最後に読めてから (ms)。-1 = まだ読めていない */
    /* ★ 2026-12-09 (手順 388、診断) 止まっている間に読んだ値をどうしたか (src/pointing/lpps.c の「変えた所 16」)。
     *   TP 復旧の表示の 2 ページ目に、上の high (R)・err (E)・read_max_ms (T) と一緒に出す */
    uint32_t poll_used;      /* u: 使った */
    uint32_t poll_changes;   /* c: 値が前と変わった */
    uint32_t poll_same_cut;  /* s: 押している値が変わらないので使わなかった */
    uint32_t poll_max_cut;   /* m: 大きすぎて使わなかった */
    uint32_t poll_fail_stop; /* f: 失敗で、続けて読むのをやめた */
    /* ★ 2026-12-09 (手順 396、診断の版 3) 見回りの H の読み直しを、押している途中 (止まり) と離したあとに分ける。
     *   遅い = 1 回 (3 バイト + 閉じる 1 バイト) に 400ms 以上 (I2C の 500ms 待ちに 1 回以上かかった見込み)。
     *   ★ 2026-12-10 (手順 400、案 N) 150ms 以上に変えた (I2C の待ちの上限を 200ms にしたため。src/pointing/lpps_rescue.c の WATCH_SLOW_MS)。
     *   離したあとの回数・失敗は、上の high・err から引けば出る */
    uint32_t high_pushed;    /* p の 1 つ目: 押している途中の読み直しの回数 */
    uint32_t err_pushed;     /* p の 2 つ目: そのうち失敗 */
    uint32_t slow_pushed;    /* p の 3 つ目: そのうち遅い */
    uint32_t slow_released;  /* r: 離したあとの読み直しのうち遅い */
    /* ★ 2026-12-10 (手順 406、診断の版 4) 動かし始めの止まり (src/pointing/lpps.c の「変えた所 17」)。
     *   TP 復旧の表示の 1 ページ目 2 行目に Q として出す (前の U の場所。U は数えているが表示しない) */
    uint32_t q_stalls;       /* Q の 1 つ目: 見つけた数 */
    uint32_t q_show_ms;      /* Q の 2 つ目: 長さ (見つけてから)。今も続いていればその長さ、でなければ閉じたものの最長 */
    char q_show_end;         /* その終わり方。'*' = 今も続いている / 'p' 'r' 'h' 'f' 's' 'n' 'z' / 0 = ない */
};

void split54tp_lpps_take_watch_counts(struct split54tp_lpps_watch_counts *c);

/* ★ 2026-11-27 (手順 296) OLED へ書いた時刻を覚える (src/display/status_screen.c と、画面の消灯・点灯で呼ぶ) */
void split54tp_display_note_write(void);

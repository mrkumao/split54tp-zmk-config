/*
 * ★ 2026-12-31 (keyboard-project/docs/rev7-修正計画.md 手順 607〜609) 止まった場所の見張り。右 (セントラル) だけ。
 *
 * 目的: 12/30 22:47 に、右のキーと TP が一緒に「完全に動かなく」なった (Bluetooth の接続だけは残っていた)。今までの記録は TP の
 *   ものだけなので、どこが止まったのかが残らなかった。次に起きたとき、止まった場所を本体に残す。
 *   止まりを直すものではない (止まっても、何かを動かし直したり、XIAO を起動し直したりはしない)。
 *
 * しくみ:
 *   ① 1 秒ごと (タイマーの割り込み) に、5 つの列 (work queue) へ何もしない作業を 1 つずつ入れる。列が動いていれば、すぐ実行される。
 *      CONFIG_SPLIT54TP_STUCK_WATCH_MS (5 秒) たっても実行されなければ「その列が止まった」とみなし、Q を 1 件残してすぐ保存する。
 *      あとで動き出したら、止まっていた長さをもう 1 件残す。
 *   ② PC へ送る関数 (Zephyr の bt_gatt_notify_cb) を包み (CMakeLists.txt の --wrap)、ZMK の送信の列から呼ばれたときだけ、
 *      かかった時間と結果を数える。送信の列が「待ち続けている」のか「エラーで捨てられている」のかを分けるため。
 *      渡されたものはそのまま元の関数に渡し、結果もそのまま返す。
 *   ③ 残すのは、見張りだけのスレッド (優先度 0)。ふだんは寝ていて、①② が気づいたときと TP 復旧のキーのときだけ起きる。
 *      記録のスレッド (tplog.c、いちばん低い優先度) に任せないのは、途中の優先度の列が CPU を使い続ける止まりでも残せるようにするため。
 *   残せない止まり: 協調型のスレッドや割り込みが CPU を使い続けるもの、XIAO ごと落ちたもの、保存の仕組みそのものが止まったもの。
 *   このときと、Mac の側だけの止まりでは、Q は残らない。
 *
 * 記録 Q (形は src/pointing/tplog.c の struct tplog_rec):
 *   b  = 下 3 ビット: どこ (SPLIT54TP_STUCK_*)。0x80 = 動き出した
 *   v0 = 止まっている (止まっていた) 長さ (ms)、v1 = 同じもの (秒)
 *   v2 = 下 5 ビット: そのとき限度を超えて止まっていた列、上 8 ビット: 1 秒以上待っていた列 (ビットの番号 = SPLIT54TP_STUCK_*)
 *   v3 = 送信の順番待ちの数。下 8 ビット: キー、上 8 ビット: TP・マウス
 *   v4 = 送る関数に入ったままの時間 (ms。0 = 入っていない)
 *   v5 = 下 8 ビット: 最後に失敗したときのエラー番号 (0 = 失敗なし)、上 8 ビット: 続けて失敗した回数 (255 で頭打ち)
 *   v6 = 接続先。下 4 ビット: 1 = USB・2 = BT、次の 4 ビット: BT の番号、0x100 = つながっている、上 4 ビット: 暗号の段 (bt_security_t)
 *   v7 = 止まった列のスレッドの状態 (thread_state)。0x02 = 何かを待っている
 */

#include <string.h>

#include <zephyr/bluetooth/bluetooth.h>
#include <zephyr/bluetooth/conn.h>
#include <zephyr/bluetooth/gatt.h>
#include <zephyr/init.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>
#include <zephyr/sys/util.h>

#include <zmk/ble.h>
#include <zmk/display.h>
#include <zmk/endpoints.h>
#include <zmk/workqueue.h>

#include <split54tp/lpps_wq.h>
#include <split54tp/stuck_watch.h>
#include <split54tp/tplog.h>

#define PERIOD_MS 1000
#define FIRST_MS 10000 /* 起動のときの準備 (設定の読み込み・OLED) が終わってから始める */
#define LIMIT_MS CONFIG_SPLIT54TP_STUCK_WATCH_MS
#define ERR_RUN_MIN 10 /* 送るのが続けて失敗した回数がこれ以上で、LIMIT_MS 以上続いたら残す */
#define MANUAL_SAVE_MS 500 /* TP 復旧のキーのときは、読み直しと重ならないように、少し待ってから保存する */
#define KEEP_MAX 30    /* 1 回の起動で本体に残す数。これを超えた分は RAM だけ (TP の記録の 160 件を使い切らない) */

BUILD_ASSERT(LIMIT_MS >= 2 * PERIOD_MS, "limit must be at least two periods");

/* ZMK の app/src/hog.c にあるもの (見出しには無いので、ここで宣言する) */
extern struct k_work_q hog_work_q;
extern struct k_msgq zmk_hog_keyboard_msgq;
extern struct k_msgq zmk_hog_mouse_msgq;

static struct k_spinlock lock;
static K_SEM_DEFINE(evt, 0, 1);

/* 列 1 つ分。work のほかは lock の中で使う */
static struct probe {
    struct k_work work; /* 何もしない作業 */
    struct k_work_q *q;
    uint32_t t_in;    /* 入れた時刻 */
    uint32_t max_ms;  /* 実行されるまでの最長 (この起動の分) */
    uint32_t t_max;   /* ★ 2026-12-31 (手順 615) その最長が終わった時刻 */
    uint32_t beg_ms;  /* 気づいたときまでに止まっていた長さ */
    uint32_t dur_ms;  /* 止まっていた長さ (動き出したとき) */
    uint16_t stuck_n; /* 止まった回数 (この起動の分) */
    int16_t err;      /* 入れられなかったときのエラー番号 (0 = 入った) */
    bool busy;        /* 入れたが、まだ実行されていない */
    bool stuck;       /* 限度を超えたので残した */
    bool ev_begin;    /* 見張りのスレッドへ: 止まった */
    bool ev_end;      /* 見張りのスレッドへ: 動き出した */
} pr[SPLIT54TP_STUCK_N];

/* PC へ送る関数 (送信の列から呼ばれた分だけ)。lock の中で使う */
static struct {
    uint32_t n;
    uint32_t err_n;
    uint32_t run; /* 続けて失敗した回数 */
    uint32_t t_run;
    uint32_t t_err;
    uint32_t t_in;
    uint32_t t_ok;
    uint32_t max_ms;
    uint32_t beg_ms;
    uint32_t dur_ms;
    int last_err;
    bool in;
    bool ok_known;
    bool bad; /* 失敗が続いたので残した */
    bool ev_begin;
    bool ev_end;
} nf;

static bool ev_manual;
static uint32_t kept_n;

/* ---------------------------------------------------------------- ① 列 */

static void probe_done(struct k_work *work) {
    struct probe *p = CONTAINER_OF(work, struct probe, work);
    const uint32_t now = k_uptime_get_32();
    bool wake = false;
    k_spinlock_key_t key = k_spin_lock(&lock);
    const uint32_t d = now - p->t_in;

    p->busy = false;
    if (d > p->max_ms) {
        p->max_ms = d;
        p->t_max = now;
    }
    if (p->stuck) {
        p->stuck = false;
        p->dur_ms = d;
        p->ev_end = true;
        wake = true;
    }
    k_spin_unlock(&lock, key);
    if (wake) {
        k_sem_give(&evt);
    }
}

static void tick(struct k_timer *t) {
    const uint32_t now = k_uptime_get_32();
    uint32_t put = 0;
    bool wake = false;
    k_spinlock_key_t key = k_spin_lock(&lock);

    for (int i = 0; i < SPLIT54TP_STUCK_N; i++) {
        struct probe *p = &pr[i];

        if (p->q == NULL) {
            continue;
        }
        if (!p->busy) {
            p->busy = true;
            p->t_in = now;
            put |= BIT(i);
        } else if (!p->stuck && now - p->t_in >= LIMIT_MS) {
            p->stuck = true;
            p->beg_ms = now - p->t_in;
            p->ev_begin = true;
            p->stuck_n++;
            wake = true;
        }
    }
    /* 列は動いているのに、送るのが失敗し続けている (失敗が LIMIT_MS 以上にわたって続いた) */
    if (!nf.bad && nf.run >= ERR_RUN_MIN && nf.t_err - nf.t_run >= LIMIT_MS) {
        nf.bad = true;
        nf.beg_ms = nf.t_err - nf.t_run;
        nf.ev_begin = true;
        wake = true;
    }
    k_spin_unlock(&lock, key);

    for (int i = 0; i < SPLIT54TP_STUCK_N; i++) {
        if (!(put & BIT(i))) {
            continue;
        }
        const int rc = k_work_submit_to_queue(pr[i].q, &pr[i].work);

        if (rc < 0) { /* 列が始まっていないなど。止まりとは数えない (見出しの #QW に番号を出す) */
            key = k_spin_lock(&lock);
            pr[i].busy = false;
            pr[i].err = (int16_t)-rc;
            k_spin_unlock(&lock, key);
        }
    }
    if (wake) {
        k_sem_give(&evt);
    }
}

K_TIMER_DEFINE(split54tp_stuck_timer, tick, NULL);

/* ---------------------------------------------------------------- ② PC へ送る関数 */

int __real_bt_gatt_notify_cb(struct bt_conn *conn, struct bt_gatt_notify_params *params);
int __wrap_bt_gatt_notify_cb(struct bt_conn *conn, struct bt_gatt_notify_params *params);

int __wrap_bt_gatt_notify_cb(struct bt_conn *conn, struct bt_gatt_notify_params *params) {
    if (k_current_get() != k_work_queue_thread_get(&hog_work_q)) {
        return __real_bt_gatt_notify_cb(conn, params); /* 電池の値など、ほかの所から */
    }

    k_spinlock_key_t key = k_spin_lock(&lock);

    nf.in = true;
    nf.t_in = k_uptime_get_32();
    k_spin_unlock(&lock, key);

    const int rc = __real_bt_gatt_notify_cb(conn, params);
    const uint32_t now = k_uptime_get_32();
    bool wake = false;

    key = k_spin_lock(&lock);
    nf.in = false;
    nf.n++;
    nf.max_ms = MAX(nf.max_ms, now - nf.t_in);
    if (rc != 0) {
        if (nf.run == 0) {
            nf.t_run = now;
        }
        nf.run++;
        nf.err_n++;
        nf.t_err = now;
        nf.last_err = rc;
    } else {
        if (nf.bad) {
            nf.bad = false;
            nf.dur_ms = now - nf.t_run;
            nf.ev_end = true;
            wake = true;
        }
        nf.run = 0;
        nf.t_ok = now;
        nf.ok_known = true;
    }
    k_spin_unlock(&lock, key);
    if (wake) {
        k_sem_give(&evt);
    }
    return rc;
}

/* ---------------------------------------------------------------- ③ 残す */

static inline uint16_t cap16(uint32_t v) { return v > 0xFFFE ? 0xFFFF : (uint16_t)v; }

/* 今の接続先 (Q の v6)。スレッドから呼ぶ */
static uint16_t dest_now(void) {
    const struct zmk_endpoint_instance e = zmk_endpoint_get_selected();
    uint16_t v = (uint16_t)e.transport & 0xF;

    if (e.transport == ZMK_TRANSPORT_BLE) {
        struct bt_conn *conn = zmk_ble_active_profile_conn();

        v |= (uint16_t)((e.ble.profile_index & 0xF) << 4);
        if (conn != NULL) {
            v |= 0x100 | (uint16_t)(((uint16_t)bt_conn_get_security(conn) & 0xF) << 12);
            bt_conn_unref(conn);
        }
    } else if (zmk_endpoint_is_connected()) {
        v |= 0x100;
    }
    return v;
}

/* Q を 1 件入れる。本体に残す方にも入れたら true */
static bool note(uint8_t where, bool ended, uint32_t dur_ms) {
    const uint16_t dest = dest_now();
    uint16_t v[8] = {0};
    uint32_t over = 0;
    uint32_t slow = 0;
    k_spinlock_key_t key = k_spin_lock(&lock);
    const uint32_t now = k_uptime_get_32();

    for (int i = 0; i < SPLIT54TP_STUCK_N; i++) {
        if (pr[i].busy && now - pr[i].t_in >= LIMIT_MS) {
            over |= BIT(i);
        }
        if (pr[i].busy && now - pr[i].t_in >= PERIOD_MS) {
            slow |= BIT(i);
        }
    }
    v[0] = cap16(dur_ms);
    v[1] = cap16(dur_ms / 1000);
    v[2] = (uint16_t)(over | (slow << 8));
    v[4] = nf.in ? MAX(cap16(now - nf.t_in), 1) : 0;
    v[5] = (uint16_t)((MIN(nf.run, 255U) << 8) | ((uint32_t)-nf.last_err & 0xFF));

    const bool keepit = where == SPLIT54TP_STUCK_MANUAL || kept_n < KEEP_MAX;

    if (where != SPLIT54TP_STUCK_MANUAL && keepit) {
        kept_n++;
    }
    k_spin_unlock(&lock, key);

    v[3] = (uint16_t)(MIN(k_msgq_num_used_get(&zmk_hog_keyboard_msgq), 255U) |
                      (MIN(k_msgq_num_used_get(&zmk_hog_mouse_msgq), 255U) << 8));
    v[6] = dest;
    if (where < SPLIT54TP_STUCK_N) {
        v[7] = k_work_queue_thread_get(pr[where].q)->base.thread_state;
    }
    split54tp_tplog_stuck((uint8_t)(where | (ended ? SPLIT54TP_STUCK_ENDED : 0)), v, keepit);
    return keepit;
}

/* 印を 1 つ取り出す */
static bool take(bool *ev) {
    k_spinlock_key_t key = k_spin_lock(&lock);
    const bool on = *ev;

    *ev = false;
    k_spin_unlock(&lock, key);
    return on;
}

static void watch_thread(void *p1, void *p2, void *p3) {
    for (;;) {
        bool save = false;

        (void)k_sem_take(&evt, K_FOREVER);
        for (int i = 0; i < SPLIT54TP_STUCK_N; i++) {
            if (take(&pr[i].ev_begin)) {
                save |= note((uint8_t)i, false, pr[i].beg_ms);
            }
            if (take(&pr[i].ev_end)) {
                save |= note((uint8_t)i, true, pr[i].dur_ms);
            }
        }
        if (take(&nf.ev_begin)) {
            save |= note(SPLIT54TP_STUCK_NOTIFY, false, nf.beg_ms);
        }
        if (take(&nf.ev_end)) {
            save |= note(SPLIT54TP_STUCK_NOTIFY, true, nf.dur_ms);
        }
        if (take(&ev_manual)) {
            save |= note(SPLIT54TP_STUCK_MANUAL, false, 0);
            k_msleep(MANUAL_SAVE_MS);
        }
        if (save) {
            split54tp_tplog_save_now();
        }
    }
}

K_THREAD_DEFINE(split54tp_stuck_tid, CONFIG_SPLIT54TP_STUCK_WATCH_STACK, watch_thread, NULL, NULL, NULL,
                K_PRIO_PREEMPT(0), 0, 0);

void split54tp_stuck_snapshot(void) {
    k_spinlock_key_t key = k_spin_lock(&lock);

    ev_manual = true;
    k_spin_unlock(&lock, key);
    k_sem_give(&evt);
}

/* ---------------------------------------------------------------- 読み出しの見出し */

int split54tp_stuck_text(int line, char *b, size_t n) {
    static const char *const names[SPLIT54TP_STUCK_N] = {"sys", "hog", "lpps", "disp", "low"};

    if (line == 0) {
        /* 列ごとに: 実行されるまでの最長 (ms)、止まった回数、入れられなかったエラー、今待っている時間 (ms)、
         * ★ 2026-12-31 (手順 615) その最長が何 ms 前だったか */
        int len = snprintk(b, n, "#QW limit=%d", LIMIT_MS);

        for (int i = 0; i < SPLIT54TP_STUCK_N && len > 0 && len < (int)n; i++) {
            k_spinlock_key_t key = k_spin_lock(&lock);
            const uint32_t max_ms = pr[i].max_ms;
            const unsigned int stuck_n = pr[i].stuck_n;
            const int err = pr[i].err;
            const uint32_t now = k_uptime_get_32();
            const uint32_t wait = pr[i].busy ? now - pr[i].t_in : 0;
            const uint32_t max_ago = now - pr[i].t_max;

            k_spin_unlock(&lock, key);
            len += snprintk(b + len, n - len, " %s=%u,%u,%d,%u,%u", names[i], (unsigned int)max_ms, stuck_n, err,
                            (unsigned int)wait, (unsigned int)max_ago);
        }
        return len;
    }
    if (line == 1) {
        const uint16_t dest = dest_now();
        k_spinlock_key_t key = k_spin_lock(&lock);
        const uint32_t now = k_uptime_get_32();
        const uint32_t sent = nf.n;
        const uint32_t err_n = nf.err_n;
        const uint32_t run = nf.run;
        const int last_err = nf.last_err;
        const uint32_t max_ms = nf.max_ms;
        const uint32_t in_ms = nf.in ? now - nf.t_in : 0;
        const int ok_ago = nf.ok_known ? (int)(now - nf.t_ok) : -1;

        k_spin_unlock(&lock, key);
        /* n = 0 のままなら、包みが効いていないか、まだ PC へ BT で送っていない */
        return snprintk(b, n, "#QN n=%u err=%u run=%u last=%d max_ms=%u in_ms=%u ok_ago=%d dest=%u",
                        (unsigned int)sent, (unsigned int)err_n, (unsigned int)run, last_err,
                        (unsigned int)max_ms, (unsigned int)in_ms, ok_ago, (unsigned int)dest);
    }
    return 0;
}

/* ---------------------------------------------------------------- 起動 */

static int stuck_watch_init(void) {
    pr[SPLIT54TP_STUCK_SYS].q = &k_sys_work_q;
    pr[SPLIT54TP_STUCK_HOG].q = &hog_work_q;
    pr[SPLIT54TP_STUCK_LPPS].q = split54tp_lpps_work_q();
    pr[SPLIT54TP_STUCK_DISP].q = zmk_display_work_q();
    pr[SPLIT54TP_STUCK_LOW].q = zmk_workqueue_lowprio_work_q();
    for (int i = 0; i < SPLIT54TP_STUCK_N; i++) {
        k_work_init(&pr[i].work, probe_done);
    }
    k_timer_start(&split54tp_stuck_timer, K_MSEC(FIRST_MS), K_MSEC(PERIOD_MS));
    return 0;
}

SYS_INIT(stuck_watch_init, APPLICATION, CONFIG_APPLICATION_INIT_PRIORITY);

/*
 * split54tp: LPPS の読み直しと、止まったときの自動の読み直し (2026-11-11)
 *
 *   ・背景 (keyboard-project/docs/rev7-修正計画.md 手順 161〜173):
 *     電源を入れたまま置くと、LPPS が MOTION (「読んで」の合図) を出さなくなり、TP が止まることがある (多いのは右)。
 *     ドライバ (zmk-driver-lpps 7a4a67c) は MOTION の LOW のレベル割り込みでだけ読むので、マイコンを再起動しても戻らない。
 *     TP 復旧のキーで I2C の読み取りを 1 回送ったら戻った (2026-11-11、表示 FIX H>H 0 -5)。
 *     LPPS 本体のソースは非公開で、合図を出さなくなる理由は不明。
 *   ・split54tp_lpps_reread(): ドライバの lpps_motion_work_handler と同じ読み取り (i2c_read_dt で 3 バイト → バスを閉じる 1 バイト)。
 *     読んだ値は捨てる (カーソルは動かさない)。system work queue から呼ぶ (ドライバの motion_work と同じ queue なので同時には読まない)。
 *     ★ 2026-12-02 (手順 337) → LPPS 専用の列 (split54tp_lpps_work_q()、src/pointing/lpps_wq.c) から呼ぶ。ドライバの作業も同じ列。
 *   ・自動の読み直し: 自分の側の LPPS から CONFIG_SPLIT54TP_LPPS_KEEPALIVE_MS (既定 2000 = 2 秒、ユーザー指定) 以上
 *     動きが来なければ、その間隔ごとに読み直す。スティックを使っている間は読まない。0 にすると止める。
 *     動きは Zephyr の入力の通知 (INPUT_CALLBACK_DEFINE) で LPPS の装置からだけ受ける。値が 0 の通知は動きとみなさない。
 *     起動して 2 秒後にも 1 回読む (眠りから起きたときや、書き込み直後に LPPS が止まっていた場合のため)。
 *   ★ 2026-11-11 (2 回目) 置いても OLED が 30 秒で消えなかった (左右とも、手順 173)。読み直しのあとに LPPS が値 0 の通知を出すと、
 *     ZMK (activity.c) はそれも「操作」と数えるので、2 秒ごとの読み直しがずっと「使用中」にしていた見込み (未確認)。
 *     → 読み直すのは「使っている間」だけにした: 自分の側のキーを押すか、スティックが動いてから
 *       CONFIG_SPLIT54TP_LPPS_KEEPALIVE_WINDOW_MS (既定 20000 = 20 秒。ZMK の 30 秒より短く) の間だけ。
 *       そのあとは読まないので、ZMK は「使っていない」になり、OLED が消え、左は 30 分で眠れる。
 *       止まっていたスティックは、何かキーを 1 回押せば、すぐ読み直して戻る (キーを押したとき、2 秒以上動きが無ければすぐ読む)。
 *     あわせて、入力の通知の数 (値 0 / 0 でない) を数え、TP 復旧のキー (F / J) で OLED に出す (原因の確認用)。
 *   ★ 2026-11-11 (3 回目、案 A) CONFIG_SPLIT54TP_LPPS_KEEPALIVE_WINDOW_MS = 0 なら、時間で止めずに読み直し続ける。
 *     ユーザー: 「3 分ほど置いてから触ると、最初はまったく反応せず、15 秒ほどで動き始めるか TP 復旧で動く」。
 *     ドリフトがあった間は、ドリフトの値で 20 秒が延び続けて読み直しも続いていた。シュラウドを外してドリフトが止まると、
 *     置いて 20 秒で読み直しが止まり、その間に LPPS が止まると触っても戻らない (keyboard-project/docs/rev7-修正計画.md 手順 199)。
 *     試し: 共通 conf で 0 にした。置いても OLED が消えるか (= 読み直しが「操作」にならないか) を見る。
 *     G / H を押す → 30 秒触らない → もう一度押す、の Z (値 0 の通知) が 0 に近ければ、読み直しは通知を出していない。
 *     → 結果: 2 日、キーボードも Mac も眠らなかった (手順 204)。いったん 20 秒に戻した。
 *   ★ 2026-11-14 (案 B) LPPS のドライバを取り込み (src/pointing/lpps.c)、差し引いて 0 になる読み取りは知らせないようにした。
 *     そのため数 (Z / M / V) は、入力の知らせではなく、ドライバから生の値で受ける (下の split54tp_lpps_raw_rescue)。
 *     読み直しても知らせが出ない見込みなので、共通 conf で置いている間の読み直し (WINDOW_MS = 0) を戻した (手順 205)。
 *   ★ 2026-11-18 (手順 232) 止まりかけの数を 2 つ数え、TP 復旧の表示の R / A に出す: R = ドライバが「読み取りのあと
 *     MOTION が Low のまま」で読み直した回数 (src/pointing/lpps.c)、A = 自動の読み直しが MOTION が Low のときに読んだ回数。
 *   ★ 2026-11-27 (手順 293) 使っている間の見回り (src/pointing/lpps.c、変えた所 10) の数を 3 つ足した:
 *     L = 待っているのに MOTION が Low のまま → ドライバに読ませた / H = High のまま読み取りがない → 読み直した /
 *     E = H のうち I2C の読み取りが失敗した。TP 復旧の表示の 2 行目に出す。
 *     ここの 2 秒の読み直しは、置いている間と、見回りの窓 (押してから 5 秒) が過ぎたあとの受け皿として残す。
 *   ★ 2026-11-30 (手順 323、診断の版 2) 止まりの記録を k_spinlock で守る形にし、次を足した:
 *     P (止まる直前の値)・終わり方 (r / p / h / f / s)・1 秒以上の止まりの数 K とその内訳・P が 100 以上の数 U・
 *     G (TP 復旧を押した時点で、ドライバが最後に読めてから何 ms か)。h は、読み直し (見回りの H・2 秒の読み直し・
 *     TP 復旧。split54tp_lpps_note_reread) が成功してから 50ms 以内にドライバが読めた止まり。
 *   https://github.com/sekigon-gonnoc/zmk-driver-lpps
 *   https://docs.zephyrproject.org/latest/services/input/index.html
 *   https://github.com/zmkfirmware/zmk/blob/main/app/src/activity.c
 */

#include <errno.h>
#include <stdlib.h> /* ★ 2026-11-14 abs */
#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/init.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/atomic.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/i2c.h>
#include <zephyr/input/input.h>
#include <zephyr/logging/log.h>

#include <zmk/event_manager.h>
#include <zmk/events/position_state_changed.h>
#include <zmk/events/activity_state_changed.h> /* ★ 2026-11-27 (手順 296) 画面の消灯・点灯 */

#include <split54tp/lpps_rescue.h>
#include <split54tp/lpps_raw.h> /* ★ 2026-11-14 */
#include <split54tp/lpps_wq.h>  /* ★ 2026-12-02 (手順 337) */
#include <split54tp/tplog.h>    /* ★ 2026-12-13 (手順 440) TP の記録 (n なら何もしない) */

LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);

#define LPPS_NODE DT_INST(0, lpps)

static const struct i2c_dt_spec lpps_i2c = I2C_DT_SPEC_GET(LPPS_NODE);
static const struct gpio_dt_spec lpps_motion = GPIO_DT_SPEC_GET(LPPS_NODE, irq_gpios);

/* 読み取りのあと、MOTION が変わるのを待つ時間 (表示用) */
#define REREAD_SETTLE_MS 5

static int8_t read_motion(void) {
    int v = gpio_pin_get_dt(&lpps_motion); /* ACTIVE_LOW を付けていないので生の値 (0 = Low) */
    return (v < 0) ? -1 : (int8_t)v;
}

void split54tp_lpps_reread(struct split54tp_lpps_reread_result *r, bool check_after) {
    uint8_t buf[3] = {0};

    r->motion_after = -1;
    r->x = 0; /* ★ 2026-12-10 (手順 406) */
    r->y = 0;
    if (!i2c_is_ready_dt(&lpps_i2c) || !gpio_is_ready_dt(&lpps_motion)) {
        r->motion_before = -1;
        r->read_ret = -ENODEV;
        r->close_ret = -ENODEV;
        return;
    }

    r->motion_before = read_motion();
    r->read_ret = (int16_t)i2c_read_dt(&lpps_i2c, buf, sizeof(buf));
    if (r->read_ret == 0) {
        /* ★ 2026-12-10 (手順 406) 読めた値を返す (閉じる 1 バイトの読み取りで buf[0] が上書きされる前に) */
        r->x = (int8_t)buf[0];
        r->y = (int8_t)buf[1];
    }
    r->close_ret = (int16_t)i2c_read_dt(&lpps_i2c, buf, 1);
    split54tp_lpps_note_reread(r->read_ret == 0); /* ★ 2026-11-30 (手順 323) 止まりの終わり方 h の判定 */
    if (check_after) {
        k_msleep(REREAD_SETTLE_MS);
        r->motion_after = read_motion();
    }
}

/* ---------------------------------------------------------------- 入力の通知の数 (確認用) */

static atomic_t zero_events; /* 値が 0 の通知 */
static atomic_t move_events; /* 値が 0 でない通知 (= スティックの動き) */
static atomic_t max_value;   /* ★ 2026-11-11 (3 回目) 動きの値の最大 (絶対値)。ドリフトの大きさの確認用 */

void split54tp_lpps_take_counts(uint32_t *zero, uint32_t *move, uint32_t *max) {
    *zero = (uint32_t)atomic_clear(&zero_events);
    *move = (uint32_t)atomic_clear(&move_events);
    *max = (uint32_t)atomic_clear(&max_value);
}

static void note_max(int32_t value) {
    atomic_val_t a = (value < 0) ? -value : value;
    atomic_val_t cur;

    do {
        cur = atomic_get(&max_value);
        if (a <= cur) {
            return;
        }
    } while (!atomic_cas(&max_value, cur, a));
}

/* ---------------------------------------------------------------- 止まりかけの数 (★ 2026-11-18、手順 232) */

static atomic_t stuck_reads;   /* ドライバが「読み取りのあと MOTION が Low のまま」で読み直した回数 */
static atomic_t keepalive_low; /* 自動の読み直しが、MOTION が Low のときに読んだ回数 */

/* ★ 2026-11-27 (手順 293) 使っている間の見回り (src/pointing/lpps.c) の数 */
static atomic_t watch_low;  /* L: 待っているのに MOTION が Low のまま → ドライバに読ませた */
static atomic_t watch_high; /* H: 待っていて High のまま読み取りがない → 読み直した */
static atomic_t watch_err;  /* E: H の読み直しのうち、I2C の読み取り (3 バイトか閉じる 1 バイト) が失敗した */

/* ドライバ (src/pointing/lpps.c) が呼ぶ */
void split54tp_lpps_stuck_read(void) { atomic_inc(&stuck_reads); }

/* ★ 2026-11-27 (手順 296) 診断の数 (どれも、前に TP 復旧を押してからの分) */
static atomic_t h_value_max;     /* X: H の読み直しで読めた値の大きさの最大 */
static atomic_t h_read_max_ms;   /* T: H の読み直し 1 回にかかった時間の最長 (ms) */
static atomic_t disp_min_ms = ATOMIC_INIT(-1); /* D: 止まりの始まりと OLED への書き込みの近さの最小 (ms)。-1 = まだない */
static atomic_t last_disp_ms;    /* OLED へ最後に書いた時刻 (k_uptime_get_32) */
static atomic_t disp_known;      /* last_disp_ms が入っている (1) */

/*
 * ★ 2026-11-30 (手順 323、診断の版 2) 止まりの記録。いくつもの値をまとめて変えるので k_spinlock で守る
 *   (呼ぶのはほぼ system work queue。PM の suspend だけ別のスレッドの見込み)。
 *   ★ 2026-12-02 (手順 337) 呼ぶのはほぼ LPPS 専用の列。数を取る (TP 復旧) のも同じ列。PM の suspend は system work queue。
 *   止まりの数え方 (いつ始まり、いつ終わるか) は src/pointing/lpps.c の「変えた所 11・12」。
 */
#define STALL_LONG_MS 1000  /* K: これ以上の止まりを「長い」とする */
#define STALL_HARD_P 100    /* U: 止まる直前の値がこれ以上 (普段の最大は V61〜64、手順 209・232) */
#define STALL_REVIVE_MS 50  /* h: 成功した読み直しから、これ以内にドライバが読めたら「読み直しの直後に戻った」 */

static struct k_spinlock stall_lock;
static struct {
    uint32_t n;        /* N: 止まり (動かしている途中に止まった) の数 */
    uint32_t revived;  /* そのうち終わり方 h の数 (長さによらず) */
    uint32_t max_ms;   /* 閉じた止まりの最長 */
    char max_end;      /* その終わり方 (0 = 閉じた止まりがない) */
    uint8_t max_p;     /* その直前の値 */
    uint32_t long_n;   /* K */
    uint32_t long_hard; /* U */
    uint32_t long_r, long_p, long_h, long_f, long_s; /* K の終わり方 */
    bool on;           /* 今止まっている */
    uint32_t on_start; /* その始まり (k_uptime_get_32) */
    uint8_t on_p;      /* その直前の値 */
} stall;

/* ★ 2026-12-10 (手順 406、診断の版 4) 動かし始めの止まり (src/pointing/lpps.c の「変えた所 17」)。上と同じ stall_lock で守る */
static struct {
    uint32_t n;        /* Q: 見つけた数 */
    uint32_t max_ms;   /* 閉じたものの最長 (見つけてから) */
    char max_end;      /* その終わり方 (0 = 閉じたものがない) */
    bool on;           /* 今続いている */
    uint32_t on_start; /* 見つけた時刻 (k_uptime_get_32) */
} qstall;

static atomic_t reread_ok_ms;    /* 最後に読み直し (MOTION と関係なく読む) が成功した時刻 (k_uptime_get_32) */
static atomic_t reread_ok_known; /* reread_ok_ms が入っている (1) */
static atomic_t last_read_ms;    /* G: ドライバが最後に読めた時刻 (k_uptime_get_32、split54tp_lpps_raw_rescue で入れる) */
static atomic_t read_known;      /* last_read_ms が入っている (1) */

static void atomic_max_val(atomic_t *a, atomic_val_t v) {
    atomic_val_t cur;

    do {
        cur = atomic_get(a);
        if (v <= cur) {
            return;
        }
    } while (!atomic_cas(a, cur, v));
}

void split54tp_lpps_watch_low(void) { atomic_inc(&watch_low); }

/* ★ 2026-12-09 (手順 396、診断の版 3) 押している途中 / 離したあとに分けた数。遅い = 1 回に WATCH_SLOW_MS 以上
 * ★ 2026-12-10 (手順 400、案 N) 400 → 150ms。I2C の待ちの上限を 200ms にしたので、諦めた読み直しは 200〜400ms 台になる
 *   (config/split54tp.conf の CONFIG_I2C_NRFX_TRANSFER_TIMEOUT)。成功で一番長かった記録は 98ms (手順 389) */
#define WATCH_SLOW_MS 150
static atomic_t watch_high_pushed;   /* 押している途中の読み直し */
static atomic_t watch_err_pushed;    /* そのうち失敗 */
static atomic_t watch_slow_pushed;   /* そのうち遅い */
static atomic_t watch_slow_released; /* 離したあとの読み直しのうち遅い */

void split54tp_lpps_watch_high(bool failed, int8_t x, int8_t y, uint32_t dur_ms, bool pushed) {
    atomic_inc(&watch_high);
    if (failed) {
        atomic_inc(&watch_err);
    }
    /* ★ 2026-12-09 (手順 396) */
    const bool slow = dur_ms >= WATCH_SLOW_MS;
    if (pushed) {
        atomic_inc(&watch_high_pushed);
        if (failed) {
            atomic_inc(&watch_err_pushed);
        }
        if (slow) {
            atomic_inc(&watch_slow_pushed);
        }
    } else if (slow) {
        atomic_inc(&watch_slow_released);
    }
    atomic_max_val(&h_value_max, MAX(abs((int32_t)x), abs((int32_t)y)));
    atomic_max_val(&h_read_max_ms, (atomic_val_t)MIN(dur_ms, 99999U));
}

/* ★ 2026-12-09 (手順 388、診断) 止まっている間に読んだ値をどうしたか (src/pointing/lpps.c の lpps_stall_poll_use)。
 *   前に TP 復旧を押してからの分。TP 復旧の表示の 2 ページ目に出す */
static atomic_t poll_used;      /* u: 使った */
static atomic_t poll_changes;   /* c: 値が前と変わった */
static atomic_t poll_same_cut;  /* s: 押している値が変わらないので使わなかった */
static atomic_t poll_max_cut;   /* m: 大きすぎて使わなかった */
static atomic_t poll_fail_stop; /* f: 失敗で、続けて読むのをやめた */

void split54tp_lpps_poll_note(char what) {
    switch (what) {
    case 'u':
        atomic_inc(&poll_used);
        break;
    case 'c':
        atomic_inc(&poll_changes);
        break;
    case 's':
        atomic_inc(&poll_same_cut);
        break;
    case 'm':
        atomic_inc(&poll_max_cut);
        break;
    case 'f':
        atomic_inc(&poll_fail_stop);
        break;
    default:
        break;
    }
}

/* ★ 2026-11-30 (手順 323) MOTION と関係なく読み直した (見回りの H はドライバから、2 秒の読み直しと TP 復旧はここの split54tp_lpps_reread から) */
void split54tp_lpps_note_reread(bool ok) {
    if (ok) {
        atomic_set(&reread_ok_ms, (atomic_val_t)k_uptime_get_32());
        atomic_set(&reread_ok_known, 1);
    }
}

/* ドライバ (src/pointing/lpps.c) が、動かしている途中に止まって H の読み直しを始めたときに呼ぶ。p = 止まる直前の値 */
void split54tp_lpps_stall_begin(int64_t start_ms, uint8_t p) {
    const uint32_t start = (uint32_t)start_ms;
    k_spinlock_key_t key = k_spin_lock(&stall_lock);

    stall.n++;
    stall.on = true;
    stall.on_start = start;
    stall.on_p = p;
    k_spin_unlock(&stall_lock, key);

    if (atomic_get(&disp_known)) {
        int32_t d = (int32_t)(start - (uint32_t)atomic_get(&last_disp_ms));
        if (d < 0) {
            d = -d; /* 止まり始めたあと (見回りが気づくまで) に書いた場合も近さに入れる */
        }
        atomic_val_t cur;
        do {
            cur = atomic_get(&disp_min_ms);
            if (cur >= 0 && d >= cur) {
                break;
            }
        } while (!atomic_cas(&disp_min_ms, cur, d));
    }
}

/*
 * ドライバが、止まりのあと最初に読んだとき (または PM の suspend) に呼ぶ。kind = 'r' / 'p' / 'f' / 's' (lpps_raw.h)。
 * 読めた ('r' / 'p') のが、成功した読み直しから STALL_REVIVE_MS 以内なら 'h' にする
 * (読み直しが効いたのか、たまたま近かったのかは分けられない)。
 */
void split54tp_lpps_stall_end(uint32_t dur_ms, char kind) {
    if ((kind == 'r' || kind == 'p') && atomic_get(&reread_ok_known) &&
        k_uptime_get_32() - (uint32_t)atomic_get(&reread_ok_ms) <= STALL_REVIVE_MS) {
        kind = 'h';
    }

    k_spinlock_key_t key = k_spin_lock(&stall_lock);
    const uint8_t p = stall.on ? stall.on_p : 0;

    stall.on = false;
    if (kind == 'h') {
        stall.revived++;
    }
    if (stall.max_end == 0 || dur_ms > stall.max_ms) {
        stall.max_ms = dur_ms;
        stall.max_end = kind;
        stall.max_p = p;
    }
    if (dur_ms >= STALL_LONG_MS) {
        stall.long_n++;
        if (p >= STALL_HARD_P) {
            stall.long_hard++;
        }
        switch (kind) {
        case 'r': stall.long_r++; break;
        case 'p': stall.long_p++; break;
        case 'h': stall.long_h++; break;
        case 'f': stall.long_f++; break;
        default: stall.long_s++; break;
        }
    }
    k_spin_unlock(&stall_lock, key);
    split54tp_tplog_stall(dur_ms, kind, p); /* ★ 2026-12-13 (手順 440) TP の記録 */
}

/* ★ 2026-12-10 (手順 406、診断の版 4) 動かし始めの止まりを見つけた (src/pointing/lpps.c の lpps_start_stall_seen) */
void split54tp_lpps_qstall_begin(int64_t start_ms) {
    k_spinlock_key_t key = k_spin_lock(&stall_lock);

    qstall.n++;
    qstall.on = true;
    qstall.on_start = (uint32_t)start_ms;
    k_spin_unlock(&stall_lock, key);
}

/* ★ 2026-12-10 (手順 406、診断の版 4) 動かし始めの止まりが終わった。kind は lpps_raw.h。'r' / 'p' は split54tp_lpps_stall_end と同じく 'h' にすることがある */
void split54tp_lpps_qstall_end(uint32_t dur_ms, char kind) {
    if ((kind == 'r' || kind == 'p') && atomic_get(&reread_ok_known) &&
        k_uptime_get_32() - (uint32_t)atomic_get(&reread_ok_ms) <= STALL_REVIVE_MS) {
        kind = 'h';
    }

    k_spinlock_key_t key = k_spin_lock(&stall_lock);

    qstall.on = false;
    if (qstall.max_end == 0 || dur_ms > qstall.max_ms) {
        qstall.max_ms = dur_ms;
        qstall.max_end = kind;
    }
    k_spin_unlock(&stall_lock, key);
}

/* OLED へ書いた (src/display/status_screen.c の描き直し・1 分ごとの全部の書き直し、画面の消灯・点灯) */
void split54tp_display_note_write(void) {
    atomic_set(&last_disp_ms, (atomic_val_t)k_uptime_get_32());
    atomic_set(&disp_known, 1);
    split54tp_tplog_disp(); /* ★ 2026-12-13 (手順 440) TP の記録 (動き始めと OLED への書き込みの近さ) */
}

void split54tp_lpps_take_stuck_counts(uint32_t *stuck, uint32_t *low) {
    *stuck = (uint32_t)atomic_clear(&stuck_reads);
    *low = (uint32_t)atomic_clear(&keepalive_low);
}

void split54tp_lpps_take_watch_counts(struct split54tp_lpps_watch_counts *c) {
    const uint32_t now = k_uptime_get_32();

    c->low = (uint32_t)atomic_clear(&watch_low);
    c->high = (uint32_t)atomic_clear(&watch_high);
    c->err = (uint32_t)atomic_clear(&watch_err);

    /* ★ 2026-11-30 (手順 323) 止まりの記録を取って 0 に戻す。今の止まり (on) は閉じないので、次もまた数える */
    k_spinlock_key_t key = k_spin_lock(&stall_lock);
    const uint32_t cur = stall.on ? now - stall.on_start : 0;

    c->stalls = stall.n;
    c->revived = stall.revived;
    c->stall_max_ms = MAX(stall.max_ms, cur); /* 手順 296 と同じ意味 (今の止まりも入れた最長) */
    c->stall_now = stall.on;
    c->long_stalls = stall.long_n;
    c->long_hard = stall.long_hard;
    c->long_end_r = stall.long_r;
    c->long_end_p = stall.long_p;
    c->long_end_h = stall.long_h;
    c->long_end_f = stall.long_f;
    c->long_end_s = stall.long_s;
    if (stall.on) {
        c->show_ms = cur;
        c->show_end = '*';
        c->show_p = stall.on_p;
    } else {
        c->show_ms = stall.max_ms;
        c->show_end = stall.max_end;
        c->show_p = stall.max_p;
    }
    stall.n = 0;
    stall.revived = 0;
    stall.max_ms = 0;
    stall.max_end = 0;
    stall.max_p = 0;
    stall.long_n = 0;
    stall.long_hard = 0;
    stall.long_r = stall.long_p = stall.long_h = stall.long_f = stall.long_s = 0;
    /* ★ 2026-12-10 (手順 406、診断の版 4) 動かし始めの止まり。今続いているもの (on) は閉じない (S と同じ扱い) */
    c->q_stalls = qstall.n;
    if (qstall.on) {
        c->q_show_ms = now - qstall.on_start;
        c->q_show_end = '*';
    } else {
        c->q_show_ms = qstall.max_ms;
        c->q_show_end = qstall.max_end;
    }
    qstall.n = 0;
    qstall.max_ms = 0;
    qstall.max_end = 0;
    k_spin_unlock(&stall_lock, key);

    c->value_max = (uint32_t)atomic_clear(&h_value_max);
    c->read_max_ms = (uint32_t)atomic_clear(&h_read_max_ms);
    /* ★ 2026-12-09 (手順 388、診断) */
    c->poll_used = (uint32_t)atomic_clear(&poll_used);
    c->poll_changes = (uint32_t)atomic_clear(&poll_changes);
    c->poll_same_cut = (uint32_t)atomic_clear(&poll_same_cut);
    c->poll_max_cut = (uint32_t)atomic_clear(&poll_max_cut);
    c->poll_fail_stop = (uint32_t)atomic_clear(&poll_fail_stop);
    /* ★ 2026-12-09 (手順 396、診断の版 3) */
    c->high_pushed = (uint32_t)atomic_clear(&watch_high_pushed);
    c->err_pushed = (uint32_t)atomic_clear(&watch_err_pushed);
    c->slow_pushed = (uint32_t)atomic_clear(&watch_slow_pushed);
    c->slow_released = (uint32_t)atomic_clear(&watch_slow_released);
    c->display_min_ms = (int32_t)atomic_set(&disp_min_ms, -1);
    /* ★ 2026-11-30 (手順 323) G: ドライバが最後に読めてから (TP 復旧は、数を取ってから読み直すので、その読み直しは入らない) */
    c->since_read_ms = atomic_get(&read_known)
                           ? (int32_t)MIN(now - (uint32_t)atomic_get(&last_read_ms), (uint32_t)INT32_MAX)
                           : -1;
}

/* ---------------------------------------------------------------- 自動の読み直し */

#if CONFIG_SPLIT54TP_LPPS_KEEPALIVE_MS > 0

#define KEEPALIVE_MS CONFIG_SPLIT54TP_LPPS_KEEPALIVE_MS
#define WINDOW_MS CONFIG_SPLIT54TP_LPPS_KEEPALIVE_WINDOW_MS

static atomic_t last_motion_ms; /* LPPS から最後に (0 でない) 動きが来た時刻 (k_uptime_get_32) */
static atomic_t last_use_ms;    /* 最後に使った時刻 (自分の側のキーを押した、またはスティックが動いた) */
static atomic_t running;        /* 読み直しの見回りが動いている (1) / 止まっている (0) */

static void keepalive_work_cb(struct k_work *work);
K_WORK_DELAYABLE_DEFINE(keepalive_work, keepalive_work_cb);

/* 使った。見回りが止まっていたら動かす (キーなら今すぐ見る = 止まっていたらすぐ読み直す) */
static void note_use(bool key) {
    atomic_set(&last_use_ms, (atomic_val_t)k_uptime_get_32());
    if (atomic_cas(&running, 0, 1)) {
        k_work_reschedule_for_queue(split54tp_lpps_work_q(), &keepalive_work, /* ★ 2026-12-02 (手順 337) */
                                    key ? K_NO_WAIT : K_MSEC(KEEPALIVE_MS));
    }
}

static void keepalive_work_cb(struct k_work *work) {
    uint32_t now = k_uptime_get_32();

#if WINDOW_MS > 0 /* ★ 2026-11-11 (3 回目) 0 = 時間で止めない */
    if (now - (uint32_t)atomic_get(&last_use_ms) >= WINDOW_MS) {
        /* しばらく使っていない → 見回りを止める (読み直しが ZMK の「操作」にならないように) */
        atomic_set(&running, 0);
        /* 止めた直後に使われていたら、動かし直す */
        if (k_uptime_get_32() - (uint32_t)atomic_get(&last_use_ms) < WINDOW_MS &&
            atomic_cas(&running, 0, 1)) {
            k_work_reschedule_for_queue(split54tp_lpps_work_q(), &keepalive_work, K_MSEC(KEEPALIVE_MS));
        }
        return;
    }
#endif

    uint32_t quiet = now - (uint32_t)atomic_get(&last_motion_ms);
    if (quiet < KEEPALIVE_MS) {
        /* スティックを使っている。最後の動きから KEEPALIVE_MS たったら見直す */
        k_work_reschedule_for_queue(split54tp_lpps_work_q(), &keepalive_work, K_MSEC(KEEPALIVE_MS - quiet));
        return;
    }

    struct split54tp_lpps_reread_result r;
    split54tp_lpps_reread(&r, false);
    LOG_DBG("LPPS keepalive: motion %d, read %d, close %d", r.motion_before, r.read_ret,
            r.close_ret);
    split54tp_tplog_keepalive(&r); /* ★ 2026-12-13 (手順 449、試し C) TP の記録 (CONFIG_SPLIT54TP_TPLOG = n なら何もしない) */
    /* ★ 2026-11-18 Low (「読んで」) なのにドライバが読んでいなかった = 止まっていたのを、この読み直しで戻した見込み */
    if (r.motion_before == 0) {
        atomic_inc(&keepalive_low);
    }
    /* ★ 2026-12-10 (手順 406、診断の版 4) MOTION が High なのに押している値が読めたら、動かし始めの止まり (ドライバが判定する。
     *   src/pointing/lpps.c の「変えた所 17」)。ここも LPPS 専用の列なので、ドライバの値を触ってよい */
    if (r.motion_before == 1 && r.read_ret == 0) {
        split54tp_lpps_seen_while_high(r.x, r.y);
    }

    k_work_reschedule_for_queue(split54tp_lpps_work_q(), &keepalive_work, K_MSEC(KEEPALIVE_MS));
}

#if defined(CONFIG_SPLIT54TP_LPPS_EARLY_REREAD_MS) && (CONFIG_SPLIT54TP_LPPS_EARLY_REREAD_MS > 0)
/*
 * ★ 2026-12-28 (手順 581) 動かしている途中の止まりで、ドライバ (src/pointing/lpps.c の見回り) が早めに 1 回だけ呼ぶ。LPPS 専用の列。
 *   読み方は 2 秒ごとの読み直しと同じ (値は捨てる)。読めたら、次の 2 秒ごとの読み直しを、ここから KEEPALIVE_MS あとにずらす
 *   (ずらさないと、戻る見込みの所 (読んでから約 1.73 秒後、手順 577) のすぐ前にもう 1 回読んでしまう)。
 *   読めなかったときはずらさない (今までどおり、最後の動きから 2 秒で読む)。p = 止まる直前の値
 */
void split54tp_lpps_early_reread(uint8_t p) {
    struct split54tp_lpps_reread_result r;
    const uint32_t t0 = k_uptime_get_32();

    split54tp_lpps_reread(&r, false);

    const uint32_t t1 = k_uptime_get_32();

    if (r.read_ret == 0) {
        atomic_set(&last_motion_ms, (atomic_val_t)t1);
    }
    LOG_DBG("LPPS early reread: motion %d, read %d, close %d", r.motion_before, r.read_ret, r.close_ret);
    split54tp_tplog_early(&r, p, t1 - t0);
}
#endif

/* 自分の側のキーを押した */
static int lpps_rescue_listener(const zmk_event_t *eh) {
    const struct zmk_position_state_changed *ev = as_zmk_position_state_changed(eh);
    if (ev != NULL && ev->state) {
        note_use(true);
    }
    return ZMK_EV_EVENT_BUBBLE;
}

ZMK_LISTENER(split54tp_lpps_rescue, lpps_rescue_listener);
ZMK_SUBSCRIPTION(split54tp_lpps_rescue, zmk_position_state_changed);

static int keepalive_init(void) {
    /* 起動 = 使い始め。KEEPALIVE_MS 後に 1 回見る (書き込み直後・眠りから起きた直後に止まっていた場合のため) */
    atomic_set(&last_use_ms, (atomic_val_t)k_uptime_get_32());
    atomic_set(&running, 1);
    k_work_schedule_for_queue(split54tp_lpps_work_q(), &keepalive_work, K_MSEC(KEEPALIVE_MS)); /* ★ 2026-12-02 (手順 337) */
    return 0;
}

SYS_INIT(keepalive_init, APPLICATION, CONFIG_APPLICATION_INIT_PRIORITY);

#endif /* CONFIG_SPLIT54TP_LPPS_KEEPALIVE_MS > 0 */

/* ---------------------------------------------------------------- 生の値を受ける */

/*
 * ★ 2026-11-14 取り込んだドライバ (src/pointing/lpps.c) が、読み取りのたびに引く前の生の値で呼ぶ。
 *   前は入力の知らせ (INPUT_CALLBACK_DEFINE) で受けていたが、ドライバは小さな値 (差し引いて 0) を知らせなくなったので、
 *   ドリフトの大きさ (V) や数 (Z / M) が分かるよう、ここで生の値を受ける。
 *   数は「読み取り 1 回」で 1 つ (前は X / Y の知らせを別々に数えていたので、1 回の読み取りで 2 つ)。
 *   Z = X も Y も 0 の読み取り / M = どちらかが 0 でない読み取り / V = X / Y の絶対値の最大。
 *   ドライバの読み取り (system work queue。★ 2026-12-02 手順 337 から LPPS 専用の列) の中で呼ばれる。I2C は使わない。
 */
void split54tp_lpps_raw_rescue(int8_t x, int8_t y) {
    /* ★ 2026-11-30 (手順 323) G: ドライバが最後に読めた時刻 (値が 0 でも) */
    atomic_set(&last_read_ms, (atomic_val_t)k_uptime_get_32());
    atomic_set(&read_known, 1);
    if (x == 0 && y == 0) {
        atomic_inc(&zero_events);
        return;
    }
    atomic_inc(&move_events);
    note_max(MAX(abs((int32_t)x), abs((int32_t)y)));
#if CONFIG_SPLIT54TP_LPPS_KEEPALIVE_MS > 0
    atomic_set(&last_motion_ms, (atomic_val_t)k_uptime_get_32());
    note_use(false);
#endif
}

/* ---------------------------------------------------------------- 画面の消灯・点灯 (★ 2026-11-27、手順 296) */

/*
 * ZMK は「使っていない」になると OLED を消し、また使うと点ける (ZMK の display/main.c。BLANK_ON_IDLE)。
 * どちらも I2C で OLED にコマンドを送るので、診断 (D = 止まりの始まりと OLED への書き込みの近さ) のために時刻を覚える。
 */
static int lpps_rescue_activity_listener(const zmk_event_t *eh) {
    if (as_zmk_activity_state_changed(eh) != NULL) {
        split54tp_display_note_write();
    }
    return ZMK_EV_EVENT_BUBBLE;
}

ZMK_LISTENER(split54tp_lpps_disp, lpps_rescue_activity_listener);
ZMK_SUBSCRIPTION(split54tp_lpps_disp, zmk_activity_state_changed);

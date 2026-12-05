/*
 * split54tp: エンコーダの慣性スクロール (2026-12-05、keyboard-project/docs/rev7-修正計画.md 手順 351・352)
 *
 *   ・ユーザー: 「エンコーダの回転に際しては、できれば慣性スクロールができればと思います」→ 案 F (ファームで作る) を選んだ。
 *   ・しくみ:
 *     1. ZMK の &msc の受け口 (msc_input_listener、右 overlay) のいちばん前に input processor として付ける。
 *        エンコーダのマクロ (scroll_dn / scroll_up) が 1 ノッチごとに送るホイールの値 (1 ノッチ = 1) を見て、
 *        回す速さ (ノッチ/秒) を測る。値はそのまま通す (W の段 enc_scroll_speed はこのあと)。
 *     2. 速く回して (start-rate ノッチ/秒 以上、min-notches ノッチ以上続けて) 手を止めると、
 *        このノード自身を入力の機器として、ホイールの値を送り続ける (受け口は右 overlay の enc_inertia_listener。
 *        そこにも enc_scroll_speed を付けるので、W の段の倍率は回したときと同じ)。
 *        送る速さは「手を止める直前の速さ × gain-percent」から始まり、時定数 decay-ms で小さくなる。
 *        stop-rate ノッチ/秒 より遅くなったら終わる (長くても max-ms)。
 *     3. キーを押す (左右どちらでも)・エンコーダを回す (同じ向きでも逆でも) と、すぐ止める。
 *   ・回す速さは、ノッチの間隔をならした値 (新しい間隔を半分の重みで足す) から求める
 *     (速さそのものをならすと、間隔がばらついたときに速く出すぎた。手元の計算)。
 *   ・手を止めたかどうか: 最後のノッチから、ならした間隔の 1.25 倍 (INERTIA_IDLE_MIN_MS〜INERTIA_IDLE_MAX_MS) の間、
 *     次のノッチが来なければ止めたとみなし、慣性を始める (★ 2026-12-05 (2 回目) の説明。最初の版は 2 倍)。
 *     間隔が INERTIA_GAP_MS より空いたら速さを測り直す (1 ノッチだけ回したときは慣性は出ない)。
 *   ・送るのはホイールの 1 目盛りずつ (高分解能のスクロールではない) ので、終わりぎわは目盛りの間が空いて跳ぶように見える。
 *   ・数字の初めの値は手元の見積もり (実機で未確認)。split54tp_right.overlay の enc_inertia で変える。
 *
 * ★ 2026-12-05 (2 回目、手順 353) ユーザー (書き込んで試して): 「かなり強く回さないと慣性が効かないので、2，3 クリックでも効くように。
 *   ゆっくり回せば、ゆっくり、速く回せば速く」。
 *   ・ゆっくり回したときも測れるように、測り直す間隔 INERTIA_GAP_MS を 150 → 600 ms (約 1.7 ノッチ/秒 まで) にした。
 *     始める速さ・ノッチの数・終わる速さは overlay で下げた (2 ノッチ/秒・2 ノッチ・1 ノッチ/秒)。
 *   ・手を止めたとみなすまでを、ならした間隔の 2 倍 → 1.25 倍にした (ゆっくり回したとき、慣性の始まりが遅れすぎないように)。
 *     慣性は最後のノッチの時刻から数え始める (待った分も数えるので、1.25 倍の時点で 1 目盛り、次は 2 間隔目ごろ = 回していたときの間隔に近い)。
 *   ・1.25 倍だと、回している途中で間隔が少し空いたとき (ばらつき・ゆっくりにしながら回す) にも慣性の 1 目盛りが先に出る。
 *     そのあと 2.5 間隔以内に同じ向きのノッチが来たら、そのノッチを 1 つ送らない (先に出した 1 目盛りの代わり)。
 *     → 余分な目盛りは出ず、1 目盛りが少し早く出るだけになる (手元の計算で確かめた)。
 */

#define DT_DRV_COMPAT zmk_input_processor_scroll_inertia

#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/input/input.h>
#include <zephyr/sys/util.h>
#include <zephyr/dt-bindings/input/input-event-codes.h>
#include <drivers/input_processor.h>

#include <zmk/event_manager.h>
#include <zmk/events/position_state_changed.h>

#include <zephyr/logging/log.h>

LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);

#if DT_HAS_COMPAT_STATUS_OKAY(DT_DRV_COMPAT)

/* ノッチの間隔がこれより空いたら、回す速さを測り直す (ms)。★ 2026-12-05 (2 回目) 150 → 600 */
#define INERTIA_GAP_MS 600
/* 手を止めたとみなすまでの時間 (ならした間隔の 1.25 倍を、この範囲に収める。ms)。★ 2026-12-05 (2 回目) 2 倍 → 1.25 倍 */
#define INERTIA_IDLE_MIN_MS 30
#define INERTIA_IDLE_MAX_MS 750
/* 慣性で送る間隔の範囲 (ms)。速いときは 1 回に 2 目盛り以上まとめて送る */
#define INERTIA_STEP_MIN_MS 10
#define INERTIA_STEP_MAX_MS 250

struct inertia_config {
    uint16_t code;
    uint16_t start_rate;   /* ノッチ/秒 */
    uint8_t min_notches;   /* 続けて回したノッチの数 */
    uint16_t gain_percent; /* 慣性の始めの速さ = 回していた速さ × これ / 100 */
    uint16_t decay_ms;     /* 慣性の速さが小さくなる時定数 */
    uint16_t stop_rate;    /* ノッチ/秒。これより遅くなったら終わる */
    uint16_t max_ms;       /* 慣性で送る時間の上限 */
};

struct inertia_data {
    const struct device *dev;
    struct k_spinlock lock;
    struct k_work_delayable work;

    /* 回しているとき */
    int64_t last_ms; /* 最後のノッチの時刻。0 = 無い */
    int32_t idle_ms; /* 最後のノッチからこの時間ノッチが来なければ、手を止めたとみなす */
    int8_t dir;      /* 最後のノッチの向き (+1 / −1) */
    uint8_t count;   /* 続けて回したノッチの数 */
    int32_t avg16;   /* ならしたノッチの間隔 (ms の 16 倍) */
    int32_t rate_m;  /* 回す速さ (ミリノッチ/秒) = 1000 × 1000 / ならした間隔 */

    /* 慣性で送っているとき */
    bool coasting;
    int8_t coast_dir;
    int32_t coast_rate_m; /* 送る速さ (ミリノッチ/秒) */
    int32_t coast_acc_m;  /* まだ送っていない端数 (ミリノッチ) */
    int64_t coast_last_ms;
    int64_t coast_start_ms;
    uint8_t coast_sent; /* ★ 2026-12-05 (2 回目) 最後のノッチのあとに慣性で送った目盛りの数 */
};

/* 次に送るまでの間隔 (ms): 端数 acc_m (ミリノッチ) が 1 目盛り (1000) になるまでの時間 */
static int32_t inertia_step_ms(int32_t rate_m, int32_t acc_m) {
    if (rate_m <= 0) {
        return INERTIA_STEP_MAX_MS;
    }
    return CLAMP((int32_t)((int64_t)(1000 - acc_m) * 1000 / rate_m), INERTIA_STEP_MIN_MS,
                 INERTIA_STEP_MAX_MS);
}

/* 慣性で送る 1 回ぶん: 前に送ってからの時間 × 速さ を端数に足し、整数ぶんを返す。速さは時定数 decay-ms で小さくする。
 * 続けるなら次までの時間 (ms)、終わりなら −1 を *next_ms に入れる。lock を持って呼ぶ */
static int32_t inertia_coast_step_locked(const struct inertia_config *cfg, struct inertia_data *data,
                                         int64_t now, int32_t *next_ms) {
    const int64_t elapsed = now - data->coast_last_ms;

    data->coast_last_ms = now;
    data->coast_acc_m += (int32_t)((int64_t)data->coast_rate_m * elapsed / 1000);

    const int32_t send = data->coast_acc_m / 1000;

    data->coast_acc_m -= send * 1000;
    data->coast_rate_m =
        (int32_t)((int64_t)data->coast_rate_m * cfg->decay_ms / ((int64_t)cfg->decay_ms + elapsed));

    if (data->coast_rate_m < (int32_t)cfg->stop_rate * 1000 ||
        now - data->coast_start_ms >= cfg->max_ms) {
        data->coasting = false;
        *next_ms = -1;
        LOG_DBG("scroll inertia: end");
    } else {
        *next_ms = inertia_step_ms(data->coast_rate_m, data->coast_acc_m);
    }
    return send;
}

/* 慣性を止めて、回す速さも測り直しにする (キーを押したとき)。lock を持って呼ぶ */
static void inertia_reset_locked(struct inertia_data *data) {
    data->coasting = false;
    data->coast_sent = 0;
    data->count = 0;
    data->avg16 = 0;
    data->rate_m = 0;
    data->last_ms = 0;
}

static int inertia_handle_event(const struct device *dev, struct input_event *event,
                                uint32_t param1, uint32_t param2,
                                struct zmk_input_processor_state *state) {
    const struct inertia_config *cfg = dev->config;
    struct inertia_data *data = dev->data;

    if (event->type != INPUT_EV_REL || event->code != cfg->code || event->value == 0) {
        return ZMK_INPUT_PROC_CONTINUE;
    }

    const int8_t dir = (event->value > 0) ? 1 : -1;
    const int32_t notches = (event->value > 0) ? event->value : -event->value;
    const int64_t now = k_uptime_get();
    int32_t idle_ms;

    bool swallow = false;

    k_spinlock_key_t key = k_spin_lock(&data->lock);

    data->coasting = false; /* 回したら慣性は止める (同じ向きでも逆でも) */

    const int64_t dt = now - data->last_ms;

    /* ★ 2026-12-05 (2 回目) 慣性の 1 目盛りを先に出したあと、2.5 間隔以内に同じ向きのノッチが来た = まだ回していた。
     *   先に出した 1 目盛りの代わりに、このノッチを 1 つ送らない */
    if (data->coast_sent > 0 && data->last_ms != 0 && dir == data->coast_dir &&
        dt <= (int64_t)data->avg16 * 5 / 32) {
        swallow = true;
    }
    data->coast_sent = 0;

    if (data->last_ms == 0 || dir != data->dir || dt > INERTIA_GAP_MS) {
        data->count = 1; /* 測り直し */
        data->avg16 = 0;
        data->rate_m = 0;
        idle_ms = INERTIA_IDLE_MAX_MS;
    } else {
        /* 1 ノッチあたりの間隔 (ms の 16 倍)。直前の間隔を重く見る (手を止める前にゆっくりにしたら、慣性も小さくなる) */
        const int32_t per16 = (int32_t)MAX(dt * 16 / notches, 16);

        data->avg16 = (data->count <= 1) ? per16 : (data->avg16 + per16) / 2;
        data->rate_m = (int32_t)((int64_t)1000 * 1000 * 16 / data->avg16);
        if (data->count < UINT8_MAX) {
            data->count += (uint8_t)MIN(notches, UINT8_MAX - data->count);
        }
        idle_ms = CLAMP(data->avg16 * 5 / 64, INERTIA_IDLE_MIN_MS, INERTIA_IDLE_MAX_MS); /* 1.25 倍 */
    }
    data->last_ms = now;
    data->dir = dir;
    data->idle_ms = idle_ms;

    k_spin_unlock(&data->lock, key);

    k_work_reschedule(&data->work, K_MSEC(idle_ms));

    if (swallow) {
        event->value -= dir;
        if (event->value == 0) {
            return ZMK_INPUT_PROC_STOP; /* このノッチは送らない */
        }
    }
    return ZMK_INPUT_PROC_CONTINUE;
}

static void inertia_work_handler(struct k_work *work) {
    struct k_work_delayable *dwork = k_work_delayable_from_work(work);
    struct inertia_data *data = CONTAINER_OF(dwork, struct inertia_data, work);
    const struct device *dev = data->dev;
    const struct inertia_config *cfg = dev->config;
    const int64_t now = k_uptime_get();
    int32_t send = 0;
    int8_t send_dir = 0;
    int32_t next_ms = -1;

    k_spinlock_key_t key = k_spin_lock(&data->lock);

    if (!data->coasting) {
        /* 手を止めたかを見る。早く呼ばれた (慣性の途中で回した直後など) ときは、残りの時間だけ待ち直す */
        const int64_t since = now - data->last_ms;

        if (data->last_ms != 0 && since < data->idle_ms) {
            next_ms = (int32_t)(data->idle_ms - since);
        } else if (data->last_ms != 0 && data->count >= cfg->min_notches &&
                   data->rate_m >= (int32_t)cfg->start_rate * 1000) {
            /* ★ 2026-12-05 (2 回目) 最後のノッチの時刻から数え始める (待った 1.25 間隔ぶんで 1 目盛り、端数 0.25 は繰り越す) */
            data->coasting = true;
            data->coast_dir = data->dir;
            data->coast_rate_m = (int32_t)((int64_t)data->rate_m * cfg->gain_percent / 100);
            data->coast_acc_m = 0;
            data->coast_last_ms = data->last_ms;
            data->coast_start_ms = data->last_ms;
            LOG_DBG("scroll inertia: start %d mn/s dir %d", (int)data->coast_rate_m, (int)data->coast_dir);
            send = inertia_coast_step_locked(cfg, data, now, &next_ms);
            send_dir = data->coast_dir;
        }
    } else {
        send = inertia_coast_step_locked(cfg, data, now, &next_ms);
        send_dir = data->coast_dir;
    }
    if (send > 0) {
        data->coast_sent = (uint8_t)MIN((int32_t)data->coast_sent + send, UINT8_MAX);
    }

    k_spin_unlock(&data->lock, key);

    if (send > 0) {
        /* このノード自身を入力の機器として送る (受け口は enc_inertia_listener)。syswq なので待たない */
        int err = input_report_rel(dev, cfg->code, send_dir * send, true, K_NO_WAIT);

        if (err < 0) {
            LOG_WRN("scroll inertia: report failed (%d)", err);
        }
    }
    if (next_ms >= 0) {
        k_work_reschedule(&data->work, K_MSEC(next_ms));
    }
}

static int inertia_init(const struct device *dev) {
    struct inertia_data *data = dev->data;

    data->dev = dev;
    k_work_init_delayable(&data->work, inertia_work_handler);
    return 0;
}

static struct zmk_input_processor_driver_api inertia_driver_api = {
    .handle_event = inertia_handle_event,
};

#define INERTIA_INST(n)                                                                            \
    BUILD_ASSERT(DT_INST_PROP(n, start_rate) > DT_INST_PROP(n, stop_rate),                         \
                 "start-rate must be larger than stop-rate");                                      \
    BUILD_ASSERT(DT_INST_PROP(n, decay_ms) > 0, "decay-ms must be positive");                      \
    BUILD_ASSERT(DT_INST_PROP(n, stop_rate) > 0, "stop-rate must be positive");                    \
    static const struct inertia_config inertia_config_##n = {                                      \
        .code = DT_INST_PROP(n, code),                                                             \
        .start_rate = DT_INST_PROP(n, start_rate),                                                 \
        .min_notches = DT_INST_PROP(n, min_notches),                                               \
        .gain_percent = DT_INST_PROP(n, gain_percent),                                             \
        .decay_ms = DT_INST_PROP(n, decay_ms),                                                     \
        .stop_rate = DT_INST_PROP(n, stop_rate),                                                   \
        .max_ms = DT_INST_PROP(n, max_ms),                                                         \
    };                                                                                             \
    static struct inertia_data inertia_data_##n;                                                   \
    DEVICE_DT_INST_DEFINE(n, inertia_init, NULL, &inertia_data_##n, &inertia_config_##n,           \
                          POST_KERNEL, CONFIG_KERNEL_INIT_PRIORITY_DEFAULT, &inertia_driver_api);

DT_INST_FOREACH_STATUS_OKAY(INERTIA_INST)

#define INERTIA_DEV_PTR(n) DEVICE_DT_INST_GET(n),

static const struct device *const inertia_devs[] = {DT_INST_FOREACH_STATUS_OKAY(INERTIA_DEV_PTR)};

/* キーを押したら (左右どちらでも) 慣性を止める */
static int inertia_position_listener(const zmk_event_t *eh) {
    const struct zmk_position_state_changed *ev = as_zmk_position_state_changed(eh);

    if (ev == NULL || !ev->state) {
        return ZMK_EV_EVENT_BUBBLE;
    }

    for (size_t i = 0; i < ARRAY_SIZE(inertia_devs); i++) {
        struct inertia_data *data = inertia_devs[i]->data;
        k_spinlock_key_t key = k_spin_lock(&data->lock);

        inertia_reset_locked(data);
        k_spin_unlock(&data->lock, key);
        k_work_cancel_delayable(&data->work);
    }

    return ZMK_EV_EVENT_BUBBLE;
}

ZMK_LISTENER(split54tp_scroll_inertia, inertia_position_listener);
ZMK_SUBSCRIPTION(split54tp_scroll_inertia, zmk_position_state_changed);

#endif /* DT_HAS_COMPAT_STATUS_OKAY(DT_DRV_COMPAT) */

/*
 * split54tp: ホイールの目盛りを 1 つずつに分けて、間を空けて送る (2026-12-05、keyboard-project/docs/rev7-修正計画.md 手順 362)
 *
 *   ・背景: ユーザー「(エンコーダの) 速度はだいぶ良くなりました。但しスムーズさはまだ欠けておりかくかくします」(手順 355)。
 *     確かめたのは Brave。Mac 側のアプリ (Mos) も高分解能スクロールも使わない (手順 361)。
 *     エンコーダの段は W9 (×4、split54tp.dtsi の enc_scroll_speed)、かくかくが目立つのは回している間。
 *     W9 では 1 クリックが 1 回の知らせで 4 目盛り (WHEEL = 4) になり、画面が 4 目盛りぶん一度に跳ぶ。
 *   ・ここでは来た目盛りをためておき、1 目盛りずつ間を空けて送る。進む量は同じで、1 回の跳びが 1/4 になる。
 *     間 = 「知らせが来る間隔 ÷ 1 回の目盛りの数」(次の知らせが来るまでに送り終わる速さ)。min-step-ms〜max-step-ms に収める。
 *     回し始め (間隔が分からないとき) は first-step-ms。最初の 1 目盛りはすぐ送る (遅れを小さく)。
 *     たまりが max-backlog を超えたら、超えた分をまとめて送る (遅れがたまらないように)。
 *   ・逆に回したら、前の向きの残りは捨てる。キーを押したら残りを捨てる
 *     (Cmd などと重なって拡大・縮小にならないように。慣性 input_processor_scroll_inertia.c と同じ)。
 *   ・使い方: 受け口 (input-listener) の input-processors の最後に置く (来た目盛りは止め、自分を入力の機器として送り直す)。
 *     送り直した目盛りを受ける input-listener (device = この processor、input-processors なし) も要る (split54tp_right.overlay)。
 *   ・Mac は続けて速く来る目盛りを加速するので、同じ W でも進む量が増えるかもしれない (実機で未確認)。そのときは W を下げる。
 *
 * ★ 2026-12-15 (keyboard-project/docs/rev7-修正計画.md 手順 464) 送る間を「ならした 1 回の目盛りの数」で割るようにした。
 *   ユーザー (Mac、W6): 「エンコーダがかくかくです。もう少しスムーズに動かしたいですね。」
 *   W6 (×1.5) では知らせの目盛りが 1・2・1・2 と交互になる。前は「最後の知らせの目盛りの数」で割っていたので、
 *   送る間が「1 間隔・半分・半分」とばらついた (1 クリック 80 ms のとき 80・40・40 ms。手元のまね spread_sim.py)。
 *   今は 1 回の目盛りの数をならし (新しい値を 1/4 の重みで足す。2 回目は 2 つの平均)、間 = ならした間隔 ÷ それ
 *   (W6 なら間隔 ÷ 1.5)。たまりが 2 回分を超えたときだけ、前と同じく残りで割って追いつく。
 *   手元のまね: 1 クリック 40 / 80 / 120 / 150 ms → 送る間 26〜29 / 53〜58 / 80〜87 / 100〜109 ms
 *   (前は 20〜40 / 40〜80 / 60〜100 / 75〜145 ms。150 ms は max-step-ms を 80 → 120 にした分も入る)。
 *   W5 (×1)・W7 (×2)・W8・W9 のように 1 回の目盛りの数が変わらない段では、前と同じ間になる。
 *
 * ★ 2026-12-15 (keyboard-project/docs/rev7-修正計画.md 手順 477) 知らせの間隔を、時定数 smooth-ms でゆっくりならせるようにした。
 *   ユーザー: 「TPでのスクロールの方がよりなめらかです。」→ 記録のページで比べた (手順 476): 1 回の量・回数は TP の速めと
 *   エンコーダ W7 で近いが、エンコーダは送る間が 17〜89 ms とばらつき (TP の速めは 43〜67 ms)、Mac の加速で 1 回の量も上下した。
 *   指でなでるたびに「速くなって止まる」をくり返すので、前の「1 ノッチごとに半分の重みで追う」では、なでている間は 25 ms ほど、
 *   なで終わりで目盛りが尽きて 75〜85 ms 空く、をくり返していた (手元のまね enc_smooth_sim.py でも同じ形が出た)。
 *   ・smooth-ms > 0 のとき: ならした間隔 += (今の間隔 − ならした間隔) × dt ÷ (dt + smooth-ms)
 *     (dt = 前の知らせからの時間。TP の smooth-ms と同じ考え。50 ms おきなら 1/5、100 ms おきなら 1/3 の重み)。
 *     なでている間は少しゆっくり送ってためておき、なで終わりの間もその速さで送り続ける。
 *   ・たまりが 2 回の知らせの分を超えたときの追いつきも、「2 回分 ÷ 残り」の倍率で少しずつ速くする
 *     (前は 2 回分を超えたとたんに間が半分になり、それも跳びになっていた)。
 *   ・smooth-ms = 0 なら前と同じ (半分の重み、追いつきも前と同じ)。
 *   手元のまね (W7、速くなでる 4 ノッチ 50 ms・なでる間 270 ms、慣性あり): 送る間のばらつき 0.44 → 0.27、
 *   隣どうしで間が 2 倍以上ちがう所 14 → 3 回。代わりに、なでて回すときの遅れが平均 67 → 207 ms (慣性なしで数えた値)。
 *   一定の速さで回すときは、間も遅れもほぼ前と同じ (60 ms おき: 遅れ 16 → 17 ms)。
 */

#define DT_DRV_COMPAT zmk_input_processor_wheel_spread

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

/* SPLIT54TP_SPREAD_CORE_BEGIN (手元の確かめはここから SPLIT54TP_SPREAD_CORE_END までを読む) */

/* 知らせの間がこれより空いたら、間隔を測り直す (回し始めとみなす) */
#define SPREAD_GAP_MS 600 /* 慣性 (INERTIA_GAP_MS) と同じ。3 クリック/秒 くらいまでゆっくり回しても、間隔で割って広げる */

struct spread_config {
    uint16_t code;
    uint16_t first_step_ms; /* 間隔が分からないとき (回し始め) の、目盛りどうしの間 */
    uint16_t min_step_ms;   /* 目盛りどうしの間の下限 */
    uint16_t max_step_ms;   /* 目盛りどうしの間の上限 */
    uint16_t max_backlog;   /* ためておく目盛りの上限。超えた分はまとめて送る */
    uint16_t smooth_ms;     /* ★ 2026-12-15 (手順 477) 知らせの間隔をならす時定数。0 = 前と同じ (1 ノッチごとに半分の重み) */
};

struct spread_data {
    const struct device *dev;
    struct k_spinlock lock;
    struct k_work_delayable work;
    int32_t pending;     /* まだ送っていない目盛り (符号 = 向き) */
    int8_t dir;          /* 最後の知らせの向き (+1 / −1)。0 = 無い */
    int64_t last_in_ms;  /* 最後に知らせが来た時刻。0 = 無い */
    int32_t avg_in16;    /* ならした知らせの間隔 (ms の 16 倍)。0 = 分からない */
    int32_t avg_per16;   /* ならした 1 回の知らせの目盛りの数 (16 倍)。★ 2026-12-15 (手順 464) 前は最後の知らせの数 per_in */
    uint8_t n_since;     /* 回し始めてから来た知らせの数 (2 回目は 2 つの平均にするため。255 で止める) */
    int64_t last_out_ms; /* 最後に送った時刻。0 = 無い */
};

/* 次の目盛りまでの間 (ms) */
static int32_t spread_step_ms_locked(const struct spread_config *cfg, const struct spread_data *data) {
    if (data->avg_in16 <= 0) {
        return CLAMP((int32_t)cfg->first_step_ms, (int32_t)cfg->min_step_ms, (int32_t)cfg->max_step_ms);
    }
    const int32_t left = (data->pending < 0) ? -data->pending : data->pending;
    const int32_t per16 = MAX(data->avg_per16, 16);

    /* ★ 2026-12-15 (手順 464) たまりが 2 回の知らせの分を超えたら、残りで割って速く送る (前と同じ追いつき方) */
    if (left * 16 > 2 * per16) {
        if (cfg->smooth_ms > 0) {
            /* ★ 2026-12-15 (手順 477) 間 × (2 回分 ÷ 残り): 2 回分を超えた分だけ少しずつ速くする (跳ばない) */
            return CLAMP(data->avg_in16 * 2 / (16 * left), (int32_t)cfg->min_step_ms, (int32_t)cfg->max_step_ms);
        }
        return CLAMP(data->avg_in16 / (16 * left), (int32_t)cfg->min_step_ms, (int32_t)cfg->max_step_ms);
    }
    /* ふだんは、ならした間隔 ÷ ならした 1 回の目盛りの数 (W6 なら ÷ 1.5) で、同じ間で送る */
    return CLAMP(data->avg_in16 / per16, (int32_t)cfg->min_step_ms, (int32_t)cfg->max_step_ms);
}

/* 次に送る時刻までの待ち (ms)。最後に送ってから step 空ける。過ぎていれば 0 */
static int32_t spread_delay_ms_locked(const struct spread_config *cfg, const struct spread_data *data,
                                      int64_t now) {
    if (data->last_out_ms == 0) {
        return 0;
    }
    const int64_t due = data->last_out_ms + spread_step_ms_locked(cfg, data);

    return (due > now) ? (int32_t)(due - now) : 0;
}

static void spread_reset_locked(struct spread_data *data) {
    data->pending = 0;
    data->dir = 0;
    data->last_in_ms = 0;
    data->avg_in16 = 0;
    data->avg_per16 = 0;
    data->n_since = 0;
}

static int spread_handle_event(const struct device *dev, struct input_event *event, uint32_t param1,
                               uint32_t param2, struct zmk_input_processor_state *state) {
    const struct spread_config *cfg = dev->config;
    struct spread_data *data = dev->data;

    ARG_UNUSED(param1);
    ARG_UNUSED(param2);
    ARG_UNUSED(state);

    if (event->type != INPUT_EV_REL || event->code != cfg->code || event->value == 0) {
        return ZMK_INPUT_PROC_CONTINUE;
    }

    const int32_t v = event->value;
    const int8_t dir = (v > 0) ? 1 : -1;
    const int64_t now = k_uptime_get();

    k_spinlock_key_t key = k_spin_lock(&data->lock);

    bool restart = false; /* ★ 2026-12-15 (手順 464) 回し始め = 1 回の目盛りの数も測り直す */

    if (dir != data->dir) {
        /* 逆に回した (または回し始め): 前の向きの残りは捨て、間隔を測り直す */
        data->pending = 0;
        data->avg_in16 = 0;
        restart = true;
    } else {
        const int64_t dt = now - data->last_in_ms;

        if (data->last_in_ms == 0 || dt > SPREAD_GAP_MS) {
            data->avg_in16 = 0; /* 間が空いた: 測り直す */
            restart = true;
        } else if (dt > 0) {
            const int32_t dt16 = (int32_t)(dt * 16);

            if (data->avg_in16 == 0) {
                data->avg_in16 = dt16;
            } else if (cfg->smooth_ms > 0) {
                /* ★ 2026-12-15 (手順 477) 時定数 smooth-ms でならす (重み = dt ÷ (dt + smooth-ms))。
                 *   dt ≤ SPREAD_GAP_MS (600) なので、掛け算は 9600 × 600 ほどで int32 に十分入る */
                data->avg_in16 += (dt16 - data->avg_in16) * (int32_t)dt / ((int32_t)dt + (int32_t)cfg->smooth_ms);
            } else {
                data->avg_in16 = (data->avg_in16 + dt16) / 2;
            }
        }
        /* dt == 0 (同じ ms に 2 つ) は間隔を変えない */
    }
    data->dir = dir;
    data->last_in_ms = now;
    {
        const int32_t a16 = ((v > 0) ? v : -v) * 16;

        if (restart || data->avg_per16 == 0) {
            data->avg_per16 = a16;
            data->n_since = 1;
        } else {
            if (data->n_since < UINT8_MAX) {
                data->n_since++;
            }
            /* 2 回目は 2 つの平均 (W6 の 1・2 をすぐ 1.5 にする)、そのあとは新しい値を 1/4 の重みで足す */
            data->avg_per16 = (data->n_since == 2) ? (data->avg_per16 + a16) / 2
                                                   : (data->avg_per16 * 3 + a16) / 4;
        }
    }
    data->pending += v;

    const int32_t delay = spread_delay_ms_locked(cfg, data, now);

    k_spin_unlock(&data->lock, key);

    k_work_reschedule(&data->work, K_MSEC(delay));

    event->value = 0;
    return ZMK_INPUT_PROC_STOP; /* この知らせは止め、目盛りは spread_work_handler が送る */
}

static void spread_work_handler(struct k_work *work) {
    struct k_work_delayable *dwork = k_work_delayable_from_work(work);
    struct spread_data *data = CONTAINER_OF(dwork, struct spread_data, work);
    const struct device *dev = data->dev;
    const struct spread_config *cfg = dev->config;
    const int64_t now = k_uptime_get();
    int32_t send = 0;
    int32_t next_ms = -1;

    k_spinlock_key_t key = k_spin_lock(&data->lock);

    if (data->pending != 0) {
        const int32_t left = (data->pending < 0) ? -data->pending : data->pending;
        const int32_t n = MAX(left - (int32_t)cfg->max_backlog, 1);

        send = (data->pending < 0) ? -n : n;
        data->pending -= send;
        data->last_out_ms = now;
        if (data->pending != 0) {
            next_ms = spread_step_ms_locked(cfg, data);
        }
    }

    k_spin_unlock(&data->lock, key);

    if (send != 0) {
        int err = input_report_rel(dev, cfg->code, send, true, K_NO_WAIT);

        if (err < 0) {
            LOG_WRN("wheel spread: report failed (%d)", err);
        }
    }
    if (next_ms >= 0) {
        k_work_reschedule(&data->work, K_MSEC(next_ms));
    }
}

/* SPLIT54TP_SPREAD_CORE_END */

static int spread_init(const struct device *dev) {
    struct spread_data *data = dev->data;

    data->dev = dev;
    k_work_init_delayable(&data->work, spread_work_handler);
    return 0;
}

static struct zmk_input_processor_driver_api spread_driver_api = {
    .handle_event = spread_handle_event,
};

#define SPREAD_INST(n)                                                                             \
    BUILD_ASSERT(DT_INST_PROP(n, min_step_ms) > 0, "min-step-ms must be positive");                \
    BUILD_ASSERT(DT_INST_PROP(n, min_step_ms) <= DT_INST_PROP(n, max_step_ms),                     \
                 "min-step-ms must not be larger than max-step-ms");                               \
    BUILD_ASSERT(DT_INST_PROP(n, max_backlog) > 0, "max-backlog must be positive");                \
    static const struct spread_config spread_config_##n = {                                        \
        .code = DT_INST_PROP(n, code),                                                             \
        .first_step_ms = DT_INST_PROP(n, first_step_ms),                                           \
        .min_step_ms = DT_INST_PROP(n, min_step_ms),                                               \
        .max_step_ms = DT_INST_PROP(n, max_step_ms),                                               \
        .max_backlog = DT_INST_PROP(n, max_backlog),                                               \
        .smooth_ms = DT_INST_PROP(n, smooth_ms),                                                   \
    };                                                                                             \
    static struct spread_data spread_data_##n;                                                     \
    DEVICE_DT_INST_DEFINE(n, spread_init, NULL, &spread_data_##n, &spread_config_##n, POST_KERNEL,  \
                          CONFIG_KERNEL_INIT_PRIORITY_DEFAULT, &spread_driver_api);

DT_INST_FOREACH_STATUS_OKAY(SPREAD_INST)

/* キーを押したら、残りの目盛りを捨てる (慣性と同じ。Cmd + ホイール = 拡大・縮小 などにならないように) */
#define SPREAD_DEV_PTR(n) DEVICE_DT_INST_GET(n),
static const struct device *const spread_devs[] = {DT_INST_FOREACH_STATUS_OKAY(SPREAD_DEV_PTR)};

static int spread_position_listener(const zmk_event_t *eh) {
    const struct zmk_position_state_changed *ev = as_zmk_position_state_changed(eh);

    if (ev == NULL || !ev->state) {
        return ZMK_EV_EVENT_BUBBLE;
    }
    for (size_t i = 0; i < ARRAY_SIZE(spread_devs); i++) {
        struct spread_data *data = spread_devs[i]->data;
        k_spinlock_key_t key = k_spin_lock(&data->lock);

        spread_reset_locked(data);
        k_spin_unlock(&data->lock, key);
        k_work_cancel_delayable(&data->work);
    }
    return ZMK_EV_EVENT_BUBBLE;
}

ZMK_LISTENER(split54tp_wheel_spread, spread_position_listener);
ZMK_SUBSCRIPTION(split54tp_wheel_spread, zmk_position_state_changed);

#endif /* DT_HAS_COMPAT_STATUS_OKAY(DT_DRV_COMPAT) */

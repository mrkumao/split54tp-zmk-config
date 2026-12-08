/*
 * split54tp: 倍率を動作中に変えられる scaler (2026-11-04)
 *
 *   ZMK 本体の zip_xy_scaler は倍率がビルド時に固定なので、キーで上げ下げできるように作った。
 *   計算は本体の input_processor_scaler.c と同じ (端数は track-remainders で繰り越す)。
 *     出力 = 入力 × levels[段] / 100
 *   段は &tps_l / &tps_r (behavior_tp_speed.c) から tp_speed_change() で変える。
 *   段の番号は settings の "tp_speed/<ノード名>" に保存し、電源を切っても残る。
 *   保存は最後の変更から CONFIG_ZMK_SETTINGS_SAVE_DEBOUNCE (既定 60 秒) 後
 *   (フラッシュの書き込み回数を減らすため。ZMK 本体の出力先の保存と同じやり方)。
 *   左右のスティックの受信はどちらもセントラル (右) にあるので、これは右だけで動けばよい。
 *
 * ★ 2026-11-11 スクロールの速さ (tp_scroll_speed、ホイールを小さくする) にも使うため、割る数 divisor を足した
 *   (既定 100 = 今までどおりパーセント)。段の番号を読む tp_speed_get_level() も足した (OLED にスクロールの段を出す)。
 *
 * ★ 2026-11-15 エンコーダのスクロールの速さ (split54tp.dtsi の enc_scroll_speed) にも使う。
 *   reset-remainder-on-reverse があるときは、入力の向き (正負) が端数と逆になったら端数を捨てる
 *   (1/5 などで下へ 3 ノッチ回したあと上へ回すと、端数 -600 を打ち消すまで上へ動かないため)。
 *
 * ★ 2026-11-08 OLED に段を出すため、今の倍率を読む tp_speed_get_percent() と、
 *   段が変わったときのイベント split54tp_tp_speed_changed を足した (include/split54tp/tp_speed.h)。
 *   保存した段を起動時に読み込んだときもイベントを出す (画面が先にできていても正しい値に直るように)。
 *
 * ★ 2026-12-04 sqrt-curve があるときは、倍率を掛ける前に入力 v を √|v| に縮める (スクロールの速さ tp_scroll_speed 用。
 *   「じわっと動き始めて急に爆速」の対策。keyboard-project/docs/rev7-修正計画.md 手順 338、曲線は include/split54tp/tp_curve.h)。
 *     出力 = √|v| × levels[段] / divisor (向きは v のまま)
 *   √|v| は 16 倍の整数なので、割る数も 16 倍にして計算する (端数も 16 倍の単位で繰り越す)。
 *   sqrt-curve の無いノード (カーソルの tp_speed_l / _r、エンコーダの enc_scroll_speed) は今までと同じ。
 *
 * ★ 2026-12-05 pow23-curve を足した (√ の代わりに |v|^(2/3)。ユーザーが案 C2 を選んだ。手順 338 の続き)。
 *     出力 = |v|^(2/3) × levels[段] / divisor (向きは v のまま)。16 倍の整数で返すのは √ と同じなので、割る数の扱いも同じ。
 *   sqrt-curve と pow23-curve は同時に付けられない (BUILD_ASSERT)。
 *
 * ★ 2026-12-05 (2 回目) pow34-curve (|v|^(3/4)) と smooth-ms (速さをならす) を足した
 *   (ユーザーが案 D を選んだ。keyboard-project/docs/rev7-修正計画.md 手順 351・352)。
 *   ・ユーザー: 「S4 のスピードが少しつづき、徐々にスピードが上がっていく感じがよい。今は途中で止まる感じになり、階段状にスピードが変わる」。
 *   ・pow34-curve: S4 で使うと、いちばん遅い速さは S4 のまま、強く押したときは 2/3 乗・S5 とほぼ同じ (tp_curve.h)。
 *   ・smooth-ms: 曲線のあとの値を、時定数 smooth-ms でならしてから倍率を掛ける。
 *     センサの値は整数なので、力が 1 増えるたびに速さが約 2 割ずつ段で上がっていた (手順 351 の計算)。ならすと段の変わり目がなだらかになる。
 *     ならした値の合計は元の値の合計とほぼ同じ (速さの平均は変わらない)。
 *     前の値から TP_SPEED_SMOOTH_GAP_MS より空いた (離した) ときと、向きが変わったときは、ならさずに今の値から始める (動き始めが遅れない)。
 *     離すと値が来なくなるので、すぐ止まる (ならした分の「余り」は送らない)。
 *     状態は listener (state->input_device_index) と codes の番号ごとに持つ (左右のスティック・上下と左右のスクロールが混ざらないように)。
 *   ・曲線は 1 つだけ付けられる (BUILD_ASSERT)。smooth-ms の無いノード (カーソル・エンコーダ) は今までと同じ。
 *
 * ★ 2026-12-09 windows-wheel-scale を足した (ユーザーが案 K を選んだ。keyboard-project/docs/rev7-修正計画.md 手順 377〜379)。
 *   ・ユーザー: 「ゆっくりスクロールしようとすると段々の速度になる」→「Mac側は少しだけカクつくもののわりとスムーズ。
 *     Windows側は (画面が跳ぶのも、速さが段で変わるのも) 両方」。Windows の「一度にスクロールする行数」は 4 だった。
 *   ・Windows では 1 目盛り = その行数ぶん画面が跳ぶ。ユーザーが行数を 1 にし、ここで OS が Windows のときだけ
 *     上下のホイール (INPUT_REL_WHEEL) を割る前に windows-wheel-scale 倍する (端数の繰り越しの前なので、目盛りが
 *     1 つずつ、間を詰めて出る)。進む行数は今までと同じで、1 回の跳びは 1/倍、回数は 倍。
 *   ・OS は src/os_layers.c の split54tp_os_current() (今有効な OS のレイヤー)。Mac・iOS などは今までと同じ。
 *   ・左右のホイール (HWHEEL) は掛けない (Windows の横の設定は別で、変えていないため)。
 */

#define DT_DRV_COMPAT zmk_input_processor_tp_speed

#include <stdio.h>

#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/settings/settings.h>
#include <zephyr/sys/util.h>
#include <drivers/input_processor.h>

#include <zephyr/dt-bindings/input/input-event-codes.h> /* ★ 2026-12-09 INPUT_REL_WHEEL */

#include <split54tp/tp_speed.h>
#include <split54tp/tp_curve.h> /* ★ 2026-12-04 sqrt-curve */
#if IS_ENABLED(CONFIG_SPLIT54TP_OS_LAYERS)
#include <split54tp/os_layers.h> /* ★ 2026-12-09 windows-wheel-scale */
#endif

#include <zephyr/logging/log.h>

LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);

#if DT_HAS_COMPAT_STATUS_OKAY(DT_DRV_COMPAT)

#define TP_SPEED_SETTINGS_ROOT "tp_speed"

ZMK_EVENT_IMPL(split54tp_tp_speed_changed);

struct tp_speed_config {
    uint8_t type;
    size_t codes_len;
    const uint16_t *codes;
    size_t levels_len;
    const uint16_t *levels;
    uint8_t default_level;
    uint16_t divisor;
    bool reset_on_reverse;
    bool sqrt_curve; /* ★ 2026-12-04 */
    bool pow23_curve; /* ★ 2026-12-05 */
    bool pow34_curve; /* ★ 2026-12-05 (2 回目) */
    uint16_t smooth_ms; /* ★ 2026-12-05 (2 回目) 0 = ならさない */
    uint8_t windows_wheel_scale; /* ★ 2026-12-09 1 = 掛けない */
};

/* ★ 2026-12-09 今の OS が Windows か (OS のレイヤーが無いビルドでは false) */
static bool tp_speed_os_is_windows(void) {
#if IS_ENABLED(CONFIG_SPLIT54TP_OS_LAYERS)
    return split54tp_os_current() == SPLIT54TP_OS_WIN;
#else
    return false;
#endif
}

/* ★ 2026-12-05 (2 回目) smooth-ms の状態。listener の番号は 8 未満、codes は先頭の 2 つまで (それより先はならさない)。
 *   右のビルドの listener は 5 つ (右のスティック・左のスティック・&mmv・&msc・エンコーダの慣性)。番号の付き方は devicetree しだい */
#define TP_SPEED_SMOOTH_LISTENERS 8
#define TP_SPEED_SMOOTH_CODES 2
/* この時間より前の値から空いたら、ならさずに今の値から始める (ms)。読み取りは 1 秒に約 140 回 (約 7 ms ごと) */
#define TP_SPEED_SMOOTH_GAP_MS 100

struct tp_speed_smooth {
    int64_t last_ms; /* 前の値の時刻。0 = まだ無い */
    int32_t s256;    /* ならした値 (曲線のあとの値の 256 倍) */
    int32_t frac;    /* 整数にしたときの端数 (256 倍、符号つき)。次へ繰り越す */
};

struct tp_speed_data {
    const struct device *dev;
    uint8_t level;
#if IS_ENABLED(CONFIG_SETTINGS)
    struct k_work_delayable save_work;
#endif
    struct tp_speed_smooth smooth[TP_SPEED_SMOOTH_LISTENERS][TP_SPEED_SMOOTH_CODES]; /* ★ 2026-12-05 (2 回目) */
};

/*
 * ★ 2026-12-05 (2 回目) 値 x (曲線のあとの値) をならして返す。時定数 tau_ms の 1 次の遅れ:
 *   s ← s + (x − s) × dt / (tau + dt)。返すのは s を整数にした値 (端数は繰り越す)。
 *   x は 16 × 4096 以下 (曲線の頭打ち) なので 256 倍しても int32 に入る。差 × dt は 64 ビットで計算する。
 */
static int32_t tp_speed_smooth_value(struct tp_speed_smooth *sm, int32_t x, uint16_t tau_ms) {
    const int64_t now = k_uptime_get();
    const int64_t dt = now - sm->last_ms;
    const int32_t x256 = x * 256;

    if (sm->last_ms == 0 || dt > TP_SPEED_SMOOTH_GAP_MS || (x > 0 && sm->s256 < 0) ||
        (x < 0 && sm->s256 > 0)) {
        sm->s256 = x256; /* 動き始め・離したあと・向きが変わった: 今の値から */
        sm->frac = 0;
    } else if (dt > 0) {
        sm->s256 += (int32_t)(((int64_t)x256 - sm->s256) * dt / ((int64_t)tau_ms + dt));
    }
    sm->last_ms = now;

    const int32_t acc = sm->s256 + sm->frac;
    const int32_t out = acc / 256; /* 0 の方へ切り捨て。端数は符号つきで残す */

    sm->frac = acc - out * 256;
    return out;
}

static int tp_speed_handle_event(const struct device *dev, struct input_event *event,
                                 uint32_t param1, uint32_t param2,
                                 struct zmk_input_processor_state *state) {
    const struct tp_speed_config *cfg = dev->config;
    struct tp_speed_data *data = dev->data;

    if (event->type != cfg->type) {
        return ZMK_INPUT_PROC_CONTINUE;
    }

    for (size_t i = 0; i < cfg->codes_len; i++) {
        if (cfg->codes[i] != event->code) {
            continue;
        }

        // int8 の入力 × 300% でも int16 を超えるので、32 bit で計算する
        int32_t in = event->value;
        int32_t divisor = cfg->divisor;

        /* ★ 2026-12-04 sqrt-curve: v → √|v| (16 倍)。割る数も 16 倍 (端数は ±16 × divisor 未満 = int16 に入る。下の BUILD_ASSERT) */
        if (cfg->sqrt_curve) {
            in = split54tp_sqrt_curve16(in);
            divisor *= SPLIT54TP_CURVE_ONE;
        } else if (cfg->pow23_curve) { /* ★ 2026-12-05 v → |v|^(2/3) (16 倍)。割る数の扱いは sqrt-curve と同じ */
            in = split54tp_pow23_curve16(in);
            divisor *= SPLIT54TP_CURVE_ONE;
        } else if (cfg->pow34_curve) { /* ★ 2026-12-05 (2 回目) v → |v|^(3/4) (16 倍)。割る数の扱いは sqrt-curve と同じ */
            in = split54tp_pow34_curve16(in);
            divisor *= SPLIT54TP_CURVE_ONE;
        }

        /* ★ 2026-12-05 (2 回目) smooth-ms: 倍率を掛ける前にならす (listener と codes の番号ごと) */
        if (cfg->smooth_ms > 0 && state && state->input_device_index < TP_SPEED_SMOOTH_LISTENERS &&
            i < TP_SPEED_SMOOTH_CODES) {
            in = tp_speed_smooth_value(&data->smooth[state->input_device_index][i], in, cfg->smooth_ms);
        }

        int32_t value = in * (int32_t)cfg->levels[data->level];

        /* ★ 2026-12-09 windows-wheel-scale: Windows のときだけ、上下のホイールを割る前に倍にする。
         *   倍は 1〜8 (下の BUILD_ASSERT)。今の値 (スクロール: in ≤ 16 × 4096・levels ≤ 125 /
         *   エンコーダ: in は 1 ノッチ 1 前後・levels ≤ 4000) なら × 8 でも int32 に十分入る */
        if (cfg->windows_wheel_scale > 1 && event->code == INPUT_REL_WHEEL && tp_speed_os_is_windows()) {
            value *= cfg->windows_wheel_scale;
        }

        if (state && state->remainder) {
            if (cfg->reset_on_reverse &&
                ((value > 0 && *state->remainder < 0) || (value < 0 && *state->remainder > 0))) {
                *state->remainder = 0;
            }
            value += *state->remainder;
        }

        int32_t scaled = value / divisor;

        if (state && state->remainder) {
            *state->remainder = (int16_t)(value - scaled * divisor);
        }

        event->value = scaled;
        break;
    }

    return ZMK_INPUT_PROC_CONTINUE;
}

#if IS_ENABLED(CONFIG_SETTINGS)
static void tp_speed_save_work(struct k_work *work) {
    struct k_work_delayable *dwork = k_work_delayable_from_work(work);
    struct tp_speed_data *data = CONTAINER_OF(dwork, struct tp_speed_data, save_work);
    char key[40];

    snprintf(key, sizeof(key), TP_SPEED_SETTINGS_ROOT "/%s", data->dev->name);

    int err = settings_save_one(key, &data->level, sizeof(data->level));
    if (err < 0) {
        LOG_ERR("Failed to save %s (err %d)", key, err);
    }
}
#endif

/*
 * 段を変える。step = -1 (下げる) / +1 (上げる) / 0 (既定に戻す)。
 * 端の段より先へは進まない。戻り値は変更後の段。
 */
int tp_speed_change(const struct device *dev, int step) {
    const struct tp_speed_config *cfg = dev->config;
    struct tp_speed_data *data = dev->data;

    int level = (step == 0) ? cfg->default_level : data->level + step;
    level = CLAMP(level, 0, (int)cfg->levels_len - 1);

    if (level != data->level) {
        data->level = level;
#if IS_ENABLED(CONFIG_SETTINGS)
        k_work_reschedule(&data->save_work, K_MSEC(CONFIG_ZMK_SETTINGS_SAVE_DEBOUNCE));
#endif
        raise_split54tp_tp_speed_changed(
            (struct split54tp_tp_speed_changed){.dev = dev, .percent = cfg->levels[level]});
    }

    LOG_INF("%s: level %d (%d%%)", dev->name, level, cfg->levels[level]);

    return level;
}

/* 今の段の番号 (0 始まり)。OLED の画面から読む (2026-11-11) */
int tp_speed_get_level(const struct device *dev) {
    const struct tp_speed_data *data = dev->data;

    return data->level;
}

/* 今の倍率 (%)。OLED の画面から読む */
int tp_speed_get_percent(const struct device *dev) {
    const struct tp_speed_config *cfg = dev->config;
    const struct tp_speed_data *data = dev->data;

    return cfg->levels[data->level];
}

static int tp_speed_init(const struct device *dev) {
    struct tp_speed_data *data = dev->data;

    // 段は data の初期値 (default-level) か、settings から読んだ値のまま触らない
    data->dev = dev;
#if IS_ENABLED(CONFIG_SETTINGS)
    k_work_init_delayable(&data->save_work, tp_speed_save_work);
#endif

    return 0;
}

static struct zmk_input_processor_driver_api tp_speed_driver_api = {
    .handle_event = tp_speed_handle_event,
};

#define TP_SPEED_INST(n)                                                                           \
    BUILD_ASSERT(DT_INST_PROP(n, default_level) < DT_INST_PROP_LEN(n, levels),                     \
                 "default-level must be an index of levels");                                      \
    BUILD_ASSERT(DT_INST_PROP(n, divisor) > 0, "divisor must be positive");                       \
    BUILD_ASSERT(!(DT_INST_PROP(n, sqrt_curve) || DT_INST_PROP(n, pow23_curve) ||                  \
                   DT_INST_PROP(n, pow34_curve)) ||                                                \
                     DT_INST_PROP(n, divisor) * SPLIT54TP_CURVE_ONE <= INT16_MAX,                  \
                 "sqrt-curve / pow23-curve / pow34-curve: divisor x 16 must fit the int16 remainder"); \
    BUILD_ASSERT((DT_INST_PROP(n, sqrt_curve) + DT_INST_PROP(n, pow23_curve) +                     \
                  DT_INST_PROP(n, pow34_curve)) <= 1,                                              \
                 "only one of sqrt-curve / pow23-curve / pow34-curve can be used");               \
    BUILD_ASSERT(DT_INST_PROP(n, smooth_ms) <= 2000, "smooth-ms must be 0..2000");                 \
    BUILD_ASSERT(DT_INST_PROP(n, windows_wheel_scale) >= 1 &&                                      \
                     DT_INST_PROP(n, windows_wheel_scale) <= 8,                                    \
                 "windows-wheel-scale must be 1..8");                                              \
    static const uint16_t tp_speed_codes_##n[] = DT_INST_PROP(n, codes);                           \
    static const uint16_t tp_speed_levels_##n[] = DT_INST_PROP(n, levels);                         \
    static const struct tp_speed_config tp_speed_config_##n = {                                    \
        .type = DT_INST_PROP(n, type),                                                             \
        .codes_len = DT_INST_PROP_LEN(n, codes),                                                   \
        .codes = tp_speed_codes_##n,                                                               \
        .levels_len = DT_INST_PROP_LEN(n, levels),                                                 \
        .levels = tp_speed_levels_##n,                                                             \
        .default_level = DT_INST_PROP(n, default_level),                                           \
        .divisor = DT_INST_PROP(n, divisor),                                                       \
        .reset_on_reverse = DT_INST_PROP(n, reset_remainder_on_reverse),                           \
        .sqrt_curve = DT_INST_PROP(n, sqrt_curve),                                                 \
        .pow23_curve = DT_INST_PROP(n, pow23_curve),                                               \
        .pow34_curve = DT_INST_PROP(n, pow34_curve),                                               \
        .smooth_ms = DT_INST_PROP(n, smooth_ms),                                                   \
        .windows_wheel_scale = DT_INST_PROP(n, windows_wheel_scale),                               \
    };                                                                                             \
    static struct tp_speed_data tp_speed_data_##n = {                                              \
        .level = DT_INST_PROP(n, default_level),                                                   \
    };                                                                                             \
    DEVICE_DT_INST_DEFINE(n, tp_speed_init, NULL, &tp_speed_data_##n, &tp_speed_config_##n,        \
                          POST_KERNEL, CONFIG_KERNEL_INIT_PRIORITY_DEFAULT, &tp_speed_driver_api);

DT_INST_FOREACH_STATUS_OKAY(TP_SPEED_INST)

#if IS_ENABLED(CONFIG_SETTINGS)
#define TP_SPEED_DEV_PTR(n) DEVICE_DT_INST_GET(n),

static const struct device *const tp_speed_devs[] = {DT_INST_FOREACH_STATUS_OKAY(TP_SPEED_DEV_PTR)};

static int tp_speed_settings_set(const char *name, size_t len, settings_read_cb read_cb,
                                 void *cb_arg) {
    for (size_t i = 0; i < ARRAY_SIZE(tp_speed_devs); i++) {
        const struct device *dev = tp_speed_devs[i];
        const char *next;

        if (!settings_name_steq(name, dev->name, &next) || next) {
            continue;
        }

        const struct tp_speed_config *cfg = dev->config;
        struct tp_speed_data *data = dev->data;
        uint8_t level;

        if (len != sizeof(level)) {
            return -EINVAL;
        }

        int rc = read_cb(cb_arg, &level, sizeof(level));
        if (rc < 0) {
            return rc;
        }

        // levels の段数を減らしたあとに古い値が残っていても、範囲外なら使わない
        if (level < cfg->levels_len) {
            data->level = level;
            raise_split54tp_tp_speed_changed(
                (struct split54tp_tp_speed_changed){.dev = dev, .percent = cfg->levels[level]});
        }

        return 0;
    }

    return -ENOENT;
}

SETTINGS_STATIC_HANDLER_DEFINE(tp_speed, TP_SPEED_SETTINGS_ROOT, NULL, tp_speed_settings_set, NULL,
                               NULL);
#endif /* IS_ENABLED(CONFIG_SETTINGS) */

#endif /* DT_HAS_COMPAT_STATUS_OKAY(DT_DRV_COMPAT) */

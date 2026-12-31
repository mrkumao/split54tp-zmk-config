/*
 * ★ 2026-12-13 TP の記録 (keyboard-project/docs/rev7-修正計画.md 手順 440)
 *
 * 目的: 左の TP が「動かそうとしても最初から動かない」止まり (手順 433・437・438) の中身を、本体に記録して残す。
 *   ふだんはケーブルなしで使い、左を USB で Mac につないだときに読み出す (Mac の keyboard-project/docs/tplog_read.py)。
 *   LPPS を読む回数は増やさない (ドライバがふだん読んだ結果を受けるだけ。試し A・B の条件は変わらない)。
 *
 * 記録するもの (1 件 24 バイト。時刻は起動からの ms = k_uptime_get_32。キーボードには時計がない):
 *   S 動き始め   止まっていた状態から、最初に引く量を超えた読み取り。
 *                前の動きの終わりからの間・最初の値 (基準を引いた力 / 生の値)・直前に押したこの側のキーとの間・
 *                知らせ始めるまでの時間・その直前に引く量以下の読み取りが続いた時間と回数・OLED に書いてからの間・
 *                基準の大きさ・読み取りの元 (割り込み / Low のまま / 見回り)
 *   E 動きの終わり 引く量以下の読み取り (離した) か、1 秒以上読み取りがなかったあとの次の動き始め。
 *                長さ・知らせた回数・読み取りの回数・最大の値・読み取りの間の最長・途中で押したキーの数・失敗した読み取りの数
 *     ★ 2026-12-27 (手順 568) v7 の上 8 ビット = 引く量以下に落ちても動きを続けた読み取りの数 (255 で頭打ち。
 *     CONFIG_SPLIT54TP_LPPS_HOLD_MIN)、下 8 ビット = 基準 (前と同じ)。長さには、続けた分も入る
 *   K 動いている途中にこの側のキーを押した (1 つの動きで 8 回まで)
 *   T 押している途中の止まり (src/pointing/lpps_rescue.c が数えるもの。OLED の TP 復旧の S・K と同じ)
 *     t = 止まりの始まり、b = 終わり方、v0 = 長さ、v1 = 長さ (秒)、v2 = 止まる直前の値。
 *     ★ 2026-12-16 (keyboard-project/docs/rev7-修正計画.md 手順 497) 止まりがなぜ終わったか (L2 = RAISE を押したら動いた、手順 494) と、
 *     なぜ始まったか (OLED に書いた直後、手順 495) を見分けるため、次を足した (v3 の 0x8000 が立っていれば、この版の記録):
 *       v3 = 0x8000 + 終わったときに一番新しい、この側のキーの位置 (0xFF = なし)、v4 = そのキーを押してから終わりまで、
 *       v5 = 最後に OLED に書いてから終わりまで、v6 = 始まりより前で一番新しい OLED への書き込みから始まりまで
 *       (直近 DISP_HIST 回より前なら「なし」)、v7 = 最後の 2 秒ごとの読み取りから終わりまで
 *   L 遅い (20ms 以上) か失敗した読み取り
 *   F TP 復旧のキー / C TP 校正のキー / W 校正を書いた結果 / B 起動 / Z 深い眠りに入る直前
 *     ★ 2026-12-13 (手順 449) F に、閉じる 1 バイトの読み取りの結果 (v7) を足した (b = 1 なら v7 がある。前の F は b = 0)
 *   D ★ 2026-12-15 (手順 488) TP を使っている間、OLED に書くのを待たせた (src/display/status_screen.c)。
 *     b = 1 なら待ちきれずに書いた (CONFIG_SPLIT54TP_OLED_TP_HOLD_MAX_MS。TP の動きと重なった)。v0 = 待った時間、
 *     v1 = 書いたときの、ドライバが最後に LPPS を読んでからの時間、v2 = 何を ('r' 描き直し / 'f' 1 分ごとの全部の書き直し)、
 *     v3 = 動きの途中か。残すのは b = 1 だけ (RAM には全部)
 *     ★ 2026-12-16 (手順 497) 本体には残さない (RAM だけ)。1 時間 15 分の 160 件のうち 44 件を占め、昼の止まりが上書きされた (手順 495)。
 *     待たせた回数と待ちきれず書いた回数を、読み出しの見出し (od=) に出す (この起動の分。保存しない)
 *     ★ 2026-12-18 (手順 536) 待ちが CONFIG_SPLIT54TP_TPLOG_OLED_HOLD_KEEP_MS (左 5 秒。右は 0 = 残さない) 以上のものは本体にも残す。
 *     待たせている途中でその長さを超えたときにも 1 件 (b = 2。まだ書いていない) 残す。
 *     v4 = 待った秒、v5 = 最後に押していた値を読んでから、v6 = 1 (v4・v5 がある)。手順 533・534 の左の OLED が止まって見えた件
 *     ★ 2026-12-18 (手順 543) b = 2 は本体に残さない (RAM だけ)。左は 60 秒にした (split54tp_left.conf)。
 *     手順 541: 5 秒では左の本体の 160 件のうち 130 件を占め、ほかの記録が約 3 時間分しか残らなかった。
 *   A ★ 2026-12-13 (手順 449、試し C) 置いている間の 2 秒ごとの読み取り (src/pointing/lpps_rescue.c の keepalive) のうち、
 *     MOTION が Low だった (ドライバが合図を拾えていなかった) か、High なのに押している値 (基準を引いた力が引く量を超える) が
 *     読めた (合図が出ていない止まり) もの。b = 基準を引いた力、v0 = MOTION、v1 = 3 バイトの結果、v2・v3 = 値、
 *     v4 = ドライバが最後に読んでから、v5 = 動きの途中か、v6 = 最後のキーから、v7 = 閉じる 1 バイトの結果。
 *     全部の回数は数だけ数え、読み出しの見出し (ka=) に出す (この起動の分。保存しない)
 *     ★ 2026-12-16 (手順 497) 本体に残すのは MOTION が Low だったものだけ。High なのに押している値は RAM だけ
 *     (置いている間に 127・63・31 のような変な値を読んだものと、軽く押している間の止まりで、止まりは T に残る。手順 495)
 *   H ★ 2026-12-28 (手順 581) 止まる直前の 2 回の読み取りの受け渡し。T のすぐあとに入れる。t = 止まりの始まり (T と同じ)、
 *     v0〜v3 = 最後の読み取りの、割り込みから読み始めまで・3 バイト・3 バイトの終わりから閉じる 1 バイトまで・閉じる 1 バイト (us)、
 *     v4〜v7 = その 1 つ前の読み取りの同じもの (無ければ全部 0xFFFF)。b = 下 4 ビットが最後・上 4 ビットが 1 つ前の
 *     SPLIT54TP_HS_* (include/split54tp/tplog.h)。本体に残すのは、T を残し、長さが HS_KEEP_MS 以上で、直前の値が 31・63・127 でないものだけ。
 *     ふだんの読み取りの数と時間の分け方は、読み出しの #HS・#HW・#HR・#HG・#HC に出す (本体にも保存する。hs_stat)
 *   Y ★ 2026-12-28 (手順 581) 止まりの途中で、早めに 1 回読んで起こした (CONFIG_SPLIT54TP_LPPS_EARLY_REREAD_MS)。
 *     b = 止まる直前の値、v0 = MOTION、v1 = 3 バイトの結果、v2・v3 = 値、v4 = ドライバが最後に読んでから、
 *     v5 = かかった時間 (ms)、v7 = 閉じる 1 バイトの結果。本体にも残す
 *   O ★ 2026-12-30 (手順 597) OLED の初期設定をやり直した (src/display/oled_init.c)。1 回でできた起動では残さない。
 *     b = 1 なら起動のあとに裏でやり直した、v0 = 試した回数、v1 = 最初に試してから (ms)、v2 = 結果 (0 = できた、ほかはエラー番号)。
 *     本体にも残す。この起動の最後の結果は、読み出しの #OI にいつも出す
 *   Q ★ 2026-12-31 (手順 609) 止まった場所の見張り (src/stuck_watch.c。右だけ)。キーの処理・PC への送信・TP の読み取りなどの列が
 *     5 秒進まなかった / 動き出した / PC への送信が失敗し続けた / TP 復旧を押したときの様子。中身は stuck_watch.c の頭。
 *     本体にも残し、すぐ保存する (電源を切っても残る)。今の様子は、読み出しの #QW・#QN・#QA に出す
 *   P ★ 2026-12-31 (手順 609) 2 秒ごとの読み取り (3 バイト) が KA_RUN_KEEP 回 (約 30 秒) 続けて失敗した (b = 0) /
 *     そのあと読めた (b = 1)。v0 = 続けて失敗した回数、v1 = 3 バイトの結果、v2 = MOTION、v3 = 閉じる 1 バイトの結果、
 *     v4 = ドライバが最後に読んでから、v5 = この起動の 2 秒ごとの読み取りの回数。本体にも残し、すぐ保存する。
 *     この起動の最長と今の回数は、読み出しの #KR に出す。深い眠りの Z にも残す
 *     (Z の v7 = 1 なら、v1 = 最長、v2 = 2 秒ごとの読み取りの回数、v3 = そのうち 3 バイトの失敗)
 *
 * ★ 2026-12-31 (手順 615) 大事な記録 (Q・P・B・Z・C・W・F・O) は、本体に残す場所を分けた (imp、IMP_N 件)。
 *   ドリフトの間は止まりの記録 (T など) が続き、KEEP_N 件が約 1.5 分で一巡して、Q・P まで押し出された (手順 612・614)。
 *   読み出しでは、どちらも N の行で出す (形は前と同じ)。前の版が KEEP_N の方に残した分も、そのまま読める
 *
 * ★ 2026-12-13 (手順 449) 右 (セントラル) にも入れた。見出しの side= は R。右は ZMK Studio の USB シリアルもあるが、
 *   記録は zephyr,console の口 (ボードの CDC ACM) を使う
 *
 * しまう所:
 *   ・本体のメモリ (RAM) に直近 256 件。電源が入っている間だけ (眠り・電源を切ると消える)。
 *   ・残すもの (下の「残す」) は、本体の設定の領域 (フラッシュ。ZMK の設定と同じ NVS) にも 160 件まで入れ、
 *     変わったときだけ CONFIG_SPLIT54TP_TPLOG_SAVE_MIN 分ごと・TP 復旧を押したとき・深い眠りの直前に保存する。
 *     電源スイッチで切ると、最後の保存のあとの分は消える。
 *   残す: 最初の値が CONFIG_SPLIT54TP_TPLOG_BIG 以上 / 知らせ始めるまで 100ms 以上 /
 *         動きの途中で読み取りが 100ms 以上空いた / 読み取りの失敗 / T・L・F・C・W・B・Z・A / 上限まで待って書いた D。
 *         ★ 2026-12-15 (手順 488)「直前に引く量以下の読み取りが 300ms 以上続いた」を外した (ふつうの動き始めで 160 件がすぐ埋まった)。
 *         ★ 2026-12-16 (手順 497) 本体の 160 件が約 1 時間 15 分で一回りし、昼の止まりが夜までに上書きされた (手順 495)。
 *         1 日分残るように、本体に残すものを次にしぼった (RAM には今までどおり全部入る):
 *           ・S・E は、知らせ始めるまで 100ms 以上か、動きの途中の読み取りの失敗があったものだけ
 *             (最初の値が CONFIG_SPLIT54TP_TPLOG_BIG 以上・読み取りが 100ms 以上空いた・T があった、では残さない。
 *             空いたものは T に、最初の値の大きいものは読み出しの ★ に出る)
 *           ・T は全部。ただし、前の止まりの終わりから STALL_CHAIN_MS 以内に始まり、2 秒ごとの読み取りの直後に終わり ('h')、
 *             その間にこの側のキーを押していないもの (軽く押し続けている間の繰り返し) は残さず、数だけ見出し (ts=) に出す
 *           ・L は動きの途中のものだけ。A は MOTION が Low だったものだけ。D は残さない
 *             (★ 2026-12-18 手順 536: 左は、5 秒以上待たせた D だけ残す)
 *         今夜の記録 (手順 495) に当てはめると、1 時間に約 17 件 = 160 件で約 9 時間。
 *         TP 復旧を押すと、その前の RAM の記録 (CONFIG_SPLIT54TP_TPLOG_FIX_CONTEXT 件) も残す (止まったあとに押すと、前後が残る)。
 *   ほかに、動き始めの最初の値と、知らせ始めるまでの時間の分け方ごとの数 (全部の動き始め) も保存する。
 *
 * 読み出し: USB のシリアル (ボードの CDC ACM = zephyr,console。左を USB につなぐと /dev/cu.usbmodem… が出る) に
 *   「tplog」と 1 行送ると、全部を文字で返す (#TPLOG で始まり #END で終わる)。「tplog clear」で保存した分を消す。
 *   USB がつながっている間だけ 0.1 秒ごとに受け取りを見る (電池のときは見ない)。
 */

#include <errno.h>
#include <stdlib.h>
#include <string.h>

#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/uart.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/settings/settings.h>
#include <zephyr/sys/atomic.h>
#include <zephyr/sys/printk.h>
#include <zephyr/sys/util.h>

#include <nrfx.h>

#include <zmk/activity.h>
#include <zmk/event_manager.h>
#include <zmk/events/activity_state_changed.h>
#include <zmk/events/position_state_changed.h>
#include <zmk/events/usb_conn_state_changed.h>
#include <zmk/usb.h>

#include <split54tp/lpps_raw.h> /* ★ 2026-12-18 (手順 536) split54tp_lpps_since_active_ms */
#include <split54tp/lpps_rescue.h>
#include <split54tp/stuck_watch.h> /* ★ 2026-12-31 (手順 609) */
#include <split54tp/tplog.h>

LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);

#define TPLOG_UART_NODE DT_CHOSEN(zephyr_console)
BUILD_ASSERT(DT_NODE_HAS_COMPAT(TPLOG_UART_NODE, zephyr_cdc_acm_uart),
             "TP log: zephyr,console must be the board's USB CDC ACM serial");

#define TPLOG_VER 1
#define RAM_N 256
#define KEEP_N 160
#define BLOCK_RECS 16
#define KEEP_BLOCKS (KEEP_N / BLOCK_RECS)
#define IMP_VER 1
#define IMP_N 64           /* ★ 2026-12-31 (手順 615) 大事な記録の置き場 */
#define IMP_BLOCKS (IMP_N / BLOCK_RECS)
#define SPLIT_MS 1000      /* 動いている途中でも、これより長く読み取りがなく、次が押している値なら別の動きにする */
#define SLOW_READ_MS 20    /* 読み取り (3 バイト) にこれ以上かかったら L */
#define NOTE_DELAY_MS 100  /* 知らせ始めるまでがこれ以上なら残す */
#define NOTE_GAP_MS 100    /* 動きの途中で読み取りがこれ以上空いたら★ (読み出し側)。★ 2026-12-16 (手順 497) 残す理由には使わない (T に出る) */
#define DISP_HIST 8        /* ★ 2026-12-16 (手順 497) 止まりの始まりの前の OLED への書き込みを探すため、直近の書き込みの時刻をこの回数まで覚える */
#define STALL_CHAIN_MS 100 /* ★ 2026-12-16 (手順 497) 前の止まりの終わりから、これ以内に始まった止まりは「続き」 */
#define NOTE_PRE_MS 300    /* 直前に引く量以下の読み取りがこれ以上続いた。★ 2026-12-15 (手順 488) 残す理由には使わない (下の begin_locked) */
#define PRE_LINK_MS 500    /* 引く量以下の読み取りが、この間より近ければ「続いている」とみなす */
#define KEYS_PER_SESSION 8
#define HS_KEEP_MS 1000    /* ★ 2026-12-28 (手順 581) 止まりがこれ以上なら、直前の受け渡し (H) を本体にも残す */
#define HS_VER 1
#define KA_RUN_KEEP 15     /* ★ 2026-12-31 (手順 609) 2 秒ごとの読み取りがこの回数続けて失敗したら P を残す (約 30 秒) */
#define NONE16 0xFFFF      /* 「ない」または 65.535 秒以上 */
/* ★ 2026-12-13 (手順 449) 2 秒ごとの読み取りの間隔 (見出しの kams=)。読み直しの部品 (SPLIT54TP_LPPS_RESCUE) が無いときは 0 */
#if defined(CONFIG_SPLIT54TP_LPPS_KEEPALIVE_MS)
#define TPLOG_KA_MS CONFIG_SPLIT54TP_LPPS_KEEPALIVE_MS
#else
#define TPLOG_KA_MS 0
#endif

/* ★ 2026-12-28 (手順 581) 早めに起こすまでの時間 (見出しの early_ms=)。0 = しない */
#if defined(CONFIG_SPLIT54TP_LPPS_EARLY_REREAD_MS)
#define TPLOG_EARLY_MS CONFIG_SPLIT54TP_LPPS_EARLY_REREAD_MS
#else
#define TPLOG_EARLY_MS 0
#endif

BUILD_ASSERT(KEEP_N % BLOCK_RECS == 0, "KEEP_N must be a multiple of BLOCK_RECS");
BUILD_ASSERT(KEEP_BLOCKS <= 32, "dirty_blocks is 32 bits");
BUILD_ASSERT(IMP_N % BLOCK_RECS == 0, "IMP_N must be a multiple of BLOCK_RECS");
BUILD_ASSERT(IMP_BLOCKS <= 32, "imp_dirty is 32 bits");

struct tplog_rec {
    uint32_t t;    /* 起動からの ms */
    uint16_t boot; /* 起動の番号 (保存する。起動のたびに 1 増える) */
    uint8_t type;  /* 'S' 'E' … (本体に残すときに前後の記録として写したものは 0x80 を足す) */
    uint8_t b;
    uint16_t v[8];
};
BUILD_ASSERT(sizeof(struct tplog_rec) == 24, "record size");

#define BLOCK_BYTES (BLOCK_RECS * sizeof(struct tplog_rec))

struct tplog_meta {
    uint16_t ver;
    uint16_t boot;
    uint16_t head;  /* 次に入れる位置 */
    uint16_t count; /* 入っている数 */
    uint32_t total; /* 今までに入れた数 */
    uint32_t sessions;
    uint32_t hist_first[16];
    uint32_t hist_delay[8];
};

/* ★ 2026-12-31 (手順 615) 大事な記録の置き場の位置と数 */
struct tplog_imp_meta {
    uint16_t ver;
    uint16_t head;
    uint16_t count;
    uint16_t rsv;
};

/* ★ 2026-12-28 (手順 581) ふだんの読み取りの受け渡しの数 (左右それぞれ、本体に保存する。meta と一緒に書く) */
struct tplog_hs_stat {
    uint16_t ver;
    uint16_t rsv;
    uint32_t n;        /* 読んだ回数 */
    uint32_t mid_high; /* 閉じる 1 バイトの直前に MOTION がもう High だった */
    uint32_t after_low;
    uint32_t close_fail;
    uint32_t read_fail;
    uint32_t early_n; /* 早めに読んで起こした回数 */
    uint32_t early_fail;
    uint32_t t[4][8]; /* 割り込みから読み始めまで / 3 バイト / 間 / 閉じる 1 バイト (hs_edges の分け方ごとの数) */
};

static const uint16_t hs_edges[8] = {0, 100, 200, 300, 500, 1000, 3000, 10000}; /* us */
static const uint8_t first_edges[16] = {0, 7, 8, 9, 10, 11, 12, 14, 16, 20, 24, 32, 40, 48, 64, 96};
static const uint16_t delay_edges[8] = {0, 10, 20, 30, 50, 100, 200, 500};

static struct k_spinlock lock;

static struct tplog_rec ram[RAM_N];
static uint8_t ram_kept[RAM_N]; /* 1 = 本体に残す方にも入れた */
static uint32_t ram_total;      /* 今までに入れた数 (位置 = ram_total % RAM_N) */

static struct tplog_rec keep[KEEP_N];
static struct tplog_meta meta;
static uint32_t dirty_blocks;
static bool meta_dirty;
/* ★ 2026-12-31 (手順 615) 大事な記録。どれも lock の中 */
static struct tplog_rec imp[IMP_N];
static struct tplog_imp_meta imp_meta;
static uint32_t imp_dirty;
static bool imp_meta_dirty;
static bool loaded;
static uint16_t cur_boot;

/* 今の動き (ドライバの列だけが進める。キーの受け口は keys を数えるだけ。どちらも lock の中) */
static struct {
    bool on;
    bool start_out;  /* S を出した */
    bool keep;       /* この動きを残す */
    bool start_kept; /* S を残す方に入れた */
    uint32_t start_idx;
    uint32_t t_first;
    uint32_t t_last_active;
    uint32_t t_last_read;
    uint32_t t_last_report;
    bool reported_any;
    uint16_t reports;
    uint16_t active_reads;
    uint16_t max_gap;
    uint16_t fails;
    uint8_t max_mag;
    uint8_t keys;
    uint8_t base10;
    uint8_t holds; /* ★ 2026-12-27 (手順 568) 引く量以下に落ちても動きを続けた読み取りの数 */
    struct tplog_rec start;
} s;

static bool prev_end_known;
static uint32_t t_prev_end;
static bool pre_on;
static uint32_t pre_first;
static uint32_t pre_last;
static uint16_t pre_n;
static uint8_t pre_max10;
static bool key_known;
static uint32_t last_key_ms;
static uint8_t last_key_pos;
static bool disp_known;
static uint32_t last_disp_ms;
static bool read_known;
static uint32_t last_read_ms;
/* ★ 2026-12-13 (手順 449) ドライバが最後に読んだときの基準 (65536 倍)。2 秒ごとの読み取りの値から引く (まだなら 0) */
static bool base_known;
static int32_t last_bx;
static int32_t last_by;
/* ★ 2026-12-13 (手順 449) 2 秒ごとの読み取りの数 (この起動の分。保存しない): 全部 / MOTION が Low / High /
 * 3 バイトの失敗 / 閉じる 1 バイトの失敗 / High なのに押している値 */
static uint32_t ka_n;
static uint32_t ka_low;
static uint32_t ka_high;
static uint32_t ka_f3;
static uint32_t ka_f1;
static uint32_t ka_push;
/* ★ 2026-12-31 (手順 605・609) 3 バイトの読み取りが続けて失敗した回数: 今 / この起動の最長 (保存しない。見出しの #KR と Z に出す) */
static uint32_t ka_run;
static uint32_t ka_run_max;
/* ★ 2026-12-16 (手順 497) 止まりの記録 (T) に足すものと、本体に残さないものの数 (この起動の分。保存しない。見出しの od=・ts=) */
static uint32_t disp_hist[DISP_HIST]; /* OLED に書いた時刻 (輪。disp_hist_head が次に入れる所) */
static uint8_t disp_hist_n;
static uint8_t disp_hist_head;
static bool ka_known;
static uint32_t last_ka_ms;         /* 最後の 2 秒ごとの読み取り */
static bool stall_end_known;
static uint32_t last_stall_end_ms;  /* 前の止まりの終わり */
static uint32_t oled_hold_n;        /* OLED を待たせて書いた回数 */
static uint32_t oled_forced_n;      /* そのうち待ちきれず書いた回数 */
static uint32_t stall_skip_n;       /* 本体に残さなかった止まり (軽く押し続けている間の繰り返し) */
/* ★ 2026-12-28 (手順 581) 直近の 2 回の受け渡し ([0] = 最後、[1] = その前) と、止まりに気づいたときに取っておいた分 */
static struct tplog_hs_stat hs_stat;
static struct split54tp_tplog_hs hs_cur[2];
static uint8_t hs_cur_n;
static struct split54tp_tplog_hs hs_frz[2];
static uint8_t hs_frz_n;

/* ★ 2026-12-30 (手順 597) OLED の初期設定の、この起動の最後の結果。pend = 設定の読み込みの前だったので、まだ記録に入れていない */
static struct {
    uint32_t t;
    uint32_t tries;
    uint32_t ms;
    int err;
    bool late;
    bool pend;
} oi;

static K_SEM_DEFINE(wake, 0, 1);
static atomic_t save_req;
static K_MUTEX_DEFINE(save_mutex);

static inline uint16_t cap16(uint32_t v) { return v > 0xFFFE ? NONE16 : (uint16_t)v; }

static inline uint16_t since16(bool known, uint32_t then, uint32_t now) {
    return known ? cap16(now - then) : NONE16;
}

static uint8_t base_mag10(int32_t bx, int32_t by) {
    const int64_t ax = (bx < 0) ? -(int64_t)bx : (int64_t)bx;
    const int64_t ay = (by < 0) ? -(int64_t)by : (int64_t)by;
    const int64_t m = MAX(ax, ay);

    return (uint8_t)MIN(m * 10 / 65536, 255);
}

/* ★ 2026-12-13 (手順 449) 整数の平方根 (切り捨て)。ドライバ (src/pointing/lpps.c の lpps_isqrt) と同じ答え */
static uint32_t tplog_isqrt(uint64_t v) {
    uint64_t r = 0;
    uint64_t bit = (uint64_t)1 << 62;

    while (bit > v) {
        bit >>= 2;
    }
    while (bit != 0) {
        if (v >= r + bit) {
            v -= r + bit;
            r = (r >> 1) + bit;
        } else {
            r >>= 1;
        }
        bit >>= 2;
    }
    return (uint32_t)r;
}

static void request_save(void) {
    atomic_set(&save_req, 1);
    k_sem_give(&wake);
}

/* ---------------------------------------------------------------- 入れる (どれも lock の中で呼ぶ) */

static void keep_locked(const struct tplog_rec *r) {
    keep[meta.head] = *r;
    dirty_blocks |= BIT(meta.head / BLOCK_RECS);
    meta.head = (meta.head + 1) % KEEP_N;
    if (meta.count < KEEP_N) {
        meta.count++;
    }
    meta.total++;
    meta_dirty = true;
}

/* ★ 2026-12-31 (手順 615) 止まりの記録 (T など) に押し出されない所に残す種類 */
static bool is_imp(uint8_t type) {
    switch (type) {
    case 'Q': /* 止まった場所 */
    case 'P': /* 2 秒ごとの読み取りが続けて失敗した */
    case 'B': /* 起動 */
    case 'Z': /* 深い眠り */
    case 'C': /* TP 校正 */
    case 'W':
    case 'F': /* TP 復旧 (前後の記録は KEEP_N の方) */
    case 'O': /* OLED の初期設定 */
        return true;
    default:
        return false;
    }
}

static void imp_locked(const struct tplog_rec *r) {
    imp[imp_meta.head] = *r;
    imp_dirty |= BIT(imp_meta.head / BLOCK_RECS);
    imp_meta.head = (imp_meta.head + 1) % IMP_N;
    if (imp_meta.count < IMP_N) {
        imp_meta.count++;
    }
    imp_meta_dirty = true;
}

/* RAM に入れ、残すものは残す方にも入れる。入れた番号 (ram_total の値) を返す */
static uint32_t push_locked(struct tplog_rec *r, bool keepit) {
    const uint32_t n = ram_total;
    const uint32_t i = n % RAM_N;

    r->boot = cur_boot;
    ram[i] = *r;
    ram_kept[i] = 0;
    ram_total++;
    if (keepit && loaded) {
        if (is_imp(r->type)) { /* ★ 2026-12-31 (手順 615) */
            imp_locked(r);
        } else {
            keep_locked(r);
        }
        ram_kept[i] = 1;
    }
    return n;
}

/* 前に RAM に入れた記録 (番号 n) を、残す方にも入れる (まだ RAM にあって、入れていなければ) */
static void keep_old_locked(uint32_t n, const struct tplog_rec *copy) {
    if (!loaded) {
        return;
    }
    if (ram_total - n <= RAM_N) {
        const uint32_t i = n % RAM_N;

        if (ram_kept[i]) {
            return;
        }
        ram_kept[i] = 1;
    }
    keep_locked(copy);
}

static void pre_note_locked(uint32_t t, int32_t m8) {
    if (!pre_on || t - pre_last > PRE_LINK_MS) {
        pre_on = true;
        pre_first = t;
        pre_n = 0;
        pre_max10 = 0;
    }
    pre_last = t;
    if (pre_n < 0xFFFF) {
        pre_n++;
    }
    pre_max10 = MAX(pre_max10, (uint8_t)MIN(MAX(m8, 0) * 10 / 256, 255));
}

static void start_out_locked(uint32_t t) {
    const uint32_t d = t - s.t_first;
    size_t k = 0;

    s.start.v[3] = cap16(d);
    if (d >= NOTE_DELAY_MS) {
        s.keep = true;
    }
    for (size_t i = 0; i < ARRAY_SIZE(delay_edges); i++) {
        if (d >= delay_edges[i]) {
            k = i;
        }
    }
    meta.hist_delay[k]++;
    meta_dirty = true;
    s.start_out = true;
    s.start_idx = push_locked(&s.start, s.keep);
    s.start_kept = s.keep && loaded;
}

static void end_locked(char kind) {
    if (!s.on) {
        return;
    }
    if (!s.start_out) {
        /* 一度も知らせなかった (引く量を超えたのが CONFIG_SPLIT54TP_LPPS_START_READS 回続かなかった) */
        s.start.v[3] = NONE16;
        s.start_out = true;
        s.start_idx = push_locked(&s.start, s.keep);
        s.start_kept = s.keep && loaded;
    }

    struct tplog_rec e = {0};

    e.t = s.t_last_active;
    e.type = 'E';
    e.b = (uint8_t)kind;
    e.v[0] = cap16(s.t_last_active - s.t_first);
    e.v[1] = s.reports;
    e.v[2] = s.active_reads;
    e.v[3] = s.max_mag;
    e.v[4] = s.max_gap;
    e.v[5] = s.keys;
    e.v[6] = s.fails;
    e.v[7] = (uint16_t)(((uint16_t)s.holds << 8) | s.base10); /* ★ 2026-12-27 (手順 568) 上 8 ビット */

    /* ★ 2026-12-16 (手順 497) 「読み取りが NOTE_GAP_MS 以上空いた」だけでは残さない (空いたのは T に残る) */
    const bool keepit = s.keep || s.fails > 0;

    if (keepit && !s.start_kept) {
        keep_old_locked(s.start_idx, &s.start);
        s.start_kept = true;
    }
    push_locked(&e, keepit);
    t_prev_end = s.t_last_active;
    prev_end_known = true;
    s.on = false;
}

static void begin_locked(uint32_t t, char src, uint8_t mag, uint8_t raw, uint8_t base10,
                         bool reported) {
    memset(&s, 0, sizeof(s));
    s.on = true;
    s.t_first = t;
    s.t_last_active = t;
    s.t_last_read = t;
    s.active_reads = 1;
    s.max_mag = mag;
    s.base10 = base10;

    struct tplog_rec *r = &s.start;
    const bool pre = pre_on && t - pre_last <= PRE_LINK_MS;

    r->t = t;
    r->type = 'S';
    r->b = key_known ? last_key_pos : 0xFF;
    r->v[0] = since16(prev_end_known, t_prev_end, t);
    r->v[1] = (uint16_t)(((uint16_t)raw << 8) | mag);
    r->v[2] = since16(key_known, last_key_ms, t);
    r->v[3] = NONE16; /* 知らせ始めるまで (start_out_locked で入れる) */
    r->v[4] = pre ? cap16(t - pre_first) : 0;
    r->v[5] = pre ? (uint16_t)((MIN(pre_n, 255) << 8) | pre_max10) : 0;
    r->v[6] = since16(disp_known, last_disp_ms, t);
    r->v[7] = (uint16_t)(((uint16_t)(uint8_t)src << 8) | base10);
    pre_on = false;
    /* ★ 2026-12-15 (手順 488) 「直前に引く量以下の読み取りが NOTE_PRE_MS 以上続いた」だけでは残さない。
     *   ふつうの動き始めのほとんどがこれに当たり、本体に残す 160 件が 7.5 分で埋まって、止まった所が上書きされた (手順 486)。
     *   RAM には今までどおり入る。値 (v[4]・v[5]) も今までどおり記録する
     * ★ 2026-12-16 (手順 497) 「最初の値が CONFIG_SPLIT54TP_TPLOG_BIG 以上」でも残さない。手順 495 では 2 秒ごとの読み取りの変な値
     *   (31・63) が多かった。読み出しの ★ (最初の値が大きい) には今までどおり出る。残すのは知らせ始めの遅れと読み取りの失敗だけ */
    s.keep = false;

    size_t k = 0;

    for (size_t i = 0; i < ARRAY_SIZE(first_edges); i++) {
        if (mag >= first_edges[i]) {
            k = i;
        }
    }
    meta.hist_first[k]++;
    meta.sessions++;
    meta_dirty = true;

    if (reported) {
        s.reports = 1;
        s.reported_any = true;
        s.t_last_report = t;
        start_out_locked(t);
    }
}

/* ---------------------------------------------------------------- ドライバから (LPPS 専用の列) */

static void slow_locked(uint32_t t, uint32_t io_ms, char src, int ret) {
    struct tplog_rec r = {0};

    r.t = t;
    r.type = 'L';
    r.b = (uint8_t)src;
    r.v[0] = cap16(io_ms);
    r.v[1] = (uint16_t)(int16_t)ret;
    r.v[2] = s.on ? 1 : 0;
    push_locked(&r, s.on); /* ★ 2026-12-16 (手順 497) 本体に残すのは動きの途中のものだけ */
}

void split54tp_tplog_read_ok(uint32_t t, uint32_t io_ms, char src, int8_t x, int8_t y, int32_t m8,
                             bool reported, int32_t bx, int32_t by) {
    const bool active = m8 > CONFIG_SPLIT54TP_LPPS_DEAD_ZONE * 256;
    const uint8_t mag = (uint8_t)MIN(MAX(m8, 0) / 256, 255);
    const uint8_t raw = (uint8_t)MIN(MAX(abs((int)x), abs((int)y)), 255);
    const uint8_t base10 = base_mag10(bx, by);
    k_spinlock_key_t key = k_spin_lock(&lock);

    if (io_ms >= SLOW_READ_MS) {
        slow_locked(t, io_ms, src, 0);
    }
    if (s.on && active && t - s.t_last_active > SPLIT_MS) {
        end_locked('t'); /* 押していた値のあと、長く読み取りがなかった。次の押している値から別の動き */
    }
    if (s.on) {
        const uint32_t gap = t - s.t_last_read;

        if (gap > s.max_gap) {
            s.max_gap = cap16(gap);
        }
        s.t_last_read = t;
        s.base10 = base10;
        if (active) {
            if (s.active_reads < 0xFFFF) {
                s.active_reads++;
            }
            s.t_last_active = t;
            s.max_mag = MAX(s.max_mag, mag);
            if (reported) {
                if (s.reports < 0xFFFF) {
                    s.reports++;
                }
                s.reported_any = true;
                s.t_last_report = t;
                if (!s.start_out) {
                    start_out_locked(t);
                }
            }
        } else if (reported) {
            /* ★ 2026-12-27 (手順 568) 引く量以下に落ちたが、ドライバが動きを続けて知らせた。まだ終わりにしない */
            s.t_last_active = t;
            s.t_last_report = t;
            if (s.reports < 0xFFFF) {
                s.reports++;
            }
            if (s.holds < UINT8_MAX) {
                s.holds++;
            }
        } else {
            end_locked('r');
            pre_note_locked(t, m8);
        }
    } else if (active) {
        begin_locked(t, src, mag, raw, base10, reported);
    } else {
        pre_note_locked(t, m8);
    }
    read_known = true;
    last_read_ms = t;
    base_known = true;
    last_bx = bx;
    last_by = by;
    k_spin_unlock(&lock, key);
}

void split54tp_tplog_read_fail(uint32_t t, uint32_t io_ms, char src, int ret) {
    k_spinlock_key_t key = k_spin_lock(&lock);

    slow_locked(t, io_ms, src, ret);
    if (s.on) {
        if (s.fails < 0xFFFF) {
            s.fails++;
        }
        s.keep = true;
    }
    k_spin_unlock(&lock, key);
}

/* ★ 2026-12-28 (手順 581) 読み取り 1 回の受け渡し */
static void hs_count_locked(uint32_t *bins, uint16_t us) {
    size_t k = 0;

    if (us == NONE16) {
        return; /* なし (割り込みで始まっていない読み取りの wait_us) */
    }
    for (size_t i = 0; i < ARRAY_SIZE(hs_edges); i++) {
        if (us >= hs_edges[i]) {
            k = i;
        }
    }
    bins[k]++;
}

void split54tp_tplog_hs(const struct split54tp_tplog_hs *hs) {
    k_spinlock_key_t key = k_spin_lock(&lock);

    hs_cur[1] = hs_cur[0];
    hs_cur[0] = *hs;
    if (hs_cur_n < ARRAY_SIZE(hs_cur)) {
        hs_cur_n++;
    }
    hs_stat.n++;
    hs_stat.mid_high += (hs->flags & SPLIT54TP_HS_MID_HIGH) ? 1 : 0;
    hs_stat.after_low += (hs->flags & SPLIT54TP_HS_AFTER_LOW) ? 1 : 0;
    hs_stat.close_fail += (hs->flags & SPLIT54TP_HS_CLOSE_FAIL) ? 1 : 0;
    hs_stat.read_fail += (hs->flags & SPLIT54TP_HS_READ_FAIL) ? 1 : 0;
    hs_count_locked(hs_stat.t[0], hs->wait_us);
    hs_count_locked(hs_stat.t[1], hs->read_us);
    hs_count_locked(hs_stat.t[2], hs->gap_us);
    hs_count_locked(hs_stat.t[3], hs->close_us);
    k_spin_unlock(&lock, key);
}

/* 止まりに気づいた (まだ次の読み取りは来ていない)。直前の 2 回を取っておき、止まりが終わったときに T と一緒に入れる */
void split54tp_tplog_stall_begin(void) {
    k_spinlock_key_t key = k_spin_lock(&lock);

    hs_frz[0] = hs_cur[0];
    hs_frz[1] = hs_cur[1];
    hs_frz_n = hs_cur_n;
    k_spin_unlock(&lock, key);
}

static void hs_push_locked(uint32_t start, bool keepit) {
    struct tplog_rec h = {0};

    if (hs_frz_n == 0) {
        return;
    }
    h.t = start;
    h.type = 'H';
    for (size_t i = 0; i < ARRAY_SIZE(hs_frz); i++) {
        const bool have = i < hs_frz_n;

        h.b |= have ? (uint8_t)((hs_frz[i].flags & 0x0F) << (4 * i)) : 0;
        h.v[4 * i + 0] = have ? hs_frz[i].wait_us : NONE16;
        h.v[4 * i + 1] = have ? hs_frz[i].read_us : NONE16;
        h.v[4 * i + 2] = have ? hs_frz[i].gap_us : NONE16;
        h.v[4 * i + 3] = have ? hs_frz[i].close_us : NONE16;
    }
    hs_frz_n = 0;
    push_locked(&h, keepit);
}

/* SPLIT54TP_TPLOG_STALL_CORE_BEGIN (手順 497。Mac の確かめで、ここから END までを取り出してコンパイルする) */
/* ★ 2026-12-16 (手順 497) start 以前で一番新しい OLED への書き込みから start までの ms。
 *   直近 DISP_HIST 回の中に無い (書いていない・全部 start より後) か、65 秒以上なら NONE16 */
static uint16_t disp_before_locked(uint32_t start) {
    uint32_t best = UINT32_MAX;

    for (uint8_t i = 0; i < disp_hist_n; i++) {
        const int32_t d = (int32_t)(start - disp_hist[i]);

        if (d >= 0 && (uint32_t)d < best) {
            best = (uint32_t)d;
        }
    }
    return best == UINT32_MAX ? NONE16 : cap16(best);
}

void split54tp_tplog_stall(uint32_t dur_ms, char kind, uint8_t p) {
    const uint32_t now = k_uptime_get_32();
    const uint32_t start = now - dur_ms;
    struct tplog_rec r = {0};

    r.t = start; /* 止まりの始まり */
    r.type = 'T';
    r.b = (uint8_t)kind;
    r.v[0] = cap16(dur_ms);
    r.v[1] = cap16(dur_ms / 1000);
    r.v[2] = p;

    k_spinlock_key_t key = k_spin_lock(&lock);

    /* ★ 2026-12-16 (手順 497) 終わったときの一番新しいキー・OLED への書き込み・2 秒ごとの読み取りとの近さ (上の T の説明) */
    uint16_t key_ago = NONE16;

    if (key_known) {
        const int32_t d = (int32_t)(now - last_key_ms);

        key_ago = d <= 0 ? 0 : cap16((uint32_t)d); /* 押した時刻が今より後 (同時に届いた) なら 0 */
    }
    r.v[3] = (uint16_t)(0x8000 | (key_known ? last_key_pos : 0xFF));
    r.v[4] = key_ago;
    r.v[5] = since16(disp_known, last_disp_ms, now);
    r.v[6] = disp_before_locked(start);
    r.v[7] = since16(ka_known, last_ka_ms, now);

    /* ★ 2026-12-16 (手順 497) 軽く押し続けている間の繰り返し (前の止まりの終わりのすぐあとに始まり、2 秒ごとの読み取りの直後に終わり、
     *   その間にキーを押していない) は本体に残さない。手順 495 では 4 秒ずつの止まりが続き、本体の記録を埋めていた。
     *   止まりの数 (lpps_rescue.c の S・K) は今までどおり数える。前は動きの途中なら、その動きの S・E も残していた (s.keep) が、やめた */
    const bool chained = stall_end_known && (int32_t)(start - last_stall_end_ms) >= 0 &&
                         start - last_stall_end_ms <= STALL_CHAIN_MS;
    const bool key_during = key_ago != NONE16 && key_ago <= dur_ms;
    const bool keepit = !(chained && kind == 'h' && !key_during);

    stall_end_known = true;
    last_stall_end_ms = now;
    if (!keepit) {
        stall_skip_n++;
    }
    push_locked(&r, keepit);
    /* ★ 2026-12-28 (手順 581) 止まる直前の受け渡し。直前の値が 31・63・127 (置いている間に出る変な値) のものは RAM だけ */
    hs_push_locked(start, keepit && dur_ms >= HS_KEEP_MS && p != 31 && p != 63 && p != 127);
    k_spin_unlock(&lock, key);
}

void split54tp_tplog_disp(void) {
    const uint32_t now = k_uptime_get_32();
    k_spinlock_key_t key = k_spin_lock(&lock);

    disp_known = true;
    last_disp_ms = now;
    disp_hist[disp_hist_head] = now; /* ★ 2026-12-16 (手順 497) */
    disp_hist_head = (uint8_t)((disp_hist_head + 1) % DISP_HIST);
    if (disp_hist_n < DISP_HIST) {
        disp_hist_n++;
    }
    k_spin_unlock(&lock, key);
}
/* SPLIT54TP_TPLOG_STALL_CORE_END */

void split54tp_tplog_fix(const struct split54tp_lpps_reread_result *rr) {
    const uint32_t now = k_uptime_get_32();
    struct tplog_rec r = {0};

    r.t = now;
    r.type = 'F';
    r.b = 1; /* ★ 2026-12-13 (手順 449) v7 = 閉じる 1 バイトの結果がある (前の F は b = 0) */
    r.v[0] = (uint16_t)(int16_t)rr->motion_before;
    r.v[1] = (uint16_t)rr->read_ret;
    r.v[2] = (uint16_t)(int16_t)rr->x;
    r.v[3] = (uint16_t)(int16_t)rr->y;
    r.v[7] = (uint16_t)rr->close_ret;

    k_spinlock_key_t key = k_spin_lock(&lock);

    r.v[4] = since16(read_known, last_read_ms, now);
    r.v[5] = s.on ? 1 : 0;
    r.v[6] = since16(key_known, last_key_ms, now);
    if (loaded) {
        /* 前後の記録: RAM の最後の CONFIG_SPLIT54TP_TPLOG_FIX_CONTEXT 件のうち、まだ残していないもの */
        const uint32_t n = MIN(MIN(ram_total, (uint32_t)RAM_N), (uint32_t)CONFIG_SPLIT54TP_TPLOG_FIX_CONTEXT);

        for (uint32_t j = ram_total - n; j < ram_total; j++) {
            const uint32_t i = j % RAM_N;

            if (!ram_kept[i]) {
                struct tplog_rec c = ram[i];

                c.type |= 0x80;
                keep_locked(&c);
                ram_kept[i] = 1;
            }
        }
    }
    push_locked(&r, true);
    k_spin_unlock(&lock, key);
    request_save();
}

/* ★ 2026-12-31 (手順 609) 2 秒ごとの読み取りが続けて失敗した / そのあと読めた。lock の中で呼ぶ */
static void ka_run_locked(const struct split54tp_lpps_reread_result *rr, uint32_t now, uint32_t run, bool ended) {
    struct tplog_rec r = {0};

    r.t = now;
    r.type = 'P';
    r.b = ended ? 1 : 0;
    r.v[0] = cap16(run);
    r.v[1] = (uint16_t)rr->read_ret;
    r.v[2] = (uint16_t)(int16_t)rr->motion_before;
    r.v[3] = (uint16_t)rr->close_ret;
    r.v[4] = since16(read_known, last_read_ms, now);
    r.v[5] = cap16(ka_n);
    push_locked(&r, true);
}

/* ★ 2026-12-13 (手順 449、試し C) 置いている間の 2 秒ごとの読み取り (LPPS 専用の列から呼ぶ) */
void split54tp_tplog_keepalive(const struct split54tp_lpps_reread_result *rr) {
    const uint32_t now = k_uptime_get_32();
    struct tplog_rec r = {0};
    uint32_t mag = 0;
    bool push = false;
    bool note = false;   /* RAM に入れる */
    bool keepit = false; /* 本体にも残す (★ 2026-12-16 手順 497 で、RAM に入れるのと分けた) */
    bool save = false;   /* ★ 2026-12-31 (手順 609) すぐ保存する */
    k_spinlock_key_t key = k_spin_lock(&lock);

    ka_n++;
    ka_known = true; /* ★ 2026-12-16 (手順 497) 止まりの記録 (T) の v7 */
    last_ka_ms = now;
    if (rr->read_ret < 0) {
        ka_f3++;
        /* ★ 2026-12-31 (手順 605・609) 続けて失敗した回数 */
        ka_run++;
        ka_run_max = MAX(ka_run_max, ka_run);
        if (ka_run == KA_RUN_KEEP) {
            ka_run_locked(rr, now, ka_run, false);
            save = true;
        }
    } else {
        if (ka_run >= KA_RUN_KEEP) {
            ka_run_locked(rr, now, ka_run, true);
            save = true;
        }
        ka_run = 0;
    }
    if (rr->close_ret < 0) {
        ka_f1++;
    }
    if (rr->read_ret == 0) {
        /* ドライバの lpps_filter と同じ計算 (基準は 65536 倍、力の大きさは 256 倍) */
        const int32_t bx = base_known ? last_bx : 0;
        const int32_t by = base_known ? last_by : 0;
        const int32_t qx = ((int32_t)rr->x * 65536 - bx) / 256;
        const int32_t qy = ((int32_t)rr->y * 65536 - by) / 256;
        const uint32_t m8 = tplog_isqrt((uint64_t)((int64_t)qx * qx + (int64_t)qy * qy));

        mag = m8 / 256;
        push = m8 > (uint32_t)(CONFIG_SPLIT54TP_LPPS_DEAD_ZONE * 256);
    }
    if (rr->motion_before == 0) {
        ka_low++;
        note = true;
        keepit = true; /* Low なのにドライバが読んでいなかった */
    } else if (rr->motion_before == 1) {
        ka_high++;
        if (push) {
            ka_push++;
            note = true; /* 合図が出ていないのに押している = 止まり。★ 2026-12-16 (手順 497) RAM だけ (止まりは T に残る) */
        }
    }
    if (note) {
        r.t = now;
        r.type = 'A';
        r.b = (uint8_t)MIN(mag, 255U);
        r.v[0] = (uint16_t)(int16_t)rr->motion_before;
        r.v[1] = (uint16_t)rr->read_ret;
        r.v[2] = (uint16_t)(int16_t)rr->x;
        r.v[3] = (uint16_t)(int16_t)rr->y;
        r.v[4] = since16(read_known, last_read_ms, now);
        r.v[5] = s.on ? 1 : 0;
        r.v[6] = since16(key_known, last_key_ms, now);
        r.v[7] = (uint16_t)rr->close_ret;
        push_locked(&r, keepit);
    }
    k_spin_unlock(&lock, key);
    if (save) {
        request_save();
    }
}

/* ★ 2026-12-28 (手順 581) 動かしている途中の止まりで、早めに 1 回読んだ (src/pointing/lpps_rescue.c。LPPS 専用の列) */
void split54tp_tplog_early(const struct split54tp_lpps_reread_result *rr, uint8_t p, uint32_t io_ms) {
    const uint32_t now = k_uptime_get_32();
    struct tplog_rec r = {0};

    r.t = now;
    r.type = 'Y';
    r.b = p;
    r.v[0] = (uint16_t)(int16_t)rr->motion_before;
    r.v[1] = (uint16_t)rr->read_ret;
    r.v[2] = (uint16_t)(int16_t)rr->x;
    r.v[3] = (uint16_t)(int16_t)rr->y;
    r.v[5] = cap16(io_ms);
    r.v[7] = (uint16_t)rr->close_ret;

    k_spinlock_key_t key = k_spin_lock(&lock);

    r.v[4] = since16(read_known, last_read_ms, now);
    hs_stat.early_n++;
    if (rr->read_ret < 0) {
        hs_stat.early_fail++;
    }
    push_locked(&r, true);
    k_spin_unlock(&lock, key);
}

/* ★ 2026-12-18 (keyboard-project/docs/rev7-修正計画.md 手順 536) D の v4〜v6。
 *   v4 = 待った秒 (v0 は 65.5 秒で頭打ちになるので)、
 *   v5 = ドライバがこの側の LPPS で最後に「押していた」(引く量を超えた) 値を読んでから (v0 より長ければ、待っている間は
 *        弱い値しか読んでいない = さわっていないのに合図が続いた、の手がかり)、v6 = 1 (v4・v5 がある。前の版の D は 0)。
 *   表示の列から呼ぶ。I2C は使わない */
#if CONFIG_SPLIT54TP_TPLOG_OLED_HOLD_KEEP_MS > 0
#define OLED_KEEP(waited_ms) ((waited_ms) >= (uint32_t)CONFIG_SPLIT54TP_TPLOG_OLED_HOLD_KEEP_MS)
#else
#define OLED_KEEP(waited_ms) false /* 0 = 残さない (右。「>= 0 は常に真」の警告を出さないよう分けた) */
#endif

static void oled_hold_more(struct tplog_rec *r, uint32_t waited_ms) {
    r->v[4] = cap16(waited_ms / 1000);
    r->v[5] = cap16(split54tp_lpps_since_active_ms()); /* まだ一度も無ければ UINT32_MAX → なし */
    r->v[6] = 1;
}

/* ★ 2026-12-15 (手順 488) OLED に書くのを待たせたあと、書いた (src/display/status_screen.c の表示の列から呼ぶ) */
void split54tp_tplog_oled_hold(uint32_t waited_ms, uint32_t since_read_ms, bool forced, char what) {
    struct tplog_rec r = {0};

    r.t = k_uptime_get_32();
    r.type = 'D';
    r.b = forced ? 1 : 0;
    r.v[0] = cap16(waited_ms);
    r.v[1] = cap16(since_read_ms);
    r.v[2] = (uint16_t)(uint8_t)what;
    oled_hold_more(&r, waited_ms);

    k_spinlock_key_t key = k_spin_lock(&lock);

    r.v[3] = s.on ? 1 : 0;
    /* ★ 2026-12-16 (手順 497) 本体には残さない (RAM だけ)。回数は見出しの od= に出す。
     *   止まりの直前に書いたかは、止まりの記録 (T) の v6 で分かる */
    oled_hold_n++;
    if (forced) {
        oled_forced_n++;
    }
    /* ★ 2026-12-18 (手順 536) 長く待たせたもの (CONFIG_SPLIT54TP_TPLOG_OLED_HOLD_KEEP_MS 以上) だけは本体にも残す */
    push_locked(&r, OLED_KEEP(waited_ms));
    k_spin_unlock(&lock, key);
}

/* ★ 2026-12-18 (手順 536) OLED を待たせている途中で、待ちが CONFIG_SPLIT54TP_TPLOG_OLED_HOLD_KEEP_MS を超えた (まだ書いていない)。
 *   D (b = 2) を本体にも残す。待ちが終わらないまま電源を切っても、待たせ始めた時刻 (t - v0) と、そのときの様子が分かる */
void split54tp_tplog_oled_hold_long(uint32_t waited_ms, uint32_t since_read_ms, char what) {
    struct tplog_rec r = {0};

    r.t = k_uptime_get_32();
    r.type = 'D';
    r.b = 2;
    r.v[0] = cap16(waited_ms);
    r.v[1] = cap16(since_read_ms);
    r.v[2] = (uint16_t)(uint8_t)what;
    oled_hold_more(&r, waited_ms);

    k_spinlock_key_t key = k_spin_lock(&lock);

    r.v[3] = s.on ? 1 : 0;
    /* ★ 2026-12-18 (手順 543) 本体には残さない (RAM だけ)。待ちが終わったときの D (b = 0) は、長ければ今までどおり本体にも残る。
     *   手順 541: 1 回の長い待ちで 2 件 (b = 2 と b = 0) 残り、本体の枠を使いすぎた */
    push_locked(&r, false);
    k_spin_unlock(&lock, key);
}

void split54tp_tplog_calib(bool written, int ret) {
    struct tplog_rec r = {0};

    r.t = k_uptime_get_32();
    r.type = written ? 'W' : 'C';
    r.v[0] = (uint16_t)(int16_t)ret;

    k_spinlock_key_t key = k_spin_lock(&lock);

    push_locked(&r, true);
    k_spin_unlock(&lock, key);
    request_save(); /* ★ 2026-12-31 (手順 614・615) 校正のあとすぐ電源を切っても残るように */
}

/* ★ 2026-12-30 (手順 597) OLED の初期設定の結果を O に残す。lock の中で呼ぶ */
static void oled_init_locked(void) {
    struct tplog_rec r = {0};

    r.t = oi.t;
    r.type = 'O';
    r.b = oi.late ? 1 : 0;
    r.v[0] = cap16(oi.tries);
    r.v[1] = cap16(oi.ms);
    r.v[2] = (uint16_t)oi.err;
    push_locked(&r, true);
    oi.pend = false;
}

void split54tp_tplog_oled_init(uint32_t tries, uint32_t ms, int err, bool late) {
    k_spinlock_key_t key = k_spin_lock(&lock);

    oi.t = k_uptime_get_32();
    oi.tries = tries;
    oi.ms = ms;
    oi.err = err;
    oi.late = late;
    if (tries > 1 || err != 0) {
        if (loaded) {
            oled_init_locked();
        } else {
            oi.pend = true; /* 起動のとき: 本体の設定を読んだあと (tplog_commit) に入れる */
        }
    }
    k_spin_unlock(&lock, key);
}

/* ---------------------------------------------------------------- 保存 (NVS) */

static struct tplog_rec save_buf[BLOCK_RECS]; /* save_mutex の中だけ */
static struct tplog_meta save_meta;
static struct tplog_hs_stat save_hs; /* ★ 2026-12-28 (手順 581) save_mutex の中だけ */

/* ★ 2026-12-31 (手順 615) 大事な記録を保存する。save_mutex の中で呼ぶ */
static void save_imp(void) {
    struct tplog_imp_meta im = {0};
    char name[16];

    for (int i = 0; i < IMP_BLOCKS; i++) {
        k_spinlock_key_t key = k_spin_lock(&lock);
        const bool d = loaded && (imp_dirty & BIT(i));

        if (d) {
            imp_dirty &= ~BIT(i);
            memcpy(save_buf, &imp[i * BLOCK_RECS], BLOCK_BYTES);
        }
        k_spin_unlock(&lock, key);
        if (!d) {
            continue;
        }
        snprintk(name, sizeof(name), "tplog/i%d", i);
        const int rc = settings_save_one(name, save_buf, BLOCK_BYTES);

        if (rc < 0) {
            LOG_WRN("TP log: save %s failed: %d", name, rc);
            key = k_spin_lock(&lock);
            imp_dirty |= BIT(i);
            k_spin_unlock(&lock, key);
        }
    }

    k_spinlock_key_t key = k_spin_lock(&lock);
    const bool d = loaded && imp_meta_dirty;

    if (d) {
        imp_meta_dirty = false;
        im = imp_meta;
    }
    k_spin_unlock(&lock, key);
    if (d) {
        const int rc = settings_save_one("tplog/n", &im, sizeof(im));

        if (rc < 0) {
            LOG_WRN("TP log: save imp meta failed: %d", rc);
            key = k_spin_lock(&lock);
            imp_meta_dirty = true;
            k_spin_unlock(&lock, key);
        }
    }
}

static void save_now(void) {
    char name[16];

    k_mutex_lock(&save_mutex, K_FOREVER);
    save_imp(); /* ★ 2026-12-31 (手順 615) 先に書く (このあとすぐ電源が切れても残るように) */
    for (int i = 0; i < KEEP_BLOCKS; i++) {
        k_spinlock_key_t key = k_spin_lock(&lock);
        const bool d = loaded && (dirty_blocks & BIT(i));

        if (d) {
            dirty_blocks &= ~BIT(i);
            memcpy(save_buf, &keep[i * BLOCK_RECS], BLOCK_BYTES);
        }
        k_spin_unlock(&lock, key);
        if (!d) {
            continue;
        }
        snprintk(name, sizeof(name), "tplog/b%d", i);
        const int rc = settings_save_one(name, save_buf, BLOCK_BYTES);

        if (rc < 0) {
            LOG_WRN("TP log: save %s failed: %d", name, rc);
            key = k_spin_lock(&lock);
            dirty_blocks |= BIT(i);
            k_spin_unlock(&lock, key);
        }
    }

    k_spinlock_key_t key = k_spin_lock(&lock);
    const bool d = loaded && meta_dirty;

    if (d) {
        meta_dirty = false;
        save_meta = meta;
        save_hs = hs_stat;
    }
    k_spin_unlock(&lock, key);
    if (d) {
        const int rc = settings_save_one("tplog/m", &save_meta, sizeof(save_meta));

        if (rc < 0) {
            LOG_WRN("TP log: save meta failed: %d", rc);
            key = k_spin_lock(&lock);
            meta_dirty = true;
            k_spin_unlock(&lock, key);
        }
        /* ★ 2026-12-28 (手順 581) 受け渡しの数。meta を書くときだけ一緒に書く (これだけのためには書かない) */
        const int rh = settings_save_one("tplog/h", &save_hs, sizeof(save_hs));

        if (rh < 0) {
            LOG_WRN("TP log: save handshake counts failed: %d", rh);
        }
    }
    k_mutex_unlock(&save_mutex);
}

/* ★ 2026-12-31 (手順 609) 止まった場所の見張り (src/stuck_watch.c のスレッドから呼ぶ) */
void split54tp_tplog_save_now(void) { save_now(); }

void split54tp_tplog_stuck(uint8_t b, const uint16_t v[8], bool keepit) {
    struct tplog_rec r = {0};

    r.t = k_uptime_get_32();
    r.type = 'Q';
    r.b = b;
    memcpy(r.v, v, sizeof(r.v));

    k_spinlock_key_t key = k_spin_lock(&lock);

    push_locked(&r, keepit);
    k_spin_unlock(&lock, key);
}

static int tplog_set(const char *name, size_t len, settings_read_cb read_cb, void *cb_arg) {
    const char *next;

    if (settings_name_steq(name, "m", &next) && !next) {
        struct tplog_meta m;

        if (len != sizeof(m)) {
            return 0; /* 形が違う (前の版) → 使わない */
        }
        const int rc = read_cb(cb_arg, &m, sizeof(m));

        if (rc < 0) {
            return rc;
        }
        if (m.ver == TPLOG_VER && m.head < KEEP_N && m.count <= KEEP_N) {
            k_spinlock_key_t key = k_spin_lock(&lock);

            meta = m;
            k_spin_unlock(&lock, key);
        }
        return 0;
    }
    if (settings_name_steq(name, "h", &next) && !next) { /* ★ 2026-12-28 (手順 581) 受け渡しの数 */
        struct tplog_hs_stat h;

        if (len != sizeof(h)) {
            return 0; /* 形が違う → 使わない */
        }
        const int rc = read_cb(cb_arg, &h, sizeof(h));

        if (rc < 0) {
            return rc;
        }
        if (h.ver == HS_VER) {
            k_spinlock_key_t key = k_spin_lock(&lock);

            hs_stat = h; /* 読み込む前に数えた分 (起動してすぐの数回) は捨てる */
            k_spin_unlock(&lock, key);
        }
        return 0;
    }
    if (settings_name_steq(name, "n", &next) && !next) { /* ★ 2026-12-31 (手順 615) 大事な記録の位置と数 */
        struct tplog_imp_meta im;

        if (len != sizeof(im)) {
            return 0; /* 形が違う → 使わない */
        }
        const int rc = read_cb(cb_arg, &im, sizeof(im));

        if (rc < 0) {
            return rc;
        }
        if (im.ver == IMP_VER && im.head < IMP_N && im.count <= IMP_N) {
            k_spinlock_key_t key = k_spin_lock(&lock);

            imp_meta = im;
            k_spin_unlock(&lock, key);
        }
        return 0;
    }
    for (int i = 0; i < IMP_BLOCKS; i++) { /* ★ 2026-12-31 (手順 615) */
        char k[8];

        snprintk(k, sizeof(k), "i%d", i);
        if (settings_name_steq(name, k, &next) && !next) {
            if (len != BLOCK_BYTES) {
                return 0;
            }
            const int rc = read_cb(cb_arg, &imp[i * BLOCK_RECS], BLOCK_BYTES);

            return rc < 0 ? rc : 0;
        }
    }
    for (int i = 0; i < KEEP_BLOCKS; i++) {
        char k[8];

        snprintk(k, sizeof(k), "b%d", i);
        if (settings_name_steq(name, k, &next) && !next) {
            if (len != BLOCK_BYTES) {
                return 0;
            }
            const int rc = read_cb(cb_arg, &keep[i * BLOCK_RECS], BLOCK_BYTES);

            return rc < 0 ? rc : 0;
        }
    }
    return -ENOENT;
}

static uint32_t reset_reason(void) {
#if defined(NRF_POWER) && defined(POWER_RESETREAS_RESETPIN_Msk)
    return NRF_POWER->RESETREAS; /* 消さない (たまっていく。電源を入れ直すと 0) */
#else
    return 0xFFFFFFFF;
#endif
}

static int tplog_commit(void) {
    k_spinlock_key_t key = k_spin_lock(&lock);

    if (meta.ver != TPLOG_VER) {
        memset(&meta, 0, sizeof(meta));
        meta.ver = TPLOG_VER;
    }
    if (imp_meta.ver != IMP_VER) { /* ★ 2026-12-31 (手順 615) 前の版から変えた初めての起動 */
        memset(&imp_meta, 0, sizeof(imp_meta));
        imp_meta.ver = IMP_VER;
    }
    hs_stat.ver = HS_VER; /* ★ 2026-12-28 (手順 581) */
    meta.boot++;
    cur_boot = meta.boot;
    meta_dirty = true;
    loaded = true;
    for (int i = 0; i < RAM_N; i++) {
        if (ram[i].boot == 0) {
            ram[i].boot = cur_boot; /* 読み込みの前に入れた分 */
        }
    }

    const uint32_t rr = reset_reason();
    struct tplog_rec r = {0};

    r.t = k_uptime_get_32();
    r.type = 'B';
    r.v[0] = (uint16_t)(rr & 0xFFFF);
    r.v[1] = (uint16_t)(rr >> 16);
    r.v[2] = meta.count + imp_meta.count;
    push_locked(&r, true);
    if (oi.pend) {
        oled_init_locked(); /* ★ 2026-12-30 (手順 597) */
    }
    k_spin_unlock(&lock, key);
    return 0;
}

SETTINGS_STATIC_HANDLER_DEFINE(split54tp_tplog, "tplog", NULL, tplog_set, tplog_commit, NULL);

/* ---------------------------------------------------------------- USB で読み出す */

static const struct device *const uart = DEVICE_DT_GET(TPLOG_UART_NODE);
static bool out_ok;

static void out(const char *p, size_t n) {
    uint32_t idle_from = k_uptime_get_32();

    while (out_ok && n > 0) {
        const int w = uart_fifo_fill(uart, (const uint8_t *)p, (int)n);

        if (w > 0) {
            p += w;
            n -= (size_t)w;
            idle_from = k_uptime_get_32();
            continue;
        }
        if (k_uptime_get_32() - idle_from > 2000) {
            out_ok = false; /* Mac が受け取っていない → やめる */
            break;
        }
        k_msleep(2);
    }
}

static void out_str(const char *p) { out(p, strlen(p)); }

static void out_rec(char tag, const struct tplog_rec *r, unsigned int flag) {
    char b[128];
    const int n = snprintk(b, sizeof(b), "%c,%u,%u,%c,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u\n", tag,
                           (unsigned int)r->boot, (unsigned int)r->t, (char)(r->type & 0x7F), flag,
                           (unsigned int)r->b, (unsigned int)r->v[0], (unsigned int)r->v[1],
                           (unsigned int)r->v[2], (unsigned int)r->v[3], (unsigned int)r->v[4],
                           (unsigned int)r->v[5], (unsigned int)r->v[6], (unsigned int)r->v[7]);

    if (n > 0) {
        out(b, MIN((size_t)n, sizeof(b) - 1));
    }
}

/* ★ 2026-12-28 (手順 581) 受け渡しの数と、時間の分け方ごとの数 (us) */
static void out_hs(void) {
    static struct tplog_hs_stat h; /* 記録のスレッドだけが使う (スタックを増やさない) */
    static const char *const names[4] = {"#HW", "#HR", "#HG", "#HC"};
    char b[160];
    k_spinlock_key_t key = k_spin_lock(&lock);

    h = hs_stat;
    k_spin_unlock(&lock, key);
    snprintk(b, sizeof(b), "#HS n=%u mid_high=%u after_low=%u close_fail=%u read_fail=%u early=%u early_fail=%u early_ms=%d\n",
             (unsigned int)h.n, (unsigned int)h.mid_high, (unsigned int)h.after_low,
             (unsigned int)h.close_fail, (unsigned int)h.read_fail, (unsigned int)h.early_n,
             (unsigned int)h.early_fail, TPLOG_EARLY_MS);
    out_str(b);
    for (size_t j = 0; j < ARRAY_SIZE(names); j++) {
        int n = snprintk(b, sizeof(b), "%s", names[j]);

        for (size_t i = 0; i < ARRAY_SIZE(hs_edges) && n > 0 && n < (int)sizeof(b) - 20; i++) {
            n += snprintk(b + n, sizeof(b) - n, " %u=%u", (unsigned int)hs_edges[i],
                          (unsigned int)h.t[j][i]);
        }
        out_str(b);
        out_str("\n");
    }
}

static void dump(void) {
    char b[256];
    struct tplog_meta m;
    struct tplog_imp_meta im; /* ★ 2026-12-31 (手順 615) */
    uint32_t rt;
    bool son;
    uint16_t boot;
    uint32_t ka[6];
    uint32_t od[2]; /* ★ 2026-12-16 (手順 497) */
    uint32_t ts;
    k_spinlock_key_t key = k_spin_lock(&lock);

    od[0] = oled_hold_n;
    od[1] = oled_forced_n;
    ts = stall_skip_n;
    m = meta;
    im = imp_meta;
    rt = ram_total;
    son = s.on;
    boot = cur_boot;
    ka[0] = ka_n;
    ka[1] = ka_low;
    ka[2] = ka_high;
    ka[3] = ka_f3;
    ka[4] = ka_f1;
    ka[5] = ka_push;
    k_spin_unlock(&lock, key);

    out_ok = true;
    /* ★ 2026-12-13 (手順 449) ka= 2 秒ごとの読み取りの数 (全部,Low,High,3 バイトの失敗,1 バイトの失敗,High なのに押している)、
     *   kams= その間隔 (0 = 試し A。読み取りなし)
     * ★ 2026-12-16 (手順 497) od= OLED を待たせて書いた回数,そのうち待ちきれず書いた回数、ts= 本体に残さなかった止まり (この起動の分) */
    snprintk(b, sizeof(b),
             "#TPLOG %d side=%c boot=%u now=%u keep=%u/%d total=%u ram=%u/%d sessions=%u dz=%d "
             "reads=%d big=%d moving=%d kams=%d ka=%u,%u,%u,%u,%u,%u od=%u,%u ts=%u\n",
             TPLOG_VER, IS_ENABLED(CONFIG_ZMK_SPLIT_ROLE_CENTRAL) ? 'R' : 'L', (unsigned int)boot,
             (unsigned int)k_uptime_get_32(), (unsigned int)m.count, KEEP_N, (unsigned int)m.total,
             (unsigned int)MIN(rt, (uint32_t)RAM_N), RAM_N, (unsigned int)m.sessions,
             CONFIG_SPLIT54TP_LPPS_DEAD_ZONE, CONFIG_SPLIT54TP_LPPS_START_READS,
             CONFIG_SPLIT54TP_TPLOG_BIG, son ? 1 : 0, TPLOG_KA_MS,
             (unsigned int)ka[0], (unsigned int)ka[1], (unsigned int)ka[2], (unsigned int)ka[3],
             (unsigned int)ka[4], (unsigned int)ka[5], (unsigned int)od[0], (unsigned int)od[1],
             (unsigned int)ts);
    out_str(b);

    int n = snprintk(b, sizeof(b), "#HF");

    for (size_t i = 0; i < ARRAY_SIZE(first_edges) && n > 0 && n < (int)sizeof(b) - 16; i++) {
        n += snprintk(b + n, sizeof(b) - n, " %u=%u", (unsigned int)first_edges[i],
                      (unsigned int)m.hist_first[i]);
    }
    out_str(b);
    out_str("\n");
    n = snprintk(b, sizeof(b), "#HD");
    for (size_t i = 0; i < ARRAY_SIZE(delay_edges) && n > 0 && n < (int)sizeof(b) - 16; i++) {
        n += snprintk(b + n, sizeof(b) - n, " %u=%u", (unsigned int)delay_edges[i],
                      (unsigned int)m.hist_delay[i]);
    }
    out_str(b);
    out_str("\n");
    out_hs(); /* ★ 2026-12-28 (手順 581) */
    /* ★ 2026-12-30 (手順 597) OLED の初期設定 (この起動の最後の結果) */
    key = k_spin_lock(&lock);
    const uint32_t oi_tries = oi.tries;
    const uint32_t oi_ms = oi.ms;
    const int oi_err = oi.err;
    const bool oi_late = oi.late;
    k_spin_unlock(&lock, key);
    snprintk(b, sizeof(b), "#OI tries=%u ms=%u err=%d late=%d\n", (unsigned int)oi_tries, (unsigned int)oi_ms, oi_err,
             oi_late ? 1 : 0);
    out_str(b);
    /* ★ 2026-12-31 (手順 605・609) 続けて失敗した回数、止まった場所の見張り (右だけ)、最後のキー・TP の読み取りからの時間 (ms。-1 = まだ) */
    key = k_spin_lock(&lock);
    const uint32_t kr_max = ka_run_max;
    const uint32_t kr_now = ka_run;
    const uint32_t up = k_uptime_get_32();
    const int key_ago = key_known ? (int)(up - last_key_ms) : -1;
    const int read_ago = read_known ? (int)(up - last_read_ms) : -1;
    k_spin_unlock(&lock, key);
    /* ★ 2026-12-31 (手順 615) imp= 大事な記録の数、impn= その置き場の大きさ */
    snprintk(b, sizeof(b), "#KR max=%u cur=%u imp=%u impn=%d\n#QA key_ago=%d read_ago=%d\n", (unsigned int)kr_max,
             (unsigned int)kr_now, (unsigned int)im.count, IMP_N, key_ago, read_ago);
    out_str(b);
    for (int i = 0; split54tp_stuck_text(i, b, sizeof(b)) > 0; i++) {
        out_str(b);
        out_str("\n");
    }

    /* ★ 2026-12-31 (手順 615) 大事な記録 (古い順)。読み出しの側で、下のものと時刻の順に並べ直す */
    for (uint32_t i = 0; i < im.count && out_ok; i++) {
        const uint32_t idx = (im.head + IMP_N - im.count + i) % IMP_N;
        struct tplog_rec r;

        key = k_spin_lock(&lock);
        r = imp[idx];
        k_spin_unlock(&lock, key);
        out_rec('N', &r, 0);
    }
    /* 残したもの (古い順) */
    for (uint32_t i = 0; i < m.count && out_ok; i++) {
        const uint32_t idx = (m.head + KEEP_N - m.count + i) % KEEP_N;
        struct tplog_rec r;

        key = k_spin_lock(&lock);
        r = keep[idx];
        k_spin_unlock(&lock, key);
        out_rec('N', &r, (r.type & 0x80) ? 1 : 0);
    }
    /* RAM (古い順。読んでいる間に上書きされた分は飛ばす) */
    for (uint32_t j = rt - MIN(rt, (uint32_t)RAM_N); j < rt && out_ok; j++) {
        struct tplog_rec r;
        unsigned int kept;
        bool valid;

        key = k_spin_lock(&lock);
        valid = ram_total - j <= RAM_N;
        r = ram[j % RAM_N];
        kept = ram_kept[j % RAM_N];
        k_spin_unlock(&lock, key);
        if (valid) {
            out_rec('R', &r, kept);
        }
    }
    out_str("#END\n");
}

static void clear_all(void) {
    k_spinlock_key_t key = k_spin_lock(&lock);

    meta.head = 0;
    meta.count = 0;
    meta.total = 0;
    meta.sessions = 0;
    memset(meta.hist_first, 0, sizeof(meta.hist_first));
    memset(meta.hist_delay, 0, sizeof(meta.hist_delay));
    memset(&hs_stat, 0, sizeof(hs_stat)); /* ★ 2026-12-28 (手順 581) */
    hs_stat.ver = HS_VER;
    meta_dirty = true;
    imp_meta.head = 0; /* ★ 2026-12-31 (手順 615) */
    imp_meta.count = 0;
    imp_meta_dirty = true;
    memset(ram_kept, 0, sizeof(ram_kept));
    k_spin_unlock(&lock, key);
    save_now();
    out_ok = true;
    out_str("#CLEARED\n");
}

static char line[40];
static size_t line_len;

static void poll_rx(void) {
    unsigned char c;

    while (uart_poll_in(uart, &c) == 0) {
        if (c == '\r' || c == '\n') {
            line[line_len] = '\0';
            if (strcmp(line, "tplog") == 0) {
                dump();
            } else if (strcmp(line, "tplog clear") == 0) {
                clear_all();
            }
            line_len = 0;
        } else if (line_len < sizeof(line) - 1) {
            line[line_len++] = (char)c;
        }
    }
}

static void save_timer_fn(struct k_timer *t) { request_save(); }

K_TIMER_DEFINE(tplog_save_timer, save_timer_fn, NULL);

static void tplog_thread(void *p1, void *p2, void *p3) {
    /* 起動から 10 秒後に 1 回 (起動の番号を保存)、そのあと SAVE_MIN 分ごと (変わったときだけ書く) */
    k_timer_start(&tplog_save_timer, K_SECONDS(10), K_MINUTES(CONFIG_SPLIT54TP_TPLOG_SAVE_MIN));
    for (;;) {
        const bool usb = zmk_usb_is_powered() && device_is_ready(uart);

        (void)k_sem_take(&wake, usb ? K_MSEC(100) : K_FOREVER);
        if (atomic_set(&save_req, 0)) {
            save_now();
        }
        if (zmk_usb_is_powered() && device_is_ready(uart)) {
            poll_rx();
        } else {
            line_len = 0;
        }
    }
}

K_THREAD_DEFINE(split54tp_tplog_tid, CONFIG_SPLIT54TP_TPLOG_STACK, tplog_thread, NULL, NULL, NULL,
                K_LOWEST_APPLICATION_THREAD_PRIO, 0, 0);

/* ---------------------------------------------------------------- キー・眠り・USB */

static int tplog_listener(const zmk_event_t *eh) {
    const struct zmk_position_state_changed *pos = as_zmk_position_state_changed(eh);

    if (pos != NULL) {
        if (!pos->state || pos->source != ZMK_POSITION_STATE_CHANGE_SOURCE_LOCAL) {
            return ZMK_EV_EVENT_BUBBLE; /* 離した / もう片方の側のキー */
        }
        const uint32_t t = (uint32_t)pos->timestamp; /* 押した時刻 (受け口の順番で遅れて届いても、押した時刻で数える) */
        k_spinlock_key_t key = k_spin_lock(&lock);

        key_known = true;
        last_key_ms = t;
        last_key_pos = (uint8_t)MIN(pos->position, 254);
        if (s.on) {
            if (s.keys < 255) {
                s.keys++;
            }
            if (s.keys <= KEYS_PER_SESSION) {
                struct tplog_rec r = {0};

                r.t = t;
                r.type = 'K';
                r.b = last_key_pos;
                r.v[0] = since16(true, s.t_last_read, t);
                r.v[1] = since16(s.reported_any, s.t_last_report, t);
                r.v[2] = s.reports;
                push_locked(&r, false);
            }
        }
        k_spin_unlock(&lock, key);
        return ZMK_EV_EVENT_BUBBLE;
    }

    const struct zmk_activity_state_changed *act = as_zmk_activity_state_changed(eh);

    if (act != NULL) {
        if (act->state == ZMK_ACTIVITY_SLEEP) {
            /* 深い眠り (このあと電源が切れたのと同じになり、RAM は消える)。今の動きを閉じて、すぐ保存する */
            const uint32_t now = k_uptime_get_32();
            k_spinlock_key_t key = k_spin_lock(&lock);
            struct tplog_rec r = {0};

            end_locked('z');
            r.t = now;
            r.type = 'Z';
            r.v[0] = since16(read_known, last_read_ms, now);
            /* ★ 2026-12-31 (手順 605・609) この起動で、2 秒ごとの読み取りが続けて失敗した最長 */
            r.v[1] = cap16(ka_run_max);
            r.v[2] = cap16(ka_n);
            r.v[3] = cap16(ka_f3);
            r.v[7] = 1;
            push_locked(&r, true);
            k_spin_unlock(&lock, key);
            save_now();
        }
        return ZMK_EV_EVENT_BUBBLE;
    }

    if (as_zmk_usb_conn_state_changed(eh) != NULL) {
        k_sem_give(&wake); /* USB がつながった / 外れた → 受け取りを見る間隔を変える */
    }
    return ZMK_EV_EVENT_BUBBLE;
}

ZMK_LISTENER(split54tp_tplog, tplog_listener);
ZMK_SUBSCRIPTION(split54tp_tplog, zmk_position_state_changed);
ZMK_SUBSCRIPTION(split54tp_tplog, zmk_activity_state_changed);
ZMK_SUBSCRIPTION(split54tp_tplog, zmk_usb_conn_state_changed);

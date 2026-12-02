/*
 * split54tp: LPPS 専用の work queue (2026-12-02、keyboard-project/docs/rev7-修正計画.md 手順 337)。
 *   なぜ分けるか・何を出すかは include/split54tp/lpps_wq.h。作り方は ZMK の表示専用の列 (app/src/display/main.c) と同じ。
 *   https://docs.zephyrproject.org/latest/kernel/services/threads/workqueue.html
 */

#include <zephyr/init.h>
#include <zephyr/kernel.h>

#include <split54tp/lpps_wq.h>

#if IS_ENABLED(CONFIG_SPLIT54TP_LPPS_OWN_WORK_QUEUE)

K_THREAD_STACK_DEFINE(split54tp_lpps_wq_stack, CONFIG_SPLIT54TP_LPPS_WORK_QUEUE_STACK_SIZE);
static struct k_work_q split54tp_lpps_wq; /* 0 で埋まった場所に置くので k_work_queue_init は要らない (Zephyr の説明) */

struct k_work_q *split54tp_lpps_work_q(void) { return &split54tp_lpps_wq; }

/*
 * 起動の早いうちに列を動かす。ドライバ (src/pointing/lpps.c、POST_KERNEL の CONFIG_INPUT_INIT_PRIORITY) が割り込みを入れたり、
 * lpps_rescue.c (APPLICATION) が 2 秒の読み直しを予約したりするより前 (POST_KERNEL の 0)。
 */
static int split54tp_lpps_wq_init(void) {
    const struct k_work_queue_config cfg = {
#if IS_ENABLED(CONFIG_THREAD_NAME)
        .name = "lpps_wq",
#endif
    };

    k_work_queue_start(&split54tp_lpps_wq, split54tp_lpps_wq_stack,
                       K_THREAD_STACK_SIZEOF(split54tp_lpps_wq_stack),
                       CONFIG_SPLIT54TP_LPPS_WORK_QUEUE_PRIORITY, &cfg);
    return 0;
}

SYS_INIT(split54tp_lpps_wq_init, POST_KERNEL, 0);

#else /* 前と同じ (system work queue) */

struct k_work_q *split54tp_lpps_work_q(void) { return &k_sys_work_q; }

#endif /* CONFIG_SPLIT54TP_LPPS_OWN_WORK_QUEUE */

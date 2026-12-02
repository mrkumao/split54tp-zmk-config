/*
 * split54tp: LPPS の I2C を使う作業を出す列 (work queue) (2026-12-02、keyboard-project/docs/rev7-修正計画.md 手順 337「根本対策 B」)
 *
 *   ・背景: LPPS が合図 (MOTION) を出していないときに話しかけると、LPPS は SCL を押さえる (クロックストレッチ)。
 *     Zephyr の nRF の I2C は 1 回の転送を CONFIG_I2C_NRFX_TRANSFER_TIMEOUT (既定 500ms) まで待つので、
 *     読み取り 1 回 (3 バイト + バスを閉じる 1 バイト) で最大約 1 秒かかる (手順 319 の T999)。
 *     今まではこれを system work queue で行っていた。キーの読み取り (src/kscan/kscan_charlieplex_noghost.c) も
 *     system work queue なので、待っているあいだキーを離したことに気づかず、OS が押しっぱなしとみなしてくり返した見込み
 *     (手順 307 の左の「s が連打」、手順 337 の右の「う」の連打)。
 *   ・ここで LPPS 専用の列 (スレッド 1 本、src/pointing/lpps_wq.c) を用意し、LPPS の I2C を使う作業を全部ここへ出す:
 *       src/pointing/lpps.c              motion_work (読み取り・校正の書き込み)・irq_reenable_work・watch_work (見回りの読み直し)
 *       src/pointing/lpps_rescue.c       keepalive_work (2 秒の読み直し)
 *       src/behaviors/behavior_tp_fix.c  tp_fix_work (TP 復旧の読み直し)
 *     どれも同じ列 (スレッド 1 本) なので、今までどおり同時には走らない。
 *   ・I2C の線は OLED と同じ (i2c1)。I2C のドライバはバスを 1 つずつ順番に使わせる (transfer_sync) ので、LPPS が待っているあいだは
 *     OLED の書き込みも待つ。OLED は ZMK の表示専用のスレッド (CONFIG_ZMK_DISPLAY_WORK_QUEUE_DEDICATED=y、左右の .conf) で書くので、
 *     待たされるのは表示だけで、キーの読み取りは止まらない。
 *   ・CONFIG_SPLIT54TP_LPPS_OWN_WORK_QUEUE=n なら、前と同じ system work queue を返す。
 *   https://docs.zephyrproject.org/latest/kernel/services/threads/workqueue.html
 */
#pragma once

#include <zephyr/kernel.h>

/* LPPS の I2C を使う作業を出す列。k_work_submit_to_queue・k_work_reschedule_for_queue などに渡す */
struct k_work_q *split54tp_lpps_work_q(void);

/*
 * split54tp: 接続先 (BT の番号 / USB) ごとに OS のレイヤーを覚える (src/os_layers.c)。2026-12-01
 *
 *   OS の番号 = キーマップの os_layers ノードの profile-layers の並びの位置 (0 から)。
 *   今は 0 = Mac / 1 = Win / 2 = iOS / 3 = Android / 4 = Linux。
 *   OLED の名前 (src/display/status_screen.c の OS_SHORT_NAMES) もこの並び。並びを変えたら両方直す。
 */
#pragma once

#include <stdint.h>

/* ★ 2026-12-09 Windows の OS の番号 (上の並びの位置)。スクロールの速さ (input_processor_tp_speed.c の windows-wheel-scale) が使う */
#define SPLIT54TP_OS_WIN 1

/*
 * OS を選ぶ (behavior の &os_sel から呼ぶ)。layer は OS のレイヤーの番号 (キーマップの MAC / WIN など)。
 * すぐその OS のレイヤーにして、今の接続先 (USB で使っていれば USB、そうでなければ選んでいる BT の番号) の OS として覚える。
 * OS のレイヤーでなければ -EINVAL。
 */
int split54tp_os_select_layer(uint8_t layer);

/* 今有効な OS の番号 (0 から)。どの OS のレイヤーも有効でなければ -1 */
int split54tp_os_current(void);

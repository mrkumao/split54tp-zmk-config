/*
 * ★ 2026-12-30 (keyboard-project/docs/rev7-修正計画.md 手順 597) OLED の初期設定のやり直し (src/display/oled_init.c)。
 */

#pragma once

/* 画面を作り終えたら呼ぶ (src/display/status_screen.c。表示の列の中)。
 * 起動のときに初期設定ができていなければ、このあと裏でやり直す。できていれば何もしない */
void split54tp_oled_init_late_start(void);

/* 画面全体を書き直す (src/display/status_screen.c)。裏のやり直しができたあとに呼ぶ */
void split54tp_status_redraw_all(void);

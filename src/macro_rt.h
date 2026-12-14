/*
 * nakano 設定モジュール：マクロ（src/macro_rt.c）
 *
 * 設定アプリの命令（mac …）：
 *   mac info                       → ok mac info <マクロの数> <手順の上限> <名前の上限バイト> <待つの上限ms>
 *   mac get <番号>                 → ok mac <番号> <押している時間ms> <間隔ms> <手順の数> <名前（16進 / ->）
 *   mac steps <番号> [開始位置]    → ok mac steps <番号> <開始位置> <種類:16進の値> …（続きがあれば最後に +<位置>）
 *   mac begin                      … 書き込み用の手順を空にする
 *   mac put <開始位置> <種類:値> … … 書き込み用の手順に入れる
 *   mac commit <番号> <押している時間> <間隔> <手順の数> <名前> … 書き込み用の手順で確定して保存
 *   mac clear <番号>               … 空にする
 *   mac run <番号>                 … いま流す（アプリの「試す」）
 * 種類：1 = タップ、2 = 押したまま、3 = 離す（値は &kp と同じキーの値）、4 = 待つ（値はミリ秒）
 *
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include <stddef.h>

int nakano_macro_cmd(char *args, char *reply, size_t size);

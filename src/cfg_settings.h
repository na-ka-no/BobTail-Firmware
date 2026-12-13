/*
 * nakano 設定モジュール：数値の設定の一覧（キー・範囲・既定値・保存）
 *
 * 設定アプリからは「get <キー>」「set <キー> <値>」で読み書きする。
 * 値はフラッシュに保存され（"nakano/s/<キー>"）、起動時に読み戻される。
 *
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include <stdint.h>
#include <stddef.h>

enum nakano_setting_id {
    /* トラックボール */
    NS_TB_CPI,        /* センサーの解像度（CPI）200〜3200、200刻み */
    NS_TB_SPEED,      /* ポインタの速さ（%）10〜400 */
    NS_TB_ACCEL,      /* 加速（0=なし〜10=強い） */
    NS_TB_AM_ON,      /* オートマウスレイヤー（0/1） */
    NS_TB_AM_MS,      /* オートマウスレイヤーが外れるまでの時間（ms） */
    NS_TB_SCROLL_DIV, /* スクロールレイヤーで1段スクロールするのに必要な移動量（小さいほど速い） */
    NS_TB_SCROLL_INV, /* トラックボールのスクロールの上下を逆に（0/1） */
    NS_TB_SMART,      /* 賢い補正 0=何もしない 1=自動（データシートどおり） 2=常に有効 3=常に無効 */
    NS_TB_AWAKE,      /* センサーを休止させない（0/1） */
    NS_TB_SQUAL_MIN,  /* 見え方（SQUAL）がこれ未満の動きは捨てる（0=捨てない） */
    NS_TB_JITTER,     /* 止まった状態からの小さな動きを無視する量（0=なし） */
    /* エンコーダー */
    NS_ENC_MODE,      /* 回したときの動作（0〜7） */
    NS_ENC_INV,       /* 回す向きを逆に（0/1） */
    NS_ENC_TAPS,      /* 1クリックあたりの回数（1〜5） */
    /* 入力 */
    NS_HOST_JIS,      /* PC側の配列が JIS（日本語キーボード）なら 1 */
    /* 電源 */
    NS_PWR_SLEEP_MIN, /* 操作しないとき完全に眠るまでの分数（0=眠らない） */
    NS_COUNT
};

int32_t nakano_setting_get(enum nakano_setting_id id);

/* 外向けのコマンド処理用 */
int nakano_setting_find(const char *key);
const char *nakano_setting_key(int idx);
int nakano_setting_set_by_index(int idx, int32_t value, int32_t *applied);
int32_t nakano_setting_get_by_index(int idx);
void nakano_setting_range(int idx, int32_t *min, int32_t *max, int32_t *def);
void nakano_settings_reset_all(void);

/* 各機能が「値が変わったとき」に呼ばれる関数（それぞれのファイルで定義。未使用なら弱い既定版） */
void nakano_trackball_settings_changed(void);
void nakano_power_settings_changed(void);

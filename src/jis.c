/*
 * nakano 設定モジュール：JIS 配列の PC でも、キーマップどおりの記号が出るようにする変換
 *
 * キーボードは「何番のキーが押されたか」を送り、それがどの文字になるかは PC 側の配列設定で決まる。
 * キーマップは US 配列の前提で書かれているので、Windows を日本語配列にすると記号がずれる
 * （例: Shift+2 は US では @ だが、JIS では "）。
 *
 * 設定 host.jis = 1 のとき、US 配列で出るはずの文字が JIS 配列の PC でも出るように、
 * 送るキー番号と Shift の有無を置き換える。文字・数字・矢印などは変えない。
 *
 * ZMK のどのリスナーより先に動く必要があるので、このファイルはアプリ本体（app）に組み込む
 * （CMakeLists.txt の target_sources(app ...)）。
 *
 * SPDX-License-Identifier: MIT
 */

#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

#include <dt-bindings/zmk/hid_usage_pages.h>
#include <dt-bindings/zmk/modifiers.h>
#include <zmk/event_manager.h>
#include <zmk/events/keycode_state_changed.h>
#include <zmk/hid.h>

#include "cfg_settings.h"
#include "jis_table.h"

LOG_MODULE_DECLARE(nakano_cfg, CONFIG_ZMK_LOG_LEVEL);

#define SHIFT_MASK (MOD_LSFT | MOD_RSFT)

/* 押したときの置き換えを、離すときにも同じように使うための記録（キー番号ごと） */
struct jis_pressed {
    uint8_t active;     /* 置き換え中か */
    uint8_t jis_code;   /* 置き換え後のキー番号 */
    uint8_t add_shift;  /* Shift を足したか */
    uint8_t masked;     /* 押している Shift を隠したか */
};

static struct jis_pressed pressed[256];

static int jis_listener(const zmk_event_t *eh) {
    struct zmk_keycode_state_changed *ev = as_zmk_keycode_state_changed(eh);
    if (ev == NULL || ev->usage_page != HID_USAGE_KEY || ev->keycode > 0xFF) {
        return ZMK_EV_EVENT_BUBBLE;
    }

    uint8_t code = (uint8_t)ev->keycode;
    struct jis_pressed *p = &pressed[code];

    if (ev->state) {
        p->active = 0;
        if (!nakano_setting_get(NS_HOST_JIS)) {
            return ZMK_EV_EVENT_BUBBLE;
        }

        bool explicit_shift = (zmk_hid_get_explicit_mods() & SHIFT_MASK) != 0;
        bool implicit_shift = (ev->implicit_modifiers & SHIFT_MASK) != 0;
        bool shift = explicit_shift || implicit_shift;

        const struct nakano_jis_map *m = nakano_jis_lookup(code, shift);
        if (m == NULL) {
            return ZMK_EV_EVENT_BUBBLE;
        }

        p->active = 1;
        p->jis_code = m->jis_code;
        p->add_shift = 0;
        p->masked = 0;

        ev->keycode = m->jis_code;
        if (m->jis_shift) {
            if (!shift) {
                ev->implicit_modifiers |= MOD_LSFT;
                p->add_shift = 1;
            }
        } else if (shift) {
            ev->implicit_modifiers &= ~SHIFT_MASK;
            if (explicit_shift) {
                zmk_hid_masked_modifiers_set(SHIFT_MASK);
                p->masked = 1;
            }
        }
        return ZMK_EV_EVENT_BUBBLE;
    }

    /* 離したとき：押したときと同じ置き換えをする（途中で Shift が変わっても食い違わないように） */
    if (p->active) {
        ev->keycode = p->jis_code;
        if (p->add_shift) {
            ev->implicit_modifiers |= MOD_LSFT;
        } else {
            ev->implicit_modifiers &= ~SHIFT_MASK;
        }
        if (p->masked) {
            zmk_hid_masked_modifiers_clear();
        }
        p->active = 0;
    }
    return ZMK_EV_EVENT_BUBBLE;
}

ZMK_LISTENER(nakano_jis, jis_listener);
ZMK_SUBSCRIPTION(nakano_jis, zmk_keycode_state_changed);

/*
 * nakano 設定モジュール：命令の解釈と、経路ごとの受信バッファの扱い
 *
 * SPDX-License-Identifier: MIT
 */

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

#include "nakano_cfg.h"
#include "cfg_channel.h"

LOG_MODULE_DECLARE(nakano_cfg, CONFIG_ZMK_LOG_LEVEL);

static void format_txpwr(char *reply, size_t size) {
    struct nakano_txpwr_state s;
    nakano_cfg_get_txpwr(&s);
    snprintf(reply, size, "ok txpwr %d %d %d", s.requested, s.applied_conn, s.applied_adv);
}

void nakano_cfg_handle_line(char *cmd, char *reply, size_t reply_size) {
    reply[0] = '\0';

    /* 前後の空白と CR を落とす */
    while (*cmd == ' ' || *cmd == '\t') {
        cmd++;
    }
    size_t n = strlen(cmd);
    while (n > 0 && (cmd[n - 1] == ' ' || cmd[n - 1] == '\r' || cmd[n - 1] == '\t')) {
        cmd[--n] = '\0';
    }
    if (n == 0) {
        return;
    }

    if (!strcmp(cmd, "info")) {
        snprintf(reply, reply_size, "ok info %d %s", NAKANO_CFG_PROTOCOL_VERSION,
                 CONFIG_ZMK_KEYBOARD_NAME);
        return;
    }

    if (!strcmp(cmd, "txpwr")) {
        format_txpwr(reply, reply_size);
        return;
    }

    if (!strcmp(cmd, "diag")) {
        nakano_cfg_diag(reply, reply_size);
        return;
    }

    if (nakano_cfg_trackball_cmd(cmd, reply, reply_size) == 0) {
        return;
    }

    if (!strncmp(cmd, "txpwr ", 6)) {
        const char *arg = cmd + 6;
        while (*arg == ' ' || *arg == '\t') {
            arg++;
        }
        int8_t value;
        if (!strcmp(arg, "default")) {
            value = NAKANO_TX_POWER_UNSET;
        } else {
            char *end;
            long v = strtol(arg, &end, 10);
            if (*arg == '\0' || *end != '\0' || v < NAKANO_TX_POWER_MIN_DBM ||
                v > NAKANO_TX_POWER_MAX_DBM) {
                snprintf(reply, reply_size, "err txpwr out of range (-40..8 or default)");
                return;
            }
            value = (int8_t)v;
        }
        if (nakano_cfg_set_txpwr(value)) {
            snprintf(reply, reply_size, "err txpwr invalid");
            return;
        }
        /* ワークキューの中なので、その場で適用してから実際の値を返す */
        nakano_cfg_apply_now();
        format_txpwr(reply, reply_size);
        return;
    }

    snprintf(reply, reply_size, "err unknown command");
}

static void send_reply(struct nakano_cfg_channel *ch, const char *reply) {
    char buf[NAKANO_CFG_REPLY_MAX + 2];
    int n = snprintf(buf, sizeof(buf), "%s\n", reply);
    if (n > 0) {
        ch->send(buf, MIN((size_t)n, sizeof(buf) - 1));
    }
}

static void channel_work_handler(struct k_work *work) {
    struct nakano_cfg_channel *ch = CONTAINER_OF(work, struct nakano_cfg_channel, work);
    uint8_t c;

    while (ring_buf_get(ch->rx, &c, 1) == 1) {
        if (c == '\n') {
            if (ch->overflow) {
                send_reply(ch, "err line too long");
            } else {
                char reply[NAKANO_CFG_REPLY_MAX];
                ch->line[ch->line_len] = '\0';
                nakano_cfg_handle_line(ch->line, reply, sizeof(reply));
                if (reply[0]) {
                    send_reply(ch, reply);
                }
            }
            ch->line_len = 0;
            ch->overflow = false;
        } else if (ch->line_len < NAKANO_CFG_LINE_MAX - 1) {
            ch->line[ch->line_len++] = c;
        } else {
            ch->overflow = true;
        }
    }
}

void nakano_cfg_channel_init(struct nakano_cfg_channel *ch) {
    k_work_init(&ch->work, channel_work_handler);
}

void nakano_cfg_channel_rx(struct nakano_cfg_channel *ch, const uint8_t *data, size_t len) {
    if (ring_buf_put(ch->rx, data, len) < len) {
        LOG_WRN("config rx buffer full, data dropped");
    }
    k_work_submit(&ch->work);
}

void nakano_cfg_channel_rx_report(struct nakano_cfg_channel *ch, const uint8_t *report,
                                  size_t len) {
    if (len < 1) {
        return;
    }
    size_t n = MIN((size_t)report[0], len - 1);
    nakano_cfg_channel_rx(ch, &report[1], n);
}

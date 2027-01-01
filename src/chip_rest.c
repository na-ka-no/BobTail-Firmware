/*
 * nakano 設定モジュール：XIAO の中で、使わない電気を止める（左右とも。起動のたびに 1 回）
 *
 * 1. nRF52840 の不具合 246 番：休んでいる間に、余分な電流（約 350 µA）が流れ続けることがある。メーカーの資料に
 *    ある回避の 1 行を、起動のいちばん初めに書く。電源を入れ直すたび・起動し直すたびに必要。
 *    https://docs.nordicsemi.com/r/bundle/errata_nrf52840_rev3/page/err/nrf52840/rev3/latest/anomaly_840_246.html
 *
 * 2. XIAO に載っている外付けのフラッシュメモリ（P25Q16H、2 MB）：このファームは使っていないが、Zephyr の
 *    ドライバーは起動時に起こしたままにする。「深く眠る」命令（0xB9）を送って、待機の電流（資料で 18 µA）を
 *    約 0.6 µA に減らす。眠っている間は CS# を高い電圧に保つ必要がある（端子は cool642tb-mini.dtsi の qspi_sleep）。
 *    起動し直したときは、ドライバーが先に起こす命令（0xAB）を送るので、前のファームに戻しても困らない。
 *
 * どちらも、うまくいかなくてもキーボードの動作には影響しない。
 *
 * SPDX-License-Identifier: MIT
 */

#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/init.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/pm/device.h>

#include <hal/nrf_gpio.h>

LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);

static int errata_246(void) {
    *(volatile uint32_t *)0x4007AC84 = 2;
    return 0;
}
SYS_INIT(errata_246, PRE_KERNEL_1, 0);

#if defined(CONFIG_NORDIC_QSPI_NOR) && defined(CONFIG_PM_DEVICE) && DT_NODE_HAS_STATUS(DT_NODELABEL(p25q16h), okay)

#define PIN_SCK 21 /* XIAO の中の配線（P0.xx）。基板の外には出ていない */
#define PIN_IO0 20
#define PIN_WP 22
#define PIN_HOLD 23
#define PIN_CS 25

/*
 * 型の番号が違うなどでドライバーが使えなかったとき：端子を直接動かして、命令だけを送る。
 * 0xB9 は、多くのメーカーのフラッシュメモリで共通。このとき QSPI の回路は止まっていて、端子は自由に使える。
 */
static void flash_sleep_by_hand(void) {
    nrf_gpio_pin_set(PIN_CS);
    nrf_gpio_cfg_output(PIN_CS);
    nrf_gpio_cfg_input(PIN_WP, NRF_GPIO_PIN_PULLUP);
    nrf_gpio_cfg_input(PIN_HOLD, NRF_GPIO_PIN_PULLUP);
    nrf_gpio_pin_clear(PIN_SCK);
    nrf_gpio_cfg_output(PIN_SCK);
    nrf_gpio_cfg_output(PIN_IO0);
    k_busy_wait(2);

    nrf_gpio_pin_clear(PIN_CS);
    for (int bit = 7; bit >= 0; bit--) {
        nrf_gpio_pin_write(PIN_IO0, (0xB9 >> bit) & 1);
        k_busy_wait(1);
        nrf_gpio_pin_set(PIN_SCK); /* ここで 1 ビット読み取られる */
        k_busy_wait(1);
        nrf_gpio_pin_clear(PIN_SCK);
    }
    k_busy_wait(1);
    nrf_gpio_pin_set(PIN_CS); /* 高いまま離さない */

    nrf_gpio_cfg_default(PIN_SCK);
    nrf_gpio_cfg_default(PIN_IO0);
}

static int flash_sleep(void) {
    const struct device *const flash = DEVICE_DT_GET(DT_NODELABEL(p25q16h));

    if (!device_is_ready(flash)) {
        flash_sleep_by_hand();
        return 0;
    }
    int err = pm_device_action_run(flash, PM_DEVICE_ACTION_SUSPEND);
    if (err) {
        LOG_WRN("external flash stays awake: %d", err);
    }
    return 0;
}
SYS_INIT(flash_sleep, APPLICATION, 99);

#endif

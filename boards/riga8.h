/*
 * RIGA-8 console main board: RP2350A (QFN-60), 16 MB W25Q128JVSIQ flash,
 * 8 MB APS6404L PSRAM on QMI CS1 (GPIO 0), HSTX video on GPIO 12-19 in the
 * Adafruit Fruit Jam lane order, microSD on SPI1 (GPIO 8-11), two serial
 * controller ports (GPIO 2-7), 12 x TZ-3528S2RGB RGB LEDs on GPIO 20.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

// -----------------------------------------------------
// NOTE: THIS HEADER IS ALSO INCLUDED BY ASSEMBLER SO
//       SHOULD ONLY CONSIST OF PREPROCESSOR DIRECTIVES
// -----------------------------------------------------

#ifndef _BOARDS_RIGA8_H
#define _BOARDS_RIGA8_H

pico_board_cmake_set(PICO_PLATFORM, rp2350)

// For board detection
#define RIGA8_BOARD

// --- RP2350 VARIANT ---
#define PICO_RP2350A 1

// --- UART ---
// UART0 on the debug test pads. GPIO 0 is the PSRAM chip select and must
// never carry UART traffic.
#ifndef PICO_DEFAULT_UART
#define PICO_DEFAULT_UART 0
#endif
#ifndef PICO_DEFAULT_UART_TX_PIN
#define PICO_DEFAULT_UART_TX_PIN 28
#endif
#ifndef PICO_DEFAULT_UART_RX_PIN
#define PICO_DEFAULT_UART_RX_PIN 29
#endif

// --- LED ---
// No single status LED. The TZ-3528S2RGB (WS2812-class) chain starts at GPIO 20,
// through a non-inverting 2N7002 level shifter.
#ifndef PICO_DEFAULT_WS2812_PIN
#define PICO_DEFAULT_WS2812_PIN 20
#endif

// --- PSRAM ---
// APS6404L on QMI CS1 = GPIO 0. Set by PSRAM_CS_PIN in BoardConfigs.cmake.

// --- SPI (microSD) ---
#ifndef PICO_DEFAULT_SPI
#define PICO_DEFAULT_SPI 1
#endif
#ifndef PICO_DEFAULT_SPI_SCK_PIN
#define PICO_DEFAULT_SPI_SCK_PIN 10
#endif
#ifndef PICO_DEFAULT_SPI_TX_PIN
#define PICO_DEFAULT_SPI_TX_PIN 11
#endif
#ifndef PICO_DEFAULT_SPI_RX_PIN
#define PICO_DEFAULT_SPI_RX_PIN 8
#endif
#ifndef PICO_DEFAULT_SPI_CSN_PIN
#define PICO_DEFAULT_SPI_CSN_PIN 9
#endif

// --- FLASH ---
// W25Q128JVSIQ: 133 MHz, QE set from the factory.
#define PICO_BOOT_STAGE2_CHOOSE_W25Q080 1

#ifndef PICO_FLASH_SPI_CLKDIV
#define PICO_FLASH_SPI_CLKDIV 2
#endif

pico_board_cmake_set_default(PICO_FLASH_SIZE_BYTES, (16 * 1024 * 1024))
#ifndef PICO_FLASH_SIZE_BYTES
#define PICO_FLASH_SIZE_BYTES (16 * 1024 * 1024)
#endif

pico_board_cmake_set_default(PICO_RP2350_A2_SUPPORTED, 1)
#ifndef PICO_RP2350_A2_SUPPORTED
#define PICO_RP2350_A2_SUPPORTED 1
#endif

#endif

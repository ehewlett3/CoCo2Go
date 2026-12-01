/*
 * CoCo2Go — Verified GPIO Pinout for Waveshare RP2350-Touch-LCD-2.8
 *
 * Transcribed directly from official Waveshare RP2350-Touch-LCD-2.8-Demo C BSP:
 *   - bsp_st7789.h         (ST7789T3 240x320 IPS SPI Display)
 *   - bsp_lcd_brightness.h (PWM Backlight)
 *   - bsp_i2c.h            (Shared I2C1 bus: Touch, QMI8658 IMU, PCF85063 RTC)
 *   - bsp_cst328.h / V2    (Capacitive Touch RST / INT)
 *   - bsp_i2s.h            (PCM5101A I2S DAC + NS4150B Speaker Amp)
 *   - sd_card_sdio.c       (MicroSD 4-bit SDIO)
 */
#ifndef COCO2GO_BOARD_PINS_H
#define COCO2GO_BOARD_PINS_H

/* Display: ST7789T3 240x320 IPS over SPI1 (SPI Mode 3: CPOL=1, CPHA=1) */
#define BOARD_LCD_SPI          spi1
#define BOARD_LCD_SCLK_PIN     10
#define BOARD_LCD_MOSI_PIN     11
#define BOARD_LCD_CS_PIN       13
#define BOARD_LCD_DC_PIN       14
#define BOARD_LCD_RST_PIN      15
#define BOARD_LCD_BL_PIN       16
#define BOARD_LCD_WIDTH        240
#define BOARD_LCD_HEIGHT       320

/* I2C1 Bus: Touch (CST328 V1 / CST3530 V2), QMI8658 IMU, PCF85063 RTC */
#define BOARD_I2C_INST         i2c1
#define BOARD_I2C_SDA_PIN      6
#define BOARD_I2C_SCL_PIN      7
#define BOARD_I2C_FREQ_HZ      (400 * 1000)

/* Capacitive Touch Control Lines (identical GPIO on V1 CST328 & V2 CST3530) */
#define BOARD_TP_RST_PIN       17
#define BOARD_TP_INT_PIN       18
#define BOARD_CST328_ADDR      0x1A  /* V1 (16-bit reg addressing) */
#define BOARD_CST3530_ADDR     0x58  /* V2 Oct 2026+ (32-bit reg addressing) */

/* Onboard QMI8658 6-axis IMU on shared I2C1 bus */
#define BOARD_QMI8658_ADDR     0x6B
#define BOARD_QMI8658_ADDR_ALT 0x6A

/* Audio: PCM5101A I2S DAC -> NS4150B Amp -> 8-ohm Speaker (PIO1) */
#define BOARD_I2S_BCK_PIN      2
#define BOARD_I2S_LRCK_PIN     3   /* Must be BCK + 1 for PIO sideset */
#define BOARD_I2S_DIN_PIN      4
#define BOARD_I2S_PIO          pio1

/* MicroSD (TF) Card Slot: 4-bit SDIO (PIO0 via no-OS-FatFS) */
#define BOARD_SD_CLK_PIN       19  /* D0 - 2 per rp2040_sdio.pio */
#define BOARD_SD_CMD_PIN       20
#define BOARD_SD_D0_PIN        21
#define BOARD_SD_D1_PIN        22
#define BOARD_SD_D2_PIN        23
#define BOARD_SD_D3_PIN        24

/* Battery Management: Waveshare MX1.25 3.7V LiPo power latch, key & ADC divider */
#define BOARD_BAT_KEY_PIN      25  /* Power button input */
#define BOARD_BAT_EN_PIN       26  /* Power latch output (drive HIGH at boot to stay powered!) */
#define BOARD_BAT_ADC_PIN      27  /* ADC1 voltage divider (V = adc * 3.3 / 4096 * 3.0) */

#endif /* COCO2GO_BOARD_PINS_H */

#pragma once

#include <Arduino.h>
#include <driver/spi_master.h>
#include <stdint.h>

#include "lv_conf.h"
#include "lvgl.h"

// Self-contained ST7796 + XPT2046 shared-SPI driver for CYD ESP32-035 HW-951 (LVGL 9)
class PanelDriver {
public:
  PanelDriver();

  // Initializes SPI2 bus, ST7796 320x480 TFT, XPT2046 touch, and LVGL 9 display/indev.
  // Keeps backlight (GPIO27) strictly OFF (0%) during initialization.
  bool begin(uint8_t rotation, size_t max_buf_bytes);

  void setBacklight(uint8_t percent);
  void fillBlack();
  void waitFlush();

  int16_t width() const { return width_; }
  int16_t height() const { return height_; }

private:
  void initSt7796();
  void applyRotation(uint8_t rotation);
  void sendCmd(uint8_t cmd);
  void sendData(const uint8_t* data, size_t len);
  void sendData8(uint8_t val);
  void setAddrWindow(int16_t x0, int16_t y0, int16_t x1, int16_t y1);
  void flushRegion(int16_t x1, int16_t y1, int16_t x2, int16_t y2, uint16_t* pixels);

  bool     readTouch(int16_t& out_x, int16_t& out_y);
  uint16_t readXptChannel(uint8_t cmd);
  uint16_t readXptMedian(uint8_t cmd);

  static uint32_t lvTickCb();
  static void     lvFlushCb(lv_display_t* disp, const lv_area_t* area, uint8_t* px_map);
  static void     lvTouchCb(lv_indev_t* indev, lv_indev_data_t* data);

  spi_device_handle_t tft_spi_;
  spi_device_handle_t touch_spi_;
  spi_transaction_t   dma_trans_;
  bool                dma_busy_;

  uint8_t  rotation_;
  int16_t  width_;
  int16_t  height_;
  uint16_t x_min_;
  uint16_t x_max_;
  uint16_t y_min_;
  uint16_t y_max_;
};

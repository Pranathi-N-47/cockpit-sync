#include "PanelDriver.h"

#include <Preferences.h>
#include <esp_heap_caps.h>
#include <string.h>

#include "Config.h"

namespace {

// CYD ESP32-035 HW-951 hardware pins
static constexpr int PIN_SPI_MOSI  = 13;
static constexpr int PIN_SPI_MISO  = 12;
static constexpr int PIN_SPI_SCLK  = 14;
static constexpr int PIN_TFT_CS    = 15;
static constexpr int PIN_TFT_DC    = 2;
static constexpr int PIN_TFT_BL    = CydConfig::PIN_BACKLIGHT; // GPIO27
static constexpr int PIN_TOUCH_CS  = 33;
static constexpr int PIN_TOUCH_IRQ = 36; // Active LOW pen interrupt

static constexpr int16_t NATIVE_W = 320;
static constexpr int16_t NATIVE_H = 480;

static constexpr uint32_t TFT_SPI_HZ   = 40000000; // 40 MHz
static constexpr uint32_t TOUCH_SPI_HZ = 2000000;  // 2 MHz

static constexpr uint8_t MADCTL_MY  = 0x80;
static constexpr uint8_t MADCTL_MX  = 0x40;
static constexpr uint8_t MADCTL_MV  = 0x20;
static constexpr uint8_t MADCTL_BGR = 0x08;

static constexpr uint8_t XPT_CMD_X  = 0xD0;
static constexpr uint8_t XPT_CMD_Y  = 0x90;
static constexpr uint8_t XPT_CMD_Z1 = 0xB0;
static constexpr uint8_t XPT_CMD_Z2 = 0xC0;

void IRAM_ATTR tftPreTransferCallback(spi_transaction_t* t) {
  const int dc_level = (t->user != nullptr) ? 1 : 0;
  gpio_set_level(static_cast<gpio_num_t>(PIN_TFT_DC), dc_level);
}

} // namespace

PanelDriver::PanelDriver()
    : tft_spi_(nullptr),
      touch_spi_(nullptr),
      dma_trans_{},
      dma_busy_(false),
      rotation_(1),
      width_(480),
      height_(320),
      x_min_(200),
      x_max_(3900),
      y_min_(200),
      y_max_(3900) {}

bool PanelDriver::begin(uint8_t rotation, size_t max_buf_bytes) {
  // Keep backlight strictly OFF before panel initialization
  pinMode(PIN_TFT_BL, OUTPUT);
  digitalWrite(PIN_TFT_BL, LOW);

  pinMode(PIN_TFT_DC, OUTPUT);
  digitalWrite(PIN_TFT_DC, HIGH);

  pinMode(PIN_TOUCH_CS, OUTPUT);
  digitalWrite(PIN_TOUCH_CS, HIGH);
  pinMode(PIN_TOUCH_IRQ, INPUT);

  spi_bus_config_t buscfg = {};
  buscfg.mosi_io_num     = PIN_SPI_MOSI;
  buscfg.miso_io_num     = PIN_SPI_MISO;
  buscfg.sclk_io_num     = PIN_SPI_SCLK;
  buscfg.quadwp_io_num   = -1;
  buscfg.quadhd_io_num   = -1;
  buscfg.max_transfer_sz = static_cast<int>(NATIVE_H * 40 * 2 + 8);

  if (spi_bus_initialize(SPI2_HOST, &buscfg, SPI_DMA_CH_AUTO) != ESP_OK) {
    return false;
  }

  spi_device_interface_config_t tft_cfg = {};
  tft_cfg.clock_speed_hz = TFT_SPI_HZ;
  tft_cfg.mode           = 0;
  tft_cfg.spics_io_num   = PIN_TFT_CS;
  tft_cfg.queue_size     = 4;
  tft_cfg.pre_cb         = tftPreTransferCallback;

  if (spi_bus_add_device(SPI2_HOST, &tft_cfg, &tft_spi_) != ESP_OK) {
    return false;
  }

  spi_device_interface_config_t touch_cfg = {};
  touch_cfg.clock_speed_hz = TOUCH_SPI_HZ;
  touch_cfg.mode           = 0;
  touch_cfg.spics_io_num   = PIN_TOUCH_CS;
  touch_cfg.queue_size     = 2;

  if (spi_bus_add_device(SPI2_HOST, &touch_cfg, &touch_spi_) != ESP_OK) {
    return false;
  }

  // Load saved touch calibration from NVS if present
  Preferences prefs;
  if (prefs.begin("cydrtch035", true)) {
    x_min_ = prefs.getUShort("xmin", x_min_);
    x_max_ = prefs.getUShort("xmax", x_max_);
    y_min_ = prefs.getUShort("ymin", y_min_);
    y_max_ = prefs.getUShort("ymax", y_max_);
    prefs.end();
  }

  initSt7796();
  applyRotation(rotation & 0x03);
  fillBlack();

  // Initialize LVGL 9
  lv_init();
  lv_tick_set_cb(lvTickCb);

  lv_display_t* disp = lv_display_create(width_, height_);
  lv_display_set_flush_cb(disp, lvFlushCb);
  lv_display_set_user_data(disp, this);
  lv_display_set_color_format(disp, LV_COLOR_FORMAT_RGB565);

  const size_t row_bytes = static_cast<size_t>(width_) * 2u;
  size_t buf_bytes = row_bytes * 20u;
  if (max_buf_bytes > 0 && buf_bytes > max_buf_bytes) {
    const size_t rows = (max_buf_bytes / row_bytes) > 0 ? (max_buf_bytes / row_bytes) : 1u;
    buf_bytes = rows * row_bytes;
  }

  void* buf1 = heap_caps_malloc(buf_bytes, MALLOC_CAP_DMA);
  void* buf2 = heap_caps_malloc(buf_bytes, MALLOC_CAP_DMA);
  if (!buf1 || !buf2) {
    return false;
  }
  lv_display_set_buffers(disp, buf1, buf2, buf_bytes, LV_DISPLAY_RENDER_MODE_PARTIAL);

  lv_indev_t* indev = lv_indev_create();
  lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER);
  lv_indev_set_read_cb(indev, lvTouchCb);
  lv_indev_set_user_data(indev, this);

  return true;
}

void PanelDriver::setBacklight(uint8_t percent) {
  if (percent == 0) {
    analogWrite(PIN_TFT_BL, 0);
    digitalWrite(PIN_TFT_BL, LOW);
  } else if (percent >= 100) {
    analogWrite(PIN_TFT_BL, 255);
  } else {
    analogWrite(PIN_TFT_BL, (static_cast<uint16_t>(percent) * 255u) / 100u);
  }
}

void PanelDriver::waitFlush() {
  if (dma_busy_ && tft_spi_ != nullptr) {
    spi_transaction_t* rtrans = nullptr;
    spi_device_get_trans_result(tft_spi_, &rtrans, portMAX_DELAY);
    dma_busy_ = false;
  }
}

void PanelDriver::sendCmd(uint8_t cmd) {
  waitFlush();
  spi_transaction_t t = {};
  t.length    = 8;
  t.flags     = SPI_TRANS_USE_TXDATA;
  t.tx_data[0] = cmd;
  t.user      = nullptr; // DC = 0
  spi_device_polling_transmit(tft_spi_, &t);
}

void PanelDriver::sendData(const uint8_t* data, size_t len) {
  if (len == 0) return;
  waitFlush();
  spi_transaction_t t = {};
  t.length    = len * 8u;
  t.tx_buffer = data;
  t.user      = reinterpret_cast<void*>(1); // DC = 1
  spi_device_polling_transmit(tft_spi_, &t);
}

void PanelDriver::sendData8(uint8_t val) {
  waitFlush();
  spi_transaction_t t = {};
  t.length     = 8;
  t.flags      = SPI_TRANS_USE_TXDATA;
  t.tx_data[0] = val;
  t.user       = reinterpret_cast<void*>(1);
  spi_device_polling_transmit(tft_spi_, &t);
}

void PanelDriver::initSt7796() {
  sendCmd(0x01); // SWRESET
  delay(120);
  sendCmd(0x11); // SLPOUT
  delay(120);

  sendCmd(0xF0); sendData8(0xC3);
  sendCmd(0xF0); sendData8(0x96);

  sendCmd(0x36); sendData8(MADCTL_BGR);
  sendCmd(0x3A); sendData8(0x55); // 16-bit RGB565

  sendCmd(0xB4); sendData8(0x01);
  {
    const uint8_t d[] = {0x80, 0x02, 0x3B};
    sendCmd(0xB6); sendData(d, sizeof(d));
  }
  {
    const uint8_t d[] = {0x40, 0x8A, 0x00, 0x00, 0x29, 0x19, 0xA5, 0x33};
    sendCmd(0xE8); sendData(d, sizeof(d));
  }
  sendCmd(0xC1); sendData8(0x06);
  sendCmd(0xC2); sendData8(0xA7);
  sendCmd(0xC5); sendData8(0x18);
  delay(120);

  {
    const uint8_t d[] = {0xF0, 0x09, 0x0B, 0x06, 0x04, 0x15, 0x2F,
                         0x54, 0x42, 0x3C, 0x17, 0x14, 0x18, 0x1B};
    sendCmd(0xE0); sendData(d, sizeof(d));
  }
  {
    const uint8_t d[] = {0xE0, 0x09, 0x0B, 0x06, 0x04, 0x03, 0x2B,
                         0x43, 0x42, 0x3B, 0x16, 0x14, 0x17, 0x1B};
    sendCmd(0xE1); sendData(d, sizeof(d));
  }
  delay(120);

  sendCmd(0xF0); sendData8(0x3C);
  sendCmd(0xF0); sendData8(0x69);
  delay(120);

  sendCmd(0x29); // DISPON
  delay(20);
}

void PanelDriver::applyRotation(uint8_t rotation) {
  rotation_ = rotation & 0x03;
  uint8_t madctl = MADCTL_BGR;
  switch (rotation_) {
    case 0:
      madctl |= MADCTL_MX;
      width_  = NATIVE_W;
      height_ = NATIVE_H;
      break;
    case 1:
      madctl |= MADCTL_MV;
      width_  = NATIVE_H;
      height_ = NATIVE_W;
      break;
    case 2:
      madctl |= MADCTL_MY;
      width_  = NATIVE_W;
      height_ = NATIVE_H;
      break;
    case 3:
      madctl |= MADCTL_MV | MADCTL_MX | MADCTL_MY;
      width_  = NATIVE_H;
      height_ = NATIVE_W;
      break;
  }
  sendCmd(0x36);
  sendData8(madctl);
}

void PanelDriver::setAddrWindow(int16_t x0, int16_t y0, int16_t x1, int16_t y1) {
  waitFlush();
  spi_transaction_t t = {};

  // CASET (0x2A)
  sendCmd(0x2A);
  t = {};
  t.length     = 32;
  t.flags      = SPI_TRANS_USE_TXDATA;
  t.tx_data[0] = static_cast<uint8_t>(x0 >> 8);
  t.tx_data[1] = static_cast<uint8_t>(x0 & 0xFF);
  t.tx_data[2] = static_cast<uint8_t>(x1 >> 8);
  t.tx_data[3] = static_cast<uint8_t>(x1 & 0xFF);
  t.user       = reinterpret_cast<void*>(1);
  spi_device_polling_transmit(tft_spi_, &t);

  // RASET (0x2B)
  sendCmd(0x2B);
  t = {};
  t.length     = 32;
  t.flags      = SPI_TRANS_USE_TXDATA;
  t.tx_data[0] = static_cast<uint8_t>(y0 >> 8);
  t.tx_data[1] = static_cast<uint8_t>(y0 & 0xFF);
  t.tx_data[2] = static_cast<uint8_t>(y1 >> 8);
  t.tx_data[3] = static_cast<uint8_t>(y1 & 0xFF);
  t.user       = reinterpret_cast<void*>(1);
  spi_device_polling_transmit(tft_spi_, &t);

  // RAMWR (0x2C)
  sendCmd(0x2C);
}

void PanelDriver::flushRegion(int16_t x1, int16_t y1, int16_t x2, int16_t y2, uint16_t* pixels) {
  if (!tft_spi_ || !pixels) return;
  const size_t count = static_cast<size_t>(x2 - x1 + 1) * static_cast<size_t>(y2 - y1 + 1);

  // Byte-swap little-endian LVGL RGB565 into big-endian ST7796 wire order
  for (size_t i = 0; i < count; ++i) {
    pixels[i] = __builtin_bswap16(pixels[i]);
  }

  waitFlush();
  setAddrWindow(x1, y1, x2, y2);

  dma_trans_ = {};
  dma_trans_.length    = count * 16u;
  dma_trans_.tx_buffer = pixels;
  dma_trans_.user      = reinterpret_cast<void*>(1);
  if (spi_device_queue_trans(tft_spi_, &dma_trans_, portMAX_DELAY) == ESP_OK) {
    dma_busy_ = true;
  }
}

void PanelDriver::fillBlack() {
  if (!tft_spi_) return;
  waitFlush();
  uint16_t* row = static_cast<uint16_t*>(heap_caps_malloc(static_cast<size_t>(width_) * 2u, MALLOC_CAP_DMA));
  if (!row) return;
  memset(row, 0, static_cast<size_t>(width_) * 2u);
  setAddrWindow(0, 0, width_ - 1, height_ - 1);
  for (int16_t y = 0; y < height_; ++y) {
    sendData(reinterpret_cast<const uint8_t*>(row), static_cast<size_t>(width_) * 2u);
  }
  heap_caps_free(row);
}

uint16_t PanelDriver::readXptChannel(uint8_t cmd) {
  spi_transaction_t t = {};
  t.flags      = SPI_TRANS_USE_TXDATA | SPI_TRANS_USE_RXDATA;
  t.length     = 24;
  t.tx_data[0] = cmd;
  if (spi_device_polling_transmit(touch_spi_, &t) != ESP_OK) {
    return 0;
  }
  return static_cast<uint16_t>(((t.rx_data[1] << 8) | t.rx_data[2]) >> 3) & 0x0FFFu;
}

uint16_t PanelDriver::readXptMedian(uint8_t cmd) {
  static constexpr int SAMPLES = 5;
  uint16_t buf[SAMPLES];
  (void)readXptChannel(cmd); // settling read
  for (int i = 0; i < SAMPLES; ++i) {
    buf[i] = readXptChannel(cmd);
  }
  for (int i = 1; i < SAMPLES; ++i) {
    const uint16_t v = buf[i];
    int j = i - 1;
    while (j >= 0 && buf[j] > v) {
      buf[j + 1] = buf[j];
      --j;
    }
    buf[j + 1] = v;
  }
  return buf[SAMPLES / 2];
}

bool PanelDriver::readTouch(int16_t& out_x, int16_t& out_y) {
  if (!touch_spi_ || digitalRead(PIN_TOUCH_IRQ) != LOW) {
    return false;
  }

  // Serialize shared SPI2 bus with any in-flight display DMA
  waitFlush();

  const uint16_t raw_x = readXptMedian(XPT_CMD_X);
  const uint16_t raw_y = readXptMedian(XPT_CMD_Y);
  const uint16_t z1    = readXptChannel(XPT_CMD_Z1);
  const uint16_t z2    = readXptChannel(XPT_CMD_Z2);

  if (digitalRead(PIN_TOUCH_IRQ) != LOW || z1 < 40 || (z2 > z1 && (z2 - z1) > 3800)) {
    return false;
  }

  const long W = NATIVE_W - 1; // 319
  const long H = NATIVE_H - 1; // 479

  long px = map(constrain(static_cast<long>(raw_x), static_cast<long>(x_min_), static_cast<long>(x_max_)),
                x_min_, x_max_, 0, W);
  long py = map(constrain(static_cast<long>(raw_y), static_cast<long>(y_min_), static_cast<long>(y_max_)),
                y_min_, y_max_, 0, H);

  // ESP32-035 HW-951 physical touch axes both run opposite the ST7796 panel axes
  px = W - px;
  py = H - py;

  switch (rotation_) {
    case 0: out_x = static_cast<int16_t>(px);     out_y = static_cast<int16_t>(py);     break;
    case 1: out_x = static_cast<int16_t>(py);     out_y = static_cast<int16_t>(W - px); break;
    case 2: out_x = static_cast<int16_t>(W - px); out_y = static_cast<int16_t>(H - py); break;
    case 3: out_x = static_cast<int16_t>(H - py); out_y = static_cast<int16_t>(px);     break;
  }
  return true;
}

uint32_t PanelDriver::lvTickCb() {
  return millis();
}

void PanelDriver::lvFlushCb(lv_display_t* disp, const lv_area_t* area, uint8_t* px_map) {
  auto* self = static_cast<PanelDriver*>(lv_display_get_user_data(disp));
  self->flushRegion(
      static_cast<int16_t>(area->x1),
      static_cast<int16_t>(area->y1),
      static_cast<int16_t>(area->x2),
      static_cast<int16_t>(area->y2),
      reinterpret_cast<uint16_t*>(px_map));
  // The DMA transaction uses LVGL's draw buffer. Do not release the buffer
  // back to LVGL until the SPI transfer has completed.
  self->waitFlush();
  lv_display_flush_ready(disp);
}

void PanelDriver::lvTouchCb(lv_indev_t* indev, lv_indev_data_t* data) {
  auto* self = static_cast<PanelDriver*>(lv_indev_get_user_data(indev));
  int16_t x = 0;
  int16_t y = 0;
  if (self->readTouch(x, y)) {
    data->point.x = x;
    data->point.y = y;
    data->state   = LV_INDEV_STATE_PRESSED;
  } else {
    data->state   = LV_INDEV_STATE_RELEASED;
  }
}

#include "DisplayHAL.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

using namespace CydConfig;

namespace {

// Automotive dark cockpit color palette (UI_SPECIFICATIONS.md Section 2)
static constexpr uint32_t COL_BG           = 0x090D16;
static constexpr uint32_t COL_PANEL        = 0x111827;
static constexpr uint32_t COL_HEADER       = 0x0F172A;
static constexpr uint32_t COL_BORDER       = 0x1E293B;
static constexpr uint32_t COL_TRACK        = 0x1E293B;
static constexpr uint32_t COL_TEXT_PRI     = 0xF8FAFC;
static constexpr uint32_t COL_TEXT_SEC     = 0x94A3B8;
static constexpr uint32_t COL_STALE        = 0x64748B;
static constexpr uint32_t COL_CYAN         = 0x06B6D4;
static constexpr uint32_t COL_GREEN        = 0x22C55E;
static constexpr uint32_t COL_AMBER        = 0xF59E0B;
static constexpr uint32_t COL_RED          = 0xEF4444;
static constexpr uint32_t COL_COOL_BLUE    = 0x38BDF8;

// Dashboard LVGL object handles (allocated once)
lv_obj_t* g_root_dash      = nullptr;
lv_obj_t* g_root_nav       = nullptr;
lv_obj_t* g_root_diag      = nullptr;
lv_obj_t* g_call_overlay   = nullptr;
lv_obj_t* g_nav_title      = nullptr;
lv_obj_t* g_nav_instruction = nullptr;
lv_obj_t* g_nav_distance   = nullptr;
lv_obj_t* g_nav_eta        = nullptr;
lv_obj_t* g_diag_text      = nullptr;
lv_obj_t* g_call_text      = nullptr;

void setScreenVisible(lv_obj_t* root, bool visible) {
  if (root == nullptr) return;
  lv_obj_set_hidden(root, !visible);
}

void screenButtonEvent(lv_event_t* event) {
  if (lv_event_get_code(event) != LV_EVENT_CLICKED) return;
  auto screen = static_cast<ClusterScreen>(reinterpret_cast<uintptr_t>(lv_event_get_user_data(event)));
  setScreenVisible(g_root_dash, screen == ClusterScreen::DASHBOARD);
  setScreenVisible(g_root_nav, screen == ClusterScreen::NAVIGATION);
  setScreenVisible(g_root_diag, screen == ClusterScreen::DIAGNOSTICS);
}

lv_obj_t* createScreenButton(lv_obj_t* parent, const char* text, int16_t x, ClusterScreen screen) {
  lv_obj_t* button = lv_button_create(parent);
  lv_obj_set_size(button, 70, 24);
  lv_obj_set_pos(button, x, 3);
  lv_obj_add_event_cb(button, screenButtonEvent, LV_EVENT_CLICKED,
                      reinterpret_cast<void*>(static_cast<uintptr_t>(screen)));
  lv_obj_t* label = lv_label_create(button);
  lv_label_set_text(label, text);
  lv_obj_center(label);
  return button;
}

// Header widgets
lv_obj_t* g_lbl_status     = nullptr;
lv_obj_t* g_lbl_ble        = nullptr;
lv_obj_t* g_lbl_uart       = nullptr;

// Speedometer (left half)
lv_obj_t* g_arc_speed      = nullptr;
lv_obj_t* g_scale_speed    = nullptr;
lv_obj_t* g_needle_speed   = nullptr;
lv_obj_t* g_lbl_speed_val  = nullptr;
lv_obj_t* g_lbl_speed_warn = nullptr;

// RPM dial (upper-right)
lv_obj_t* g_arc_rpm        = nullptr;
lv_obj_t* g_scale_rpm      = nullptr;
lv_obj_t* g_needle_rpm     = nullptr;
lv_obj_t* g_lbl_rpm_val    = nullptr;
lv_obj_t* g_lbl_rpm_warn   = nullptr;

// Fuel dial (lower-right)
lv_obj_t* g_arc_fuel       = nullptr;
lv_obj_t* g_scale_fuel     = nullptr;
lv_obj_t* g_needle_fuel    = nullptr;
lv_obj_t* g_lbl_fuel_val   = nullptr;
lv_obj_t* g_lbl_fuel_warn  = nullptr;

// Horizontal bars (bottom)
lv_obj_t* g_bar_batt       = nullptr;
lv_obj_t* g_lbl_batt_val   = nullptr;
lv_obj_t* g_bar_temp       = nullptr;
lv_obj_t* g_lbl_temp_val   = nullptr;

lv_style_t g_style_speed_red_sec;
lv_style_t g_style_rpm_red_sec;
lv_style_t g_style_fuel_low_sec;

lv_obj_t* createCard(lv_obj_t* parent, int16_t x, int16_t y, int16_t w, int16_t h) {
  lv_obj_t* card = lv_obj_create(parent);
  lv_obj_remove_flag(card, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_pos(card, x, y);
  lv_obj_set_size(card, w, h);
  lv_obj_set_style_bg_color(card, lv_color_hex(COL_PANEL), 0);
  lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
  lv_obj_set_style_border_color(card, lv_color_hex(COL_BORDER), 0);
  lv_obj_set_style_border_width(card, 1, 0);
  lv_obj_set_style_radius(card, 8, 0);
  lv_obj_set_style_pad_all(card, 0, 0);
  return card;
}

lv_obj_t* createStaticZoneArc(
    lv_obj_t* parent,
    int16_t size,
    uint16_t start_deg,
    uint16_t end_deg,
    int16_t width,
    uint32_t hex_color) {
  lv_obj_t* z = lv_arc_create(parent);
  lv_obj_set_size(z, size, size);
  lv_arc_set_bg_angles(z, start_deg, end_deg);
  lv_arc_set_angles(z, start_deg, end_deg);
  lv_obj_remove_style(z, nullptr, LV_PART_KNOB);
  lv_obj_remove_flag(z, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_style_arc_width(z, width, LV_PART_MAIN);
  lv_obj_set_style_arc_opa(z, LV_OPA_TRANSP, LV_PART_MAIN);
  lv_obj_set_style_arc_width(z, width, LV_PART_INDICATOR);
  lv_obj_set_style_arc_color(z, lv_color_hex(hex_color), LV_PART_INDICATOR);
  lv_obj_set_style_arc_rounded(z, false, LV_PART_INDICATOR);
  return z;
}

} // namespace

DisplayHAL::DisplayHAL()
    : initialized_(false),
      backlight_on_(false),
      cached_speed_tenth_(-1),
      cached_rpm_(-1),
      cached_fuel_tenth_(-1),
      cached_batt_tenth_(-1),
      cached_temp_tenth_(-1),
      cached_faults_(0xFFFFFFFFu),
      cached_stale_(false),
      cached_has_tel_(false),
      cached_ble_(false),
      cached_uart_status_(UartConnectionStatus::WAITING_FOR_DATA) {}

void DisplayHAL::begin() {
  if (!panel_.begin(CYD_ROTATION, LVGL_MAX_BUF_BYTES)) {
    Serial.println("Panel init failed");
    return;
  }
  panel_.setBacklight(0);
  backlight_on_ = false;

  buildDashboardUi();
  lv_refr_now(nullptr);
  panel_.waitFlush();
  initialized_ = true;
}

void DisplayHAL::buildDashboardUi() {
  lv_obj_t* scr = lv_screen_active();
  lv_obj_remove_flag(scr, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_bg_color(scr, lv_color_hex(COL_BG), 0);
  lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);

  g_root_dash = lv_obj_create(scr);
  lv_obj_remove_flag(g_root_dash, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_pos(g_root_dash, 0, 0);
  lv_obj_set_size(g_root_dash, SCREEN_WIDTH, SCREEN_HEIGHT);
  lv_obj_set_style_bg_opa(g_root_dash, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_width(g_root_dash, 0, 0);
  lv_obj_set_style_pad_all(g_root_dash, 0, 0);

  // -------------------------------------------------------------------------
  // 1. Top Status Bar (480 x 30)
  // -------------------------------------------------------------------------
  lv_obj_t* header = lv_obj_create(g_root_dash);
  lv_obj_remove_flag(header, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_pos(header, 0, 0);
  lv_obj_set_size(header, SCREEN_WIDTH, 30);
  lv_obj_set_style_bg_color(header, lv_color_hex(COL_HEADER), 0);
  lv_obj_set_style_bg_opa(header, LV_OPA_COVER, 0);
  lv_obj_set_style_border_width(header, 1, 0);
  lv_obj_set_style_border_side(header, LV_BORDER_SIDE_BOTTOM, 0);
  lv_obj_set_style_border_color(header, lv_color_hex(COL_BORDER), 0);
  lv_obj_set_style_radius(header, 0, 0);
  lv_obj_set_style_pad_all(header, 0, 0);

  lv_obj_t* brand = lv_label_create(header);
  lv_label_set_text(brand, "COCKPITSYNC");
  lv_obj_set_style_text_font(brand, &lv_font_montserrat_14, 0);
  lv_obj_set_style_text_color(brand, lv_color_hex(COL_TEXT_PRI), 0);
  lv_obj_align(brand, LV_ALIGN_LEFT_MID, 10, 0);

  g_lbl_status = lv_label_create(header);
  lv_label_set_text(g_lbl_status, "WAITING FOR DATA");
  lv_obj_set_style_text_font(g_lbl_status, &lv_font_montserrat_14, 0);
  lv_obj_set_style_text_color(g_lbl_status, lv_color_hex(COL_AMBER), 0);
  lv_obj_align(g_lbl_status, LV_ALIGN_CENTER, 8, 0);

  g_lbl_ble = lv_label_create(header);
  lv_label_set_text(g_lbl_ble, "BLE OFF");
  lv_obj_set_style_text_font(g_lbl_ble, &lv_font_montserrat_14, 0);
  lv_obj_set_style_text_color(g_lbl_ble, lv_color_hex(COL_STALE), 0);
  lv_obj_align(g_lbl_ble, LV_ALIGN_RIGHT_MID, -74, 0);

  g_lbl_uart = lv_label_create(header);
  lv_label_set_text(g_lbl_uart, "UART WAIT");
  lv_obj_set_style_text_font(g_lbl_uart, &lv_font_montserrat_14, 0);
  lv_obj_set_style_text_color(g_lbl_uart, lv_color_hex(COL_AMBER), 0);
  lv_obj_align(g_lbl_uart, LV_ALIGN_RIGHT_MID, -8, 0);

  // -------------------------------------------------------------------------
  // 2. Left Half — Large Analog Speedometer (0..200 km/h, warn > 140 km/h)
  // -------------------------------------------------------------------------
  lv_obj_t* spd_card = createCard(g_root_dash, 6, 34, 236, 206);

  lv_obj_t* spd_title = lv_label_create(spd_card);
  lv_label_set_text(spd_title, "SPEED");
  lv_obj_set_style_text_font(spd_title, &lv_font_montserrat_14, 0);
  lv_obj_set_style_text_color(spd_title, lv_color_hex(COL_TEXT_SEC), 0);
  lv_obj_align(spd_title, LV_ALIGN_TOP_MID, 0, 5);

  // Active speed arc (135 deg -> 405 deg = 270 deg sweep)
  g_arc_speed = lv_arc_create(spd_card);
  lv_obj_set_size(g_arc_speed, 182, 182);
  lv_obj_align(g_arc_speed, LV_ALIGN_CENTER, 0, 10);
  lv_arc_set_rotation(g_arc_speed, 135);
  lv_arc_set_bg_angles(g_arc_speed, 0, 270);
  lv_arc_set_range(g_arc_speed, 0, 200);
  lv_arc_set_value(g_arc_speed, 0);
  lv_obj_remove_style(g_arc_speed, nullptr, LV_PART_KNOB);
  lv_obj_remove_flag(g_arc_speed, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_style_arc_width(g_arc_speed, 10, LV_PART_MAIN);
  lv_obj_set_style_arc_color(g_arc_speed, lv_color_hex(COL_TRACK), LV_PART_MAIN);
  lv_obj_set_style_arc_width(g_arc_speed, 10, LV_PART_INDICATOR);
  lv_obj_set_style_arc_color(g_arc_speed, lv_color_hex(COL_CYAN), LV_PART_INDICATOR);

  // Outer high-speed warning zone marker (140..200 km/h => 135 + 189 = 324..405 deg)
  lv_obj_t* spd_warn_ring = createStaticZoneArc(spd_card, 188, 324, 405, 3, COL_RED);
  lv_obj_align(spd_warn_ring, LV_ALIGN_CENTER, 0, 10);

  // Inner tick scale & needle
  g_scale_speed = lv_scale_create(spd_card);
  lv_obj_set_size(g_scale_speed, 160, 160);
  lv_obj_align(g_scale_speed, LV_ALIGN_CENTER, 0, 10);
  lv_scale_set_mode(g_scale_speed, LV_SCALE_MODE_ROUND_INNER);
  lv_scale_set_range(g_scale_speed, 0, 200);
  lv_scale_set_angle_range(g_scale_speed, 270);
  lv_scale_set_rotation(g_scale_speed, 135);
  lv_scale_set_total_tick_count(g_scale_speed, 21);
  lv_scale_set_major_tick_every(g_scale_speed, 2);
  lv_scale_set_label_show(g_scale_speed, true);
  lv_obj_set_style_text_font(g_scale_speed, &lv_font_montserrat_14, LV_PART_INDICATOR);
  lv_obj_set_style_text_color(g_scale_speed, lv_color_hex(COL_TEXT_SEC), LV_PART_INDICATOR);
  lv_obj_set_style_line_color(g_scale_speed, lv_color_hex(COL_TEXT_SEC), LV_PART_INDICATOR);
  lv_obj_set_style_line_color(g_scale_speed, lv_color_hex(COL_BORDER), LV_PART_ITEMS);
  lv_obj_set_style_length(g_scale_speed, 8, LV_PART_INDICATOR);
  lv_obj_set_style_length(g_scale_speed, 4, LV_PART_ITEMS);

  lv_style_init(&g_style_speed_red_sec);
  lv_style_set_line_color(&g_style_speed_red_sec, lv_color_hex(COL_RED));
  lv_style_set_text_color(&g_style_speed_red_sec, lv_color_hex(COL_RED));
  lv_scale_section_t* spd_sec = lv_scale_add_section(g_scale_speed);
  lv_scale_set_section_range(g_scale_speed, spd_sec, 140, 200);
  lv_scale_set_section_style_indicator(g_scale_speed, spd_sec, &g_style_speed_red_sec);
  lv_scale_set_section_style_items(g_scale_speed, spd_sec, &g_style_speed_red_sec);

  g_needle_speed = lv_line_create(g_scale_speed);
  lv_obj_set_style_line_width(g_needle_speed, 3, 0);
  lv_obj_set_style_line_rounded(g_needle_speed, true, 0);
  lv_obj_set_style_line_color(g_needle_speed, lv_color_hex(COL_TEXT_PRI), 0);
  lv_scale_set_line_needle_value(g_scale_speed, g_needle_speed, 58, 0);

  lv_obj_t* spd_hub = lv_obj_create(spd_card);
  lv_obj_set_size(spd_hub, 10, 10);
  lv_obj_align(spd_hub, LV_ALIGN_CENTER, 0, 10);
  lv_obj_set_style_radius(spd_hub, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_color(spd_hub, lv_color_hex(COL_CYAN), 0);
  lv_obj_set_style_border_width(spd_hub, 0, 0);

  g_lbl_speed_val = lv_label_create(spd_card);
  lv_label_set_text(g_lbl_speed_val, "--");
  lv_obj_set_style_text_font(g_lbl_speed_val, &lv_font_montserrat_32, 0);
  lv_obj_set_style_text_color(g_lbl_speed_val, lv_color_hex(COL_STALE), 0);
  lv_obj_align(g_lbl_speed_val, LV_ALIGN_CENTER, 0, 44);

  lv_obj_t* spd_unit = lv_label_create(spd_card);
  lv_label_set_text(spd_unit, "km/h");
  lv_obj_set_style_text_font(spd_unit, &lv_font_montserrat_14, 0);
  lv_obj_set_style_text_color(spd_unit, lv_color_hex(COL_TEXT_SEC), 0);
  lv_obj_align(spd_unit, LV_ALIGN_CENTER, 0, 70);

  g_lbl_speed_warn = lv_label_create(spd_card);
  lv_label_set_text(g_lbl_speed_warn, LV_SYMBOL_WARNING " >140 HIGH");
  lv_obj_set_style_text_font(g_lbl_speed_warn, &lv_font_montserrat_14, 0);
  lv_obj_set_style_text_color(g_lbl_speed_warn, lv_color_hex(COL_RED), 0);
  lv_obj_align(g_lbl_speed_warn, LV_ALIGN_BOTTOM_MID, 0, -4);
  lv_obj_set_hidden(g_lbl_speed_warn, true);

  // -------------------------------------------------------------------------
  // 3. Upper-Right — Analog RPM Dial (0..8000 RPM, warn > 7000)
  // -------------------------------------------------------------------------
  lv_obj_t* rpm_card = createCard(g_root_dash, 248, 34, 226, 101);

  g_arc_rpm = lv_arc_create(rpm_card);
  lv_obj_set_size(g_arc_rpm, 86, 86);
  lv_obj_align(g_arc_rpm, LV_ALIGN_LEFT_MID, 10, 2);
  lv_arc_set_rotation(g_arc_rpm, 145);
  lv_arc_set_bg_angles(g_arc_rpm, 0, 250);
  lv_arc_set_range(g_arc_rpm, 0, 8000);
  lv_arc_set_value(g_arc_rpm, 0);
  lv_obj_remove_style(g_arc_rpm, nullptr, LV_PART_KNOB);
  lv_obj_remove_flag(g_arc_rpm, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_style_arc_width(g_arc_rpm, 7, LV_PART_MAIN);
  lv_obj_set_style_arc_color(g_arc_rpm, lv_color_hex(COL_TRACK), LV_PART_MAIN);
  lv_obj_set_style_arc_width(g_arc_rpm, 7, LV_PART_INDICATOR);
  lv_obj_set_style_arc_color(g_arc_rpm, lv_color_hex(COL_CYAN), LV_PART_INDICATOR);

  // Redline zone 7000..8000 => 145 + (7/8)*250 = 364..395 deg
  lv_obj_t* rpm_warn_ring = createStaticZoneArc(rpm_card, 92, 364, 395, 3, COL_RED);
  lv_obj_align(rpm_warn_ring, LV_ALIGN_LEFT_MID, 7, 2);

  g_scale_rpm = lv_scale_create(rpm_card);
  lv_obj_set_size(g_scale_rpm, 72, 72);
  lv_obj_align(g_scale_rpm, LV_ALIGN_LEFT_MID, 17, 2);
  lv_scale_set_mode(g_scale_rpm, LV_SCALE_MODE_ROUND_INNER);
  lv_scale_set_range(g_scale_rpm, 0, 8000);
  lv_scale_set_angle_range(g_scale_rpm, 250);
  lv_scale_set_rotation(g_scale_rpm, 145);
  lv_scale_set_total_tick_count(g_scale_rpm, 9);
  lv_scale_set_major_tick_every(g_scale_rpm, 2);
  lv_scale_set_label_show(g_scale_rpm, false);
  lv_obj_set_style_line_color(g_scale_rpm, lv_color_hex(COL_TEXT_SEC), LV_PART_INDICATOR);
  lv_obj_set_style_line_color(g_scale_rpm, lv_color_hex(COL_BORDER), LV_PART_ITEMS);
  lv_obj_set_style_length(g_scale_rpm, 6, LV_PART_INDICATOR);
  lv_obj_set_style_length(g_scale_rpm, 3, LV_PART_ITEMS);

  lv_style_init(&g_style_rpm_red_sec);
  lv_style_set_line_color(&g_style_rpm_red_sec, lv_color_hex(COL_RED));
  lv_scale_section_t* rpm_sec = lv_scale_add_section(g_scale_rpm);
  lv_scale_set_section_range(g_scale_rpm, rpm_sec, 7000, 8000);
  lv_scale_set_section_style_indicator(g_scale_rpm, rpm_sec, &g_style_rpm_red_sec);
  lv_scale_set_section_style_items(g_scale_rpm, rpm_sec, &g_style_rpm_red_sec);

  g_needle_rpm = lv_line_create(g_scale_rpm);
  lv_obj_set_style_line_width(g_needle_rpm, 2, 0);
  lv_obj_set_style_line_rounded(g_needle_rpm, true, 0);
  lv_obj_set_style_line_color(g_needle_rpm, lv_color_hex(COL_TEXT_PRI), 0);
  lv_scale_set_line_needle_value(g_scale_rpm, g_needle_rpm, 28, 0);

  lv_obj_t* rpm_title = lv_label_create(rpm_card);
  lv_label_set_text(rpm_title, "RPM");
  lv_obj_set_style_text_font(rpm_title, &lv_font_montserrat_14, 0);
  lv_obj_set_style_text_color(rpm_title, lv_color_hex(COL_TEXT_SEC), 0);
  lv_obj_set_pos(rpm_title, 108, 12);

  g_lbl_rpm_val = lv_label_create(rpm_card);
  lv_label_set_text(g_lbl_rpm_val, "----");
  lv_obj_set_style_text_font(g_lbl_rpm_val, &lv_font_montserrat_20, 0);
  lv_obj_set_style_text_color(g_lbl_rpm_val, lv_color_hex(COL_STALE), 0);
  lv_obj_set_pos(g_lbl_rpm_val, 108, 32);

  g_lbl_rpm_warn = lv_label_create(rpm_card);
  lv_label_set_text(g_lbl_rpm_warn, LV_SYMBOL_WARNING " HIGH RPM");
  lv_obj_set_style_text_font(g_lbl_rpm_warn, &lv_font_montserrat_14, 0);
  lv_obj_set_style_text_color(g_lbl_rpm_warn, lv_color_hex(COL_RED), 0);
  lv_obj_set_pos(g_lbl_rpm_warn, 108, 72);
  lv_obj_set_hidden(g_lbl_rpm_warn, true);

  // -------------------------------------------------------------------------
  // 4. Lower-Right — Analog Fuel Dial (0..100%, warn <= 10%)
  // -------------------------------------------------------------------------
  lv_obj_t* fuel_card = createCard(g_root_dash, 248, 139, 226, 101);

  g_arc_fuel = lv_arc_create(fuel_card);
  lv_obj_set_size(g_arc_fuel, 86, 86);
  lv_obj_align(g_arc_fuel, LV_ALIGN_LEFT_MID, 10, 2);
  lv_arc_set_rotation(g_arc_fuel, 145);
  lv_arc_set_bg_angles(g_arc_fuel, 0, 250);
  lv_arc_set_range(g_arc_fuel, 0, 100);
  lv_arc_set_value(g_arc_fuel, 0);
  lv_obj_remove_style(g_arc_fuel, nullptr, LV_PART_KNOB);
  lv_obj_remove_flag(g_arc_fuel, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_style_arc_width(g_arc_fuel, 7, LV_PART_MAIN);
  lv_obj_set_style_arc_color(g_arc_fuel, lv_color_hex(COL_TRACK), LV_PART_MAIN);
  lv_obj_set_style_arc_width(g_arc_fuel, 7, LV_PART_INDICATOR);
  lv_obj_set_style_arc_color(g_arc_fuel, lv_color_hex(COL_GREEN), LV_PART_INDICATOR);

  // Low-fuel zone 0..10% => 145..170 deg
  lv_obj_t* fuel_warn_ring = createStaticZoneArc(fuel_card, 92, 145, 170, 3, COL_RED);
  lv_obj_align(fuel_warn_ring, LV_ALIGN_LEFT_MID, 7, 2);

  g_scale_fuel = lv_scale_create(fuel_card);
  lv_obj_set_size(g_scale_fuel, 72, 72);
  lv_obj_align(g_scale_fuel, LV_ALIGN_LEFT_MID, 17, 2);
  lv_scale_set_mode(g_scale_fuel, LV_SCALE_MODE_ROUND_INNER);
  lv_scale_set_range(g_scale_fuel, 0, 100);
  lv_scale_set_angle_range(g_scale_fuel, 250);
  lv_scale_set_rotation(g_scale_fuel, 145);
  lv_scale_set_total_tick_count(g_scale_fuel, 11);
  lv_scale_set_major_tick_every(g_scale_fuel, 5);
  lv_scale_set_label_show(g_scale_fuel, false);
  lv_obj_set_style_line_color(g_scale_fuel, lv_color_hex(COL_TEXT_SEC), LV_PART_INDICATOR);
  lv_obj_set_style_line_color(g_scale_fuel, lv_color_hex(COL_BORDER), LV_PART_ITEMS);
  lv_obj_set_style_length(g_scale_fuel, 6, LV_PART_INDICATOR);
  lv_obj_set_style_length(g_scale_fuel, 3, LV_PART_ITEMS);

  lv_style_init(&g_style_fuel_low_sec);
  lv_style_set_line_color(&g_style_fuel_low_sec, lv_color_hex(COL_RED));
  lv_scale_section_t* fuel_sec = lv_scale_add_section(g_scale_fuel);
  lv_scale_set_section_range(g_scale_fuel, fuel_sec, 0, 10);
  lv_scale_set_section_style_indicator(g_scale_fuel, fuel_sec, &g_style_fuel_low_sec);
  lv_scale_set_section_style_items(g_scale_fuel, fuel_sec, &g_style_fuel_low_sec);

  g_needle_fuel = lv_line_create(g_scale_fuel);
  lv_obj_set_style_line_width(g_needle_fuel, 2, 0);
  lv_obj_set_style_line_rounded(g_needle_fuel, true, 0);
  lv_obj_set_style_line_color(g_needle_fuel, lv_color_hex(COL_TEXT_PRI), 0);
  lv_scale_set_line_needle_value(g_scale_fuel, g_needle_fuel, 28, 0);

  lv_obj_t* fuel_title = lv_label_create(fuel_card);
  lv_label_set_text(fuel_title, "FUEL");
  lv_obj_set_style_text_font(fuel_title, &lv_font_montserrat_14, 0);
  lv_obj_set_style_text_color(fuel_title, lv_color_hex(COL_TEXT_SEC), 0);
  lv_obj_set_pos(fuel_title, 108, 12);

  g_lbl_fuel_val = lv_label_create(fuel_card);
  lv_label_set_text(g_lbl_fuel_val, "--%");
  lv_obj_set_style_text_font(g_lbl_fuel_val, &lv_font_montserrat_20, 0);
  lv_obj_set_style_text_color(g_lbl_fuel_val, lv_color_hex(COL_STALE), 0);
  lv_obj_set_pos(g_lbl_fuel_val, 108, 32);

  g_lbl_fuel_warn = lv_label_create(fuel_card);
  lv_label_set_text(g_lbl_fuel_warn, LV_SYMBOL_WARNING " LOW FUEL");
  lv_obj_set_style_text_font(g_lbl_fuel_warn, &lv_font_montserrat_14, 0);
  lv_obj_set_style_text_color(g_lbl_fuel_warn, lv_color_hex(COL_RED), 0);
  lv_obj_set_pos(g_lbl_fuel_warn, 108, 72);
  lv_obj_set_hidden(g_lbl_fuel_warn, true);

  // -------------------------------------------------------------------------
  // 5. Bottom Bars — Battery Voltage (0..18.0 V) & Engine Temp (0..130 C)
  // -------------------------------------------------------------------------
  lv_obj_t* batt_card = createCard(g_root_dash, 6, 245, 468, 33);

  lv_obj_t* batt_lbl = lv_label_create(batt_card);
  lv_label_set_text(batt_lbl, LV_SYMBOL_BATTERY_FULL " BATTERY");
  lv_obj_set_style_text_font(batt_lbl, &lv_font_montserrat_14, 0);
  lv_obj_set_style_text_color(batt_lbl, lv_color_hex(COL_TEXT_PRI), 0);
  lv_obj_align(batt_lbl, LV_ALIGN_LEFT_MID, 10, 0);

  g_bar_batt = lv_bar_create(batt_card);
  lv_obj_set_size(g_bar_batt, 224, 14);
  lv_obj_align(g_bar_batt, LV_ALIGN_LEFT_MID, 112, 0);
  lv_bar_set_range(g_bar_batt, 0, 180);
  lv_bar_set_value(g_bar_batt, 0, LV_ANIM_OFF);
  lv_obj_set_style_bg_color(g_bar_batt, lv_color_hex(COL_TRACK), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(g_bar_batt, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_bg_color(g_bar_batt, lv_color_hex(COL_GREEN), LV_PART_INDICATOR);
  lv_obj_set_style_radius(g_bar_batt, 4, LV_PART_MAIN);
  lv_obj_set_style_radius(g_bar_batt, 4, LV_PART_INDICATOR);

  g_lbl_batt_val = lv_label_create(batt_card);
  lv_label_set_text(g_lbl_batt_val, "--.- V");
  lv_obj_set_style_text_font(g_lbl_batt_val, &lv_font_montserrat_14, 0);
  lv_obj_set_style_text_color(g_lbl_batt_val, lv_color_hex(COL_STALE), 0);
  lv_obj_align(g_lbl_batt_val, LV_ALIGN_RIGHT_MID, -10, 0);

  lv_obj_t* temp_card = createCard(g_root_dash, 6, 282, 468, 33);

  lv_obj_t* temp_lbl = lv_label_create(temp_card);
  lv_label_set_text(temp_lbl, "ENGINE TEMP");
  lv_obj_set_style_text_font(temp_lbl, &lv_font_montserrat_14, 0);
  lv_obj_set_style_text_color(temp_lbl, lv_color_hex(COL_TEXT_PRI), 0);
  lv_obj_align(temp_lbl, LV_ALIGN_LEFT_MID, 10, 0);

  g_bar_temp = lv_bar_create(temp_card);
  lv_obj_set_size(g_bar_temp, 224, 14);
  lv_obj_align(g_bar_temp, LV_ALIGN_LEFT_MID, 112, 0);
  lv_bar_set_range(g_bar_temp, 0, 130);
  lv_bar_set_value(g_bar_temp, 0, LV_ANIM_OFF);
  lv_obj_set_style_bg_color(g_bar_temp, lv_color_hex(COL_TRACK), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(g_bar_temp, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_bg_color(g_bar_temp, lv_color_hex(COL_GREEN), LV_PART_INDICATOR);
  lv_obj_set_style_radius(g_bar_temp, 4, LV_PART_MAIN);
  lv_obj_set_style_radius(g_bar_temp, 4, LV_PART_INDICATOR);

  g_lbl_temp_val = lv_label_create(temp_card);
  lv_label_set_text(g_lbl_temp_val, "--- C");
  lv_obj_set_style_text_font(g_lbl_temp_val, &lv_font_montserrat_14, 0);
  lv_obj_set_style_text_color(g_lbl_temp_val, lv_color_hex(COL_STALE), 0);
  lv_obj_align(g_lbl_temp_val, LV_ALIGN_RIGHT_MID, -10, 0);

  createScreenButton(header, "DASH", 250, ClusterScreen::DASHBOARD);
  createScreenButton(header, "NAV", 322, ClusterScreen::NAVIGATION);
  createScreenButton(header, "DIAG", 394, ClusterScreen::DIAGNOSTICS);

  buildNavigationUi();
  buildDiagnosticsUi();
  buildCallOverlay();
}

void DisplayHAL::buildNavigationUi() {
  g_root_nav = lv_obj_create(lv_screen_active());
  lv_obj_set_size(g_root_nav, SCREEN_WIDTH, SCREEN_HEIGHT);
  lv_obj_set_style_bg_color(g_root_nav, lv_color_hex(COL_BG), 0);
  lv_obj_set_style_bg_opa(g_root_nav, LV_OPA_COVER, 0);
  lv_obj_set_style_border_width(g_root_nav, 0, 0);
  lv_obj_set_style_pad_all(g_root_nav, 12, 0);
  lv_obj_set_hidden(g_root_nav, true);

  lv_obj_t* title = lv_label_create(g_root_nav);
  lv_label_set_text(title, "NAVIGATION");
  lv_obj_set_style_text_font(title, &lv_font_montserrat_20, 0);
  lv_obj_set_style_text_color(title, lv_color_hex(COL_TEXT_PRI), 0);
  lv_obj_align(title, LV_ALIGN_TOP_LEFT, 0, 0);

  g_nav_title = lv_label_create(g_root_nav);
  lv_label_set_text(g_nav_title, "Navigation unavailable");
  lv_obj_set_style_text_font(g_nav_title, &lv_font_montserrat_32, 0);
  lv_obj_set_style_text_color(g_nav_title, lv_color_hex(COL_CYAN), 0);
  lv_obj_align(g_nav_title, LV_ALIGN_CENTER, 0, -40);

  g_nav_instruction = lv_label_create(g_root_nav);
  lv_label_set_long_mode(g_nav_instruction, LV_LABEL_LONG_WRAP);
  lv_obj_set_width(g_nav_instruction, 440);
  lv_obj_set_style_text_font(g_nav_instruction, &lv_font_montserrat_20, 0);
  lv_obj_set_style_text_color(g_nav_instruction, lv_color_hex(COL_TEXT_PRI), 0);
  lv_obj_align(g_nav_instruction, LV_ALIGN_CENTER, 0, 10);

  g_nav_distance = lv_label_create(g_root_nav);
  g_nav_eta = lv_label_create(g_root_nav);
  lv_obj_set_style_text_font(g_nav_distance, &lv_font_montserrat_20, 0);
  lv_obj_set_style_text_font(g_nav_eta, &lv_font_montserrat_20, 0);
  lv_obj_set_style_text_color(g_nav_distance, lv_color_hex(COL_TEXT_SEC), 0);
  lv_obj_set_style_text_color(g_nav_eta, lv_color_hex(COL_TEXT_SEC), 0);
  lv_obj_align(g_nav_distance, LV_ALIGN_BOTTOM_LEFT, 0, -20);
  lv_obj_align(g_nav_eta, LV_ALIGN_BOTTOM_RIGHT, 0, -20);
  createScreenButton(g_root_nav, "DASH", 250, ClusterScreen::DASHBOARD);
  createScreenButton(g_root_nav, "NAV", 322, ClusterScreen::NAVIGATION);
  createScreenButton(g_root_nav, "DIAG", 394, ClusterScreen::DIAGNOSTICS);
}

void DisplayHAL::buildDiagnosticsUi() {
  g_root_diag = lv_obj_create(lv_screen_active());
  lv_obj_set_size(g_root_diag, SCREEN_WIDTH, SCREEN_HEIGHT);
  lv_obj_set_style_bg_color(g_root_diag, lv_color_hex(COL_BG), 0);
  lv_obj_set_style_bg_opa(g_root_diag, LV_OPA_COVER, 0);
  lv_obj_set_style_border_width(g_root_diag, 0, 0);
  lv_obj_set_style_pad_all(g_root_diag, 12, 0);
  lv_obj_set_hidden(g_root_diag, true);

  lv_obj_t* title = lv_label_create(g_root_diag);
  lv_label_set_text(title, "DIAGNOSTICS");
  lv_obj_set_style_text_font(title, &lv_font_montserrat_20, 0);
  lv_obj_set_style_text_color(title, lv_color_hex(COL_TEXT_PRI), 0);
  lv_obj_align(title, LV_ALIGN_TOP_LEFT, 0, 0);

  g_diag_text = lv_label_create(g_root_diag);
  lv_obj_set_style_text_font(g_diag_text, &lv_font_montserrat_14, 0);
  lv_obj_set_style_text_color(g_diag_text, lv_color_hex(COL_TEXT_PRI), 0);
  lv_obj_align(g_diag_text, LV_ALIGN_TOP_LEFT, 0, 42);
  createScreenButton(g_root_diag, "DASH", 250, ClusterScreen::DASHBOARD);
  createScreenButton(g_root_diag, "NAV", 322, ClusterScreen::NAVIGATION);
  createScreenButton(g_root_diag, "DIAG", 394, ClusterScreen::DIAGNOSTICS);
}

void DisplayHAL::buildCallOverlay() {
  g_call_overlay = lv_obj_create(lv_screen_active());
  lv_obj_set_size(g_call_overlay, 440, 180);
  lv_obj_center(g_call_overlay);
  lv_obj_set_style_bg_color(g_call_overlay, lv_color_hex(COL_HEADER), 0);
  lv_obj_set_style_bg_opa(g_call_overlay, LV_OPA_COVER, 0);
  lv_obj_set_style_border_color(g_call_overlay, lv_color_hex(COL_RED), 0);
  lv_obj_set_style_border_width(g_call_overlay, 2, 0);
  lv_obj_set_hidden(g_call_overlay, true);

  g_call_text = lv_label_create(g_call_overlay);
  lv_obj_set_style_text_font(g_call_text, &lv_font_montserrat_20, 0);
  lv_obj_set_style_text_color(g_call_text, lv_color_hex(COL_TEXT_PRI), 0);
  lv_obj_align(g_call_text, LV_ALIGN_TOP_MID, 0, 15);
}

void DisplayHAL::update(DisplayState& state) {
  if (!initialized_) {
    return;
  }

  applyIgnitionGate(state);

  // While ignition is OFF, backlight stays 0% and LVGL rendering stays idle
  if (!state.ignition_on) {
    return;
  }

  if (state.dirty_status) {
    syncStatusHeader(state, false);
    state.dirty_status = false;
  }

  if (state.dirty_telemetry || (state.telemetry_stale != cached_stale_)) {
    syncTelemetryWidgets(state, false);
    syncDiagnostics(state);
    state.dirty_telemetry = false;
  }

  if (state.dirty_nav) {
    syncNavigation(state);
    state.dirty_nav = false;
  }
  if (state.dirty_call) {
    syncCall(state);
    state.dirty_call = false;
  }

  lv_timer_handler();
}

void DisplayHAL::syncNavigation(const DisplayState& state) {
  if (!g_nav_title) return;
  lv_label_set_text(g_nav_title, state.nav.available && state.nav.active
                                 ? state.nav.direction
                                 : "NAVIGATION UNAVAILABLE");
  lv_label_set_text(g_nav_instruction, state.nav.available && state.nav.active
                                      ? state.nav.instruction
                                      : "Enable Google Maps notification access");
  lv_label_set_text_fmt(g_nav_distance, "Distance: %s", state.nav.distance);
  lv_label_set_text_fmt(g_nav_eta, "ETA: %s", state.nav.eta);
}

void DisplayHAL::syncDiagnostics(const DisplayState& state) {
  if (!g_diag_text) return;
  lv_label_set_text_fmt(
      g_diag_text,
      "Speed: %.1f km/h\nBattery: %.1f V\nFuel: %.1f %%\nRPM: %.0f\nTemp: %.1f C\n\nADC: %u  %u  %u  %u  %u\nFaults: 0x%08lX",
      state.speed_kmh, state.battery_voltage, state.fuel_percent, state.rpm,
      state.engine_temp_c, state.raw_adc[0], state.raw_adc[1], state.raw_adc[2],
      state.raw_adc[3], state.raw_adc[4], static_cast<unsigned long>(state.fault_flags));
}

void DisplayHAL::syncCall(const DisplayState& state) {
  if (!g_call_overlay || !g_call_text) return;
  const bool visible = strcmp(state.call.state, "INCOMING") == 0;
  if (visible) {
    lv_label_set_text_fmt(g_call_text, "INCOMING CALL\n%s\n%s",
                          state.call.caller_name[0] ? state.call.caller_name : "Unknown caller",
                          state.call.caller_number[0] ? state.call.caller_number : "Number unavailable");
    lv_obj_clear_flag(g_call_overlay, LV_OBJ_FLAG_HIDDEN);
  } else {
    lv_obj_set_hidden(g_call_overlay, true);
  }
}

void DisplayHAL::applyIgnitionGate(DisplayState& state) {
  if (!state.ignition_on) {
    if (backlight_on_) {
      panel_.setBacklight(0);
      backlight_on_ = false;
    }
    state.dirty_ignition = false;
    return;
  }

  if (!backlight_on_) {
    // Render latest authoritative state into panel RAM BEFORE illuminating backlight
    syncStatusHeader(state, true);
    syncTelemetryWidgets(state, true);
    state.dirty_status    = false;
    state.dirty_telemetry = false;
    state.dirty_ignition  = false;
    lv_refr_now(nullptr);
    panel_.waitFlush();
    panel_.setBacklight(100);
    backlight_on_ = true;
  } else {
    state.dirty_ignition = false;
  }
}

void DisplayHAL::syncStatusHeader(const DisplayState& state, bool force) {
  if (force || state.ble_connected != cached_ble_) {
    cached_ble_ = state.ble_connected;
    lv_label_set_text(g_lbl_ble, state.ble_connected ? "BLE ON" : "BLE OFF");
    lv_obj_set_style_text_color(
        g_lbl_ble,
        lv_color_hex(state.ble_connected ? COL_GREEN : COL_STALE),
        0);
  }

  if (force || state.uart_status != cached_uart_status_) {
    cached_uart_status_ = state.uart_status;
    const char* utxt = "UART WAIT";
    uint32_t ucol    = COL_AMBER;
    if (state.uart_status == UartConnectionStatus::CONNECTED) {
      utxt = "UART OK";
      ucol = COL_GREEN;
    } else if (state.uart_status == UartConnectionStatus::STALE_DATA) {
      utxt = "UART STALE";
      ucol = COL_RED;
    } else if (state.uart_status == UartConnectionStatus::DISCONNECTED) {
      utxt = "UART LOST";
      ucol = COL_RED;
    }
    lv_label_set_text(g_lbl_uart, utxt);
    lv_obj_set_style_text_color(g_lbl_uart, lv_color_hex(ucol), 0);
  }

  // Primary status / active fault banner in top center
  const char* st_txt = "CONNECTED";
  uint32_t    st_col = COL_GREEN;

  if (state.uart_status == UartConnectionStatus::WAITING_FOR_DATA) {
    st_txt = "WAITING FOR DATA";
    st_col = COL_AMBER;
  } else if (state.uart_status == UartConnectionStatus::DISCONNECTED) {
    st_txt = LV_SYMBOL_WARNING " UART DISCONNECTED";
    st_col = COL_RED;
  } else if (state.telemetry_stale || state.uart_status == UartConnectionStatus::STALE_DATA) {
    st_txt = LV_SYMBOL_WARNING " STALE DATA";
    st_col = COL_RED;
  } else if (state.fault_flags & FAULT_SENSOR_FAULT) {
    st_txt = LV_SYMBOL_WARNING " SENSOR FAULT";
    st_col = COL_RED;
  } else if (state.fault_flags & (FAULT_SPEED_HIGH | FAULT_BATTERY_LOW | FAULT_BATTERY_HIGH |
                                  FAULT_FUEL_LOW | FAULT_RPM_HIGH | FAULT_ENGINE_TEMP_HIGH)) {
    st_txt = LV_SYMBOL_WARNING " CHECK WARNINGS";
    st_col = COL_AMBER;
  }

  lv_label_set_text(g_lbl_status, st_txt);
  lv_obj_set_style_text_color(g_lbl_status, lv_color_hex(st_col), 0);
}

void DisplayHAL::syncTelemetryWidgets(const DisplayState& state, bool force) {
  const bool has_tel      = state.has_received_telemetry;
  const bool is_stale     = state.telemetry_stale || !has_tel;
  const uint32_t faults   = state.fault_flags;
  const bool state_change = force || (is_stale != cached_stale_) ||
                            (has_tel != cached_has_tel_) || (faults != cached_faults_);

  if (state_change) {
    syncStatusHeader(state, false);
  }

  const int32_t spd_tenth  = static_cast<int32_t>(roundf(state.speed_kmh * 10.0f));
  const int32_t rpm_int    = static_cast<int32_t>(roundf(state.rpm));
  const int32_t fuel_tenth = static_cast<int32_t>(roundf(state.fuel_percent * 10.0f));
  const int32_t batt_tenth = static_cast<int32_t>(roundf(state.battery_voltage * 10.0f));
  const int32_t temp_tenth = static_cast<int32_t>(roundf(state.engine_temp_c * 10.0f));

  // 1. Speedometer
  if (state_change || spd_tenth != cached_speed_tenth_) {
    cached_speed_tenth_ = spd_tenth;
    const int32_t spd_i = (spd_tenth + 5) / 10;
    const bool warn_spd = (!is_stale) && ((faults & FAULT_SPEED_HIGH) != 0u);

    if (has_tel) {
      lv_arc_set_value(g_arc_speed, spd_i);
      lv_scale_set_line_needle_value(g_scale_speed, g_needle_speed, 58, spd_i);
      char buf[16];
      snprintf(buf, sizeof(buf), "%ld", static_cast<long>(spd_i));
      lv_label_set_text(g_lbl_speed_val, buf);
    } else {
      lv_label_set_text(g_lbl_speed_val, "--");
    }

    const uint32_t spd_col = is_stale ? COL_STALE : (warn_spd ? COL_RED : COL_CYAN);
    const uint32_t txt_col = is_stale ? COL_STALE : (warn_spd ? COL_RED : COL_TEXT_PRI);
    lv_obj_set_style_arc_color(g_arc_speed, lv_color_hex(spd_col), LV_PART_INDICATOR);
    lv_obj_set_style_text_color(g_lbl_speed_val, lv_color_hex(txt_col), 0);
    lv_obj_set_style_line_color(g_needle_speed, lv_color_hex(txt_col), 0);

    if (warn_spd) {
      lv_obj_set_hidden(g_lbl_speed_warn, false);
    } else {
      lv_obj_set_hidden(g_lbl_speed_warn, true);
    }
  }

  // 2. RPM Dial
  if (state_change || rpm_int != cached_rpm_) {
    cached_rpm_ = rpm_int;
    const bool warn_rpm = (!is_stale) && ((faults & FAULT_RPM_HIGH) != 0u);

    if (has_tel) {
      lv_arc_set_value(g_arc_rpm, rpm_int);
      lv_scale_set_line_needle_value(g_scale_rpm, g_needle_rpm, 28, rpm_int);
      char buf[16];
      snprintf(buf, sizeof(buf), "%ld", static_cast<long>(rpm_int));
      lv_label_set_text(g_lbl_rpm_val, buf);
    } else {
      lv_label_set_text(g_lbl_rpm_val, "----");
    }

    const uint32_t arc_col = is_stale ? COL_STALE
        : (warn_rpm ? COL_RED : (rpm_int >= 6000 ? COL_AMBER : COL_CYAN));
    const uint32_t txt_col = is_stale ? COL_STALE : (warn_rpm ? COL_RED : COL_TEXT_PRI);
    lv_obj_set_style_arc_color(g_arc_rpm, lv_color_hex(arc_col), LV_PART_INDICATOR);
    lv_obj_set_style_text_color(g_lbl_rpm_val, lv_color_hex(txt_col), 0);

    if (warn_rpm) {
      lv_obj_set_hidden(g_lbl_rpm_warn, false);
    } else {
      lv_obj_set_hidden(g_lbl_rpm_warn, true);
    }
  }

  // 3. Fuel Dial
  if (state_change || fuel_tenth != cached_fuel_tenth_) {
    cached_fuel_tenth_ = fuel_tenth;
    const int32_t fuel_i = (fuel_tenth + 5) / 10;
    const bool warn_fuel = (!is_stale) && ((faults & FAULT_FUEL_LOW) != 0u);

    if (has_tel) {
      lv_arc_set_value(g_arc_fuel, fuel_i);
      lv_scale_set_line_needle_value(g_scale_fuel, g_needle_fuel, 28, fuel_i);
      char buf[16];
      snprintf(buf, sizeof(buf), "%ld%%", static_cast<long>(fuel_i));
      lv_label_set_text(g_lbl_fuel_val, buf);
    } else {
      lv_label_set_text(g_lbl_fuel_val, "--%");
    }

    const uint32_t arc_col = is_stale ? COL_STALE : (warn_fuel ? COL_RED : COL_GREEN);
    const uint32_t txt_col = is_stale ? COL_STALE : (warn_fuel ? COL_RED : COL_TEXT_PRI);
    lv_obj_set_style_arc_color(g_arc_fuel, lv_color_hex(arc_col), LV_PART_INDICATOR);
    lv_obj_set_style_text_color(g_lbl_fuel_val, lv_color_hex(txt_col), 0);

    if (warn_fuel) {
      lv_obj_set_hidden(g_lbl_fuel_warn, false);
    } else {
      lv_obj_set_hidden(g_lbl_fuel_warn, true);
    }
  }

  // 4. Battery Voltage Bar (0.0 - 18.0 V, 1 decimal place)
  if (state_change || batt_tenth != cached_batt_tenth_) {
    cached_batt_tenth_ = batt_tenth;
    const bool warn_low  = (!is_stale) && ((faults & FAULT_BATTERY_LOW) != 0u);
    const bool warn_high = (!is_stale) && ((faults & FAULT_BATTERY_HIGH) != 0u);
    const bool warn_batt = warn_low || warn_high;

    if (has_tel) {
      lv_bar_set_value(g_bar_batt, batt_tenth, LV_ANIM_OFF);
      char buf[28];
      if (warn_low) {
        snprintf(buf, sizeof(buf), LV_SYMBOL_WARNING " LOW %.1f V", state.battery_voltage);
      } else if (warn_high) {
        snprintf(buf, sizeof(buf), LV_SYMBOL_WARNING " HIGH %.1f V", state.battery_voltage);
      } else {
        snprintf(buf, sizeof(buf), "%.1f V", state.battery_voltage);
      }
      lv_label_set_text(g_lbl_batt_val, buf);
    } else {
      lv_label_set_text(g_lbl_batt_val, "--.- V");
    }

    const uint32_t bcol = is_stale ? COL_STALE : (warn_batt ? COL_RED : COL_GREEN);
    const uint32_t tcol = is_stale ? COL_STALE : (warn_batt ? COL_RED : COL_TEXT_PRI);
    lv_obj_set_style_bg_color(g_bar_batt, lv_color_hex(bcol), LV_PART_INDICATOR);
    lv_obj_set_style_text_color(g_lbl_batt_val, lv_color_hex(tcol), 0);
  }

  // 5. Engine Temperature Bar (0 - 130 C)
  if (state_change || temp_tenth != cached_temp_tenth_) {
    cached_temp_tenth_ = temp_tenth;
    const int32_t temp_i = (temp_tenth + 5) / 10;
    const bool warn_tmp  = (!is_stale) && ((faults & FAULT_ENGINE_TEMP_HIGH) != 0u);

    if (has_tel) {
      lv_bar_set_value(g_bar_temp, temp_i, LV_ANIM_OFF);
      char buf[28];
      if (warn_tmp) {
        snprintf(buf, sizeof(buf), LV_SYMBOL_WARNING " HIGH %.0f\xC2\xB0" "C", state.engine_temp_c);
      } else {
        snprintf(buf, sizeof(buf), "%.0f\xC2\xB0" "C", state.engine_temp_c);
      }
      lv_label_set_text(g_lbl_temp_val, buf);
    } else {
      lv_label_set_text(g_lbl_temp_val, "---\xC2\xB0" "C");
    }

    uint32_t bcol = COL_GREEN;
    if (is_stale) {
      bcol = COL_STALE;
    } else if (warn_tmp) {
      bcol = COL_RED;
    } else if (state.engine_temp_c >= 100.0f) {
      bcol = COL_AMBER;
    } else if (state.engine_temp_c < 75.0f) {
      bcol = COL_COOL_BLUE;
    }
    const uint32_t tcol = is_stale ? COL_STALE : (warn_tmp ? COL_RED : COL_TEXT_PRI);
    lv_obj_set_style_bg_color(g_bar_temp, lv_color_hex(bcol), LV_PART_INDICATOR);
    lv_obj_set_style_text_color(g_lbl_temp_val, lv_color_hex(tcol), 0);
  }

  cached_faults_  = faults;
  cached_stale_   = is_stale;
  cached_has_tel_ = has_tel;
}

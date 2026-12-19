#include "Protocol.h"

#include <ctype.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace Protocol {

// ---------------------------------------------------------------------------
// FrameLineBuffer
// ---------------------------------------------------------------------------

FrameLineBuffer::FrameLineBuffer()
    : len_(0), ready_len_(0), overflowing_(false) {
  buf_[0] = '\0';
}

void FrameLineBuffer::reset() {
  len_         = 0;
  ready_len_   = 0;
  overflowing_ = false;
  buf_[0]      = '\0';
}

FrameFeedResult FrameLineBuffer::feedByte(char c) {
  if (c == '\r') {
    return FrameFeedResult::NONE;
  }

  if (c == '\n') {
    if (overflowing_) {
      overflowing_ = false;
      len_         = 0;
      ready_len_   = 0;
      buf_[0]      = '\0';
      return FrameFeedResult::ERR_OVERLONG;
    }
    if (len_ == 0) {
      return FrameFeedResult::NONE;
    }
    buf_[len_] = '\0';
    ready_len_ = len_;
    len_       = 0;
    return FrameFeedResult::FRAME_READY;
  }

  if (overflowing_) {
    return FrameFeedResult::NONE;
  }

  if (len_ >= MAX_UART_FRAME_LEN) {
    overflowing_ = true;
    len_         = 0;
    buf_[0]      = '\0';
    return FrameFeedResult::NONE;
  }

  buf_[len_++] = c;
  return FrameFeedResult::NONE;
}

// ---------------------------------------------------------------------------
// SequenceValidator
// ---------------------------------------------------------------------------

SequenceValidator::SequenceValidator()
    : initialized_(false),
      last_seq_(0),
      last_sender_ts_(0),
      last_local_rx_ms_(0) {}

void SequenceValidator::reset() {
  initialized_      = false;
  last_seq_         = 0;
  last_sender_ts_   = 0;
  last_local_rx_ms_ = 0;
}

SequenceCheckResult SequenceValidator::validateAndAdvance(
    uint32_t seq,
    uint32_t sender_ts,
    uint32_t local_now_ms) {

  if (seq == 0) {
    return SequenceCheckResult::ERR_ZERO_SEQ;
  }

  if (!initialized_) {
    initialized_      = true;
    last_seq_         = seq;
    last_sender_ts_   = sender_ts;
    last_local_rx_ms_ = local_now_ms;
    return SequenceCheckResult::ACCEPTED;
  }

  if (seq > last_seq_) {
    last_seq_         = seq;
    last_sender_ts_   = sender_ts;
    last_local_rx_ms_ = local_now_ms;
    return SequenceCheckResult::ACCEPTED;
  }

  // Exact duplicate check first (prevents seq=1 duplicate from falsely matching reboot heuristic)
  if (seq == last_seq_ && sender_ts == last_sender_ts_) {
    return SequenceCheckResult::ERR_DUPLICATE;
  }

  // Peer reboot detection: sender restarted seq at 1..5 AND either sender uptime dropped
  // or link was quiet for >= 1000 ms before seq restarted at 1.
  const bool uptime_reset = (seq <= 5u) && (sender_ts < last_sender_ts_);
  const bool quiet_reboot = (seq == 1u) && ((local_now_ms - last_local_rx_ms_) >= 1000u);
  if (uptime_reset || quiet_reboot) {
    last_seq_         = seq;
    last_sender_ts_   = sender_ts;
    last_local_rx_ms_ = local_now_ms;
    return SequenceCheckResult::PEER_RESET_RESYNC;
  }

  if (seq == last_seq_) {
    return SequenceCheckResult::ERR_DUPLICATE;
  }
  return SequenceCheckResult::ERR_STALE;
}

// ---------------------------------------------------------------------------
// Enum / Fault Name Helpers
// ---------------------------------------------------------------------------

const char* screenToString(ClusterScreen screen) {
  switch (screen) {
    case ClusterScreen::DASHBOARD:   return "dashboard";
    case ClusterScreen::NAVIGATION:  return "navigation";
    case ClusterScreen::DIAGNOSTICS: return "diagnostics";
    default:                         return "dashboard";
  }
}

bool stringToScreen(const char* str, ClusterScreen& out_screen) {
  if (str == nullptr) return false;
  if (strcmp(str, "dashboard") == 0) {
    out_screen = ClusterScreen::DASHBOARD;
    return true;
  }
  if (strcmp(str, "navigation") == 0) {
    out_screen = ClusterScreen::NAVIGATION;
    return true;
  }
  if (strcmp(str, "diagnostics") == 0) {
    out_screen = ClusterScreen::DIAGNOSTICS;
    return true;
  }
  return false;
}

uint32_t faultNameToBit(const char* name) {
  if (name == nullptr) return FAULT_NONE;
  if (strcmp(name, "SPEED_HIGH") == 0)        return FAULT_SPEED_HIGH;
  if (strcmp(name, "BATTERY_LOW") == 0)       return FAULT_BATTERY_LOW;
  if (strcmp(name, "BATTERY_HIGH") == 0)      return FAULT_BATTERY_HIGH;
  if (strcmp(name, "FUEL_LOW") == 0)          return FAULT_FUEL_LOW;
  if (strcmp(name, "RPM_HIGH") == 0)          return FAULT_RPM_HIGH;
  if (strcmp(name, "ENGINE_TEMP_HIGH") == 0)  return FAULT_ENGINE_TEMP_HIGH;
  if (strcmp(name, "SENSOR_FAULT") == 0)      return FAULT_SENSOR_FAULT;
  if (strcmp(name, "UART_DISCONNECTED") == 0) return FAULT_UART_STALE;
  if (strcmp(name, "BLE_DISCONNECTED") == 0)  return FAULT_BLE_DISCONNECTED;
  return FAULT_NONE;
}

const char* faultBitToName(uint32_t single_bit) {
  switch (single_bit) {
    case FAULT_SPEED_HIGH:       return "SPEED_HIGH";
    case FAULT_BATTERY_LOW:      return "BATTERY_LOW";
    case FAULT_BATTERY_HIGH:     return "BATTERY_HIGH";
    case FAULT_FUEL_LOW:         return "FUEL_LOW";
    case FAULT_RPM_HIGH:         return "RPM_HIGH";
    case FAULT_ENGINE_TEMP_HIGH: return "ENGINE_TEMP_HIGH";
    case FAULT_SENSOR_FAULT:     return "SENSOR_FAULT";
    case FAULT_UART_STALE:       return "UART_DISCONNECTED";
    case FAULT_BLE_DISCONNECTED: return "BLE_DISCONNECTED";
    default:                     return nullptr;
  }
}

// ---------------------------------------------------------------------------
// Safe Bounded JSON Writer
// ---------------------------------------------------------------------------

namespace {

class JsonWriter {
public:
  JsonWriter(char* buf, size_t cap)
      : buf_(buf), cap_(cap), pos_(0), failed_(cap == 0 || buf == nullptr) {
    if (!failed_) {
      buf_[0] = '\0';
    }
  }

  void putChar(char c) {
    if (failed_ || (pos_ + 1 >= cap_)) {
      failed_ = true;
      return;
    }
    buf_[pos_++] = c;
    buf_[pos_]   = '\0';
  }

  void putRaw(const char* s) {
    if (failed_ || s == nullptr) return;
    while (*s != '\0') {
      putChar(*s++);
    }
  }

  void putFmt(const char* fmt, ...) {
    if (failed_) return;
    va_list args;
    va_start(args, fmt);
    const int n = vsnprintf(buf_ + pos_, cap_ - pos_, fmt, args);
    va_end(args);
    if (n < 0 || static_cast<size_t>(n) >= (cap_ - pos_)) {
      failed_ = true;
      if (cap_ > 0) buf_[0] = '\0';
      return;
    }
    pos_ += static_cast<size_t>(n);
  }

  void putEscapedString(const char* s) {
    putChar('"');
    if (s != nullptr) {
      while (*s != '\0') {
        const unsigned char uc = static_cast<unsigned char>(*s++);
        switch (uc) {
          case '"':  putRaw("\\\""); break;
          case '\\': putRaw("\\\\"); break;
          case '\n': putRaw("\\n");  break;
          case '\r': putRaw("\\r");  break;
          case '\t': putRaw("\\t");  break;
          default:
            if (uc >= 0x20u) {
              putChar(static_cast<char>(uc));
            }
            break;
        }
      }
    }
    putChar('"');
  }

  size_t finishLine() {
    putChar('\n');
    if (failed_ || pos_ > (MAX_UART_FRAME_LEN + 1)) {
      if (cap_ > 0 && buf_ != nullptr) buf_[0] = '\0';
      return 0;
    }
    return pos_;
  }

private:
  char*  buf_;
  size_t cap_;
  size_t pos_;
  bool   failed_;
};

} // namespace

// ---------------------------------------------------------------------------
// Encoders
// ---------------------------------------------------------------------------

size_t encodeTelemetry(
    char* out, size_t out_size,
    uint32_t seq, uint32_t ts,
    const TelemetryFrame& tf) {

  JsonWriter w(out, out_size);
  w.putFmt(
      "{\"type\":\"telemetry\",\"seq\":%lu,\"ts\":%lu,\"ign\":%d,\"ble\":%d,"
      "\"fuel\":%.1f,\"battery_v\":%.1f,\"speed_kmh\":%.1f,\"rpm\":%.1f,\"engine_temp_c\":%.1f",
      static_cast<unsigned long>(seq),
      static_cast<unsigned long>(ts),
      tf.ignition_on ? 1 : 0,
      tf.ble_connected ? 1 : 0,
      tf.fuel_percent,
      tf.battery_voltage,
      tf.speed_kmh,
      tf.rpm,
      tf.engine_temp_c);

  if (tf.has_raw_adc) {
    w.putFmt(
        ",\"raw\":[%u,%u,%u,%u,%u]",
        tf.raw_adc[0], tf.raw_adc[1], tf.raw_adc[2], tf.raw_adc[3], tf.raw_adc[4]);
  }

  w.putRaw(",\"faults\":[");
  static const uint32_t kFaultBits[] = {
      FAULT_SPEED_HIGH,
      FAULT_BATTERY_LOW,
      FAULT_BATTERY_HIGH,
      FAULT_FUEL_LOW,
      FAULT_RPM_HIGH,
      FAULT_ENGINE_TEMP_HIGH,
      FAULT_SENSOR_FAULT
  };
  bool first = true;
  for (size_t i = 0; i < (sizeof(kFaultBits) / sizeof(kFaultBits[0])); ++i) {
    if ((tf.fault_flags & kFaultBits[i]) != 0u) {
      const char* fname = faultBitToName(kFaultBits[i]);
      if (fname != nullptr) {
        if (!first) w.putChar(',');
        w.putEscapedString(fname);
        first = false;
      }
    }
  }
  w.putRaw("]}");
  return w.finishLine();
}

size_t encodeIgnition(
    char* out, size_t out_size,
    uint32_t seq, uint32_t ts,
    bool ignition_on) {

  JsonWriter w(out, out_size);
  w.putFmt(
      "{\"type\":\"ignition\",\"seq\":%lu,\"ts\":%lu,\"state\":\"%s\"}",
      static_cast<unsigned long>(seq),
      static_cast<unsigned long>(ts),
      ignition_on ? "ON" : "OFF");
  return w.finishLine();
}

size_t encodeNav(
    char* out, size_t out_size,
    uint32_t seq, uint32_t ts,
    const NavigationData& nav) {

  JsonWriter w(out, out_size);
  w.putFmt(
      "{\"type\":\"nav\",\"seq\":%lu,\"ts\":%lu,\"active\":%d,\"avail\":%d,\"dir\":",
      static_cast<unsigned long>(seq),
      static_cast<unsigned long>(ts),
      nav.active ? 1 : 0,
      nav.available ? 1 : 0);
  w.putEscapedString(nav.direction);
  w.putRaw(",\"dist\":");
  w.putEscapedString(nav.distance);
  w.putRaw(",\"eta\":");
  w.putEscapedString(nav.eta);
  w.putRaw(",\"rem\":");
  w.putEscapedString(nav.remaining);
  w.putRaw(",\"instr\":");
  w.putEscapedString(nav.instruction);
  w.putChar('}');
  return w.finishLine();
}

size_t encodeCall(
    char* out, size_t out_size,
    uint32_t seq, uint32_t ts,
    const CallData& call) {

  JsonWriter w(out, out_size);
  w.putFmt(
      "{\"type\":\"call\",\"seq\":%lu,\"ts\":%lu,\"state\":",
      static_cast<unsigned long>(seq),
      static_cast<unsigned long>(ts));
  w.putEscapedString(call.state[0] != '\0' ? call.state : "NONE");
  w.putFmt(",\"ctrl\":%d,\"name\":", call.control_available ? 1 : 0);
  w.putEscapedString(call.caller_name);
  w.putRaw(",\"number\":");
  w.putEscapedString(call.caller_number);
  w.putChar('}');
  return w.finishLine();
}

size_t encodeUiScreenSelect(
    char* out, size_t out_size,
    uint32_t seq, uint32_t ts,
    ClusterScreen screen) {

  JsonWriter w(out, out_size);
  w.putFmt(
      "{\"type\":\"ui_event\",\"seq\":%lu,\"ts\":%lu,\"event\":\"screen_select\",\"screen\":",
      static_cast<unsigned long>(seq),
      static_cast<unsigned long>(ts));
  w.putEscapedString(screenToString(screen));
  w.putChar('}');
  return w.finishLine();
}

size_t encodeUiCallAction(
    char* out, size_t out_size,
    uint32_t seq, uint32_t ts,
    const char* action) {

  JsonWriter w(out, out_size);
  w.putFmt(
      "{\"type\":\"ui_event\",\"seq\":%lu,\"ts\":%lu,\"event\":\"call_action\",\"action\":",
      static_cast<unsigned long>(seq),
      static_cast<unsigned long>(ts));
  w.putEscapedString(action);
  w.putChar('}');
  return w.finishLine();
}

size_t encodeHeartbeat(
    char* out, size_t out_size,
    uint32_t seq, uint32_t ts,
    bool ignition_on,
    ClusterScreen screen) {

  JsonWriter w(out, out_size);
  w.putFmt(
      "{\"type\":\"heartbeat\",\"seq\":%lu,\"ts\":%lu,\"ign\":%d,\"screen\":",
      static_cast<unsigned long>(seq),
      static_cast<unsigned long>(ts),
      ignition_on ? 1 : 0);
  w.putEscapedString(screenToString(screen));
  w.putChar('}');
  return w.finishLine();
}

size_t encodeAck(
    char* out, size_t out_size,
    uint32_t seq, uint32_t ts,
    uint32_t ref_seq,
    const char* cmd,
    bool ok,
    const char* detail) {

  JsonWriter w(out, out_size);
  w.putFmt(
      "{\"type\":\"ack\",\"seq\":%lu,\"ts\":%lu,\"ref_seq\":%lu,\"cmd\":",
      static_cast<unsigned long>(seq),
      static_cast<unsigned long>(ts),
      static_cast<unsigned long>(ref_seq));
  w.putEscapedString(cmd);
  w.putFmt(",\"ok\":%d,\"detail\":", ok ? 1 : 0);
  w.putEscapedString(detail);
  w.putChar('}');
  return w.finishLine();
}

// ---------------------------------------------------------------------------
// Strict Zero-Allocation Recursive-Descent JSON Decoder
// ---------------------------------------------------------------------------

namespace {

void skipWs(const char*& p) {
  while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') {
    ++p;
  }
}

bool parseJsonString(const char*& p, char* out, size_t out_cap) {
  if (*p != '"') return false;
  ++p; // consume opening '"'

  size_t w = 0;
  while (*p != '\0') {
    const unsigned char c = static_cast<unsigned char>(*p++);
    if (c == '"') {
      if (out != nullptr && out_cap > 0) {
        out[w] = '\0';
      }
      return true;
    }
    if (c < 0x20u) {
      // Unescaped control character is illegal in RFC-8259
      return false;
    }
    char decoded = static_cast<char>(c);
    if (c == '\\') {
      const char esc = *p++;
      if (esc == '\0') return false;
      switch (esc) {
        case '"':  decoded = '"';  break;
        case '\\': decoded = '\\'; break;
        case '/':  decoded = '/';  break;
        case 'b':  decoded = '\b'; break;
        case 'f':  decoded = '\f'; break;
        case 'n':  decoded = '\n'; break;
        case 'r':  decoded = '\r'; break;
        case 't':  decoded = '\t'; break;
        case 'u': {
          // Validate 4 hex digits
          for (int i = 0; i < 4; ++i) {
            if (!isxdigit(static_cast<unsigned char>(p[i]))) return false;
          }
          p += 4;
          decoded = '?';
          break;
        }
        default:
          return false;
      }
    }
    if (out != nullptr && out_cap > 0 && (w + 1 < out_cap)) {
      out[w++] = decoded;
    }
  }
  return false; // Unterminated string
}

bool parseJsonNumber(const char*& p, double& out_val, bool& is_integer) {
  const char* start = p;
  is_integer = true;

  if (*p == '-') ++p;
  if (*p == '0') {
    ++p;
    if (isdigit(static_cast<unsigned char>(*p))) {
      return false; // Leading zeros prohibited by RFC-8259
    }
  } else if (isdigit(static_cast<unsigned char>(*p))) {
    while (isdigit(static_cast<unsigned char>(*p))) ++p;
  } else {
    return false;
  }

  if (*p == '.') {
    is_integer = false;
    ++p;
    if (!isdigit(static_cast<unsigned char>(*p))) return false;
    while (isdigit(static_cast<unsigned char>(*p))) ++p;
  }

  if (*p == 'e' || *p == 'E') {
    is_integer = false;
    ++p;
    if (*p == '+' || *p == '-') ++p;
    if (!isdigit(static_cast<unsigned char>(*p))) return false;
    while (isdigit(static_cast<unsigned char>(*p))) ++p;
  }

  char num_buf[48];
  const size_t nlen = static_cast<size_t>(p - start);
  if (nlen == 0 || nlen >= sizeof(num_buf)) return false;
  memcpy(num_buf, start, nlen);
  num_buf[nlen] = '\0';

  char* endptr = nullptr;
  out_val = strtod(num_buf, &endptr);
  if (endptr != num_buf + nlen || isnan(out_val) || isinf(out_val)) {
    return false;
  }
  return true;
}

bool parseBoolOrBit(const char*& p, bool& out_bool) {
  if (strncmp(p, "true", 4) == 0) {
    p += 4;
    out_bool = true;
    return true;
  }
  if (strncmp(p, "false", 5) == 0) {
    p += 5;
    out_bool = false;
    return true;
  }
  double v = 0.0;
  bool is_int = false;
  if (parseJsonNumber(p, v, is_int) && is_int) {
    if (v == 0.0) { out_bool = false; return true; }
    if (v == 1.0) { out_bool = true;  return true; }
  }
  return false;
}

bool skipUnknownJsonValue(const char*& p, int depth = 0) {
  if (depth > 8) return false;
  skipWs(p);
  if (*p == '"') {
    return parseJsonString(p, nullptr, 0);
  }
  if (*p == '{') {
    ++p;
    skipWs(p);
    if (*p == '}') { ++p; return true; }
    while (true) {
      skipWs(p);
      if (!parseJsonString(p, nullptr, 0)) return false;
      skipWs(p);
      if (*p != ':') return false;
      ++p;
      if (!skipUnknownJsonValue(p, depth + 1)) return false;
      skipWs(p);
      if (*p == '}') { ++p; return true; }
      if (*p != ',') return false;
      ++p;
    }
  }
  if (*p == '[') {
    ++p;
    skipWs(p);
    if (*p == ']') { ++p; return true; }
    while (true) {
      if (!skipUnknownJsonValue(p, depth + 1)) return false;
      skipWs(p);
      if (*p == ']') { ++p; return true; }
      if (*p != ',') return false;
      ++p;
    }
  }
  if (strncmp(p, "true", 4) == 0)  { p += 4; return true; }
  if (strncmp(p, "false", 5) == 0) { p += 5; return true; }
  if (strncmp(p, "null", 4) == 0)  { p += 4; return true; }
  double dummy = 0.0;
  bool is_int = false;
  return parseJsonNumber(p, dummy, is_int);
}

bool parseRawAdcArray(const char*& p, uint16_t out_raw[SENSOR_CHANNEL_COUNT], bool& valid_range) {
  valid_range = true;
  if (*p != '[') return false;
  ++p;
  for (uint8_t i = 0; i < SENSOR_CHANNEL_COUNT; ++i) {
    skipWs(p);
    double v = 0.0;
    bool is_int = false;
    if (!parseJsonNumber(p, v, is_int) || !is_int) {
      return false;
    }
    if (v < 0.0 || v > 4095.0) {
      valid_range = false;
    } else {
      out_raw[i] = static_cast<uint16_t>(v);
    }
    skipWs(p);
    if (i + 1 < SENSOR_CHANNEL_COUNT) {
      if (*p != ',') return false;
      ++p;
    }
  }
  skipWs(p);
  if (*p != ']') return false;
  ++p;
  return true;
}

bool parseFaultsArray(const char*& p, uint32_t& out_flags) {
  out_flags = FAULT_NONE;
  if (*p != '[') return false;
  ++p;
  skipWs(p);
  if (*p == ']') {
    ++p;
    return true;
  }
  while (true) {
    skipWs(p);
    char fname[32];
    if (!parseJsonString(p, fname, sizeof(fname))) {
      return false;
    }
    out_flags |= faultNameToBit(fname);
    skipWs(p);
    if (*p == ']') {
      ++p;
      return true;
    }
    if (*p != ',') return false;
    ++p;
  }
}

} // namespace

ParseResult decodeLine(const char* line, DecodedMessage& out_msg) {
  memset(&out_msg, 0, sizeof(DecodedMessage));
  strcpy(out_msg.call.state, "NONE");

  if (line == nullptr) {
    return ParseResult::ERR_EMPTY;
  }

  const char* p = line;
  skipWs(p);
  if (*p == '\0') {
    return ParseResult::ERR_EMPTY;
  }
  if (*p != '{') {
    return ParseResult::ERR_MALFORMED_JSON;
  }
  ++p; // consume '{'

  bool has_type = false;
  bool has_seq  = false;
  bool has_ts   = false;
  bool has_telemetry_fields = false;
  bool has_ign_state = false;
  bool has_ack_ok = false;
  bool has_ui_event = false;
  bool invalid_value = false;

  char type_str[24] = {0};

  skipWs(p);
  if (*p == '}') {
    return ParseResult::ERR_MISSING_FIELD;
  }

  while (true) {
    skipWs(p);
    char key[24];
    if (!parseJsonString(p, key, sizeof(key))) {
      return ParseResult::ERR_MALFORMED_JSON;
    }
    skipWs(p);
    if (*p != ':') {
      return ParseResult::ERR_MALFORMED_JSON;
    }
    ++p;
    skipWs(p);

    if (strcmp(key, "type") == 0) {
      if (!parseJsonString(p, type_str, sizeof(type_str))) return ParseResult::ERR_MALFORMED_JSON;
      has_type = true;
    } else if (strcmp(key, "seq") == 0) {
      double v = 0.0; bool is_int = false;
      if (!parseJsonNumber(p, v, is_int)) return ParseResult::ERR_MALFORMED_JSON;
      if (!is_int || v < 1.0 || v > 4294967295.0) invalid_value = true;
      else { out_msg.seq = static_cast<uint32_t>(v); has_seq = true; }
    } else if (strcmp(key, "ts") == 0 || strcmp(key, "timestamp_ms") == 0) {
      double v = 0.0; bool is_int = false;
      if (!parseJsonNumber(p, v, is_int)) return ParseResult::ERR_MALFORMED_JSON;
      if (!is_int || v < 0.0 || v > 4294967295.0) invalid_value = true;
      else { out_msg.ts = static_cast<uint32_t>(v); has_ts = true; }
    } else if (strcmp(key, "ign") == 0) {
      bool b = false;
      if (!parseBoolOrBit(p, b)) return ParseResult::ERR_MALFORMED_JSON;
      out_msg.telemetry.ignition_on = b;
      out_msg.heartbeat.ignition_on = b;
      out_msg.ignition_on           = b;
    } else if (strcmp(key, "ble") == 0) {
      bool b = false;
      if (!parseBoolOrBit(p, b)) return ParseResult::ERR_MALFORMED_JSON;
      out_msg.telemetry.ble_connected = b;
    } else if (strcmp(key, "fuel") == 0) {
      double v = 0.0; bool is_int = false;
      if (!parseJsonNumber(p, v, is_int)) return ParseResult::ERR_MALFORMED_JSON;
      if (v < 0.0 || v > 100.0) invalid_value = true;
      out_msg.telemetry.fuel_percent = static_cast<float>(v);
      has_telemetry_fields = true;
    } else if (strcmp(key, "battery_v") == 0) {
      double v = 0.0; bool is_int = false;
      if (!parseJsonNumber(p, v, is_int)) return ParseResult::ERR_MALFORMED_JSON;
      if (v < 0.0 || v > 18.0) invalid_value = true;
      out_msg.telemetry.battery_voltage = static_cast<float>(v);
      has_telemetry_fields = true;
    } else if (strcmp(key, "speed_kmh") == 0) {
      double v = 0.0; bool is_int = false;
      if (!parseJsonNumber(p, v, is_int)) return ParseResult::ERR_MALFORMED_JSON;
      if (v < 0.0 || v > 200.0) invalid_value = true;
      out_msg.telemetry.speed_kmh = static_cast<float>(v);
      has_telemetry_fields = true;
    } else if (strcmp(key, "rpm") == 0) {
      double v = 0.0; bool is_int = false;
      if (!parseJsonNumber(p, v, is_int)) return ParseResult::ERR_MALFORMED_JSON;
      if (v < 0.0 || v > 8000.0) invalid_value = true;
      out_msg.telemetry.rpm = static_cast<float>(v);
      has_telemetry_fields = true;
    } else if (strcmp(key, "engine_temp_c") == 0) {
      double v = 0.0; bool is_int = false;
      if (!parseJsonNumber(p, v, is_int)) return ParseResult::ERR_MALFORMED_JSON;
      if (v < 0.0 || v > 130.0) invalid_value = true;
      out_msg.telemetry.engine_temp_c = static_cast<float>(v);
      has_telemetry_fields = true;
    } else if (strcmp(key, "raw") == 0) {
      bool valid_raw = true;
      if (!parseRawAdcArray(p, out_msg.telemetry.raw_adc, valid_raw)) {
        return ParseResult::ERR_MALFORMED_JSON;
      }
      if (!valid_raw) invalid_value = true;
      out_msg.telemetry.has_raw_adc = true;
    } else if (strcmp(key, "faults") == 0) {
      if (!parseFaultsArray(p, out_msg.telemetry.fault_flags)) {
        return ParseResult::ERR_MALFORMED_JSON;
      }
    } else if (strcmp(key, "state") == 0) {
      char st[24];
      if (!parseJsonString(p, st, sizeof(st))) return ParseResult::ERR_MALFORMED_JSON;
      // Used by both "ignition" ("ON"/"OFF") and "call" ("INCOMING", etc.)
      if (strcmp(st, "ON") == 0) {
        out_msg.ignition_on = true;
        has_ign_state = true;
      } else if (strcmp(st, "OFF") == 0) {
        out_msg.ignition_on = false;
        has_ign_state = true;
      }
      strncpy(out_msg.call.state, st, sizeof(out_msg.call.state) - 1);
      out_msg.call.state[sizeof(out_msg.call.state) - 1] = '\0';
    } else if (strcmp(key, "active") == 0) {
      bool b = false;
      if (!parseBoolOrBit(p, b)) return ParseResult::ERR_MALFORMED_JSON;
      out_msg.nav.active = b;
    } else if (strcmp(key, "avail") == 0) {
      bool b = false;
      if (!parseBoolOrBit(p, b)) return ParseResult::ERR_MALFORMED_JSON;
      out_msg.nav.available = b;
    } else if (strcmp(key, "dir") == 0) {
      if (!parseJsonString(p, out_msg.nav.direction, sizeof(out_msg.nav.direction)))
        return ParseResult::ERR_MALFORMED_JSON;
    } else if (strcmp(key, "dist") == 0) {
      if (!parseJsonString(p, out_msg.nav.distance, sizeof(out_msg.nav.distance)))
        return ParseResult::ERR_MALFORMED_JSON;
    } else if (strcmp(key, "eta") == 0) {
      if (!parseJsonString(p, out_msg.nav.eta, sizeof(out_msg.nav.eta)))
        return ParseResult::ERR_MALFORMED_JSON;
    } else if (strcmp(key, "rem") == 0) {
      if (!parseJsonString(p, out_msg.nav.remaining, sizeof(out_msg.nav.remaining)))
        return ParseResult::ERR_MALFORMED_JSON;
    } else if (strcmp(key, "instr") == 0) {
      if (!parseJsonString(p, out_msg.nav.instruction, sizeof(out_msg.nav.instruction)))
        return ParseResult::ERR_MALFORMED_JSON;
    } else if (strcmp(key, "ctrl") == 0) {
      bool b = false;
      if (!parseBoolOrBit(p, b)) return ParseResult::ERR_MALFORMED_JSON;
      out_msg.call.control_available = b;
    } else if (strcmp(key, "name") == 0) {
      if (!parseJsonString(p, out_msg.call.caller_name, sizeof(out_msg.call.caller_name)))
        return ParseResult::ERR_MALFORMED_JSON;
    } else if (strcmp(key, "number") == 0) {
      if (!parseJsonString(p, out_msg.call.caller_number, sizeof(out_msg.call.caller_number)))
        return ParseResult::ERR_MALFORMED_JSON;
    } else if (strcmp(key, "event") == 0) {
      if (!parseJsonString(p, out_msg.ui_event.event, sizeof(out_msg.ui_event.event)))
        return ParseResult::ERR_MALFORMED_JSON;
      has_ui_event = true;
    } else if (strcmp(key, "screen") == 0) {
      char scr[24];
      if (!parseJsonString(p, scr, sizeof(scr))) return ParseResult::ERR_MALFORMED_JSON;
      strncpy(out_msg.ui_event.screen, scr, sizeof(out_msg.ui_event.screen) - 1);
      strncpy(out_msg.heartbeat.screen, scr, sizeof(out_msg.heartbeat.screen) - 1);
    } else if (strcmp(key, "action") == 0) {
      if (!parseJsonString(p, out_msg.ui_event.action, sizeof(out_msg.ui_event.action)))
        return ParseResult::ERR_MALFORMED_JSON;
    } else if (strcmp(key, "ref_seq") == 0) {
      double v = 0.0; bool is_int = false;
      if (!parseJsonNumber(p, v, is_int)) return ParseResult::ERR_MALFORMED_JSON;
      if (!is_int || v < 0.0 || v > 4294967295.0) invalid_value = true;
      else out_msg.ack.ref_seq = static_cast<uint32_t>(v);
    } else if (strcmp(key, "cmd") == 0) {
      if (!parseJsonString(p, out_msg.ack.cmd, sizeof(out_msg.ack.cmd)))
        return ParseResult::ERR_MALFORMED_JSON;
    } else if (strcmp(key, "ok") == 0) {
      bool b = false;
      if (!parseBoolOrBit(p, b)) return ParseResult::ERR_MALFORMED_JSON;
      out_msg.ack.ok = b;
      has_ack_ok = true;
    } else if (strcmp(key, "detail") == 0) {
      if (!parseJsonString(p, out_msg.ack.detail, sizeof(out_msg.ack.detail)))
        return ParseResult::ERR_MALFORMED_JSON;
    } else {
      if (!skipUnknownJsonValue(p)) {
        return ParseResult::ERR_MALFORMED_JSON;
      }
    }

    skipWs(p);
    if (*p == '}') {
      ++p;
      break;
    }
    if (*p != ',') {
      return ParseResult::ERR_MALFORMED_JSON;
    }
    ++p;
  }

  // Reject any trailing non-whitespace bytes after root closing '}'
  skipWs(p);
  if (*p != '\0') {
    return ParseResult::ERR_MALFORMED_JSON;
  }

  if (invalid_value) {
    return ParseResult::ERR_INVALID_VALUE;
  }

  if (!has_type || !has_seq || !has_ts) {
    return ParseResult::ERR_MISSING_FIELD;
  }

  if (strcmp(type_str, "telemetry") == 0) {
    if (!has_telemetry_fields) return ParseResult::ERR_MISSING_FIELD;
    out_msg.type = MsgType::TELEMETRY;
  } else if (strcmp(type_str, "ignition") == 0) {
    if (!has_ign_state) return ParseResult::ERR_INVALID_VALUE;
    out_msg.type = MsgType::IGNITION;
  } else if (strcmp(type_str, "nav") == 0) {
    out_msg.type = MsgType::NAV;
  } else if (strcmp(type_str, "call") == 0) {
    out_msg.type = MsgType::CALL;
  } else if (strcmp(type_str, "ui_event") == 0) {
    if (!has_ui_event) return ParseResult::ERR_MISSING_FIELD;
    out_msg.type = MsgType::UI_EVENT;
  } else if (strcmp(type_str, "heartbeat") == 0) {
    out_msg.type = MsgType::HEARTBEAT;
  } else if (strcmp(type_str, "ack") == 0) {
    if (!has_ack_ok) return ParseResult::ERR_MISSING_FIELD;
    out_msg.type = MsgType::ACK;
  } else {
    return ParseResult::ERR_UNKNOWN_TYPE;
  }

  return ParseResult::OK;
}

} // namespace Protocol

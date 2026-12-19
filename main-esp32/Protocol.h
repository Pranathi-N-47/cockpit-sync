#pragma once

#include <stddef.h>
#include <stdint.h>

// Sensor channel indices (fixed order across diagnostics and state arrays)
enum SensorChannel : uint8_t {
  CH_FUEL = 0,
  CH_BATTERY = 1,
  CH_SPEED = 2,
  CH_RPM = 3,
  CH_ENGINE_TEMP = 4,
  SENSOR_CHANNEL_COUNT = 5
};

// Simulated ignition state (defaults to OFF on power-up/reset)
enum class IgnitionState : uint8_t {
  OFF = 0,
  ON  = 1
};

// Active CYD screen tracking
enum class ClusterScreen : uint8_t {
  DASHBOARD   = 0,
  NAVIGATION  = 1,
  DIAGNOSTICS = 2
};

// Authoritative fault bitmask definitions (specs.md Section 5 + system faults)
enum ClusterFaultBits : uint32_t {
  FAULT_NONE             = 0u,
  FAULT_SPEED_HIGH       = (1u << 0), // SPEED_HIGH
  FAULT_BATTERY_LOW      = (1u << 1), // BATTERY_LOW
  FAULT_BATTERY_HIGH     = (1u << 2), // BATTERY_HIGH
  FAULT_FUEL_LOW         = (1u << 3), // FUEL_LOW
  FAULT_RPM_HIGH         = (1u << 4), // RPM_HIGH
  FAULT_ENGINE_TEMP_HIGH = (1u << 5), // ENGINE_TEMP_HIGH
  FAULT_SENSOR_FAULT     = (1u << 6), // SENSOR_FAULT
  FAULT_UART_STALE       = (1u << 7), // UART_DISCONNECTED
  FAULT_BLE_DISCONNECTED = (1u << 8)  // BLE_DISCONNECTED
};

// Project-owned normalized navigation state
struct NavigationData {
  bool available;        // false -> "NAVIGATION DATA UNAVAILABLE"
  bool active;           // true when active turn-by-turn guidance is running
  char direction[24];    // e.g., "LEFT", "RIGHT", "STRAIGHT", "UTURN", "ROUNDABOUT", "DEST"
  char distance[32];     // e.g., "250 m"
  char eta[32];          // e.g., "12 min"
  char remaining[32];    // e.g., "4.8 km"
  char instruction[96];  // e.g., "Turn left onto MG Road"
};

// Project-owned normalized phone-call state
struct CallData {
  char state[16];          // "NONE", "INCOMING", "OUTGOING", "ACTIVE", "MISSED", "ENDED"
  bool control_available;  // false -> "PHONE CONTROL UNAVAILABLE"
  char caller_name[48];    // Resolved contact name when permitted
  char caller_number[32];  // Phone number when permitted
};

//Protocol framing & parsing limits
namespace Protocol {

static constexpr size_t MAX_UART_FRAME_LEN = 384; // Max characters per JSON line (excluding '\n')
static constexpr uint16_t PROTOCOL_VERSION = 1;

// CockpitSync BLE contract: Android writes commands to RX and subscribes to TX.
static constexpr const char* BLE_SERVICE_UUID = "7d6f0001-6b7d-4c6d-9f01-435043534e43";
static constexpr const char* BLE_RX_UUID      = "7d6f0002-6b7d-4c6d-9f01-435043534e43";
static constexpr const char* BLE_TX_UUID      = "7d6f0003-6b7d-4c6d-9f01-435043534e43";

// Shared line-framed message types and required routing:
// telemetry, ignition, nav, call, ui_event, heartbeat, ack.
// Main ESP32 owns telemetry, warning flags, ignition, navigation, and call state.
// BLE and UART use the same JSON field names and sequence/timestamp rules.

enum class FrameFeedResult : uint8_t {
  NONE = 0,
  FRAME_READY,
  ERR_OVERLONG
};

enum class SequenceCheckResult : uint8_t {
  ACCEPTED = 0,
  PEER_RESET_RESYNC,
  ERR_ZERO_SEQ,
  ERR_DUPLICATE,
  ERR_STALE
};

enum class MsgType : uint8_t {
  UNKNOWN = 0,
  TELEMETRY,
  IGNITION,
  NAV,
  CALL,
  UI_EVENT,
  HEARTBEAT,
  ACK
};

enum class ParseResult : uint8_t {
  OK = 0,
  ERR_EMPTY,
  ERR_MALFORMED_JSON,
  ERR_MISSING_FIELD,
  ERR_UNKNOWN_TYPE,
  ERR_INVALID_VALUE
};

struct TelemetryFrame {
  bool     ignition_on;
  bool     ble_connected;
  float    fuel_percent;
  float    battery_voltage;
  float    speed_kmh;
  float    rpm;
  float    engine_temp_c;
  uint16_t raw_adc[SENSOR_CHANNEL_COUNT];
  bool     has_raw_adc;
  uint32_t fault_flags;
};

struct UiEventFrame {
  char event[24];  // "screen_select" or "call_action"
  char screen[24]; // "dashboard", "navigation", "diagnostics"
  char action[24]; // "accept", "decline"
};

struct HeartbeatFrame {
  bool ignition_on;
  char screen[24];
};

struct AckFrame {
  uint32_t ref_seq;
  char     cmd[32];
  bool     ok;
  char     detail[48];
};

struct DecodedMessage {
  MsgType        type;
  uint32_t       seq;
  uint32_t       ts;
  TelemetryFrame telemetry;
  bool           ignition_on;
  NavigationData nav;
  CallData       call;
  UiEventFrame   ui_event;
  HeartbeatFrame heartbeat;
  AckFrame       ack;
};

// Streaming byte-by-byte line accumulator with overlong-frame discard
class FrameLineBuffer {
public:
  FrameLineBuffer();
  void reset();
  FrameFeedResult feedByte(char c);
  const char* c_str() const { return buf_; }
  size_t length() const { return ready_len_; }

private:
  char   buf_[MAX_UART_FRAME_LEN + 1];
  size_t len_;
  size_t ready_len_;
  bool   overflowing_;
};

// Sequence number tracker with duplicate/stale rejection and peer-reboot recovery
class SequenceValidator {
public:
  SequenceValidator();
  void reset();
  SequenceCheckResult validateAndAdvance(uint32_t seq, uint32_t sender_ts, uint32_t local_now_ms);
  uint32_t lastSeq() const { return last_seq_; }

private:
  bool     initialized_;
  uint32_t last_seq_;
  uint32_t last_sender_ts_;
  uint32_t last_local_rx_ms_;
};

// Helpers for screen string <-> enum conversion
const char*   screenToString(ClusterScreen screen);
bool          stringToScreen(const char* str, ClusterScreen& out_screen);
uint32_t      faultNameToBit(const char* name);
const char*   faultBitToName(uint32_t single_bit);

// Encoders (all append trailing '\n' and return byte length written, or 0 on overflow)
size_t encodeTelemetry(
    char* out, size_t out_size,
    uint32_t seq, uint32_t ts,
    const TelemetryFrame& tf);

size_t encodeIgnition(
    char* out, size_t out_size,
    uint32_t seq, uint32_t ts,
    bool ignition_on);

size_t encodeNav(
    char* out, size_t out_size,
    uint32_t seq, uint32_t ts,
    const NavigationData& nav);

size_t encodeCall(
    char* out, size_t out_size,
    uint32_t seq, uint32_t ts,
    const CallData& call);

size_t encodeUiScreenSelect(
    char* out, size_t out_size,
    uint32_t seq, uint32_t ts,
    ClusterScreen screen);

size_t encodeUiCallAction(
    char* out, size_t out_size,
    uint32_t seq, uint32_t ts,
    const char* action);

size_t encodeHeartbeat(
    char* out, size_t out_size,
    uint32_t seq, uint32_t ts,
    bool ignition_on,
    ClusterScreen screen);

size_t encodeAck(
    char* out, size_t out_size,
    uint32_t seq, uint32_t ts,
    uint32_t ref_seq,
    const char* cmd,
    bool ok,
    const char* detail);

// Strict RFC-8259 JSON line parser
ParseResult decodeLine(const char* line, DecodedMessage& out_msg);

} // namespace Protocol

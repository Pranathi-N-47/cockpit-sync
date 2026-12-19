#pragma once

#include <Arduino.h>
#include "ClusterState.h"
#include "Config.h"
#include "Protocol.h"

struct UartDiagnostics {
  uint32_t tx_frames;
  uint32_t rx_valid_frames;
  uint32_t rx_malformed_frames;
  uint32_t rx_overlong_frames;
  uint32_t rx_stale_seq_frames;
  uint32_t rx_peer_resyncs;
  uint32_t ack_received;
  uint32_t nack_received;
};

// Optional hook invoked when CYD requests a phone-call action ("accept" or "decline")
// Returns true if forwarded to BLE/Android, false (+ detail reason) if unavailable.
typedef bool (*CallActionForwardCallback)(const char* action, const char*& out_detail);

class UARTManager {
public:
  explicit UARTManager(HardwareSerial& serial_port = Serial2);

  // Initializes UART2 at 115200 8N1 on RX=GPIO16, TX=GPIO17
  void begin(
      int8_t rx_pin = ClusterConfig::PIN_CLUSTER_UART_RX,
      int8_t tx_pin = ClusterConfig::PIN_CLUSTER_UART_TX,
      uint32_t baud = ClusterConfig::CLUSTER_UART_BAUD);

  // Non-blocking RX poll, ACK retry manager, CYD timeout monitor, and scheduled telemetry TX
  void update(ClusterState& state, uint32_t now_ms);

  // Sends immediate ACK-tracked ignition state transition to CYD
  bool sendIgnitionState(const ClusterState& state, uint32_t now_ms);

  // Sends immediate telemetry frame to CYD
  bool sendTelemetryNow(const ClusterState& state, uint32_t now_ms);

  // Forwards updated navigation state to CYD
  bool sendNavigationState(const ClusterState& state, uint32_t now_ms);

  // Forwards updated phone-call state to CYD
  bool sendCallState(const ClusterState& state, uint32_t now_ms);

  // Sends explicit ACK or NACK to CYD
  bool sendAck(uint32_t ref_seq, const char* cmd, bool ok, const char* detail, uint32_t now_ms);

  void setCallActionCallback(CallActionForwardCallback cb) { call_action_cb_ = cb; }
  void setVerboseLogging(bool enabled) { verbose_log_ = enabled; }
  bool verboseLogging() const { return verbose_log_; }

  const UartDiagnostics& diagnostics() const { return stats_; }

private:
  uint32_t nextTxSeq();
  bool     transmitRawLine(const char* buf, size_t len);
  void     pollReceive(ClusterState& state, uint32_t now_ms);
  void     handleCompleteLine(const char* line, ClusterState& state, uint32_t now_ms);

  HardwareSerial&             serial_;
  Protocol::FrameLineBuffer   rx_buf_;
  Protocol::SequenceValidator rx_seq_;
  UartDiagnostics             stats_;

  uint32_t tx_seq_;
  uint32_t last_telemetry_tx_ms_;
  bool     has_received_any_cyd_frame_;

  // Pending ignition ACK retry tracking
  bool     pending_ign_ack_;
  bool     pending_ign_target_on_;
  uint32_t pending_ign_seq_;
  uint32_t pending_ign_tx_ms_;
  uint8_t  pending_ign_retries_;

  bool                      verbose_log_;
  CallActionForwardCallback call_action_cb_;
};

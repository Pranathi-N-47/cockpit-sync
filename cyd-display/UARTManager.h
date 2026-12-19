#pragma once

#include <Arduino.h>
#include "Config.h"
#include "DisplayState.h"
#include "Protocol.h"

struct CydUartStats {
  uint32_t tx_frames;
  uint32_t rx_valid_frames;
  uint32_t rx_malformed_frames;
  uint32_t rx_overlong_frames;
  uint32_t rx_stale_seq_frames;
  uint32_t rx_peer_resyncs;
};

class UARTManager {
public:
  explicit UARTManager(HardwareSerial& serial_port = Serial2);

  // Initializes UART2 at 115200 8N1 on CYD P3 (RX=GPIO35, TX=GPIO22)
  void begin(
      int8_t rx_pin = CydConfig::PIN_CLUSTER_UART_RX,
      int8_t tx_pin = CydConfig::PIN_CLUSTER_UART_TX,
      uint32_t baud = CydConfig::CLUSTER_UART_BAUD);

  // Non-blocking UART poll, 1.0s stale-data evaluator, and 1 Hz heartbeat sender
  void update(DisplayState& state, uint32_t now_ms);

  // CYD -> Main UI events
  bool sendScreenSelect(ClusterScreen screen, uint32_t now_ms);
  bool sendCallAction(const char* action, uint32_t now_ms);
  bool sendAck(uint32_t ref_seq, const char* cmd, bool ok, const char* detail, uint32_t now_ms);

  void setVerboseLogging(bool enabled) { verbose_log_ = enabled; }
  const CydUartStats& stats() const { return stats_; }

private:
  uint32_t nextTxSeq();
  bool     transmitRawLine(const char* buf, size_t len);
  void     pollReceive(DisplayState& state, uint32_t now_ms);
  void     handleCompleteLine(const char* line, DisplayState& state, uint32_t now_ms);
  void     evaluateFreshness(DisplayState& state, uint32_t now_ms);

  HardwareSerial&             serial_;
  Protocol::FrameLineBuffer   rx_buf_;
  Protocol::SequenceValidator rx_seq_;
  CydUartStats                stats_;

  uint32_t tx_seq_;
  uint32_t last_heartbeat_tx_ms_;
  bool     verbose_log_;
};

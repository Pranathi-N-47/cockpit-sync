#include "UARTManager.h"

#include <string.h>

using namespace ClusterConfig;

UARTManager::UARTManager(HardwareSerial& serial_port)
    : serial_(serial_port),
      tx_seq_(0),
      last_telemetry_tx_ms_(0),
      has_received_any_cyd_frame_(false),
      pending_ign_ack_(false),
      pending_ign_target_on_(false),
      pending_ign_seq_(0),
      pending_ign_tx_ms_(0),
      pending_ign_retries_(0),
      verbose_log_(false),
      call_action_cb_(nullptr) {
  memset(&stats_, 0, sizeof(stats_));
}

void UARTManager::begin(int8_t rx_pin, int8_t tx_pin, uint32_t baud) {
  rx_buf_.reset();
  rx_seq_.reset();
  serial_.setRxBufferSize(1024);
  serial_.begin(baud, SERIAL_8N1, rx_pin, tx_pin);
}

uint32_t UARTManager::nextTxSeq() {
  ++tx_seq_;
  if (tx_seq_ == 0) {
    tx_seq_ = 1; // Keep sequence strictly >= 1
  }
  return tx_seq_;
}

bool UARTManager::transmitRawLine(const char* buf, size_t len) {
  if (buf == nullptr || len == 0) {
    return false;
  }
  const size_t written = serial_.write(reinterpret_cast<const uint8_t*>(buf), len);
  if (written == len) {
    stats_.tx_frames++;
    if (verbose_log_) {
      Serial.print(F("[UART TX] "));
      Serial.write(reinterpret_cast<const uint8_t*>(buf), len);
    }
    return true;
  }
  return false;
}

void UARTManager::update(ClusterState& state, uint32_t now_ms) {
  // 1. Drain and parse incoming UART bytes from CYD
  pollReceive(state, now_ms);

  // 2. Monitor CYD heartbeat / responsiveness timeout
  if (has_received_any_cyd_frame_) {
    const bool alive = (now_ms - state.last_cyd_rx_ms) <= UART_CYD_HEARTBEAT_TIMEOUT_MS;
    ClusterState_setCydConnected(state, alive);
  }

  // 3. Retry unacknowledged ignition frame if needed
  if (pending_ign_ack_ && (now_ms - pending_ign_tx_ms_) >= UART_ACK_RETRY_INTERVAL_MS) {
    if (pending_ign_retries_ < UART_ACK_MAX_RETRIES) {
      pending_ign_retries_++;
      char buf[Protocol::MAX_UART_FRAME_LEN + 2];
      const uint32_t seq = nextTxSeq();
      const size_t n = Protocol::encodeIgnition(buf, sizeof(buf), seq, now_ms, pending_ign_target_on_);
      if (transmitRawLine(buf, n)) {
        pending_ign_seq_   = seq;
        pending_ign_tx_ms_ = now_ms;
      }
    } else {
      pending_ign_ack_ = false;
      Serial.println(F("[UART WARN] CYD ignition ACK timed out after retries."));
    }
  }

  // 4. Rate-limited telemetry transmission (10 Hz when ignition ON, 2 Hz standby keepalive)
  const uint32_t interval_ms = (state.ignition == IgnitionState::ON)
      ? UART_TELEMETRY_ACTIVE_MS
      : UART_TELEMETRY_STANDBY_MS;

  if ((now_ms - last_telemetry_tx_ms_) >= interval_ms) {
    last_telemetry_tx_ms_ = now_ms;
    sendTelemetryNow(state, now_ms);
  }
}

bool UARTManager::sendIgnitionState(const ClusterState& state, uint32_t now_ms) {
  const bool ign_on = (state.ignition == IgnitionState::ON);
  char buf[Protocol::MAX_UART_FRAME_LEN + 2];
  const uint32_t seq = nextTxSeq();
  const size_t n = Protocol::encodeIgnition(buf, sizeof(buf), seq, now_ms, ign_on);
  if (!transmitRawLine(buf, n)) {
    return false;
  }

  pending_ign_ack_       = true;
  pending_ign_target_on_ = ign_on;
  pending_ign_seq_       = seq;
  pending_ign_tx_ms_     = now_ms;
  pending_ign_retries_   = 0;
  return true;
}

bool UARTManager::sendTelemetryNow(const ClusterState& state, uint32_t now_ms) {
  Protocol::TelemetryFrame tf{};
  tf.ignition_on     = (state.ignition == IgnitionState::ON);
  tf.ble_connected   = state.ble_connected;
  tf.fuel_percent    = state.fuel_percent;
  tf.battery_voltage = state.battery_voltage;
  tf.speed_kmh       = state.speed_kmh;
  tf.rpm             = state.rpm;
  tf.engine_temp_c   = state.engine_temp_c;
  tf.has_raw_adc     = true;
  for (uint8_t i = 0; i < SENSOR_CHANNEL_COUNT; ++i) {
    tf.raw_adc[i] = state.raw_adc[i];
  }
  tf.fault_flags = state.fault_flags;

  char buf[Protocol::MAX_UART_FRAME_LEN + 2];
  const size_t n = Protocol::encodeTelemetry(buf, sizeof(buf), nextTxSeq(), now_ms, tf);
  return transmitRawLine(buf, n);
}

bool UARTManager::sendNavigationState(const ClusterState& state, uint32_t now_ms) {
  char buf[Protocol::MAX_UART_FRAME_LEN + 2];
  const size_t n = Protocol::encodeNav(buf, sizeof(buf), nextTxSeq(), now_ms, state.nav);
  return transmitRawLine(buf, n);
}

bool UARTManager::sendCallState(const ClusterState& state, uint32_t now_ms) {
  char buf[Protocol::MAX_UART_FRAME_LEN + 2];
  const size_t n = Protocol::encodeCall(buf, sizeof(buf), nextTxSeq(), now_ms, state.call);
  return transmitRawLine(buf, n);
}

bool UARTManager::sendAck(
    uint32_t ref_seq,
    const char* cmd,
    bool ok,
    const char* detail,
    uint32_t now_ms) {
  char buf[Protocol::MAX_UART_FRAME_LEN + 2];
  const size_t n = Protocol::encodeAck(buf, sizeof(buf), nextTxSeq(), now_ms, ref_seq, cmd, ok, detail);
  return transmitRawLine(buf, n);
}

void UARTManager::pollReceive(ClusterState& state, uint32_t now_ms) {
  // Bound bytes processed per loop iteration so UART flood never starves ADC or BLE
  uint16_t budget = 512;
  while (serial_.available() > 0 && budget-- > 0) {
    const int c = serial_.read();
    if (c < 0) {
      break;
    }
    const Protocol::FrameFeedResult feed = rx_buf_.feedByte(static_cast<char>(c));
    if (feed == Protocol::FrameFeedResult::ERR_OVERLONG) {
      stats_.rx_overlong_frames++;
      Serial.println(F("[UART ERR] Discarded overlong CYD UART line (>384 bytes)."));
    } else if (feed == Protocol::FrameFeedResult::FRAME_READY) {
      handleCompleteLine(rx_buf_.c_str(), state, now_ms);
    }
  }
}

void UARTManager::handleCompleteLine(const char* line, ClusterState& state, uint32_t now_ms) {
  if (verbose_log_) {
    Serial.printf("[UART RX] %s\n", line);
  }

  Protocol::DecodedMessage msg;
  const Protocol::ParseResult pr = Protocol::decodeLine(line, msg);
  if (pr != Protocol::ParseResult::OK) {
    stats_.rx_malformed_frames++;
    Serial.printf("[UART ERR] Rejected invalid CYD JSON frame (err=%u)\n", static_cast<unsigned>(pr));
    return;
  }

  const Protocol::SequenceCheckResult sr = rx_seq_.validateAndAdvance(msg.seq, msg.ts, now_ms);
  if (sr == Protocol::SequenceCheckResult::ERR_DUPLICATE ||
      sr == Protocol::SequenceCheckResult::ERR_STALE ||
      sr == Protocol::SequenceCheckResult::ERR_ZERO_SEQ) {
    stats_.rx_stale_seq_frames++;
    return;
  }
  if (sr == Protocol::SequenceCheckResult::PEER_RESET_RESYNC) {
    stats_.rx_peer_resyncs++;
    Serial.println(F("[UART INFO] CYD sequence reset detected; resynchronized."));
    // Re-push authoritative ignition, navigation, and call state after CYD reboot
    sendIgnitionState(state, now_ms);
    sendNavigationState(state, now_ms);
    sendCallState(state, now_ms);
  }

  stats_.rx_valid_frames++;
  has_received_any_cyd_frame_ = true;
  state.last_cyd_rx_ms        = now_ms;
  ClusterState_setCydConnected(state, true);

  switch (msg.type) {
    case Protocol::MsgType::HEARTBEAT: {
      ClusterScreen scr;
      if (Protocol::stringToScreen(msg.heartbeat.screen, scr)) {
        state.active_screen = scr;
      }
      // If CYD reports mismatched ignition state (e.g., missed edge), reconcile immediately
      const bool should_be_on = (state.ignition == IgnitionState::ON);
      if (msg.heartbeat.ignition_on != should_be_on && !pending_ign_ack_) {
        sendIgnitionState(state, now_ms);
      }
      break;
    }

    case Protocol::MsgType::ACK: {
      if (msg.ack.ok) {
        stats_.ack_received++;
      } else {
        stats_.nack_received++;
      }
      if (pending_ign_ack_ &&
          (msg.ack.ref_seq == pending_ign_seq_ ||
           strcmp(msg.ack.cmd, "ignition_on") == 0 ||
           strcmp(msg.ack.cmd, "ignition_off") == 0)) {
        pending_ign_ack_ = false;
      }
      Serial.printf(
          "[UART %s] ref_seq=%lu cmd=%s detail=%s\n",
          msg.ack.ok ? "ACK" : "NACK",
          static_cast<unsigned long>(msg.ack.ref_seq),
          msg.ack.cmd,
          msg.ack.detail);
      break;
    }

    case Protocol::MsgType::UI_EVENT: {
      if (strcmp(msg.ui_event.event, "screen_select") == 0) {
        ClusterScreen scr;
        if (Protocol::stringToScreen(msg.ui_event.screen, scr)) {
          state.active_screen = scr;
          sendAck(msg.seq, "screen_select", true, "accepted", now_ms);
          Serial.printf("[UI EVENT] CYD switched screen -> %s\n", msg.ui_event.screen);
        } else {
          sendAck(msg.seq, "screen_select", false, "invalid_screen", now_ms);
        }
      } else if (strcmp(msg.ui_event.event, "call_action") == 0) {
        const bool is_accept  = (strcmp(msg.ui_event.action, "accept") == 0);
        const bool is_decline = (strcmp(msg.ui_event.action, "decline") == 0);
        if (!is_accept && !is_decline) {
          sendAck(msg.seq, "call_action", false, "invalid_action", now_ms);
          break;
        }
        const char* cmd_name = is_accept ? "call_accept" : "call_decline";
        if (!state.ble_connected) {
          sendAck(msg.seq, cmd_name, false, "ble_disconnected", now_ms);
          Serial.printf("[UI EVENT] %s rejected: BLE disconnected\n", cmd_name);
        } else if (!state.call.control_available) {
          sendAck(msg.seq, cmd_name, false, "phone_control_unavailable", now_ms);
          Serial.printf("[UI EVENT] %s rejected: PHONE CONTROL UNAVAILABLE\n", cmd_name);
        } else if (call_action_cb_ != nullptr) {
          const char* detail = "forwarded_to_phone";
          const bool ok = call_action_cb_(msg.ui_event.action, detail);
          sendAck(msg.seq, cmd_name, ok, detail, now_ms);
        } else {
          sendAck(msg.seq, cmd_name, false, "phone_control_unavailable", now_ms);
        }
      } else {
        sendAck(msg.seq, "ui_event", false, "unknown_event", now_ms);
      }
      break;
    }

    default:
      break;
  }
}

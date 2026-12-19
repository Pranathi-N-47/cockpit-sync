#include "UARTManager.h"

#include <math.h>
#include <string.h>

using namespace CydConfig;

UARTManager::UARTManager(HardwareSerial& serial_port)
    : serial_(serial_port),
      tx_seq_(0),
      last_heartbeat_tx_ms_(0),
      verbose_log_(false) {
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
    tx_seq_ = 1;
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
      Serial.print(F("[CYD UART TX] "));
      Serial.write(reinterpret_cast<const uint8_t*>(buf), len);
    }
    return true;
  }
  return false;
}

void UARTManager::update(DisplayState& state, uint32_t now_ms) {
  pollReceive(state, now_ms);
  evaluateFreshness(state, now_ms);

  if ((now_ms - last_heartbeat_tx_ms_) >= HEARTBEAT_TX_INTERVAL_MS) {
    last_heartbeat_tx_ms_ = now_ms;
    char buf[Protocol::MAX_UART_FRAME_LEN + 2];
    const size_t n = Protocol::encodeHeartbeat(
        buf, sizeof(buf), nextTxSeq(), now_ms, state.ignition_on, state.active_screen);
    transmitRawLine(buf, n);
  }
}

bool UARTManager::sendScreenSelect(ClusterScreen screen, uint32_t now_ms) {
  char buf[Protocol::MAX_UART_FRAME_LEN + 2];
  const size_t n = Protocol::encodeUiScreenSelect(buf, sizeof(buf), nextTxSeq(), now_ms, screen);
  return transmitRawLine(buf, n);
}

bool UARTManager::sendCallAction(const char* action, uint32_t now_ms) {
  char buf[Protocol::MAX_UART_FRAME_LEN + 2];
  const size_t n = Protocol::encodeUiCallAction(buf, sizeof(buf), nextTxSeq(), now_ms, action);
  return transmitRawLine(buf, n);
}

bool UARTManager::sendAck(
    uint32_t ref_seq,
    const char* cmd,
    bool ok,
    const char* detail,
    uint32_t now_ms) {
  char buf[Protocol::MAX_UART_FRAME_LEN + 2];
  const size_t n = Protocol::encodeAck(
      buf, sizeof(buf), nextTxSeq(), now_ms, ref_seq, cmd, ok, detail);
  return transmitRawLine(buf, n);
}

void UARTManager::pollReceive(DisplayState& state, uint32_t now_ms) {
  uint16_t budget = 512;
  while (serial_.available() > 0 && budget-- > 0) {
    const int c = serial_.read();
    if (c < 0) {
      break;
    }
    const Protocol::FrameFeedResult feed = rx_buf_.feedByte(static_cast<char>(c));
    if (feed == Protocol::FrameFeedResult::ERR_OVERLONG) {
      stats_.rx_overlong_frames++;
      Serial.println(F("[CYD UART ERR] Discarded overlong Main UART line (>384 bytes)."));
    } else if (feed == Protocol::FrameFeedResult::FRAME_READY) {
      handleCompleteLine(rx_buf_.c_str(), state, now_ms);
    }
  }
}

void UARTManager::handleCompleteLine(const char* line, DisplayState& state, uint32_t now_ms) {
  if (verbose_log_) {
    Serial.printf("[CYD UART RX] %s\n", line);
  }

  Protocol::DecodedMessage msg;
  const Protocol::ParseResult pr = Protocol::decodeLine(line, msg);
  if (pr != Protocol::ParseResult::OK) {
    stats_.rx_malformed_frames++;
    Serial.printf("[CYD UART ERR] Rejected invalid JSON frame (err=%u)\n", static_cast<unsigned>(pr));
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
    Serial.println(F("[CYD UART INFO] Main ESP32 reboot/resync detected."));
  }

  stats_.rx_valid_frames++;
  state.last_any_rx_ms = now_ms;
  state.last_main_seq  = msg.seq;
  state.last_main_ts   = msg.ts;

  switch (msg.type) {
    case Protocol::MsgType::IGNITION: {
      if (state.ignition_on != msg.ignition_on) {
        state.ignition_on    = msg.ignition_on;
        state.dirty_ignition = true;
        state.dirty_status   = true;
      }
      sendAck(
          msg.seq,
          msg.ignition_on ? "ignition_on" : "ignition_off",
          true,
          "accepted",
          now_ms);
      break;
    }

    case Protocol::MsgType::TELEMETRY: {
      const Protocol::TelemetryFrame& tf = msg.telemetry;
      if (state.ignition_on != tf.ignition_on) {
        state.ignition_on    = tf.ignition_on;
        state.dirty_ignition = true;
        state.dirty_status   = true;
      }
      if (state.ble_connected != tf.ble_connected) {
        state.ble_connected = tf.ble_connected;
        state.dirty_status  = true;
      }

      if (!state.has_received_telemetry ||
          fabsf(state.fuel_percent - tf.fuel_percent) > 0.04f ||
          fabsf(state.battery_voltage - tf.battery_voltage) > 0.04f ||
          fabsf(state.speed_kmh - tf.speed_kmh) > 0.04f ||
          fabsf(state.rpm - tf.rpm) > 0.4f ||
          fabsf(state.engine_temp_c - tf.engine_temp_c) > 0.04f ||
          state.fault_flags != tf.fault_flags) {
        state.dirty_telemetry = true;
      }

      state.fuel_percent    = tf.fuel_percent;
      state.battery_voltage = tf.battery_voltage;
      state.speed_kmh       = tf.speed_kmh;
      state.rpm             = tf.rpm;
      state.engine_temp_c   = tf.engine_temp_c;
      state.fault_flags     = tf.fault_flags;

      if (tf.has_raw_adc) {
        for (uint8_t i = 0; i < SENSOR_CHANNEL_COUNT; ++i) {
          if (state.raw_adc[i] != tf.raw_adc[i]) {
            state.raw_adc[i]      = tf.raw_adc[i];
            state.dirty_telemetry = true;
          }
        }
      }

      state.has_received_telemetry = true;
      state.last_telemetry_rx_ms   = now_ms;
      if (state.telemetry_stale) {
        state.telemetry_stale = false;
        state.dirty_status    = true;
      }
      break;
    }

    case Protocol::MsgType::NAV: {
      if (memcmp(&state.nav, &msg.nav, sizeof(NavigationData)) != 0) {
        state.nav       = msg.nav;
        state.dirty_nav = true;
      }
      break;
    }

    case Protocol::MsgType::CALL: {
      if (memcmp(&state.call, &msg.call, sizeof(CallData)) != 0) {
        state.call       = msg.call;
        state.dirty_call = true;
      }
      break;
    }

    case Protocol::MsgType::ACK: {
      state.has_last_ack = true;
      state.last_ack_ok  = msg.ack.ok;
      strncpy(state.last_ack_cmd, msg.ack.cmd, sizeof(state.last_ack_cmd) - 1);
      state.last_ack_cmd[sizeof(state.last_ack_cmd) - 1] = '\0';
      strncpy(state.last_ack_detail, msg.ack.detail, sizeof(state.last_ack_detail) - 1);
      state.last_ack_detail[sizeof(state.last_ack_detail) - 1] = '\0';
      state.dirty_status = true;
      break;
    }

    default:
      break;
  }
}

void UARTManager::evaluateFreshness(DisplayState& state, uint32_t now_ms) {
  UartConnectionStatus desired = UartConnectionStatus::WAITING_FOR_DATA;

  if (!state.has_received_telemetry && state.last_any_rx_ms == 0) {
    desired = UartConnectionStatus::WAITING_FOR_DATA;
  } else {
    const uint32_t since_any = now_ms - state.last_any_rx_ms;
    const uint32_t since_tel = state.has_received_telemetry
        ? (now_ms - state.last_telemetry_rx_ms)
        : since_any;

    if (since_any > UART_LINK_LOST_TIMEOUT_MS) {
      desired = UartConnectionStatus::DISCONNECTED;
      if (!state.telemetry_stale) {
        state.telemetry_stale = true;
        state.dirty_status    = true;
      }
    } else if (state.ignition_on && since_tel > TELEMETRY_STALE_TIMEOUT_MS) {
      desired = UartConnectionStatus::STALE_DATA;
      if (!state.telemetry_stale) {
        state.telemetry_stale = true;
        state.dirty_status    = true;
      }
    } else {
      desired = UartConnectionStatus::CONNECTED;
    }
  }

  if (state.uart_status != desired) {
    state.uart_status  = desired;
    state.dirty_status = true;
  }
}

#include "BLEManager.h"

using namespace ClusterConfig;

namespace {
BLEManager* g_ble = nullptr;
}

class BLEManager::ServerCallbacks : public NimBLEServerCallbacks {
  void onConnect(NimBLEServer*, NimBLEConnInfo&) override {
    if (g_ble) g_ble->connected_ = true;
  }
  void onDisconnect(NimBLEServer* server, NimBLEConnInfo&, int) override {
    if (g_ble) g_ble->connected_ = false;
    server->startAdvertising();
  }
};

class BLEManager::RxCallbacks : public NimBLECharacteristicCallbacks {
  void onWrite(NimBLECharacteristic* characteristic, NimBLEConnInfo&) override {
    if (!g_ble || g_ble->state_ == nullptr) return;
    std::string value = characteristic->getValue();
    Serial.printf("[BLE RX] %s\n", value.c_str());
    if (!value.empty()) g_ble->handleLine(value.c_str(), *g_ble->state_);
  }
};

class TxCallbacks : public NimBLECharacteristicCallbacks {
  void onSubscribe(NimBLECharacteristic*, NimBLEConnInfo& info, uint16_t subValue) override {
    Serial.printf("[BLE TX] subscribed conn=%u notify=%u\n",
                  static_cast<unsigned>(info.getConnHandle()),
                  (subValue & 1) ? 1u : 0u);
  }
};

BLEManager::BLEManager()
    : server_(nullptr), rx_characteristic_(nullptr), tx_characteristic_(nullptr),
      state_(nullptr), tx_seq_(0), last_telemetry_ms_(0), connected_(false) {}

void BLEManager::begin(ClusterState& state) {
  state_ = &state;
  g_ble = this;

  NimBLEDevice::init("MyVehicle");
  server_ = NimBLEDevice::createServer();
  server_->setCallbacks(new ServerCallbacks());

  NimBLEService* service = server_->createService(Protocol::BLE_SERVICE_UUID);
  rx_characteristic_ = service->createCharacteristic(
      Protocol::BLE_RX_UUID, NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_NR);
  tx_characteristic_ = service->createCharacteristic(
      Protocol::BLE_TX_UUID, NIMBLE_PROPERTY::NOTIFY);
  tx_characteristic_->setCallbacks(new TxCallbacks());
  rx_characteristic_->setCallbacks(new RxCallbacks());

  service->start();
  NimBLEAdvertising* advertising = NimBLEDevice::getAdvertising();
  advertising->addServiceUUID(Protocol::BLE_SERVICE_UUID);
  advertising->setName("MyVehicle");
  advertising->start();
}

void BLEManager::update(ClusterState& state, uint32_t) {
  state.ble_connected = connected_;
}

bool BLEManager::sendLine(const char* line) {
  if (!connected_ || tx_characteristic_ == nullptr || line == nullptr) return false;
  const size_t length = strlen(line);
  bool sent = true;
  for (size_t offset = 0; offset < length; offset += 20) {
    const size_t chunk_length = (length - offset > 20) ? 20 : length - offset;
    tx_characteristic_->setValue(reinterpret_cast<const uint8_t*>(line + offset), chunk_length);
    if (!tx_characteristic_->notify()) sent = false;
    if (offset + chunk_length < length) delay(5);
  }
  Serial.printf("[BLE TX] notify=%s bytes=%u\n", sent ? "true" : "false",
                static_cast<unsigned>(length));
  return sent;
}

void BLEManager::sendAck(uint32_t ref_seq, const char* cmd, bool ok, const char* detail) {
  char line[Protocol::MAX_UART_FRAME_LEN + 2];
  const size_t n = Protocol::encodeAck(line, sizeof(line), ++tx_seq_, millis(), ref_seq, cmd, ok, detail);
  if (n > 0) sendLine(line);
}

void BLEManager::handleLine(const char* line, ClusterState& state) {
  Protocol::DecodedMessage msg;
  const Protocol::ParseResult result = Protocol::decodeLine(line, msg);
  if (result != Protocol::ParseResult::OK) {
    Serial.printf("[BLE ERR] rejected command parse=%u\n", static_cast<unsigned>(result));
    return;
  }

  if (msg.type == Protocol::MsgType::IGNITION) {
    const char* command = msg.ignition_on ? "ignition_on" : "ignition_off";
    const bool ok = ClusterState_applyIgnitionCommand(state, command, millis()) != IgnitionCmdResult::NACK_INVALID_CMD;
    Serial.printf("[BLE CMD] %s -> %s\n", command, ok ? "accepted" : "rejected");
    sendAck(msg.seq, command, ok, ok ? "accepted" : "invalid_command");
    return;
  }

  if (msg.type == Protocol::MsgType::UI_EVENT && strcmp(msg.ui_event.event, "screen_select") == 0) {
    ClusterScreen screen;
    const bool ok = Protocol::stringToScreen(msg.ui_event.screen, screen);
    if (ok) state.active_screen = screen;
    sendAck(msg.seq, "screen_select", ok, ok ? "accepted" : "invalid_screen");
    return;
  }

  if (msg.type == Protocol::MsgType::NAV) {
    state.nav = msg.nav;
    return;
  }

  if (msg.type == Protocol::MsgType::CALL) {
    state.call = msg.call;
  }
}

bool BLEManager::sendCallAction(const char* action) {
  if (action == nullptr) return false;
  char line[Protocol::MAX_UART_FRAME_LEN + 2];
  Protocol::UiEventFrame event{};
  strncpy(event.event, "call_action", sizeof(event.event) - 1);
  strncpy(event.action, action, sizeof(event.action) - 1);
  const size_t n = Protocol::encodeUiCallAction(line, sizeof(line), ++tx_seq_, millis(), action);
  return n > 0 && sendLine(line);
}

bool BLEManager::sendTelemetry(const ClusterState& state, uint32_t now_ms) {
  if (!connected_ || (now_ms - last_telemetry_ms_) < 100) return false;
  last_telemetry_ms_ = now_ms;
  Protocol::TelemetryFrame frame{};
  frame.ignition_on = state.ignition == IgnitionState::ON;
  frame.ble_connected = connected_;
  frame.fuel_percent = state.fuel_percent;
  frame.battery_voltage = state.battery_voltage;
  frame.speed_kmh = state.speed_kmh;
  frame.rpm = state.rpm;
  frame.engine_temp_c = state.engine_temp_c;
  frame.has_raw_adc = true;
  memcpy(frame.raw_adc, state.raw_adc, sizeof(frame.raw_adc));
  frame.fault_flags = state.fault_flags;

  char line[Protocol::MAX_UART_FRAME_LEN + 2];
  const size_t n = Protocol::encodeTelemetry(line, sizeof(line), ++tx_seq_, now_ms, frame);
  return n > 0 && sendLine(line);
}

#pragma once

#include <Arduino.h>
#include <NimBLEDevice.h>
#include "ClusterState.h"
#include "Protocol.h"

class BLEManager {
public:
  BLEManager();
  void begin(ClusterState& state);
  void update(ClusterState& state, uint32_t now_ms);
  bool sendTelemetry(const ClusterState& state, uint32_t now_ms);
  bool sendCallAction(const char* action);

private:
  class ServerCallbacks;
  class RxCallbacks;

  bool sendLine(const char* line);
  void handleLine(const char* line, ClusterState& state);
  void sendAck(uint32_t ref_seq, const char* cmd, bool ok, const char* detail);

  NimBLEServer* server_;
  NimBLECharacteristic* rx_characteristic_;
  NimBLECharacteristic* tx_characteristic_;
  ClusterState* state_;
  uint32_t tx_seq_;
  uint32_t last_telemetry_ms_;
  bool connected_;
};

#include <Arduino.h>
#include <NimBLEDevice.h>
#include <ArduinoJson.h>
#include <ESP32Servo.h>
#include <IRremoteESP8266.h>
#include <ir_Gree.h>
#include "ble_config.h"
#include "light_servo_config.h"
#include "ir_config.h"

static constexpr size_t MAX_COMMAND_BYTES = 240;
static NimBLECharacteristic* g_responseCharacteristic = nullptr;
static Servo g_lightServo;
static IRGreeAC g_greeAc(IR_TRANSMIT_PIN, IR_GREE_REMOTE_MODEL);
static bool g_acBrandGree = true;
static bool g_lightServoReady = false;
static volatile bool g_connected = false;
static portMUX_TYPE g_rxMux = portMUX_INITIALIZER_UNLOCKED;
static char g_rxBuffer[MAX_COMMAND_BYTES + 1] = {};
static size_t g_rxLength = 0;
static bool g_rxPending = false;

class CommandCallbacks final : public NimBLECharacteristicCallbacks {
  void onWrite(NimBLECharacteristic* characteristic, NimBLEConnInfo& connInfo) override {
    (void)connInfo;
    const std::string value = characteristic->getValue();
    portENTER_CRITICAL(&g_rxMux);
    if (value.size() > 0 && value.size() <= MAX_COMMAND_BYTES) {
      memcpy(g_rxBuffer, value.data(), value.size());
      g_rxBuffer[value.size()] = '\0';
      g_rxLength = value.size();
      g_rxPending = true;
    } else {
      g_rxLength = 0;
      g_rxBuffer[0] = '\0';
      g_rxPending = true;
    }
    portEXIT_CRITICAL(&g_rxMux);
  }
};

class ServerCallbacks final : public NimBLEServerCallbacks {
  void onConnect(NimBLEServer* server, NimBLEConnInfo& connInfo) override {
    (void)server;
    (void)connInfo;
    g_connected = true;
    Serial.println("BLE client connected");
  }

  void onDisconnect(NimBLEServer* server, NimBLEConnInfo& connInfo, int reason) override {
    (void)server;
    (void)connInfo;
    (void)reason;
    g_connected = false;
    Serial.println("BLE client disconnected; restarting advertising");
    NimBLEDevice::startAdvertising();
  }
};

static void sendJson(const JsonDocument& document) {
  if (!g_connected || g_responseCharacteristic == nullptr) return;
  char output[160];
  const size_t length = serializeJson(document, output, sizeof(output));
  if (length == 0 || length >= sizeof(output)) return;
  g_responseCharacteristic->setValue(reinterpret_cast<uint8_t*>(output), length);
  g_responseCharacteristic->notify();
}

static bool moveServoTo(int angle) {
  if (!g_lightServoReady || angle < 0 || angle > 180) return false;
  g_lightServo.write(angle);
  delay(LIGHT_SERVO_SETTLE_MS);
  return true;
}

static bool setLightPosition(bool turnOn) {
  if (!g_lightServoReady) return false;
  const int targetAngle = turnOn ? LIGHT_SERVO_ON_ANGLE : LIGHT_SERVO_OFF_ANGLE;
  g_lightServo.write(targetAngle);
  delay(LIGHT_SERVO_SETTLE_MS);
  Serial.printf("Light switch %s: servo holding angle %d\n",
                turnOn ? "ON" : "OFF", targetAngle);
  return true;
}

static void addRequestId(JsonDocument& response, JsonDocument& request) {
  if (request["id"].is<int>()) response["id"] = request["id"].as<int>();
}

static bool sendGreeState(JsonDocument& response, const char* action) {
  if (!g_acBrandGree) {
    response["ok"] = false;
    response["error"] = "unsupported_ac_brand";
    return false;
  }
  // Power was verified against the AC using two consecutive GREE frames.
  // Send every state update with the same repeat count for consistent
  // reception across power, temperature, mode, fan, swing, and sleep.
  g_greeAc.send(1);
  response["ok"] = true;
  response["brand"] = "gree";
  response["action"] = action;
  Serial.printf("Sent GREE IR state on GPIO%d: %s\n", IR_TRANSMIT_PIN,
                g_greeAc.toString().c_str());
  return true;
}

static void handleAcCommand(JsonDocument& request, JsonDocument& response) {
  const char* action = request["action"] | "";
  if (strcmp(action, "brand") == 0) {
    const char* brand = request["value"] | "";
    if (strcmp(brand, "gree") != 0) {
      g_acBrandGree = false;
      response["ok"] = false;
      response["error"] = "unsupported_ac_brand";
      response["brand"] = brand;
      return;
    }
    g_acBrandGree = true;
    response["ok"] = true;
    response["brand"] = "gree";
    return;
  }

  if (!g_acBrandGree) {
    response["ok"] = false;
    response["error"] = "unsupported_ac_brand";
    return;
  }

  if (strcmp(action, "power") == 0) {
    if (!request["state"].is<bool>()) {
      response["ok"] = false;
      response["error"] = "ac_power_state_must_be_boolean";
      return;
    }
    const bool on = request["state"].as<bool>();
    // Replay the verified Huawei remote state so the power command matches
    // this GREE unit. Both captures use cooling mode at 26 C.
    g_greeAc.setRaw(on ? GREE_COOL_26C_POWER_ON : GREE_COOL_26C_POWER_OFF);
    response["state"] = on;
    response["temperature"] = 26;
    response["mode"] = "cool";
    sendGreeState(response, action);
  } else if (strcmp(action, "temperature") == 0) {
    if (!request["value"].is<int>()) {
      response["ok"] = false;
      response["error"] = "ac_temperature_must_be_integer";
      return;
    }
    const int temperature = request["value"].as<int>();
    if (temperature < kGreeMinTempC || temperature > kGreeMaxTempC) {
      response["ok"] = false;
      response["error"] = "ac_temperature_out_of_range";
      return;
    }
    g_greeAc.setTemp(temperature);
    response["value"] = temperature;
    sendGreeState(response, action);
  } else if (strcmp(action, "mode") == 0) {
    const char* mode = request["value"] | "";
    if (strcmp(mode, "auto") == 0) g_greeAc.setMode(kGreeAuto);
    else if (strcmp(mode, "cool") == 0) g_greeAc.setMode(kGreeCool);
    else if (strcmp(mode, "heat") == 0) g_greeAc.setMode(kGreeHeat);
    else if (strcmp(mode, "dry") == 0) g_greeAc.setMode(kGreeDry);
    else if (strcmp(mode, "fan") == 0) g_greeAc.setMode(kGreeFan);
    else {
      response["ok"] = false;
      response["error"] = "unsupported_ac_mode";
      return;
    }
    response["value"] = mode;
    sendGreeState(response, action);
  } else if (strcmp(action, "fan") == 0) {
    const char* fan = request["value"] | "";
    // GREE's wire protocol has four values: Auto and three manual speeds.
    // Accept numeric protocol values as well as readable names from the App.
    if (strcmp(fan, "auto") == 0 || strcmp(fan, "0") == 0) {
      g_greeAc.setFan(kGreeFanAuto);
    } else if (strcmp(fan, "low") == 0 || strcmp(fan, "1") == 0) {
      g_greeAc.setFan(kGreeFanMin);
    } else if (strcmp(fan, "medium") == 0 || strcmp(fan, "2") == 0) {
      g_greeAc.setFan(kGreeFanMed);
    } else if (strcmp(fan, "high") == 0 || strcmp(fan, "3") == 0) {
      g_greeAc.setFan(kGreeFanMax);
    } else {
      response["ok"] = false;
      response["error"] = "unsupported_ac_fan_speed";
      return;
    }
    response["value"] = fan;
    sendGreeState(response, action);
  } else if (strcmp(action, "swing") == 0) {
    const char* swing = request["value"] | "";
    const bool vertical = strcmp(swing, "vertical") == 0 ||
                          strcmp(swing, "up_down") == 0 ||
                          strcmp(swing, "both") == 0;
    const bool horizontal = strcmp(swing, "horizontal") == 0 ||
                            strcmp(swing, "left_right") == 0 ||
                            strcmp(swing, "both") == 0;
    if (!vertical && !horizontal && strcmp(swing, "fixed") != 0) {
      response["ok"] = false;
      response["error"] = "unsupported_ac_swing";
      return;
    }
    g_greeAc.setSwingVertical(vertical, vertical ? kGreeSwingAuto : kGreeSwingLastPos);
    g_greeAc.setSwingHorizontal(horizontal ? kGreeSwingHAuto : kGreeSwingHOff);
    response["value"] = swing;
    sendGreeState(response, action);
  } else if (strcmp(action, "sleep") == 0) {
    if (!request["state"].is<bool>()) {
      response["ok"] = false;
      response["error"] = "ac_sleep_state_must_be_boolean";
      return;
    }
    const bool enabled = request["state"].as<bool>();
    g_greeAc.setSleep(enabled);
    response["state"] = enabled;
    sendGreeState(response, action);
  } else {
    response["ok"] = false;
    response["error"] = "unsupported_ac_action";
  }
}

static void handleCommand(const char* json, size_t length) {
  JsonDocument doc;
  const DeserializationError error = deserializeJson(doc, json, length);
  if (error) {
    Serial.printf("Invalid JSON: %s\n", error.c_str());
    JsonDocument response;
    response["ok"] = false;
    response["error"] = "invalid_json";
    sendJson(response);
    return;
  }

  const char* command = doc["cmd"] | "";
  if (command[0] == '\0') {
    Serial.println("JSON must contain a non-empty string field named 'cmd'");
    JsonDocument response;
    response["ok"] = false;
    response["error"] = "missing_cmd";
    sendJson(response);
    return;
  }

  Serial.printf("Received command: %s\n", command);
  serializeJsonPretty(doc, Serial);
  Serial.println();

  JsonDocument response;
  addRequestId(response, doc);
  response["cmd"] = command;

  if (strcmp(command, "light") == 0) {
    if (!doc["state"].is<bool>()) {
      response["ok"] = false;
      response["error"] = "light_state_must_be_boolean";
    } else {
      const bool turnOn = doc["state"].as<bool>();
      response["ok"] = setLightPosition(turnOn);
      response["state"] = turnOn;
      if (!response["ok"].as<bool>()) response["error"] = "servo_not_ready";
    }
  } else if (strcmp(command, "servo") == 0) {
    if (!doc["angle"].is<int>()) {
      response["ok"] = false;
      response["error"] = "servo_angle_must_be_integer";
    } else {
      const int angle = doc["angle"].as<int>();
      response["ok"] = moveServoTo(angle);
      response["angle"] = angle;
      if (!response["ok"].as<bool>()) response["error"] = "servo_not_ready_or_angle_out_of_range";
    }
  } else if (strcmp(command, "ac") == 0) {
    handleAcCommand(doc, response);
  } else if (strcmp(command, "ping") == 0) {
    response["ok"] = true;
  } else {
    response["ok"] = false;
    response["error"] = "unsupported_command";
  }
  sendJson(response);
}

void setup() {
  Serial.begin(115200);
  delay(200);
  Serial.println("Starting ESP32-C3 BLE GATT JSON device");

  g_greeAc.begin();
  g_greeAc.setPower(false);
  g_greeAc.setMode(kGreeCool);
  g_greeAc.setTemp(24);
  g_greeAc.setFan(kGreeFanAuto);
  g_greeAc.setSwingVertical(false, kGreeSwingLastPos);
  g_greeAc.setSwingHorizontal(kGreeSwingHOff);
  g_greeAc.setSleep(false);
  Serial.printf("GREE IR transmitter ready on GPIO%d (model YBOFB)\n", IR_TRANSMIT_PIN);

  g_lightServo.setPeriodHertz(50);
  g_lightServo.attach(LIGHT_SERVO_PIN, LIGHT_SERVO_MIN_PULSE_US, LIGHT_SERVO_MAX_PULSE_US);
  g_lightServoReady = g_lightServo.attached();
  if (g_lightServoReady) {
    g_lightServo.write(LIGHT_SERVO_INITIAL_ANGLE);
    delay(500);
    Serial.printf("Light servo ready on GPIO%d; initial=%d, ON=%d, OFF=%d\n",
                  LIGHT_SERVO_PIN, LIGHT_SERVO_INITIAL_ANGLE,
                  LIGHT_SERVO_ON_ANGLE, LIGHT_SERVO_OFF_ANGLE);
  } else {
    Serial.printf("ERROR: servo could not attach to GPIO%d\n", LIGHT_SERVO_PIN);
  }

  NimBLEDevice::init(BLE_DEVICE_NAME);
  NimBLEDevice::setMTU(247);
  NimBLEServer* server = NimBLEDevice::createServer();
  server->setCallbacks(new ServerCallbacks());

  NimBLEService* service = server->createService(BLE_SERVICE_UUID);
  NimBLECharacteristic* commandCharacteristic = service->createCharacteristic(
      BLE_COMMAND_UUID,
      NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_NR);
  commandCharacteristic->setCallbacks(new CommandCallbacks());

  g_responseCharacteristic = service->createCharacteristic(
      BLE_RESPONSE_UUID,
      NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::NOTIFY);
  g_responseCharacteristic->setValue("{\"ready\":true}");
  service->start();

  NimBLEAdvertising* advertising = NimBLEDevice::getAdvertising();
  NimBLEAdvertisementData primaryAdvertisement;
  NimBLEAdvertisementData scanResponse;

  // Keep the 128-bit service UUID in the primary packet so scanners can match
  // it without requesting scan response data. Put the longer name in scan response.
  const bool primaryReady = primaryAdvertisement.setFlags(0x06) &&
                            primaryAdvertisement.setCompleteServices(NimBLEUUID(BLE_SERVICE_UUID));
  const bool scanResponseReady = scanResponse.setName(BLE_DEVICE_NAME);
  advertising->enableScanResponse(true);
  if (!primaryReady || !scanResponseReady ||
      !advertising->setAdvertisementData(primaryAdvertisement) ||
      !advertising->setScanResponseData(scanResponse)) {
    Serial.println("ERROR: failed to configure BLE advertising payloads");
    return;
  }
  NimBLEDevice::startAdvertising();
  Serial.printf("Advertising as %s\n", BLE_DEVICE_NAME);
  Serial.printf("Service UUID: %s\nCommand UUID: %s\nResponse UUID: %s\n",
                BLE_SERVICE_UUID, BLE_COMMAND_UUID, BLE_RESPONSE_UUID);
}

void loop() {
  char command[MAX_COMMAND_BYTES + 1];
  size_t length = 0;
  bool pending = false;
  portENTER_CRITICAL(&g_rxMux);
  if (g_rxPending) {
    pending = true;
    length = g_rxLength;
    memcpy(command, g_rxBuffer, length + 1);
    g_rxPending = false;
  }
  portEXIT_CRITICAL(&g_rxMux);

  if (pending) {
    if (length == 0) {
      JsonDocument response;
      response["ok"] = false;
      response["error"] = "command_too_long";
      sendJson(response);
      Serial.println("Dropped command: empty or larger than MAX_COMMAND_BYTES");
    } else {
      handleCommand(command, length);
    }
  }

  delay(5);
}

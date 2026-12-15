#pragma once

// IR transmitter signal input connects to this ESP32-C3 GPIO.
// GPIO4 is already used by the wall-switch servo.
#define IR_TRANSMIT_PIN 5

// The captured Huawei cool/on frame has ModelA=0, matching the YBOFB profile.
#define IR_GREE_REMOTE_MODEL gree_ac_remote_model_t::YBOFB

// Huawei Smart Remote captures for GREE cooling at 26 C. These are complete
// eight-byte GREE state frames in IRremoteESP8266 byte order.
static constexpr uint8_t GREE_COOL_26C_POWER_ON[8] = {
    0x29, 0x0A, 0x20, 0x50, 0x00, 0x40, 0x00, 0x10};
static constexpr uint8_t GREE_COOL_26C_POWER_OFF[8] = {
    0x21, 0x0A, 0x20, 0x50, 0x00, 0x40, 0x00, 0x90};

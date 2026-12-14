#pragma once

// PWM signal wire from the servo connects to ESP32-C3 GPIO4.
#define LIGHT_SERVO_PIN 4

// Calibrate these three positions for the physical switch and servo mounting.
// Start with the servo arm clear of the rocker at REST. The ON/OFF press angles
// should move the arm toward the corresponding side of the rocker.
#define LIGHT_SERVO_REST_ANGLE       90
#define LIGHT_SERVO_ON_PRESS_ANGLE   70
#define LIGHT_SERVO_OFF_PRESS_ANGLE 110

// Standard hobby servo pulse range and press duration. Adjust pulse limits only
// if required by the servo datasheet; narrow them if the servo hits its stops.
#define LIGHT_SERVO_MIN_PULSE_US 500
#define LIGHT_SERVO_MAX_PULSE_US 2500
#define LIGHT_SWITCH_PRESS_MS 250
#define LIGHT_SERVO_SETTLE_MS 250

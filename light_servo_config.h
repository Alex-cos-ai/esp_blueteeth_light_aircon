#pragma once

// PWM signal wire from the servo connects to ESP32-C3 GPIO4.
#define LIGHT_SERVO_PIN 4

// Calibrate the servo positions for the physical switch and mounting.
// Each light command moves to its target and keeps holding that angle.
#define LIGHT_SERVO_INITIAL_ANGLE 90
#define LIGHT_SERVO_ON_ANGLE      70
#define LIGHT_SERVO_OFF_ANGLE    110

// Standard hobby servo pulse range. Adjust pulse limits only if required by
// the servo datasheet; narrow them if the servo hits its mechanical stops.
#define LIGHT_SERVO_MIN_PULSE_US 500
#define LIGHT_SERVO_MAX_PULSE_US 2500
#define LIGHT_SERVO_SETTLE_MS 500

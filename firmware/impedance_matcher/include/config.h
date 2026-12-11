#pragma once

// Pins
#define ENC_A        38
#define ENC_B        39
#define ENC_BTN      40
#define SCROLL_DIR   1  // +1 normal, -1 reversed
#define STEP_PIN_1   2
#define DIR_PIN_1    3
#define STEP_PIN_2   9
#define DIR_PIN_2    10
#define FWD_PIN      24
#define REV_PIN      25
#define TRANSMIT_PIN 31
#define FAN_PIN      23  // AHCT inverter: LOW = full speed; future PWM must be inverted, 25 kHz

// Comms
#ifndef MATCHING_USE_DRIVER_UART
// Existing hardware runs from STEP/DIR and the module's straps/VREF.
// The revised carrier supports BTT TMC2209 V1.3 single-wire UART.
// Enable for bench testing; returning to 0 also requires a driver power cycle.
#define MATCHING_USE_DRIVER_UART 0
#endif
#define CONTROL_BAUD         500000    // USB serial to host (live.py / plot logging); keep in sync with telemetry.py BAUD
#define MATCHING_UART_BAUD    500000
#define MATCHING_SERIAL_PORT_1 Serial2 // Teensy RX 7, TX 8 through R18
#define MATCHING_SERIAL_PORT_2 Serial7 // Teensy RX 28, TX 29 through R19
#define DRIVER_RX_PIN_1       7
#define DRIVER_TX_PIN_1       8
#define DRIVER_RX_PIN_2       28
#define DRIVER_TX_PIN_2       29

// Display
#define SCREEN_W 128
#define SCREEN_H 64

// Motion
#define MOTOR_MIN_DEG      0
#define MOTOR_MAX_DEG      180
#define MOTOR_STEP_SIZE    5           // angle step size while editing motor in Manual mode
#define HOMING_BACKOFF_RAD (-PI)       // drive to hard stop
#define HOMING_CENTER_RAD  (PI / 2.0f) // re-center after homing

// Matching
#define AUTO_MIN_FORWARD_V 0.05f       // Minimum forward detector voltage the Teensy must read before Auto can move the motors
                                       // Set to 50mV - RF-off readings were 0.2-0.4mV, RF-on was 110mV
#define VSWR_MATCH_ENTER 1.2f          // declare match below this; keep in sync with telemetry.py VSWR_MATCH
#define VSWR_MATCH_EXIT  1.4f          // drop match above this; keep in sync with telemetry.py VSWR_UNMATCH

// Scheduling/UI
#define DISPLAY_THROTTLE_AUTO_HOME_MS 300u
#define SCHED_UI_FRAME_MS             16u
#define SETTINGS_MENU_AFK_MS          15000u

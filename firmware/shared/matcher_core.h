#pragma once

#include <Arduino.h>
#include <TMCStepper.h>
#include <math.h>
#include "../impedance_matcher/include/config.h"

#define R_SENSE       0.11f
// Separate UART buses; both modules strap MS1=GND, MS2=3.3V (address 2).
#define DRV_ADDRESS_1 0b10
#define DRV_ADDRESS_2 0b10

#define STEP_DELAY          200

// Mechanical: rad -> full steps x microsteps (MAX_ROT is half a turn of travel)
#define STEPS_PER_RAD       63.66197f
constexpr int MOTOR1_MICROSTEPS = 16;
constexpr int MOTOR2_MICROSTEPS = 64;
#define MAX_ROT             3.14159f
#define GRAD_SCALE          0.025f
#define MAX_STEPSIZE        (PI / 36.0f)
#define MIN_STEPSIZE        (PI / 700.0f)

#define VSWR_SAMPLES 300

// State defined in each sketch's main translation unit
extern float motor1Rad;
extern float motor2Rad;
extern bool  atMatch;
extern float lastVSWR;
extern float lastFwdV;
extern float lastRevV;
extern bool  csvStreamEnabled;

inline bool initMotorDriver(TMC2209Stepper &driver) {
  // Check the actual chip and strap inputs before changing any configuration.
  if (driver.version() != 0x21 || driver.ms1() || !driver.ms2()) return false;

  const uint32_t previous = driver.GCONF();
  const uint8_t writesBefore = driver.IFCNT();
  // Enable UART operation while retaining hardware microsteps and current/VREF.
  // Do not write CHOPCONF or IHOLD_IRUN without known motor/module ratings.
  const uint32_t configured = (previous | (1UL << 6)) & ~(1UL << 7);
  driver.GCONF(configured);

  const uint8_t writesAfter = driver.IFCNT();
  return static_cast<uint8_t>(writesAfter - writesBefore) == 1 &&
         driver.GCONF() == configured;
}

inline bool initMotorDrivers(TMC2209Stepper &driver1, TMC2209Stepper &driver2) {
#if !MATCHING_USE_DRIVER_UART
  // Release the single-wire UART connections for hardware standalone control.
  // Power-cycle the drivers after reverting from a UART-enabled build.
  (void)driver1;
  (void)driver2;
  pinMode(DRIVER_RX_PIN_1, INPUT);
  pinMode(DRIVER_TX_PIN_1, INPUT);
  pinMode(DRIVER_RX_PIN_2, INPUT);
  pinMode(DRIVER_TX_PIN_2, INPUT);
  delay(500);
  Serial.println("Motor control: standalone STEP/DIR; driver UART disabled.");
  return true;  // Configuration selected; this does not detect driver presence.
#else
  MATCHING_SERIAL_PORT_1.begin(MATCHING_UART_BAUD, SERIAL_8N1);
  MATCHING_SERIAL_PORT_2.begin(MATCHING_UART_BAUD, SERIAL_8N1);
  delay(500);
  const bool ready1 = initMotorDriver(driver1);
  const bool ready2 = initMotorDriver(driver2);
  if (!ready1) Serial.println("ERR DRIVER1 UART/straps: check Serial2, address 2 and PDN_UART wiring");
  if (!ready2) Serial.println("ERR DRIVER2 UART/straps: check Serial7, address 2 and PDN_UART wiring");
  return ready1 && ready2;
#endif
}

inline float readMilliVolts(int pin) {
  return (analogRead(pin) / 4095.0f) * 3300.0f;
}

inline int ceilToInt(float value) {
  int truncated = (int)value;
  return (value > truncated) ? truncated + 1 : truncated;
}

inline void takeStep(int stepPin) {
  digitalWrite(stepPin, HIGH);
  delayMicroseconds(STEP_DELAY / 2);
  digitalWrite(stepPin, LOW);
  delayMicroseconds(STEP_DELAY / 2);
}

inline float turnByRad(int stepPin, int dirPin,
                       float rads, float &motorRad, bool ignoreLimits = false) {
  if (rads == 0.0f) return 0.0f;

  bool  isNeg         = (rads < 0.0f);
  const float stepsPerRad = STEPS_PER_RAD *
    (stepPin == STEP_PIN_1 ? MOTOR1_MICROSTEPS : MOTOR2_MICROSTEPS);
  int   totalSteps    = ceilToInt((isNeg ? -rads : rads) * stepsPerRad);
  float stepIncrement = 1.0f / stepsPerRad;
  float posChange     = isNeg ? -stepIncrement : stepIncrement;
  int   stepsTaken    = 0;

  digitalWrite(dirPin, isNeg);

  for (int i = 0; i < totalSteps; i++) {
    if (!ignoreLimits) {
      if ((motorRad >= MAX_ROT && posChange > 0.0f) ||
          (motorRad <= 0.0f   && posChange < 0.0f)) {
        Serial.println("MOTOR LIMIT REACHED");
        break;
      }
    }
    takeStep(stepPin);
    motorRad += posChange;
    stepsTaken++;
  }
  return stepsTaken * posChange;
}

inline float measureLoss(int fwd, int rev) {
  float sumFwd = 0.0f, sumRev = 0.0f;
  for (int i = 0; i < VSWR_SAMPLES; i++) {
    sumFwd += readMilliVolts(fwd);
    sumRev += readMilliVolts(rev);
    delayMicroseconds(15);
  }
  float avgFwd = sumFwd / VSWR_SAMPLES;
  float avgRev = sumRev / VSWR_SAMPLES;

  lastFwdV = avgFwd / 1000.0f;
  lastRevV = avgRev / 1000.0f;

  float denom = (avgFwd - avgRev);
  float vswr  = (denom > 0.0f) ? (avgFwd + avgRev) / denom : 99.0f;
  lastVSWR    = vswr;

  // Cost minimized by coord descent
  // Squared distance from ideal VSWR=1
  float loss = (vswr - 1.0f) * (vswr - 1.0f);

  if (vswr > VSWR_MATCH_EXIT)  atMatch = false;
  if (vswr < VSWR_MATCH_ENTER) atMatch = true;

  if (csvStreamEnabled) {
    Serial.print("VSWR_CSV,");
    Serial.print(millis());
    Serial.print(",");  Serial.print(vswr, 6);
    Serial.print(",");  Serial.print(lastFwdV, 6);
    Serial.print(",");  Serial.print(lastRevV, 6);
    Serial.print(",");  Serial.print(motor1Rad, 6);
    Serial.print(",");  Serial.print(motor2Rad, 6);
    Serial.print(",");  Serial.println(atMatch ? 1 : 0);
  }

  return loss;
}

inline float clampMagnitude(float value, float minMag, float maxMag) {
  float mag  = (value < 0.0f) ? -value : value;
  float sign = (value < 0.0f) ? -1.0f  : 1.0f;
  if (mag > maxMag) return maxMag * sign;
  if (mag < minMag) return minMag * sign;
  return value;
}

// Gate motion on a measurable forward signal and a valid detector ratio.
inline bool autoTuningSignalValid() {
  return lastFwdV >= AUTO_MIN_FORWARD_V && lastFwdV > lastRevV;
}

inline void calcGradAndStep(int stepPin, int dirPin,
                            float &gradient, float &motorRad) {
  float initialCost   = measureLoss(FWD_PIN, REV_PIN);
  if (!autoTuningSignalValid()) return;
  float commandedStep = clampMagnitude(gradient * GRAD_SCALE, MIN_STEPSIZE, MAX_STEPSIZE);

  if (motorRad >= MAX_ROT - MIN_STEPSIZE) commandedStep = -MIN_STEPSIZE;
  if (motorRad <= MIN_STEPSIZE)           commandedStep =  MIN_STEPSIZE;

  float actualTravel = turnByRad(stepPin, dirPin, commandedStep, motorRad);
  delay(5);
  if (actualTravel != 0.0f)
    gradient = (initialCost - measureLoss(FWD_PIN, REV_PIN)) / actualTravel;
}

inline float radToDeg(float rad) {
  return rad * (180.0f / PI);
}

inline long clampDeg(float rad) {
  return constrain(lroundf(radToDeg(rad)), (long)MOTOR_MIN_DEG, (long)MOTOR_MAX_DEG);
}

// Back off to the hard stop, zero the reference, then re-center
inline void runHomingSequence() {
  turnByRad(STEP_PIN_1, DIR_PIN_1, HOMING_BACKOFF_RAD, motor1Rad, true);
  turnByRad(STEP_PIN_2, DIR_PIN_2, HOMING_BACKOFF_RAD, motor2Rad, true);
  motor1Rad = 0.0f;
  motor2Rad = 0.0f;
  turnByRad(STEP_PIN_1, DIR_PIN_1, HOMING_CENTER_RAD, motor1Rad, true);
  turnByRad(STEP_PIN_2, DIR_PIN_2, HOMING_CENTER_RAD, motor2Rad, true);
}

// One coordinate-descent tick: step both axes toward match, or just sample once matched
inline void autoMatchStep(float &gradient1, float &gradient2) {
  if (!atMatch) {
    calcGradAndStep(STEP_PIN_1, DIR_PIN_1, gradient1, motor1Rad);
    calcGradAndStep(STEP_PIN_2, DIR_PIN_2, gradient2, motor2Rad);
  } else {
    measureLoss(FWD_PIN, REV_PIN);
  }
}

// Absolute move: drive one axis to posDeg degrees from its current position
inline void setMotorStep(int stepPin, int dirPin,
                         long posDeg, float &motorRad) {
  float targetRad = posDeg * (PI / 180.0f);
  float delta     = targetRad - motorRad;
  turnByRad(stepPin, dirPin, delta, motorRad);
}

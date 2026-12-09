// Pin map and timing for one factory zone (one ESP32).
// Gas sensors use ADC1 pins (32-39) only: ADC2 stops working while Wi-Fi is on.
#pragma once

#include <stdint.h>

namespace cfg {

constexpr const char* kNodeId = "zone1";

// Inputs
constexpr uint8_t kPinCh4[3] = {32, 33, 34};  // potentiometers 1-3: redundant methane sensors
constexpr uint8_t kPinCo = 35;                 // potentiometer 4: CO sensor
constexpr uint8_t kPinDht = 15;                // DHT22 temperature/humidity
constexpr uint8_t kPinResetButton = 4;         // to GND, internal pull-up

// Outputs
constexpr uint8_t kPinLedGreen = 14;
constexpr uint8_t kPinLedYellow = 27;
constexpr uint8_t kPinLedRed = 26;
constexpr uint8_t kPinBuzzer = 25;
constexpr uint8_t kPinRelayFan = 18;    // HIGH = fan ON
constexpr uint8_t kPinRelayValve = 19;  // HIGH = valve OPEN (de-energised = closed, fail-safe)

// Sensor scaling: full ADC range (0-4095) maps to these values.
constexpr float kCh4FullScaleLel = 100.0f;
constexpr float kCoFullScalePpm = 500.0f;

// Timing
constexpr uint32_t kSafetyPeriodMs = 100;
constexpr uint32_t kAlarmPeriodMs = 50;
constexpr uint32_t kTelemetryPeriodMs = 2000;
constexpr uint32_t kButtonDebounceMs = 50;
constexpr uint16_t kBuzzerFreqHz = 2000;

}  // namespace cfg

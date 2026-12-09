// 2-out-of-3 (2oo3) voting for the three redundant methane sensors.
// Pure logic: no Arduino or hardware includes, so it runs in native unit tests.
#pragma once

#include <stdint.h>

namespace safety {

constexpr int kSensorCount = 3;

// A healthy sensor must be within this many %LEL of the voted value.
constexpr float kVoteToleranceLel = 5.0f;

// Readings outside this range cannot come from a working sensor.
constexpr float kMinPlausibleLel = -5.0f;
constexpr float kMaxPlausibleLel = 105.0f;

struct VoteResult {
    bool ok;                    // false = fewer than 2 sensors agree -> SENSOR_FAULT
    float voted;                // trusted value in %LEL (only meaningful if ok)
    bool faulty[kSensorCount];  // per-sensor fault flag
    uint8_t faultyCount;
};

// Pass NaN for a sensor that returned no reading.
VoteResult vote2oo3(const float readings[kSensorCount]);

}  // namespace safety

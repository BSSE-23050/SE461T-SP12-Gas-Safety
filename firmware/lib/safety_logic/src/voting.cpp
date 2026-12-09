#include "voting.h"

#include <math.h>

namespace safety {

namespace {

bool plausible(float v) {
    return !isnan(v) && !isinf(v) && v >= kMinPlausibleLel && v <= kMaxPlausibleLel;
}

float median3(float a, float b, float c) {
    if (a > b) { float t = a; a = b; b = t; }
    if (b > c) { float t = b; b = c; c = t; }
    if (a > b) { float t = a; a = b; b = t; }
    return b;
}

}  // namespace

VoteResult vote2oo3(const float readings[kSensorCount]) {
    VoteResult r{};
    r.ok = false;
    r.voted = NAN;

    int validIdx[kSensorCount];
    int validCount = 0;
    for (int i = 0; i < kSensorCount; ++i) {
        if (plausible(readings[i])) {
            validIdx[validCount++] = i;
        } else {
            r.faulty[i] = true;  // dead or out-of-range sensor
        }
    }

    float reference = NAN;
    if (validCount == 3) {
        // The median ignores one wild sensor automatically.
        reference = median3(readings[0], readings[1], readings[2]);
    } else if (validCount == 2) {
        // Two left: they must agree with each other.
        float a = readings[validIdx[0]];
        float b = readings[validIdx[1]];
        if (fabsf(a - b) <= kVoteToleranceLel) {
            reference = (a + b) / 2.0f;
        } else {
            r.faulty[validIdx[0]] = true;
            r.faulty[validIdx[1]] = true;
        }
    } else {
        // 0 or 1 valid sensors: nothing to vote with.
        for (int i = 0; i < validCount; ++i) r.faulty[validIdx[i]] = true;
    }

    if (!isnan(reference)) {
        for (int i = 0; i < validCount; ++i) {
            int idx = validIdx[i];
            if (fabsf(readings[idx] - reference) > kVoteToleranceLel) r.faulty[idx] = true;
        }
    }

    float sum = 0.0f;
    int healthy = 0;
    for (int i = 0; i < kSensorCount; ++i) {
        if (r.faulty[i]) {
            r.faultyCount++;
        } else {
            sum += readings[i];
            healthy++;
        }
    }

    if (healthy >= 2) {
        r.ok = true;
        r.voted = (validCount == 3 && healthy == 3) ? reference : sum / healthy;
    }
    return r;
}

}  // namespace safety

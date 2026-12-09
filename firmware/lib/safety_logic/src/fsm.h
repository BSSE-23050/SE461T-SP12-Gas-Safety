// Safety state machine. Pure logic: the caller passes the time, so it can be
// tested on a PC without FreeRTOS or real hardware.
#pragma once

#include <stdint.h>

namespace safety {

enum class State : uint8_t { WARMUP, SAFE, WARNING, DANGER, SHUTOFF, SENSOR_FAULT };

const char* stateName(State s);

// Thresholds. "Clear" values are lower than "enter" values (hysteresis), so the
// alarm does not flicker when the gas level sits right on a limit.
struct Thresholds {
    float ch4WarnLel = 10.0f;
    float ch4WarnClearLel = 8.0f;
    float ch4DangerLel = 20.0f;
    float ch4DangerClearLel = 18.0f;
    float coWarnPpm = 35.0f;
    float coWarnClearPpm = 30.0f;
    float coDangerPpm = 100.0f;
    float coDangerClearPpm = 90.0f;
    uint32_t warmupMs = 5000;
    uint32_t dangerToShutoffMs = 3000;
    // Voting must fail continuously this long before SENSOR_FAULT. Gas does not
    // reach three sensors at the same instant, so a brief disagreement is normal.
    uint32_t faultConfirmMs = 1000;
};

struct FsmInput {
    uint32_t nowMs;
    bool voteOk;        // result of 2oo3 voting
    float ch4Lel;       // voted methane, %LEL
    float coPpm;        // CO, ppm
    bool anomaly;       // TinyML anomaly flag (Phase 7); false until then
    bool resetPressed;  // reset button edge (pressed this cycle)
};

enum class Buzzer : uint8_t { OFF, BEEP, CONTINUOUS };

struct Outputs {
    bool green;
    bool yellow;
    bool red;
    bool yellowBlink;  // WARMUP blinks yellow
    Buzzer buzzer;
    bool fanOn;
    bool valveOpen;  // gas may flow only when true (fail-safe: closed by default)
};

Outputs outputsFor(State s);

class SafetyFsm {
public:
    explicit SafetyFsm(const Thresholds& t = Thresholds());

    // Run one cycle (every 100 ms). Returns the new state.
    State step(const FsmInput& in);

    State state() const { return state_; }
    bool changedLastStep() const { return changed_; }

private:
    bool gasClear(const FsmInput& in) const;  // below the warning "clear" limits
    State levelState(const FsmInput& in) const;
    void enter(State s, uint32_t nowMs);

    Thresholds t_;
    State state_ = State::WARMUP;
    bool started_ = false;
    uint32_t bootMs_ = 0;
    uint32_t dangerSinceMs_ = 0;
    bool votePending_ = false;  // vote failing, not yet confirmed as a fault
    uint32_t voteFailSinceMs_ = 0;
    bool changed_ = false;
};

}  // namespace safety

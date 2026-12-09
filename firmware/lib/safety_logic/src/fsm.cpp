#include "fsm.h"

namespace safety {

const char* stateName(State s) {
    switch (s) {
        case State::WARMUP: return "WARMUP";
        case State::SAFE: return "SAFE";
        case State::WARNING: return "WARNING";
        case State::DANGER: return "DANGER";
        case State::SHUTOFF: return "SHUTOFF";
        case State::SENSOR_FAULT: return "SENSOR_FAULT";
    }
    return "UNKNOWN";
}

Outputs outputsFor(State s) {
    Outputs o{};
    switch (s) {
        case State::WARMUP:
            o.yellowBlink = true;
            o.valveOpen = false;  // no gas until sensors are trusted
            break;
        case State::SAFE:
            o.green = true;
            o.valveOpen = true;
            break;
        case State::WARNING:
            o.yellow = true;
            o.buzzer = Buzzer::BEEP;
            o.fanOn = true;
            o.valveOpen = true;
            break;
        case State::DANGER:
            o.red = true;
            o.buzzer = Buzzer::CONTINUOUS;
            o.fanOn = true;
            o.valveOpen = true;  // closes after dangerToShutoffMs -> SHUTOFF
            break;
        case State::SHUTOFF:
            o.red = true;
            o.buzzer = Buzzer::CONTINUOUS;
            o.fanOn = true;
            o.valveOpen = false;
            break;
        case State::SENSOR_FAULT:
            o.yellow = true;
            o.red = true;
            o.buzzer = Buzzer::BEEP;
            o.fanOn = true;
            o.valveOpen = false;  // no trustworthy data -> fail safe
            break;
    }
    return o;
}

SafetyFsm::SafetyFsm(const Thresholds& t) : t_(t) {}

bool SafetyFsm::gasClear(const FsmInput& in) const {
    return in.ch4Lel < t_.ch4WarnClearLel && in.coPpm < t_.coWarnClearPpm;
}

State SafetyFsm::levelState(const FsmInput& in) const {
    const bool inDanger = state_ == State::DANGER;
    const bool inAlarm = state_ == State::WARNING || inDanger;

    if (in.ch4Lel >= t_.ch4DangerLel || in.coPpm >= t_.coDangerPpm) return State::DANGER;
    if (inDanger && (in.ch4Lel >= t_.ch4DangerClearLel || in.coPpm >= t_.coDangerClearPpm))
        return State::DANGER;
    if (in.ch4Lel >= t_.ch4WarnLel || in.coPpm >= t_.coWarnPpm) return State::WARNING;
    if (inAlarm && (in.ch4Lel >= t_.ch4WarnClearLel || in.coPpm >= t_.coWarnClearPpm))
        return State::WARNING;
    if (in.anomaly) return State::WARNING;  // TinyML can raise an early warning
    return State::SAFE;
}

void SafetyFsm::enter(State s, uint32_t nowMs) {
    if (s == state_) return;
    if (s == State::DANGER) dangerSinceMs_ = nowMs;
    state_ = s;
    changed_ = true;
}

State SafetyFsm::step(const FsmInput& in) {
    changed_ = false;
    if (!started_) {
        started_ = true;
        bootMs_ = in.nowMs;
    }

    // SHUTOFF is latched: only a reset with clear gas releases it.
    if (state_ == State::SHUTOFF) {
        if (in.resetPressed && in.voteOk && gasClear(in)) enter(State::SAFE, in.nowMs);
        return state_;
    }

    if (state_ == State::WARMUP) {
        if (in.nowMs - bootMs_ < t_.warmupMs) return state_;
    }

    if (!in.voteOk) {
        if (!votePending_) {
            votePending_ = true;
            voteFailSinceMs_ = in.nowMs;
        }
        if (state_ == State::SENSOR_FAULT ||
            in.nowMs - voteFailSinceMs_ >= t_.faultConfirmMs) {
            enter(State::SENSOR_FAULT, in.nowMs);
            return state_;
        }
        // Not confirmed yet: hold the current state, but never delay a shutoff
        // that is already due.
        if (state_ == State::DANGER && in.nowMs - dangerSinceMs_ >= t_.dangerToShutoffMs) {
            enter(State::SHUTOFF, in.nowMs);
        }
        return state_;
    }
    votePending_ = false;

    // SENSOR_FAULT is also latched: the valve was closed for safety, so a
    // person must confirm with the reset button before gas flows again.
    if (state_ == State::SENSOR_FAULT) {
        if (!in.resetPressed) return state_;
        if (!gasClear(in)) {
            enter(levelState(in), in.nowMs);
            return state_;
        }
        enter(State::SAFE, in.nowMs);
        return state_;
    }

    State next = levelState(in);
    if (state_ == State::DANGER && next == State::DANGER) {
        if (in.anomaly || in.nowMs - dangerSinceMs_ >= t_.dangerToShutoffMs) {
            enter(State::SHUTOFF, in.nowMs);
            return state_;
        }
    }
    enter(next, in.nowMs);
    return state_;
}

}  // namespace safety

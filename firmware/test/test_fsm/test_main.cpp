// Fault-injection tests for the safety state machine (fake time, fake sensors):
//   pio test -e native
#include <math.h>
#include <unity.h>

#include "fsm.h"
#include "voting.h"

using safety::FsmInput;
using safety::SafetyFsm;
using safety::State;

static uint32_t now;
static SafetyFsm* fsm;

void setUp() {
    now = 0;
    static SafetyFsm instance;
    instance = SafetyFsm();
    fsm = &instance;
}
void tearDown() {}

// Feed 3 methane readings through voting, then the FSM, advancing 100 ms.
static State tick(float a, float b, float c, float co = 0.0f, bool reset = false,
                  bool anomaly = false) {
    const float r[3] = {a, b, c};
    safety::VoteResult v = safety::vote2oo3(r);
    FsmInput in{};
    in.nowMs = now;
    in.voteOk = v.ok;
    in.ch4Lel = v.ok ? v.voted : 0.0f;
    in.coPpm = co;
    in.anomaly = anomaly;
    in.resetPressed = reset;
    State s = fsm->step(in);
    now += 100;
    return s;
}

static State tickFor(uint32_t ms, float ch4, float co = 0.0f) {
    State s = fsm->state();
    for (uint32_t t = 0; t < ms; t += 100) s = tick(ch4, ch4, ch4, co);
    return s;
}

static void warmUp() { TEST_ASSERT_EQUAL(State::SAFE, tickFor(5100, 2.0f)); }

void test_warmup_ignores_gas() {
    TEST_ASSERT_EQUAL(State::WARMUP, tick(50, 50, 50));
    TEST_ASSERT_EQUAL(State::WARMUP, tickFor(4000, 50.0f));
    TEST_ASSERT_FALSE(safety::outputsFor(State::WARMUP).buzzer != safety::Buzzer::OFF);
}

void test_slow_leak_goes_through_every_state() {
    warmUp();
    TEST_ASSERT_EQUAL(State::SAFE, tickFor(500, 5.0f));
    TEST_ASSERT_EQUAL(State::WARNING, tickFor(500, 12.0f));
    TEST_ASSERT_EQUAL(State::DANGER, tick(22, 22, 22));
    TEST_ASSERT_EQUAL(State::DANGER, tickFor(2500, 22.0f));
    TEST_ASSERT_EQUAL(State::SHUTOFF, tickFor(600, 22.0f));
    TEST_ASSERT_FALSE(safety::outputsFor(State::SHUTOFF).valveOpen);
}

void test_short_danger_spike_does_not_shut_off() {
    warmUp();
    tickFor(1000, 25.0f);
    TEST_ASSERT_EQUAL(State::DANGER, fsm->state());
    TEST_ASSERT_EQUAL(State::SAFE, tickFor(500, 3.0f));
}

void test_hysteresis_holds_warning_between_8_and_10() {
    warmUp();
    TEST_ASSERT_EQUAL(State::WARNING, tick(11, 11, 11));
    TEST_ASSERT_EQUAL(State::WARNING, tickFor(1000, 9.0f));
    TEST_ASSERT_EQUAL(State::SAFE, tick(7, 7, 7));
    TEST_ASSERT_EQUAL(State::SAFE, tickFor(1000, 9.0f));  // 9 is below the 10 entry limit
}

void test_co_alone_triggers_alarm() {
    warmUp();
    TEST_ASSERT_EQUAL(State::WARNING, tickFor(200, 2.0f, 40.0f));
    TEST_ASSERT_EQUAL(State::DANGER, tickFor(200, 2.0f, 120.0f));
}

void test_reset_while_gas_high_stays_shutoff() {
    warmUp();
    tickFor(3500, 30.0f);
    TEST_ASSERT_EQUAL(State::SHUTOFF, fsm->state());
    TEST_ASSERT_EQUAL(State::SHUTOFF, tick(30, 30, 30, 0, true));
    // Gas gone but no reset yet: still latched
    TEST_ASSERT_EQUAL(State::SHUTOFF, tickFor(2000, 2.0f));
    // Gas gone AND reset pressed: back to SAFE
    TEST_ASSERT_EQUAL(State::SAFE, tick(2, 2, 2, 0, true));
}

void test_one_bad_sensor_is_ignored() {
    warmUp();
    TEST_ASSERT_EQUAL(State::SAFE, tickFor(1000, 2.0f));
    for (int i = 0; i < 10; ++i) TEST_ASSERT_EQUAL(State::SAFE, tick(2, 2, 95));
}

static State tickDisagreeFor(uint32_t ms) {
    State s = fsm->state();
    for (uint32_t t = 0; t < ms; t += 100) s = tick(NAN, NAN, 12);
    return s;
}

void test_brief_disagreement_is_not_a_fault() {
    warmUp();
    // Turning knobs one at a time: sensors disagree for a moment (Wokwi test T16)
    TEST_ASSERT_EQUAL(State::SAFE, tickDisagreeFor(500));
    TEST_ASSERT_EQUAL(State::SAFE, tickFor(500, 2.0f));
}

void test_leak_while_knobs_turned_one_by_one_reaches_danger() {
    warmUp();
    tick(25, 0, 0);   // knob 1 up: only sensor 1 is off -> vote OK
    tick(25, 12, 0);  // knob 2 half way: all three disagree
    tick(25, 12, 0);
    TEST_ASSERT_EQUAL(State::DANGER, tick(25, 24, 0));  // settled: 2 of 3 agree
}

void test_disagreement_during_danger_still_shuts_off_on_time() {
    warmUp();
    TEST_ASSERT_EQUAL(State::DANGER, tick(25, 25, 25));
    tickFor(2500, 25.0f);
    TEST_ASSERT_EQUAL(State::SHUTOFF, tickDisagreeFor(700));
}

void test_two_dead_sensors_cause_sensor_fault() {
    warmUp();
    TEST_ASSERT_EQUAL(State::SAFE, tick(NAN, NAN, 12));
    TEST_ASSERT_EQUAL(State::SENSOR_FAULT, tickDisagreeFor(1000));
    safety::Outputs o = safety::outputsFor(State::SENSOR_FAULT);
    TEST_ASSERT_FALSE(o.valveOpen);
    TEST_ASSERT_TRUE(o.fanOn);
    // Sensors recover: stays latched until reset
    TEST_ASSERT_EQUAL(State::SENSOR_FAULT, tickFor(1000, 2.0f));
    TEST_ASSERT_EQUAL(State::SAFE, tick(2, 2, 2, 0, true));
}

void test_anomaly_during_danger_shuts_off_immediately() {
    warmUp();
    TEST_ASSERT_EQUAL(State::DANGER, tick(25, 25, 25));
    TEST_ASSERT_EQUAL(State::SHUTOFF, tick(25, 25, 25, 0, false, true));
}

void test_anomaly_in_safe_raises_early_warning() {
    warmUp();
    TEST_ASSERT_EQUAL(State::WARNING, tick(3, 3, 3, 0, false, true));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_warmup_ignores_gas);
    RUN_TEST(test_slow_leak_goes_through_every_state);
    RUN_TEST(test_short_danger_spike_does_not_shut_off);
    RUN_TEST(test_hysteresis_holds_warning_between_8_and_10);
    RUN_TEST(test_co_alone_triggers_alarm);
    RUN_TEST(test_reset_while_gas_high_stays_shutoff);
    RUN_TEST(test_one_bad_sensor_is_ignored);
    RUN_TEST(test_brief_disagreement_is_not_a_fault);
    RUN_TEST(test_leak_while_knobs_turned_one_by_one_reaches_danger);
    RUN_TEST(test_disagreement_during_danger_still_shuts_off_on_time);
    RUN_TEST(test_two_dead_sensors_cause_sensor_fault);
    RUN_TEST(test_anomaly_during_danger_shuts_off_immediately);
    RUN_TEST(test_anomaly_in_safe_raises_early_warning);
    return UNITY_END();
}

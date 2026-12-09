// Fault-injection tests for 2oo3 voting, run on a PC with fake sensor values:
//   pio test -e native
#include <math.h>
#include <unity.h>

#include "voting.h"

using safety::vote2oo3;
using safety::VoteResult;

void setUp() {}
void tearDown() {}

static VoteResult run(float a, float b, float c) {
    const float r[3] = {a, b, c};
    return vote2oo3(r);
}

void test_all_agree() {
    VoteResult v = run(12.0f, 12.5f, 11.8f);
    TEST_ASSERT_TRUE(v.ok);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 12.0f, v.voted);
    TEST_ASSERT_EQUAL_UINT8(0, v.faultyCount);
}

void test_one_sensor_spikes() {
    VoteResult v = run(10.0f, 11.0f, 90.0f);
    TEST_ASSERT_TRUE(v.ok);
    TEST_ASSERT_FLOAT_WITHIN(1.0f, 11.0f, v.voted);
    TEST_ASSERT_FALSE(v.faulty[0]);
    TEST_ASSERT_FALSE(v.faulty[1]);
    TEST_ASSERT_TRUE(v.faulty[2]);
}

void test_sensor_stuck_at_zero() {
    VoteResult v = run(0.0f, 15.0f, 16.0f);
    TEST_ASSERT_TRUE(v.ok);
    TEST_ASSERT_TRUE(v.faulty[0]);
    TEST_ASSERT_FLOAT_WITHIN(1.0f, 15.5f, v.voted);
}

void test_one_sensor_dead_others_agree() {
    VoteResult v = run(NAN, 14.0f, 15.0f);
    TEST_ASSERT_TRUE(v.ok);
    TEST_ASSERT_TRUE(v.faulty[0]);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 14.5f, v.voted);
}

void test_two_sensors_dead() {
    VoteResult v = run(NAN, NAN, 12.0f);
    TEST_ASSERT_FALSE(v.ok);
    TEST_ASSERT_EQUAL_UINT8(3, v.faultyCount);
}

void test_one_dead_others_disagree() {
    VoteResult v = run(NAN, 5.0f, 40.0f);
    TEST_ASSERT_FALSE(v.ok);
}

void test_all_disagree() {
    VoteResult v = run(0.0f, 50.0f, 100.0f);
    TEST_ASSERT_FALSE(v.ok);
    TEST_ASSERT_TRUE(v.faulty[0]);
    TEST_ASSERT_TRUE(v.faulty[2]);
}

void test_out_of_range_reading_is_faulty() {
    VoteResult v = run(250.0f, 9.0f, 9.5f);
    TEST_ASSERT_TRUE(v.ok);
    TEST_ASSERT_TRUE(v.faulty[0]);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_all_agree);
    RUN_TEST(test_one_sensor_spikes);
    RUN_TEST(test_sensor_stuck_at_zero);
    RUN_TEST(test_one_sensor_dead_others_agree);
    RUN_TEST(test_two_sensors_dead);
    RUN_TEST(test_one_dead_others_disagree);
    RUN_TEST(test_all_disagree);
    RUN_TEST(test_out_of_range_reading_is_faulty);
    return UNITY_END();
}

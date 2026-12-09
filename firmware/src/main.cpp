// SP-12 Gas Safety node: one ESP32 = one factory zone.
//
// FreeRTOS tasks (no delay() anywhere; tasks block on vTaskDelayUntil/queues):
//   SafetyTask    prio 4  every 100 ms  sensors -> 2oo3 vote -> FSM -> fan/valve relays
//   AlarmTask     prio 3  every 50 ms   LED and buzzer patterns
//   TelemetryTask prio 1  every 2 s     JSON snapshot (Serial now, MQTT in Phase 2)
//
// The safety path never waits on Wi-Fi or MQTT: the valve closes even if the
// network is down.

#include <Arduino.h>

#include "config.h"
#include "fsm.h"
#include "hal.h"
#include "voting.h"

using safety::State;

namespace {

struct Snapshot {
    uint32_t tsMs;
    float ch4[3];
    float ch4Voted;
    bool faulty[3];
    bool voteOk;
    float coPpm;
    State state;
    uint32_t seq;
};

// Length-1 "mailbox" queues: writer overwrites, readers peek the latest value.
QueueHandle_t snapshotQueue;
QueueHandle_t stateQueue;

void safetyTask(void*) {
    safety::SafetyFsm fsm;
    uint32_t seq = 0;
    TickType_t lastWake = xTaskGetTickCount();

    for (;;) {
        Snapshot s{};
        s.tsMs = millis();
        hal::readCh4(s.ch4);
        s.coPpm = hal::readCo();

        const safety::VoteResult vote = safety::vote2oo3(s.ch4);
        s.voteOk = vote.ok;
        s.ch4Voted = vote.voted;
        for (int i = 0; i < 3; ++i) s.faulty[i] = vote.faulty[i];

        safety::FsmInput in{};
        in.nowMs = s.tsMs;
        in.voteOk = vote.ok;
        in.ch4Lel = vote.ok ? vote.voted : 0.0f;
        in.coPpm = s.coPpm;
        in.anomaly = false;  // TinyML score plugs in here in Phase 7
        in.resetPressed = hal::resetPressed();

        s.state = fsm.step(in);
        s.seq = ++seq;

        // Safety-critical outputs are driven here, straight away.
        const safety::Outputs out = safety::outputsFor(s.state);
        hal::setValveOpen(out.valveOpen);
        hal::setFan(out.fanOn);

        if (fsm.changedLastStep()) {
            Serial.printf("[STATE] %s (ch4=%.1f%%LEL co=%.0fppm)\n", safety::stateName(s.state),
                          in.ch4Lel, s.coPpm);
        }

        xQueueOverwrite(stateQueue, &s.state);
        xQueueOverwrite(snapshotQueue, &s);
        vTaskDelayUntil(&lastWake, pdMS_TO_TICKS(cfg::kSafetyPeriodMs));
    }
}

void alarmTask(void*) {
    TickType_t lastWake = xTaskGetTickCount();
    for (;;) {
        State state = State::WARMUP;
        xQueuePeek(stateQueue, &state, 0);
        const safety::Outputs out = safety::outputsFor(state);
        const uint32_t now = millis();

        const bool blinkOn = (now / 500) % 2 == 0;  // 1 Hz blink
        hal::setLeds(out.green, out.yellow || (out.yellowBlink && blinkOn), out.red);

        bool buzz = false;
        if (out.buzzer == safety::Buzzer::CONTINUOUS) buzz = true;
        if (out.buzzer == safety::Buzzer::BEEP) buzz = (now % 1000) < 200;  // short beep each second
        hal::setBuzzer(buzz);

        vTaskDelayUntil(&lastWake, pdMS_TO_TICKS(cfg::kAlarmPeriodMs));
    }
}

void telemetryTask(void*) {
    TickType_t lastWake = xTaskGetTickCount();
    char json[256];
    for (;;) {
        vTaskDelayUntil(&lastWake, pdMS_TO_TICKS(cfg::kTelemetryPeriodMs));

        Snapshot s{};
        if (xQueuePeek(snapshotQueue, &s, 0) != pdTRUE) continue;

        float temp = NAN, hum = NAN;
        hal::readClimate(&temp, &hum);

        // Flat JSON, same shape that MQTT will publish in Phase 2.
        snprintf(json, sizeof(json),
                 "{\"node\":\"%s\",\"ts\":%lu,\"ch4\":[%.1f,%.1f,%.1f],\"ch4_voted\":%.1f,"
                 "\"faulty\":[%s,%s,%s],\"co\":%.0f,\"temp\":%.1f,\"state\":\"%s\",\"seq\":%lu}",
                 cfg::kNodeId, (unsigned long)(s.tsMs / 1000), s.ch4[0], s.ch4[1], s.ch4[2],
                 s.voteOk ? s.ch4Voted : -1.0f, s.faulty[0] ? "true" : "false",
                 s.faulty[1] ? "true" : "false", s.faulty[2] ? "true" : "false", s.coPpm,
                 isnan(temp) ? -99.0f : temp, safety::stateName(s.state), (unsigned long)s.seq);
        Serial.println(json);
    }
}

}  // namespace

void setup() {
    Serial.begin(115200);
    hal::begin();
    Serial.printf("SP-12 gas safety node '%s' starting\n", cfg::kNodeId);

    snapshotQueue = xQueueCreate(1, sizeof(Snapshot));
    stateQueue = xQueueCreate(1, sizeof(State));
    const State initial = State::WARMUP;
    xQueueOverwrite(stateQueue, &initial);

    // Core 1 runs the safety and alarm logic; Wi-Fi/MQTT will live on core 0.
    xTaskCreatePinnedToCore(safetyTask, "SafetyTask", 4096, nullptr, 4, nullptr, 1);
    xTaskCreatePinnedToCore(alarmTask, "AlarmTask", 2048, nullptr, 3, nullptr, 1);
    xTaskCreatePinnedToCore(telemetryTask, "TelemetryTask", 4096, nullptr, 1, nullptr, 0);
}

void loop() {
    vTaskDelete(nullptr);  // all work happens in the tasks above
}

#include "hal.h"

#include <Arduino.h>
#include <DHTesp.h>

#include "config.h"

namespace hal {

namespace {

DHTesp dht;
bool buzzerOn = false;
bool lastButtonLevel = HIGH;
uint32_t lastButtonChangeMs = 0;
bool buttonLatched = false;

float adcToScale(uint8_t pin, float fullScale) {
    return analogRead(pin) * fullScale / 4095.0f;
}

}  // namespace

void begin() {
    analogReadResolution(12);
    analogSetAttenuation(ADC_11db);  // full 0-3.3 V range

    pinMode(cfg::kPinResetButton, INPUT_PULLUP);
    const uint8_t outputs[] = {cfg::kPinLedGreen, cfg::kPinLedYellow, cfg::kPinLedRed,
                               cfg::kPinBuzzer,   cfg::kPinRelayFan,  cfg::kPinRelayValve};
    for (uint8_t pin : outputs) {
        pinMode(pin, OUTPUT);
        digitalWrite(pin, LOW);  // fan off, valve CLOSED, all LEDs off
    }

    dht.setup(cfg::kPinDht, DHTesp::DHT22);
}

void readCh4(float out[3]) {
    for (int i = 0; i < 3; ++i) out[i] = adcToScale(cfg::kPinCh4[i], cfg::kCh4FullScaleLel);
}

float readCo() { return adcToScale(cfg::kPinCo, cfg::kCoFullScalePpm); }

bool readClimate(float* tempC, float* humidity) {
    TempAndHumidity th = dht.getTempAndHumidity();
    if (dht.getStatus() != DHTesp::ERROR_NONE) return false;
    *tempC = th.temperature;
    *humidity = th.humidity;
    return true;
}

bool resetPressed() {
    const bool level = digitalRead(cfg::kPinResetButton);
    const uint32_t now = millis();
    if (level != lastButtonLevel) {
        lastButtonLevel = level;
        lastButtonChangeMs = now;
    }
    if (now - lastButtonChangeMs < cfg::kButtonDebounceMs) return false;
    if (level == LOW && !buttonLatched) {
        buttonLatched = true;
        return true;
    }
    if (level == HIGH) buttonLatched = false;
    return false;
}

void setLeds(bool green, bool yellow, bool red) {
    digitalWrite(cfg::kPinLedGreen, green);
    digitalWrite(cfg::kPinLedYellow, yellow);
    digitalWrite(cfg::kPinLedRed, red);
}

void setBuzzer(bool on) {
    if (on == buzzerOn) return;
    buzzerOn = on;
    if (on) {
        tone(cfg::kPinBuzzer, cfg::kBuzzerFreqHz);
    } else {
        noTone(cfg::kPinBuzzer);
    }
}

void setFan(bool on) { digitalWrite(cfg::kPinRelayFan, on); }

void setValveOpen(bool open) { digitalWrite(cfg::kPinRelayValve, open); }

}  // namespace hal

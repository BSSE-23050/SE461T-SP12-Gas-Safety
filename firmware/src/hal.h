// Hardware Abstraction Layer: the ONLY code that touches pins.
// Logic (voting, FSM) never calls Arduino functions directly.
#pragma once

#include <stdint.h>

namespace hal {

void begin();

void readCh4(float out[3]);  // %LEL for each of the 3 methane sensors
float readCo();              // ppm
bool readClimate(float* tempC, float* humidity);  // DHT22; false if read failed
bool resetPressed();         // true once per debounced press

void setLeds(bool green, bool yellow, bool red);
void setBuzzer(bool on);
void setFan(bool on);
void setValveOpen(bool open);

}  // namespace hal

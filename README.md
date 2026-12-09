# SE461T SP-12: Industrial Gas Leak Safety System

An ESP32 node (simulated in Wokwi) monitors one factory zone. Three redundant methane sensors vote 2-out-of-3, a state machine drives the alarm, fan and gas valve, and (in later phases) telemetry goes over MQTT with mTLS to a Docker stack: Mosquitto, Node-RED, InfluxDB and Grafana.

## Status

| Phase | What | Owner | Status |
|---|---|---|---|
| 1 | Wokwi circuit, firmware, voting, FSM | M1 | ✅ Done (21 unit tests pass) |
| 2 | MQTT, offline buffer, measurements | M2 | ⏳ |
| 3 | Docker stack: Mosquitto, Node-RED, InfluxDB, Grafana | M3 | ⏳ |
| 4 | Requirements, architecture, threat model | All | ⏳ |
| 5 | mTLS certificates + ACLs | M4 | ⏳ |
| 6 | Tests + CI/CD | M4 | 🟡 CI runs tests and the ESP32 build on every push |
| 7 | TinyML anomaly detection | M1 | ⏳ |
| 8 | Signed OTA updates | M4 | ⏳ |

## Repository layout

```
firmware/            ESP32 code (PlatformIO + Wokwi)
  src/               main.cpp (FreeRTOS tasks), hal.cpp (the only file that touches pins)
  include/config.h   pin map, scaling, timing
  lib/safety_logic/  voting.cpp + fsm.cpp: pure logic, no Arduino, unit-testable on a PC
  test/              fault-injection unit tests (Unity)
  diagram.json       Wokwi circuit
server/              Docker stack (Phase 3)
security/            OpenSSL certificate scripts (Phase 5)
tinyml/              dataset generator + model (Phase 7)
tools/               latency / message-loss measurement scripts (Phase 2)
docs/                requirements, architecture, threat model, report
.github/workflows/   CI
```

## Setup (each laptop, once)

1. Install **VS Code** with the **PlatformIO IDE** and **Wokwi Simulator** extensions.
2. Activate a free Wokwi licence: press `F1`, then run **Wokwi: Request a New License**.
3. Install **Docker Desktop** (needed from Phase 3).
4. Clone this repo and open the `firmware/` folder in VS Code.

## Run the simulation

1. Build the firmware: PlatformIO sidebar → `esp32dev` → **Build**, or `pio run` in `firmware/`.
2. Open `firmware/diagram.json`, press `F1` and run **Wokwi: Start Simulator**.
3. Wait about 5 s for WARMUP (yellow blinking LED) to finish. The LED turns green (SAFE).

### Circuit

| Part | Stands for | ESP32 pin |
|---|---|---|
| Potentiometers 1, 2, 3 (left to right) | 3 redundant methane sensors, 0–100 %LEL | GPIO 32, 33, 34 |
| Potentiometer 4 | CO sensor, 0–500 ppm | GPIO 35 |
| DHT22 | Temperature | GPIO 15 |
| Green / Yellow / Red LED | SAFE / WARNING / DANGER | GPIO 14, 27, 26 |
| Buzzer | Alarm | GPIO 25 |
| Relay 1 (top) | Ventilation fan (ON = fan running) | GPIO 18 |
| Relay 2 (bottom) | Gas valve (ON = valve open; off = closed, fail-safe) | GPIO 19 |
| Blue button | Manual reset after SHUTOFF / SENSOR_FAULT | GPIO 4 |

### Things to try

| Do this | Expected |
|---|---|
| Turn pots 1–3 together to about 12 % | WARNING: yellow LED, short beeps, fan ON |
| Turn pots 1–3 together to about 25 % | DANGER: red LED, continuous buzzer |
| Keep them there for more than 3 s | SHUTOFF: valve relay OFF, stays locked |
| Press RESET while the gas is still high | Stays in SHUTOFF |
| Turn the pots below 8 %, then press RESET | SAFE |
| Move only pot 3 to max | Still SAFE, and telemetry shows `"faulty":[false,false,true]` |
| Move pot 1 to 0 and pot 3 to max | SENSOR_FAULT: yellow + red, fan ON, valve closed |
| Turn pot 4 (CO) above about 7 % (≥ 35 ppm) | WARNING from CO alone |

The serial monitor prints `[STATE]` lines on every change and a JSON telemetry line every 2 s.

## State machine

| State | Enter when | Outputs |
|---|---|---|
| WARMUP | First 5 s after boot | Yellow blinking, valve closed, no alarm |
| SAFE | CH4 < 10 %LEL and CO < 35 ppm | Green, valve open |
| WARNING | CH4 ≥ 10 %LEL or CO ≥ 35 ppm (leave only below 8 % / 30 ppm) | Yellow, beeps, fan ON |
| DANGER | CH4 ≥ 20 %LEL or CO ≥ 100 ppm (leave only below 18 % / 90 ppm) | Red, continuous buzzer, fan ON |
| SHUTOFF | DANGER for more than 3 s, or a TinyML anomaly during DANGER | Valve CLOSED, fan ON, alarm. Latched until gas is clear AND reset is pressed |
| SENSOR_FAULT | Fewer than 2 methane sensors agree for 1 s continuously (a brief disagreement while gas spreads is ignored) | Yellow + red, fan ON, valve CLOSED. Latched until reset |

**Voting (2oo3):** take the median of the 3 readings. Any sensor more than 5 %LEL away from it, or returning no or an impossible value, is marked faulty. At least 2 healthy sensors are needed; otherwise the node enters SENSOR_FAULT.

## Unit tests

```bash
cd firmware
pio test -e native
```

These run on your PC with fake sensor values: spikes, a stuck sensor, dead sensors, a slow leak, and a reset pressed while gas is high. GitHub Actions runs them, and builds the ESP32 firmware, on every push.

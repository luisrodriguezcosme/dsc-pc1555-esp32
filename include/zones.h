/*
 *  Direct zone-loop reading — shared module for the serial and web targets.
 *  Replaces dscKeybusInterface after the PC1555 was retired
 *  (see docs/panel-bringup.md → "Final test session").
 *
 *  The zone table in src/zones.cpp holds each zone's pin, name and EOL
 *  resistor. The limits between short / closed / open are worked out from that
 *  resistor in include/zone_logic.h, so Stage 1b's measurements go in one place.
 *
 *  Sampling runs in its own task, so a slow browser or a missing WiFi network
 *  cannot stop the zones being read. Each reading is the average over exactly
 *  three cycles of 60 Hz mains, which cancels hum picked up by the zone wiring.
 *
 *  All pins are ADC1 (GPIO 32-39): ADC2 is unusable while WiFi is active.
 *  GPIO 36/39 are pulled low for ~80 ns whenever the ADC powers up (ESP32
 *  erratum 3.11). zonesBegin() keeps the ADC powered, which is Espressif's
 *  workaround; WiFi targets also call WiFi.setSleep(false).
 */

#pragma once
#include <Arduino.h>
#include "zone_logic.h"

#define ZONE_COUNT 5

#define ZONE_SAMPLES   50   // one per millisecond: 50 ms = 3 cycles of 60 Hz
#define ZONE_POLL_MS  100   // a new reading of every zone this often

struct ZoneConfig {
  uint8_t     pin;       // ADC1 GPIO
  const char* name;      // from the keypad label card
  uint32_t    eolOhms;   // measured in Stage 1b; 0 = no resistor in the loop
};

struct ZoneEvent {
  uint8_t   idx;
  ZoneState from;
  ZoneState to;
  uint16_t  mv;     // reading that settled the change
  uint32_t  ms;     // millis() when it settled
};

extern const ZoneConfig kZones[ZONE_COUNT];

const char* zoneStateName(ZoneState s);

// Take a first reading of every zone, then start the sampling task.
void zonesBegin();

// Hand every change since the last call to onEvent, oldest first.
// Returns the number of events delivered.
uint8_t zonesPoll(void (*onEvent)(const ZoneEvent& e));

ZoneState  zoneState(uint8_t idx);    // last settled state
uint16_t   zoneMv(uint8_t idx);       // last averaged reading, millivolts
ZoneLimits zoneLimits(uint8_t idx);
uint32_t   zonesAgeMs();              // time since the last full reading
uint16_t   zonesWindowMs();           // how long that reading took: expect 50
bool       zonesHealthy();            // false if sampling has stopped

/*
 *  Zone status over serial — direct loop reading, no panel.
 *
 *  Successor to status_serial.cpp (kept as the keybus-serial reference env)
 *  after the PC1555 was retired. Prints a boot snapshot of every zone, then
 *  one line per debounced state change, with the measured voltage — so the
 *  first bench session doubles as threshold verification.
 *
 *  Build:  pio run -e serial -t upload -t monitor
 *  Capture (agent/scripted):
 *          ~/.platformio/penv/bin/python tools/capture_serial.py --reset
 *
 *  Wiring: docs/diy-zone-reader.md → "This installation, concretely".
 *  Send any character over serial to reprint the full snapshot.
 */

#include <Arduino.h>
#include "zones.h"

static void printZone(uint8_t i) {
  const ZoneLimits l = zoneLimits(i);
  Serial.printf("zone %u  %-16s GPIO%-2u  %4u mV  %-18s "
                "(short<%u  closed %u-%u  open>=%u)\n",
                i + 1, kZones[i].name, kZones[i].pin,
                zoneMv(i), zoneStateName(zoneState(i)),
                l.shortMax, l.normalMin, l.normalMax, l.openMin);
}

static void printSnapshot() {
  Serial.println(F("---- zone snapshot ----"));
  for (uint8_t i = 0; i < ZONE_COUNT; i++) printZone(i);
  // 50 ms is what cancels 60 Hz hum. Much longer means the ADC reads are slow.
  Serial.printf("reading took %u ms (expect about %u)\n", zonesWindowMs(), ZONE_SAMPLES);
  Serial.println(F("-----------------------"));
}

static void onZoneChange(const ZoneEvent& e) {
  Serial.printf("[%10lu ms] zone %u  %-16s %s -> %s  (%u mV)\n",
                (unsigned long)e.ms, e.idx + 1, kZones[e.idx].name,
                zoneStateName(e.from), zoneStateName(e.to), e.mv);
}

void setup() {
  Serial.begin(115200);
  delay(1000);
  Serial.println();
  Serial.println(F("zone reader: direct loop sensing on ADC1 (no panel)"));
  zonesBegin();
  printSnapshot();
}

void loop() {
  zonesPoll(onZoneChange);

  if (Serial.available() > 0) {
    while (Serial.available() > 0) Serial.read();
    printSnapshot();
  }
}

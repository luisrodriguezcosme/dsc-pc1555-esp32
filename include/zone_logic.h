/*
 *  Zone classification — the arithmetic, with no Arduino in it.
 *
 *  Kept apart from zones.cpp so it can be compiled and tested on a computer:
 *      tests/host/run.sh
 *
 *  Per-zone circuit (docs/diy-zone-reader.md, step 2):
 *
 *      3.3V ──R1 5.6k──┬──R3 10k──┬── ADC pin
 *                      │          └── C1 0.1µF ── GND
 *                      ├──R2 15k── GND
 *                      ├──TVS P6KE15A── GND
 *                      └── zone loop (EOL + contacts) ── GND
 *
 *  R3 carries no steady current, so it does not enter the sums below.
 */

#pragma once
#include <stdint.h>

#define ZONE_VREF_MV     3300u
#define ZONE_R1_OHMS     5600u    // pull-up to 3.3 V
#define ZONE_R2_OHMS    15000u    // caps the open-loop voltage near 2.4 V

// Below this the three states sit too close to the bottom of the ESP32's
// usable ADC range (150-2450 mV, ±60 mV) for a short to be told from a closed
// loop, so the zone is read as a plain contact instead.
#define ZONE_MIN_EOL_OHMS 1000u

#define ZONE_DEBOUNCE_READS   2   // agreeing reads needed to change state
#define ZONE_FAULT_READS     10   // reads outside the current state, with no
                                  // clean new state, before reporting a fault

enum ZoneState : uint8_t {
  ZONE_UNKNOWN = 0,   // not yet sampled
  ZONE_NORMAL,        // closed (through the EOL resistor, where there is one)
  ZONE_OPEN,          // contact open, or a cut wire
  ZONE_SHORT,         // shorted between the EOL resistor and this board
  ZONE_FAULT          // a voltage that matches no state: check the wiring
};

struct ZoneLimits {
  uint16_t shortMax;    // below: short. 0 = this zone cannot detect one
  uint16_t normalMin;
  uint16_t normalMax;
  uint16_t openMin;     // at or above: open
};

// Voltage at the sense node for a given loop resistance.
constexpr uint32_t zoneNodeMv(uint32_t loopOhms) {
  return loopOhms == 0 ? 0
       : (uint32_t)((uint64_t)ZONE_VREF_MV * ZONE_R2_OHMS * loopOhms /
                    ((uint64_t)ZONE_R1_OHMS * (ZONE_R2_OHMS + loopOhms) +
                     (uint64_t)ZONE_R2_OHMS * loopOhms));
}

constexpr uint32_t zoneOpenMv() {
  return ZONE_VREF_MV * ZONE_R2_OHMS / (ZONE_R1_OHMS + ZONE_R2_OHMS);
}

// Limits for a zone, worked out from its measured EOL resistor.
// 5600 gives 695 / 903 / 1896 / 1997, i.e. the original hand-set numbers.
inline ZoneLimits zoneLimitsFor(uint32_t eolOhms) {
  const uint32_t open = zoneOpenMv();
  if (eolOhms < ZONE_MIN_EOL_OHMS) {
    return { 0, 0, (uint16_t)(open * 40 / 100), (uint16_t)(open * 60 / 100) };
  }
  const uint32_t normal = zoneNodeMv(eolOhms);
  return {
    (uint16_t)(normal / 2),
    (uint16_t)(normal * 65 / 100),
    (uint16_t)(normal + (open - normal) * 50 / 100),
    (uint16_t)(normal + (open - normal) * 60 / 100),
  };
}

inline ZoneState zoneClassify(uint32_t mv, const ZoneLimits& l) {
  if (mv < l.shortMax)                        return ZONE_SHORT;
  if (mv >= l.openMin)                        return ZONE_OPEN;
  if (mv >= l.normalMin && mv <= l.normalMax) return ZONE_NORMAL;
  return ZONE_FAULT;
}

// Turns a stream of raw classifications into a steady state.
struct ZoneTracker {
  ZoneState state   = ZONE_UNKNOWN;
  ZoneState pending = ZONE_UNKNOWN;
  uint8_t   agree   = 0;   // consecutive reads equal to `pending`
  uint8_t   away    = 0;   // consecutive reads that differ from `state`

  // Returns true when `state` changed.
  bool update(ZoneState raw) {
    if (raw == state) { agree = away = 0; return false; }
    if (away < 255) away++;
    if (raw == pending) { if (agree < 255) agree++; }
    else                { pending = raw; agree = 1; }

    if (raw != ZONE_FAULT && agree >= ZONE_DEBOUNCE_READS) return moveTo(raw);
    // Never hold an old "closed" on a loop that has stopped reading closed.
    if (away >= ZONE_FAULT_READS && state != ZONE_FAULT)   return moveTo(ZONE_FAULT);
    return false;
  }

 private:
  bool moveTo(ZoneState s) { state = s; agree = away = 0; return true; }
};

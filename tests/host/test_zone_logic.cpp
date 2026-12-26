// Host-side checks of include/zone_logic.h. Run with tests/host/run.sh.
#include "zone_logic.h"
#include <cmath>
#include <cstdio>
#include <initializer_list>

static int failed = 0;
#define CHECK(cond) do { if (!(cond)) { failed++; printf("FAIL line %d: %s\n", __LINE__, #cond); } } while (0)

static ZoneState at(double mv, uint32_t eol) { return zoneClassify((uint32_t)std::lround(mv), zoneLimitsFor(eol)); }

// Node voltage with real component values, not the nominal ones.
static double node(double v, double r1, double r2, double loop) {
  const double low = loop <= 0 ? 0 : r2 * loop / (r2 + loop);
  return v * low / (r1 + low);
}

int main() {
  // The standard resistor gives the limits the design was reviewed with.
  const ZoneLimits d = zoneLimitsFor(5600);
  CHECK(d.shortMax == 695 && d.normalMin == 903 && d.normalMax == 1896 && d.openMin == 1997);
  CHECK(zoneNodeMv(5600) == 1390 && zoneOpenMv() == 2402);

  // Worst case: regulator, 1% divider, 5% EOL, 0-100 ohm of cable, ADC ±60 mV.
  const uint32_t eols[] = { 1000, 2200, 3300, 4700, 5600, 10000 };
  for (uint32_t eol : eols) {
    double nLo = 9e9, nHi = 0, oLo = 9e9;
    for (double v : { 3235., 3365. }) for (double a : { .99, 1.01 }) for (double b : { .99, 1.01 })
      for (double e : { .95, 1.05 }) for (double cable : { 0., 100. }) for (double adc : { -60., 60. }) {
        const double n = node(v, 5600 * a, 15000 * b, eol * e + cable) + adc;
        const double o = node(v, 5600 * a, 15000 * b, 1e9) + adc;
        CHECK(at(n, eol) == ZONE_NORMAL);
        CHECK(at(o, eol) == ZONE_OPEN);
        nLo = std::fmin(nLo, n); nHi = std::fmax(nHi, n); oLo = std::fmin(oLo, o);
      }
    CHECK(at(142 + 60, eol) == ZONE_SHORT);   // the ADC cannot read below ~142 mV
    const ZoneLimits l = zoneLimitsFor(eol);
    printf("EOL %5u: closed %4.0f-%4.0f mV (limits %u-%u), open from %4.0f (limit %u), short below %u\n",
           eol, nLo, nHi, l.normalMin, l.normalMax, oLo, l.openMin, l.shortMax);
  }

  // No EOL resistor: closed and open still work, and closed is not "tamper".
  CHECK(at(0, 0) == ZONE_NORMAL && at(142, 0) == ZONE_NORMAL && at(2402, 0) == ZONE_OPEN);

  // Two agreeing reads change state; one does not.
  { ZoneTracker t; t.state = ZONE_NORMAL;
    CHECK(!t.update(ZONE_OPEN) && t.state == ZONE_NORMAL);
    CHECK(!t.update(ZONE_NORMAL));
    CHECK(!t.update(ZONE_OPEN));
    CHECK(t.update(ZONE_OPEN) && t.state == ZONE_OPEN);
    CHECK(!t.update(ZONE_NORMAL) && t.update(ZONE_NORMAL) && t.state == ZONE_NORMAL); }

  // A loop that stops reading closed is never held at "closed".
  { ZoneTracker t; t.state = ZONE_NORMAL;
    int n = 0; while (t.state == ZONE_NORMAL && n < 100) { t.update(at(1950, 5600)); n++; }
    CHECK(t.state == ZONE_FAULT && n == ZONE_FAULT_READS); }
  { ZoneTracker t; t.state = ZONE_NORMAL;   // dithering on the edge of a limit
    int n = 0; while (t.state == ZONE_NORMAL && n < 100) { t.update(n % 2 ? ZONE_OPEN : ZONE_FAULT); n++; }
    CHECK(t.state == ZONE_FAULT); }
  { ZoneTracker t; t.state = ZONE_FAULT;    // and it recovers
    t.update(ZONE_NORMAL); CHECK(t.update(ZONE_NORMAL) && t.state == ZONE_NORMAL); }

  // Averaging 50 samples at 1 ms cancels 60 Hz hum, at any phase.
  for (int phase = 0; phase < 360; phase += 5) {
    double sum = 0;
    for (int k = 0; k < 50; k++) sum += 1390 + 900 * std::sin(2 * M_PI * 60 * k / 1000. + phase * M_PI / 180);
    CHECK(std::fabs(sum / 50 - 1390) < 1);
  }

  printf(failed ? "%d check(s) failed\n" : "zone logic: all checks passed\n", failed);
  return failed ? 1 : 0;
}

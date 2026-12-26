/*
 *  Direct zone-loop reading — implementation. See include/zones.h.
 *
 *  Reads use analogReadMilliVolts(), which applies the factory ADC calibration
 *  burned into eFuse — raw counts on the ESP32 ADC are notoriously nonlinear.
 */

#include "zones.h"
#include <driver/adc.h>
#include <esp_task_wdt.h>

// Zone map from the keypad label card (docs/diy-zone-reader.md).
// The 5600s are the DSC standard value, NOT yet measured in this installation:
// replace each one with its Stage 1b reading.
const ZoneConfig kZones[ZONE_COUNT] = {
  { 32, "Front/Rear Door", 5600 },
  { 33, "Master Bedroom",  5600 },
  { 34, "2nd Floor",       5600 },
  { 35, "Rear Windows",    5600 },
  { 36, "Front Windows",   5600 },   // SENSOR_VP: see the note in zones.h
};

static ZoneLimits        s_limits[ZONE_COUNT];
static ZoneTracker       s_track[ZONE_COUNT];     // sampling task only
static volatile uint8_t  s_state[ZONE_COUNT];     // copies for other tasks
static volatile uint16_t s_mv[ZONE_COUNT];
static volatile uint32_t s_lastMs = 0;
static volatile uint16_t s_windowMs = 0;
static QueueHandle_t     s_events = nullptr;

const char* zoneStateName(ZoneState s) {
  switch (s) {
    case ZONE_NORMAL: return "closed";
    case ZONE_OPEN:   return "OPEN";
    case ZONE_SHORT:  return "SHORT/tamper";
    case ZONE_FAULT:  return "FAULT/check wiring";
    default:          return "unknown";
  }
}

static void readAll() {
  uint32_t sum[ZONE_COUNT] = {};
  const uint32_t start = millis();
  TickType_t tick = xTaskGetTickCount();
  for (uint8_t n = 0; n < ZONE_SAMPLES; n++) {
    for (uint8_t i = 0; i < ZONE_COUNT; i++) sum[i] += analogReadMilliVolts(kZones[i].pin);
    vTaskDelayUntil(&tick, pdMS_TO_TICKS(1));
  }
  for (uint8_t i = 0; i < ZONE_COUNT; i++) s_mv[i] = sum[i] / ZONE_SAMPLES;
  s_lastMs   = millis();
  s_windowMs = s_lastMs - start;
}

static void sampleTask(void*) {
  esp_task_wdt_add(nullptr);   // a stuck ADC restarts the board
  TickType_t wake = xTaskGetTickCount();
  for (;;) {
    readAll();
    for (uint8_t i = 0; i < ZONE_COUNT; i++) {
      const ZoneState old = s_track[i].state;
      if (!s_track[i].update(zoneClassify(s_mv[i], s_limits[i]))) continue;
      s_state[i] = s_track[i].state;
      const ZoneEvent e = { i, old, s_track[i].state, s_mv[i], (uint32_t)millis() };
      xQueueSend(s_events, &e, 0);
    }
    esp_task_wdt_reset();
    vTaskDelayUntil(&wake, pdMS_TO_TICKS(ZONE_POLL_MS));
  }
}

void zonesBegin() {
  adc_power_acquire();
  analogReadResolution(12);
  for (uint8_t i = 0; i < ZONE_COUNT; i++) {
    analogSetPinAttenuation(kZones[i].pin, ADC_11db);   // usable 150-2450 mV
    s_limits[i] = zoneLimitsFor(kZones[i].eolOhms);
  }

  readAll();
  for (uint8_t i = 0; i < ZONE_COUNT; i++) {
    s_track[i].state = zoneClassify(s_mv[i], s_limits[i]);
    s_state[i] = s_track[i].state;
  }

  s_events = xQueueCreate(32, sizeof(ZoneEvent));
  xTaskCreatePinnedToCore(sampleTask, "zones", 4096, nullptr, 2, nullptr, 1);
}

uint8_t zonesPoll(void (*onEvent)(const ZoneEvent&)) {
  ZoneEvent e;
  uint8_t n = 0;
  while (n < 32 && xQueueReceive(s_events, &e, 0) == pdTRUE) {
    if (onEvent) onEvent(e);
    n++;
  }
  return n;
}

ZoneState  zoneState(uint8_t idx)  { return idx < ZONE_COUNT ? (ZoneState)s_state[idx] : ZONE_UNKNOWN; }
uint16_t   zoneMv(uint8_t idx)     { return idx < ZONE_COUNT ? s_mv[idx] : 0; }
ZoneLimits zoneLimits(uint8_t idx) { return idx < ZONE_COUNT ? s_limits[idx] : ZoneLimits{}; }
uint16_t   zonesWindowMs()         { return s_windowMs; }

uint32_t zonesAgeMs() {
  const uint32_t last = s_lastMs;   // read before millis(), so age can't go negative
  return millis() - last;
}

bool zonesHealthy() { return zonesAgeMs() < 10 * ZONE_POLL_MS; }

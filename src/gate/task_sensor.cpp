#include "gate_common.h"

#ifdef NO_SENSOR

namespace {

bool     simPresent = false;
uint32_t waitSince  = 0;
uint32_t presentSince = 0;

void postPresence(bool p) {
  Event e;
  memset(&e, 0, sizeof(e));
  e.type = EV_PRESENCE;
  e.flag = p ? 1 : 0;
  xQueueSend(gGateQ, &e, pdMS_TO_TICKS(20));
}

void simPassStep(uint32_t now) {
  GateSnapshot s;
  snapshotGet(s);
  if (!simPresent) {
    if (s.state == GS_OPEN_WAIT_PASS) {
      if (waitSince == 0) waitSince = now ? now : 1;
      else if ((now - waitSince) >= SIM_PASS_DELAY_MS) {
        simPresent = true;
        presentSince = now;
        waitSince = 0;
        Serial.println("[SENSOR-SIM] orang masuk ke gate");
        postPresence(true);
      }
    } else {
      waitSince = 0;
    }
  } else if ((now - presentSince) >= SIM_PASS_DURATION_MS) {
    simPresent = false;
    Serial.println("[SENSOR-SIM] orang sudah lewat");
    postPresence(false);
  }
}

}

void sensorTask(void*) {
  Serial.println("[BENCH] sensor ultrasonik NONAKTIF (NO_SENSOR): orang lewat disimulasikan");
  for (;;) {
    simPassStep(millis());
    vTaskDelay(pdMS_TO_TICKS(50));
  }
}

#else

namespace {

// Jarak dalam cm; 0 = tidak ada pantulan (di luar jangkauan / timeout).
uint16_t measureCm() {
  digitalWrite(PIN_TRIG, LOW);
  delayMicroseconds(3);
  digitalWrite(PIN_TRIG, HIGH);
  delayMicroseconds(10);
  digitalWrite(PIN_TRIG, LOW);
  unsigned long us = pulseIn(PIN_ECHO, HIGH, 25000UL);   // 25 ms: 4 m
  if (us == 0) return 0;
  return (uint16_t)(us / 58UL);
}

}  // namespace

void sensorTask(void*) {
  pinMode(PIN_TRIG, OUTPUT);
  pinMode(PIN_ECHO, INPUT);
  digitalWrite(PIN_TRIG, LOW);

  bool present = false;
  uint8_t onCount = 0, offCount = 0;
  TickType_t last = xTaskGetTickCount();

  for (;;) {
    uint16_t cm = measureCm();
    bool near = (cm != 0 && cm < PRESENCE_CM);

    if (near) { if (onCount  < 250) onCount++;  offCount = 0; }
    else      { if (offCount < 250) offCount++; onCount  = 0; }

    bool changed = false;
    if (!present && onCount >= PRESENCE_ON_N)   { present = true;  changed = true; }
    if (present  && offCount >= PRESENCE_OFF_N) { present = false; changed = true; }

    xSemaphoreTake(gStateMutex, portMAX_DELAY);
    gSnap.distCm = cm;
    xSemaphoreGive(gStateMutex);

    if (changed) {
      Event e;
      memset(&e, 0, sizeof(e));
      e.type = EV_PRESENCE;
      e.flag = present ? 1 : 0;
      xQueueSend(gGateQ, &e, pdMS_TO_TICKS(20));
    }
    vTaskDelayUntil(&last, pdMS_TO_TICKS(SENSOR_PERIOD_MS));
  }
}

#endif

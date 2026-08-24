/************************************************************
 freertos + blynk esp32 final working version
 Contributor A
 Contributor B

 freertos will b used in ths project to manag concrrency between different system components.
 the application ws divded into multiple independent tass: joystick handling, game conrol logic,
 pwm led control, push-button monitoring, and buzzer activation.
 this separtion ensures real-time responsiveness, avoids blocking behavior,
 and improves system scalability and maintainability.
 inter-task communication was achieved using freertos queues and task notifications,
 following an event-driven design.
************************************************************/





#include "secrets.h"
#include <WiFi.h>
#include <BlynkSimpleEsp32.h>

static int LED_CH[4];     // pwm channels for each led

/* ================= wifi ================= */
// wifi credintials to connect esp32 to blynk cloud



/* ================= hardware ================= */
// led pins used with pwm (safe esp32 pins)
static const uint8_t LED_PINS[4] = {18, 19, 21, 22};
// push button input pin
static const uint8_t BTN_PIN  = 33;
// buzzer output pin
static const uint8_t BUZZ_PIN = 23;

/* ================= pwm ================= */
// pwm freq and resoltion used for led dimming
static const uint32_t PWM_FREQ = 5000;
static const uint8_t  PWM_RES  = 8;

/* ================= game rules ================= */
// step size for led intensity change
static const int STEP_PCT = 20;
// min and max allowed led intensities
static const int MIN_PCT  = 0;
static const int MAX_PCT  = 100;

/* ================= shared state ================= */
// shared variables betwen tasks (volatile bcs used in freertos)
volatile int ledPct[4] = {0, 0, 0, 0};
volatile int selectedLed = 0;
volatile int joyX = 128;
volatile int joyY = 128;
volatile bool lcdDirty = true;   // flag to update lcd only when needed

/* ================= freertos ================= */
// event types sent from joystick and button tasks
enum EventType : uint8_t {
  EV_UP, EV_DOWN, EV_LEFT, EV_RIGHT, EV_TOGGLE_ALL
};

// event struct passed through queue
struct Event {
  EventType t;
};

// freertos objects
QueueHandle_t eventQ;
TaskHandle_t pwmTaskHandle;
TaskHandle_t buzzerTaskHandle;

/* ================= helpers ================= */
// convert led intensity percent to pwm duty cycle
uint32_t pctToDuty(int pct) {
  if (pct < 0) pct = 0;
  if (pct > 100) pct = 100;
  return (pct * 255) / 100;
}

// apply pwm values to all leds
void applyPWM() {
  for (int i = 0; i < 4; i++) {
    ledcWrite(LED_PINS[i], pctToDuty(ledPct[i]));
  }
}

// notify pwm task to update leds
void requestPWM() {
  xTaskNotifyGive(pwmTaskHandle);
}

// notify buzzer task to beep for 2 sec
void beep2s() {
  xTaskNotifyGive(buzzerTaskHandle);
}

/* ================= blynk callbacks ================= */
/* only update shared vars here, no freertos calls */
// read joystick x axis from blynk
BLYNK_WRITE(V2) { joyX = param.asInt(); }
// read joystick y axis from blynk
BLYNK_WRITE(V3) { joyY = param.asInt(); }

/* ================= tasks ================= */

// ---- control task ----
// handles game logic and led state updates
void taskControl(void *) {
  bool allOn = false;
  Event e;

  while (true) {
    // wait for events from queue
    xQueueReceive(eventQ, &e, portMAX_DELAY);

    switch (e.t) {
      case EV_RIGHT:
        // select next led
        selectedLed = (selectedLed + 1) % 4;
        lcdDirty = true;
        break;

      case EV_LEFT:
        // select previous led
        selectedLed = (selectedLed + 3) % 4;
        lcdDirty = true;
        break;

      case EV_UP:
        // increase led intensity
        if (ledPct[selectedLed] >= MAX_PCT) {
          beep2s();   // buzzer if max exceeded
        } else {
          ledPct[selectedLed] += STEP_PCT;
          requestPWM();
        }
        lcdDirty = true;
        break;

      case EV_DOWN:
        // decrease led intensity
        if (ledPct[selectedLed] <= MIN_PCT) {
          beep2s();   // buzzer if min exceeded
        } else {
          ledPct[selectedLed] -= STEP_PCT;
          requestPWM();
        }
        lcdDirty = true;
        break;

      case EV_TOGGLE_ALL:
        // toggle all leds on/off using button
        allOn = !allOn;
        for (int i = 0; i < 4; i++)
          ledPct[i] = allOn ? MAX_PCT : MIN_PCT;
        requestPWM();
        lcdDirty = true;
        break;
    }
  }
}

// ---- joystick task ----
// reads joystick values and generates events
void taskJoystick(void *) {
  const int HI = 200, LO = 55;
  const int NEUT_LO = 105, NEUT_HI = 150;
  bool xr = true, yr = true;

  while (true) {
    int x = joyX;
    int y = joyY;

    // handle left/right movement
    if (x > HI && xr) {
      Event e{EV_RIGHT};
      xQueueSend(eventQ, &e, 0);
      xr = false;
    } else if (x < LO && xr) {
      Event e{EV_LEFT};
      xQueueSend(eventQ, &e, 0);
      xr = false;
    } else if (x >= NEUT_LO && x <= NEUT_HI) {
      xr = true;
    }

    // handle up/down movement
    if (y > HI && yr) {
      Event e{EV_UP};
      xQueueSend(eventQ, &e, 0);
      yr = false;
    } else if (y < LO && yr) {
      Event e{EV_DOWN};
      xQueueSend(eventQ, &e, 0);
      yr = false;
    } else if (y >= NEUT_LO && y <= NEUT_HI) {
      yr = true;
    }

    vTaskDelay(pdMS_TO_TICKS(40)); // small delay to avoid bouncing
  }
}

// ---- button task ----
// monitors hardware push button
void taskButton(void *) {
  pinMode(BTN_PIN, INPUT);
  int last = HIGH;

  while (true) {
    int r = digitalRead(BTN_PIN);
    if (r == LOW && last == HIGH) {
      Event e{EV_TOGGLE_ALL};
      xQueueSend(eventQ, &e, 0);
    }
    last = r;
    vTaskDelay(pdMS_TO_TICKS(50));
  }
}

// ---- pwm task ----
// updates led pwm only when notified
void taskPWM(void *) {
  while (true) {
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    applyPWM();
  }
}

// ---- buzzer task ----
// turns buzzer on for 2 sec when notified
void taskBuzzer(void *) {
  pinMode(BUZZ_PIN, OUTPUT);
  digitalWrite(BUZZ_PIN, LOW);

  while (true) {
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    digitalWrite(BUZZ_PIN, HIGH);
    vTaskDelay(pdMS_TO_TICKS(2000));
    digitalWrite(BUZZ_PIN, LOW);
  }
}

/* ================= lcd ================= */
BlynkTimer timer;

// update virtual lcd only when data changed
void updateLCD() {
  if (!lcdDirty) return;
  lcdDirty = false;

  char l1[32], l2[32];
  snprintf(l1, sizeof(l1), "s%d 1:%3d 2:%3d", selectedLed + 1, ledPct[0], ledPct[1]);
  snprintf(l2, sizeof(l2), "3:%3d 4:%3d", ledPct[2], ledPct[3]);

  Blynk.virtualWrite(V0, l1);
  Blynk.virtualWrite(V1, l2);
}

/* ================= setup ================= */
void setup() {
  Serial.begin(115200); // serial for debug

  // pwm init for all leds
  for (int i = 0; i < 4; i++) {
    LED_CH[i] = ledcAttach(LED_PINS[i], PWM_FREQ, PWM_RES);
    ledcWrite(LED_CH[i], 0);
  }

  // connect to blynk server
  Blynk.begin(BLYNK_AUTH_TOKEN, ssid, pass);

  // create event queue
  eventQ = xQueueCreate(16, sizeof(Event));

  // create freertos tasks
  xTaskCreatePinnedToCore(taskControl,  "ctrl", 4096, NULL, 2, NULL, 1);
  xTaskCreatePinnedToCore(taskJoystick,"joy",  4096, NULL, 1, NULL, 1);
  xTaskCreatePinnedToCore(taskButton,  "btn",  2048, NULL, 1, NULL, 1);
  xTaskCreatePinnedToCore(taskPWM,     "pwm",  2048, NULL, 2, &pwmTaskHandle, 0);
  xTaskCreatePinnedToCore(taskBuzzer,  "buzz", 2048, NULL, 1, &buzzerTaskHandle,0);

  timer.setInterval(200, updateLCD);
  requestPWM();
}

/* ================= loop ================= */
// loop is kept minimal (freertos handles the logic)
void loop() {
  Blynk.run();
  timer.run();
}

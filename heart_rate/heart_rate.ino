#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include "MAX30100_PulseOximeter.h"

#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
#define OLED_RESET    -1
#define SCREEN_ADDRESS 0x3C
#define SDA_PIN 8
#define SCL_PIN 9
#define REPORTING_PERIOD_MS 1000

Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, OLED_RESET);
PulseOximeter pox;

uint32_t tsLastReport = 0;
float heartRate = 0;
uint8_t spO2 = 0;
bool fingerDetected = false;

#define WAVE_LEN 30
int waveBuffer[WAVE_LEN];
int waveIndex = 0;

void onBeatDetected() {}

// PHASE 1
void drawFingerprint() {
  display.clearDisplay();

  int cx = 64, cy = 19;

  // outer loop ridge
  for (int a = 0; a <= 180; a += 3) {
    float rad = a * 3.14159 / 180.0;
    float x1 = cx + 22 * cos(rad + 3.14159);
    float y1 = (cy + 18) + 8 * sin(rad + 3.14159);
    display.drawPixel((int)x1, (int)y1, WHITE);
  }
  // ridge 1
  for (int t = 0; t <= 100; t += 2) {
    float s = t / 100.0;
    float x = cx + (-22 + 44 * s);
    float y = cy + 18 - 26 * sin(s * 3.14159) * (0.7 + 0.3 * s);
    display.drawPixel((int)x, (int)y, WHITE);
  }
  // ridge 2
  for (int t = 0; t <= 100; t += 2) {
    float s = t / 100.0;
    float x = cx + (-16 + 32 * s);
    float y = cy + 18 - 22 * sin(s * 3.14159) * (0.7 + 0.3 * s);
    display.drawPixel((int)x, (int)y, WHITE);
  }
  // ridge 3
  for (int t = 0; t <= 100; t += 2) {
    float s = t / 100.0;
    float x = cx + (-10 + 20 * s);
    float y = cy + 18 - 16 * sin(s * 3.14159);
    display.drawPixel((int)x, (int)y, WHITE);
  }
  // ridge 4 (innermost)
  for (int t = 0; t <= 100; t += 2) {
    float s = t / 100.0;
    float x = cx + (-4 + 8 * s);
    float y = cy + 18 - 9 * sin(s * 3.14159);
    display.drawPixel((int)x, (int)y, WHITE);
  }

  // scan line (เลื่อนขึ้นลง)
  static int scanY = 10;
  static int scanDir = 1;
  static uint32_t lastScan = 0;
  if (millis() - lastScan > 30) {
    scanY += scanDir;
    if (scanY >= 50) scanDir = -1;
    if (scanY <= 10) scanDir = 1;
    lastScan = millis();
  }
  // วาด scan line เฉพาะในช่วง fingerprint
  for (int x = 40; x <= 88; x += 2) {
    display.drawPixel(x, scanY, WHITE);
  }

  // text
  display.setTextSize(1);
  display.setTextColor(WHITE);
  display.setCursor(30, 47);
  display.print("Scan Finger");

  display.display();
}

// PHASE 2 helpers
void drawHeart(int cx, int cy, bool filled) {
  if (filled) {
    display.fillCircle(cx - 3, cy, 3, WHITE);
    display.fillCircle(cx + 3, cy, 3, WHITE);
    display.fillTriangle(cx - 6, cy + 1, cx + 6, cy + 1, cx, cy + 7, WHITE);
  } else {
    display.drawCircle(cx - 3, cy, 3, WHITE);
    display.drawCircle(cx + 3, cy, 3, WHITE);
    display.drawTriangle(cx - 6, cy + 1, cx + 6, cy + 1, cx, cy + 7, WHITE);
  }
}

void drawBubbles(int cx, int cy) {
  display.drawCircle(cx, cy, 7, WHITE);
  display.setTextSize(1);
  display.setCursor(cx - 3, cy - 3);
  display.print("O2");
  display.drawCircle(cx + 9, cy + 4, 3, WHITE);
  display.drawCircle(cx - 8, cy + 3, 2, WHITE);
}

void drawWaveGraph() {
  int gx = 2, gy = 42, gw = 60, gh = 20;

  if (waveIndex < 2) return;
  int pts = min(waveIndex, WAVE_LEN);
  float step = (float)gw / WAVE_LEN;

  for (int i = 1; i < pts; i++) {
    int x1 = gx + (int)((i - 1) * step);
    int x2 = gx + (int)(i * step);
    int y1 = gy + gh - 2 - (waveBuffer[i - 1] * (gh - 4) / 100);
    int y2 = gy + gh - 2 - (waveBuffer[i] * (gh - 4) / 100);
    y1 = constrain(y1, gy + 1, gy + gh - 2);
    y2 = constrain(y2, gy + 1, gy + gh - 2);
    display.drawLine(x1, y1, x2, y2, WHITE);
  }
}

// PHASE 2
void drawReadings() {
  display.clearDisplay();

  display.drawLine(64, 0, 64, 63, WHITE);

  // LEFT: Heart
  static bool heartFill = true;
  static uint32_t lastToggle = 0;
  if (millis() - lastToggle > 500) { heartFill = !heartFill; lastToggle = millis(); }
  drawHeart(32, 6, heartFill);

  display.setTextSize(2);
  display.setCursor(12, 17);
  display.print((int)heartRate);

  display.setTextSize(1);
  display.setCursor(40, 24);
  display.print("BPM");

  drawWaveGraph();

  // RIGHT: SpO2
  drawBubbles(96, 8);

  display.setTextSize(2);
  display.setCursor(83, 20);
  display.print(spO2);

  display.setTextSize(1);
  display.setCursor(112, 27);
  display.print("%");

  // status
  display.setCursor(82, 50);
  if (spO2 >= 95)      display.print("NORMAL");
  else if (spO2 >= 90) display.print("LOW");
  else                 display.print("CRITICAL");

  display.display();
}

// SETUP
void setup() {
  Serial.begin(115200);
  Wire.begin(SDA_PIN, SCL_PIN);

  if (!display.begin(SSD1306_SWITCHCAPVCC, SCREEN_ADDRESS)) {
    Serial.println("OLED init failed!");
    while (true);
  }

  memset(waveBuffer, 0, sizeof(waveBuffer));

  display.clearDisplay();
  display.setTextColor(WHITE);
  display.setTextSize(1);
  display.setCursor(20, 28);
  display.println("Initializing...");
  display.display();
  delay(1200);

  if (!pox.begin()) {
    Serial.println("MAX30100 FAILED!");
    display.clearDisplay();
    display.setCursor(8, 24);
    display.println("MAX30100 Error!");
    display.setCursor(5, 36);
    display.println("Check wiring");
    display.display();
    while (true);
  }

  pox.setIRLedCurrent(MAX30100_LED_CURR_7_6MA);
  pox.setOnBeatDetectedCallback(onBeatDetected);
  Serial.println("Ready!");
}

// LOOP
void loop() {
  pox.update();

  if (millis() - tsLastReport > REPORTING_PERIOD_MS) {
    heartRate = pox.getHeartRate();
    spO2     = pox.getSpO2();
    fingerDetected = (heartRate > 0 && spO2 > 0);

    int waveVal = fingerDetected ? constrain((int)(heartRate / 2.0), 0, 100) : 0;
    if (waveIndex < WAVE_LEN) {
      waveBuffer[waveIndex++] = waveVal;
    } else {
      memmove(waveBuffer, waveBuffer + 1, (WAVE_LEN - 1) * sizeof(int));
      waveBuffer[WAVE_LEN - 1] = waveVal;
    }

    Serial.print("BPM: "); Serial.print(heartRate);
    Serial.print(" | SpO2: "); Serial.print(spO2); Serial.println("%");

    tsLastReport = millis();
  }

  if (!fingerDetected) {
    drawFingerprint();
  } else {
    drawReadings();
  }

  delay(50);
}
// 引入显示屏库
#include <Adafruit_GFX.h>
#include <Adafruit_ST7735.h>
#include <SPI.h>
#include <Adafruit_NeoPixel.h>
#include <arduinoFFT.h>
#include <math.h>

// TFT 引脚定义
#define TFT_CS    14
#define TFT_DC    27
#define TFT_RST   26
#define TFT_SCL   33
#define TFT_SDA   25

// 编码器引脚定义
#define CLK 22
#define DT  21

// 按键引脚定义
#define KEY1_PIN 4
#define KEY2_PIN 17
#define KEY3_PIN 18

// LED 灯带定义
#define LED_PIN 16
#define LED_COUNT 64
#define MATRIX_WIDTH 8
#define MATRIX_HEIGHT 8

// 传感器与蜂鸣器
#define LIGHT_SENSOR_PIN 2
#define BUZZER_PIN 5
#define MIC_PIN 34

// ADC 取值与采样参数
#define ADC_MAX_VALUE 4095
#define MIC_SAMPLE_COUNT 128
#define VOCAL_BAND_COUNT 8
#define MIC_NOISE_FLOOR 60
#define MIC_SAMPLING_FREQUENCY 4000
#define LIGHT_UPDATE_MS 10
#define VOCAL_UPDATE_MS 45
#define MIC_LOG_MS 100

Adafruit_ST7735 tft = Adafruit_ST7735(TFT_CS, TFT_DC, TFT_SDA, TFT_SCL, TFT_RST);
Adafruit_NeoPixel strip(LED_COUNT, LED_PIN, NEO_GRB + NEO_KHZ800);
double vReal[MIC_SAMPLE_COUNT];
double vImag[MIC_SAMPLE_COUNT];
ArduinoFFT<double> FFT = ArduinoFFT<double>(vReal, vImag, MIC_SAMPLE_COUNT, MIC_SAMPLING_FREQUENCY);
const uint8_t spectrumBandStarts[VOCAL_BAND_COUNT] = {2, 3, 5, 8, 12, 18, 27, 40};
const uint8_t spectrumBandEnds[VOCAL_BAND_COUNT] = {2, 4, 7, 11, 17, 26, 39, 63};
const float spectrumBandGains[VOCAL_BAND_COUNT] = {1.0f, 1.1f, 1.2f, 1.35f, 1.55f, 1.8f, 2.1f, 2.4f};

// 编码器变量
int16_t Num = 0;
int lastCLK = HIGH;
unsigned long lastChangeTime = 0;

// 菜单相关变量
const char* modes[] = {"SWITCH", "AI", "VOCAL"};
const int modeCount = 3;
int selectedMode = 0;
bool inMenu = true;

// SWITCH 子菜单
const char* switchModes[] = {"MANU", "AUTO"};
const int switchModeCount = 2;
int selectedSwitchMode = 0;
bool inSwitchMenu = false;

// 按键变量
int lastKey1State = HIGH;
int lastKey2State = HIGH;
int lastKey3State = HIGH;
unsigned long lastKeyTime = 0;

// 灯光控制变量
const char* colorNames[] = {"RED", "GREEN", "BLUE", "WHITE"};
uint32_t colors[] = {
  strip.Color(255, 0, 0),
  strip.Color(0, 255, 0),
  strip.Color(0, 0, 255),
  strip.Color(255, 255, 255)
};
int brightnessLevels[] = {40, 100, 240};
int brightnessIndex = 1;
int colorIndex = 0;
int appliedBrightness = 100;

// 光敏相关变量
int lightRaw = 0;
uint32_t lightVoltage = 0;
float lightFiltered = 0.0f;
unsigned long lastLightUpdate = 0;

// 拾音相关变量
uint8_t vocalColumns[MATRIX_WIDTH] = {0};
float vocalPeaks[MATRIX_WIDTH] = {0};
float micDcEstimate = ADC_MAX_VALUE / 2.0f;
float soundLevelFiltered = 0.0f;
int micAmplitude = 0;
float peakFrequencyHz = 0.0f;
unsigned long lastVocalUpdate = 0;
unsigned long lastMicLogTime = 0;
bool vocalScreenDrawn = false;

// 显示更新标志
bool needUpdate = true;
int lastBrightnessShown = -1;
int lastColorShown = -1;

void setup() {
  Serial.begin(115200);

  pinMode(CLK, INPUT_PULLUP);
  pinMode(DT, INPUT_PULLUP);
  pinMode(KEY1_PIN, INPUT_PULLUP);
  pinMode(KEY2_PIN, INPUT_PULLUP);
  pinMode(KEY3_PIN, INPUT_PULLUP);

  pinMode(BUZZER_PIN, OUTPUT);
  digitalWrite(BUZZER_PIN, HIGH);

  strip.begin();
  strip.setBrightness(appliedBrightness);
  strip.clear();
  strip.show();

  analogReadResolution(12);
  analogSetAttenuation(ADC_11db);

  tft.initR(INITR_BLACKTAB);
  tft.setRotation(1);
  tft.fillScreen(ST7735_BLACK);

  lastCLK = digitalRead(CLK);
  lastKey1State = digitalRead(KEY1_PIN);
  lastKey2State = digitalRead(KEY2_PIN);
  lastKey3State = digitalRead(KEY3_PIN);

  updateAmbientLight(true);
  applyStaticColor();
  drawMenu();

  Serial.println("Smart Light System started");
  Serial.println("Mic spectrum log -> USB Serial");
}

void loop() {
  Encoder();
  updateAmbientLight(false);
  handleMenuLogic();
  handleKey();
  updateLight();
}

void Encoder() {
  int currentCLK = digitalRead(CLK);

  if (lastCLK == HIGH && currentCLK == LOW) {
    if (millis() - lastChangeTime > 50) {
      if (digitalRead(DT) == currentCLK) {
        Num++;
        Serial.println("CW (+1)");
      } else {
        Num--;
        Serial.println("CCW (-1)");
      }
      buzzerBeep();
      lastChangeTime = millis();
    }
  }
  lastCLK = currentCLK;
}

void handleMenuLogic() {
  if (inMenu) {
    int newMode = Num % modeCount;
    if (newMode < 0) {
      newMode += modeCount;
    }

    if (newMode != selectedMode) {
      selectedMode = newMode;
      needUpdate = true;
    }

    if (needUpdate) {
      drawMenu();
      needUpdate = false;
    }
    return;
  }

  if (inSwitchMenu) {
    int newSwitchMode = Num % switchModeCount;
    if (newSwitchMode < 0) {
      newSwitchMode += switchModeCount;
    }

    if (newSwitchMode != selectedSwitchMode) {
      selectedSwitchMode = newSwitchMode;
      needUpdate = true;
    }

    if (needUpdate) {
      drawSwitchMenu();
      needUpdate = false;
    }
    return;
  }

  if (selectedMode == 0) {
    if (selectedSwitchMode == 0) {
      if (needUpdate || brightnessLevels[brightnessIndex] != lastBrightnessShown || colorIndex != lastColorShown) {
        drawManuMode();
        lastBrightnessShown = brightnessLevels[brightnessIndex];
        lastColorShown = colorIndex;
        needUpdate = false;
      }
    } else {
      handleAutoMode();
      if (needUpdate || brightnessLevels[brightnessIndex] != lastBrightnessShown || colorIndex != lastColorShown) {
        drawAutoMode();
        lastBrightnessShown = brightnessLevels[brightnessIndex];
        lastColorShown = colorIndex;
        needUpdate = false;
      }
    }
  } else if (selectedMode == 1) {
    if (needUpdate) {
      drawAIMode();
      needUpdate = false;
    }
  } else if (selectedMode == 2) {
    if (needUpdate || !vocalScreenDrawn) {
      drawVocalMode();
      needUpdate = false;
    }
    handleVocalMode();
  }
}

void handleKey() {
  int currentKey1 = digitalRead(KEY1_PIN);
  if (lastKey1State == HIGH && currentKey1 == LOW) {
    if (millis() - lastKeyTime > 200) {
      buzzerBeep();

      if (inMenu) {
        inMenu = false;
        vocalScreenDrawn = false;
        if (selectedMode == 0) {
          inSwitchMenu = true;
          Num = selectedSwitchMode;
        } else {
          Num = 0;
        }
        needUpdate = true;
        Serial.print("Enter mode: ");
        Serial.println(modes[selectedMode]);
      } else if (inSwitchMenu) {
        inSwitchMenu = false;
        Num = 0;
        needUpdate = true;
        Serial.print("Enter SWITCH mode: ");
        Serial.println(switchModes[selectedSwitchMode]);
      } else {
        inMenu = true;
        inSwitchMenu = false;
        Num = selectedMode;
        needUpdate = true;
        vocalScreenDrawn = false;
        applyStaticColor();
        Serial.println("Back to menu");
      }
      lastKeyTime = millis();
    }
  }
  lastKey1State = currentKey1;

  int currentKey2 = digitalRead(KEY2_PIN);
  if (lastKey2State == HIGH && currentKey2 == LOW) {
    if (millis() - lastKeyTime > 200) {
      if (!inMenu && !inSwitchMenu && selectedMode == 0 && selectedSwitchMode == 0) {
        buzzerBeep();
        brightnessIndex = (brightnessIndex + 1) % 3;
        applyStaticColor();
        needUpdate = true;
        Serial.print("Brightness: ");
        Serial.println(brightnessLevels[brightnessIndex]);
      }
      lastKeyTime = millis();
    }
  }
  lastKey2State = currentKey2;

  int currentKey3 = digitalRead(KEY3_PIN);
  if (lastKey3State == HIGH && currentKey3 == LOW) {
    if (millis() - lastKeyTime > 200) {
      if (!inMenu && !inSwitchMenu && (selectedMode == 0 || selectedMode == 2)) {
        buzzerBeep();
        colorIndex = (colorIndex + 1) % 4;
        if (selectedMode != 2) {
          applyStaticColor();
        }
        needUpdate = true;
        Serial.print("Color changed to index: ");
        Serial.println(colorIndex);
      }
      lastKeyTime = millis();
    }
  }
  lastKey3State = currentKey3;
}

void buzzerBeep() {
  digitalWrite(BUZZER_PIN, LOW);
  delay(50);
  digitalWrite(BUZZER_PIN, HIGH);
}

void updateLight() {
  if (inMenu || inSwitchMenu) {
    applyStaticColor();
    return;
  }

  if (selectedMode == 0 && selectedSwitchMode == 1) {
    return;
  }

  if (selectedMode == 2) {
    return;
  }

  applyStaticColor();
}

void updateAmbientLight(bool forceUpdate) {
  if (!forceUpdate && millis() - lastLightUpdate < LIGHT_UPDATE_MS) {
    return;
  }

  lightRaw = analogRead(LIGHT_SENSOR_PIN);
  lightVoltage = analogReadMilliVolts(LIGHT_SENSOR_PIN);

  if (forceUpdate) {
    lightFiltered = lightRaw;
  } else {
    lightFiltered = lightFiltered * 0.82f + lightRaw * 0.18f;
  }

  lastLightUpdate = millis();
}

int getAmbientBrightness() {
  int mapped = map((int)lightFiltered, 0, ADC_MAX_VALUE, 20, 255);
  return constrain(mapped, 20, 255);
}

void handleAutoMode() {
  int ambientBrightness = getAmbientBrightness();
  appliedBrightness = ambientBrightness;
  applyStaticColor();
}

void handleVocalMode() {
  if (millis() - lastVocalUpdate < VOCAL_UPDATE_MS) {
    return;
  }

  captureMicrophoneSamples();
  runMicrophoneFFT();

  appliedBrightness = getAmbientBrightness();
  drawVocalMatrix();
  drawVocalStats();

  if (millis() - lastMicLogTime >= MIC_LOG_MS) {
    Serial.print("MIC amp:");
    Serial.print(micAmplitude);
    Serial.print(" level:");
    Serial.print((int)soundLevelFiltered);
    Serial.print(" peakHz:");
    Serial.print((int)peakFrequencyHz);
    Serial.print(" bands:");
    for (int i = 0; i < VOCAL_BAND_COUNT; i++) {
      Serial.print(vocalColumns[i]);
      if (i < VOCAL_BAND_COUNT - 1) {
        Serial.print(',');
      }
    }
    Serial.println();
    lastMicLogTime = millis();
  }

  lastVocalUpdate = millis();
}

void captureMicrophoneSamples() {
  const unsigned long samplingPeriodUs = 1000000UL / MIC_SAMPLING_FREQUENCY;
  unsigned long sampleStart = micros();
  int maxCentered = 0;

  for (int i = 0; i < MIC_SAMPLE_COUNT; i++) {
    while (micros() - sampleStart < samplingPeriodUs) {
    }
    sampleStart += samplingPeriodUs;

    int sample = analogRead(MIC_PIN);
    micDcEstimate = micDcEstimate * 0.999f + sample * 0.001f;

    int centered = sample - (int)micDcEstimate;
    int magnitude = abs(centered);
    if (magnitude < MIC_NOISE_FLOOR) {
      centered = 0;
      magnitude = 0;
    }

    if (magnitude > maxCentered) {
      maxCentered = magnitude;
    }

    vReal[i] = centered;
    vImag[i] = 0.0;
  }

  micAmplitude = maxCentered;
  soundLevelFiltered = soundLevelFiltered * 0.65f + maxCentered * 0.35f;
}

void runMicrophoneFFT() {
  FFT.dcRemoval();
  FFT.windowing(FFTWindow::Hamming, FFTDirection::Forward);
  FFT.compute(FFTDirection::Forward);
  FFT.complexToMagnitude();

  peakFrequencyHz = FFT.majorPeak();

  for (int band = 0; band < VOCAL_BAND_COUNT; band++) {
    double bandEnergy = 0.0;
    int count = 0;

    for (int bin = spectrumBandStarts[band]; bin <= spectrumBandEnds[band]; bin++) {
      bandEnergy += vReal[bin];
      count++;
    }

    if (count > 0) {
      bandEnergy /= count;
    }

    double scaledEnergy = log10(1.0 + bandEnergy) * spectrumBandGains[band];
    int height = constrain((int)round(scaledEnergy), 0, MATRIX_HEIGHT);

    vocalColumns[band] = (uint8_t)(vocalColumns[band] * 0.45f + height * 0.55f);
    if (height >= vocalPeaks[band]) {
      vocalPeaks[band] = height;
    } else {
      vocalPeaks[band] -= 0.65f;
      if (vocalPeaks[band] < 0.0f) {
        vocalPeaks[band] = 0.0f;
      }
    }
  }
}

void applyStaticColor() {
  appliedBrightness = (selectedMode == 0 && !inSwitchMenu && selectedSwitchMode == 1) ? getAmbientBrightness() : brightnessLevels[brightnessIndex];
  strip.setBrightness(appliedBrightness);
  setAllColor(colors[colorIndex], false);
  strip.show();
}

void drawVocalMatrix() {
  strip.setBrightness(appliedBrightness);

  for (int x = 0; x < MATRIX_WIDTH; x++) {
    for (int y = 0; y < MATRIX_HEIGHT; y++) {
      bool on = y < vocalColumns[x];
      bool peakOn = ((MATRIX_HEIGHT - 1 - y) == constrain((int)roundf(vocalPeaks[x]), 0, MATRIX_HEIGHT - 1));
      uint32_t pixelColor = 0;

      if (on) {
        int level = MATRIX_HEIGHT - y;
        pixelColor = getLevelColor(level);
      }
      if (peakOn && vocalColumns[x] > 0) {
        pixelColor = strip.Color(255, 255, 255);
      }

      strip.setPixelColor(matrixIndex(x, y), pixelColor);
    }
  }

  strip.show();
}

uint32_t getLevelColor(int level) {
  if (level >= 8) {
    return strip.Color(255, 20, 10);
  }
  if (level >= 7) {
    return strip.Color(255, 90, 0);
  }
  if (level >= 6) {
    return strip.Color(255, 150, 0);
  }
  if (level >= 5) {
    return strip.Color(210, 255, 0);
  }
  if (level >= 4) {
    return strip.Color(80, 255, 40);
  }
  if (level >= 3) {
    return strip.Color(0, 255, 130);
  }
  if (level >= 2) {
    return strip.Color(0, 180, 255);
  }
  return strip.Color(0, 60, 255);
}

uint16_t matrixIndex(uint8_t x, uint8_t y) {
  uint8_t physicalY = MATRIX_HEIGHT - 1 - y;
  if (x % 2 == 0) {
    return x * MATRIX_HEIGHT + physicalY;
  }
  return x * MATRIX_HEIGHT + (MATRIX_HEIGHT - 1 - physicalY);
}

void setAllColor(uint32_t color, bool pushNow) {
  for (int i = 0; i < strip.numPixels(); i++) {
    strip.setPixelColor(i, color);
  }

  if (pushNow) {
    strip.show();
  }
}

void drawMenu() {
  tft.fillScreen(ST7735_BLACK);
  tft.setTextColor(ST7735_YELLOW);
  tft.setTextSize(2);

  int16_t x1, y1;
  uint16_t w, h;
  tft.getTextBounds("MODE", 0, 0, &x1, &y1, &w, &h);
  int x = (tft.width() - w) / 2;
  tft.setCursor(x, 5);
  tft.print("MODE");

  int startY = 30;
  int lineHeight = 20;

  for (int i = 0; i < modeCount; i++) {
    int y = startY + i * lineHeight;

    if (i == selectedMode) {
      tft.setTextColor(ST7735_GREEN);
      tft.setCursor(5, y);
      tft.print("*");
    }

    tft.setTextColor(i == selectedMode ? ST7735_GREEN : ST7735_WHITE);
    tft.setCursor(20, y);
    tft.print(modes[i]);
  }
}

void drawSwitchMenu() {
  tft.fillScreen(ST7735_BLACK);
  tft.setTextColor(ST7735_CYAN);
  tft.setTextSize(2);

  int16_t x1, y1;
  uint16_t w, h;
  tft.getTextBounds("SWITCH", 0, 0, &x1, &y1, &w, &h);
  int x = (tft.width() - w) / 2;
  tft.setCursor(x, 5);
  tft.print("SWITCH");

  int startY = 35;
  int lineHeight = 20;

  for (int i = 0; i < switchModeCount; i++) {
    int y = startY + i * lineHeight;

    if (i == selectedSwitchMode) {
      tft.setTextColor(ST7735_GREEN);
      tft.setCursor(5, y);
      tft.print("*");
    }

    tft.setTextColor(i == selectedSwitchMode ? ST7735_GREEN : ST7735_WHITE);
    tft.setCursor(20, y);
    tft.print(switchModes[i]);
  }

  tft.setTextColor(ST7735_WHITE);
  tft.setTextSize(1);
  tft.setCursor(5, 110);
  tft.print("K1:Confirm");
}

void drawManuMode() {
  tft.fillScreen(ST7735_BLACK);
  drawModeHeader("MANU", ST7735_CYAN);
  drawLightAndColor(brightnessLevels[brightnessIndex]);

  tft.setTextColor(ST7735_WHITE);
  tft.setTextSize(1);
  tft.setCursor(5, 100);
  tft.print("K2:Bright K3:Color");
}

void drawAutoMode() {
  tft.fillScreen(ST7735_BLACK);
  drawModeHeader("AUTO", ST7735_CYAN);
  drawLightAndColor(appliedBrightness);

  tft.setTextColor(ST7735_WHITE);
  tft.setTextSize(1);
  tft.setCursor(5, 90);
  tft.print("Light->LED direct");
  tft.setCursor(5, 105);
  tft.print("K3:Color");
}

void drawAIMode() {
  tft.fillScreen(ST7735_BLACK);
  tft.setTextColor(ST7735_MAGENTA);
  tft.setTextSize(3);

  int16_t x1, y1;
  uint16_t w, h;
  tft.getTextBounds("AI", 0, 0, &x1, &y1, &w, &h);
  int x = (tft.width() - w) / 2;
  int y = (tft.height() - h) / 2;
  tft.setCursor(x, y);
  tft.print("AI");

  tft.setTextColor(ST7735_WHITE);
  tft.setTextSize(1);
  tft.setCursor(10, tft.height() - 15);
  tft.print("Reserved");
}

void drawVocalMode() {
  tft.fillScreen(ST7735_BLACK);
  drawModeHeader("VOCAL", ST7735_ORANGE);

  tft.setTextColor(ST7735_WHITE);
  tft.setTextSize(1);
  tft.setCursor(5, 32);
  tft.print("8x8 sound matrix");
  tft.setCursor(5, 46);
  tft.print("K3:Color tint");

  drawVocalStats();
  vocalScreenDrawn = true;
}

void drawModeHeader(const char* title, uint16_t color) {
  tft.setTextColor(color);
  tft.setTextSize(2);

  int16_t x1, y1;
  uint16_t w, h;
  tft.getTextBounds(title, 0, 0, &x1, &y1, &w, &h);
  int x = (tft.width() - w) / 2;
  tft.setCursor(x, 5);
  tft.print(title);
}

void drawLightAndColor(int shownBrightness) {
  tft.setTextColor(ST7735_WHITE);
  tft.setTextSize(2);
  tft.setCursor(5, 35);
  tft.print("Light:");

  tft.setTextColor(ST7735_YELLOW);
  tft.setCursor(75, 35);
  tft.print("    ");
  tft.setCursor(75, 35);
  tft.print(shownBrightness);

  tft.setTextColor(ST7735_WHITE);
  tft.setCursor(5, 60);
  tft.print("Color:");

  tft.setTextColor(getDisplayColor(colorIndex));
  tft.setCursor(75, 60);
  tft.print("     ");
  tft.setCursor(75, 60);
  tft.print(colorNames[colorIndex]);
}

void drawVocalStats() {
  tft.fillRect(0, 70, tft.width(), 58, ST7735_BLACK);
  tft.setTextSize(1);
  tft.setTextColor(ST7735_YELLOW);
  tft.setCursor(5, 74);
  tft.print("Sound:");
  tft.setCursor(55, 74);
  tft.print((int)soundLevelFiltered);

  tft.setTextColor(ST7735_CYAN);
  tft.setCursor(5, 88);
  tft.print("Low/Hi:");
  tft.setCursor(55, 88);
  tft.print(vocalColumns[0]);
  tft.print("/");
  tft.print(vocalColumns[7]);

  tft.setTextColor(ST7735_GREEN);
  tft.setCursor(5, 102);
  tft.print("LuxADC:");
  tft.setCursor(55, 102);
  tft.print((int)lightFiltered);
}

uint16_t getDisplayColor(int index) {
  switch (index) {
    case 0: return ST7735_RED;
    case 1: return ST7735_GREEN;
    case 2: return ST7735_BLUE;
    case 3: return ST7735_WHITE;
    default: return ST7735_WHITE;
  }
}

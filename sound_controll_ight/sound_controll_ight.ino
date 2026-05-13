// 引入显示屏库
#include <Adafruit_GFX.h>
#include <Adafruit_ST7735.h>
#include <SPI.h>
#include <Adafruit_NeoPixel.h>
#include <arduinoFFT.h>
#include <Preferences.h>
#include <BluetoothSerial.h>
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
#define VocalLED 15

// ADC 取值与采样参数
#define ADC_MAX_VALUE 4095
#define MIC_SAMPLE_COUNT 64
#define VOCAL_BAND_COUNT 8
#define MIC_NOISE_FLOOR 22
#define MIC_SAMPLING_FREQUENCY 4000
#define LIGHT_UPDATE_MS 10
#define VOCAL_UPDATE_MS 45
#define MIC_LOG_MS 100

Adafruit_ST7735 tft = Adafruit_ST7735(TFT_CS, TFT_DC, TFT_SDA, TFT_SCL, TFT_RST);
Adafruit_NeoPixel strip(LED_COUNT, LED_PIN, NEO_GRB + NEO_KHZ800);
Preferences prefs;
BluetoothSerial SerialBT;
double vReal[MIC_SAMPLE_COUNT];
double vImag[MIC_SAMPLE_COUNT];
ArduinoFFT<double> FFT = ArduinoFFT<double>(vReal, vImag, MIC_SAMPLE_COUNT, MIC_SAMPLING_FREQUENCY);
// 4000 Hz / 64 samples => each FFT bin is 62.5 Hz.
// Each matrix column represents one frequency band from low to high.
const uint8_t spectrumBandStarts[VOCAL_BAND_COUNT] = {1, 2, 3, 5, 7, 10, 15, 22};
const uint8_t spectrumBandEnds[VOCAL_BAND_COUNT]   = {1, 2, 4, 6, 9, 14, 21, 31};
const float spectrumBandGains[VOCAL_BAND_COUNT] = {1.15f, 1.20f, 1.30f, 1.45f, 1.65f, 1.90f, 2.25f, 2.70f};
const double spectrumBandNoiseFloor = 18.0;
const double spectrumHeightScales[] = {120.0, 90.0, 60.0};
const char* sensitivityNames[] = {"LOW", "MID", "HIGH"};
int vocalSensitivityIndex = 1;

int breathBrightness = 0;
int breathDirection = 1;
unsigned long lastBreathTime = 0;
const int BREATH_STEP = 5;
const unsigned long BREATH_DELAY = 15;

// 编码器变量
int16_t Num = 0;
int lastCLK = HIGH;
unsigned long lastChangeTime = 0;

// 菜单相关变量
const char* modes[] = {"SWITCH", "AI", "VOCAL"};
const int modeCount = 3;
int selectedMode = 0;
bool inMenu = true;
bool powerOn = true;

enum AICommand {
  AI_CMD_NONE,
  AI_CMD_LIGHT_ON,
  AI_CMD_LIGHT_OFF,
  AI_CMD_MODE_MANU,
  AI_CMD_MODE_AUTO,
  AI_CMD_MODE_VOCAL,
  AI_CMD_COLOR_RED,
  AI_CMD_COLOR_GREEN,
  AI_CMD_COLOR_BLUE,
  AI_CMD_COLOR_WHITE,
  AI_CMD_BRIGHT_UP,
  AI_CMD_BRIGHT_DOWN
};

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
bool key1LongHandled = false;
bool key2LongHandled = false;
bool key3LongHandled = false;
unsigned long key1PressStart = 0;
unsigned long key2PressStart = 0;
unsigned long key3PressStart = 0;
const unsigned long KEY_DEBOUNCE_MS = 45;
const unsigned long KEY_LONG_PRESS_MS = 1500;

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
int lightCalMin = 400;
int lightCalMax = 1400;
unsigned long lastSettingsSave = 0;
bool settingsDirty = false;

// 拾音相关变量
uint8_t vocalColumns[MATRIX_WIDTH] = {0};
int16_t vocalVolume[MATRIX_WIDTH] = {0};
float micDcEstimate = ADC_MAX_VALUE / 2.0f;
float soundLevelFiltered = 0.0f;
int micAmplitude = 0;
float peakFrequencyHz = 0.0f;
unsigned long lastVocalUpdate = 0;
unsigned long lastMicLogTime = 0;
unsigned long lastFallTime = 0;
bool vocalScreenDrawn = false;

// 显示更新标志
bool needUpdate = true;
int lastBrightnessShown = -1;
int lastColorShown = -1;
bool manuModeInit = false;
bool autoModeInit = false;
bool vocalModeInit = false;
int lastSoundLevelShown = -1;
int lastLowBandShown = -1;
int lastHighBandShown = -1;
int lastLightFilteredShown = -1;
int lastSensitivityShown = -1;
char serialCommandBuffer[64] = {0};
uint8_t serialCommandLength = 0;
char bluetoothCommandBuffer[64] = {0};
uint8_t bluetoothCommandLength = 0;
char lastAIMessage[32] = "WAIT CMD";
unsigned long lastAIMessageTime = 0;

void setup() {
  Serial.begin(115200);
  SerialBT.begin("SmartLight-ESP32");
  loadSettings();

  pinMode(VocalLED, OUTPUT);
  analogWrite(VocalLED, 255);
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
  Serial.println("Bluetooth command name: SmartLight-ESP32");
}

void loop() {
  processSerialCommands();
  processBluetoothCommands();
  handleKey();
  flushSettings(false);
  if (!powerOn) {
    return;
  }
  Encoder();
  updateAmbientLight(false);
  handleMenuLogic();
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

void resetModeDrawState() {
  manuModeInit = false;
  autoModeInit = false;
  vocalModeInit = false;
  vocalScreenDrawn = false;
  lastBrightnessShown = -1;
  lastColorShown = -1;
  lastSoundLevelShown = -1;
  lastLowBandShown = -1;
  lastHighBandShown = -1;
  lastLightFilteredShown = -1;
  lastSensitivityShown = -1;
}

void markSettingsDirty() {
  settingsDirty = true;
}

void loadSettings() {
  prefs.begin("soundlight", false);
  brightnessIndex = constrain(prefs.getInt("bright", brightnessIndex), 0, 2);
  colorIndex = constrain(prefs.getInt("color", colorIndex), 0, 3);
  selectedMode = constrain(prefs.getInt("mode", selectedMode), 0, modeCount - 1);
  selectedSwitchMode = constrain(prefs.getInt("swmode", selectedSwitchMode), 0, switchModeCount - 1);
  vocalSensitivityIndex = constrain(prefs.getInt("sens", vocalSensitivityIndex), 0, 2);
  lightCalMin = constrain(prefs.getInt("lmin", lightCalMin), 0, ADC_MAX_VALUE);
  lightCalMax = constrain(prefs.getInt("lmax", lightCalMax), 0, ADC_MAX_VALUE);
  if (lightCalMax - lightCalMin < 120) {
    lightCalMin = 400;
    lightCalMax = 1400;
  }
}

void flushSettings(bool force) {
  if (!settingsDirty) {
    return;
  }
  if (!force && millis() - lastSettingsSave < 1200) {
    return;
  }

  prefs.putInt("bright", brightnessIndex);
  prefs.putInt("color", colorIndex);
  prefs.putInt("mode", selectedMode);
  prefs.putInt("swmode", selectedSwitchMode);
  prefs.putInt("sens", vocalSensitivityIndex);
  prefs.putInt("lmin", lightCalMin);
  prefs.putInt("lmax", lightCalMax);
  settingsDirty = false;
  lastSettingsSave = millis();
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
    if (vocalModeInit) {
      analogWrite(VocalLED, 255);
      breathBrightness = 0;
      vocalModeInit = false;
    }
    if (selectedSwitchMode == 0) {
      if (needUpdate || brightnessLevels[brightnessIndex] != lastBrightnessShown || colorIndex != lastColorShown) {
        drawManuMode();
        lastBrightnessShown = brightnessLevels[brightnessIndex];
        lastColorShown = colorIndex;
        needUpdate = false;
      }
    } else {
      handleAutoMode();
      if (needUpdate || appliedBrightness != lastBrightnessShown || colorIndex != lastColorShown) {
        drawAutoMode();
        lastBrightnessShown = appliedBrightness;
        lastColorShown = colorIndex;
        needUpdate = false;
      }
    }
  } else if (selectedMode == 1) {
    handleAIMode();
    if (vocalModeInit) {
      analogWrite(VocalLED, 255);
      breathBrightness = 0;
      vocalModeInit = false;
    }
    if (needUpdate) {
      drawAIMode();
      needUpdate = false;
    }
  } else if (selectedMode == 2) {
    if (needUpdate || !vocalScreenDrawn) {
      drawVocalMode();
      needUpdate = false;
    }
    updateBreath();
    handleVocalMode();
  }
}

void enterPowerOff() {
  flushSettings(true);
  powerOn = false;
  inMenu = true;
  inSwitchMenu = false;
  Num = selectedMode;
  resetModeDrawState();
  analogWrite(VocalLED, 255);
  breathBrightness = 0;
  strip.clear();
  strip.show();
  tft.fillScreen(ST7735_BLACK);
  drawModeHeader("OFF", ST7735_RED);
  tft.setTextColor(ST7735_WHITE);
  tft.setTextSize(1);
  tft.setCursor(18, 58);
  tft.print("Hold K1 to wake");
  needUpdate = true;
  Serial.println("Power off");
}

void wakePowerOn() {
  powerOn = true;
  inMenu = true;
  inSwitchMenu = false;
  Num = selectedMode;
  resetModeDrawState();
  updateAmbientLight(true);
  applyStaticColor();
  drawMenu();
  needUpdate = false;
  Serial.println("Power on");
}

void handleKey1Short() {
  if (inMenu) {
    inMenu = false;
    resetModeDrawState();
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
    resetModeDrawState();
    analogWrite(VocalLED, 255);
    breathBrightness = 0;
    applyStaticColor();
    Serial.println("Back to menu");
  }
}

void handleKey2Short() {
  if (!inMenu && !inSwitchMenu && selectedMode == 0 && selectedSwitchMode == 0) {
    brightnessIndex = (brightnessIndex + 1) % 3;
    applyStaticColor();
    needUpdate = true;
    markSettingsDirty();
    Serial.print("Brightness: ");
    Serial.println(brightnessLevels[brightnessIndex]);
  }
}

void toggleManualAutoMode() {
  selectedMode = 0;
  selectedSwitchMode = (selectedSwitchMode + 1) % switchModeCount;
  inMenu = false;
  inSwitchMenu = false;
  Num = 0;
  resetModeDrawState();
  if (selectedSwitchMode == 0) {
    applyStaticColor();
  }
  markSettingsDirty();
  needUpdate = true;
  Serial.print("Quick SWITCH mode: ");
  Serial.println(switchModes[selectedSwitchMode]);
}

void handleKey3Short() {
  if (!inMenu && !inSwitchMenu && selectedMode == 2) {
    vocalSensitivityIndex = (vocalSensitivityIndex + 1) % 3;
    resetModeDrawState();
    needUpdate = true;
    markSettingsDirty();
    Serial.print("Vocal sensitivity: ");
    Serial.println(sensitivityNames[vocalSensitivityIndex]);
    return;
  }

  if (!inMenu && !inSwitchMenu && selectedMode == 0) {
    colorIndex = (colorIndex + 1) % 4;
    applyStaticColor();
    needUpdate = true;
    markSettingsDirty();
    Serial.print("Color changed to index: ");
    Serial.println(colorIndex);
  }
}

void resetLightCalibration() {
  int center = constrain((int)lightFiltered, 0, ADC_MAX_VALUE);
  lightCalMin = max(0, center - 120);
  lightCalMax = min(ADC_MAX_VALUE, center + 120);
  markSettingsDirty();
  resetModeDrawState();
  needUpdate = true;
  Serial.print("Light calibration reset around ADC: ");
  Serial.println(center);
}

void handleEffectShortcut() {
  if (selectedMode == 2 && !inMenu && !inSwitchMenu) {
    selectedMode = 1;
  } else {
    selectedMode = 2;
  }
  inMenu = false;
  inSwitchMenu = false;
  Num = 0;
  resetModeDrawState();
  markSettingsDirty();
  needUpdate = true;
  Serial.print("Quick mode: ");
  Serial.println(modes[selectedMode]);
}

void handleKey() {
  unsigned long now = millis();
  int currentKey1 = digitalRead(KEY1_PIN);
  int currentKey2 = digitalRead(KEY2_PIN);
  int currentKey3 = digitalRead(KEY3_PIN);

  if (lastKey1State == HIGH && currentKey1 == LOW) {
    key1PressStart = now;
    key1LongHandled = false;
  }
  if (currentKey1 == LOW && !key1LongHandled && now - key1PressStart >= KEY_LONG_PRESS_MS) {
    buzzerBeep();
    if (powerOn) {
      enterPowerOff();
    } else {
      wakePowerOn();
    }
    key1LongHandled = true;
    lastKeyTime = now;
  }
  if (lastKey1State == LOW && currentKey1 == HIGH) {
    if (!key1LongHandled && powerOn && now - key1PressStart >= KEY_DEBOUNCE_MS) {
      buzzerBeep();
      handleKey1Short();
      lastKeyTime = now;
    }
  }
  lastKey1State = currentKey1;

  if (!powerOn) {
    lastKey2State = currentKey2;
    lastKey3State = currentKey3;
    return;
  }

  if (lastKey2State == HIGH && currentKey2 == LOW) {
    key2PressStart = now;
    key2LongHandled = false;
  }
  if (currentKey2 == LOW && !key2LongHandled && now - key2PressStart >= KEY_LONG_PRESS_MS) {
    buzzerBeep();
    if (!inMenu && !inSwitchMenu && selectedMode == 0 && selectedSwitchMode == 1) {
      resetLightCalibration();
    } else {
      toggleManualAutoMode();
    }
    key2LongHandled = true;
    lastKeyTime = now;
  }
  if (lastKey2State == LOW && currentKey2 == HIGH) {
    if (!key2LongHandled && now - key2PressStart >= KEY_DEBOUNCE_MS) {
      buzzerBeep();
      handleKey2Short();
      lastKeyTime = now;
    }
  }
  lastKey2State = currentKey2;

  if (lastKey3State == HIGH && currentKey3 == LOW) {
    key3PressStart = now;
    key3LongHandled = false;
  }
  if (currentKey3 == LOW && !key3LongHandled && now - key3PressStart >= KEY_LONG_PRESS_MS) {
    buzzerBeep();
    handleEffectShortcut();
    key3LongHandled = true;
    lastKeyTime = now;
  }
  if (lastKey3State == LOW && currentKey3 == HIGH) {
    if (!key3LongHandled && now - key3PressStart >= KEY_DEBOUNCE_MS) {
      buzzerBeep();
      handleKey3Short();
      lastKeyTime = now;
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

void updateBreath() {
  if (millis() - lastBreathTime < BREATH_DELAY) {
    return;
  }

  breathBrightness += breathDirection * BREATH_STEP;
  if (breathBrightness >= 255) {
    breathBrightness = 255;
    breathDirection = -1;
  } else if (breathBrightness <= 0) {
    breathBrightness = 0;
    breathDirection = 1;
  }

  analogWrite(VocalLED, 255 - breathBrightness);
  lastBreathTime = millis();
}

void processSerialCommands() {
  while (Serial.available() > 0) {
    char ch = (char)Serial.read();

    if (ch == '\r') {
      continue;
    }

    if (ch == '\n') {
      serialCommandBuffer[serialCommandLength] = '\0';
      if (serialCommandLength > 0) {
        handleAICommand(serialCommandBuffer);
      }
      serialCommandLength = 0;
      serialCommandBuffer[0] = '\0';
      continue;
    }

    if (serialCommandLength < sizeof(serialCommandBuffer) - 1) {
      serialCommandBuffer[serialCommandLength++] = ch;
    }
  }
}

void processBluetoothCommands() {
  while (SerialBT.available() > 0) {
    char ch = (char)SerialBT.read();

    if (ch == '\r') {
      continue;
    }

    if (ch == '\n') {
      bluetoothCommandBuffer[bluetoothCommandLength] = '\0';
      if (bluetoothCommandLength > 0) {
        handleAICommand(bluetoothCommandBuffer);
        SerialBT.print("OK:");
        SerialBT.println(bluetoothCommandBuffer);
      }
      bluetoothCommandLength = 0;
      bluetoothCommandBuffer[0] = '\0';
      continue;
    }

    if (bluetoothCommandLength < sizeof(bluetoothCommandBuffer) - 1) {
      bluetoothCommandBuffer[bluetoothCommandLength++] = ch;
    }
  }
}

void handleAIMode() {
  if (millis() - lastAIMessageTime > 5000 && strcmp(lastAIMessage, "WAIT CMD") != 0) {
    strncpy(lastAIMessage, "WAIT CMD", sizeof(lastAIMessage) - 1);
    lastAIMessage[sizeof(lastAIMessage) - 1] = '\0';
    needUpdate = true;
  }
}

void enterModeDirect(int mode, int switchMode) {
  selectedMode = constrain(mode, 0, modeCount - 1);
  selectedSwitchMode = constrain(switchMode, 0, switchModeCount - 1);
  inMenu = false;
  inSwitchMenu = false;
  Num = 0;
  resetModeDrawState();
  markSettingsDirty();
  needUpdate = true;
}

AICommand parseAICommand(const char* cmd) {
  if (strcmp(cmd, "LIGHT_ON") == 0) return AI_CMD_LIGHT_ON;
  if (strcmp(cmd, "LIGHT_OFF") == 0) return AI_CMD_LIGHT_OFF;
  if (strcmp(cmd, "MANU") == 0) return AI_CMD_MODE_MANU;
  if (strcmp(cmd, "AUTO") == 0) return AI_CMD_MODE_AUTO;
  if (strcmp(cmd, "VOCAL") == 0) return AI_CMD_MODE_VOCAL;
  if (strcmp(cmd, "RED") == 0) return AI_CMD_COLOR_RED;
  if (strcmp(cmd, "GREEN") == 0) return AI_CMD_COLOR_GREEN;
  if (strcmp(cmd, "BLUE") == 0) return AI_CMD_COLOR_BLUE;
  if (strcmp(cmd, "WHITE") == 0) return AI_CMD_COLOR_WHITE;
  if (strcmp(cmd, "BRIGHT_UP") == 0) return AI_CMD_BRIGHT_UP;
  if (strcmp(cmd, "BRIGHT_DOWN") == 0) return AI_CMD_BRIGHT_DOWN;
  return AI_CMD_NONE;
}

void setAIMessage(const char* message) {
  strncpy(lastAIMessage, message, sizeof(lastAIMessage) - 1);
  lastAIMessage[sizeof(lastAIMessage) - 1] = '\0';
  lastAIMessageTime = millis();
  needUpdate = true;
}

void handleAICommand(const char* rawCmd) {
  char cmd[64];
  strncpy(cmd, rawCmd, sizeof(cmd) - 1);
  cmd[sizeof(cmd) - 1] = '\0';

  for (uint8_t i = 0; cmd[i] != '\0'; i++) {
    if (cmd[i] >= 'a' && cmd[i] <= 'z') {
      cmd[i] = cmd[i] - 'a' + 'A';
    }
  }

  AICommand parsed = parseAICommand(cmd);
  if (!powerOn && parsed != AI_CMD_LIGHT_ON) {
    Serial.print("AI CMD ignored while off: ");
    Serial.println(cmd);
    return;
  }

  switch (parsed) {
    case AI_CMD_LIGHT_ON:
      brightnessIndex = 1;
      wakePowerOn();
      enterModeDirect(0, 0);
      applyStaticColor();
      setAIMessage("LIGHT ON");
      break;
    case AI_CMD_LIGHT_OFF:
      enterPowerOff();
      setAIMessage("LIGHT OFF");
      break;
    case AI_CMD_MODE_MANU:
      enterModeDirect(0, 0);
      applyStaticColor();
      setAIMessage("MODE MANU");
      break;
    case AI_CMD_MODE_AUTO:
      enterModeDirect(0, 1);
      setAIMessage("MODE AUTO");
      break;
    case AI_CMD_MODE_VOCAL:
      enterModeDirect(2, selectedSwitchMode);
      setAIMessage("MODE VOCAL");
      break;
    case AI_CMD_COLOR_RED:
      colorIndex = 0;
      applyStaticColor();
      markSettingsDirty();
      setAIMessage("COLOR RED");
      break;
    case AI_CMD_COLOR_GREEN:
      colorIndex = 1;
      applyStaticColor();
      markSettingsDirty();
      setAIMessage("COLOR GREEN");
      break;
    case AI_CMD_COLOR_BLUE:
      colorIndex = 2;
      applyStaticColor();
      markSettingsDirty();
      setAIMessage("COLOR BLUE");
      break;
    case AI_CMD_COLOR_WHITE:
      colorIndex = 3;
      applyStaticColor();
      markSettingsDirty();
      setAIMessage("COLOR WHITE");
      break;
    case AI_CMD_BRIGHT_UP:
      brightnessIndex = min(brightnessIndex + 1, 2);
      applyStaticColor();
      markSettingsDirty();
      setAIMessage("BRIGHT UP");
      break;
    case AI_CMD_BRIGHT_DOWN:
      brightnessIndex = max(brightnessIndex - 1, 0);
      applyStaticColor();
      markSettingsDirty();
      setAIMessage("BRIGHT DOWN");
      break;
    case AI_CMD_NONE:
    default:
      setAIMessage("UNKNOWN CMD");
      break;
  }

  Serial.print("AI CMD: ");
  Serial.println(cmd);
  flushSettings(true);
}

void learnLightCalibration() {
  int val = constrain((int)lightFiltered, 0, ADC_MAX_VALUE);
  bool changed = false;

  if (val < lightCalMin) {
    lightCalMin = val;
    changed = true;
  }
  if (val > lightCalMax) {
    lightCalMax = val;
    changed = true;
  }
  if (lightCalMax - lightCalMin < 120) {
    lightCalMin = max(0, val - 60);
    lightCalMax = min(ADC_MAX_VALUE, val + 60);
    changed = true;
  }

  if (changed) {
    markSettingsDirty();
  }
}

int getAmbientBrightness() {
  int val = (int)lightFiltered;
  int minVal = lightCalMin;
  int maxVal = lightCalMax;
  if (maxVal - minVal < 120) {
    minVal = 400;
    maxVal = 1400;
  }

  if (val <= minVal) return 20;
  if (val >= maxVal) return 240;

  float logMin = log((float)max(1, minVal));
  float logMax = log((float)max(minVal + 1, maxVal));
  float logRange = logMax - logMin;
  float logDiff = log((float)max(1, val)) - logMin;
  float ratio = logDiff / logRange;
  float brightness = 20.0f + (220.0f * ratio);
  return constrain((int)brightness, 20, 240);
}

void handleAutoMode() {
  learnLightCalibration();
  int ambientBrightness = getAmbientBrightness();
  appliedBrightness = ambientBrightness;
  applyStaticColor();
}

void handleVocalMode() {
  bool dropStep = false;
  if (millis() - lastFallTime > 70) {
    dropStep = true;
    lastFallTime = millis();
  }

  if (millis() - lastVocalUpdate < VOCAL_UPDATE_MS) {
    if (dropStep) {
      applySpectrumDecay();
      drawVocalMatrix();
      drawVocalStats();
    }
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

void applySpectrumDecay() {
  for (int i = 0; i < VOCAL_BAND_COUNT; i++) {
    if (vocalVolume[i] > 0) {
      vocalVolume[i] -= 1;
    }
    vocalColumns[i] = constrain(vocalVolume[i], 0, MATRIX_HEIGHT);
  }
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
      bandEnergy += vReal[bin] * vReal[bin];
      count++;
    }

    if (count > 0) {
      bandEnergy = sqrt(bandEnergy / count);
    }

    bandEnergy = max(0.0, bandEnergy - spectrumBandNoiseFloor);
    bandEnergy *= spectrumBandGains[band];

    int height = constrain((int)round(bandEnergy / spectrumHeightScales[vocalSensitivityIndex]), 0, MATRIX_HEIGHT);

    if (vocalVolume[band] < height) {
      vocalVolume[band] = height;
    }
    vocalColumns[band] = constrain(vocalVolume[band], 0, MATRIX_HEIGHT);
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
  fillRainbowMatrix();

  for (int x = 0; x < MATRIX_WIDTH; x++) {
    drawBar(x, vocalColumns[x]);
  }

  strip.show();
}

void fillRainbowMatrix() {
  for (int i = 0; i < LED_COUNT; i++) {
    strip.setPixelColor(i, wheel((uint8_t)(i * 4)));
  }
}

void drawBar(int idx, int16_t value) {
  value = constrain(value, 0, MATRIX_HEIGHT);

  if (idx % 2) {
    for (int i = 0; i < MATRIX_HEIGHT - value; i++) {
      strip.setPixelColor(matrixIndex(idx, MATRIX_HEIGHT - 1 - i), 0);
    }
  } else {
    for (int i = value; i < MATRIX_HEIGHT; i++) {
      strip.setPixelColor(matrixIndex(idx, MATRIX_HEIGHT - 1 - i), 0);
    }
  }
}

uint32_t wheel(uint8_t pos) {
  pos = 255 - pos;
  if (pos < 85) {
    return strip.Color(255 - pos * 3, 0, pos * 3);
  }
  if (pos < 170) {
    pos -= 85;
    return strip.Color(0, pos * 3, 255 - pos * 3);
  }
  pos -= 170;
  return strip.Color(pos * 3, 255 - pos * 3, 0);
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
  drawTopBar("MODE", ST7735_YELLOW);
  drawFooter("K1 OK  ENC Select");

  int startY = 32;
  int lineHeight = 20;

  for (int i = 0; i < modeCount; i++) {
    int y = startY + i * lineHeight;
    tft.fillRect(10, y - 3, 140, 17, i == selectedMode ? ST7735_BLUE : ST7735_BLACK);
    tft.setTextColor(i == selectedMode ? ST7735_WHITE : ST7735_CYAN);
    tft.setTextSize(2);
    tft.setCursor(18, y);
    tft.print(modes[i]);
  }
}

void drawSwitchMenu() {
  tft.fillScreen(ST7735_BLACK);
  drawTopBar("SWITCH", ST7735_CYAN);
  drawFooter("K1 OK  ENC Select");

  int startY = 35;
  int lineHeight = 24;

  for (int i = 0; i < switchModeCount; i++) {
    int y = startY + i * lineHeight;
    tft.fillRect(10, y - 3, 140, 18, i == selectedSwitchMode ? ST7735_BLUE : ST7735_BLACK);
    tft.setTextColor(i == selectedSwitchMode ? ST7735_WHITE : ST7735_CYAN);
    tft.setTextSize(2);
    tft.setCursor(20, y);
    tft.print(switchModes[i]);
  }
}

void drawManuMode() {
  if (!manuModeInit) {
    tft.fillScreen(ST7735_BLACK);
    drawTopBar("MANU", ST7735_CYAN);

    tft.setTextColor(ST7735_WHITE);
    tft.setTextSize(1);
    tft.setCursor(5, 35);
    tft.print("Brightness");
    tft.setCursor(5, 60);
    tft.print("Color");
    tft.setCursor(5, 84);
    tft.print("Level");

    drawFooter("K2 Bright  K3 Color");

    manuModeInit = true;
  }

  char buf[5];
  sprintf(buf, "%3d", brightnessLevels[brightnessIndex]);
  tft.setTextColor(ST7735_YELLOW, ST7735_BLACK);
  tft.setTextSize(2);
  tft.setCursor(92, 30);
  tft.print(buf);

  if (colorIndex != lastColorShown) {
    tft.setTextColor(getDisplayColor(colorIndex), ST7735_BLACK);
    tft.setTextSize(2);
    tft.setCursor(92, 55);
    tft.print("     ");
    tft.setCursor(92, 55);
    tft.print(colorNames[colorIndex]);
  }

  char levelBuf[5];
  sprintf(levelBuf, "%d/3", brightnessIndex + 1);
  tft.setTextColor(ST7735_GREEN, ST7735_BLACK);
  tft.setTextSize(2);
  tft.setCursor(92, 80);
  tft.print(levelBuf);
}

void drawAutoMode() {
  if (!autoModeInit) {
    tft.fillScreen(ST7735_BLACK);
    drawTopBar("AUTO", ST7735_CYAN);

    tft.setTextColor(ST7735_WHITE);
    tft.setTextSize(1);
    tft.setCursor(5, 35);
    tft.print("Brightness");
    tft.setCursor(5, 60);
    tft.print("Lux ADC");
    tft.setCursor(5, 84);
    tft.print("Range");

    drawFooter("K2 Hold Cal  K3 Color");

    autoModeInit = true;
  }

  char buf[5];
  sprintf(buf, "%3d", appliedBrightness);
  tft.setTextColor(ST7735_YELLOW, ST7735_BLACK);
  tft.setTextSize(2);
  tft.setCursor(92, 30);
  tft.print(buf);

  char lightBuf[6];
  sprintf(lightBuf, "%4d", (int)lightFiltered);
  tft.setTextColor(ST7735_GREEN, ST7735_BLACK);
  tft.setCursor(92, 55);
  tft.print(lightBuf);

  char rangeBuf[12];
  sprintf(rangeBuf, "%d-%d", lightCalMin, lightCalMax);
  tft.setTextColor(ST7735_CYAN, ST7735_BLACK);
  tft.setTextSize(1);
  tft.fillRect(92, 84, 65, 10, ST7735_BLACK);
  tft.setCursor(92, 84);
  tft.print(rangeBuf);
}

void drawAIMode() {
  tft.fillScreen(ST7735_BLACK);
  drawTopBar("AI", ST7735_MAGENTA);

  tft.setTextSize(1);
  tft.setTextColor(ST7735_WHITE);
  tft.setCursor(5, 34);
  tft.print("USB / Bluetooth bridge");

  tft.setTextColor(ST7735_YELLOW);
  tft.setCursor(5, 52);
  tft.print("Last:");
  tft.fillRect(42, 52, 110, 10, ST7735_BLACK);
  tft.setCursor(42, 52);
  tft.print(lastAIMessage);

  tft.setTextColor(ST7735_CYAN);
  tft.setCursor(5, 74);
  tft.print("MANU AUTO VOCAL");
  tft.setCursor(5, 88);
  tft.print("RED GREEN BLUE WHITE");
  tft.setCursor(5, 102);
  tft.print("LIGHT ON/OFF");

  drawFooter("BT: SmartLight-ESP32");
}

void drawVocalMode() {
  if (!vocalModeInit) {
    tft.fillScreen(ST7735_BLACK);
    drawTopBar("VOCAL", ST7735_ORANGE);

    tft.setTextColor(ST7735_WHITE);
    tft.setTextSize(1);
    tft.setCursor(5, 31);
    tft.print("8-band spectrum");

    tft.setTextSize(1);
    tft.setTextColor(ST7735_YELLOW);
    tft.setCursor(5, 50);
    tft.print("Sound:");

    tft.setTextColor(ST7735_CYAN);
    tft.setCursor(5, 66);
    tft.print("Low/Hi:");

    tft.setTextColor(ST7735_GREEN);
    tft.setCursor(5, 82);
    tft.print("LuxADC:");

    tft.setTextColor(ST7735_WHITE);
    tft.setCursor(5, 98);
    tft.print("Sens:");

    drawFooter("K3 Sens  K3 Hold AI");

    vocalModeInit = true;
  }

  drawVocalStats();
  vocalScreenDrawn = true;
}

void drawTopBar(const char* title, uint16_t color) {
  tft.fillRect(0, 0, tft.width(), 22, ST7735_BLACK);
  tft.drawFastHLine(0, 23, tft.width(), color);
  tft.setTextColor(color);
  tft.setTextSize(2);

  int16_t x1, y1;
  uint16_t w, h;
  tft.getTextBounds(title, 0, 0, &x1, &y1, &w, &h);
  int x = (tft.width() - w) / 2;
  tft.setCursor(x, 3);
  tft.print(title);
}

void drawModeHeader(const char* title, uint16_t color) {
  drawTopBar(title, color);
}

void drawFooter(const char* text) {
  tft.fillRect(0, 114, tft.width(), 14, ST7735_BLACK);
  tft.drawFastHLine(0, 113, tft.width(), 0x39E7);
  tft.setTextColor(ST7735_WHITE);
  tft.setTextSize(1);
  tft.setCursor(4, 117);
  tft.print(text);
}

void drawVocalStats() {
  int soundNow = (int)soundLevelFiltered;
  int lowBandNow = vocalColumns[0];
  int highBandNow = vocalColumns[VOCAL_BAND_COUNT - 1];
  int lightNow = (int)lightFiltered;
  int sensitivityNow = vocalSensitivityIndex;

  tft.setTextSize(1);
  if (soundNow != lastSoundLevelShown) {
    char buf[6];
    sprintf(buf, "%4d", soundNow);
    tft.setTextColor(ST7735_YELLOW, ST7735_BLACK);
    tft.setCursor(55, 50);
    tft.print(buf);
    lastSoundLevelShown = soundNow;
  }

  if (lowBandNow != lastLowBandShown || highBandNow != lastHighBandShown) {
    char buf[8];
    sprintf(buf, "%d/%d  ", lowBandNow, highBandNow);
    tft.setTextColor(ST7735_CYAN, ST7735_BLACK);
    tft.setCursor(55, 66);
    tft.print(buf);
    lastLowBandShown = lowBandNow;
    lastHighBandShown = highBandNow;
  }

  if (lightNow != lastLightFilteredShown) {
    char buf[6];
    sprintf(buf, "%4d", lightNow);
    tft.setTextColor(ST7735_GREEN, ST7735_BLACK);
    tft.setCursor(55, 82);
    tft.print(buf);
    lastLightFilteredShown = lightNow;
  }

  if (sensitivityNow != lastSensitivityShown) {
    tft.setTextColor(ST7735_WHITE, ST7735_BLACK);
    tft.setCursor(55, 98);
    tft.print("     ");
    tft.setCursor(55, 98);
    tft.print(sensitivityNames[sensitivityNow]);
    lastSensitivityShown = sensitivityNow;
  }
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

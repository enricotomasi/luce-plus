#include <Arduino.h>
#include <M5Unified.h>
#include <Preferences.h>
#include <esp_sleep.h>
#include <driver/gpio.h>
#include "prompt_font.h"

namespace {
// Edit these two UTF-8 lines to change the reality-check prompt.
constexpr const char* promptLines[] = {"STAI", "SOGNANDO?"};

enum class Screen { Splash, Off, Manual };
Screen screen = Screen::Splash;
// No periodic display activation. These timers handle UI and hardware housekeeping.
constexpr uint32_t splashTimeoutMs = 10000;
constexpr uint32_t promptTimeoutMs = 60000;
constexpr uint32_t holdMs = 700;
constexpr uint32_t statusIntervalMs = 1000;
constexpr uint32_t panelSleepDelayMs = 150;
constexpr uint32_t panelWakeSettleMs = 10;
constexpr uint32_t gpioSleepSettleMs = 125;
constexpr uint32_t wakeButtonReleaseMs = 40;
constexpr uint32_t usbCheckIntervalMs = 1000;
constexpr uint64_t sleepingUsbCheckUs = 2000000;

// Unsigned subtraction also works across the millis() rollover.
bool elapsed(uint32_t now, uint32_t since, uint32_t interval) {
  return now - since >= interval;
}
bool charging = false;
Preferences prefs;
M5Canvas frame(&M5.Display);
bool dirty = true;
// Descending order: sunlight, normal, evening, night (not off).
constexpr uint8_t brightnessLevels[] = {128, 18, 8, 2};
constexpr uint8_t brightnessCount = sizeof(brightnessLevels) / sizeof(brightnessLevels[0]);
uint8_t brightnessIndex = 0;
uint8_t colorIndex = 0;
constexpr uint16_t colors[] = {TFT_WHITE, 0x67EC};  // White, light green.
constexpr uint8_t colorCount = sizeof(colors) / sizeof(colors[0]);
uint32_t activity, batteryAt, splashAt;
int battery = -1;

constexpr gpio_num_t blue = GPIO_NUM_11;
bool wakeReady = false, wokeOnBlue = false, panelAsleep = false;
uint32_t panelAt;

bool batteryOnly() {
  auto &pm = M5.Power.M5pm1;
  decltype(pm.getPowerSource()) source;
  return pm.getPowerSource(&source) && source == decltype(source)::battery
      && pm.getVBUSVoltage() < 3500;
}

void show(Screen next, uint32_t now) {
  screen = next;
  activity = now;
  dirty = true;
  if (next == Screen::Off) {
    M5.Display.setBrightness(0);
  } else {
    if (panelAsleep) {
      M5.Display.wakeup(); // Brightness stays at zero until the frame is ready.
      panelAsleep = false;
      panelAt = millis();
    }
    batteryAt = now - statusIntervalMs;
  }
}

void drawPromptLine(const char* line, int y) {
  // Use native-size glyphs; avoid interpolating the top row of the old typeface.
  constexpr int maxWidth = 216;
  frame.setTextSize(1);
  frame.setFont(&lucefont::Prompt33);
  if (frame.textWidth(line) > maxWidth) frame.setFont(&lucefont::Prompt24);
  if (frame.textWidth(line) > maxWidth) {
    // Use fractional scaling only as a last resort for customized long lines.
    frame.setTextSize(static_cast<float>(maxWidth) / frame.textWidth(line));
  }
  frame.drawString(line, 120, y);
}

void draw(uint32_t now) {
  if (screen == Screen::Off || !elapsed(millis(), panelAt, panelWakeSettleMs)) return;
  if (elapsed(now, batteryAt, statusIntervalMs)) {
    batteryAt = now;
    int level = M5.Power.getBatteryLevel();
    bool active = M5.Power.isCharging();
    dirty |= level != battery || active != charging;
    charging = active;
    battery = level;
  }
  if (!dirty) return;
  dirty = false;

  frame.fillScreen(TFT_BLACK);
  frame.setTextDatum(middle_center);
  frame.setTextColor(colors[colorIndex]);
  if (screen == Screen::Splash) {
    frame.setFont(&fonts::FreeSansBold18pt7b);
    frame.setTextSize(1.55f);
    frame.drawString("LUCE+", 120, 68);
  } else {
    drawPromptLine(promptLines[0], 44);
    drawPromptLine(promptLines[1], 92);
  }
  uint16_t ink = battery >= 0 && battery <= 10 ? TFT_RED : TFT_WHITE;
  if (charging) {
    frame.fillTriangle(13, 2, 5, 11, 12, 11, TFT_WHITE);
    frame.fillTriangle(9, 9, 17, 9, 8, 19, TFT_WHITE);
    frame.setFont(&fonts::Font2);
    frame.setTextSize(1);
    frame.setTextDatum(middle_left);
    frame.setTextColor(ink);
    String percent = battery < 0 ? String("--%") : String(battery) + "%";
    frame.drawString(percent, 21, 10);
  }
  frame.drawRoundRect(209, 4, 24, 12, 2, ink);
  frame.fillRect(233, 7, 2, 6, ink);
  int bars = battery < 0 ? 0 : battery <= 33 ? 1 : battery <= 66 ? 2 : 3;
  for (int i = 0; i < bars; ++i) frame.fillRect(212+i*7, 7, 5, 6, ink);
  frame.pushSprite(0, 0);
  M5.Display.setBrightness(brightnessLevels[brightnessIndex]);
}

// Sleep only after release. GPIO wakes immediately even between USB checks.
void idle(uint32_t now) {
  if (!elapsed(now, activity, panelSleepDelayMs)) return;
  if (!panelAsleep) {
    M5.Display.sleep();
    panelAsleep = true;
    panelAt = millis();
    return;
  }
  if (!wakeReady || !elapsed(now, panelAt, gpioSleepSettleMs)
      || M5.BtnA.isPressed() || !gpio_get_level(blue)) return;
  static uint32_t checkedAt;
  static bool onUsb = false;
  if (onUsb && !elapsed(now, checkedAt, usbCheckIntervalMs)) return;
  checkedAt = now;
  onUsb = !batteryOnly();
  if (onUsb) return;
  // This maintenance wake only checks USB; it never lights the display.
  if (esp_sleep_enable_timer_wakeup(sleepingUsbCheckUs) != ESP_OK) return;
  if (esp_light_sleep_start() == ESP_OK)
    wokeOnBlue = esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_GPIO;
}

bool sideActive = false, held = false;
uint32_t sideAt;
void buttons(uint32_t now) {
  static bool consumingWake = false;
  if (consumingWake && elapsed(now, activity, wakeButtonReleaseMs) && !M5.BtnA.isPressed()
      && gpio_get_level(blue)) consumingWake = false;
  if (wokeOnBlue || (!consumingWake && M5.BtnA.wasPressed())) {
    consumingWake = wokeOnBlue;
    wokeOnBlue = false;
    sideActive = false;
    if (screen == Screen::Manual) {
      show(Screen::Off, now);
    } else {
      colorIndex = 0;  // Start in white whenever the blue button opens the prompt.
      show(Screen::Manual, now);
    }
    return;
  }
  if (screen == Screen::Off) {
    sideActive = false;
    return;
  }
  if (M5.BtnB.wasPressed()) {
    sideAt = activity = now;
    sideActive = true;
    held = false;
  }
  if (!sideActive) return;
  if (!held && elapsed(now, sideAt, holdMs)) {
    held = true;
    brightnessIndex = (brightnessIndex + 1) % brightnessCount;
    prefs.putUChar("bright", brightnessIndex);
    activity = now;
    dirty = true;
  }
  if (M5.BtnB.wasReleased()) {
    sideActive = false;
    if (!held) {
      colorIndex = (colorIndex + 1) % colorCount;
      dirty = true;
    }
    activity = now;
  }
}
}

void setup() {
  prefs.begin("luceplus", false);
  // Carry over the old two-level setting on the first run after upgrading.
  brightnessIndex = prefs.isKey("bright")
      ? prefs.getUChar("bright", 0)
      : (prefs.isKey("dim") && prefs.getBool("dim", false) ? 1 : 0);
  if (brightnessIndex >= brightnessCount) brightnessIndex = 0;
  M5.Display.setBrightness(0);
  auto cfg = M5.config();
  cfg.internal_mic = false;
  cfg.internal_spk = false;
  cfg.internal_imu = false;
  cfg.external_imu = false;
  cfg.output_power = false;
  M5.begin(cfg);
  M5.Power.M5pm1.setLedEnLevel(false);
  M5.Display.setRotation(1); // Landscape, blue button on the right.
  wakeReady = gpio_wakeup_enable(blue, GPIO_INTR_LOW_LEVEL) == ESP_OK
           && esp_sleep_enable_gpio_wakeup() == ESP_OK;
  frame.createSprite(240, 135);
  splashAt = activity = millis();
  batteryAt = activity - statusIntervalMs;
}

void loop() {
  M5.update();
  uint32_t now = millis();
  buttons(now);

  if ((screen == Screen::Splash && elapsed(now, splashAt, splashTimeoutMs))
      || (screen == Screen::Manual && elapsed(now, activity, promptTimeoutMs)))
    show(Screen::Off, now);
  draw(now);
  if (screen == Screen::Off) idle(now);
  vTaskDelay(pdMS_TO_TICKS(5));
}

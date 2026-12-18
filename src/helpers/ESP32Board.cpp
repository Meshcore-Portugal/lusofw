#ifdef ESP_PLATFORM

#include "ESP32Board.h"
#include <target.h>

// The RTC backup of ESP32RTCClock, declared in ESP32Board.h.
RTC_NOINIT_ATTR uint32_t _rtc_backup_time;
RTC_NOINIT_ATTR uint32_t _rtc_backup_magic;

#if defined(ADMIN_PASSWORD) && !defined(DISABLE_WIFI_OTA)   // Repeater or Room Server only
#include <WiFi.h>
#include <AsyncTCP.h>
#include <ESPAsyncWebServer.h>
#include <AsyncElegantOTA.h>

#include <SPIFFS.h>

bool ESP32Board::startOTAUpdate(const char* id, char reply[]) {
  inhibit_sleep = true;   // prevent sleep during OTA
  WiFi.softAP("MeshCore-OTA", NULL);

  sprintf(reply, "Started: http://%s/update", WiFi.softAPIP().toString().c_str());
  MESH_DEBUG_PRINTLN("startOTAUpdate: %s", reply);

  static char id_buf[60];
  sprintf(id_buf, "%s (%s)", id, getManufacturerName());
  static char home_buf[90];
  sprintf(home_buf, "<H2>Hi! I am a MeshCore Repeater. ID: %s</H2>", id);

  AsyncWebServer* server = new AsyncWebServer(80);

  server->on("/", HTTP_GET, [](AsyncWebServerRequest *request) {
    request->send(200, "text/html", home_buf);
  });
  server->on("/log", HTTP_GET, [](AsyncWebServerRequest *request) {
    request->send(SPIFFS, "/packet_log", "text/plain");
  });

  AsyncElegantOTA.setID(id_buf);
  AsyncElegantOTA.begin(server);    // Start ElegantOTA
  server->begin();

  return true;
}

#else
bool ESP32Board::startOTAUpdate(const char* id, char reply[]) {
  return false; // not supported
}
#endif

#ifdef LUSOFW_GDFU_TARGET
#include <helpers/gdfu/GdfuTarget.h>
#endif

void ESP32Board::reboot() {
#ifdef LUSOFW_GDFU_TARGET
  // A reboot the firmware asks for (CLI "reboot", new settings after a version change) shows
  // it works: confirm a firmware that came by radio, or the reset would roll it back. Crashes
  // and watchdog resets do not come through here, so they still roll back.
  gdfuTargetConfirmNow();
#endif
  esp_restart();
}

#ifdef LUSOFW_GDFU_TARGET

// "start gdfu": reboot into the GDFU radio update target (no bootloader change on ESP32).
bool ESP32Board::startRadioDFU(char reply[]) {
  // This firmware answers commands, so it works: confirm it before the reboot, or a firmware
  // that came by radio less than a minute ago would roll back.
  gdfuTargetConfirmNow();
  gdfuTargetArm();
  static TimerHandle_t t = xTimerCreate("gdfu", pdMS_TO_TICKS(2000), pdFALSE, NULL,
                                        [](TimerHandle_t) { esp_restart(); });
  if (!t) return false;
  xTimerStart(t, 0);   // deferred, so the CLI reply still goes out over LoRa
  sprintf(reply, "OK: 0x%08lx", (unsigned long)gdfuTargetId());
  return true;
}

bool ESP32Board::radioDFUStatus(char reply[]) {
  gdfuTargetStatus(reply, 150);
  return true;
}
#endif

void ESP32Board::powerOff() {
  enterDeepSleep(0); // Do not wakeup
}

void ESP32Board::enterDeepSleep(uint32_t secs) {
  // Power off the display if any
#ifdef DISPLAY_CLASS
  display.turnOff();
#endif

  // Power off LoRa
  radio_driver.powerOff();

  // Keep LoRa inactive during deepsleep
#ifdef P_LORA_NSS
  digitalWrite(P_LORA_NSS, HIGH);
#if defined(CONFIG_IDF_TARGET_ESP32C3) || defined(CONFIG_IDF_TARGET_ESP32C6)
  gpio_hold_en((gpio_num_t)P_LORA_NSS);
#else
  rtc_gpio_hold_en((gpio_num_t)P_LORA_NSS);
#endif
#endif

  // Power off GPS if any
  if (sensors.getLocationProvider() != NULL) {
    sensors.getLocationProvider()->stop();
  }

  // Flush serial buffers
  Serial.flush();
  delay(100);

  // Clear stale wakeup sources to avoid ghost wakeup
  // This is required when Power Management and automatic lightsleep are enabled
  esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL);

  if (secs > 0) {
    esp_sleep_enable_timer_wakeup(secs * 1000000ULL);
  }

  // Finally set ESP32 into deepsleep
  esp_deep_sleep_start(); // CPU halts here and never returns!
}
#endif

/*
 * GDFU radio update target for ESP32. See GdfuTarget.h and GdfuTargetCore.h.
 */
#if defined(ESP32) && defined(LUSOFW_GDFU_TARGET)

#include "GdfuTarget.h"

#include <SPI.h>
#include <esp_ota_ops.h>
#include <esp_system.h>
#include <esp_attr.h>
#include <esp_task_wdt.h>
#include <helpers/ui/DisplayDriver.h>

#include "GdfuImageStream.h"
#include "GdfuRadio.h"
#include "GdfuTargetCore.h"

#ifndef GDFU_TARGET_IDLE_MS
  #define GDFU_TARGET_IDLE_MS (5UL * 60UL * 1000UL)   // no proxy for 5 min: back to the mesh
#endif
#ifndef GDFU_TARGET_CONFIRM_MS
  #define GDFU_TARGET_CONFIRM_MS 60000UL              // new firmware confirmed after 1 min up
#endif
#define GDFU_TARGET_MAGIC 0x47444655UL                // "GDFU"

RTC_NOINIT_ATTR static uint32_t s_gdfu_magic;

// How the last target session ended, kept across the software reset that follows it.
struct GdfuLast { uint32_t magic; uint8_t code; int32_t err; uint32_t part; uint32_t bytes; };
enum { LAST_NONE = 0, LAST_OK, LAST_IDLE, LAST_RADIO, LAST_BEGIN, LAST_WRITE, LAST_STREAM, LAST_END, LAST_BOOTSET };
static const char* const kLastName[] = { "-", "OK", "idle", "radio", "begin", "write", "stream", "verify", "bootset" };
RTC_NOINIT_ATTR static GdfuLast s_last;
#define GDFU_LAST_MAGIC 0x47444652UL   // "GDFR"
static void setLast(uint8_t code, int32_t err, const esp_partition_t* p, uint32_t bytes) {
  s_last = { GDFU_LAST_MAGIC, code, err, p ? p->address : 0, bytes };
}

// Keep a firmware that came over the air in "pending verify" until gdfuTargetConfirmLoop()
// confirms it, instead of the Arduino core confirming it at boot. A reset before that rolls
// back to the previous firmware.
extern "C" bool verifyRollbackLater() { return true; }

uint32_t gdfuTargetId() {
  uint8_t mac[6] = { 0 };
  esp_efuse_mac_get_default(mac);
  uint32_t const id = ((uint32_t)mac[2] << 24) | ((uint32_t)mac[3] << 16) | ((uint32_t)mac[4] << 8) | mac[5];
  return id ? id : 0x01020304u;
}

void gdfuTargetArm() { s_gdfu_magic = GDFU_TARGET_MAGIC; }

bool gdfuTargetRequested() {
  bool const req = (s_gdfu_magic == GDFU_TARGET_MAGIC) && esp_reset_reason() == ESP_RST_SW;
  s_gdfu_magic = 0;
  return req;
}

void gdfuTargetConfirmNow() {
  esp_ota_img_states_t st;
  const esp_partition_t* running = esp_ota_get_running_partition();
  if (running && esp_ota_get_state_partition(running, &st) == ESP_OK && st == ESP_OTA_IMG_PENDING_VERIFY) {
    esp_ota_mark_app_valid_cancel_rollback();
    Serial.println("GDFU: firmware confirmed");
  }
}

void gdfuTargetConfirmLoop() {
  static bool logged = false, done = false;
  if (!logged && millis() > 5000) {
    logged = true;
    char line[120];
    gdfuTargetStatus(line, sizeof(line));
    Serial.printf("GDFU: %s\n", line);
  }
  if (done || millis() < GDFU_TARGET_CONFIRM_MS) return;
  done = true;
  gdfuTargetConfirmNow();
}

static const char* stateName(const esp_partition_t* p) {
  esp_ota_img_states_t st;
  if (!p || esp_ota_get_state_partition(p, &st) != ESP_OK) return "-";
  switch (st) {
    case ESP_OTA_IMG_NEW: return "NEW";
    case ESP_OTA_IMG_PENDING_VERIFY: return "PEND";
    case ESP_OTA_IMG_VALID: return "VALID";
    case ESP_OTA_IMG_INVALID: return "INVAL";
    case ESP_OTA_IMG_ABORTED: return "ABORT";
    case ESP_OTA_IMG_UNDEFINED: return "UNDEF";   // never set by an OTA update (USB install)
    default: return "?";
  }
}

void gdfuTargetStatus(char* out, size_t cap) {
  const esp_partition_t* run = esp_ota_get_running_partition();
  const esp_partition_t* boot = esp_ota_get_boot_partition();
  const esp_partition_t* alt = esp_ota_get_next_update_partition(NULL);
  int n = snprintf(out, cap, "run %s %s, alt %s %s, boot %s", run ? run->label : "?", stateName(run),
                   alt ? alt->label : "?", stateName(alt), boot ? boot->label : "?");
  if (n > 0 && (size_t)n < cap && s_last.magic == GDFU_LAST_MAGIC) {
    snprintf(out + n, cap - n, "; last %s err 0x%lx @%lx %luB", s_last.code < 9 ? kLastName[s_last.code] : "?",
             (unsigned long)s_last.err, (unsigned long)s_last.part, (unsigned long)s_last.bytes);
  }
}

namespace {

class EspTargetIO : public GdfuTargetIO {
public:
  EspTargetIO(GdfuRadio& r, GdfuImageStream* st, DisplayDriver* d, int8_t led, uint32_t id, uint8_t profile)
    : _radio(r), _stream(st), _disp(d), _led(led), _id(id), _profile(profile) { _writer.h = &_h; }

  uint32_t nowMs() override { return millis(); }

  bool radioSend(const uint8_t* buf, size_t len) override {
    if (_led >= 0) digitalWrite(_led, HIGH);
    bool const ok = _radio.send(buf, len, 200);
    if (_led >= 0) digitalWrite(_led, LOW);
    return ok;
  }
  bool radioRecv(uint8_t* buf, size_t cap, size_t* out_len, uint32_t timeout_ms) override {
    int8_t rssi = 0;
    bool const ok = _radio.recv(buf, cap, out_len, &rssi, timeout_ms);
    if (ok) _rssi = rssi;
    refresh(false);
    return ok;
  }
  bool radioSetTxPower(uint8_t dbm) override { _dbm = dbm; return _radio.setTxPower(dbm); }

  uint32_t imageCapacity() override {
    const esp_partition_t* p = esp_ota_get_next_update_partition(NULL);
    return p ? p->size : 0;
  }
  bool imageBegin(uint32_t size) override {
    imageAbort();
    _part = esp_ota_get_next_update_partition(NULL);
    if (!_part || size > _part->size) return false;
    // Sequential writes: sectors are erased as data arrives, so START is answered at once.
    esp_err_t const e = esp_ota_begin(_part, OTA_WITH_SEQUENTIAL_WRITES, &_h);
    if (e != ESP_OK) { _h = 0; setLast(LAST_BEGIN, e, _part, size); return false; }
    _open = true;
    _stream->begin(_part->size, CONFIG_IDF_FIRMWARE_CHIP_ID);
    return true;
  }
  bool imageHeaderOk(const uint8_t* d, size_t n) override {
    // Plain ESP image for this chip (refuses nRF52 images and other ESP32 chips), or a
    // GDZ1 compressed image, whose plain header is checked before anything is written.
    return _stream->header(d, n);
  }
  bool imageWrite(const uint8_t* d, size_t n) override {
    if (_open && _stream->write(d, n, _writer)) return true;
    setLast(_writer.err != ESP_OK ? LAST_WRITE : LAST_STREAM, _writer.err, _part, _stream->plainSize());
    return false;
  }
  bool imageEnd() override {
    if (!_open) return false;
    _open = false;
    if (!_stream->finish()) { esp_ota_abort(_h); setLast(LAST_STREAM, 0, _part, _stream->plainSize()); return false; }
    esp_err_t const e = esp_ota_end(_h);   // verifies the plain ESP image (checksum, SHA-256)
    if (e != ESP_OK) { setLast(LAST_END, e, _part, _stream->plainSize()); return false; }
    return true;
  }
  bool imageActivate() override {
    esp_err_t const e = _part ? esp_ota_set_boot_partition(_part) : ESP_FAIL;
    setLast(e == ESP_OK ? LAST_OK : LAST_BOOTSET, e, _part, _stream->plainSize());
    if (e == ESP_OK) {
      Serial.printf("GDFU target: %s set to boot (%lu bytes), boot partition now %s\n", _part->label,
                    (unsigned long)_stream->plainSize(), esp_ota_get_boot_partition()->label);
    }
    return e == ESP_OK;
  }
  void imageAbort() override {
    if (_open) { esp_ota_abort(_h); _open = false; }
  }

  void onProgress(uint32_t done, uint32_t total) override { _done = done; _total = total; refresh(false); }
  void onState(const char* s) override { _state = s; refresh(true); }

private:
  GdfuRadio& _radio;
  GdfuImageStream* _stream;   // 43 KB (inflate state + 32 KB window), heap, target mode only
  DisplayDriver* _disp;
  int8_t _led;
  uint32_t _id;
  uint8_t _profile;
  const esp_partition_t* _part = nullptr;
  esp_ota_handle_t _h = 0;
  bool _open = false;
  struct OtaWriter : GdfuImageWriter {
    esp_ota_handle_t* h;
    esp_err_t err = ESP_OK;
    bool write(const uint8_t* d, size_t n) override { err = esp_ota_write(*h, d, n); return err == ESP_OK; }
  } _writer;
  const char* _state = "ADV";
  uint32_t _done = 0, _total = 0, _last_draw = 0;
  int8_t _rssi = 0;
  uint8_t _dbm = 10;

  void refresh(bool force) {
    if (!_disp) return;
    uint32_t const now = millis();
    if (!force && now - _last_draw < 1000) return;
    _last_draw = now;
    char line[32];
    _disp->startFrame();
    _disp->setTextSize(1);
    _disp->setCursor(0, 0);  _disp->print("GDFU ALVO (radio)");
    snprintf(line, sizeof(line), "ID 0x%08lx", (unsigned long)_id);
    _disp->setCursor(0, 12); _disp->print(line);
    snprintf(line, sizeof(line), "%lu.%03lu MHz %ddBm", (unsigned long)(GdfuRadio::profileFrequency(_profile) / 1000000UL),
             (unsigned long)(GdfuRadio::profileFrequency(_profile) / 1000UL % 1000UL), _dbm);
    _disp->setCursor(0, 24); _disp->print(line);
    if (_total) snprintf(line, sizeof(line), "%s %lu%% %ddBm", _state, (unsigned long)((uint64_t)_done * 100 / _total), _rssi);
    else snprintf(line, sizeof(line), "%s", _state);
    _disp->setCursor(0, 36); _disp->print(line);
    _disp->setCursor(0, 48); _disp->print("RESET = sair");
    _disp->endFrame();
  }
};

}  // namespace

void gdfuTargetRun(const GdfuTargetBoardConfig& cfg, DisplayDriver* disp) {
  esp_task_wdt_delete(NULL);   // long radio waits; the loop has its own timeouts
  if (cfg.led >= 0) { pinMode(cfg.led, OUTPUT); digitalWrite(cfg.led, LOW); }

  uint32_t const id = gdfuTargetId();
  GdfuRadioPins pins = { cfg.cs, cfg.reset, cfg.busy, cfg.dio1, cfg.rxen, cfg.reset_delay_ms,
                         cfg.sck, cfg.miso, cfg.mosi };
  static GdfuRadio radio(SPI, pins);
  GdfuImageStream* stream = new GdfuImageStream();
  if (!stream) esp_restart();
  static EspTargetIO io(radio, stream, disp, cfg.led, id, cfg.profile);
  Serial.printf("GDFU target: id 0x%08lx, profile %u, board %u, slot %lu bytes\n", (unsigned long)id,
                cfg.profile, cfg.board_id, (unsigned long)io.imageCapacity());

  if (!radio.begin(cfg.profile, 10)) {
    setLast(LAST_RADIO, 0, NULL, 0);
    Serial.println("GDFU target: radio init failed, back to the mesh");
    io.onState("RADIO ERR");
    delay(3000);
    esp_restart();
  }

  GdfuTargetConfig tc = { id, cfg.profile, cfg.board_id, 10, GDFU_TARGET_IDLE_MS };
  static GdfuTarget target(io, tc);
  target.begin();

  GdfuTarget::Result r;
  while ((r = target.step()) == GdfuTarget::RUNNING) {}
  if (r == GdfuTarget::LEFT_IDLE && !(s_last.magic == GDFU_LAST_MAGIC && s_last.code > LAST_IDLE)) {
    setLast(LAST_IDLE, 0, NULL, 0);   // keep a failure from this session visible instead
  }

  Serial.println(r == GdfuTarget::DONE_ACTIVATED ? "GDFU target: new firmware, rebooting"
                                                 : "GDFU target: no proxy, back to the mesh");
  radio.standby();
  delay(100);
  esp_restart();
  for (;;) {}
}

#endif

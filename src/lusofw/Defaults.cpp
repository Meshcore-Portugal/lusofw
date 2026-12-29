#include "Defaults.h"
#include "RepeaterRole.h"

#include <MeshCore.h>
#include <string.h>

#define STR(x) #x
#define XSTR(x) STR(x)

/*
 *                        _
 *   _ __ ___ _ __  _ __ (_) ___
 *  | '__/ _ | '_ \| '_ \| |/ _ \  DUAL ACTION
 *  | | |  __| | | | | | | |  __/  MINT FLAVOUR
 *  |_|  \___|_| |_|_| |_|_|\___|  24 comprimidos para mastigar
 *
 *  Neutralizam de forma rápida e duradoura o excesso de ácido no estômago.
 *
 */

bool LusoDefaults::applyDefaults(NodePrefs &prefs, RegionMap &region_map, FILESYSTEM *fs, const char *version) {
  // Always apply the version-independent baseline first.
  prefs.advert_interval = 0;                  // direct adverts are legacy
  prefs.advert_loc_policy = ADVERT_LOC_PREFS; // use coordinates from prefs
  prefs.flood_advert_interval = 23;           // defaults to 23h on lusofw, when >0 enabled our custom advert handling
  prefs.loop_detect = LOOP_DETECT_MODERATE;   // default to moderate loop detection

  // Then layer any version-specific overrides.
  if (versionLessThan(version, "2026.7.1")) {
    prefs.airtime_factor = 1.0f; // normalize 2026.7.1 to 50%
                                 // future versions will not change it again
                                 // https://meshcore.pt/en/docs/comunicado-lusofw for more info

    prefs.direct_tx_delay_factor = 0.3f;        // was 0.2
    prefs.rx_delay_base = 0.0f;                 // turn off by default, was 10.0;
    prefs.tx_delay_factor = 0.5f;               // was 0.25f
  }

  if (versionLessThan(version, "2026.9.1-rc4")) {
    // Bootstrap the manual-radio latch for prefs that predate the field
    // (first shipped in v2026.9.1-rc4). For rc4+ the persisted latch is
    // authoritative: AutoRegions has since written derived af/tx into those
    // prefs, and re-inferring would latch them as user-set.
    prefs.radio_manual = (prefs.airtime_factor != 1.0f || prefs.tx_power_dbm != LORA_TX_POWER) ? 1 : 0;
  }

  if (versionLessThan(version, "2026.9.1")) {
#if defined(USE_SX1262) || defined(USE_SX1268)
    // config struct changes made this be disabled on edge cases
    // new config struct from 2026.9.1
    prefs.rx_boosted_gain = 1;
#endif

    if (prefs.cad_enabled == 1) {
      // disable hardware CAD listen-before-talk
      prefs.cad_enabled = 0;
    }

    if (prefs.interference_threshold == 0) {
      // If interference_threshold was not explicitly set, default it to 255
      prefs.interference_threshold = 255;
    }

#if defined(LUSOFW_AUTO_REGIONS)
    // Retire the legacy "#portugal" region. applyDefaults owns the region map
    // persistence: it loads the map here and saves only when something was
    // actually removed. A blocked retirement reports false so the caller does
    // not stamp the version and the migration retries on the next boot
    // instead of being silently consumed. A missing map file is success —
    // a fresh install has no legacy region to retire.
    if (fs && fs->exists("/regions2")) {
      if (!region_map.load(fs)) return false; // unreadable map: retry next boot
      if (auto legacy = region_map.findByName("#portugal")) {
        if (region_map.removeRegion(*legacy)) {
          region_map.save(fs);
        } else {
          return false; // children still reference it: retry next boot
        }
      }
    }
#endif
  }

  // The old FAQ advice was agc.reset.interval 4. SX1262 has the AGC lockup fix, so the periodic
  // reset only costs airtime and noise floor history. Other radios keep their value.
  // WRAPPER_CLASS and not USE_SX1262: several SX1262 variants don't define the latter.
  if (versionLessThan(version, "2026.11.1-rc5") && strcmp(XSTR(WRAPPER_CLASS), "CustomSX1262Wrapper") == 0) {
    prefs.agc_reset_interval = 0;
  }

  return true;
}

void LusoDefaults::applyBootDefaults(NodePrefs &prefs) {
  prefs.path_hash_mode = 1; // 2 bytes

  // The stored tier sets the delay factors, so the reported tier always
  // matches the running delays. No valid stored tier: use tier 3.
  if (!RepeaterRole::apply(prefs, prefs.role)) {
    RepeaterRole::apply(prefs, 3);
  }
}

// Platform-consistent file opens, mirroring the vendored openWrite() pattern in
// helpers/RegionMap.cpp (every other copy is a file-local static in read-only
// core files, so this module keeps its own one-per-file pair).
static File openWrite(FILESYSTEM* fs, const char* path) {
#if defined(NRF52_PLATFORM) || defined(STM32_PLATFORM)
  fs->remove(path); // simpler than truncating
  return fs->open(path, FILE_O_WRITE);
#elif defined(RP2040_PLATFORM)
  return fs->open(path, "w");
#else
  return fs->open(path, "w", true);
#endif
}

static File openRead(FILESYSTEM* fs, const char* path) {
#if defined(RP2040_PLATFORM)
  return fs->open(path, "r");
#elif defined(NRF52_PLATFORM) || defined(STM32_PLATFORM)
  return fs->open(path, FILE_O_READ);
#else
  return fs->open(path); // ESP32 FS defaults to read mode (no FILE_O_READ there)
#endif
}

void LusoDefaults::readVersion(FILESYSTEM *fs, char *buf, size_t bufLen) {
  if (!buf || bufLen == 0) {
    return;
  }

  buf[0] = 0;
  if (!fs) {
    return;
  }

  File f = openRead(fs, "/lusofw");

  if (!f) {
    return;
  }

  size_t n = f.readBytes(buf, bufLen - 1);
  buf[n] = 0;
  f.close();

  while (n > 0 && (buf[n - 1] == '\r' || buf[n - 1] == '\n' || buf[n - 1] == ' ' || buf[n - 1] == '\t')) {
    buf[--n] = 0;
  }

  MESH_DEBUG_PRINTLN("LusoDefaults: read stored version '%s'", buf);
}

void LusoDefaults::writeVersion(FILESYSTEM *fs, const char *version) {
  if (!fs || !version) {
    return;
  }

  File f = openWrite(fs, "/lusofw");

  if (f) {
    f.print(version);
    f.close();
    MESH_DEBUG_PRINTLN("LusoDefaults: wrote version '%s'", version);
  }
}

// Accumulates a decimal digit into n, saturating just under INT_MAX: an
// overlong digit run parses to a bounded value that still compares
// consistently, and a pre-release counter never reaches the final-release
// sort key.
static int accumulateDigit(int n, char c) {
  const int satMax = 0x7FFFFFFF - 1;
  return (n > (satMax - (c - '0')) / 10) ? satMax : n * 10 + (c - '0');
}

// Sort key of an optional pre-release suffix: a final release (no suffix)
// sorts after every pre-release, "-rc2" sorts by its counter, and unknown
// suffix text counts as 0 (sorts before "-rc1"). So v1.3.0-rc1 < v1.3.0-rc2
// < v1.4.0 and v1.5.0-rc2 < v1.5.0.
static int prereleaseSortKey(const char* s) {
  if (*s != '-') return 0x7FFFFFFF; // final release: after every -rcN
  s++;
  while (*s != 0 && (*s < '0' || *s > '9')) s++; // skip the tag text ("rc")
  int n = 0;
  while (*s >= '0' && *s <= '9') {
    n = accumulateDigit(n, *s);
    s++;
  }
  return n;
}

bool LusoDefaults::versionLessThan(const char *version, const char *threshold) {
  if (!version || !*version) {
    return true;
  }
  if (version[0] == 'v' || version[0] == 'V') {
    version++;
  }
  if (threshold[0] == 'v' || threshold[0] == 'V') {
    threshold++;
  }

  for (int i = 0; i < 3; i++) {
    int v = 0;
    while (*version >= '0' && *version <= '9') {
      v = accumulateDigit(v, *version);
      version++;
    }
    int t = 0;
    while (*threshold >= '0' && *threshold <= '9') {
      t = accumulateDigit(t, *threshold);
      threshold++;
    }
    if (v != t) {
      return v < t;
    }
    if (*version == '.') {
      version++;
    }
    if (*threshold == '.') {
      threshold++;
    }
  }

  // Equal numeric components: pre-release suffixes break the tie
  return prereleaseSortKey(version) < prereleaseSortKey(threshold);
}

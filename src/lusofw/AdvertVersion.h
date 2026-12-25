#pragma once

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

// lusofw version marker, sent in the advert "feature 2" field (LUSOFW_ADVERT_VERSION).
// Low byte (first on air): 'L', plus bit 0x20 when the release workflow built the binary.
// High byte: year mod 4 (2 bits), month (4 bits), patch 1..4 minus 1 (2 bits, 4 means "4 or later").
// ponytail: the year repeats after 2029; use feature 1 as well if that ever matters.
// Returns 0 (no marker) when the version is not a lusofw YYYY.M.P.
inline uint16_t lusofwAdvertTag(const char* version, bool official) {
  char* end;
  const long y = strtol(version + (*version == 'v'), &end, 10);
  if (*end != '.' || y < 2026) return 0;
  const long m = strtol(end + 1, &end, 10);
  if (*end != '.' || m < 1 || m > 12) return 0;
  const long p = strtol(end + 1, &end, 10);
  if (p < 1) return 0;
  const uint8_t id = official ? 'L' | 0x20 : 'L';
  return id | (uint16_t)((y & 3) << 6 | m << 2 | (p < 4 ? p - 1 : 3)) << 8;
}

// For names that leave no room for the marker: turns the 2nd scheduled flood advert after boot,
// and every 7th after it, into one with the marker instead of the name. Location is kept.
// Companions ignore adverts without a name, so contacts keep the full name.
// Returns the new length of app_data (MAX_ADVERT_DATA_SIZE buffer).
inline uint8_t lusofwVersionAdvert(uint8_t* app_data, uint8_t len, uint16_t tag, uint32_t advert_no) {
  const uint8_t LATLON = 0x10, FEAT1 = 0x20, FEAT2 = 0x40, NAME = 0x80;  // see AdvertDataHelpers.h
  if (!tag || (app_data[0] & FEAT2) || advert_no % 7 != 1) return len;
  const uint8_t i = 1 + (app_data[0] & LATLON ? 8 : 0) + (app_data[0] & FEAT1 ? 2 : 0);
  app_data[0] = (app_data[0] & ~NAME) | FEAT2;
  memcpy(&app_data[i], &tag, 2);
  return i + 2;
}

#ifdef LUSOFW_ADVERT_VERSION
#ifdef LUSOFW_OFFICIAL_BUILD
#define LUSOFW_ADVERT_TAG lusofwAdvertTag(FIRMWARE_VERSION, true)
#else
#define LUSOFW_ADVERT_TAG lusofwAdvertTag(FIRMWARE_VERSION, false)
#endif
#else
#define LUSOFW_ADVERT_TAG 0
#endif

#pragma once

#include <stddef.h>
#include <stdint.h>

#define TXT_TYPE_PLAIN          0      // a plain text message
#define TXT_TYPE_CLI_DATA       1      // a CLI command -or- reply
#define TXT_TYPE_SIGNED_PLAIN   2      // plain text, signed by sender
#define TXT_TYPE_CLI_COMMAND    3      // a CLI command (explictly)

#define DATA_TYPE_RESERVED      0x0000 // reserved for future use
#define DATA_TYPE_DEV           0xFFFF // developer namespace for experimenting with group/channel datagrams and building apps

class StrHelper {
public:
  static void strncpy(char* dest, const char* src, size_t buf_sz);
  static void strzcpy(char* dest, const char* src, size_t buf_sz);   // pads with trailing nulls
  static const char* ftoa(float f);
  static const char* ftoa3(float f); //Converts float to string with 3 decimal places
  static bool isBlank(const char* str);
  static uint32_t fromHex(const char* src);

  // Strict decimal parser for CLI arguments: true only if the whole text is one number from
  // min to max (blanks around it are ignored). Otherwise `out` is left untouched.
  static bool parseUInt(const char* s, uint32_t min, uint32_t max, uint32_t& out) {
    while (*s == ' ') s++;
    if (*s < '0' || *s > '9') return false;
    uint64_t n = 0;
    for (; *s >= '0' && *s <= '9'; s++) {
      n = n * 10 + (*s - '0');
      if (n > max) return false;
    }
    while (*s == ' ') s++;
    if (*s || n < min) return false;
    out = (uint32_t)n;
    return true;
  }
};

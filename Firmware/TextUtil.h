#pragma once
#include <ctype.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
//A text utility I did not make
inline void toAscii(const char* in, char* out, size_t cap) {
  size_t o = 0;
  const uint8_t* p = (const uint8_t*)in;
  while (*p && o + 1 < cap) {
    uint32_t cp = *p++;
    int extra = 0;
    if ((cp & 0xE0) == 0xC0)      { cp &= 0x1F; extra = 1; }
    else if ((cp & 0xF0) == 0xE0) { cp &= 0x0F; extra = 2; }
    else if ((cp & 0xF8) == 0xF0) { cp &= 0x07; extra = 3; }
    while (extra-- > 0 && (*p & 0xC0) == 0x80) cp = (cp << 6) | (*p++ & 0x3F);

    char one[2] = {0, 0};
    const char* rep = one;
    if (cp == '\n' || (cp >= 32 && cp < 127)) one[0] = (char)cp;
    else if (cp == '\t' || cp == 0xA0)     rep = " ";
    else if (cp == '\r')                   rep = "";
    else if (cp == 0x2018 || cp == 0x2019) rep = "'";
    else if (cp == 0x201C || cp == 0x201D) rep = "\"";
    else if (cp == 0x2013 || cp == 0x2212) rep = "-";
    else if (cp == 0x2014)                 rep = "--";
    else if (cp == 0x2026)                 rep = "...";
    else if (cp == 0x2022)                 rep = "*";
    else if (cp == 0x00D7)                 rep = "x";
    else if (cp == 0x00BD)                 rep = "1/2";
    else                                   rep = "?";
    while (*rep && o + 1 < cap) out[o++] = *rep++;
  }
  out[o] = '\0';
}

inline void matchKey(const char* in, char* out, size_t cap) {
  size_t o = 0;
  bool gap = false;
  for (; *in && o + 2 < cap; ++in) {
    unsigned char c = (unsigned char)*in;
    if (isalnum(c)) {
      if (gap && o) out[o++] = ' ';
      out[o++] = (char)tolower(c);
      gap = false;
    } else if (c != '\'') {
      gap = true;
    }
  }
  out[o] = '\0';
}

inline bool parseUint(const char* s, long& v) {
  while (*s == ' ') ++s;
  if (!isdigit((unsigned char)*s)) return false;
  v = 0;
  while (isdigit((unsigned char)*s)) {
    v = v * 10 + (*s++ - '0');
    if (v > 1000000) return false;
  }
  while (*s == ' ') ++s;
  return *s == '\0';
}

template <typename WidthFn>
const char* wrapLine(const char* s, int maxW, WidthFn width, size_t& len) {
  int w = 0;
  size_t i = 0, lastSpace = 0;
  while (s[i] && s[i] != '\n') {
    w += width(s[i]);
    if (w > maxW && i > 0) {
      if (s[i] == ' ') lastSpace = i;
      if (lastSpace) {
        len = lastSpace;
        const char* n = s + lastSpace;
        while (*n == ' ') ++n;
        return n;
      }
      len = i;
      return s + i;
    }
    if (s[i] == ' ') lastSpace = i;
    ++i;
  }
  len = i;
  return s + i + (s[i] == '\n' ? 1 : 0);
}

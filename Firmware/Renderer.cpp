#include "Renderer.h"
#include <SPI.h>
#include <GxEPD2_BW.h>
#include <Fonts/FreeSans9pt7b.h>
#include <Fonts/FreeSans12pt7b.h>
#include <Fonts/FreeSansBold24pt7b.h>
#include "TextUtil.h"

namespace {
//Setup E-ink pins
GxEPD2_BW<GxEPD2_750_T7, GxEPD2_750_T7::HEIGHT> display(
    GxEPD2_750_T7(PIN_EPD_CS, PIN_EPD_DC, PIN_EPD_RST, PIN_EPD_BUSY));

constexpr int M = 20, W = 800 - 2 * M, BOTTOM = 445, FOOT = 470;

int charW(const GFXfont* f, char c) {
  uint8_t u = (uint8_t)c;
  if (u < f->first || u > f->last) return 0;
  return f->glyph[u - f->first].xAdvance;
}

void line(int x, int y, const char* s, size_t n) {
  display.setCursor(x, y);
  display.write((const uint8_t*)s, n);
}

//Text Wrapper
int block(const GFXfont* f, const char* text, int y, bool draw) {
  if (draw) display.setFont(f);  // measuring must not touch the display
  auto width = [f](char c) { return charW(f, c); };
  while (*text) {
    size_t n;
    const char* next = wrapLine(text, W, width, n);
    if (draw) line(M, y, text, n);
    y += f->yAdvance;
    text = next;
  }
  return y;
}

//factor in the header
int header(const Spell& s, bool draw) {
  int y = block(&FreeSansBold24pt7b, s.name, 45, draw);
  char buf[80];
  if (s.level == 0) snprintf(buf, sizeof(buf), "%s cantrip", s.school);
  else snprintf(buf, sizeof(buf), "Level %u %s", s.level, s.school);
  y = block(&FreeSans12pt7b, buf, y - 12, draw);
//Position the stats
  const char* labels[] = {"Casting Time", "Range", "Components", "Duration"};
  const char* values[] = {s.castTime, s.range, s.components, s.duration};
  for (int i = 0; i < 4; ++i) {
    char row[320];
    snprintf(row, sizeof(row), "%s: %s", labels[i], values[i]);
    y = block(&FreeSans9pt7b, row, y, draw);
  }
  if (draw) display.drawFastHLine(M, y - 10, W, GxEPD_BLACK);
  return y + 18;
}

//Returns pages, draws wanted page.
int body(const char* text, const GFXfont* f, int top, int want, bool draw) {
  if (draw) display.setFont(f);
  auto width = [f](char c) { return charW(f, c); };
  int page = 0, y = top;
  while (*text) {
    if (y > BOTTOM && y != top) { ++page; y = top; }
    if (y == top && *text == '\n') { ++text; continue; }
    size_t n;
    const char* next = wrapLine(text, W, width, n);
    if (draw && page == want) line(M, y, text, n);
    y += f->yAdvance;
    text = next;
  }
  return page + 1;
}

//12 pt, or 9 pt if that would make it fit on one page
const GFXfont* bodyFont(const char* text, int top) {
  if (body(text, &FreeSans12pt7b, top, 0, false) > 1 &&
      body(text, &FreeSans9pt7b, top, 0, false) == 1)
    return &FreeSans9pt7b;
  return &FreeSans12pt7b;
}
//Render the page and sleep
template <typename Fn>
void refresh(Fn paint) {
  display.setFullWindow();
  display.firstPage();
  do {
    display.fillScreen(GxEPD_WHITE);
    paint();
  } while (display.nextPage());
  display.hibernate();
}
}
//Set render settings
namespace Renderer {
void begin() {
  display.epd2.selectSPI(SPI, SPISettings(EPD_HZ, MSBFIRST, SPI_MODE0));
  display.init(115200, true, 2, false);
  display.setRotation(0);
  display.setTextColor(GxEPD_BLACK);
  display.setTextWrap(false);
}

int pageCount(const Spell& s) {
  const int top = header(s, false);
  return body(s.body, bodyFont(s.body, top), top, 0, false);
}
//Display spell page
void drawSpell(const Spell& s, const char* verb, int page) {
  const int total = pageCount(s);
  refresh([&]() {
    int top = header(s, true);
    body(s.body, bodyFont(s.body, top), top, page, true);
    char foot[48];
    snprintf(foot, sizeof(foot), "%s  |  page %d/%d", verb, page + 1, total);
    display.setFont(&FreeSans9pt7b);
    line(M, FOOT, foot, strlen(foot));
  });
}
//Display a message
void drawMessage(const char* title, const char* text) {
  refresh([&]() {
    block(&FreeSansBold24pt7b, title, 90, true);
    block(&FreeSans12pt7b, text, 170, true);
  });
}
}

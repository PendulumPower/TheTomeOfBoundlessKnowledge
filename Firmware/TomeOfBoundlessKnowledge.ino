// The Tome of Boundless Knowledge - XIAO ESP32-S3
//Library Setup
#include <SD.h>
#include <SPI.h>
#include <esp_heap_caps.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/semphr.h>
#include <freertos/task.h>
//include other files
#include "config.h"
#include "Renderer.h"
#include "SpellDb.h"
#include "TextUtil.h"
//Screen Displayconfig
struct View {
  int16_t cmd;
  int16_t page;
};

static SpellDb db;
static Filter filter;
static SemaphoreHandle_t spiLock;
static QueueHandle_t viewQueue; //Select by most recent
static View view = {-1, 0};

struct SpiLock {
  SpiLock() { xSemaphoreTake(spiLock, portMAX_DELAY); }
  ~SpiLock() { xSemaphoreGive(spiLock); }
};
//led trigger
static void led(bool on) {
  if (PIN_LED >= 0) digitalWrite(PIN_LED, on);
}

//What to display
static void displayTask(void*) {
  View v;
  for (;;) {
    xQueueReceive(viewQueue, &v, portMAX_DELAY);
    const Command& c = db.command(v.cmd);
    const Spell* s = db.spell(c.spell);
    if (!s) continue;
    led(true);
    {
      SpiLock lock;
      Renderer::drawSpell(*s, c.verb, v.page);
    }
    led(false);
  }
}

static void show(int cmd, int page) {
  view = {(int16_t)cmd, (int16_t)page};
  xQueueOverwrite(viewQueue, &view);
  Serial.printf("-> %s %s (page %d)\n", db.command(cmd).verb,
                db.spell(db.command(cmd).spell)->name, page + 1);
}

//Cycles through filtered list of possible commands
static void turn(int dir) {
  if (view.cmd >= 0 && db.matches(view.cmd, filter)) {
    int pages = Renderer::pageCount(*db.spell(db.command(view.cmd).spell));
    int p = view.page + dir;
    if (p >= 0 && p < pages) { show(view.cmd, p); return; }
  }
  int next = db.step(view.cmd, dir, filter);
  if (next < 0) { Serial.println("Nothing matches the filter"); return; }
  int pages = Renderer::pageCount(*db.spell(db.command(next).spell));
  show(next, dir < 0 ? pages - 1 : 0);
}

//Command recognition
static void submitPhrase(const char* phrase) {
  int i = db.findCommand(phrase);
  if (i < 0) Serial.printf("Unknown command: %s\n", phrase);
  else show(i, 0);  //Direct commands don't filter
}
//A whole lot of filters below
static void handleLine(char* s) {
  long n;
  if (!strcmp(s, "next")) turn(1);
  else if (!strcmp(s, "prev")) turn(-1);
  else if (!strcmp(s, "list")) {
    for (size_t i = 0; i < db.commandCount(); ++i) {
      if (!db.matches(i, filter)) continue;
      const Command& c = db.command(i);
      Serial.printf("#%u  %s %s (lvl %u)\n", c.spell + 1, c.verb,
                    db.spell(c.spell)->name, db.spell(c.spell)->level);
    }
  } else if (!strcmp(s, "filter off")) {
    filter = Filter{};
    Serial.println("Filter cleared");
  } else if (!strncmp(s, "filter level ", 13) && parseUint(s + 13, n) && n <= 9) {
    filter.level = n;
    Serial.printf("Level = %ld\n", n);
  } else if (!strncmp(s, "filter school ", 14)) {
    strlcpy(filter.school, s + 14, sizeof(filter.school));
    Serial.printf("School = %s\n", filter.school);
  } else if (s[0] == '#' && parseUint(s + 1, n)) {  // spell ID
    for (size_t i = 0; i < db.commandCount(); ++i)
      if (db.command(i).spell + 1 == n) { show(i, 0); return; }
    Serial.println("No command has that ID");
  } else if (!strcmp(s, "mem")) {
    Serial.printf("heap %u, PSRAM %u free\n", (unsigned)ESP.getFreeHeap(),
                  (unsigned)ESP.getFreePsram());
  } else {
    submitPhrase(s);
  }
}
//Check for overflow
static void pollSerial() {
  static char buf[96];
  static size_t n = 0;
  static bool overflow = false;
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\r' || c == '\n') {
      buf[n] = '\0';
      if (n && !overflow) handleLine(buf);
      else if (overflow) Serial.println("Line too long");
      n = 0;
      overflow = false;
    } else if (n < sizeof(buf) - 1) {
      buf[n++] = c;
    } else {
      overflow = true;
    }
  }
}
//Setup buttons config
struct Button {
  int pin;
  bool stable, last;
  uint32_t changed;
  bool pressed() {
    bool now = digitalRead(pin);
    if (now != last) { last = now; changed = millis(); }
    if (millis() - changed > 30 && now != stable) {
      stable = now;
      return !stable;
    }
    return false;
  }
};
//Actually make the buttons work from prev setup
static Button btnNext{PIN_BTN_NEXT, true, true, 0};
static Button btnPrev{PIN_BTN_PREV, true, true, 0};
//Errior Screen
static void fatal(const char* msg, bool screen) {
  if (screen) {
    SpiLock lock;
    Renderer::drawMessage("The Tome is sealed", msg);
  }
  for (;;) {
    Serial.println(msg);
    led(true);  delay(150);
    led(false); delay(850);
  }
}
//Setup
void setup() {
  Serial.begin(115200); //Serial start
  delay(1500);
//Apply internal pullups
  if (PIN_LED >= 0) pinMode(PIN_LED, OUTPUT);
  pinMode(PIN_BTN_NEXT, INPUT_PULLUP);
  pinMode(PIN_BTN_PREV, INPUT_PULLUP);
  //Make sure they start not pressed
  pinMode(PIN_SD_CS, OUTPUT);  digitalWrite(PIN_SD_CS, HIGH);
  pinMode(PIN_EPD_CS, OUTPUT); digitalWrite(PIN_EPD_CS, HIGH);
//Prep and test spiLock and viewQueune
  spiLock = xSemaphoreCreateMutex();
  viewQueue = xQueueCreate(1, sizeof(View));
  if (!spiLock || !viewQueue) fatal("RTOS allocation failed", false);
//Startup Spi/Display
  SPI.begin(PIN_SCK, PIN_MISO, PIN_MOSI, -1);
  {
    SpiLock lock;
    Renderer::begin();
  }
  //PSRAM test
  if (!psramFound()) fatal("No PSRAM. Set Tools > PSRAM > OPI PSRAM.", true);
  if (!db.begin()) fatal("PSRAM allocation failed.", true);
//Check loading MicroSD and csv data files
  const char* error = nullptr;
  {
    SpiLock lock;
    if (!SD.begin(PIN_SD_CS, SPI, SD_HZ)) {
      error = "MicroSD mount failed. Check card (FAT32) and CS pin.";
    } else if (!db.loadSpells(SD, "/spells.csv")) {
      error = "Could not load /spells.csv";
    } else {
      bool cast = db.loadCommands(SD, "/cast.csv", "cast");
      bool invoke = db.loadCommands(SD, "/invoke.csv", "invoke");
      if (!cast && !invoke) error = "No commands in cast.csv or invoke.csv";
    }
  }
  if (error) fatal(error, true);

  {
    SpiLock lock;
    Renderer::drawMessage("The Tome of Boundless Knowledge",//Successful startup message
                          "Speak, and it shall be revealed.");
  }
  if (xTaskCreatePinnedToCore(displayTask, "epd", 8192, nullptr, 1, nullptr, 0) != pdPASS)
    fatal("Display task failed", false);
  Serial.println("Ready: cast <name>, invoke <name>, #id, next, prev, list, "
                 "filter level N, filter school X, filter off, mem");
}
//check for commands and button presses
void loop() {
  pollSerial();
  if (btnNext.pressed()) turn(1);
  if (btnPrev.pressed()) turn(-1);
  delay(5);
}

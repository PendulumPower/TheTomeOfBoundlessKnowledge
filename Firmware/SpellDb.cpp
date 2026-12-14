#include "SpellDb.h"
#include <esp_heap_caps.h>
#include <strings.h>
#include "CsvReader.h"
#include "TextUtil.h"

namespace {
constexpr size_t SCRATCH = MAX_ROW_BYTES * 2;
//Reader
struct FileSource {
  File& f;
  uint8_t b[512];
  int n = 0, i = 0;
  explicit FileSource(File& file) : f(file) {}
  int read() {
    if (i >= n) {
      n = f.read(b, sizeof(b));
      i = 0;
      if (n <= 0) { n = 0; return -1; }
    }
    return b[i++];
  }
};

void* psAlloc(size_t n) { return heap_caps_malloc(n, MALLOC_CAP_SPIRAM); }

//Format and copy to PSRAM
const char* keep(const char* s, char* tmp) {
  toAscii(s, tmp, SCRATCH);
  char* a = tmp;
  while (*a == ' ' || *a == '\n') ++a;
  size_t n = strlen(a);
  while (n && (a[n - 1] == ' ' || a[n - 1] == '\n')) --n;
  char* d = (char*)psAlloc(n + 1);
  if (d) { memcpy(d, a, n); d[n] = '\0'; }
  return d;
}
//Check for blank
bool blank(const CsvRow& r) {
  for (int i = 0; i < r.count; ++i)
    if (r.field[i][0]) return false;
  return true;
}

void report(const char* path, const CsvRow& r) {
  if (r.flags & CSV_TRUNCATED)  Serial.printf("%s row %u: truncated\n", path, (unsigned)r.record);
  if (r.flags & CSV_BAD_QUOTE)  Serial.printf("%s row %u: unterminated quote\n", path, (unsigned)r.record);
  if (r.flags & CSV_EXTRA_COLS) Serial.printf("%s row %u: too many columns\n", path, (unsigned)r.record);
}
}
//The following are to allocate various cells to psram
bool SpellDb::begin() {
  spells_ = (Spell*)psAlloc(MAX_SPELLS * sizeof(Spell));
  cmds_ = (Command*)psAlloc(MAX_COMMANDS * sizeof(Command));
  row_ = (char*)psAlloc(MAX_ROW_BYTES);
  scratch_ = (char*)psAlloc(SCRATCH);
  return spells_ && cmds_ && row_ && scratch_;
}

bool SpellDb::loadSpells(fs::FS& fs, const char* path) {
  File f = fs.open(path, FILE_READ);
  if (!f) { Serial.printf("Cannot open %s\n", path); return false; }
  char* joined = (char*)psAlloc(MAX_ROW_BYTES + CsvRow::MAX_COLS * 2);
  if (!joined) return false;
//Reference the csv reader and use it
  FileSource src(f);
  CsvReader<FileSource> csv(src, row_, MAX_ROW_BYTES);
  CsvRow r;
  bool ok = true;
  size_t valid = 0;
  while (ok && csv.next(r)) {
    report(path, r);
    long level = -1;
    bool hasLevel = r.count > 1 && parseUint(r.field[1], level) && level <= 9;
    if (r.record == 1 && !hasLevel && !blank(r)) continue;
    if (nSpells_ >= MAX_SPELLS) { Serial.println("MAX_SPELLS reached"); break; }

    //Blank rows will still take a slot
    Spell& s = spells_[nSpells_++];
    s = Spell{};
    if (blank(r)) continue;
    if (!hasLevel || !r.field[0][0]) {
      Serial.printf("%s row %u: bad name/level, skipped\n", path, (unsigned)r.record);
      continue;
    }
    auto col = [&](int i) -> const char* { return i < r.count ? r.field[i] : ""; };

    // Column H and further is body text
    size_t n = 0;
    for (int i = 7; i < r.count; ++i) {
      if (!r.field[i][0]) continue;
      if (n) { joined[n++] = '\n'; joined[n++] = '\n'; }
      size_t len = strlen(r.field[i]);
      memcpy(joined + n, r.field[i], len);
      n += len;
    }
    joined[n] = '\0';
//Pull values for spells
    s.level = (uint8_t)level;
    s.name = keep(col(0), scratch_);
    s.school = keep(col(2), scratch_);
    s.castTime = keep(col(3), scratch_);
    s.range = keep(col(4), scratch_);
    s.components = keep(col(5), scratch_);
    s.duration = keep(col(6), scratch_);
    s.body = keep(joined, scratch_);
    ok = s.name && s.school && s.castTime && s.range && s.components &&
         s.duration && s.body;
    s.valid = ok;
    if (ok) ++valid;
    else Serial.println("Out of PSRAM");
  }
  heap_caps_free(joined);
  f.close();
  Serial.printf("%s: %u spells\n", path, (unsigned)valid);
  return ok && valid > 0;
}
//Filter
int SpellDb::findSpellByKey(const char* key) const {
  char k[64];
  for (size_t i = 0; i < nSpells_; ++i) {
    if (!spells_[i].valid) continue;
    matchKey(spells_[i].name, k, sizeof(k));
    if (!strcmp(k, key)) return (int)i;
  }
  return -1;
}
//Command loading
bool SpellDb::loadCommands(fs::FS& fs, const char* path, const char* verb) {
  File f = fs.open(path, FILE_READ);
  if (!f) { Serial.printf("Cannot open %s\n", path); return false; }
  FileSource src(f);
  CsvReader<FileSource> csv(src, row_, MAX_ROW_BYTES);
  CsvRow r;
  size_t added = 0;
  while (csv.next(r)) {
    report(path, r);
    if (blank(r)) continue;
    long id;
    if (r.count < 2 || !parseUint(r.field[1], id)) {
      Serial.printf("%s row %u: not 'name,id', skipped\n", path, (unsigned)r.record);
      continue;
    }
    toAscii(r.field[0], scratch_, SCRATCH);
    char want[64], have[64] = "";
    matchKey(scratch_, want, sizeof(want));
    int idx = -1;
    if (id >= 1 && spell(id - 1)) {
      matchKey(spell(id - 1)->name, have, sizeof(have));
      if (!strcmp(want, have)) idx = (int)id - 1;
    }
    if (idx < 0) {  // ID and name disagree: the name wins
      idx = findSpellByKey(want);
      if (idx < 0) {
        Serial.printf("%s row %u: '%s' not in spells\n", path, (unsigned)r.record, scratch_);
        continue;
      }
      Serial.printf("%s row %u: ID %ld is wrong, using %d\n", path,
                    (unsigned)r.record, id, idx + 1);
    }
    bool dup = false;
    for (size_t i = 0; i < nCmds_; ++i)
      if (cmds_[i].spell == idx && !strcmp(cmds_[i].verb, verb)) dup = true;
    if (dup) continue;
    if (nCmds_ >= MAX_COMMANDS) { Serial.println("MAX_COMMANDS reached"); break; }
    cmds_[nCmds_++] = Command{verb, (uint16_t)idx};
    ++added;
  }
  f.close();
  Serial.printf("%s: %u commands\n", path, (unsigned)added);
  return added > 0;
}
//Matching to commands
int SpellDb::findCommand(const char* phrase) const {
  char want[80], name[64], full[80];
  matchKey(phrase, want, sizeof(want));
  for (size_t i = 0; i < nCmds_; ++i) {
    matchKey(spells_[cmds_[i].spell].name, name, sizeof(name));
    snprintf(full, sizeof(full), "%s %s", cmds_[i].verb, name);
    if (!strcmp(want, full)) return (int)i;
  }
  return -1;
}
//Returning value when found
bool SpellDb::matches(size_t cmd, const Filter& f) const {
  const Spell& s = spells_[cmds_[cmd].spell];
  if (f.level >= 0 && s.level != f.level) return false;
  return !f.school[0] || !strcasecmp(s.school, f.school);
}
//Pull the actual spell
int SpellDb::step(int from, int dir, const Filter& f) const {
  int n = (int)nCmds_;
  if (!n) return -1;
  int i = from < 0 ? (dir > 0 ? -1 : 0) : from;
  for (int k = 0; k < n; ++k) {
    i = (i + dir + n) % n;
    if (matches(i, f)) return i;
  }
  return -1;
}

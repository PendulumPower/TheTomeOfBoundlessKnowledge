#pragma once
#include <FS.h>
#include "config.h"
//Spell base values
struct Spell {
  bool valid;
  uint8_t level; //0 for cantrips
  const char *name, *school, *castTime, *range, *components, *duration, *body;
};
//Command base values
struct Command {
  const char* verb; //Currently either cast or invoke
  uint16_t spell;
};
//Filter base values
struct Filter {
  int level = -1; //-1 is any
  char school[24] = ""; //blank is any
};

class SpellDb {
 public:
  bool begin(); //allocate the PSRAM
  bool loadSpells(fs::FS& fs, const char* path); //Load spells
  bool loadCommands(fs::FS& fs, const char* path, const char* verb); //Load commands

  const Spell* spell(size_t i) const {
    return (i < nSpells_ && spells_[i].valid) ? &spells_[i] : nullptr;
  }
  size_t commandCount() const { return nCmds_; }
  const Command& command(size_t i) const { return cmds_[i]; }

  int findCommand(const char* phrase) const; //(eg, "cast acid splash")
  bool matches(size_t cmd, const Filter& f) const;
  int step(int from, int dir, const Filter& f) const; //Give -1 if no match
//private vars
 private:
  int findSpellByKey(const char* key) const;
  Spell* spells_ = nullptr;
  Command* cmds_ = nullptr;
  char* row_ = nullptr;
  char* scratch_ = nullptr;
  size_t nSpells_ = 0, nCmds_ = 0;
};

#pragma once
#include "SpellDb.h"
//Header file for the renderer
namespace Renderer {
void begin();
int pageCount(const Spell& s);
void drawSpell(const Spell& s, const char* verb, int page);
void drawMessage(const char* title, const char* text);
}

// Options and save states in the Xbox save container.
#pragma once
#include "core/game.h"
namespace save {
enum { Slots=4, OptionBytes=16 };
enum Status { Empty, Used, Damaged };
struct Slot {
    Status status;
    bool playing;       // Otherwise the state is from the title or a menu.
    BLPlace place;
    unsigned short year;
    unsigned char month, day, hour, minute;
};
// Every function returns false on failure, with a short reason in error().
bool readOptions(unsigned char data[OptionBytes]);
bool writeOptions(const unsigned char data[OptionBytes]);
void list(Slot slots[Slots]);
// Between game ticks only. store() saves the running game. fetch() reads and
// checks a slot without touching the game, and apply() then continues from it.
bool store(unsigned slot);
bool fetch(unsigned slot);
bool apply();
const char *error();
}

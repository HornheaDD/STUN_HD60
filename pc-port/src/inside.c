#include "inside.h"
#ifdef INSIDE
const uint8_t inside_rom[] = {
#embed "stunrun.zip"
};
const uint8_t inside_pack[] = {
#embed "hdpack.bin"
};
const size_t inside_rom_n = sizeof inside_rom, inside_pack_n = sizeof inside_pack;
#else
const uint8_t inside_rom[1], inside_pack[1]; const size_t inside_rom_n = 0, inside_pack_n = 0;
#endif
#ifdef INSIDE_TOOLS
const uint8_t inside_tools[] = {
#embed "tools.bin"
}; const size_t inside_tools_n = sizeof inside_tools;
#else
const uint8_t inside_tools[1]; const size_t inside_tools_n = 0;
#endif

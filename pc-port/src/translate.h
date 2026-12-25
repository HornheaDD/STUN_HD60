// Turns the arcade's programs into C text, on the player's PC (see jit.cpp). Same output as tools/*2c.py, byte for byte (tools/test_translate.sh).
#pragma once
#include <cstdint>
#include <string>
#include <vector>
struct GameText { std::string header, table; std::vector<std::string> parts; };
GameText tr_game(const uint8_t *main_rom);          // 1 MB program ROM (68010)
std::string tr_sound(const uint8_t *snd_rom);       // 64 KB (6502)
std::string tr_gsp(const uint8_t *ram);             // 512 KB of the drawing chip's memory, as the game loaded it (TMS34010)
std::string tr_dsp(const uint32_t *pm);             // 8192 words of the 3D chip's program memory (ADSP-2100)
// All of them throw std::runtime_error when the program is not the expected one.

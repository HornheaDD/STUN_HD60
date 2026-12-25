// Files built into the program. Sizes are 0 when not there. The first two only exist in a private copy (tools/build_all.sh): they come from the ROM.
#pragma once
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
extern const uint8_t inside_rom[], inside_pack[]; extern const size_t inside_rom_n, inside_pack_n;   // stunrun.zip; the HD pictures, each as 4 bytes length + file
extern const uint8_t inside_tools[]; extern const size_t inside_tools_n;                               // the program that makes the HD pictures (public build), see hdbuild.cpp
#ifdef __cplusplus
}
#endif

// Files built into the program (tools/build_all.sh, only for a private copy: they come from the ROM). Sizes are 0 in the normal build.
#pragma once
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
extern const uint8_t inside_rom[], inside_pack[]; extern const size_t inside_rom_n, inside_pack_n;   // stunrun.zip; the HD pictures, each as 4 bytes length + file
#ifdef __cplusplus
}
#endif

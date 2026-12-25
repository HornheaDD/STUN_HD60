// The arcade's ROM files, read from the player's own stunrun.zip. Files are recognised by their checksum, so names and folders inside the zip do not matter.
#pragma once
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct { uint8_t main[0x100000], snd[0x10000], oki[0x40000]; uint16_t sim[0x30000]; } Rom;
// path: "" = the zip built into the program (inside.h), the zip, or a folder with stunrun.zip in it. 0 = ok, otherwise err says what is wrong (one or two short sentences).
int rom_load(const char *path, Rom *r, char *err, size_t errlen);
#ifdef __cplusplus
}
#endif

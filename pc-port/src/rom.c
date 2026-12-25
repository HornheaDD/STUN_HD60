#include "rom.h"
#include "inside.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>
enum { MAIN, SND, SIM, OKI };
static const struct { uint32_t crc; int where; uint32_t at; int step; } part[] = {      // step 2: every other byte
	{ 0xe0ed54d8, MAIN, 0x00000, 2 }, { 0x3008bcf8, MAIN, 0x00001, 2 }, { 0xf469f91c, MAIN, 0x20000, 2 }, { 0x096aad68, MAIN, 0x20001, 2 }, { 0xb445bae5, MAIN, 0x40000, 2 }, { 0x42736c52, MAIN, 0x40001, 2 },
	{ 0x0ce849aa, MAIN, 0x60000, 2 }, { 0x19bc7495, MAIN, 0x60001, 2 }, { 0x4f6d22c5, MAIN, 0x80000, 2 }, { 0xac6d4d4a, MAIN, 0x80001, 2 }, { 0x3f896aaf, MAIN, 0xa0000, 2 }, { 0x47f010ad, MAIN, 0xa0001, 2 },
	{ 0x121ab09a, SND, 0, 1 }, { 0x0ebf8e58, SIM, 0x00000, 2 }, { 0xfb98abaf, SIM, 0x00001, 2 }, { 0xbd5380bd, SIM, 0x20000, 2 }, { 0xbde8bd31, SIM, 0x20001, 2 }, { 0x55a30976, SIM, 0x40000, 2 }, { 0xd4a9696d, SIM, 0x40001, 2 },
	{ 0x4dc14fe8, OKI, 0x00000, 1 }, { 0xcbdabbcc, OKI, 0x10000, 1 }, { 0xb973d9d1, OKI, 0x20000, 1 }, { 0x3e419f4e, OKI, 0x30000, 1 } };
enum { PARTS = sizeof part / sizeof *part, SIZE = 0x10000, PROGRAM = 6 };              // the first six are the game program: they tell the versions of the game apart
static uint32_t le(const uint8_t *p, int n) { uint32_t v = 0; while (n--) v = v << 8 | p[n]; return v; }

// one file of the zip, unpacked (64 KB) and its checksum tested. 0 = ok
static int unpack(const uint8_t *z, size_t n, const uint8_t *e, uint8_t *out) {
	uint32_t how = le(e + 10, 2), packed = le(e + 20, 4), at = le(e + 42, 4); if ((size_t)at + 30 > n || le(z + at, 4) != 0x04034b50) return 1;
	size_t d = (size_t)at + 30 + le(z + at + 26, 2) + le(z + at + 28, 2); if (d + packed > n) return 1;
	if (how == 0) { if (packed != SIZE) return 1; memcpy(out, z + d, SIZE); }
	else if (how == 8) { z_stream s; memset(&s, 0, sizeof s); if (inflateInit2(&s, -15) != Z_OK) return 1; s.next_in = (uint8_t *)z + d; s.avail_in = packed; s.next_out = out; s.avail_out = SIZE; int k = inflate(&s, Z_FINISH); inflateEnd(&s); if (k != Z_STREAM_END || s.total_out != SIZE) return 1; }
	else return 1;
	return crc32(0, out, SIZE) != le(e + 16, 4); }
static uint8_t *read_file(const char *path, size_t *n) {
	FILE *f = fopen(path, "rb"); if (!f) return NULL; uint8_t *z = NULL; long k = fseek(f, 0, SEEK_END) ? -1 : ftell(f);
	if (k > 0 && k <= 256 << 20 && !fseek(f, 0, SEEK_SET) && (z = malloc(k)) && fread(z, 1, k, f) != (size_t)k) { free(z); z = NULL; } fclose(f); *n = z ? k : 0; return z; }
int rom_load(const char *path, Rom *r, char *err, size_t errlen) {
	static uint8_t buf[SIZE]; char p[1300]; size_t n; uint8_t *z = NULL; int got[PARTS] = { 0 }, bad = 0;
	snprintf(p, sizeof p, "%s/stunrun.zip", path); z = NULL; if (!path[0] && inside_rom_n && (z = malloc(n = inside_rom_n))) memcpy(z, inside_rom, n); if (!z) z = read_file(p, &n); if (!z) z = read_file(path, &n);
	if (!z) { snprintf(err, errlen, "stunrun.zip was not found."); return 1; }
	size_t e = 0; for (size_t i = n >= 22 ? n - 21 : 0, low = n > 22 + 65535 ? n - 22 - 65535 : 0; i-- > low; ) if (le(z + i, 4) == 0x06054b50) { e = i; break; }     // the list of contents hangs at the end
	if (n < 22 || le(z + e, 4) != 0x06054b50) { free(z); snprintf(err, errlen, "This file is not a zip."); return 1; }
	int files = le(z + e + 10, 2); size_t c = le(z + e + 16, 4); memset(r, 0, sizeof *r); memset(r->main + 0xc0000, 0xff, 0x40000);
	for (int i = 0; i < files && c + 46 <= n && le(z + c, 4) == 0x02014b50; i++, c += 46 + (size_t)le(z + c + 28, 2) + le(z + c + 30, 2) + le(z + c + 32, 2))
		for (int k = 0; k < PARTS; k++) if (!got[k] && le(z + c + 24, 4) == SIZE && le(z + c + 16, 4) == part[k].crc) {
			if (unpack(z, n, z + c, buf)) { bad++; continue; } got[k] = 1;
			for (int b = 0; b < SIZE; b++) { uint32_t a = part[k].at + (uint32_t)b * part[k].step; if (part[k].where == MAIN) r->main[a] = buf[b]; else if (part[k].where == SND) r->snd[a] = buf[b]; else if (part[k].where == OKI) r->oki[a] = buf[b]; else r->sim[a >> 1] |= buf[b] << (a & 1 ? 0 : 8); } }
	free(z); int miss = 0, prog = 0; for (int k = 0; k < PARTS; k++) if (!got[k]) { miss++; prog += k < PROGRAM; }
	if (!miss) return 0;
	if (bad) snprintf(err, errlen, "This zip is damaged."); else if (miss == PARTS) snprintf(err, errlen, "This zip does not hold S.T.U.N. Runner."); else if (prog && miss == prog) snprintf(err, errlen, "This is another version of the game. The set \"stunrun\" (rev 6) is needed.");
	else snprintf(err, errlen, "%d of %d files are missing in this zip.", miss, PARTS);
	return 1; }

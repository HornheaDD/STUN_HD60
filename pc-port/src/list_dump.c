// Runs every job of a recording through the C engine and writes each finished polygon list (8192 words) to a file.
#include "dsp.h"
#include <stdio.h>
#include <stdlib.h>
static uint16_t sim[0x30000]; static Dsp D; static uint8_t *p;
void dsp_bad(Dsp *d, int pc) { fprintf(stderr, "bad pc %x\n", pc); exit(1); }
static uint8_t *end; static uint32_t u32(void) { if (end - p < 4) exit(0);   // recording cut short: keep what is complete
	 uint32_t v; memcpy(&v, p, 4); p += 4; return v; }
static void on_more(Dsp *d) { if (!d->dm[0x1fe3]) return; u32(); uint32_t n = u32(); p += 4 * n; u32(); memcpy(d->dm, p, 0x4000); p += 0x4000; d->dm[0x1fe3] = 0; }
int main(int c, char **v) {
	FILE *f = fopen(v[1], "rb"), *o = fopen(v[3], "wb"); uint8_t b[2];
	for (int i = 0; i < 0x30000 && fread(b, 1, 2, f) == 2; i++) sim[i] = b[0] << 8 | b[1];
	f = fopen(v[2], "rb"); fseek(f, 0, SEEK_END); long n = ftell(f); rewind(f); uint8_t *buf = malloc(n); if (fread(buf, 1, n, f) != (size_t)n) return 1;
	end = buf + n;
	for (p = buf; end - p > 0x40000 && u32() == 1;) {
		D.sim = sim; D.sim_len = 0x30000; D.on_more = on_more;
		memcpy(D.dm, p, 0x4000); p += 0x4000; memcpy(D.pm + 0x1000, p, 0x4000); p += 0x4000; D.dm[0x1fff] = 0;
		dsp_run_job(&D); fwrite(D.out, 2, 0x2000, o);
		u32(); uint32_t k = u32(); p += 4 * k + 4 + 0x8000;
	}
	return fclose(o);
}

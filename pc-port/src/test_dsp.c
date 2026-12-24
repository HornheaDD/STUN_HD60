// Replays recorded arcade 3D jobs through the C port and requires bit-exact results:
// every hardware-port write in order (this includes the full polygon list) and the final memory contents.
#include "dsp.h"
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
static uint8_t *buf, *p, *end; static uint16_t sim[0x30000];
static uint32_t *ev; static uint32_t nev, cap; static Dsp D; static int bad_pc, resume_fail;
void dsp_bad(Dsp *d, int pc) { bad_pc = pc ? pc : -1; }
static void on_reg(Dsp *d, int r, uint16_t v) {
	if (nev == cap) { cap = cap ? cap * 2 : 65536; ev = realloc(ev, cap * 4); }
	ev[nev++] = (uint32_t)(0x2000 + r) << 16 | v;
}
static uint32_t u32(void) { uint32_t v; memcpy(&v, p, 4); p += 4; return v; }
static const uint8_t *want; static uint32_t nwant; static long words, evbad; static int first;
static int check_events(void) {
	if (end - p < 8 || u32() != 2) return 0;
	nwant = u32(); want = p; p += 4 * (size_t)nwant; int ok = nwant == nev; first = -1;
	for (uint32_t k = 0; k < nwant && k < nev; k++) { uint32_t w; memcpy(&w, want + 4 * k, 4);
		if (w != ev[k] && (w >> 16) != 0x2006) { ok = 0; if (first < 0) first = k; } }   // 2006 = "done" strobe, value unused
	words += nwant; nev = 0; if (!ok) evbad++;
	return ok;
}
static int okev;
static void on_more(Dsp *d) {
	if (d->dm[0x1fe3] == 0) return;
	okev &= check_events();
	if (end - p < 4 || u32() != 3) { resume_fail = 1; d->dm[0x1fe3] = 0; return; }
	memcpy(d->dm, p, 0x4000); p += 0x4000; d->dm[0x1fe3] = 0;
}
int main(int argc, char **argv) {
	FILE *f = fopen(argv[1], "rb"); uint8_t b[2]; if (!f) return 2;
	for (int i = 0; i < 0x30000 && fread(b, 1, 2, f) == 2; i++) sim[i] = b[0] << 8 | b[1];
	fclose(f); long tj = 0, tb = 0, tw = 0; double secs = 0;
	for (int a = 2; a < argc; a++) {
		f = fopen(argv[a], "rb"); if (!f) return 2; fseek(f, 0, SEEK_END); long n = ftell(f); rewind(f);
		buf = malloc(n); if (fread(buf, 1, n, f) != (size_t)n) return 2; fclose(f); p = buf; end = buf + n;
		long jobs = 0, fail = 0; words = 0;
		while (end - p > 4 + 0x8000 && u32() == 1) {
			if (!jobs) memset(&D, 0, sizeof D);   // registers carry over between jobs, as on the real chip
			D.sim = sim; D.sim_len = 0x30000; D.on_reg = on_reg; D.on_more = on_more;
			memcpy(D.dm, p, 0x4000); p += 0x4000; memcpy(D.pm + 0x1000, p, 0x4000); p += 0x4000;
			D.dm[0x1fff] = 0; nev = 0; okev = 1; resume_fail = 0; bad_pc = 0;
			struct timespec t0, t1; clock_gettime(CLOCK_MONOTONIC, &t0); dsp_run_job(&D); clock_gettime(CLOCK_MONOTONIC, &t1);
			secs += (t1.tv_sec - t0.tv_sec) + (t1.tv_nsec - t0.tv_nsec) * 1e-9;
			// port writes made before the job was picked up (startup of the loop) are not in the recording
			int ok = check_events() && okev && !resume_fail && !bad_pc, dmd = -1, pmd = -1;
			if (end - p < 4 || u32() != 4) { printf("%s job %ld: out of step\n", argv[a], jobs); fail++; break; }
			uint16_t dm[0x2000]; uint32_t pm[0x1000]; memcpy(dm, p, 0x4000); p += 0x4000; memcpy(pm, p, 0x4000); p += 0x4000;
			for (int i = 0; i < 0x1ffe && dmd < 0; i++) if (dm[i] != D.dm[i]) dmd = i;
			for (int i = 0; i < 0x1000 && pmd < 0; i++) if ((pm[i] & 0xffffff) != (D.pm[0x1000 + i] & 0xffffff)) pmd = i;
			if (!ok || dmd >= 0 || pmd >= 0) { if (fail++ < 3) printf("%s job %ld: port writes %s (first diff %d), dm diff %x, pm diff %x, bad pc %x\n", argv[a], jobs, ok ? "ok" : "DIFFER", first, dmd, pmd, bad_pc); }
			jobs++;
		}
		printf("%-26s %5ld jobs  %5ld wrong  %9ld port writes compared%s\n", argv[a], jobs, fail, words, p == end ? "" : "  (tail unread)");
		tj += jobs; tb += fail; tw += words; free(buf);
	}
	printf("TOTAL %ld jobs, %ld wrong, %ld port writes; %.3f ms per job\n", tj, tb, tw, 1000 * secs / (tj ? tj : 1));
	return tb || !tj;
}

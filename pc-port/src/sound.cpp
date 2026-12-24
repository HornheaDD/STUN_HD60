#include "sound.h"
#include "snd6502.h"
#include "chips.h"
#include <vector>
static Snd S; static Chips *C; static uint8_t cmd, resp; static int timed; static double now, next_timed; static std::vector<float> buf; static int64_t frac;
int snd_cmd_full, snd_resp_full, snd_coin; unsigned long snd_lost, snd_untranslated;
static void lines() { S.irq = timed || C->irq; }
static double at() { return now - 2.0 * S.cyc; }                            // time of the access: cycles left (cyc < 0: the instruction ends after "now")
static void sync() { C->to(at() > C->t ? at() : C->t); }
extern "C" uint8_t snd_io_r(Snd *, uint16_t a) {
	if (a < 0x2002) { sync(); uint8_t v = C->ym_read(a & 1); lines(); return v; }
	if (a < 0x2800 || a >= 0x2a00) return 0xff;
	switch (a & 6) { case 0: sync(); return C->oki.status(); case 2: snd_cmd_full = 0; return cmd;
		case 4: return (snd_coin ? 1 : 0) | (snd_resp_full ? 0x20 : 0) | (snd_cmd_full ? 0 : 0x40);
		default: timed = 0; lines(); return 0; } }
extern "C" void snd_io_w(Snd *s, uint16_t a, uint8_t v) {
	if (a < 0x2002) { sync(); C->ym_write(a & 1, v); lines(); return; }
	if (a < 0x2800) return;
	if (a < 0x2a00) { if ((a & 6) == 6) { timed = 0; lines(); } return; } if (a >= 0x2c00) return;
	sync(); switch (a & 6) { case 0: C->oki.write(v); return; case 2: resp = v; snd_resp_full = 1; return; case 4: s->bank = v >> 6; C->wrio(v); lines(); return; default: C->mix(v); } }
extern "C" void snd_ram_w(Snd *s, uint16_t a, uint8_t v) { s->ram[a] = v; }
void snd_init(const uint8_t *prog, const uint8_t *samples) { S.rom = prog; C = new Chips; C->oki.rom = samples; C->on_out = [](float v) { if (buf.size() < SND_RATE) buf.push_back(v); }; next_timed = 14336; snd_board_reset(); }
void snd_board_reset(void) { C->to(now > C->t ? now : C->t); C->reset(); cmd = resp = 0; snd_cmd_full = snd_resp_full = 0; snd_reset_cpu(&S); lines(); }
void snd_command(uint8_t v) { if (snd_cmd_full) snd_lost++; else S.nmi = 1; cmd = v; snd_cmd_full = 1; }
uint8_t snd_response(void) { snd_resp_full = 0; return resp; }
void snd_advance(int32_t units) {                                           // in steps of about 7 CPU cycles
	frac += (int64_t)units * SND_CLOCK; int64_t k = frac / 240000000; frac -= k * 240000000; now += 2 * k; S.cyc += k;
	if (now >= next_timed) { next_timed += 14336; timed = 1; }
	if (S.cyc <= 0) return;
	C->to(now - 2.0 * S.cyc > C->t ? now - 2.0 * S.cyc : C->t); lines(); snd_run(&S); snd_untranslated = S.interpreted; }
int snd_samples(float *out, int max) { C->to(now > C->t ? now : C->t); lines(); int n = (int)buf.size() < max ? buf.size() : max; memcpy(out, buf.data(), n * sizeof(float)); buf.erase(buf.begin(), buf.begin() + n); return n; }

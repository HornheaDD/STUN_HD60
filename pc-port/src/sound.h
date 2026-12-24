// The sound board (Atari JSA II): sound program (6502), YM2151 music/effects chip, OKI6295 speech/sample chip, mixer.
#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
enum { SND_CLOCK = 3579545, SND_RATE = 48000 };
void snd_init(const uint8_t *program64k, const uint8_t *samples256k);
void snd_board_reset(void);                   // the game resets the sound board
void snd_command(uint8_t);                    // game -> sound board
uint8_t snd_response(void);                   // sound board -> game
extern int snd_cmd_full, snd_resp_full, snd_coin;   // command not read yet; answer waiting (interrupt 4 of the main CPU); coin switch
void snd_advance(int32_t units);              // let time pass (1/120,000,000 s)
int snd_samples(float *out, int max);         // take finished samples (mono, 48000 Hz)
extern unsigned long snd_lost, snd_untranslated;    // commands overwritten before the board read them
#ifdef __cplusplus
}
#endif

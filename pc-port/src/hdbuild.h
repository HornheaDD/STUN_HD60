// Makes the HD pictures (title, HUD, course map, skies) from the player's ROM with Real-ESRGAN, in the background while the game runs; once, they are kept.
#pragma once
#ifdef __cplusplus
extern "C" {
#endif
void hdbuild_start(const unsigned char *main_rom, const char *own_folder);   // makes what is still missing, into own_folder/hdpack
int hdbuild_status(int *done, int *total);                                     // 1 = busy
void hdbuild_stop(void);
#ifdef __cplusplus
}
#endif

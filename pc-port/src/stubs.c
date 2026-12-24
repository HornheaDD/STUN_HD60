// Building only, see boot_dump.c: stand-ins for the two translated graphics programs.
#include "dsp.h"
#include "gsp.h"
#ifdef STUB_GSP
extern const u32 gsp_code_n, gsp_code[]; const u32 gsp_code_n = 0, gsp_code[1] = { 0 }; void gsp_run(Gsp *g) { g->cyc = 0; }
#else
void dsp_run_job(Dsp *d) { }
#endif

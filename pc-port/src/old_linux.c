// Lets a program compiled on a new Linux run on an old one: newer names of the C library, answered here. Only for the packaged build.
#define _GNU_SOURCE
#include <dlfcn.h>
#include <link.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/random.h>
#include <wchar.h>
#define OLD(ret, name, args) extern ret old_##name args __asm__(#name);
OLD(long, strtol, (const char *, char **, int)) OLD(unsigned long, strtoul, (const char *, char **, int)) OLD(long long, strtoll, (const char *, char **, int)) OLD(unsigned long long, strtoull, (const char *, char **, int)) OLD(long, wcstol, (const wchar_t *, wchar_t **, int))
OLD(int, vsscanf, (const char *, const char *, va_list)) OLD(int, vfscanf, (FILE *, const char *, va_list))
long __isoc23_strtol(const char *s, char **e, int b) { return old_strtol(s, e, b); }
unsigned long __isoc23_strtoul(const char *s, char **e, int b) { return old_strtoul(s, e, b); }
long long __isoc23_strtoll(const char *s, char **e, int b) { return old_strtoll(s, e, b); }
unsigned long long __isoc23_strtoull(const char *s, char **e, int b) { return old_strtoull(s, e, b); }
long __isoc23_wcstol(const wchar_t *s, wchar_t **e, int b) { return old_wcstol(s, e, b); }
int __isoc23_vsscanf(const char *s, const char *f, va_list a) { return old_vsscanf(s, f, a); }
int __isoc23_sscanf(const char *s, const char *f, ...) { va_list a; va_start(a, f); int r = old_vsscanf(s, f, a); va_end(a); return r; }
int __isoc23_fscanf(FILE *s, const char *f, ...) { va_list a; va_start(a, f); int r = old_vfscanf(s, f, a); va_end(a); return r; }
uint32_t arc4random(void) { uint32_t v = 0; while (getrandom(&v, sizeof v, 0) != sizeof v) ; return v; }
// where the tables for C++ errors (exceptions) of the code at pc are: the C++ library asks this way since glibc 2.35 and has no second way
struct Find { uintptr_t pc; struct dl_find_object *r; };
static int look(struct dl_phdr_info *i, size_t n, void *v) {
	struct Find *f = v; const ElfW(Phdr) *eh = 0; uintptr_t a = 0, b = 0; for (int k = 0; k < i->dlpi_phnum; k++) { const ElfW(Phdr) *p = &i->dlpi_phdr[k]; uintptr_t at = i->dlpi_addr + p->p_vaddr; if (p->p_type == PT_LOAD && f->pc >= at && f->pc < at + p->p_memsz) a = at, b = at + p->p_memsz; if (p->p_type == PT_GNU_EH_FRAME) eh = p; }
	if (!a || !eh) return 0; memset(f->r, 0, sizeof *f->r); f->r->dlfo_map_start = (void *)a; f->r->dlfo_map_end = (void *)b; f->r->dlfo_eh_frame = (void *)(i->dlpi_addr + eh->p_vaddr); return 1; }
int _dl_find_object(void *pc, struct dl_find_object *r) { struct Find f = { (uintptr_t)pc, r }; return dl_iterate_phdr(look, &f) ? 0 : -1; }
char __libc_single_threaded = 0;                               // always count shared data the thread-safe way

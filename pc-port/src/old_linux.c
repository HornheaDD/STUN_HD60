// Lets a program compiled on a new Linux run on an old one: newer names of the C library, answered here. Only for the packaged build.
#define _GNU_SOURCE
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
int _dl_find_object(void *pc, void *result) { return -1; }     // "not found": the caller then searches the old way
char __libc_single_threaded = 0;                               // always count shared data the thread-safe way

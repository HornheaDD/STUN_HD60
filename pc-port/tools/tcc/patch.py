#!/usr/bin/env python3
"""Our change to TinyCC (LGPL-2.1): code compiled in memory is placed in a block near the program itself and then calls the program's functions directly
instead of through a jump table. usage: patch.py tinycc-source-folder"""
import sys
def sub(f, a, b):
    p = sys.argv[1] + '/' + f; s = open(p).read()
    if b in s: return
    assert s.count(a) == 1, (f, a); open(p, 'w').write(s.replace(a, b))
sub('tccrun.c', 'static int rt_mem(TCCState *s1, int size)\n{\n    void *ptr;\n    int ptr_diff = 0;\n',
 '/* S.T.U.N. Runner PC port: optional block of memory within 2 GB of the program (page aligned, readable and writable) */\nchar *tcc_near_mem; size_t tcc_near_left;\n\nstatic int rt_mem(TCCState *s1, int size)\n{\n    void *ptr;\n    int ptr_diff = 0;\n'
 '    if (tcc_near_mem) {\n        size_t n = PAGEALIGN(size) + PAGESIZE;\n        if (n > tcc_near_left)\n            return tcc_error_noabort("tccrun: near memory is full");\n        s1->run_ptr = tcc_near_mem; s1->run_size = size;\n        tcc_near_mem += n; tcc_near_left -= n;\n        return 0;\n    }\n')
sub('tccelf.c', "                    /* from tcc_add_symbol(): on 64 bit platforms these\n                       need to go through .got */\n",
 "#ifdef TCC_TARGET_X86_64\n                    { extern char *tcc_near_mem; extern size_t tcc_near_left; /* see tccrun.c: call directly when close enough */\n                      long long lo = (long long)sym->st_value - (long long)(size_t)tcc_near_mem, hi = lo - (long long)tcc_near_left;\n"
 "                      if (tcc_near_mem && (type == R_X86_64_PLT32 || type == R_X86_64_PC32) && lo < 0x7fff0000 && hi > -0x7fff0000LL) {\n                          if (pass == 0) rel->r_info = ELFW(R_INFO)(sym_index, R_X86_64_PC32);\n                          continue;\n                      } }\n#endif\n"
 "                    /* from tcc_add_symbol(): on 64 bit platforms these\n                       need to go through .got */\n")
sub('tccelf.c', "    pe_putimport(s1, 0, name, (uintptr_t)val);\n",
 "    extern char *tcc_near_mem; extern size_t tcc_near_left; long long lo = (long long)(size_t)val - (long long)(size_t)tcc_near_mem, hi = lo - (long long)tcc_near_left;\n"
 "    if (tcc_near_mem && lo < 0x7fff0000 && hi > -0x7fff0000LL) /* see tccrun.c */\n        set_global_sym(s1, name, NULL, (addr_t)(uintptr_t)val);\n    else\n    pe_putimport(s1, 0, name, (uintptr_t)val);\n")

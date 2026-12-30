/* libunwind - a platform-independent unwind library
   Copyright (C) 2026 libunwind contributors

This file is part of libunwind.

Permission is hereby granted, free of charge, to any person obtaining
a copy of this software and associated documentation files (the
"Software"), to deal in the Software without restriction, including
without limitation the rights to use, copy, modify, merge, publish,
distribute, sublicense, and/or sell copies of the Software, and to
permit persons to whom the Software is furnished to do so, subject to
the following conditions:

The above copyright notice and this permission notice shall be
included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,
EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF
MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND
NONINFRINGEMENT.  IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE
LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION
OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION
WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.  */

/* Layout of the Linux kernel's struct ucontext on ppc32, as used by
   getcontext.S and setcontext.S.  It is usable from assembly; Ginit.c
   checks it against the C library's ucontext_t where those functions
   implement unw_getcontext() and unw_resume().  */

#ifndef ppc32_context_i_h
#define ppc32_context_i_h

#define PPC32_UC_SIZE           1184    /* sizeof (struct ucontext) */
#define PPC32_UC_REGS           48      /* uc_regs, points to the mcontext */

/* Offsets from *uc_regs.  */
#define PPC32_MC_GREG(i)        (4 * (i))
#define PPC32_MC_NIP            PPC32_MC_GREG (32)
#define PPC32_MC_LINK           PPC32_MC_GREG (36)

#endif /* ppc32_context_i_h */

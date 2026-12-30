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

#include "context_i.h"

#ifdef __linux__
#include <features.h>
#endif

/* With glibc, unw_resume() uses the C library's setcontext().  */
#if defined(__linux__) && !defined(__GLIBC__)

/*  int _Uppc32_setcontext (const ucontext_t *ucp)

    Restore the machine state saved in *UCP and continue at its PC, as
    setcontext() does.  Used by unw_resume().

    The kernel does it with swapcontext(NULL, UCP).  It restores the signal
    mask and all registers except r2, the thread pointer.  Returns -1 only
    if the kernel refuses the context.

    The function is internal to the library that contains it.  */

	.text
	.globl	_Uppc32_setcontext
	.hidden	_Uppc32_setcontext
	.type	_Uppc32_setcontext, @function
	.p2align 2
_Uppc32_setcontext:
	.cfi_startproc
	mr	4, 3
	li	3, 0			/* do not save the current context */
	li	5, PPC32_UC_SIZE
	li	0, 249			/* __NR_swapcontext */
	sc
	li	3, -1
	blr
	.cfi_endproc
	.size	_Uppc32_setcontext, . - _Uppc32_setcontext

#endif /* __linux__ && !__GLIBC__ */

	/* We do not need executable stack.  */
	.section	.note.GNU-stack,"",@progbits

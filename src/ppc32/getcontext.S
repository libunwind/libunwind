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

/* glibc has a getcontext() that unw_getcontext() uses instead.  */
#if defined(__linux__) && !defined(__GLIBC__)

/*  int _Uppc32_getcontext (ucontext_t *ucp)

    Save the caller's machine state in *UCP, as getcontext() does, so that
    unwinding starts in the caller and resuming the context returns from
    this call.

    The kernel captures the state with swapcontext(UCP, NULL).  So the
    context has the same form as one from a signal frame, with the signal
    mask, the MSR and the FP, VMX and SPE state.  The non-volatile registers
    are still the caller's when the kernel saves them.  Only the stack
    pointer and the PC belong to this function, so replace them.  */

	.text
	.globl	_Uppc32_getcontext
	.type	_Uppc32_getcontext, @function
	.p2align 2
_Uppc32_getcontext:
	.cfi_startproc
	mflr	0
	stwu	1, -16(1)
	.cfi_def_cfa_offset 16
	stw	0, 20(1)
	.cfi_offset 65, 4
	stw	3, 8(1)			/* UCP */
	li	4, 0			/* no new context */
	li	5, PPC32_UC_SIZE
	li	0, 249			/* __NR_swapcontext */
	sc
	lwz	4, 8(1)
	lwz	0, 20(1)
	mtlr	0
	addi	1, 1, 16
	.cfi_def_cfa_offset 0
	.cfi_restore 65
	bso-	1f			/* the syscall failed */
	lwz	4, PPC32_UC_REGS(4)
	stw	0, PPC32_MC_NIP(4)	/* resume after this call */
	stw	0, PPC32_MC_LINK(4)
	stw	1, PPC32_MC_GREG(1)(4)
	li	3, 0
	stw	3, PPC32_MC_GREG(3)(4)	/* and return 0 there */
	blr
1:	li	3, -1
	blr
	.cfi_endproc
	.size	_Uppc32_getcontext, . - _Uppc32_getcontext

#endif /* __linux__ && !__GLIBC__ */

	/* We do not need executable stack.  */
	.section	.note.GNU-stack,"",@progbits

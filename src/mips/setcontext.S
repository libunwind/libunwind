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
NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE
LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION
OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION
WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.  */

#include "offsets.h"

	.text
	.set nomips16

#if _MIPS_SIM == _ABIO32
# if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
#  define OFFSET 4
# else
#  define OFFSET 0
# endif
# define LREG(X) lw $X, (LINUX_UC_MCONTEXT_GREGS + 8 * X + OFFSET) ($1)
# define LPC lw $25, (LINUX_UC_MCONTEXT_PC + OFFSET) ($1)
#else
# define LREG(X) ld $X, (LINUX_UC_MCONTEXT_GREGS + 8 * X) ($1)
# define LPC ld $25, (LINUX_UC_MCONTEXT_PC) ($1)
#endif

	.global _Umips_setcontext
	.hidden _Umips_setcontext
	.type	_Umips_setcontext, %function
	# Counterpart of _Umips_getcontext().  Restores the registers that a
	# function call preserves and the argument registers, which pass the
	# exception data to a landing pad.  _Umips_getcontext() does not save
	# the signal mask and the FPU registers, so leave them alone.
_Umips_setcontext:
	.set noat
	.set noreorder
	move	$1, $4
	LREG (4)
	LREG (5)
	LREG (6)
	LREG (7)
	LREG (16)
	LREG (17)
	LREG (18)
	LREG (19)
	LREG (20)
	LREG (21)
	LREG (22)
	LREG (23)
	LREG (28)
	LREG (30)
	LREG (31)
	LPC
	# Restore SP last.  The context can be below the new SP, where a signal
	# handler may overwrite it.
	LREG (29)
	jr	$25
	li	$2, 0

	.size	_Umips_setcontext, .-_Umips_setcontext

	/* We do not need executable stack.  */
	.section	.note.GNU-stack,"",%progbits

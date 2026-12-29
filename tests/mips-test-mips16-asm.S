/* libunwind - a platform-independent unwind library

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

/* MIPS16 functions for mips-test-mips16.c.  */

#if _MIPS_SIM == _ABIO32 && __mips_isa_rev >= 1 && __mips_isa_rev < 6 \
    && !defined (__mips_micromips)

	.text
	.set	noreorder
	.set	mips16

/* void mips16_return (void)  */

	.globl	mips16_return
	.type	mips16_return, @function
	.ent	mips16_return
mips16_return:
	jr	$31
	 nop
	.end	mips16_return
	.size	mips16_return, .-mips16_return

/* void mips16_call_at_end (void (*func) (void))
   Calls FUNC, which does not return.  The return address is the start of
   the next function.  */

	.globl	mips16_call_at_end
	.type	mips16_call_at_end, @function
	.ent	mips16_call_at_end
mips16_call_at_end:
	.cfi_startproc
	save	32, $31
	.cfi_def_cfa_offset 32
	.cfi_offset 31, -4
	move	$25, $4
	jalr	$4
	 nop
	.cfi_endproc
	.end	mips16_call_at_end
	.size	mips16_call_at_end, .-mips16_call_at_end

/* void mips16_call_in_middle (void (*func) (void))
   Calls FUNC, which does not return.  The CFA is different at the return
   address.  */

	.globl	mips16_call_in_middle
	.type	mips16_call_in_middle, @function
	.ent	mips16_call_in_middle
mips16_call_in_middle:
	.cfi_startproc
	save	32, $31
	.cfi_def_cfa_offset 32
	.cfi_offset 31, -4
	move	$25, $4
	jalr	$4
	 nop
	.cfi_def_cfa_offset 0
	nop
	.cfi_endproc
	.end	mips16_call_in_middle
	.size	mips16_call_in_middle, .-mips16_call_in_middle

#endif

	.section .note.GNU-stack,"",@progbits

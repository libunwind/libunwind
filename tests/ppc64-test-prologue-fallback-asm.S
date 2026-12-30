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

#if defined(_CALL_ELF) && _CALL_ELF == 2
	.abiversion 2

	.macro	FUNC_BEGIN name
	.text
	.p2align 4
	.globl	\name
	.type	\name, @function
\name:
	addis	2, 12, .TOC.-\name@ha
	addi	2, 2, .TOC.-\name@l
	.localentry \name, .-\name
	.endm

	.macro	FUNC_END name
	.size	\name, .-\name
	.endm
#else
	/* ELFv1: the symbol names a function descriptor.  */
	.macro	FUNC_BEGIN name
	.section ".opd", "aw"
	.p2align 3
	.globl	\name
	.type	\name, @function
\name:
	.quad	.L.\name, .TOC.@tocbase, 0
	.text
	.p2align 4
.L.\name:
	.endm

	.macro	FUNC_END name
	.size	\name, .-.L.\name
	.endm
#endif

/* void NAME (long r30, long r31, double f31)

   Set r30, r31 and f31 and call CALLEE().  */
	.macro	CALLER name, callee
	FUNC_BEGIN \name
	.cfi_startproc
	mflr	0
	std	0, 16(1)
	std	30, -24(1)
	std	31, -16(1)
	stfd	31, -8(1)
	stdu	1, -144(1)
	.cfi_def_cfa_offset 144
	.cfi_offset 65, 16		/* lr */
	.cfi_offset 30, -24		/* r30 */
	.cfi_offset 31, -16		/* r31 */
	.cfi_offset 63, -8		/* f31 */
	mr	30, 3
	mr	31, 4
	fmr	31, 1
	bl	\callee
	nop
	addi	1, 1, 144
	.cfi_def_cfa_offset 0
	ld	0, 16(1)
	mtlr	0
	ld	30, -24(1)
	ld	31, -16(1)
	lfd	31, -8(1)
	blr
	.cfi_endproc
	FUNC_END \name
	.endm

	CALLER	call_stored_twice, stored_twice
	CALLER	call_stored_late, stored_late

/* void stored_twice (void)

   A function without unwind info (no .cfi directives).  It saves r31 and f31
   before it creates its frame and r30 after that.  Then it stores new values
   of all three and calls check_caller().  */
	FUNC_BEGIN stored_twice
	mflr	0
	std	0, 16(1)
	std	31, -16(1)
	stfd	31, -8(1)
	stdu	1, -176(1)
	std	30, 152(1)
	li	30, 0
	li	31, 0
	fneg	31, 31
	std	30, 112(1)
	std	31, 120(1)
	stfd	31, 128(1)
	bl	check_caller
	nop
	ld	30, 152(1)
	addi	1, 1, 176
	ld	0, 16(1)
	mtlr	0
	ld	31, -16(1)
	lfd	31, -8(1)
	blr
	FUNC_END stored_twice

/* void stored_late (void)

   A function without unwind info.  It saves r30 and f31 only on the path that
   changes them, and then calls check_caller().  It does not use r31.  */
	FUNC_BEGIN stored_late
	mflr	0
	std	0, 16(1)
	stdu	1, -144(1)
	cmpdi	1, 0
	beq	1f			/* never taken */
	std	30, 112(1)
	stfd	31, 120(1)
	li	30, 0
	fneg	31, 31
	bl	check_caller
	nop
	ld	30, 112(1)
	lfd	31, 120(1)
1:	addi	1, 1, 144
	ld	0, 16(1)
	mtlr	0
	blr
	FUNC_END stored_late

/* void call_not_followed (void)

   Call not_followed() and use r31 as the frame pointer.  */
	FUNC_BEGIN call_not_followed
	.cfi_startproc
	mflr	0
	std	0, 16(1)
	std	31, -8(1)
	stdu	1, -144(1)
	.cfi_def_cfa_offset 144
	.cfi_offset 65, 16		/* lr */
	.cfi_offset 31, -8		/* r31 */
	mr	31, 1
	.cfi_def_cfa_register 31
	bl	not_followed
	nop
	addi	1, 31, 144
	.cfi_def_cfa 1, 0
	ld	0, 16(1)
	mtlr	0
	ld	31, -8(1)
	blr
	.cfi_endproc
	FUNC_END call_not_followed

/* void not_followed (void)

   A function without unwind info that saves CR.  It changes r31 and then
   calls check_main().  */
	FUNC_BEGIN not_followed
	mflr	0
	mfcr	12
	std	0, 16(1)
	std	31, -8(1)
	stw	12, 8(1)
	stdu	1, -144(1)
	li	31, 0
	bl	check_main
	nop
	addi	1, 1, 144
	ld	0, 16(1)
	mtlr	0
	ld	31, -8(1)
	blr
	FUNC_END not_followed

	.section .note.GNU-stack,"",@progbits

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

#if __riscv_xlen == 64
# define REG_S	sd
# define REG_L	ld
# define SZREG	8
#else
# define REG_S	sw
# define REG_L	lw
# define SZREG	4
#endif

	.text

/* void prologue_fallback_caller (void (*func) (check_fn), check_fn check)

   Set s0, s1 and s2 and call FUNC (CHECK).  */
	.globl	prologue_fallback_caller
	.type	prologue_fallback_caller, @function
prologue_fallback_caller:
	.cfi_startproc
	addi	sp, sp, -4*SZREG
	.cfi_def_cfa_offset 4*SZREG
	REG_S	ra, 3*SZREG(sp)
	.cfi_offset ra, -1*SZREG
	REG_S	s0, 2*SZREG(sp)
	.cfi_offset s0, -2*SZREG
	REG_S	s1, 1*SZREG(sp)
	.cfi_offset s1, -3*SZREG
	REG_S	s2, 0(sp)
	.cfi_offset s2, -4*SZREG
	mv	t0, a0
	mv	a0, a1
	li	s0, 0x50
	li	s1, 0x51
	li	s2, 0x52
	jalr	t0
	REG_L	s2, 0(sp)
	.cfi_restore s2
	REG_L	s1, 1*SZREG(sp)
	.cfi_restore s1
	REG_L	s0, 2*SZREG(sp)
	.cfi_restore s0
	REG_L	ra, 3*SZREG(sp)
	.cfi_restore ra
	addi	sp, sp, 4*SZREG
	.cfi_def_cfa_offset 0
	ret
	.cfi_endproc
	.size	prologue_fallback_caller, .-prologue_fallback_caller

/* void NAME (check_fn check)

   A function without unwind info (no .cfi directives).  After it has saved
   the registers, it stores a new value of s0, loads s1 from another place,
   and restores s2 and uses its place for something else.  */
	.macro	FUNC name
	.globl	\name
	.type	\name, @function
\name:
	addi	sp, sp, -8*SZREG
	REG_S	ra, 7*SZREG(sp)
	REG_S	s0, 6*SZREG(sp)
	REG_S	s1, 5*SZREG(sp)
	REG_S	s2, 4*SZREG(sp)
	li	s0, 1
	REG_S	s0, 0(sp)
	REG_L	s1, 0(sp)
	REG_L	s2, 4*SZREG(sp)
	REG_S	s0, 4*SZREG(sp)
	jalr	a0
	REG_L	s1, 5*SZREG(sp)
	REG_L	s0, 6*SZREG(sp)
	REG_L	ra, 7*SZREG(sp)
	addi	sp, sp, 8*SZREG
	ret
	.size	\name, .-\name
	.endm

	FUNC	prologue_fallback

	.option	push
	.option	norvc
	FUNC	prologue_fallback_norvc
	.option	pop

	.section .note.GNU-stack,"",@progbits

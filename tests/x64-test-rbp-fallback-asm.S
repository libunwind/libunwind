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

/* Functions with a %rbp frame pointer chain but no DWARF unwind info
   (no .cfi directives), so unw_step() has to walk them with the %rbp
   fallback: rbp_fallback_a -> rbp_fallback_b -> rbp_fallback_c ->
   rbp_fallback_check().  */

#if defined(__CET__)
# include <cet.h>
#else
# define _CET_ENDBR
#endif

	.text

	.globl	rbp_fallback_a
	.type	rbp_fallback_a, @function
rbp_fallback_a:
	_CET_ENDBR
	push	%rbp
	mov	%rsp, %rbp
	call	rbp_fallback_b
	pop	%rbp
	ret
	.size	rbp_fallback_a, .-rbp_fallback_a

	.globl	rbp_fallback_b
	.type	rbp_fallback_b, @function
rbp_fallback_b:
	_CET_ENDBR
	push	%rbp
	mov	%rsp, %rbp
	call	rbp_fallback_c
	pop	%rbp
	ret
	.size	rbp_fallback_b, .-rbp_fallback_b

	.globl	rbp_fallback_c
	.type	rbp_fallback_c, @function
rbp_fallback_c:
	_CET_ENDBR
	push	%rbp
	mov	%rsp, %rbp
	call	rbp_fallback_check@PLT
	pop	%rbp
	ret
	.size	rbp_fallback_c, .-rbp_fallback_c

	.section .note.GNU-stack,"",@progbits

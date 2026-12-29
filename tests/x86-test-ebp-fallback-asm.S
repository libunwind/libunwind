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

/* A function without DWARF unwind info (no .cfi directives) that uses %ebp
   for something else than a frame pointer.  */

#if defined(__CET__)
# include <cet.h>
#else
# define _CET_ENDBR
#endif

	.text

	.globl	ebp_fallback_bad
	.type	ebp_fallback_bad, @function
ebp_fallback_bad:
	_CET_ENDBR
	push	%ebp
	sub	$8, %esp		/* align the stack */
	mov	$0x10, %ebp
	call	ebp_fallback_check
	add	$8, %esp
	pop	%ebp
	ret
	.size	ebp_fallback_bad, .-ebp_fallback_bad

	.section .note.GNU-stack,"",@progbits

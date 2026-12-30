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

/* The address of MIPS16 and microMIPS code has bit 0 set.  Check that
   unw_is_signal_frame() does not read instructions there.  QEMU user mode
   raises SIGBUS for such an unaligned load, the kernel emulates it.  */

#include <libunwind.h>

#include "unw_test.h"

int
main (void)
{
  unw_context_t uc;
  unw_cursor_t c;
  unw_word_t ip;

  if (unw_getcontext (&uc) != 0 || unw_init_local (&c, &uc) != 0
      || unw_get_reg (&c, UNW_REG_IP, &ip) != 0
      || unw_set_reg (&c, UNW_REG_IP, ip | 1) != 0)
    return UNW_TEST_EXIT_HARD_ERROR;

  return unw_is_signal_frame (&c) == 0 ? UNW_TEST_EXIT_PASS
                                       : UNW_TEST_EXIT_FAIL;
}

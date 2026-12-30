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

/* Check that unw_step() ends at a function without unwind info when %ebp
   is not a frame pointer.  ebp_fallback_check() is called through
   ebp_fallback_bad (see x86-test-ebp-fallback-asm.S), which sets %ebp to
   an address that cannot be read.  */

#include <stdio.h>

#include "compiler.h"
#include "unw_test.h"

#include <libunwind.h>

extern void ebp_fallback_bad (void);
void ebp_fallback_check (void);

static int nsteps, ret = 1, sigframe = -1;

void NOINLINE
ebp_fallback_check (void)
{
  unw_context_t uc;
  unw_cursor_t c;

  if (unw_getcontext (&uc) != 0 || unw_init_local (&c, &uc) != 0)
    exit (UNW_TEST_EXIT_HARD_ERROR);

  while (nsteps < 32 && (ret = unw_step (&c)) > 0)
    ++nsteps;

  /* A program can also ask at an IP that cannot be read.  */
  if (unw_init_local (&c, &uc) != 0
      || unw_set_reg (&c, UNW_REG_IP, 0x10) != 0)
    exit (UNW_TEST_EXIT_HARD_ERROR);
  sigframe = unw_is_signal_frame (&c);
}

int
main (void)
{
  ebp_fallback_bad ();

  /* The only step goes to ebp_fallback_bad.  */
  if (nsteps != 1 || ret != 0)
    {
      fprintf (stderr, "FAILURE: %d steps, the last one returned %d\n",
               nsteps, ret);
      return UNW_TEST_EXIT_FAIL;
    }
  if (sigframe != 0)
    {
      fprintf (stderr, "FAILURE: unw_is_signal_frame() returned %d\n",
               sigframe);
      return UNW_TEST_EXIT_FAIL;
    }
  return UNW_TEST_EXIT_PASS;
}

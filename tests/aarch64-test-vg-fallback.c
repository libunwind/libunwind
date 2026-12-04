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

/* Check that VG can be read in a local unwind even though the context
   does not save it, by comparing it with the vector length reported by
   the kernel.  */

#include <stdio.h>
#ifdef __linux__
# include <sys/prctl.h>
#endif

#include "unw_test.h"

#include <libunwind.h>

int
main (void)
{
#if defined(__linux__) && defined(PR_SVE_GET_VL)
  unw_context_t uc;
  unw_cursor_t c;
  unw_word_t vg = 0;

  int vl = prctl (PR_SVE_GET_VL);
  if (vl < 0)
    {
      printf ("SVE is not enabled: skip\n");
      return UNW_TEST_EXIT_SKIP;
    }
  unw_word_t expected = (vl & PR_SVE_VL_LEN_MASK) / 8;

  if (unw_getcontext (&uc) != 0 || unw_init_local (&c, &uc) != 0)
    return UNW_TEST_EXIT_HARD_ERROR;

  int ret = unw_get_reg (&c, UNW_AARCH64_VG, &vg);
  if (ret != 0 || vg != expected)
    {
      printf ("FAILURE: ret=%d vg=%lu expected=%lu\n", ret,
              (unsigned long) vg, (unsigned long) expected);
      return UNW_TEST_EXIT_FAIL;
    }
  return UNW_TEST_EXIT_PASS;
#else
  printf ("VG fallback is only implemented on Linux: skip\n");
  return UNW_TEST_EXIT_SKIP;
#endif
}

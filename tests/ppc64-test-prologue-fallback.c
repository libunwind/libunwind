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

/* Test unwinding through a function without DWARF unwind info.

   unw_step() follows the start of such a function to find the registers that
   it saved there.  stored_twice() in ppc64-test-prologue-fallback-asm.S
   stores the registers once more after that, when they have values of its
   own, which are not the ones of the caller.  stored_late() saves two
   registers behind a branch, so unw_step() may not know them.

   unw_step() does not follow a function that saves CR, like not_followed(),
   so it does not know the registers of its caller.  This caller uses r31 as
   its frame pointer, so the next step has to do without it.  */

#include <stdio.h>
#include <string.h>

#include "compiler.h"
#include "unw_test.h"

#include <libunwind.h>

#define R30_VAL 0x30
#define R31_VAL 0x31
#define F31_VAL 31.5

void call_stored_twice (long r30, long r31, double f31);
void call_stored_late (long r30, long r31, double f31);
void call_not_followed (void);
void check_caller (void);
void check_main (void);

static const char *caller;
static int late;                /* r30 and f31 may be unknown */
static int nchecks;
static int nerrors;

static void
check_reg (unw_cursor_t *c, const char *name, unw_regnum_t reg,
           unw_word_t expected, int may_be_unknown)
{
  unw_word_t val = 0;
  int ret = unw_get_reg (c, reg, &val);

  if (ret != 0 ? !may_be_unknown : val != expected)
    {
      fprintf (stderr, "FAILURE: %s: %s is %#lx (%d), expected %#lx\n",
               caller, name, (unsigned long) val, ret,
               (unsigned long) expected);
      ++nerrors;
    }
}

/* The functions that store the registers call this.  */
void NOINLINE
check_caller (void)
{
  unw_context_t uc;
  unw_cursor_t c;
  unw_word_t off;
  unw_fpreg_t fpval = 0;
  char name[64];
  int ret;

  ++nchecks;
  if (unw_getcontext (&uc) != 0 || unw_init_local (&c, &uc) != 0
      || unw_step (&c) <= 0 || unw_step (&c) <= 0)
    {
      fprintf (stderr, "FAILURE: %s: could not unwind\n", caller);
      ++nerrors;
      return;
    }

  if (unw_get_proc_name (&c, name, sizeof (name), &off) != 0
      || strcmp (name, caller) != 0)
    {
      fprintf (stderr, "FAILURE: %s: wrong caller\n", caller);
      ++nerrors;
      return;
    }

  check_reg (&c, "r30", UNW_PPC64_R30, R30_VAL, late);
  check_reg (&c, "r31", UNW_PPC64_R31, R31_VAL, 0);

  ret = unw_get_fpreg (&c, UNW_PPC64_F31, &fpval);
  if (ret != 0 ? !late : fpval != F31_VAL)
    {
      fprintf (stderr, "FAILURE: %s: f31 is %g (%d), expected %g\n", caller,
               fpval, ret, F31_VAL);
      ++nerrors;
    }
}

/* not_followed() calls this.  */
void NOINLINE
check_main (void)
{
  unw_context_t uc;
  unw_cursor_t c;
  unw_word_t off;
  char name[64] = "";
  int i, ret;

  ++nchecks;
  unw_getcontext (&uc);
  unw_init_local (&c, &uc);

  for (i = 1; i <= 3; ++i)
    if ((ret = unw_step (&c)) <= 0)
      {
        fprintf (stderr, "FAILURE: %s: step %d returned %d\n", caller, i, ret);
        ++nerrors;
        return;
      }

  unw_get_proc_name (&c, name, sizeof (name), &off);
  if (strcmp (name, "main") != 0)
    {
      fprintf (stderr, "FAILURE: %s: found '%s' instead of main()\n", caller,
               name);
      ++nerrors;
    }
}

int
main (void)
{
  caller = "call_stored_twice";
  call_stored_twice (R30_VAL, R31_VAL, F31_VAL);

  caller = "call_not_followed";
  call_not_followed ();

  caller = "call_stored_late";
  late = 1;
  call_stored_late (R30_VAL, R31_VAL, F31_VAL);

  return nchecks == 3 && nerrors == 0 ? UNW_TEST_EXIT_PASS
                                      : UNW_TEST_EXIT_FAIL;
}

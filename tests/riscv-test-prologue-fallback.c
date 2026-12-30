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

/* Test unwinding through functions without DWARF unwind info.

   unw_step() follows the start of such a function to find the registers that
   it saved there.  The functions in riscv-test-prologue-fallback-asm.S also
   use the stack for values of their own, which are not the ones of the
   caller.  */

#include <stdio.h>
#include <string.h>

#include "compiler.h"
#include "unw_test.h"

#include <libunwind.h>

typedef void (*check_fn) (void);

void prologue_fallback_caller (void (*func) (check_fn), check_fn check);
void prologue_fallback (check_fn check);
void prologue_fallback_norvc (check_fn check);

/* prologue_fallback_caller() sets these registers.  */
static const struct
{
  const char *name;
  unw_regnum_t reg;
  unw_word_t val;
} expected[] = {
  { "s0", UNW_RISCV_X8, 0x50 },
  { "s1", UNW_RISCV_X9, 0x51 },
  { "s2", UNW_RISCV_X18, 0x52 },
};

static const char *test_name;
static int nchecks;
static int nerrors;

static void NOINLINE
check_caller (void)
{
  unw_context_t uc;
  unw_cursor_t c;
  unw_word_t val;
  char name[64];
  size_t i;

  ++nchecks;
  if (unw_getcontext (&uc) != 0 || unw_init_local (&c, &uc) != 0
      || unw_step (&c) <= 0 || unw_step (&c) <= 0)
    {
      fprintf (stderr, "FAILURE: %s: could not unwind\n", test_name);
      ++nerrors;
      return;
    }

  if (unw_get_proc_name (&c, name, sizeof (name), &val) != 0
      || strcmp (name, "prologue_fallback_caller") != 0)
    {
      fprintf (stderr, "FAILURE: %s: wrong caller\n", test_name);
      ++nerrors;
      return;
    }

  for (i = 0; i < sizeof (expected) / sizeof (expected[0]); ++i)
    if (unw_get_reg (&c, expected[i].reg, &val) != 0 || val != expected[i].val)
      {
        fprintf (stderr, "FAILURE: %s: %s is %#lx, expected %#lx\n", test_name,
                 expected[i].name, (unsigned long) val,
                 (unsigned long) expected[i].val);
        ++nerrors;
      }
}

int
main (void)
{
  test_name = "prologue_fallback";
  prologue_fallback_caller (prologue_fallback, check_caller);

  test_name = "prologue_fallback_norvc";
  prologue_fallback_caller (prologue_fallback_norvc, check_caller);

  return nchecks == 2 && nerrors == 0 ? UNW_TEST_EXIT_PASS
                                      : UNW_TEST_EXIT_FAIL;
}

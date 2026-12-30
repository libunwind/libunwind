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

/* Check that unw_step() finds the callers of a function that does not return
   when they are MIPS16 code.  See mips-test-mips16-asm.S.  */

#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "compiler.h"
#include "unw_test.h"

#include <libunwind.h>

/* MIPS16e, GCC supports it only for o32 there.  */
#if _MIPS_SIM == _ABIO32 && __mips_isa_rev >= 1 && __mips_isa_rev < 6 \
    && !defined (__mips_micromips)

typedef void (*func_t) (void);
extern void mips16_return (void);
extern void mips16_call_at_end (func_t) __attribute__ ((noreturn));
extern void mips16_call_in_middle (func_t) __attribute__ ((noreturn));

static int nerrors;

/* Check the names of the two functions above the caller.  */
static void NOINLINE
check_names (const char *name1, const char *name2)
{
  const char *expected[] = { name1, name2 };
  unw_context_t uc;
  unw_cursor_t c;
  unw_word_t off;
  char name[64];
  int i;

  if (unw_getcontext (&uc) != 0 || unw_init_local (&c, &uc) != 0
      || unw_step (&c) <= 0)
    exit (UNW_TEST_EXIT_HARD_ERROR);

  for (i = 0; i < 2; ++i)
    {
      if (unw_step (&c) <= 0
          || unw_get_proc_name (&c, name, sizeof (name), &off) != 0)
        strcpy (name, "nothing");
      if (strcmp (name, expected[i]) != 0)
        {
          fprintf (stderr, "FAILURE: found %s instead of %s\n", name,
                   expected[i]);
          nerrors++;
          return;
        }
    }
}

static void
check_second (void)
{
  check_names ("mips16_call_in_middle", "check_first");
  exit (nerrors ? UNW_TEST_EXIT_FAIL : UNW_TEST_EXIT_PASS);
}

static void
check_first (void)
{
  check_names ("mips16_call_at_end", "main");
  mips16_call_in_middle (check_second);
}

/* Not every CPU supports MIPS16.  */
static void
skip_test (int sig UNUSED)
{
  _exit (UNW_TEST_EXIT_SKIP);
}

int
main (void)
{
  static const int sigs[] = { SIGBUS, SIGILL, SIGSEGV };
  int i;

  for (i = 0; i < 3; ++i)
    signal (sigs[i], skip_test);
  mips16_return ();
  for (i = 0; i < 3; ++i)
    signal (sigs[i], SIG_DFL);

  mips16_call_at_end (check_first);
}

#else

int
main (void)
{
  return UNW_TEST_EXIT_SKIP;
}

#endif

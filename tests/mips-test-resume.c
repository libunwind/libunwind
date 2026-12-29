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

/* Check that unw_resume() does not change the signal mask and the FPU
   registers.  On MIPS, unw_getcontext() saves neither of them, so fill the
   context with garbage first.  Nothing may be loaded from there.  */

#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "compiler.h"
#include "unw_test.h"

#include <libunwind.h>

/* All MIPS ABIs preserve $f24 across a function call.  */
#if defined (__mips_hard_float) && !defined (__mips16)
# define SET_F24(val) \
  __asm__ volatile ("mov.d $f24, %0" : : "f" (val) : "$f24", "$f25")
# define GET_F24(val) \
  __asm__ volatile ("mov.d %0, $f24" : "=f" (val))
#else
static double f24;
# define SET_F24(val) (void) (f24 = (val))
# define GET_F24(val) (void) ((val) = f24)
#endif

static int nerrors;

/* Go up by STEPS frames and continue there.  */
static void NOINLINE
resume (int steps)
{
  unw_context_t uc;
  unw_cursor_t c;

  memset (&uc, 0x55, sizeof (uc));
  if (unw_getcontext (&uc) != 0 || unw_init_local (&c, &uc) != 0)
    exit (UNW_TEST_EXIT_HARD_ERROR);

  while (steps-- > 0)
    if (unw_step (&c) <= 0)
      {
        fprintf (stderr, "FAILURE: unw_step() failed\n");
        exit (UNW_TEST_EXIT_FAIL);
      }

  unw_resume (&c);
  fprintf (stderr, "FAILURE: unw_resume() returned\n");
  exit (UNW_TEST_EXIT_FAIL);
}

static void NOINLINE
call (void)
{
  resume (2);                   /* call(), check() */
}

static void
handler (int sig UNUSED)
{
  /* The end of this function would restore the register, but it is skipped.  */
#if defined (__mips_hard_float) && !defined (__mips16)
  SET_F24 (-1.0);
#endif
  resume (3);                   /* handler(), signal trampoline, kill() */
}

static void NOINLINE
send_signal (void)
{
  kill (getpid (), SIGUSR1);
}

static void NOINLINE
check (const char *name, void (*func) (void))
{
  double val;
  sigset_t mask;
  int i;

  sigemptyset (&mask);
  sigaddset (&mask, SIGUSR2);
  sigprocmask (SIG_SETMASK, &mask, NULL);

  SET_F24 (1.5);
  func ();
  GET_F24 (val);

  if (val != 1.5)
    {
      fprintf (stderr, "FAILURE: %s: $f24 is %g, expected 1.5\n", name, val);
      nerrors++;
    }

  sigprocmask (SIG_BLOCK, NULL, &mask);
  for (i = 1; i < 32; ++i)
    if (sigismember (&mask, i) != (i == SIGUSR2))
      {
        fprintf (stderr, "FAILURE: %s: signal %d is %sblocked\n", name, i,
                 i == SIGUSR2 ? "not " : "");
        nerrors++;
      }
}

int
main (void)
{
  struct sigaction sa;

  memset (&sa, 0, sizeof (sa));
  sa.sa_handler = handler;
  if (sigaction (SIGUSR1, &sa, NULL) != 0)
    return UNW_TEST_EXIT_HARD_ERROR;

  check ("function call", call);
  check ("signal handler", send_signal);

  return nerrors ? UNW_TEST_EXIT_FAIL : UNW_TEST_EXIT_PASS;
}

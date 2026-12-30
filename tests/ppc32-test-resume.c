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

/* Check the signal mask and the FPU registers after unw_resume().  On 32-bit
   PowerPC, a signal handler gets another kind of signal frame when it is
   installed with SA_SIGINFO, so test both.  */

#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "compiler.h"
#include "unw_test.h"

#include <libunwind.h>

/* The lower halves of the values differ too, so the test also fails when both
   registers get the same garbage there.  */
static const double good[2] = { 0.1, 0.3 };
static const double bad[2] = { -1.0, -2.0 };

/* f30 and f31 are preserved across a function call.  */
#ifndef __NO_FPRS__
# define SET_FPREGS(val) \
  __asm__ volatile ("lfd 30, 0(%0); lfd 31, 8(%0)" \
                    : : "b" (val) : "fr30", "fr31", "memory")
# define GET_FPREGS(val) \
  __asm__ volatile ("stfd 30, 0(%0); stfd 31, 8(%0)" \
                    : : "b" (val) : "memory")
#else
# define SET_FPREGS(val) (void) (val)
# define GET_FPREGS(val) memcpy (val, good, sizeof (good))
#endif

static int nerrors;

/* Go up by STEPS frames and continue there.  */
static void NOINLINE
resume (int steps)
{
  unw_context_t uc;
  unw_cursor_t c;
  int i;

  /* The end of this function would restore them, but it is skipped.  */
  SET_FPREGS (bad);

  if (unw_getcontext (&uc) != 0 || unw_init_local (&c, &uc) != 0)
    exit (UNW_TEST_EXIT_HARD_ERROR);

  for (i = 0; i < steps; ++i)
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
  resume (3);                   /* handler(), signal trampoline, kill() */
}

static void
siginfo_handler (int sig UNUSED, siginfo_t *info UNUSED, void *ctx UNUSED)
{
  resume (3);                   /* like handler() */
}

static void NOINLINE
send_signal (void)
{
  kill (getpid (), SIGUSR1);
}

/* FUNC is volatile because call() never returns in the normal way.  A compiler
   that sees this can drop the code after the call.  */
static void NOINLINE
check (const char *name, void (*volatile func) (void))
{
  double val[2];
  sigset_t mask;
  int i;

  /* SIGRTMIN is in the second word of the mask.  */
  sigemptyset (&mask);
  sigaddset (&mask, SIGUSR2);
  sigaddset (&mask, SIGRTMIN);
  sigprocmask (SIG_SETMASK, &mask, NULL);

  SET_FPREGS (good);
  func ();
  GET_FPREGS (val);

  for (i = 0; i < 2; ++i)
    if (val[i] != good[i])
      {
        fprintf (stderr, "FAILURE: %s: f%d is %.17g, expected %.17g\n", name,
                 30 + i, val[i], good[i]);
        nerrors++;
      }

  sigprocmask (SIG_BLOCK, NULL, &mask);
  for (i = 1; i <= SIGRTMAX; ++i)
    {
      int blocked = i == SIGUSR2 || i == SIGRTMIN;

      if (sigismember (&mask, i) != blocked)
        {
          fprintf (stderr, "FAILURE: %s: signal %d is %sblocked\n", name, i,
                   blocked ? "not " : "");
          nerrors++;
        }
    }
}

int
main (void)
{
  struct sigaction sa;

  check ("function call", call);

  memset (&sa, 0, sizeof (sa));
  sa.sa_handler = handler;
  if (sigaction (SIGUSR1, &sa, NULL) != 0)
    return UNW_TEST_EXIT_HARD_ERROR;
  check ("signal handler", send_signal);

  sa.sa_flags = SA_SIGINFO;
  sa.sa_sigaction = siginfo_handler;
  if (sigaction (SIGUSR1, &sa, NULL) != 0)
    return UNW_TEST_EXIT_HARD_ERROR;
  check ("signal handler with SA_SIGINFO", send_signal);

  return nerrors ? UNW_TEST_EXIT_FAIL : UNW_TEST_EXIT_PASS;
}

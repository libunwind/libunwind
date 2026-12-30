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
   context with garbage first.  Nothing may be loaded from there.

   Check two general registers as well.  On n32, they have 64 bits, but
   unw_word_t has only 32.  $16 is saved on the stack when it is restored,
   and $23 is still in the register or in the signal frame.  */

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

/* All MIPS ABIs also preserve $16 and $23.  */
#if _MIPS_SIM == _ABIO32
typedef int32_t gpr_t;
# define VALUE(high, low) ((gpr_t) (low))
#else
typedef int64_t gpr_t;
# define VALUE(high, low) ((gpr_t) ((high) << 32 | (low)))
#endif
static const gpr_t good[2]
  = { VALUE (0x12345678ull, 0x87654321ull), VALUE (0x89abcdefull, 0x12345678ull) };
static const gpr_t changed[2] = { -5, -6 };
static int change_regs;

/* Use $16, so that the function has to save it.  */
#define CLOBBER_R16() __asm__ volatile ("li $16, 0" : : : "$16")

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

  if (change_regs
      && (unw_set_reg (&c, UNW_MIPS_R16, (unw_word_t) changed[0]) != 0
          || unw_set_reg (&c, UNW_MIPS_R23, (unw_word_t) changed[1]) != 0))
    {
      fprintf (stderr, "FAILURE: unw_set_reg() failed\n");
      exit (UNW_TEST_EXIT_FAIL);
    }

  unw_resume (&c);
  fprintf (stderr, "FAILURE: unw_resume() returned\n");
  exit (UNW_TEST_EXIT_FAIL);
}

static void NOINLINE
call (void)
{
  CLOBBER_R16 ();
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

/* In MIPS16 code, this function would save $16 itself.  */
#ifdef __mips16
__attribute__((nomips16))
#endif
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
  register gpr_t r16 __asm__ ("$16") = good[0];
  register gpr_t r23 __asm__ ("$23") = good[1];
  const gpr_t *expected = change_regs ? changed : good;
  double val;
  sigset_t mask;
  int i;

  sigemptyset (&mask);
  sigaddset (&mask, SIGUSR2);
  sigprocmask (SIG_SETMASK, &mask, NULL);

  SET_F24 (1.5);
  __asm__ volatile ("" : "+r" (r16), "+r" (r23));
  func ();
  __asm__ volatile ("" : "+r" (r16), "+r" (r23));
  GET_F24 (val);

  if (r16 != expected[0] || r23 != expected[1])
    {
      fprintf (stderr, "FAILURE: %s%s: $16 is %#llx, $23 is %#llx\n", name,
               change_regs ? ", unw_set_reg()" : "",
               (unsigned long long) r16, (unsigned long long) r23);
      nerrors++;
    }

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

  for (change_regs = 0; change_regs < 2; ++change_regs)
    {
      check ("function call", call);
      check ("signal handler", send_signal);
    }

  return nerrors ? UNW_TEST_EXIT_FAIL : UNW_TEST_EXIT_PASS;
}

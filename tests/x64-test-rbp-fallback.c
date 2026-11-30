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

/* Test unwinding through several consecutive functions without DWARF
   unwind info using the x86_64 %rbp frame walk fallback.

   rbp_fallback_check() is called through rbp_fallback_a/b/c (see
   x64-test-rbp-fallback-asm.S), which keep a frame pointer chain but have
   no .eh_frame.  The backtrace must contain all three of them and the C
   caller above them, which is unwound with DWARF again.

   The return addresses come from the %rbp chain alone, so finding the
   right function names doesn't prove that the CFA is right.  Also check
   that the stack pointer of each of these frames points just above the
   return address the frame returns to: on x86_64 the caller's %rsp after
   the return is the callee's CFA, with the return address at CFA - 8.  */

#include <stdio.h>
#include <string.h>

#include "compiler.h"
#include "unw_test.h"
#include <libunwind.h>

extern void rbp_fallback_a (void);
void rbp_fallback_check (void);
void rbp_fallback_caller (void);

int verbose;

static const char *const expected[] = {
  "rbp_fallback_c",
  "rbp_fallback_b",
  "rbp_fallback_a",
  "rbp_fallback_caller",
};

static unsigned int nfound;
static unsigned int nbadsp;
static unw_word_t stack_top;

static void
check_sp (unw_cursor_t *c, const char *name, unw_word_t stack_bottom,
          unw_word_t *prev_sp)
{
  unw_word_t ip, sp;

  if (unw_get_reg (c, UNW_REG_IP, &ip) < 0
      || unw_get_reg (c, UNW_REG_SP, &sp) < 0)
    {
      fprintf (stderr, "FAILURE: unw_get_reg() failed in %s\n", name);
      nbadsp++;
      return;
    }

  /* Don't dereference a bogus SP: it must be inside the part of the
     stack between this function and main(), and above the previous one. */
  if (sp <= *prev_sp || sp <= stack_bottom || sp > stack_top)
    {
      fprintf (stderr, "FAILURE: %s: sp %#lx out of range (%#lx, %#lx]\n",
               name, (unsigned long) sp,
               (unsigned long) (*prev_sp > stack_bottom
                                ? *prev_sp : stack_bottom),
               (unsigned long) stack_top);
      nbadsp++;
    }
  else if (*(unw_word_t *) (sp - 8) != ip)
    {
      fprintf (stderr, "FAILURE: %s: [sp - 8] = %#lx, expected ip %#lx\n",
               name, (unsigned long) *(unw_word_t *) (sp - 8),
               (unsigned long) ip);
      nbadsp++;
    }
  *prev_sp = sp;
}

void NOINLINE
rbp_fallback_check (void)
{
  unw_context_t uc;
  unw_cursor_t c;
  char name[64];
  unw_word_t off;
  unw_word_t prev_sp = 0;
  int depth = 0;

  unw_getcontext (&uc);
  if (unw_init_local (&c, &uc) < 0)
    return;

  while (unw_step (&c) > 0 && depth++ < 32)
    {
      if (unw_get_proc_name (&c, name, sizeof (name), &off) != 0)
        name[0] = '\0';
      if (verbose)
        printf ("  %s+%#lx\n", name, (unsigned long) off);
      if (nfound < sizeof (expected) / sizeof (expected[0]))
        {
          check_sp (&c, name, (unw_word_t) &uc, &prev_sp);
          if (strcmp (name, expected[nfound]) == 0)
            nfound++;
        }
    }
}

void NOINLINE
rbp_fallback_caller (void)
{
  rbp_fallback_a ();
  /* Not a tail call, keep this frame on the stack.  */
  __asm__ __volatile__ ("" ::: "memory");
}

int
main (int argc, char **argv UNUSED)
{
  verbose = argc > 1;
  stack_top = (unw_word_t) __builtin_frame_address (0);

  rbp_fallback_caller ();

  if (nbadsp != 0)
    return UNW_TEST_EXIT_FAIL;
  if (nfound != sizeof (expected) / sizeof (expected[0]))
    {
      fprintf (stderr, "FAILURE: expected frame %s not found\n",
               expected[nfound]);
      return UNW_TEST_EXIT_FAIL;
    }
  return UNW_TEST_EXIT_PASS;
}

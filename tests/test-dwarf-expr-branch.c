/*
 * This file is part of libunwind.
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to
 * deal in the Software without restriction, including without limitation the
 * rights to use, copy, modify, merge, publish, distribute, sublicense, and/or
 * sell copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
 * FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS
 * IN THE SOFTWARE.
 */

#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#define UNW_LOCAL_ONLY

#include "unw_test.h"

#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

#include "dwarf_i.h"

#if !defined(MAP_ANONYMOUS) && defined(MAP_ANON)
# define MAP_ANONYMOUS MAP_ANON
#endif

/* Where in the writable page the expression is copied.  DW_OP_skip and
   DW_OP_bra move the program counter by a signed byte count, so a backwards
   branch is caught by the guard page below the expression and a forwards one
   by the guard page above it.  */
enum placement { AT_PAGE_START, AT_PAGE_END };

/* Evaluate BYTES as a DWARF expression sandwiched between two PROT_NONE pages
   and check the result.  */
static void
check (const char *what, const uint8_t *bytes, size_t len,
       enum placement where, int expected_ret, unw_word_t expected_val)
{
  long pagesz = sysconf (_SC_PAGESIZE);
  char *region = mmap (NULL, 3 * pagesz, PROT_READ | PROT_WRITE,
                       MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
  UNW_TEST_ASSERT (region != MAP_FAILED, "%s: mmap failed\n", what);
  UNW_TEST_ASSERT (mprotect (region, pagesz, PROT_NONE) == 0
                   && mprotect (region + 2 * pagesz, pagesz, PROT_NONE) == 0,
                   "%s: mprotect failed\n", what);

  uint8_t *expr = (uint8_t *) region
    + (where == AT_PAGE_START ? pagesz : 2 * pagesz - len);
  memcpy (expr, bytes, len);

  struct dwarf_cursor c;
  memset (&c, 0, sizeof (c));
  c.as = unw_local_addr_space;

  unw_word_t addr = (unw_word_t) (uintptr_t) expr;
  unw_word_t val = 0;
  int is_register = 0;
  int ret = dwarf_eval_expr (&c, c.as, NULL, 0, &addr, len, &val,
                             &is_register);

  UNW_TEST_ASSERT (ret == expected_ret, "%s: expected %d, got %d\n", what,
                   expected_ret, ret);
  if (expected_ret == 0)
    UNW_TEST_ASSERT (val == expected_val, "%s: expected %#lx, got %#lx\n",
                     what, (unsigned long) expected_val, (unsigned long) val);

  munmap (region, 3 * pagesz);
}

int
main (void)
{
  /* A skip over the next two opcodes leaves the pushed 3 on the stack.  */
  static const uint8_t forward[] = { DW_OP_lit3, DW_OP_skip, 0x02, 0x00,
                                     DW_OP_lit7, DW_OP_nop, DW_OP_nop };
  check ("forward skip", forward, sizeof (forward), AT_PAGE_END, 0, 3);

  /* A skip to the first byte past the expression just ends evaluation.  */
  static const uint8_t to_end[] = { DW_OP_lit6, DW_OP_skip, 0x01, 0x00,
                                    DW_OP_nop };
  check ("skip to end of expression", to_end, sizeof (to_end), AT_PAGE_END,
         0, 6);

  /* A backwards DW_OP_bra counting 2 down to 0 runs the loop twice.  */
  static const uint8_t loop[] = { DW_OP_lit2, DW_OP_lit1, DW_OP_minus,
                                  DW_OP_dup, DW_OP_bra, 0xfa, 0xff };
  check ("backward bra loop", loop, sizeof (loop), AT_PAGE_START, 0, 0);

  /* An untaken DW_OP_bra falls through whatever its displacement is.  */
  static const uint8_t untaken[] = { DW_OP_lit5, DW_OP_lit0, DW_OP_bra,
                                     0xf0, 0xff };
  check ("backward bra not taken", untaken, sizeof (untaken), AT_PAGE_START,
         0, 5);

  /* Branching outside the expression is rejected rather than followed.  */
  static const uint8_t before[] = { DW_OP_skip, 0xf0, 0xff };
  check ("skip before the expression", before, sizeof (before), AT_PAGE_START,
         -UNW_EINVAL, 0);

  static const uint8_t after[] = { DW_OP_skip, 0x10, 0x00 };
  check ("skip past the expression", after, sizeof (after), AT_PAGE_END,
         -UNW_EINVAL, 0);

  static const uint8_t bra_before[] = { DW_OP_lit1, DW_OP_bra, 0x00, 0xff };
  check ("bra before the expression", bra_before, sizeof (bra_before),
         AT_PAGE_START, -UNW_EINVAL, 0);

  return UNW_TEST_EXIT_PASS;
}

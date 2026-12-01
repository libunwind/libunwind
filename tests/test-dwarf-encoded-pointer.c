/*
 * This file is part of libunwind.
 *   Copyright 2026 Tommi Rantala <tt.rantala@gmail.com>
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

#include "dwarf_i.h"

/* Decode one encoded pointer from BYTES and check both the value and the
   number of bytes consumed.  */
static void
check (const char *what, const uint8_t *bytes, size_t len,
       unsigned char encoding, unw_word_t expected)
{
  unw_addr_space_t as = unw_local_addr_space;
  unw_word_t addr = (uintptr_t) bytes;
  unw_word_t val = 0;
  unw_proc_info_t pi;
  int ret;

  memset (&pi, 0, sizeof (pi));
  ret = dwarf_read_encoded_pointer (as, unw_get_accessors (as), &addr,
                                    encoding, &pi, &val, NULL);
  UNW_TEST_ASSERT (ret == 0, "%s: decoding failed with %d\n", what, ret);
  UNW_TEST_ASSERT (val == expected, "%s: expected %#lx, got %#lx\n", what,
                   (unsigned long) expected, (unsigned long) val);
  UNW_TEST_ASSERT (addr == (uintptr_t) bytes + len,
                   "%s: consumed %lu bytes instead of %lu\n", what,
                   (unsigned long) (addr - (uintptr_t) bytes),
                   (unsigned long) len);
}

int
main (void)
{
  static const uint8_t minus_one[] = { 0x7f };
  static const uint8_t minus_128[] = { 0x80, 0x7f };
  static const uint8_t plus_63[] = { 0x3f };
  static const uint8_t minus_8[] = { 0x78 };

  /* The same byte decodes differently as an unsigned value.  */
  check ("uleb128 0x7f", minus_one, sizeof (minus_one), DW_EH_PE_uleb128, 0x7f);

  check ("sleb128 -1", minus_one, sizeof (minus_one), DW_EH_PE_sleb128,
         (unw_word_t) -1);
  check ("sleb128 -128", minus_128, sizeof (minus_128), DW_EH_PE_sleb128,
         (unw_word_t) -128);
  check ("sleb128 63", plus_63, sizeof (plus_63), DW_EH_PE_sleb128, 63);

  /* A PC-relative pointer that refers to an earlier address.  */
  check ("pcrel sleb128 -8", minus_8, sizeof (minus_8),
         DW_EH_PE_pcrel | DW_EH_PE_sleb128, (uintptr_t) minus_8 - 8);

  return UNW_TEST_EXIT_PASS;
}

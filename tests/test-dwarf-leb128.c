/* Verify dwarf_read_uleb128() and dwarf_read_sleb128(). */
/**
 * @file tests/test_dwarf_leb128.c
 * @brief Verify `dwarf_read_uleb128()` and `dwarf_read_sleb128()`
 */
/*
 * This file is part of libunwind - a platform-independent unwind library.
 *   Copyright 2026 Stephen M. Webb <stephen.webb@bregmasoft.ca>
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
#include "unw_test.h"

/* Don't bother testing with the remote API since the code is identical. */
#define UNW_LOCAL_ONLY

#include <inttypes.h>
#include <limits.h>
#include <stdint.h>

#include "libunwind_i.h"
#include "dwarf_i.h"

struct uleb_success_test
{
  const char *name;
  uint8_t     bytes[12];
  size_t      len;
  unw_word_t  expected;
};

struct sleb_success_test
{
  const char *name;
  uint8_t     bytes[12];
  size_t      len;
  long        expected;
};

struct leb_failure_test
{
  const char *name;
  uint8_t     bytes[12];
  size_t      len;
};

static unw_addr_space_t g_as;
static unw_accessors_t *g_ac;


static void
run_uleb_success_test (const struct uleb_success_test *t)
{
  unw_word_t addr = (unw_word_t) t->bytes;
  unw_word_t value = 0;

  int ret = dwarf_read_uleb128 (g_as, g_ac, &addr, &value, NULL);

  UNW_TEST_ASSERT (ret == 0, "%s ret=%d", t->name, ret);
  UNW_TEST_ASSERT (value == t->expected, "%s value is %lu expected %lu", t->name, (unsigned long)value, (unsigned long)t->expected);
  UNW_TEST_ASSERT (addr == (unw_word_t)(t->bytes + t->len), "%s", t->name);
}

static void
run_sleb_success_test (const struct sleb_success_test *t)
{
  unw_word_t addr = (unw_word_t) t->bytes;
  unw_word_t raw = 0;

  int ret = dwarf_read_sleb128 (g_as, g_ac, &addr, &raw, NULL);
  long cooked = raw;

  UNW_TEST_ASSERT (ret == 0, "%s ret=%d", t->name, ret);
  UNW_TEST_ASSERT (cooked == t->expected, "%s expected %ld got %ld", t->name, t->expected, cooked);
  UNW_TEST_ASSERT (addr == (unw_word_t)(t->bytes + t->len), "%s", t->name);
}

static void
run_uleb_failure_test (const struct leb_failure_test *t)
{
  unw_word_t addr = (unw_word_t) t->bytes;
  unw_word_t value = 0xdeadbeef;

  int ret = dwarf_read_uleb128 (g_as, g_ac, &addr, &value, NULL);

  UNW_TEST_ASSERT (ret != UNW_ESUCCESS, "%s ret=%d", t->name, ret);
  UNW_TEST_ASSERT (value == 0xdeadbeef, "%s value=%#08lx", t->name, (unsigned long)value);
  UNW_TEST_ASSERT (addr == (unw_word_t)(t->bytes + t->len), "%s", t->name);
}

static void
run_sleb_failure_test (const struct leb_failure_test *t)
{
  unw_word_t addr = (unw_word_t) t->bytes;
  unw_word_t value = 0xdeadbeef;

  int ret = dwarf_read_sleb128 (g_as, g_ac, &addr, &value, NULL);

  UNW_TEST_ASSERT (ret != UNW_ESUCCESS, "%s ret=%d", t->name, ret);
  UNW_TEST_ASSERT (value == 0xdeadbeef, "%s value=%#08lx", t->name, (unsigned long)value);
  UNW_TEST_ASSERT (addr == (unw_word_t)(t->bytes + t->len), "%s", t->name);
}

static void
test_uleb_success (void)
{
  static const struct uleb_success_test tests[] =
  {
    /* Sanity checks at byte boundaries. */
    { "uleb-0",             { 0x00 },             1,      0 },
    { "uleb-1",             { 0x01 },             1,      1 },
    { "uleb-127",           { 0x7f },             1,    127 },
    { "uleb-128",           { 0x80, 0x01 },       2,    128 },
    { "uleb-16383",         { 0xff, 0x7f },       2,  16383 },
    { "uleb-16384",         { 0x80, 0x80, 0x01 }, 3,  16384 },
    { "uleb-dwarf-example", { 0xe5, 0x8e, 0x26 }, 3, 624485 },

    /* Non-canonical encodings. */
    { "uleb-overlong-zero", { 0x80, 0x00 },       2,      0 },
    { "uleb-overlong-one",  { 0x81, 0x00 },       2,      1 },

    /* Extreme values. */
    { "uleb-u32-max", { 0xff, 0xff, 0xff, 0xff, 0x0f }, 5, UINT32_MAX },
#if UINTPTR_MAX == UINT64_MAX
    { "uleb-u64-max", { 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x01 }, 10, UINT64_MAX },
#endif
  };

  for (size_t i = 0; i < sizeof (tests) / sizeof (tests[0]); ++i)
    run_uleb_success_test (&tests[i]);
}

static void
test_sleb_success (void)
{
  static const struct sleb_success_test tests[] =
  {
    /* Sanity checks at byte boundaries. */
    { "sleb-0",             { 0x00 },             1,       0 },
    { "sleb-1",             { 0x01 },             1,       1 },
    { "sleb-minus1",        { 0x7f },             1,      -1 },
    { "sleb-plus63",        { 0x3f },             1,      63 },
    { "sleb-minus64",       { 0x40 },             1,     -64 },
    { "sleb-plus64",        { 0xc0, 0x00 },       2,      64 },
    { "sleb-minus65",       { 0xbf, 0x7f },       2,     -65 },
    { "sleb-dwarf-example", { 0x9b, 0xf1, 0x59 }, 3, -624485 },

    /* Extreme values. */
    { "sleb-int32-max", { 0xff, 0xff, 0xff, 0xff, 0x07 }, 5, INT32_MAX },
    { "sleb-int32-min", { 0x80, 0x80, 0x80, 0x80, 0x78 }, 5, INT32_MIN },
#if UINTPTR_MAX == UINT64_MAX
    { "sleb-int64-min", { 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x7f }, 10, INT64_MIN },
#endif
  };

  for (size_t i = 0; i < sizeof (tests) / sizeof (tests[0]); ++i)
    run_sleb_success_test (&tests[i]);
}

static void
test_uleb_overflow (void)
{
#if UINTPTR_MAX == UINT32_MAX
  static const struct leb_failure_test tests[] =
  {
    { "uleb-u32-overflow-plus-one", { 0x80, 0x80, 0x80, 0x80, 0x10 }, 5 },
    { "uleb-u32-overflow-large",    { 0xff, 0xff, 0xff, 0xff, 0x1f }, 5 },
  };
#else
  static const struct leb_failure_test tests[] =
  {
    { "uleb-u64-overflow",          { 0x80,0x80,0x80,0x80,0x80,0x80,0x80,0x80,0x80,0x02 },           10 },
    { "uleb-u64-overflow-highbits", { 0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0x03 },           10 },
    { "uleb-shift-overflow",        { 0x80,0x80,0x80,0x80,0x80,0x80,0x80,0x80,0x80,0x80,0x00 },      10 },
    { "uleb-unterminated",          { 0x80,0x80,0x80,0x80,0x80,0x80,0x80,0x80,0x80,0x80,0x80,0x80 }, 10 },
  };
#endif

  for (size_t i = 0; i < sizeof (tests) / sizeof (tests[0]); ++i)
    run_uleb_failure_test (&tests[i]);
}

static void
test_sleb_overflow (void)
{
#if UINTPTR_MAX == UINT32_MAX
  static const struct leb_failure_test tests[] =
  {
    { "sleb-int32-max-plus-one",  { 0x80, 0x80, 0x80, 0x80, 0x08 }, 5 },
    { "sleb-int32-min-minus-one", { 0xff, 0xff, 0xff, 0xff, 0x77 }, 5 },
  };
#else
  static const struct leb_failure_test tests[] =
  {
    { "sleb-positive-overflow", { 0x80,0x80,0x80,0x80,0x80,0x80,0x80,0x80,0x80,0x01 },           10 },
    { "sleb-negative-overflow", { 0x80,0x80,0x80,0x80,0x80,0x80,0x80,0x80,0x80,0x7e },           10 },
    { "sleb-unterminated",      { 0x80,0x80,0x80,0x80,0x80,0x80,0x80,0x80,0x80,0x80,0x80,0x80 }, 10 },
  };
#endif

  for (size_t i = 0; i < sizeof (tests) / sizeof (tests[0]); ++i)
    run_sleb_failure_test (&tests[i]);
}

int
main (void)
{
  g_as = unw_local_addr_space;
  g_ac = unw_get_accessors (g_as);

  test_uleb_success ();
  test_sleb_success ();

  test_uleb_overflow ();
  test_sleb_overflow ();

  return UNW_TEST_EXIT_PASS;
}

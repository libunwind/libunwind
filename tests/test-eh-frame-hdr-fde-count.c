#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include "unw_test.h"

/* Pull in the inline table helpers directly. */
#include "dwarf/Gfind_proc_info_i.h"

/* The fde_count field of a .eh_frame_hdr comes from the object being
   unwound, and the binary search in lookup() walks as many entries as the
   table size derived from it says are there.  eh_frame_hdr_table_size() is
   what keeps that size inside the bytes that really hold the table.  */

static void
check (const char *what, size_t got, size_t expected)
{
  UNW_TEST_ASSERT (got == expected, "%s: got %lu bytes, expected %lu\n", what,
                   (unsigned long) got, (unsigned long) expected);
}

int
main (void)
{
  const size_t e4 = sizeof (struct table_entry);
  const size_t e8 = sizeof (struct table_entry64);

  /* A count that agrees with the table is used as it is. */
  check ("exact count", eh_frame_hdr_table_size (3, e4, 3 * e4), 3 * e4);
  check ("exact count, sdata8", eh_frame_hdr_table_size (3, e8, 3 * e8),
         3 * e8);

  /* A count larger than the table is cut back to the table. */
  check ("oversized count", eh_frame_hdr_table_size (1000, e4, 3 * e4),
         3 * e4);
  check ("oversized count, sdata8", eh_frame_hdr_table_size (1000, e8, 3 * e8),
         3 * e8);

  /* A trailing partial entry is not handed out. */
  check ("partial entry", eh_frame_hdr_table_size (4, e4, 3 * e4 + 1), 3 * e4);

  /* Nothing after the header means no table at all. */
  check ("empty table", eh_frame_hdr_table_size (7, e4, 0), 0);

  /* A count whose byte size would wrap is cut back as well. */
  check ("wrapping count", eh_frame_hdr_table_size (UINT64_MAX, e4, 2 * e4),
         2 * e4);

  /* sdata8 entries are twice as wide, so half as many of them fit. */
  check ("entry width", eh_frame_hdr_table_size (8, e8, 4 * e8), 4 * e8);

  /* The size that comes back keeps the binary search inside the table. */
  {
    struct table_entry table[] = {
      { .start_ip_offset = 0x100, .fde_offset = 0xA00 },
      { .start_ip_offset = 0x200, .fde_offset = 0xB00 },
      { .start_ip_offset = 0x300, .fde_offset = 0xC00 },
    };
    size_t size = eh_frame_hdr_table_size (0xffffffff, e4, sizeof (table));
    const struct table_entry *e = lookup (table, size, 0x999);

    UNW_TEST_ASSERT (e != NULL, "lookup returned NULL\n");
    UNW_TEST_ASSERT (e == &table[2],
                     "lookup returned entry %ld, expected the last one\n",
                     (long) (e - table));
  }

  return UNW_TEST_EXIT_PASS;
}

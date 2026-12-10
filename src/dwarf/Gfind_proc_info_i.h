#ifndef dwarf_find_proc_info_i_h
#define dwarf_find_proc_info_i_h

#include <stdint.h>
#include <stddef.h>

#ifndef Debug
#define Debug(level, ...)
#endif

struct table_entry
  {
    int32_t start_ip_offset;
    int32_t fde_offset;
  };

struct table_entry64
  {
    int64_t start_ip_offset;
    int64_t fde_offset;
  };

/* Size in bytes of the binary-search table that the .eh_frame_hdr field
   FDE_COUNT describes, limited to the AVAIL bytes that hold the table.

   FDE_COUNT comes from the object being unwound, so it can name more entries
   than the segment carrying the table has room for, and multiplying it out
   can wrap.  A well formed .eh_frame_hdr is followed by exactly FDE_COUNT
   entries, so the limit only takes effect on a malformed one.  */
static inline size_t
eh_frame_hdr_table_size (uint64_t fde_count, size_t entry_size, size_t avail)
{
  uint64_t room = avail / entry_size;

  if (fde_count > room)
    {
      Debug (1, "fde_count %llu exceeds the %llu entries that fit in %llu "
             "bytes\n", (unsigned long long) fde_count,
             (unsigned long long) room, (unsigned long long) avail);
      fde_count = room;
    }

  return (size_t) fde_count * entry_size;
}

static inline const struct table_entry *
lookup (const struct table_entry *table, size_t table_size, int32_t rel_ip)
{
  size_t table_len = table_size / sizeof (struct table_entry);
  const struct table_entry *e = NULL;
  size_t lo, hi, mid;

  /* do a binary search for right entry: */
  for (lo = 0, hi = table_len; lo < hi;)
    {
      mid = (lo + hi) / 2U;
      e = table + mid;
      Debug (15, "e->start_ip_offset = %lx\n", (long) e->start_ip_offset);
      if (rel_ip < e->start_ip_offset)
        hi = mid;
      else
        lo = mid + 1U;
    }
  if (hi <= 0)
        return NULL;
  e = table + hi - 1U;
  return e;
}

static inline const struct table_entry64 *
lookup64 (const struct table_entry64 *table, size_t table_size, int64_t rel_ip)
{
  size_t table_len = table_size / sizeof (struct table_entry64);
  const struct table_entry64 *e = NULL;
  size_t lo, hi, mid;

  /* do a binary search for right entry: */
  for (lo = 0, hi = table_len; lo < hi;)
    {
      mid = (lo + hi) / 2U;
      e = table + mid;
      Debug (15, "e->start_ip_offset = %lx\n", (long) e->start_ip_offset);
      if (rel_ip < e->start_ip_offset)
        hi = mid;
      else
        lo = mid + 1U;
    }
  if (hi <= 0)
        return NULL;
  e = table + hi - 1U;
  return e;
}

#endif /* dwarf_find_proc_info_i_h */

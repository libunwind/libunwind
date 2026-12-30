#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include "unw_test.h"

#include <stdint.h>
#include <string.h>

#include <libunwind.h>

#include "compiler.h"

/* The dynamic unwind-info list that unwi_dyn_remote_find_proc_info() walks
   lives in the target, so the format of every unw_dyn_info_t on it comes
   from the target as well and decides how the rest of that structure is
   read.  UNW_INFO_FORMAT_TABLE is the one that cannot be taken at face
   value: u.ti.table_data is a pointer into the unwinder's own address space,
   so the words a target offers for it must not be read as one.

   The accessors below serve a hand-built list out of a word array rather
   than a real process, which keeps the test free of ptrace and of a second
   platform.  */

#define WSIZE           (sizeof (unw_word_t))
#define IMAGE_BASE      ((unw_word_t) 0x10000)
#define IMAGE_WORDS     32

#define PROC_START_IP   ((unw_word_t) 0x1000)
#define PROC_END_IP     ((unw_word_t) 0x2000)
#define PROC_IP         ((unw_word_t) 0x1500)
#define PROC_NAME       "dyn"

static unw_word_t image[IMAGE_WORDS];
static unw_word_t cursor;

static void
put_word (unw_word_t val)
{
  image[(cursor - IMAGE_BASE) / WSIZE] = val;
  cursor += WSIZE;
}

/* fetch32() takes the low half of the word on a little-endian target and the
   high half on a big-endian one, so put VAL in both halves; the half that is
   not the field is structure padding.  */
static void
put32 (uint32_t val)
{
  unw_word_t word = val;

  image[(cursor - IMAGE_BASE) / WSIZE] =
    word | (word << (WSIZE == 4 ? 0 : 32));
  cursor += 4;
}

/* The list head, followed by one unw_dyn_info_t covering PROC_IP.  */
static void
build_list (int32_t format)
{
  unw_word_t di = IMAGE_BASE + 2 * WSIZE;

  memset (image, 0, sizeof (image));

  cursor = IMAGE_BASE;
  put_word (0);                 /* version, generation */
  put_word (di);                /* first */

  cursor = di;
  put_word (0);                 /* next */
  put_word (0);                 /* prev */
  put_word (PROC_START_IP);
  put_word (PROC_END_IP);
  put_word (0);                 /* gp */
  put32 ((uint32_t) format);
  cursor += 4;                  /* pad */
}

static void
build_dynamic_entry (void)
{
  size_t name_ptr;

  build_list (UNW_INFO_FORMAT_DYNAMIC);

  name_ptr = (size_t) ((cursor - IMAGE_BASE) / WSIZE);
  put_word (0);                 /* u.pi.name_ptr, filled in below */
  put_word (0);                 /* u.pi.handler */
  put32 (0);                    /* u.pi.flags */
  cursor += 4;                  /* u.pi.pad0 */
  put_word (0);                 /* u.pi.regions: none */

  image[name_ptr] = cursor;
  memcpy (&image[(cursor - IMAGE_BASE) / WSIZE], PROC_NAME,
          sizeof (PROC_NAME));
}

#if !UNW_TARGET_IA64

/* Enough words for the struct unw_debug_frame_list the table would be read
   as.  */
# define TABLE_WORDS    7

/* Nothing is mapped this low, so a dereference faults instead of quietly
   reading something else.  It also passes for an index_size of one table
   entry, which is what gets it dereferenced.  */
# define BAD_POINTER    ((unw_word_t) 8)

static void
build_table_entry (void)
{
  int i;

  build_list (UNW_INFO_FORMAT_TABLE);

  put_word (0);                 /* u.ti.name_ptr */
  put_word (0);                 /* u.ti.segbase */
  put_word (TABLE_WORDS);       /* u.ti.table_len, counted in words */

  for (i = 0; i < TABLE_WORDS; ++i)
    put_word (BAD_POINTER);
}

/* ia64 is the one target whose search routine reads u.ti.table_data as the
   local copy intern_array() makes of the target's table, so the format stays
   usable there.  Everywhere else the words above are read as a struct
   unw_debug_frame_list and BAD_POINTER comes back out of it as a pointer to
   walk: once with the table interned, and once with u.ti still as it was
   allocated.  */
static void
check_table_format_is_refused (unw_addr_space_t as)
{
  unw_proc_info_t pi;
  unw_word_t off;
  char name[64];
  int ret;

  build_table_entry ();

  ret = unw_get_proc_name_by_ip (as, PROC_IP, name, sizeof (name), &off, NULL);
  UNW_TEST_ASSERT (ret < 0, "unw_get_proc_name_by_ip() returned %d for a "
                   "table that cannot be the target's\n", ret);

  ret = unw_get_proc_info_by_ip (as, PROC_IP, &pi, NULL);
  UNW_TEST_ASSERT (ret < 0, "unw_get_proc_info_by_ip() returned %d for a "
                   "table that cannot be the target's\n", ret);
}

#endif /* !UNW_TARGET_IA64 */

static int
access_mem (unw_addr_space_t as UNUSED, unw_word_t addr, unw_word_t *valp,
            int write, void *arg UNUSED)
{
  unw_word_t i;

  if (write || addr < IMAGE_BASE || (addr % WSIZE) != 0)
    return -UNW_EINVAL;

  i = (addr - IMAGE_BASE) / WSIZE;
  if (i >= IMAGE_WORDS)
    return -UNW_EINVAL;

  *valp = image[i];
  return 0;
}

static int
get_dyn_info_list_addr (unw_addr_space_t as UNUSED, unw_word_t *dilap,
                        void *arg UNUSED)
{
  *dilap = IMAGE_BASE;
  return 0;
}

static int
find_proc_info (unw_addr_space_t as UNUSED, unw_word_t ip UNUSED,
                unw_proc_info_t *pi UNUSED, int need_unwind_info UNUSED,
                void *arg UNUSED)
{
  return -UNW_ENOINFO;
}

static void
put_unwind_info (unw_addr_space_t as UNUSED, unw_proc_info_t *pi UNUSED,
                 void *arg UNUSED)
{
}

static int
access_reg (unw_addr_space_t as UNUSED, unw_regnum_t regnum UNUSED,
            unw_word_t *valp, int write, void *arg UNUSED)
{
  if (write)
    return -UNW_EINVAL;

  *valp = 0;
  return 0;
}

static int
access_fpreg (unw_addr_space_t as UNUSED, unw_regnum_t regnum UNUSED,
              unw_fpreg_t *valp, int write, void *arg UNUSED)
{
  if (write)
    return -UNW_EINVAL;

  memset (valp, 0, sizeof (*valp));
  return 0;
}

static int
resume (unw_addr_space_t as UNUSED, unw_cursor_t *c UNUSED, void *arg UNUSED)
{
  return -UNW_EINVAL;
}

static int
get_proc_name (unw_addr_space_t as UNUSED, unw_word_t ip UNUSED,
               char *buf UNUSED, size_t buf_len UNUSED,
               unw_word_t *offp UNUSED, void *arg UNUSED)
{
  return -UNW_ENOINFO;
}

int
main (void)
{
  unw_accessors_t acc;
  unw_addr_space_t as;
  unw_word_t off;
  char name[64];
  int ret;

  memset (&acc, 0, sizeof (acc));
  acc.find_proc_info = find_proc_info;
  acc.put_unwind_info = put_unwind_info;
  acc.get_dyn_info_list_addr = get_dyn_info_list_addr;
  acc.access_mem = access_mem;
  acc.access_reg = access_reg;
  acc.access_fpreg = access_fpreg;
  acc.resume = resume;
  acc.get_proc_name = get_proc_name;

  as = unw_create_addr_space (&acc, 0);
  UNW_TEST_ASSERT (as != NULL, "unw_create_addr_space() failed\n");

  /* A procedure the target describes in its own terms still resolves.  */
  build_dynamic_entry ();
  name[0] = '\0';
  ret = unw_get_proc_name_by_ip (as, PROC_IP, name, sizeof (name), &off, NULL);
  UNW_TEST_ASSERT (ret == 0, "unw_get_proc_name_by_ip() returned %d for a "
                   "proc-info entry\n", ret);
  UNW_TEST_ASSERT (strcmp (name, PROC_NAME) == 0,
                   "got procedure name \"%s\", expected \"%s\"\n", name,
                   PROC_NAME);

#if !UNW_TARGET_IA64
  check_table_format_is_refused (as);
#endif

  unw_destroy_addr_space (as);
  return UNW_TEST_EXIT_PASS;
}

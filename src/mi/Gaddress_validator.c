/*
 * Contributed by Stephen M. Webb <stephen.webb@bregmasoft.ca>
 *
 * This file is part of libunwind, a platform-independent unwind library.
 *
 * Permission is hereby granted, free of charge, to any person obtaining
 * a copy of this software and associated documentation files (the
 * "Software"), to deal in the Software without restriction, including
 * without limitation the rights to use, copy, modify, merge, publish,
 * distribute, sublicense, and/or sell copies of the Software, and to
 * permit persons to whom the Software is furnished to do so, subject to
 * the following conditions:
 *
 * The above copyright notice and this permission notice shall be
 * included in all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,
 * EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF
 * MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND
 * NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE
 * LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION
 * OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION
 * WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
 */
#include "libunwind_i.h"


#ifdef UNW_REMOTE_ONLY
bool
unw_address_is_valid(UNUSED unw_word_t addr, UNUSED size_t len)
{
  Debug(1, "remote-only invoked\n");
  return false;
}

#else /* !UNW_REMOTE_ONLY */

/* Each check uses a private pipe, closed before returning: no descriptors leak
 * or are shared between threads, the reader cannot disappear unless another
 * thread wrongly closes it (see _write_validate()), and reused application
 * descriptors are never written.  pipe2(), write() and
 * close() are async-signal-safe and avoid socket syscalls that seccomp may block. */
static int
_open_pipe (int fds[2])
{
#ifdef HAVE_PIPE2
  return pipe2 (fds, O_CLOEXEC);
#else
  if (pipe (fds) < 0)
    return -1;
  /* Racy against a concurrent fork+exec, which may briefly inherit them. */
  fcntl (fds[0], F_SETFD, FD_CLOEXEC);
  fcntl (fds[1], F_SETFD, FD_CLOEXEC);
  return 0;
#endif
}


/* Write one byte from addr into a fresh pipe.  Return 1 if the write
   succeeded, 0 if it failed with EFAULT, and -1 if the probe could not be
   made at all.  */
static int
_write_probe (unw_word_t addr)
{
  int fds[2];
  long ret;
  int err;

  if (_open_pipe (fds) != 0)
    {
      Debug (1, "pipe failed: errno=%d\n", errno);
      return -1;
    }

  do
    {
#ifdef HAVE_SYS_SYSCALL_H
      /* Raw syscall: ASAN would flag the deliberately probed address. */
      ret = syscall (SYS_write, fds[1], addr, 1);
#else
      ret = write (fds[1], (void *)addr, 1);
#endif
    }
  while (ret < 0 && errno == EINTR);
  err = errno;

  close (fds[0]);
  close (fds[1]);

  if (ret > 0)
    return 1;
  if (ret < 0 && err == EFAULT)
    return 0;
  Debug (1, "write(%#lx) failed: ret=%ld errno=%d\n", (long) addr, ret, err);
  return -1;
}


/* Return whether addr is readable by writing one byte from it into a pipe.

   Only EFAULT means the address is unreadable.  Any other failure means the
   byte was never read: for example the write fails with EPIPE when another
   thread closes the read end of our pipe by mistake (a double close() of a
   descriptor number it no longer owns), or pipe() fails with EMFILE.  Retry
   those with a fresh pipe a few times before giving up, so that a fault
   elsewhere in the process does not make a valid address look invalid.  */
static bool
_write_validate (unw_word_t addr)
{
  enum { MAX_PROBES = 3 };
  int i, ret = -1;

  for (i = 0; i < MAX_PROBES && ret < 0; i++)
    ret = _write_probe (addr);

  return ret > 0;
}


/* Cache of already validated addresses */
enum { NLGA = 4 };

#if defined(HAVE___CACHE_PER_THREAD) && HAVE___CACHE_PER_THREAD
// thread-local variant
static thread_local unw_word_t last_good_addr[NLGA];
static thread_local int lga_victim;


static bool
_is_cached_valid_mem(unw_word_t page_addr)
{
  int i;
  for (i = 0; i < NLGA; i++)
    {
      if (page_addr == last_good_addr[i])
        return true;
    }
  return false;
}


static void
_cache_valid_mem(unw_word_t page_addr)
{
  int i, victim;
  victim = lga_victim;
  for (i = 0; i < NLGA; i++)
    {
      if (last_good_addr[victim] == 0)
        {
          last_good_addr[victim] = page_addr;
          return;
        }
      victim = (victim + 1) % NLGA;
    }

  /* All slots full. Evict the victim. */
  last_good_addr[victim] = page_addr;
  victim = (victim + 1) % NLGA;
  lga_victim = victim;
}

#else
// global, thread safe variant
static _Atomic unw_word_t last_good_addr[NLGA];
static _Atomic int lga_victim;


static bool
_is_cached_valid_mem(unw_word_t page_addr)
{
  int i;
  for (i = 0; i < NLGA; i++)
    {
      if (page_addr == atomic_load(&last_good_addr[i]))
        return true;
    }
  return false;
}


/**
 * Adds a known-valid page address to the cache.
 *
 * This implementation is racy as all get-out but the worst case is that cached
 * address get lost, forcing extra unnecessary validation checks.  All of the
 * atomic operations don't matter because of TOCTOU races.
 */
static void
_cache_valid_mem(unw_word_t page_addr)
{
  unw_word_t zero = 0;
  int victim = atomic_load(&lga_victim);
  for (int i = 0; i < NLGA; i++)
    {
      if (atomic_compare_exchange_strong(&last_good_addr[victim], &zero, page_addr))
        {
          return;
        }
      victim = (victim + 1) % NLGA;
    }

  /* All slots full. Evict the victim. */
  atomic_store(&last_good_addr[victim], page_addr);
  victim = (victim + 1) % NLGA;
  atomic_store(&lga_victim, victim);
}
#endif


/**
 * Validate an address is readable
 * @param[in]  addr The (starting) address of the memory range to validate
 * @param[in]  len  The size of the memory range to validate in bytes
 *
 * Validates the memory range from @p addr to (@p addr + @p len - 1) is
 * readable.  Since the granularity of memory readability is the page, only one
 * byte needs to be validated per page for each page starting at @p addr and
 * encompassing @p len bytes. Only the starting address of the memory range and
 * the first address of each additional page is checked.
 *
 * @returns true if the memory is readable, false otherwise.
 */
bool
unw_address_is_valid(unw_word_t addr, size_t len)
{
  if (len == 0)
    return true;

  /*
   * Find the starting address of the page containing the start of the range.
   */
  unw_word_t start_page_addr = unw_page_start (addr);

  /*
   * Bounds check on bottom of memory: first page is always deemed inaccessible.
   * This is potentially incorrect on an embedded system, especially one running
   * on bare metal with no VMM, but the check has always been here and no one
   * has complained.
   */
  if (start_page_addr == 0)
    return false;

  /*
   * Bounds check on top of memory. Unsigned wraparound could be hazardous.
   */
  if (addr > (UNW_WORD_MAX - len - unw_page_size))
    return false;

  /*
   * Find the starting address of the page containing the end of the range.
   */
  unw_word_t end_page_addr = unw_page_start (addr + (len - 1)) + unw_page_size;

  /*
   * Step through each page and check if the first address in each is readable.
   * The first non-readable page encountered means none of them in the given
   * range can be considered readable.
   */
  for (unw_word_t page_addr = start_page_addr;
       page_addr < end_page_addr;
       page_addr += unw_page_size)
    {
      if (!_is_cached_valid_mem(page_addr))
        {
          /* Check 'addr' in first page to avoid uninitialized memory access. */
          if (!_write_validate ((page_addr == start_page_addr) ? addr : page_addr))
            {
              Debug(1, "returning false\n");
              return false;
            }
          _cache_valid_mem(page_addr);
        }
    }

  return true;
}

#endif /* !UNW_REMOTE_ONLY */

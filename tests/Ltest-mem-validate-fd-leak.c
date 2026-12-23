/* libunwind - a platform-independent unwind library
   Copyright (C) 2026 Canonical Ltd.
	Contributed by Nicolás Rincón <nicolas.ballesteros@canonical.com>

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

/* Threads that unwind and then exit must not leave descriptors behind
   (https://github.com/libunwind/libunwind/issues/1119).  */

#define UNW_LOCAL_ONLY
#include <libunwind.h>
#include "unw_test.h"

#include <fcntl.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <unistd.h>

enum { ROUNDS = 20, THREADS = 16, MAX_GROWTH = 8 };

static atomic_int failed;

static void *
worker (void *arg)
{
  unw_context_t uc;
  unw_cursor_t c;
  int ret;

  unw_getcontext (&uc);
  if (unw_init_local (&c, &uc) < 0)
    failed++;
  else
    {
      while ((ret = unw_step (&c)) > 0)
        ;
      if (ret < 0)
        failed++;
    }
  return arg;
}

/* The lowest free descriptor; it rises if lower ones were leaked.  */
static int
lowest_free_fd (void)
{
  int fd = open ("/dev/null", O_RDONLY);

  UNW_TEST_ASSERT (fd >= 0, "open(/dev/null) failed\n");
  close (fd);
  return fd;
}

int
main (void)
{
  int before = lowest_free_fd ();
  int after;

  /* Concurrent threads have distinct stacks, so each one validates
     addresses the shared cache has not seen.  */
  for (int round = 0; round < ROUNDS; round++)
    {
      pthread_t t[THREADS];

      for (int i = 0; i < THREADS; i++)
        UNW_TEST_ASSERT (pthread_create (&t[i], NULL, worker, NULL) == 0,
                         "pthread_create failed\n");
      for (int i = 0; i < THREADS; i++)
        pthread_join (t[i], NULL);
    }

  after = lowest_free_fd ();
  printf ("lowest free fd: %d before, %d after %d exited threads; "
          "failed unwinds: %d\n", before, after, ROUNDS * THREADS,
          (int) failed);
  UNW_TEST_ASSERT (after - before <= MAX_GROWTH,
                   "descriptors leaked by exited threads\n");
  UNW_TEST_ASSERT (failed == 0, "%d unwinds failed\n", (int) failed);
  return UNW_TEST_EXIT_PASS;
}

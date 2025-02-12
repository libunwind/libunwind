/*
 * Verify that unwinding from a signal handler works when variable width
 * SVE registers are pushed onto the stack
 */

#if defined(__ARM_FEATURE_SVE) && defined(__ARM_FEATURE_SVE_VECTOR_OPERATORS)

# include <arm_sve.h>
# include <signal.h>
# include <stdbool.h>
# include <stdlib.h>
# include <string.h>
# include <time.h>
# include <unistd.h>

# include "libunwind.h"

# define UNW_TEST_SIGNAL_FRAME "signal_frame"

# if defined(__linux__)
#  include <sys/auxv.h>

#  define UNW_TEST_KILL_SYSCALL "kill"

/**
 * Probe for SVE support in the host Linux kernel.
 */
static bool
sve_is_enabled (void)
{
  return (getauxval (AT_HWCAP) & HWCAP_SVE) ? true : false;
}

# elif defined(__QNX__)
#  include <sys/syspage.h>

#  define UNW_TEST_KILL_SYSCALL "SignalKill"

/**
 * Probe for SVE support in the host QNX OS kernel.
 */
static bool
sve_is_enabled (void)
{
  return SYSPAGE_ENTRY (cpuinfo)->flags & AARCH64_CPU_FLAG_SVE;
}
# else

#  define UNW_TEST_KILL_SYSCALL "kill"

/**
 * Assume there is no SVE suppoirt in the host kernel.
 */
static bool
sve_is_enabled (void)
{
  return false;
}
# endif

bool    verbose = false;

int64_t z[100];

static void
signal_handler (int signum)
{
  unw_cursor_t cursor;
  unw_context_t context;

  /*
   * This is the sequencce of calls expected in the call stack.
   */
  static const char *  expected[] = {
    UNW_TEST_SIGNAL_FRAME, UNW_TEST_KILL_SYSCALL, "sum", "square", "main",
  };
  static size_t expected_call_stack_size = sizeof (expected) / sizeof (expected[0]);

  unw_getcontext(&context);
  unw_init_local(&cursor, &context);

  size_t depth = 0;
  while (depth < expected_call_stack_size)
    {
      unw_word_t pc;
      int        unw_rc = unw_step (&cursor);
      if (unw_rc == 0)
        {
            break;
        }
	  UNW_TEST_ASSERT(unw_rc > 0, "Frame %zu:  unw_step error: %d\n", depth, unw_rc);

      unw_rc = unw_get_reg (&cursor, UNW_REG_IP, &pc);
	  UNW_TEST_ASSERT(unw_rc == 0 || pc == 0, "Frame %zu: unw_get_reg error: %d\n", depth, unw_rc);

      char sym[256];
      unw_rc = unw_is_signal_frame (&cursor);
	  UNW_TEST_ASSERT(unw_rc >= 0, "Frame: %zu  unw_is_signal_frame error: %d\n", depth, unw_rc);
      if (unw_rc > 0)
        {
          strcpy(sym, "signal_frame");
        }
      else
        {
          unw_word_t offset;
          unw_rc = unw_get_proc_name (&cursor, sym, sizeof (sym), &offset);
	      UNW_TEST_ASSERT(unw_rc == 0, "Frame %zu: unw_get_proc_name error: %d\n", depth, unw_rc);
        }

	  UNW_TEST_ASSERT(strcmp (sym, expected[depth]) == 0,
	  				  "Frame %zu: expected '%s' but found '%s'\n", depth, expected[depth], sym);

      ++depth;
    }
  UNW_TEST_ASSERT(depth == expected_call_stack_size,
  				  "expected %zu frames but found %zu\n", expected_call_stack_size, depth);

  exit(0); /* PASS */
}

static int64_t
sum (svint64_t z0)
{
  int64_t ret = svaddv_s64(svptrue_b64(), z0);
  kill (getpid (), SIGUSR1);
  return ret;
}

static int64_t
square (svint64_t z0)
{
  int64_t res = 0;
  for (int i = 0; i < 100; ++i)
    {
      z0 = svmul_s64_z(svptrue_b64(), z0, z0);
      res += sum(z0);
    }
  return res;
}

int main()
{
  signal(SIGUSR1, signal_handler);
  for (unsigned int i = 0; i < sizeof(z) / sizeof(z[0]); ++i)
    z[i] = rand();

  svint64_t z0 = svld1(svptrue_b64(), &z[0]);
  square(z0);

  /*
   * Shouldn't get here, exit is called from signal handler
   */
  printf("Signal handler wasn't called\n");
  return -1;
}

#else /* !__ARM_FEATURE_SVE */
int
main ()
{
  return 77; /* SKIP */
}
#endif

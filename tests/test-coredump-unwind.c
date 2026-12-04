/*
 * Example program for unwinding core dumps.
 *
 * Compile a-la:
 * gcc -Os -Wall \
 *    -Wl,--start-group \
 *        -lunwind -lunwind-x86 -lunwind-coredump \
 *        example-core-unwind.c \
 *    -Wl,--end-group \
 *    -oexample-core-unwind
 *
 * Run:
 * eu-unstrip -n --core COREDUMP
 *   figure out which virtual addresses in COREDUMP correspond to which mapped executable files
 *   (binary and libraries), then supply them like this:
 * ./example-core-unwind COREDUMP 0x400000:/bin/crashed_program 0x3458600000:/lib/libc.so.6 [...]
 *
 * Note: Program eu-unstrip is part of elfutils, virtual addresses of shared
 * libraries can be determined by ldd (at least on linux).
 */

#include <errno.h>
#include <inttypes.h>
#include <limits.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ucontext.h>
#include <unistd.h>

#include "compiler.h"
#include <libunwind-coredump.h>

/* Utility logging functions */

enum {
    LOGMODE_NONE = 0,
    LOGMODE_STDIO = (1 << 0),
};
const char *msg_prefix = "";
const char *msg_eol = "\n";
int logmode = LOGMODE_STDIO;
int xfunc_error_retval = EXIT_FAILURE;

void xfunc_die(void)
{
  exit(xfunc_error_retval);
}

static void verror_msg_helper(const char *s,
                              va_list p,
                              const char* strerr,
                              int flags)
{
  char *msg;
  int prefix_len, strerr_len, msgeol_len, used;

  if (!logmode)
    return;

  used = vasprintf(&msg, s, p);
  if (used < 0)
    return;

  /* This is ugly and costs +60 bytes compared to multiple
   * fprintf's, but is guaranteed to do a single write.
   * This is needed for e.g. when multiple children
   * can produce log messages simultaneously. */

  prefix_len = msg_prefix[0] ? strlen(msg_prefix) + 2 : 0;
  strerr_len = strerr ? strlen(strerr) : 0;
  msgeol_len = strlen(msg_eol);
  /* +3 is for ": " before strerr and for terminating NUL */
  char *msg1 = (char*) realloc(msg, prefix_len + used + strerr_len + msgeol_len + 3);
  if (!msg1)
    {
      free(msg);
      return;
    }
  msg = msg1;
  /* TODO: maybe use writev instead of memmoving? Need full_writev? */
  if (prefix_len)
    {
      char *p;
      memmove(msg + prefix_len, msg, used);
      used += prefix_len;
      p = stpcpy(msg, msg_prefix);
      p[0] = ':';
      p[1] = ' ';
    }
  if (strerr)
    {
      if (s[0])
        {
          msg[used++] = ':';
          msg[used++] = ' ';
        }
      strcpy(&msg[used], strerr);
      used += strerr_len;
    }
  strcpy(&msg[used], msg_eol);

  if (flags & LOGMODE_STDIO)
    {
      fflush(stdout);
      ssize_t written UNUSED = write(STDERR_FILENO, msg, used + msgeol_len);
    }
  msg[used] = '\0'; /* remove msg_eol (usually "\n") */
  free(msg);
}

void log_msg(const char *s, ...)
{
  va_list p;
  va_start(p, s);
  verror_msg_helper(s, p, NULL, logmode);
  va_end(p);
}
/* It's a macro, not function, since it collides with log() from math.h */
#undef log
#define log(...) log_msg(__VA_ARGS__)

void error_msg_and_die(const char *s, ...)
{
  va_list p;
  va_start(p, s);
  verror_msg_helper(s, p, NULL, logmode);
  va_end(p);
  xfunc_die();
}

/* End of utility logging functions */


/* A zero-capacity filename buffer must not be written, not even with a
 * terminator.  The byte in front of the passed buffer catches a write at
 * index -1. */
static void
check_empty_filename_buffer(unw_addr_space_t as, unw_cursor_t *c,
                            struct UCD_info *ui)
{
  char buf[2] = { 'x', 'y' };
  char filename[PATH_MAX];
  unw_word_t ip, off;
  int ret, expected;

  if (unw_get_reg(c, UNW_REG_IP, &ip) < 0)
    error_msg_and_die("unw_get_reg(UNW_REG_IP) failed");
  ret = _UCD_get_elf_filename(as, ip, filename, sizeof(filename), &off, ui);
  if (ret != 0 && ret != -UNW_ENOINFO && ret != -UNW_ENOMEM)
    error_msg_and_die("FAILURE: filename lookup returned %d", ret);
  /* A known filename must report truncation for a zero-capacity buffer. */
  expected = ret == -UNW_ENOINFO ? -UNW_ENOINFO : -UNW_ENOMEM;

  ret = _UCD_get_elf_filename(as, ip, buf + 1, 0, &off, ui);
  if (buf[0] != 'x' || buf[1] != 'y')
    error_msg_and_die("FAILURE: _UCD_get_elf_filename() wrote to an empty "
                      "buffer");
  if (ret != expected)
    error_msg_and_die("FAILURE: empty-buffer lookup returned %d, expected %d",
                      ret, expected);
}

#if defined(UNW_TARGET_X86_64) && (defined(__linux__) || defined(__FreeBSD__))
/* crasher faults with 0x0808080808080808 in r8, 0x0909090909090909 in r9,
 * 0x1010101010101010 in r10 and so on up to r15. */
static void
check_x86_64_registers(unw_cursor_t *c)
{
  static const unw_regnum_t regs[] = {
    UNW_X86_64_R8, UNW_X86_64_R9, UNW_X86_64_R10, UNW_X86_64_R11,
    UNW_X86_64_R12, UNW_X86_64_R13, UNW_X86_64_R14, UNW_X86_64_R15,
  };
  static const uint64_t expected[] = {
    UINT64_C(0x0808080808080808), UINT64_C(0x0909090909090909),
    UINT64_C(0x1010101010101010), UINT64_C(0x1111111111111111),
    UINT64_C(0x1212121212121212), UINT64_C(0x1313131313131313),
    UINT64_C(0x1414141414141414), UINT64_C(0x1515151515151515),
  };
  unsigned i;

  for (i = 0; i < sizeof(regs) / sizeof(regs[0]); i++)
    {
      unw_word_t val = 0;
      int ret = unw_get_reg(c, regs[i], &val);

      if (ret < 0 || val != expected[i])
        error_msg_and_die("FAILURE: r%u is 0x%" PRIx64 " (ret=%d), "
                          "expected 0x%" PRIx64,
                          i + 8, (uint64_t) val, ret, expected[i]);
    }
}
#endif

#if defined(UNW_TARGET_S390X) && defined(__linux__)
/* UNW_S390X_F0..F15 sit between R15 and IP in s390x_regnum_t and must be
 * rejected by _UCD_access_reg(), not mapped to pr_reg[0]. */
static void
check_s390x_registers(unw_addr_space_t as, struct UCD_info *ui)
{
  int reg;

  for (reg = UNW_S390X_F0; reg <= UNW_S390X_F15; reg++)
    {
      unw_word_t val = 0;
      int ret = _UCD_access_reg(as, reg, &val, 0, ui);

      if (ret != -UNW_EINVAL)
        error_msg_and_die("FAILURE: _UCD_access_reg(%d) returned %d, "
                          "expected %d", reg, ret, -UNW_EINVAL);
    }
}
#endif

int
main(int argc UNUSED, char **argv)
{
  unw_addr_space_t as;
  struct UCD_info *ui;
  unw_cursor_t c;
  int ret;

#define TEST_FRAMES 4
#define TEST_NAME_LEN 32
  int testcase = 0;
  int test_cur = 0;
  long test_start_ips[TEST_FRAMES];
  char test_names[TEST_FRAMES][TEST_NAME_LEN];

  const char *progname = strrchr(argv[0], '/');
  if (progname)
    progname++;
  else
    progname = argv[0];

  if (!argv[1])
    error_msg_and_die("Usage: %s COREDUMP [VADDR:OFFSET:BINARY_FILE]...", progname);

  msg_prefix = progname;

  as = unw_create_addr_space(&_UCD_accessors, 0);
  if (!as)
    error_msg_and_die("unw_create_addr_space() failed");

  ui = _UCD_create(argv[1]);
  if (!ui)
    error_msg_and_die("_UCD_create('%s') failed", argv[1]);
  ret = unw_init_remote(&c, as, ui);
  if (ret < 0)
    error_msg_and_die("unw_init_remote() failed: ret=%d\n", ret);

  argv += 2;

  /* Enable checks for the crasher test program? */
  if (*argv && !strcmp(*argv, "-testcase"))
  {
    testcase = 1;
    logmode = LOGMODE_NONE;
    argv++;
  }

  /* Register backing files supplied as VADDR:OFFSET:PATH arguments.
   * Needed when the core lacks NT_FILE notes (e.g. QEMU user-mode cores). */
  while (*argv)
    {
      char *end;
      unsigned long vaddr = strtoul(*argv, &end, 0);
      if (*end == ':')
        {
          unsigned long mapoff = strtoul(end + 1, &end, 0);
          if (*end == ':')
            _UCD_add_backing_file_at_vaddr(ui, vaddr, mapoff, end + 1);
        }
      argv++;
    }

  if (testcase)
    check_empty_filename_buffer(as, &c, ui);
#if defined(UNW_TARGET_X86_64) && (defined(__linux__) || defined(__FreeBSD__))
  if (testcase)
    check_x86_64_registers(&c);
#endif
#if defined(UNW_TARGET_S390X) && defined(__linux__)
  if (testcase)
    check_s390x_registers(as, ui);
#endif

  for (;;)
    {
      unw_word_t ip;
      ret = unw_get_reg(&c, UNW_REG_IP, &ip);
      if (ret < 0)
        error_msg_and_die("unw_get_reg(UNW_REG_IP) failed: ret=%d\n", ret);

      unw_proc_info_t pi;
      ret = unw_get_proc_info(&c, &pi);
      if (ret < 0)
        {
          /* No FDE for this frame — treat as end of stack (e.g. _start on
           * arches where glibc doesn't terminate the DWARF chain). */
          log("unw_get_proc_info(ip=0x%lx) failed: ret=%d, stopping\n", (long) ip, ret);
          break;
        }

      if (!testcase)
        {
          char proc_name[128];
          unw_word_t off;
          unw_get_proc_name(&c, proc_name, sizeof(proc_name), &off);

          printf("\tip=0x%08lx proc=%08lx-%08lx handler=0x%08lx lsda=0x%08lx %s\n",
                 (long) ip,
                 (long) pi.start_ip, (long) pi.end_ip,
                 (long) pi.handler, (long) pi.lsda, proc_name);

          char filename[PATH_MAX];
          unw_word_t file_offset;
          ret = unw_get_elf_filename (&c, filename, sizeof (filename), &file_offset);
          if (ret == UNW_ESUCCESS)
              printf ("\t[%s+0x%lx]\n", filename, (long) file_offset);
        }

      if (testcase && test_cur < TEST_FRAMES)
        {
           unw_word_t off;

           test_start_ips[test_cur] = (long) pi.start_ip;
           if (unw_get_proc_name(&c, test_names[test_cur], sizeof(test_names[0]), &off) != 0)
           {
             test_names[test_cur][0] = '\0';
           }
           test_cur++;
        }

      log("step");
      ret = unw_step(&c);
      log("step done:%d", ret);
      if (ret < 0)
    	error_msg_and_die("FAILURE: unw_step() returned %d", ret);
      if (ret == 0)
        break;
    }
  log("stepping ended");

  /* Check that the second and third frames are equal, but distinct of the
   * others */
  if (testcase &&
       (test_cur != 4
       || test_start_ips[1] != test_start_ips[2]
       || test_start_ips[0] == test_start_ips[1]
       || test_start_ips[2] == test_start_ips[3]
       )
     )
    {
      fprintf(stderr, "FAILURE: start IPs incorrect\n");
      return -1;
    }

  if (testcase &&
       (  strcmp(test_names[0], "a")
       || strcmp(test_names[1], "b")
       || strcmp(test_names[2], "b")
       || strcmp(test_names[3], "main")
       )
     )
    {
      fprintf(stderr, "FAILURE: procedure names are missing/incorrect\n");
      return -1;
    }

  _UCD_destroy(ui);
  unw_destroy_addr_space(as);

  return 0;
}

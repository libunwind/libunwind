/* This program should crash and produce coredump */

#include "compiler.h"

#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <unistd.h>
#ifdef __FreeBSD__
#include <sys/types.h>
#include <sys/sysctl.h>
#include <sys/user.h>
#endif

#if defined(__linux__)
void write_maps(char *fname)
{
    char buf[512], path[128];
    char exec;
    uintmax_t addr, offset;
    FILE *maps = fopen("/proc/self/maps", "r");
    FILE *out = fopen(fname, "w");

    if (!maps || !out)
        exit(EXIT_FAILURE);

    while (fgets(buf, sizeof(buf), maps))
    {
        if (sscanf(buf, "%jx-%*x %*c%*c%c%*c %jx %*s %*d /%126[^\n]", &addr, &exec, &offset, path+1) != 4)
            continue;

        if (exec != 'x')
            continue;

        path[0] = '/';
        fprintf(out, "0x%jx:0x%jx:%s ", addr, offset, path);
    }
    fprintf(out, "\n");

    fclose(out);
    fclose(maps);
}
#elif defined(__FreeBSD__)
void
write_maps(char *fname)
{
    FILE *out;
    char *buf, *bp, *eb;
    struct kinfo_vmentry *kv;
    int mib[4], error;
    size_t len;

    out = fopen(fname, "w");
    if (out == NULL)
        exit(EXIT_FAILURE);

    len = 0;
    mib[0] = CTL_KERN;
    mib[1] = KERN_PROC;
    mib[2] = KERN_PROC_VMMAP;
    mib[3] = getpid();
    error = sysctl(mib, 4, NULL, &len, NULL, 0);
    if (error == -1)
	exit(EXIT_FAILURE);
    len = len * 4 / 3;
    buf = malloc(len);
    if (buf == NULL)
	exit(EXIT_FAILURE);
    error = sysctl(mib, 4, buf, &len, NULL, 0);
    if (error == -1)
	    exit(EXIT_FAILURE);

    for (bp = buf, eb = buf + len; bp < eb; bp += kv->kve_structsize) {
        kv = (struct kinfo_vmentry *)(uintptr_t)bp;
	if (kv->kve_type == KVME_TYPE_VNODE &&
	  (kv->kve_protection & KVME_PROT_EXEC) != 0) {
	    fprintf(out, "0x%jx:0x%jx:%s ", kv->kve_start, kv->kve_offset,
		kv->kve_path);
	}
    }

    fprintf(out, "\n");
    fclose(out);
    free(buf);
}
#else
#error Port me
#endif

#ifdef __GNUC__
#ifndef __clang__
// Gcc >= 8 became too good at inlining alias c into b when using -O2 or -O3,
// so force -O1 in all cases, otherwise a frame will be missing in the tests.
#pragma GCC optimize "-O1"
#endif
int c(int x) NOINLINE ALIAS(b);
#define compiler_barrier() __asm__ __volatile__ ("");
#else
int c(int x);
#define compiler_barrier()
#endif

int NOINLINE a(void)
{
#if defined(__x86_64__) && (defined(__linux__) || defined(__FreeBSD__))
  /* Fault with distinct values in r8-r15 so the core reader can check that
   * each register comes from its own slot (see test-coredump-unwind.c). */
  __asm__ __volatile__ (
      "movabs $0x0808080808080808, %%r8\n\t"
      "movabs $0x0909090909090909, %%r9\n\t"
      "movabs $0x1010101010101010, %%r10\n\t"
      "movabs $0x1111111111111111, %%r11\n\t"
      "movabs $0x1212121212121212, %%r12\n\t"
      "movabs $0x1313131313131313, %%r13\n\t"
      "movabs $0x1414141414141414, %%r14\n\t"
      "movabs $0x1515151515151515, %%r15\n\t"
      "movl $1, 32\n\t"
      ::: "r8", "r9", "r10", "r11", "r12", "r13", "r14", "r15", "memory");
#endif
  *(volatile int *)32 = 1;
  return 1;
}

int NOINLINE b(int x)
{
  int r;
#ifdef CRASHER_REALIGN
  /* Realign the stack with a variable size frame, which gcc describes with
     DWARF expressions (DW_CFA_def_cfa_expression, DW_CFA_expression).  */
  char buf[64] __attribute__((aligned (64)));
  char *p = __builtin_alloca (x + 1);

  buf[0] = p[0] = (char) x;
  __asm__ __volatile__ ("" : : "r" (buf), "r" (p) : "memory");
#endif

  compiler_barrier();

  if (x)
    r = a();
  else
    r = c(1);
  return r + 1;
}

int
main (int argc, char **argv)
{
  if (argc > 1)
      write_maps(argv[1]);
  b(0);
  return 0;
}


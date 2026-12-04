/* libunwind - a platform-independent unwind library
   Copyright (C) 2012 Tommi Rantala <tt.rantala@gmail.com>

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

#include <stddef.h>

#include "_UCD_internal.h"

#if defined(UNW_TARGET_PPC32) || defined(UNW_TARGET_PPC64) || defined(UNW_TARGET_HPPA) || defined(UNW_TARGET_ALPHA)
# include <asm/ptrace.h>
#endif
#if defined(UNW_TARGET_IA64)
# include "tdep-ia64/rse.h"
#endif

int
_UCD_access_reg (unw_addr_space_t  as UNUSED,
                 unw_regnum_t      regnum,
                 unw_word_t       *valp,
                 int               write,
                 void             *arg)
{
  struct UCD_info *ui = arg;

  if (write)
    {
      Debug(0, "write is not supported\n");
      return -UNW_EINVAL;
    }

  if (regnum < 0)
    goto badreg;

#if defined(UNW_TARGET_AARCH64)
  /* pr_reg holds X0-X30, SP, PC and PSTATE only.  */
  if (regnum > UNW_AARCH64_PSTATE)
    goto badreg;
#elif defined(UNW_TARGET_ARM)
  if (regnum >= 16)
    goto badreg;
#elif defined(UNW_TARGET_SH)
  if (regnum > UNW_SH_PR)
    goto badreg;
#elif defined(UNW_TARGET_IA64)
  {
    /* Indices into elf_gregset_t after r0-r31; see the kernel's
       arch/ia64/include/asm/elf.h.  */
    enum
      {
        EF_NAT = 32, EF_PR, EF_BR, EF_IP = 42, EF_CFM, EF_PSR, EF_RSC,
        EF_BSP, EF_BSPSTORE, EF_RNAT, EF_CCV, EF_UNAT, EF_FPSR, EF_PFS,
        EF_LC, EF_EC, EF_CSD, EF_SSD
      };
    const elf_greg_t *r = ui->prstatus->pr_reg;

    if (regnum < UNW_IA64_GR + 32)
      *valp = r[regnum - UNW_IA64_GR];
    else if (regnum >= UNW_IA64_NAT && regnum < UNW_IA64_NAT + 32)
      *valp = (r[EF_NAT] >> (regnum - UNW_IA64_NAT)) & 1;
    else if (regnum >= UNW_IA64_BR && regnum < UNW_IA64_BR + 8)
      *valp = r[EF_BR + regnum - UNW_IA64_BR];
    else
      switch (regnum)
        {
        case UNW_IA64_AR_BSP:
        case UNW_IA64_BSP:
          /* The kernel's ar.bsp is the end of the backing store, which
             it flushed to memory in full.  */
          *valp = rse_skip_regs (r[EF_BSP], -(long) (r[EF_CFM] & 0x7f));
          break;

        case UNW_IA64_IP:
          /* The slot number is in psr.ri.  */
          *valp = r[EF_IP] + ((r[EF_PSR] >> 41) & 0x3);
          break;

        case UNW_IA64_AR_BSPSTORE:  *valp = r[EF_BSP];    break;
        case UNW_IA64_SP:           *valp = r[12];        break;
        case UNW_IA64_PR:           *valp = r[EF_PR];     break;
        case UNW_IA64_CFM:          *valp = r[EF_CFM];    break;
        case UNW_IA64_AR_RSC:       *valp = r[EF_RSC];    break;
        case UNW_IA64_AR_RNAT:      *valp = r[EF_RNAT];   break;
        case UNW_IA64_AR_CCV:       *valp = r[EF_CCV];    break;
        case UNW_IA64_AR_UNAT:      *valp = r[EF_UNAT];   break;
        case UNW_IA64_AR_FPSR:      *valp = r[EF_FPSR];   break;
        case UNW_IA64_AR_PFS:       *valp = r[EF_PFS];    break;
        case UNW_IA64_AR_LC:        *valp = r[EF_LC];     break;
        case UNW_IA64_AR_EC:        *valp = r[EF_EC];     break;
        case UNW_IA64_AR_CSD:       *valp = r[EF_CSD];    break;
        case UNW_IA64_AR_SSD:       *valp = r[EF_SSD];    break;
        default:                    goto badreg;
        }
    Debug(1, "reg %d: 0x%lx\n", regnum, (long) *valp);
    return 0;
  }
#elif defined(UNW_TARGET_PPC32) || defined(UNW_TARGET_PPC64)
  if ((unsigned) regnum <= 31u)
    /* R0-R31: UNW_PPCxx_Rn = PT_Rn = n, identity */;
  else
    {
      /* DWARF register numbers for special regs, same on ppc32 and ppc64
       * except NIP (PC): 77 on ppc32, 114 on ppc64.  */
      static const uint8_t ppc_unw[] =
        {
          65,   /* LR  */
          66,   /* CTR */
          68,   /* CCR */
          76,   /* XER */
#if defined(UNW_TARGET_PPC32)
          77,   /* NIP (PC) */
#else
          114,  /* NIP (PC) */
#endif
        };
      static const uint8_t ppc_pt[] =
        {
          PT_LNK, PT_CTR, PT_CCR, PT_XER, PT_NIP,
        };

      size_t i;
      for (i = 0; i < ARRAY_SIZE(ppc_unw); i++)
        if (ppc_unw[i] == (uint8_t) regnum)
          break;
      if (i == ARRAY_SIZE(ppc_unw))
        goto badreg;
      regnum = ppc_pt[i];
    }
#elif defined(UNW_TARGET_HPPA)
  if ((unsigned) regnum <= 31u)
    /* GR0-GR31: identity */;
  else if (regnum == UNW_HPPA_IP)
    regnum = offsetof(struct user_regs_struct, iaoq[0]) / sizeof(long);
  else if (regnum == UNW_HPPA_SAR)
    regnum = offsetof(struct user_regs_struct, sar) / sizeof(long);
  else
    goto badreg;
#elif defined(UNW_TARGET_OR1K)
  if ((unsigned) regnum > (unsigned) UNW_OR1K_PC)
    goto badreg;
#elif defined(UNW_TARGET_RISCV)
  if (regnum == UNW_RISCV_PC)
    regnum = 0;
  else if (regnum > UNW_RISCV_X31)
    goto badreg;
#elif defined(UNW_TARGET_LOONGARCH64)
  /* UNW_LOONGARCH64_Rn = n = LOONGARCH_EF_Rn and
   * UNW_LOONGARCH64_PC = 33 = LOONGARCH_EF_CSR_ERA: identity mapping.
   * Index 32 is a gap in the enum; reject it and anything beyond PC.  */
  if ((unsigned) regnum > 31u && regnum != UNW_LOONGARCH64_PC)
    goto badreg;
#else
#if defined(UNW_TARGET_MIPS)

  if (regnum > UNW_MIPS_R31 && regnum != UNW_MIPS_PC)
    goto badreg;

/* glibc and musl use different names */
#ifdef __GLIBC__
#define EF_REG(x) EF_REG ## x
#else
#include <sys/reg.h>
#define EF_REG(x) EF_R ## x
#endif

  static const uint8_t remap_regs[] =
    {
      [UNW_MIPS_R0]  = EF_REG(0),
      [UNW_MIPS_R1]  = EF_REG(1),
      [UNW_MIPS_R2]  = EF_REG(2),
      [UNW_MIPS_R3]  = EF_REG(3),
      [UNW_MIPS_R4]  = EF_REG(4),
      [UNW_MIPS_R5]  = EF_REG(5),
      [UNW_MIPS_R6]  = EF_REG(6),
      [UNW_MIPS_R7]  = EF_REG(7),
      [UNW_MIPS_R8]  = EF_REG(8),
      [UNW_MIPS_R9]  = EF_REG(9),
      [UNW_MIPS_R10] = EF_REG(10),
      [UNW_MIPS_R11] = EF_REG(11),
      [UNW_MIPS_R12] = EF_REG(12),
      [UNW_MIPS_R13] = EF_REG(13),
      [UNW_MIPS_R14] = EF_REG(14),
      [UNW_MIPS_R15] = EF_REG(15),
      [UNW_MIPS_R16] = EF_REG(16),
      [UNW_MIPS_R17] = EF_REG(17),
      [UNW_MIPS_R18] = EF_REG(18),
      [UNW_MIPS_R19] = EF_REG(19),
      [UNW_MIPS_R20] = EF_REG(20),
      [UNW_MIPS_R21] = EF_REG(21),
      [UNW_MIPS_R22] = EF_REG(22),
      [UNW_MIPS_R23] = EF_REG(23),
      [UNW_MIPS_R24] = EF_REG(24),
      [UNW_MIPS_R25] = EF_REG(25),
      /* The kernel does not save k0/k1 in core notes; it stores zeros in
         their slots.  See mips_dump_regs32() and mips_dump_regs64() in
         arch/mips/kernel/process.c, and
         https://github.com/torvalds/linux/commit/c23b3d1a53119849dc3c23c417124deb067aa33d
         glibc has no EF_REG26 or EF_REG27, but the slots follow EF_REG0
         in order.  */
      [UNW_MIPS_R26] = EF_REG(0) + 26,
      [UNW_MIPS_R27] = EF_REG(0) + 27,
      [UNW_MIPS_R28] = EF_REG(28),
      [UNW_MIPS_R29] = EF_REG(29),
      [UNW_MIPS_R30] = EF_REG(30),
      [UNW_MIPS_R31] = EF_REG(31),
      [UNW_MIPS_PC]  = EF_CP0_EPC,
    };
#elif defined(UNW_TARGET_S390X)
  /* Floating-point registers UNW_S390X_F0..F15 sit between R15 and IP and are
     read through _UCD_access_fpreg().  */
  if (regnum > UNW_S390X_R15 && regnum != UNW_S390X_IP)
    goto badreg;

  static const uint8_t remap_regs[] =
    {
      [UNW_S390X_IP]  = offsetof(struct user_regs_struct, psw.addr) / sizeof(long),
      [UNW_S390X_R0]  = offsetof(struct user_regs_struct, gprs[0]) / sizeof(long),
      [UNW_S390X_R1]  = offsetof(struct user_regs_struct, gprs[1]) / sizeof(long),
      [UNW_S390X_R2]  = offsetof(struct user_regs_struct, gprs[2]) / sizeof(long),
      [UNW_S390X_R3]  = offsetof(struct user_regs_struct, gprs[3]) / sizeof(long),
      [UNW_S390X_R4]  = offsetof(struct user_regs_struct, gprs[4]) / sizeof(long),
      [UNW_S390X_R5]  = offsetof(struct user_regs_struct, gprs[5]) / sizeof(long),
      [UNW_S390X_R6]  = offsetof(struct user_regs_struct, gprs[6]) / sizeof(long),
      [UNW_S390X_R7]  = offsetof(struct user_regs_struct, gprs[7]) / sizeof(long),
      [UNW_S390X_R8]  = offsetof(struct user_regs_struct, gprs[8]) / sizeof(long),
      [UNW_S390X_R9]  = offsetof(struct user_regs_struct, gprs[9]) / sizeof(long),
      [UNW_S390X_R10] = offsetof(struct user_regs_struct, gprs[10]) / sizeof(long),
      [UNW_S390X_R11] = offsetof(struct user_regs_struct, gprs[11]) / sizeof(long),
      [UNW_S390X_R12] = offsetof(struct user_regs_struct, gprs[12]) / sizeof(long),
      [UNW_S390X_R13] = offsetof(struct user_regs_struct, gprs[13]) / sizeof(long),
      [UNW_S390X_R14] = offsetof(struct user_regs_struct, gprs[14]) / sizeof(long),
      [UNW_S390X_R15] = offsetof(struct user_regs_struct, gprs[15]) / sizeof(long),
    };
#elif defined(UNW_TARGET_X86)
  static const uint8_t remap_regs[] =
    {
      /* names from libunwind-x86.h */
      [UNW_X86_EAX]    = offsetof(struct user_regs_struct, eax) / sizeof(long),
      [UNW_X86_EDX]    = offsetof(struct user_regs_struct, edx) / sizeof(long),
      [UNW_X86_ECX]    = offsetof(struct user_regs_struct, ecx) / sizeof(long),
      [UNW_X86_EBX]    = offsetof(struct user_regs_struct, ebx) / sizeof(long),
      [UNW_X86_ESI]    = offsetof(struct user_regs_struct, esi) / sizeof(long),
      [UNW_X86_EDI]    = offsetof(struct user_regs_struct, edi) / sizeof(long),
      [UNW_X86_EBP]    = offsetof(struct user_regs_struct, ebp) / sizeof(long),
      [UNW_X86_ESP]    = offsetof(struct user_regs_struct, esp) / sizeof(long),
      [UNW_X86_EIP]    = offsetof(struct user_regs_struct, eip) / sizeof(long),
      [UNW_X86_EFLAGS] = offsetof(struct user_regs_struct, eflags) / sizeof(long),
      [UNW_X86_TRAPNO] = offsetof(struct user_regs_struct, orig_eax) / sizeof(long),
    };
#elif defined(UNW_TARGET_X86_64)
  /* x32 has 32-bit longs and 64-bit general register slots. */
  enum { reg_size = sizeof (ui->prstatus->pr_reg[0]) };
  static const int8_t remap_regs[] =
    {
      [UNW_X86_64_RAX]    = offsetof(struct user_regs_struct, rax) / reg_size,
      [UNW_X86_64_RDX]    = offsetof(struct user_regs_struct, rdx) / reg_size,
      [UNW_X86_64_RCX]    = offsetof(struct user_regs_struct, rcx) / reg_size,
      [UNW_X86_64_RBX]    = offsetof(struct user_regs_struct, rbx) / reg_size,
      [UNW_X86_64_RSI]    = offsetof(struct user_regs_struct, rsi) / reg_size,
      [UNW_X86_64_RDI]    = offsetof(struct user_regs_struct, rdi) / reg_size,
      [UNW_X86_64_RBP]    = offsetof(struct user_regs_struct, rbp) / reg_size,
      [UNW_X86_64_RSP]    = offsetof(struct user_regs_struct, rsp) / reg_size,
      [UNW_X86_64_R8]     = offsetof(struct user_regs_struct, r8) / reg_size,
      [UNW_X86_64_R9]     = offsetof(struct user_regs_struct, r9) / reg_size,
      [UNW_X86_64_R10]    = offsetof(struct user_regs_struct, r10) / reg_size,
      [UNW_X86_64_R11]    = offsetof(struct user_regs_struct, r11) / reg_size,
      [UNW_X86_64_R12]    = offsetof(struct user_regs_struct, r12) / reg_size,
      [UNW_X86_64_R13]    = offsetof(struct user_regs_struct, r13) / reg_size,
      [UNW_X86_64_R14]    = offsetof(struct user_regs_struct, r14) / reg_size,
      [UNW_X86_64_R15]    = offsetof(struct user_regs_struct, r15) / reg_size,
      [UNW_X86_64_RIP]    = offsetof(struct user_regs_struct, rip) / reg_size,
    };
#elif defined(UNW_TARGET_ALPHA)
  if (regnum > UNW_ALPHA_R30 && regnum != UNW_ALPHA_PC)
    goto badreg;

  /* NT_PRSTATUS pr_reg stores R0-R30 sequentially at indices 0-30, with PC
   * at index 31. The EF_* constants in <asm/reg.h> describe the kernel
   * exception frame layout and must not be used to index pr_reg. */
  static const uint8_t remap_regs[UNW_ALPHA_PC + 1] =
    {
      [UNW_ALPHA_R0]  = 0,
      [UNW_ALPHA_R1]  = 1,
      [UNW_ALPHA_R2]  = 2,
      [UNW_ALPHA_R3]  = 3,
      [UNW_ALPHA_R4]  = 4,
      [UNW_ALPHA_R5]  = 5,
      [UNW_ALPHA_R6]  = 6,
      [UNW_ALPHA_R7]  = 7,
      [UNW_ALPHA_R8]  = 8,
      [UNW_ALPHA_R9]  = 9,
      [UNW_ALPHA_R10] = 10,
      [UNW_ALPHA_R11] = 11,
      [UNW_ALPHA_R12] = 12,
      [UNW_ALPHA_R13] = 13,
      [UNW_ALPHA_R14] = 14,
      [UNW_ALPHA_R15] = 15,
      [UNW_ALPHA_R16] = 16,
      [UNW_ALPHA_R17] = 17,
      [UNW_ALPHA_R18] = 18,
      [UNW_ALPHA_R19] = 19,
      [UNW_ALPHA_R20] = 20,
      [UNW_ALPHA_R21] = 21,
      [UNW_ALPHA_R22] = 22,
      [UNW_ALPHA_R23] = 23,
      [UNW_ALPHA_R24] = 24,
      [UNW_ALPHA_R25] = 25,
      [UNW_ALPHA_R26] = 26,
      [UNW_ALPHA_R27] = 27,
      [UNW_ALPHA_R28] = 28,
      [UNW_ALPHA_R29] = 29,
      [UNW_ALPHA_R30] = 30,
      [UNW_ALPHA_PC]  = 31,
    };
#elif defined(UNW_TARGET_SPARC)
  /* SPARC64 NT_PRSTATUS pr_reg layout (see arch/sparc/include/asm/elf_64.h):
   *   [0..7]   G0-G7
   *   [8..15]  O0-O7  (O6 = SP, O7 = link register)
   *   [16..23] L0-L7
   *   [24..31] I0-I7  (I6 = FP)
   *   [32]     TSTATE
   *   [33]     TPC
   *   [34]     TNPC
   *   [35]     Y
   * UNW_SPARC64_{G0..I7} enum values are 0..31, so identity-map them.
   * UNW_SPARC64_PC (103) maps to slot 33 (TPC).
   */
  if (regnum == UNW_SPARC64_PC)
    regnum = 33;  /* TPC */
  else if (regnum > UNW_SPARC64_I7)
    goto badreg;
#else
#error Port me
#endif

#if !defined(UNW_TARGET_SPARC)
  if (regnum >= (unw_regnum_t)ARRAY_SIZE(remap_regs))
    goto badreg;

  regnum = remap_regs[regnum];
#endif
#endif

  Debug(1, "pr_reg[%d]:%ld (0x%lx)\n", regnum,
                (long)ui->prstatus->pr_reg[regnum],
                (long)ui->prstatus->pr_reg[regnum]
  );
  *valp = ui->prstatus->pr_reg[regnum];

  return 0;

badreg:
  Debug(0, "bad regnum:%d\n", regnum);
  return -UNW_EINVAL;
}

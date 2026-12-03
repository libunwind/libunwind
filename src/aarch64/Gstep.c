/* libunwind - a platform-independent unwind library
   Copyright (C) 2008 CodeSourcery
   Copyright (C) 2011-2013 Linaro Limited
   Copyright (C) 2012 Tommi Rantala <tt.rantala@gmail.com>
   Copyright 2022,2024 Blackberry Limited.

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

#include "dwarf_i.h"
#include "ucontext_i.h"
#include "unwind_i.h"

static const int WSIZE = sizeof (unw_word_t);

/* Recognise PLT entries such as:
  40ddf0:       b0000570        adrp    x16, 4ba000 <_GLOBAL_OFFSET_TABLE_+0x2a8>
  40ddf4:       f9433611        ldr     x17, [x16,#1640]
  40ddf8:       9119a210        add     x16, x16, #0x668
  40ddfc:       d61f0220        br      x17

  \note The current implementation only supports little endian modes.
*/
static int
_is_plt_entry (struct dwarf_cursor *c)
{
  unw_word_t w0 = 0, w1 = 0;
  unw_accessors_t *a;

  if (c->as->big_endian)
    {
      return 0;
    }

  /*
    A PLT (Procedure Linkage Table) is used by the dynamic linker to map the
    relative address of a position independent function call onto the real
    address of the function. If we attempt to unwind from any instruction
    inside the PLT, and the PLT is missing DWARF unwind information, then
    conventional unwinding will fail because although the function has been
    "called" we have not yet entered the prologue and set-up the stack frame.

    This code looks to see if the instruction is anywhere within a "recognised"
    PLT entry (note that the IP could be anywhere within the PLT, so we have to
    examine nearby instructions).
  */

  struct instruction_entry
    {
      uint32_t pattern;
      uint32_t mask;
    } instructions[4] =
    {
      // aarch64
      {0x90000010,0x9f00001f}, // adrp
      {0xf9400211,0xffc003ff}, // ldr
      {0x91000210,0xff8003ff}, // add
      {0xd61f0220,0xffffffff}, // br
    };

  a = unw_get_accessors (c->as);
  if ((*a->access_mem) (c->as, c->ip, &w0, 0, c->as_arg) < 0)
    {
      return 0;
    }

  /*
    NB: the following code is endian sensitive!

    The current implementation is for little-endian modes, big-endian modes
    will see the first instruction in the high bits of w0, and the second
    instruction in the low bits of w0. Some tweaks will be needed to read from
    the correct part of the word to support big endian modes.
  */
  if ((w0      & instructions[0].mask) == instructions[0].pattern &&
     ((w0>>32) & instructions[1].mask) == instructions[1].pattern)
  {
    if ((*a->access_mem) (c->as, c->ip+8, &w1, 0, c->as_arg) >= 0 &&
       (w1      & instructions[2].mask) == instructions[2].pattern &&
      ((w1>>32) & instructions[3].mask) == instructions[3].pattern)
      {
        return 1;
      }
    else
      {
        return 0;
      }
  }
  else if ((w0 & instructions[2].mask) == instructions[2].pattern &&
     ((w0>>32) & instructions[3].mask) == instructions[3].pattern)
  {
    w1 = w0;
    if ((*a->access_mem) (c->as, c->ip-8, &w0, 0, c->as_arg) >= 0 &&
       (w0      & instructions[0].mask) == instructions[0].pattern &&
      ((w0>>32) & instructions[1].mask) == instructions[1].pattern)
      {
        return 1;
      }
    else
      {
        return 0;
      }
  }
  else if ((w0 & instructions[1].mask) == instructions[1].pattern &&
     ((w0>>32) & instructions[2].mask) == instructions[2].pattern)
  {
    if ((*a->access_mem) (c->as, c->ip-4, &w0, 0, c->as_arg) < 0 ||
        (*a->access_mem) (c->as, c->ip+4, &w1, 0, c->as_arg) < 0)
    {
      return 0;
    }
  }
  else if ((w0 & instructions[3].mask) == instructions[3].pattern)
  {
    if ((*a->access_mem) (c->as, c->ip-12, &w0, 0, c->as_arg) < 0 ||
        (*a->access_mem) (c->as, c->ip-4, &w1, 0, c->as_arg) < 0)
    {
      return 0;
    }
  }

  if ((w0      & instructions[0].mask) == instructions[0].pattern &&
     ((w0>>32) & instructions[1].mask) == instructions[1].pattern &&
      (w1      & instructions[2].mask) == instructions[2].pattern &&
     ((w1>>32) & instructions[3].mask) == instructions[3].pattern)
    {
      return 1;
    }
  else
    {
      return 0;
    }
}

int
unw_is_plt_entry (unw_cursor_t *uc)
{
	return _is_plt_entry (&((struct cursor *)uc)->dwarf);
}

typedef enum
  {
    SP_UNCHANGED,
    SP_ADJUSTED,
    SP_UNKNOWN,
  } sp_state_t;

/* Detect a single straight-line stack decrement that has not been undone by a
   matching restore or invalidated by ambiguous control flow.  When no frame
   record is found, the SP adjustment is returned via the offset field so the
   caller can correct the CFA for LR fallback.

   From the linux aarch64 vDSO:

      <__kernel_gettimeofday>:
      d10043ff  sub  sp, sp, #0x10         <= SP adjusted
      b4000680  cbz  x0, ...
      ...
      910043ff  add  sp, sp, #0x10         <= SP restored
      d65f03c0  ret  */
static void
track_stack_pointer (uint32_t insn, sp_state_t *state, int32_t *offset)
{
  if (*state == SP_UNKNOWN)
    return;

  if (*state == SP_UNCHANGED
      && ((insn & 0x7c000000) == 0x14000000       /* B, BL */
          || (insn & 0xff000000) == 0x54000000    /* B.cond, BC.cond */
          || (insn & 0x7e000000) == 0x34000000    /* CBZ, CBNZ */
          || (insn & 0x7e000000) == 0x36000000    /* TBZ, TBNZ */
          || (insn & 0xfe9fc000) == 0xd61f0000    /* BR, BLR, RET (+PAC) */
          || (insn & 0xfe9f8000) == 0xd69f0000))  /* ERET, DRPS */
    {
      *state = SP_UNKNOWN;
      *offset = 0;
    }

  /* SUB SP, SP, #imm

     | 1 | 1 | 0 | 10001 | shift |     imm12     |   Rn  |   Rd  |

     Rn == SP (x31) => 0b11111
     Rd == SP (x31) => 0b11111.

     Using a bitmask of 0xff0003ff, the masked instruction would be
     0xd10003ff. */
  else if ((insn & 0xff0003ff) == 0xd10003ff)
    {
      int32_t imm = (insn >> 10) & 0xfff;
      if (insn & 0x00400000)  /* shift == 0b01 (LSL #12) */
        imm <<= 12;
      if (imm != 0)
        {
          if (*state != SP_UNCHANGED)
            {
              *state = SP_UNKNOWN;
              *offset = 0;
            }
          else
            {
              *state = SP_ADJUSTED;
              *offset = imm;
            }
        }
    }

  /* ADD SP, SP, #imm

     | 1 | 0 | 0 | 10001 | shift |     imm12     |   Rn  |   Rd  |

     Rn == SP (x31) => 0b11111
     Rd == SP (x31) => 0b11111.

     Using a bitmask of 0xff0003ff, the masked instruction would be
     0x910003ff. */
  else if ((insn & 0xff0003ff) == 0x910003ff)
    {
      int32_t imm = (insn >> 10) & 0xfff;
      if (insn & 0x00400000)  /* shift == 0b01 (LSL #12) */
        imm <<= 12;
      if (imm != 0)
        {
          if (*state == SP_ADJUSTED && *offset == imm)
            *state = SP_UNCHANGED;
          else
            *state = SP_UNKNOWN;
          *offset = 0;
        }
    }

  /* STP Xt1, Xt2, [SP, #-imm]!

     | 10 | 101 | 0 | 011 | 0 |   imm7  |  Rt2  |   Rn  |   Rt  |

     Rn == SP (x31) => 0b11111.

     Using a bitmask of 0xffc003e0, the masked instruction would be
     0xa98003e0. The offset value is (imm7 * 8) */
  else if ((insn & 0xffc003e0) == 0xa98003e0)
    {
      /* STP x29, x30 is handled by track_frame_record, not here. */
      if ((insn & 0x1f) == 0x1d && ((insn >> 10) & 0x1f) == 0x1e)
        return;

      int32_t imm = (insn >> 15) & 0x7f;
      if (imm & 0x40)
        imm |= ~0x7f;
      if (imm < 0)
        {
          imm = -(imm * 8);
          if (*state != SP_UNCHANGED)
            {
              *state = SP_UNKNOWN;
              *offset = 0;
            }
          else
            {
              *state = SP_ADJUSTED;
              *offset = imm;
            }
        }
      else
        {
          *state = SP_UNKNOWN;
          *offset = 0;
        }
    }

  /* LDP Xt1, Xt2, [SP], #imm

     | 10 | 101 | 0 | 011 | 1 |   imm7  |  Rt2  |   Rn  |   Rt  |

     Rn == SP (x31) => 0b11111.

     Using a bitmask of 0xffc003e0, the masked instruction would be
     0xa8c003e0. The offset value is (imm7 * 8) */
  else if ((insn & 0xffc003e0) == 0xa8c003e0)
    {
      /* LDP x29, x30 is handled by track_frame_record, not here. */
      if ((insn & 0x1f) == 0x1d && ((insn >> 10) & 0x1f) == 0x1e)
        return;

      int32_t imm = (insn >> 15) & 0x7f;
      if (imm & 0x40)
        imm |= ~0x7f;
      if (imm > 0 && *state == SP_ADJUSTED
          && *offset == imm * 8)
        {
          *state = SP_UNCHANGED;
          *offset = 0;
        }
      else
        {
          *state = SP_UNKNOWN;
          *offset = 0;
        }
    }

  /* STR Xt, [SP, #-imm]!

     | 11 | 111 | 0 | 00 | 00 | 0 |   imm9  | 11 |   Rn  |   Rt  |

     Rn == SP (x31) => 0b11111.

     Using a bitmask of 0xffe00fe0, the masked instruction would be
     0xf8000fe0. The offset value is (imm9) */
  else if ((insn & 0xffe00fe0) == 0xf8000fe0)
    {
      int32_t imm = (insn >> 12) & 0x1ff;
      if (imm & 0x100)
        imm |= ~0x1ff;
      if (imm < 0)
        {
          imm = -imm;
          if (*state != SP_UNCHANGED)
            {
              *state = SP_UNKNOWN;
              *offset = 0;
            }
          else
            {
              *state = SP_ADJUSTED;
              *offset = imm;
            }
        }
      else
        {
          *state = SP_UNKNOWN;
          *offset = 0;
        }
    }

  /* LDR Xt, [SP], #imm

     | 11 | 111 | 0 | 00 | 01 | 0 |   imm9  | 01 |   Rn  |   Rt  |

     Rn == SP (x31) => 0b11111.

     Using a bitmask of 0xffe00fe0, the masked instruction would be
     0xf84007e0. The offset value is (imm9) */
  else if ((insn & 0xffe00fe0) == 0xf84007e0)
    {
      int32_t imm = (insn >> 12) & 0x1ff;
      if (imm & 0x100)
        imm |= ~0x1ff;
      if (imm > 0 && *state == SP_ADJUSTED && *offset == imm)
        *state = SP_UNCHANGED;
      else
        *state = SP_UNKNOWN;
      *offset = 0;
    }

  /* ADD/SUB SP, x29, #imm

     | 1 | op | 0 | 10001 | shift |     imm12     |   Rn  |   Rd  |

     Rn == FP (x29) => 0b11101
     Rd == SP (x31) => 0b11111.

     MOV Rd, Rn is equivalent to ADD Rd, Rn, #0

     Mask out op (bit 30), shift (bit 22), and imm12 (bits 10-21).
     Using a bitmask of 0xbf0003ff, the masked instruction would be
     0x910003bf. */
  else if ((insn & 0xbf0003ff) == 0x910003bf)
    {
      *state = SP_UNKNOWN;
      *offset = 0;
    }

  /* ADD/SUB SP, SP, Xm

     | 1 | op | 0 | 01011 | 00 | 1 |  Rm  | option | imm3 |  Rn  |  Rd  |

     Rn == SP (x31) => 0b11111
     Rd == SP (x31) => 0b11111.

     Mask out op (bit 30).  Using a bitmask of 0xdfe003ff, the masked
     instruction would be 0x8b2003ff. */
  else if ((insn & 0xdfe003ff) == 0x8b2003ff)
    {
      *state = SP_UNKNOWN;
      *offset = 0;
    }
}

/* Detect the STP/MOV/LDP sequence that creates and destroys a frame record,
   tracking loc through NONE -> AT_SP_OFFSET -> AT_FP -> (back to NONE).

   For example:

      4183d4:  a9bd7bfd  stp  x29, x30, [sp,#-48]!   <= FP+LR stored
      4183d8:  d2800005  mov  x5, #0x0
      4183dc:  d2800004  mov  x4, #0x0
      4183e0:  910003fd  mov  x29, sp                 <= FP updated
      4183e4:  a90153f3  stp  x19, x20, [sp,#16]
      ...
      418444:  a94153f3  ldp  x19, x20, [sp,#16]
      418448:  f94013f5  ldr  x21, [sp,#32]
      41844c:  a8c37bfd  ldp  x29, x30, [sp],#48      <= FP+LR restored
      418450:  d65f03c0  ret  */
static void
track_frame_record (uint32_t insn, unw_word_t insn_addr,
                    frame_record_location_t *loc, int32_t *offset)
{
  if (*loc == NONE)
    {
      /* Check that a 64-bit store pair (STP) instruction storing FP
         and LR has been executed, which would indicate that a frame
         record has been created and that the LR value is saved therein.

         From the ARM Architecture Reference Manual (ARMv8), the format
         of the 64-bit STP instruction is

         | 10 | 101 | 0 | 0XX | 0 |   imm7  |  Rt2  |   Rn  |   Rt  |

         where X can be 0/1 above to indicate the instruction variant
         (post-index, pre-index or signed offset).

         Rt2 == LR (x30) => 0b11110
         Rn  == SP (x31) => 0b11111
         Rt  == FP (x29) => 0b11101.

         So using a bitmask of 0xfe407fff, the masked instruction would
         be 0xa8007bfd */
      if ((insn & 0xfe407fff) == 0xa8007bfd)
        {
          *loc = AT_SP_OFFSET;

          /* If the signed offset variant of the STP instruction is
             detected, the frame record may not be currently pointed to
             by SP. Extract the offset from the STP instruction.

             The signed offset variant is

             | 10 | 101 | 0 | 010 | 0 | imm7 | Rt2 | Rn | Rt |

             So using a bitmask of 0xffc07fff, the masked instruction
             would be 0xa9007bfd. The offset value is (imm7 * 8) */
          if ((insn & 0xffc07fff) == 0xa9007bfd)
            {
              int32_t imm = (insn >> 15) & 0x7f;
              if (imm & 0x40) imm |= ~0x7f;
              *offset = imm * 8;
            }
          else
            *offset = 0;

          Debug (4, "ip=0x%lx => frame record stored at SP+0x%x\n",
                 (long) insn_addr, *offset);
        }
    }
  else if (*loc == AT_SP_OFFSET)
    {
      /* If the STP instruction has been executed, but not the
         instruction to update FP, then the SP (with offset) should be
         used to find the frame record, otherwise the FP should be used
         as there are no guarantees that the SP is pointing to the frame
         record after the FP has been updated.

         Two methods for updating the FP have been seen in practice.
         The first is a MOV instruction. The 64-bit MOV (to/from SP)
         instruction to update FP (x29) is 0x910003fd.

         The second is an ADD instruction taking SP and FP as the source
         and destination registers, respectively. The 64-bit ADD
         (immediate) instruction is

         | 1 | 0 | 0 | 10001 | shift |     imm12     |   Rn  |   Rd  |

         Rn == SP (x31) => 0b11111
         Rd == FP (x29) => 0b11101.

         So using a bitmask of 0xff0003ff, the masked instruction would
         be 0x910003fd.

         Since the MOV instruction is an alias for ADD, it is sufficient
         to only check for the latter case. */
      if ((insn & 0xff0003ff) == 0x910003fd)
        {
          *loc = AT_FP;
          *offset = 0;

          Debug (4, "ip=0x%lx => frame record stored at FP\n",
                 (long) insn_addr);
        }
    }
  else if (*loc == AT_FP)
    {
      /* Check that a 64-bit load pair (LDP) instruction to restore FP
         and LR has been executed, which would indicate that a branch or
         return instruction is about to be executed and that FP is
         pointing to the caller's frame record instead.

         The format of the 64-bit LDP instruction is

         | 10 | 101 | 0 | 0XX | 1 |   imm7  |  Rt2  |   Rn  |   Rt  |

         Rt2 == LR (x30) => 0b11110
         Rn  == SP (x31) => 0b11111
         Rt  == FP (x29) => 0b11101.

         So using a bitmask of 0xfe407fff, the masked instruction would
         be 0xa8407bfd */
      if ((insn & 0xfe407fff) == 0xa8407bfd)
        {
          *loc = NONE;
          *offset = 0;

          Debug (4, "ip=0x%lx => frame record has been loaded, use LR\n",
                 (long) insn_addr);
        }
    }
}

/* Accumulate the stack allocated by a straight-line prologue, up to the
   point where FP is set up, so the CFA can be computed from the FP (or SP)
   instead of being guessed.  Recognizes the instructions compilers use to
   allocate a frame:

      sub  sp, sp, #imm{, lsl #12}
      stp  Xt1, Xt2, [sp, #-imm]!
      stp  Dt1, Dt2, [sp, #-imm]!
      str  Xt, [sp, #-imm]!
      str  Dt, [sp, #-imm]!

   Any other change of SP, or a branch, makes the frame size unknown.  */
static void
track_frame_size (uint32_t insn, int32_t *size, int *known)
{
  if (!*known)
    return;

  if ((insn & 0x7c000000) == 0x14000000         /* B, BL */
      || (insn & 0xff000000) == 0x54000000      /* B.cond, BC.cond */
      || (insn & 0x7e000000) == 0x34000000      /* CBZ, CBNZ */
      || (insn & 0x7e000000) == 0x36000000      /* TBZ, TBNZ */
      || (insn & 0xfe9fc000) == 0xd61f0000      /* BR, BLR, RET (+PAC) */
      || (insn & 0xfe9f8000) == 0xd69f0000)     /* ERET, DRPS */
    {
      *known = 0;
      return;
    }

  /* SUB SP, SP, #imm{, LSL #12} */
  if ((insn & 0xff8003ff) == 0xd10003ff)
    {
      int32_t imm = (insn >> 10) & 0xfff;
      if (insn & 0x00400000)
        imm <<= 12;
      *size += imm;
      return;
    }

  /* STP Xt1, Xt2, [SP, #-imm]! (opc 0b10) or Dt1, Dt2 (opc 0b01, V=1) */
  if ((insn & 0xffc003e0) == 0xa98003e0 || (insn & 0xffc003e0) == 0x6d8003e0)
    {
      int32_t imm = (insn >> 15) & 0x7f;
      if (imm & 0x40)
        imm |= ~0x7f;
      if (imm < 0)
        *size += -imm * 8;
      else
        *known = 0;
      return;
    }

  /* STR Xt, [SP, #-imm]! or STR Dt, [SP, #-imm]! */
  if ((insn & 0xffe00fe0) == 0xf8000fe0 || (insn & 0xffe00fe0) == 0xfc000fe0)
    {
      int32_t imm = (insn >> 12) & 0x1ff;
      if (imm & 0x100)
        imm |= ~0x1ff;
      if (imm < 0)
        *size += -imm;
      else
        *known = 0;
      return;
    }

  /* Anything else writing SP: ADD/SUB (immediate or extended register,
     not setting flags, as Rd == 31 means XZR for ADDS/SUBS), MOV SP, Xn
     (an alias of ADD), and pre-/post-indexed loads and stores (single or
     pair) with SP as base register.  */
  if (((insn & 0x3f000000) == 0x11000000 && (insn & 0x1f) == 0x1f)
      || ((insn & 0x3fe00000) == 0x0b200000 && (insn & 0x1f) == 0x1f)
      || ((insn & 0x3b200400) == 0x38000400 && ((insn >> 5) & 0x1f) == 0x1f)
      || ((insn & 0x3a000000) == 0x28000000 && (insn & 0x00800000)
          && ((insn >> 5) & 0x1f) == 0x1f))
    *known = 0;
}

/* Scan instructions from the start of the current procedure up to the current
   IP tracking the frame record and SP adjustment. */
frame_state_t
get_frame_state (unw_cursor_t *cursor)
{
  sp_state_t sp_state = SP_UNCHANGED;
  int32_t sp_offset = 0;
  struct cursor *c = (struct cursor *) cursor;
  unw_accessors_t *a = unw_get_accessors (c->dwarf.as);
  unw_word_t w, start_ip, ip, offp;
  frame_state_t fs;
  fs.loc = NONE;
  fs.offset = 0;
  fs.cfa_known = 0;
  fs.cfa_offset = 0;
  fs.start_known = 0;
  int32_t frame_size = 0;
  int frame_size_known = 1;

  /* PLT entries do not create frame records */
  if (_is_plt_entry (&c->dwarf))
    {
      fs.start_known = 1;
      return fs;
    }

  /* Use get_proc_name to find start_ip of procedure.
     For vDSO functions (the primary consumer of this fallback),
     .dynsym is always available even though .eh_frame is discarded.
     For a return address, look up the call rather than what follows it,
     which may be another function after a call to a noreturn one.  */
  char name[128];
  unw_word_t lookup_ip = c->dwarf.ip - c->dwarf.use_prev_instr;
  if (a->get_proc_name == NULL
      || (*a->get_proc_name) (c->dwarf.as, lookup_ip, name, sizeof(name), &offp, c->dwarf.as_arg) != 0)
    return fs;

  start_ip = lookup_ip - offp;
  fs.start_known = 1;

  /* Check for frame record instructions since the start of the procedure (start_ip).
   * access_mem reads WSIZE bytes, so two instructions are checked in each iteration
   */
  for (ip = start_ip; ip < c->dwarf.ip; ip += WSIZE)
    {
      if ((*a->access_mem) (c->dwarf.as, ip, &w, 0, c->dwarf.as_arg) < 0)
        return fs;

      uint32_t insns[2] = { w & 0xffffffff, w >> 32 };

      for (int j = 0; j < 2; j++)
        {
          uint32_t insn = insns[j];

          if (c->dwarf.ip <= ip + j * 4)
            continue;

          track_stack_pointer (insn, &sp_state, &sp_offset);

          /* Frame-record tracking.  Detects the STP/MOV/LDP sequence that
             creates and destroys a frame record, tracking fs.loc through
             NONE -> AT_SP_OFFSET -> AT_FP -> (back to NONE).  */
          frame_record_location_t prev_loc = fs.loc;
          if (fs.loc != AT_FP)
            track_frame_size (insn, &frame_size, &frame_size_known);
          track_frame_record (insn, ip + j * 4, &fs.loc, &fs.offset);

          if (fs.loc == AT_FP && prev_loc == AT_SP_OFFSET)
            {
              /* ADD x29, sp, #imm{, LSL #12}: FP = SP + imm, and the
                 caller's SP is SP + frame_size.  */
              int32_t imm = (insn >> 10) & 0xfff;
              if (insn & 0x00400000)
                imm <<= 12;
              fs.cfa_known = frame_size_known;
              fs.cfa_offset = frame_size - imm;
            }
          else if (fs.loc != prev_loc)
            fs.cfa_known = 0;
        }
    }

  if (fs.loc == AT_SP_OFFSET && frame_size_known)
    {
      fs.cfa_known = 1;
      fs.cfa_offset = frame_size;
    }

  /* Use the SP offset if no frame record was found. */
  if (fs.loc == NONE)
    fs.offset = sp_offset;

  Debug (3, "[start_ip = 0x%lx, ip=0x%lx) => loc = %d, offset = %d, cfa %s%+d\n",
            start_ip, c->dwarf.ip, fs.loc, fs.offset,
            fs.cfa_known ? (fs.loc == AT_FP ? "fp" : "sp") : "unknown ",
            fs.cfa_offset);

  return fs;
}

#if defined __QNX__
/*
 * QNX kernel call have neither CFI nor save frame pointer,
 * 00000000000549e8 <MsgSendsv_r>:
 *  549e8:       cb0203e2        neg     x2, x2
 *  549ec:       52800168        mov     w8, #0xb  // #11
 *  549f0:       d4000a21        svc     #0x51
 *  549f4:       d65f03c0        ret
 *  549f8:       cb0003e0        neg     x0, x0
 *  549fc:       d65f03c0        ret
 *
 * From disassemble, QNX kernel call have mov followed by svc, and may with some
 * neg instructions at beginning.
 * 1. find procedure's ip start,end start
 * 2. search mov,svc from begin, skip any neg instructions
 */
static bool is_neg_instr(uint32_t instr)
{
  /* 64bit register Xd */
  return ((instr & 0xffe003e0) == 0xcb0003e0);
}

/* QNX use w8 to pass kernel call number */
static bool is_mov_w8_instr(uint32_t instr)
{
  /* movz 32bit register Wd */
  return ((instr & 0xffe00008) == 0x52800008);
}

static bool is_svc_instr(uint32_t instr)
{
  return instr == 0xd4000a21;
}

static bool
is_qnx_kercall(struct dwarf_cursor *c)
{
  unw_word_t w0;
  unw_accessors_t *a;
  int ret;
  unw_word_t proc_start_ip;
  unw_word_t proc_end_ip;

  a = unw_get_accessors_int (c->as);
  if (c->as->big_endian || !a->get_proc_ip_range)
    {
      return false;
    }

  ret = (*a->get_proc_ip_range) (c->as, c->ip, &proc_start_ip, &proc_end_ip, c->as_arg);
  if (ret < 0)
    {
      Debug (2, "ip=0x%lx get proc ip range fail, ret = %d\n", c->ip, ret);
      return false;
    }

  unw_word_t ip = proc_start_ip;
  while ((ip < proc_end_ip) && (ip + 8 < proc_end_ip))
    {
      if ((*a->access_mem) (c->as, ip, &w0, 0, c->as_arg) < 0)
        {
          Debug (14, "access_mem ip=0x%lx fail\n", ip);
          return false;
        }

      uint32_t low32 = w0 & 0xffffffff;
      uint32_t high32 = w0 >> 32;

      if (is_mov_w8_instr(low32) && is_svc_instr(high32))
        {
          return true;
        }
      if (is_neg_instr(low32) && is_neg_instr(high32))
        {
          ip += 8;
        }
      else if (is_neg_instr(low32) && is_mov_w8_instr(high32))
        {
          ip += 4;
        }
      else
        {
          return false;
        }
    }

  return false;
}
#endif

/*
 * Save the location of VL (vector length) from the signal frame to the VG (vector
 * granule) register if it exists, otherwise do nothing. If there is an error,
 * the location is also not modified.
 */
#if defined __linux__
static int
get_sve_vl_signal_loc (struct dwarf_cursor* dwarf, unw_word_t sc_addr)
{
  uint32_t size;
  unw_addr_space_t as = dwarf->as;
  unw_accessors_t *a = unw_get_accessors_int (as);
  void *arg = dwarf->as_arg;
  unw_word_t res_addr = sc_addr + LINUX_SC_RESERVED_OFF;

  /*
   * Max possible size of reserved section is 4096. Jump by size of each record
   * until the SVE signal context section is found.
   */
  for(unw_word_t section_off = 0; section_off < 4096; section_off += size)
    {
      uint32_t magic;
      int ret;
      unw_word_t item_addr = res_addr + section_off + LINUX_SC_RESERVED_MAGIC_OFF;
      if ((ret = dwarf_readu32(as, a, &item_addr, &magic, arg)) < 0)
        return ret;
      item_addr = res_addr + section_off + LINUX_SC_RESERVED_SIZE_OFF;
      if ((ret = dwarf_readu32(as, a, &item_addr, &size, arg)) < 0)
        return ret;

      switch(magic)
        {
          case 0:
            /* End marker, size must be 0 */
            return size ? -UNW_EUNSPEC : 1;

          /* Magic number marking the SVE context section */
          case 0x53564501:
            /* Must be big enough so that the 16 bit VL value can be accessed */
            if (size < LINUX_SC_RESERVED_SVE_VL_OFF + 2)
              return -UNW_EUNSPEC;
            dwarf->loc[UNW_AARCH64_VG] = DWARF_MEM_LOC(c->dwarf, res_addr + section_off +
                                                       LINUX_SC_RESERVED_SVE_VL_OFF);
            return 1;

          default:
            /* Don't care about any of the other sections */
            break;
        }

      /* Every record the kernel writes is a non-zero multiple of 16 bytes.
         Anything else is not a signal frame, and a size of 0 would loop
         here forever.  */
      if (size < 16 || (size % 16) != 0)
        return -UNW_EUNSPEC;
   }
   return 1;
}
#else
static int
get_sve_vl_signal_loc (struct dwarf_cursor* dwarf, unw_word_t sc_addr)
{
   return 1;
}
#endif

static int
aarch64_handle_signal_frame (unw_cursor_t *cursor)
{
  struct cursor *c = (struct cursor *) cursor;
  int i, ret;
  unw_word_t sp_addr = c->dwarf.cfa;
  unw_word_t sc_addr;

  ret = unw_is_signal_frame (cursor);
  if (ret > 0)
    {
      c->sigcontext_format = SCF_FORMAT;
#if defined(__QNXNTO__)
      /*
       * The QNX signal trampoline receives a pointer to a _sighandler_info
       * struct in r19, which it breaks apart and passes the relevant args to
       * the signal handler in r0, r1, and r2 folowing the ARM AAPCS64
       * convention, regardless of whether SA_SIGINFO is specified in sa_flags.
       * Since r0-2 are not preserved registers, their value is
       * lost by the time the unwinder gets here, but r19 is preserved so it
       * should still be valid. If full DWARF unwinding has happened.
       */
      unw_word_t x19;
      ret = dwarf_get (&c->dwarf, c->dwarf.loc[UNW_AARCH64_X19], &x19);
      if ((ret < 0) || (x19 == 0UL))
        {
          return -UNW_EUNSPEC;
        }

      ret = dwarf_get (&c->dwarf,
                       DWARF_MEM_LOC (c->dwarf, x19 + SI_UCONTEXT_OFF),
                       &sc_addr);
      if (ret < 0)
        {
          return -UNW_EUNSPEC;
        }

      sc_addr += UC_MCONTEXT_OFF;
#else
      /*
       * For non-QNX OSes the mcontext is expected to be on the signal stack,
       */
      sc_addr = sp_addr + sizeof (siginfo_t) + UC_MCONTEXT_OFF;
#endif
    }
  else
    return -UNW_EUNSPEC;

  /* Save the SP and PC to be able to return execution at this point
     later in time (unw_resume).  */
  c->sigcontext_sp = c->dwarf.cfa;
  c->sigcontext_pc = c->dwarf.ip;

  c->sigcontext_addr = sc_addr;
  c->frame_info.frame_type = UNW_AARCH64_FRAME_SIGRETURN;
  c->frame_info.cfa_reg_offset = sc_addr - sp_addr;

  for (i = 0; i < DWARF_NUM_PRESERVED_REGS; ++i)
    c->dwarf.loc[i] = DWARF_NULL_LOC;

  /* Update the dwarf cursor.
     Set the location of the registers to the corresponding addresses of the
     uc_mcontext / sigcontext structure contents.  */
  c->dwarf.loc[UNW_AARCH64_X0]  = DWARF_MEM_LOC (c->dwarf, sc_addr + SC_GPR_OFF);
  c->dwarf.loc[UNW_AARCH64_X1]  = DWARF_MEM_LOC (c->dwarf, sc_addr + SC_GPR_OFF + 8 * 1);
  c->dwarf.loc[UNW_AARCH64_X2]  = DWARF_MEM_LOC (c->dwarf, sc_addr + SC_GPR_OFF + 8 * 2);
  c->dwarf.loc[UNW_AARCH64_X3]  = DWARF_MEM_LOC (c->dwarf, sc_addr + SC_GPR_OFF + 8 * 3);
  c->dwarf.loc[UNW_AARCH64_X4]  = DWARF_MEM_LOC (c->dwarf, sc_addr + SC_GPR_OFF + 8 * 4);
  c->dwarf.loc[UNW_AARCH64_X5]  = DWARF_MEM_LOC (c->dwarf, sc_addr + SC_GPR_OFF + 8 * 5);
  c->dwarf.loc[UNW_AARCH64_X6]  = DWARF_MEM_LOC (c->dwarf, sc_addr + SC_GPR_OFF + 8 * 6);
  c->dwarf.loc[UNW_AARCH64_X7]  = DWARF_MEM_LOC (c->dwarf, sc_addr + SC_GPR_OFF + 8 * 7);
  c->dwarf.loc[UNW_AARCH64_X8]  = DWARF_MEM_LOC (c->dwarf, sc_addr + SC_GPR_OFF + 8 * 8);
  c->dwarf.loc[UNW_AARCH64_X9]  = DWARF_MEM_LOC (c->dwarf, sc_addr + SC_GPR_OFF + 8 * 9);
  c->dwarf.loc[UNW_AARCH64_X10] = DWARF_MEM_LOC (c->dwarf, sc_addr + SC_GPR_OFF + 8 * 10);
  c->dwarf.loc[UNW_AARCH64_X11] = DWARF_MEM_LOC (c->dwarf, sc_addr + SC_GPR_OFF + 8 * 11);
  c->dwarf.loc[UNW_AARCH64_X12] = DWARF_MEM_LOC (c->dwarf, sc_addr + SC_GPR_OFF + 8 * 12);
  c->dwarf.loc[UNW_AARCH64_X13] = DWARF_MEM_LOC (c->dwarf, sc_addr + SC_GPR_OFF + 8 * 13);
  c->dwarf.loc[UNW_AARCH64_X14] = DWARF_MEM_LOC (c->dwarf, sc_addr + SC_GPR_OFF + 8 * 14);
  c->dwarf.loc[UNW_AARCH64_X15] = DWARF_MEM_LOC (c->dwarf, sc_addr + SC_GPR_OFF + 8 * 15);
  c->dwarf.loc[UNW_AARCH64_X16] = DWARF_MEM_LOC (c->dwarf, sc_addr + SC_GPR_OFF + 8 * 16);
  c->dwarf.loc[UNW_AARCH64_X17] = DWARF_MEM_LOC (c->dwarf, sc_addr + SC_GPR_OFF + 8 * 17);
  c->dwarf.loc[UNW_AARCH64_X18] = DWARF_MEM_LOC (c->dwarf, sc_addr + SC_GPR_OFF + 8 * 18);
  c->dwarf.loc[UNW_AARCH64_X19] = DWARF_MEM_LOC (c->dwarf, sc_addr + SC_GPR_OFF + 8 * 19);
  c->dwarf.loc[UNW_AARCH64_X20] = DWARF_MEM_LOC (c->dwarf, sc_addr + SC_GPR_OFF + 8 * 20);
  c->dwarf.loc[UNW_AARCH64_X21] = DWARF_MEM_LOC (c->dwarf, sc_addr + SC_GPR_OFF + 8 * 21);
  c->dwarf.loc[UNW_AARCH64_X22] = DWARF_MEM_LOC (c->dwarf, sc_addr + SC_GPR_OFF + 8 * 22);
  c->dwarf.loc[UNW_AARCH64_X23] = DWARF_MEM_LOC (c->dwarf, sc_addr + SC_GPR_OFF + 8 * 23);
  c->dwarf.loc[UNW_AARCH64_X24] = DWARF_MEM_LOC (c->dwarf, sc_addr + SC_GPR_OFF + 8 * 24);
  c->dwarf.loc[UNW_AARCH64_X25] = DWARF_MEM_LOC (c->dwarf, sc_addr + SC_GPR_OFF + 8 * 25);
  c->dwarf.loc[UNW_AARCH64_X26] = DWARF_MEM_LOC (c->dwarf, sc_addr + SC_GPR_OFF + 8 * 26);
  c->dwarf.loc[UNW_AARCH64_X27] = DWARF_MEM_LOC (c->dwarf, sc_addr + SC_GPR_OFF + 8 * 27);
  c->dwarf.loc[UNW_AARCH64_X28] = DWARF_MEM_LOC (c->dwarf, sc_addr + SC_GPR_OFF + 8 * 28);
  c->dwarf.loc[UNW_AARCH64_X29] = DWARF_MEM_LOC (c->dwarf, sc_addr + SC_X29_OFF);
  c->dwarf.loc[UNW_AARCH64_X30] = DWARF_MEM_LOC (c->dwarf, sc_addr + SC_X30_OFF);
  c->dwarf.loc[UNW_AARCH64_SP]  = DWARF_MEM_LOC (c->dwarf, sc_addr + SC_SP_OFF);
  c->dwarf.loc[UNW_AARCH64_PC]  = DWARF_MEM_LOC (c->dwarf, sc_addr + SC_PC_OFF);
  c->dwarf.loc[UNW_AARCH64_PSTATE]  = DWARF_MEM_LOC (c->dwarf, sc_addr + SC_PSTATE_OFF);
  c->dwarf.loc[UNW_AARCH64_VG]  = DWARF_NULL_LOC;

  /* Set SP/CFA and PC/IP.  */
  if ((ret = dwarf_get (&c->dwarf, c->dwarf.loc[UNW_AARCH64_SP], &c->dwarf.cfa)) < 0)
    return ret;
  if ((ret = dwarf_get (&c->dwarf, c->dwarf.loc[UNW_AARCH64_PC], &c->dwarf.ip)) < 0)
    return ret;

  c->dwarf.pi_valid = 0;
  c->dwarf.use_prev_instr = 0;

  return get_sve_vl_signal_loc (&c->dwarf, sc_addr);
}

static int
aarch64_step (unw_cursor_t *cursor)
{
  struct cursor *c = (struct cursor *) cursor;
  int validate = c->validate;
  unw_word_t fp = 0;
  int ret;

  Debug (1, "(cursor=%p, ip=0x%016lx, cfa=0x%016lx))\n",
         c, c->dwarf.ip, c->dwarf.cfa);

  /* Validate all addresses before dereferencing. */
  c->validate = 1;

  /* Check if this is a signal frame. */
  ret = unw_is_signal_frame (cursor);
  Debug(1, "unw_is_signal_frame()=%d\n", ret);
  if (ret > 0)
    {
      c->dwarf.next_to_signal_frame = 0;
      c->dwarf.cfa_is_unreliable = 0;
      return aarch64_handle_signal_frame (cursor);
    }
  else if (unlikely (ret < 0))
    {
      /* IP points to non-mapped memory. */
      /* This is probably SIGBUS. */
      /* Try to load LR in IP to recover. */
      Debug(1, "Invalid address found in the call stack: 0x%lx\n", c->dwarf.ip);
      dwarf_get (&c->dwarf, c->dwarf.loc[UNW_AARCH64_X30], &c->dwarf.ip);
    }

  ret = dwarf_get (&c->dwarf, c->dwarf.loc[UNW_AARCH64_X29], &fp);
  if (ret == 0 && fp == 0)
    {
      /* Procedure Call Standard for the ARM 64-bit Architecture (AArch64)
       * specifies that the end of the frame record chain is indicated by
       * the address zero in the address for the previous frame.
       *
       * Do this before attempting the DWARF stepping because returning 0
       * indicates the current frame is one-past-the-end of the frame sequence.
       * It's not really possible to advance the cursor past the last frame, so
       * don't even try.
       */
      c->dwarf.ip = 0;
      Debug (1, "NULL frame pointer X29 loc, returning 0\n");
      return 0;
    }

  /* Try DWARF-based unwinding... */
  c->dwarf.next_to_signal_frame = c->sigcontext_format == SCF_FORMAT;
  c->sigcontext_format = AARCH64_SCF_NONE;
  ret = dwarf_step (&c->dwarf);
  c->dwarf.cfa_is_unreliable = c->dwarf.next_to_signal_frame ? 1 : 0;
  Debug(1, "dwarf_step()=%d\n", ret);

  /* Restore default memory validation state */
  c->validate = validate;

  if (ret < 0 && ret != -UNW_ENOINFO)
    {
      Debug (2, "failure in dwarf_step(), returning %d\n", ret);
      return ret;
	}

  if (unlikely (ret < 0))
    {
      /* DWARF failed. */

      /*
       * We could get here because of missing/bad unwind information.
       * Validate all addresses before dereferencing.
       */
      if (c->dwarf.as == unw_local_addr_space)
        {
          c->validate = 1;
        }

      if (_is_plt_entry (&c->dwarf))
        {
          Debug (2, "found plt entry\n");
          c->frame_info.frame_type = UNW_AARCH64_FRAME_STANDARD;
        }
#if defined __QNX__
      else if (is_qnx_kercall(&c->dwarf))
        {
          Debug (2, "found qnx kernel call, fallback to use link register\n");
          c->frame_info.frame_type = UNW_AARCH64_FRAME_GUESSED;
        }
#endif
      else
        {
	  /* Try use frame record. */
          c->frame_info.frame_type = UNW_AARCH64_FRAME_GUESSED;
	}

      frame_state_t fs = get_frame_state(cursor);

      /* The vector length is the same in the caller, whose CFI may need
         it, e.g. to find SVE registers saved on the stack.  */
      dwarf_loc_t vg_loc = c->dwarf.loc[UNW_AARCH64_VG];

      /* Without the start of the function, e.g. in a stripped library,
         it is not known whether it has created a frame record.  A frame
         that is suspended at a call, rather than interrupted by a signal,
         is past its prologue, and the call has overwritten LR, so LR is
         of no use: rely on the frame record at FP.  */
      if (fs.loc == NONE && !fs.start_known && c->dwarf.use_prev_instr)
        {
          Debug (2, "start of function unknown, assuming frame record at FP\n");
          fs.loc = AT_FP;
        }

      /* Prefer using frame record. The LR value is stored at an offset of
         8 into the frame record.  */
      if (fs.loc != NONE)
        {
          unw_word_t sp = 0;

          if (fs.loc == AT_FP)
            {
              /* X29 points to frame record.  */
              ret = dwarf_get (&c->dwarf, c->dwarf.loc[UNW_AARCH64_X29], &fp);
              if (unlikely (ret == 0))
                {
                  if (fp == 0)
                    {
                      /* Procedure Call Standard for the ARM 64-bit Architecture (AArch64)
                       * specifies that the end of the frame record chain is indicated by
                       * the address zero in the address for the previous frame.
                       */
                      c->dwarf.ip = 0;
                      Debug (2, "NULL frame pointer X29 loc, returning 0\n");
                      return 0;
                    }
                }

              for (int i = 0; i < DWARF_NUM_PRESERVED_REGS; ++i)
                c->dwarf.loc[i] = DWARF_NULL_LOC;
              c->dwarf.loc[UNW_AARCH64_VG] = vg_loc;

              /* Frame record holds X29 and X30 values.  */
              c->dwarf.loc[UNW_AARCH64_X29] = DWARF_MEM_LOC (c->dwarf, fp);
              c->dwarf.loc[UNW_AARCH64_X30] = DWARF_MEM_LOC (c->dwarf, fp + 8);
            }
          else
            {
              /* Frame record stored but not pointed to by X29, use SP.  */
              ret = dwarf_get (&c->dwarf, c->dwarf.loc[UNW_AARCH64_SP], &sp);
              if (ret < 0)
                return ret;

              for (int i = 0; i < DWARF_NUM_PRESERVED_REGS; ++i)
                c->dwarf.loc[i] = DWARF_NULL_LOC;
              c->dwarf.loc[UNW_AARCH64_VG] = vg_loc;

              c->frame_info.cfa_reg_offset = fs.offset;
              c->frame_info.cfa_reg_sp = 1;

              c->dwarf.loc[UNW_AARCH64_X29] = DWARF_MEM_LOC (c->dwarf, sp + fs.offset);
              c->dwarf.loc[UNW_AARCH64_X30] = DWARF_MEM_LOC (c->dwarf, sp + fs.offset + 8);
            }

          c->dwarf.loc[UNW_AARCH64_PC] = c->dwarf.loc[UNW_AARCH64_X30];

          /* Set SP/CFA and PC/IP.  */
          if (fs.cfa_known)
            {
              /* The prologue was followed: the caller's SP is known
                 exactly, relative to the frame record.  */
              unw_word_t base = (fs.loc == AT_FP) ? fp : sp;
              unw_word_t record = (fs.loc == AT_FP) ? fp : sp + fs.offset;
              c->dwarf.cfa = base + fs.cfa_offset;

              c->frame_info.cfa_reg_sp = (fs.loc == AT_FP) ? 0 : 1;
              c->frame_info.cfa_reg_offset = fs.cfa_offset;
              c->frame_info.fp_cfa_offset = (int) (record - c->dwarf.cfa);
              c->frame_info.lr_cfa_offset = (int) (record + 8 - c->dwarf.cfa);
              c->frame_info.sp_cfa_offset = -1;
            }
          else
            {
              /* Approximate the caller's SP by its FP.  unw_backtrace()
                 cannot replay that from frame_info, so let it fall back
                 to unw_step() for this frame.  */
              ret = dwarf_get (&c->dwarf, c->dwarf.loc[UNW_AARCH64_X29], &c->dwarf.cfa);
              if (ret < 0)
                return ret;
              c->frame_info.frame_type = UNW_AARCH64_FRAME_OTHER;
            }
          ret = dwarf_get (&c->dwarf, c->dwarf.loc[UNW_AARCH64_PC], &c->dwarf.ip);
          if (ret == 0)
            {
              /* A zero return address in the frame record marks the
                 outermost frame, as for the DWARF and LR paths.  */
              ret = (c->dwarf.ip == 0) ? 0 : 1;
              /* The IP is a return address now.  */
              c->dwarf.use_prev_instr = 1;
            }
          Debug (2, "fallback, CFA = 0x%016lx, IP = 0x%016lx returning %d\n",
            c->dwarf.cfa, c->dwarf.ip, ret);
          return ret;
        }

      /* No frame record, fallback to link register (X30).  */
      c->frame_info.cfa_reg_sp = (fs.offset > 0) ? 1 : 0;
      c->frame_info.cfa_reg_offset = fs.offset;
      c->frame_info.fp_cfa_offset = -1;
      c->frame_info.lr_cfa_offset = -1;
      c->frame_info.sp_cfa_offset = -1;
      c->dwarf.loc[UNW_AARCH64_PC] = c->dwarf.loc[UNW_AARCH64_X30];
      c->dwarf.loc[UNW_AARCH64_X30] = DWARF_NULL_LOC;
      if (!DWARF_IS_NULL_LOC (c->dwarf.loc[UNW_AARCH64_PC]))
        {
          ret = dwarf_get (&c->dwarf, c->dwarf.loc[UNW_AARCH64_PC], &c->dwarf.ip);
          if (ret < 0)
            {
              Debug (2, "failed to get pc from link register: %d\n", ret);
              return ret;
            }
          /* Undo the stack frame allocation so the CFA is correct for
             the caller.  Without this adjustment, the next DWARF step
             would compute register locations from the wrong SP.  */
          if (fs.offset > 0)
            {
              c->dwarf.cfa += fs.offset;
              Debug (2, "adjusted CFA by +%d for stack frame\n", fs.offset);
            }
          Debug (2, "link register (x30) = 0x%016lx, CFA = 0x%016lx\n",
                 c->dwarf.ip, c->dwarf.cfa);
          /* The IP is a return address now.  */
          c->dwarf.use_prev_instr = 1;
          ret = 1;
        }
      else
        c->dwarf.ip = 0;
    }

  return (c->dwarf.ip == 0) ? 0 : 1;
}

int
unw_step (unw_cursor_t *cursor)
{
  struct cursor *c = (struct cursor *) cursor;
  int validate = c->validate;
  int ret;

  /* aarch64_step() turns on validation while it reads memory it cannot
     trust yet, and not every return path turns it back off. */
  ret = aarch64_step (cursor);
  c->validate = validate;
  return ret;
}

/* libunwind - a platform-independent unwind library
   Copyright (C) 2008 CodeSourcery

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

#include <stdlib.h>
#include <string.h>

#include "unwind_i.h"
#include "offsets.h"

#ifndef UNW_REMOTE_ONLY

HIDDEN inline int
mips_local_resume (unw_addr_space_t as UNUSED, unw_cursor_t *cursor, void *arg UNUSED)
{
  struct cursor *c = (struct cursor *) cursor;
  ucontext_t *uc = (ucontext_t *) c->dwarf.as_arg;

  if (c->sigcontext_addr)
    {
      /* The cursor is at the function that the signal interrupted.  Write
         the registers back to the signal frame and continue at the signal
         trampoline.  The kernel restores them then, together with the
         signal mask, HI, LO and the FPU registers.  */
      char *sc = (char *) (intptr_t) c->sigcontext_addr;

      Debug (8, "resuming at ip=%llx via sigreturn (trampoline @ %llx, sp @ %llx)\n",
             (unsigned long long) c->dwarf.ip,
             (unsigned long long) c->sigcontext_pc,
             (unsigned long long) c->sigcontext_sp);

      memcpy (sc + LINUX_SC_R0_OFF, uc->uc_mcontext.gregs,
              sizeof (uc->uc_mcontext.gregs));
      memcpy (sc + LINUX_SC_PC_OFF, &uc->uc_mcontext.pc,
              sizeof (uc->uc_mcontext.pc));

      uc->uc_mcontext.gregs[29] = (mips_reg_t) c->sigcontext_sp;
      uc->uc_mcontext.pc = (mips_reg_t) c->sigcontext_pc;
    }
  else
    Debug (8, "resuming at ip=%llx via setcontext()\n",
           (unsigned long long) c->dwarf.ip);

  setcontext (uc);
  return -UNW_EINVAL;
}

#endif /* !UNW_REMOTE_ONLY */

/* On n32, the registers have 64 bits, but unw_word_t has only 32.  So copy the
   whole register from the place where it is saved.  Returns 0 if this is not
   needed or if the value is not there.  */
static inline int
copy_saved_reg (struct cursor *c UNUSED, int reg UNUSED)
{
#if !defined(UNW_REMOTE_ONLY) && _MIPS_SIM == _ABIN32
  ucontext_t *uc = (ucontext_t *) c->dwarf.as_arg;
  dwarf_loc_t loc = c->dwarf.loc[reg];

  if (c->dwarf.as != unw_local_addr_space || DWARF_IS_NULL_LOC (loc))
    return 0;

  /* The cursor has the new SP, and the values that unw_set_reg() got for
     R4 and R5.  */
  if (reg == UNW_MIPS_R29
      || (reg == UNW_MIPS_R4 && (c->dwarf.eh_valid_mask & 1) != 0)
      || (reg == UNW_MIPS_R5 && (c->dwarf.eh_valid_mask & 2) != 0))
    return 0;

  if (DWARF_IS_REG_LOC (loc))
    uc->uc_mcontext.gregs[reg]
      = uc->uc_mcontext.gregs[DWARF_GET_REG_LOC (loc)];
  else
    uc->uc_mcontext.gregs[reg]
      = *(mips_reg_t *) (intptr_t) DWARF_GET_LOC (loc);
  return 1;
#else
  return 0;
#endif
}

static inline void
establish_machine_state (struct cursor *c)
{
  unw_addr_space_t as = c->dwarf.as;
  void *arg = c->dwarf.as_arg;
  unw_word_t val;
  int reg;

  Debug (8, "copying out cursor state\n");

  for (reg = UNW_MIPS_R0; reg <= UNW_MIPS_R31; ++reg)
    {
      Debug (16, "copying %s %d\n", unw_regname (reg), reg);
      if (copy_saved_reg (c, reg))
        continue;
      if (tdep_access_reg (c, reg, &val, 0) >= 0)
        as->acc.access_reg (as, reg, &val, 1, arg);
    }

  /* Set the PC from the cursor's IP */
  val = c->dwarf.ip;
  as->acc.access_reg (as, UNW_MIPS_PC, &val, 1, arg);
}

int
unw_resume (unw_cursor_t *cursor)
{
  struct cursor *c = (struct cursor *) cursor;

  Debug (1, "(cursor=%p)\n", c);

  if (!c->dwarf.ip)
    {
      Debug (1, "refusing to resume execution at address 0\n");
      return -UNW_EINVAL;
    }

  establish_machine_state (c);

  return (*c->dwarf.as->acc.resume) (c->dwarf.as, (unw_cursor_t *) c,
                                     c->dwarf.as_arg);
}

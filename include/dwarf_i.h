#ifndef DWARF_I_H
#define DWARF_I_H

/* This file contains definitions that cannot be used in code outside
   of libunwind.  In particular, most inline functions are here
   because otherwise they'd generate unresolved references when the
   files are compiled with inlining disabled.  */

#include <limits.h>

#include "dwarf.h"
#include "libunwind_i.h"

/* Unless we are told otherwise, assume that a "machine address" is
   the size of an unw_word_t.  */
#ifndef dwarf_addr_size
# define dwarf_addr_size(as) (sizeof (unw_word_t))
#endif

#ifndef dwarf_to_unw_regnum
# define dwarf_to_unw_regnum_map                UNW_OBJ (dwarf_to_unw_regnum_map)
extern const uint8_t dwarf_to_unw_regnum_map[DWARF_REGNUM_MAP_LENGTH];
/* REG is evaluated multiple times; it better be side-effects free!  */
# define dwarf_to_unw_regnum(reg)                                         \
  (((reg) < DWARF_REGNUM_MAP_LENGTH) ? dwarf_to_unw_regnum_map[reg] : 0)
#endif

#ifdef UNW_LOCAL_ONLY

/* In the local-only case, we can let the compiler directly access
   memory and don't need to worry about differing byte-order.  */

typedef union __attribute__ ((packed))
  {
    int8_t s8;
    int16_t s16;
    int32_t s32;
    int64_t s64;
    uint8_t u8;
    uint16_t u16;
    uint32_t u32;
    uint64_t u64;
    void *ptr;
  }
dwarf_misaligned_value_t;

static inline int
dwarf_reads8 (unw_addr_space_t as UNUSED, unw_accessors_t *a UNUSED, unw_word_t *addr,
              int8_t *val, void *arg UNUSED)
{
  dwarf_misaligned_value_t *mvp = (void *) (uintptr_t) *addr;

  *val = mvp->s8;
  *addr += sizeof (mvp->s8);
  return 0;
}

static inline int
dwarf_reads16 (unw_addr_space_t as UNUSED, unw_accessors_t *a UNUSED, unw_word_t *addr,
               int16_t *val, void *arg UNUSED)
{
  dwarf_misaligned_value_t *mvp = (void *) (uintptr_t) *addr;

  *val = mvp->s16;
  *addr += sizeof (mvp->s16);
  return 0;
}

static inline int
dwarf_reads32 (unw_addr_space_t as UNUSED, unw_accessors_t *a UNUSED, unw_word_t *addr,
               int32_t *val, void *arg UNUSED)
{
  dwarf_misaligned_value_t *mvp = (void *) (uintptr_t) *addr;

  *val = mvp->s32;
  *addr += sizeof (mvp->s32);
  return 0;
}

static inline int
dwarf_reads64 (unw_addr_space_t as UNUSED, unw_accessors_t *a UNUSED, unw_word_t *addr,
               int64_t *val, void *arg UNUSED)
{
  dwarf_misaligned_value_t *mvp = (void *) (uintptr_t) *addr;

  *val = mvp->s64;
  *addr += sizeof (mvp->s64);
  return 0;
}

static inline int
dwarf_readu8 (unw_addr_space_t as UNUSED, unw_accessors_t *a UNUSED, unw_word_t *addr,
              uint8_t *val, void *arg UNUSED)
{
  dwarf_misaligned_value_t *mvp = (void *) (uintptr_t) *addr;

  *val = mvp->u8;
  *addr += sizeof (mvp->u8);
  return 0;
}

static inline int
dwarf_readu16 (unw_addr_space_t as UNUSED, unw_accessors_t *a UNUSED, unw_word_t *addr,
               uint16_t *val, void *arg UNUSED)
{
  dwarf_misaligned_value_t *mvp = (void *) (uintptr_t) *addr;

  *val = mvp->u16;
  *addr += sizeof (mvp->u16);
  return 0;
}

static inline int
dwarf_readu32 (unw_addr_space_t as UNUSED, unw_accessors_t *a UNUSED, unw_word_t *addr,
               uint32_t *val, void *arg UNUSED)
{
  dwarf_misaligned_value_t *mvp = (void *) (uintptr_t) *addr;

  *val = mvp->u32;
  *addr += sizeof (mvp->u32);
  return 0;
}

static inline int
dwarf_readu64 (unw_addr_space_t as UNUSED, unw_accessors_t *a UNUSED, unw_word_t *addr,
               uint64_t *val, void *arg UNUSED)
{
  dwarf_misaligned_value_t *mvp = (void *) (uintptr_t) *addr;

  *val = mvp->u64;
  *addr += sizeof (mvp->u64);
  return 0;
}

#else /* !UNW_LOCAL_ONLY */

static inline int
dwarf_readu8 (unw_addr_space_t as, unw_accessors_t *a, unw_word_t *addr,
              uint8_t *valp, void *arg)
{
  unw_word_t val, aligned_addr = *addr & (~sizeof (unw_word_t) + 1);
  unw_word_t off = *addr - aligned_addr;
  int ret;

  *addr += 1;
  ret = (*a->access_mem) (as, aligned_addr, &val, 0, arg);
#if UNW_BYTE_ORDER == UNW_LITTLE_ENDIAN
  val >>= 8*off;
#else
  val >>= 8*(sizeof (unw_word_t) - 1 - off);
#endif
  *valp = (uint8_t) val;
  return ret;
}

static inline int
dwarf_readu16 (unw_addr_space_t as, unw_accessors_t *a, unw_word_t *addr,
               uint16_t *val, void *arg)
{
  uint8_t v0, v1;
  int ret;

  if ((ret = dwarf_readu8 (as, a, addr, &v0, arg)) < 0
      || (ret = dwarf_readu8 (as, a, addr, &v1, arg)) < 0)
    return ret;

  if (tdep_big_endian (as))
    *val = (uint16_t) v0 << 8 | v1;
  else
    *val = (uint16_t) v1 << 8 | v0;
  return 0;
}

static inline int
dwarf_readu32 (unw_addr_space_t as, unw_accessors_t *a, unw_word_t *addr,
               uint32_t *val, void *arg)
{
  uint16_t v0, v1;
  int ret;

  if ((ret = dwarf_readu16 (as, a, addr, &v0, arg)) < 0
      || (ret = dwarf_readu16 (as, a, addr, &v1, arg)) < 0)
    return ret;

  if (tdep_big_endian (as))
    *val = (uint32_t) v0 << 16 | v1;
  else
    *val = (uint32_t) v1 << 16 | v0;
  return 0;
}

static inline int
dwarf_readu64 (unw_addr_space_t as, unw_accessors_t *a, unw_word_t *addr,
               uint64_t *val, void *arg)
{
  uint32_t v0, v1;
  int ret;

  if ((ret = dwarf_readu32 (as, a, addr, &v0, arg)) < 0
      || (ret = dwarf_readu32 (as, a, addr, &v1, arg)) < 0)
    return ret;

  if (tdep_big_endian (as))
    *val = (uint64_t) v0 << 32 | v1;
  else
    *val = (uint64_t) v1 << 32 | v0;
  return 0;
}

static inline int
dwarf_reads8 (unw_addr_space_t as, unw_accessors_t *a, unw_word_t *addr,
              int8_t *val, void *arg)
{
  uint8_t uval;
  int ret;

  if ((ret = dwarf_readu8 (as, a, addr, &uval, arg)) < 0)
    return ret;
  *val = (int8_t) uval;
  return 0;
}

static inline int
dwarf_reads16 (unw_addr_space_t as, unw_accessors_t *a, unw_word_t *addr,
               int16_t *val, void *arg)
{
  uint16_t uval;
  int ret;

  if ((ret = dwarf_readu16 (as, a, addr, &uval, arg)) < 0)
    return ret;
  *val = (int16_t) uval;
  return 0;
}

static inline int
dwarf_reads32 (unw_addr_space_t as, unw_accessors_t *a, unw_word_t *addr,
               int32_t *val, void *arg)
{
  uint32_t uval;
  int ret;

  if ((ret = dwarf_readu32 (as, a, addr, &uval, arg)) < 0)
    return ret;
  *val = (int32_t) uval;
  return 0;
}

static inline int
dwarf_reads64 (unw_addr_space_t as, unw_accessors_t *a, unw_word_t *addr,
               int64_t *val, void *arg)
{
  uint64_t uval;
  int ret;

  if ((ret = dwarf_readu64 (as, a, addr, &uval, arg)) < 0)
    return ret;
  *val = (int64_t) uval;
  return 0;
}

#endif /* !UNW_LOCAL_ONLY */

static inline int
dwarf_readw (unw_addr_space_t as, unw_accessors_t *a, unw_word_t *addr,
             unw_word_t *val, void *arg)
{
  uint32_t u32;
  uint64_t u64;
  int ret;

  switch (dwarf_addr_size (as))
    {
    case 4:
      ret = dwarf_readu32 (as, a, addr, &u32, arg);
      if (ret < 0)
        return ret;
      *val = u32;
      return ret;

    case 8:
      ret = dwarf_readu64 (as, a, addr, &u64, arg);
      if (ret < 0)
        return ret;
      *val = (unw_word_t) u64;
      return ret;

    default:
      abort ();
    }
}

/**
 * Read an unsigned "little-endian base 128" value.
 *
 * @param[in]      as   The libunwind address space sourcing data to be
 *                      interpreted.
 * @param[in]      a    The accessor functions for the address space.
 * @param[in, out] addr Pointer to the location of the source of the byte
 *                      stream to interpret as a uleb128-encoded integer.
 *                      On function return, the location in `addr` is updated
 *                      to point to one past the last byte read.
 * @param[out]     valp Pointer to the destination of the interpreted value. On
 *                      error this value remains unchanged.
 * @param[in]      arg  Caller-defined data passed through to accessor
 *                      functions when called.
 *
 * @return UNW_ESUCCESS Normal successful completion.
 * @return otherwise    An error was encountered. Usually <0.
 *
 * This function reads a stream of source bytes from address space `as` and
 * interprets them as a variable-length unsigned little-endian integral value.
 *
 * Failure modes include read errors, malformed byte streams, and potential
 * integer overflow. Since the destination is either a 32-bit or a 64-bit unsigned
 * integer (depending on the the target architecture) and the DWARF specification
 * allowes up to a 128-bit value (or, theoretically, more) valid conforming input
 * could cause overflows but in the practical case this will never happen.
 *
 * @verbatim
 * DWARF ULEB128 (Unsigned Little-Endian Base 128)
 *
 * Byte Layout (8 bits/byte, 7-bit payload, little-endian chunk order)
 *
 *    Bit:    7       6     5     4     3     2     1     0
 *        +-------+-------------------------------------------+
 *        |   C   |   D6    D5    D4    D3    D2    D1    D0  |
 *        +-------+-------------------------------------------+
 *            | 
 *            +-- Continuation bit (0x80):
 *                1 = more bytes follow
 *                0 = final (most-significant) byte
 *
 * Stream Layout
 *
 *    Value N:  [ ... | b20..b14 | b13..b7  | b6..b0   ]
 *                        |          |          |
 *                        v          v          v
 *    Stream:   +---+---------+  +---+---------+  +---+---------+
 *              | 1 | b6..b0  |->| 1 | b13..b7 |->| 0 | b20..b14|
 *              +---+---------+  +---+---------+  +---+---------+
 *               Byte 0 (LSB)     Byte 1           Byte 2 (MSB)
 * @endverbatim
 *
 * See Chapter 7.6 of the <a href="https://dwarfstd.org/doc/DWARF5.pdf">DWARF Debugging Information
 * Format specification</a> v3.
 */
static inline int
dwarf_read_uleb128 (unw_addr_space_t as, unw_accessors_t *a, unw_word_t *addr,
                    unw_word_t *valp, void *arg)
{
  unw_word_t    val = 0;
  int           shift = 0;
  int           ret;
  enum
    {
      BITS_IN_DESTINATION = sizeof(val) * CHAR_BIT,
      BITS_IN_DATA_FIELD  = 7,
      CONTINUE_BIT_MASK   = 0x80,
      DATA_BIT_MASK       = 0x7f
    };

  while (true)
    {
      unsigned char next_byte;

      /* Get the next byte from the source. */
      ret = dwarf_readu8 (as, a, addr, &next_byte, arg);
      if (ret < 0)
        {
          break;
        }
      unsigned char data_bits = next_byte & DATA_BIT_MASK;

      /*
       * Check the edge case of the last byte in the stream that could
       * possibly fit in the destination. On a 64-bit system it might have 1
       * valid bit, on a 32-bit system it might have 5 valid bits. If there
       * are more than that in the input stream, it's a fail.
       */
      int bits_available_in_destination = BITS_IN_DESTINATION - shift;
      if (bits_available_in_destination < BITS_IN_DATA_FIELD)
        {
          unsigned char max_data = (1u << bits_available_in_destination) - 1;
          if (data_bits > max_data)
            {
              ret = -UNW_EINVAL;
              break;
            }
        }

      val |= ((unw_word_t)data_bits) << shift;
      shift += BITS_IN_DATA_FIELD;

      if ((next_byte & CONTINUE_BIT_MASK) == 0)
        {
          ret = -UNW_ESUCCESS;
          *valp = val;
          break;
        }

      /*
       * Advance to the next byte in the stream. If the terminal byte hasn't
       * been seen yet and advancing would overflow the destination, fail.
       */
      if (shift > BITS_IN_DESTINATION)
        {
          ret = -UNW_EINVAL;
          break;
        }
    }

  return ret;
}

/**
 * Read a signed "little-endian base 128" value.
 *
 * @param[in]      as   The libunwind address space sourcing data to be
 *                      interpreted.
 * @param[in]      a    The accessor functions for the address space.
 * @param[in, out] addr Pointer to the location of the source of the byte
 *                      stream to interpret as a sleb128-encoded integer.
 *                      On function return, the location in `addr` is updated
 *                      to point to one past the last byte read.
 * @param[out]     valp Pointer to the destination of the interpreted value. On
 *                      error this value remains unchanged.
 * @param[in]      arg  Caller-defined data passed through to accessor
 *                      functions when called.
 *
 * @return UNW_ESUCCESS Normal successful completion.
 * @return otherwise    An error was encountered. Usually <0.
 *
 * This function reads a stream of source bytes from address space `as` and
 * interprets them as a variable-length signed little-endian integral value.
 *
 * Failure modes include read errors, malformed byte streams, and potential
 * integer overflow. Since the destination is either a 32-bit or a 64-bit signed
 * integer (depending on the the target architecture) and the DWARF specification
 * allowes up to a 128-bit value (or, theoretically, more) valid conforming input
 * could cause overflows but in the practical case this will never happen.
 *
 * @verbatim
 * DWARF SLEB128 (Signed Little-Endian Base 128, Two's Complement)
 * byte layout (8 bits/byte, 7-bit payload, little-endian chunk order)
 *
 *    Bit:    7       6     5     4     3     2     1     0
 *        +-------+-------------------------------------------+
 *        |   C   |  S/D6 | D5    D4    D3    D2    D1    D0  |
 *        +-------+-------------------------------------------+
 *            |       |
 *            |       +-- Final byte: Sign bit (1 = negative, 0 otherwise)
 *            |           All other bytes: bit 6 of data
 *            |
 *            +-- Continuation bit (0x80):
 *                1 = more bytes follow
 *                0 = final (most-significant) byte
 *
 *    Each byte in the sequence except the last carries 7 bits of data. The
 *    last byte contains 6 bits of data plus a sign bit. Bytes are ordered in
 *    sequence from least-signficant to most significant.
 *
 *    The sequence is tagged with the most-signficant bit set in all bytes
 *    except the last.
 *
 *    At no point should there be more data bits than there are bits in the
 *    destination. The last byte may contain more data bits than will fit in teh
 *    remaining bits of the destination, in which case the extra bits must be
 *    sign-extended (ie. all ones for a negative value, all zeroes for a
 *    non-negative value).
 *
 *    Stream:   +---+---------+  +---+---------+  +---+---+-----+
 *              | 1 | b6..b0  |->| 1 | b13..b7 |->| 0 | S | ... |
 *              +---+---------+  +---+---------+  +---+---+-----+
 *               Byte 0 (LSB)     Byte 1           Final Byte
 *                                                  |
 *                                                  +-- Sign-extended to
 *                                                      fill upper bits
 * @endverbatim
 *
 * See Chapter 7.6 of the <a href="https://dwarfstd.org/doc/DWARF5.pdf">DWARF Debugging Information
 * Format specification</a> v3.
 */
static inline int
dwarf_read_sleb128 (unw_addr_space_t as, unw_accessors_t *a, unw_word_t *addr,
                    unw_word_t *valp, void *arg)
{
  unw_word_t    val = 0;
  int           shift = 0;
  int           ret;
  enum
    {
      BITS_IN_DESTINATION = sizeof(val) * CHAR_BIT,
      BITS_IN_DATA_FIELD  = 7,
      CONTINUE_BIT_MASK   = 0x80,
      SIGN_BIT_MASK       = 0x40,
      DATA_BIT_MASK       = 0x7f
    };

  while (true)
    {
      unsigned char next_byte;

      /* Get the next byte from the source. */
      ret = dwarf_readu8 (as, a, addr, &next_byte, arg);
      if (ret < 0)
        {
          break;
        }
      unsigned char data_bits = next_byte & DATA_BIT_MASK;

      /*
       * Check the edge case of the final byte in the stream that can reach
       * the destination's sign bit. Any bits in data_bits above that sign
       * bit must match the sign bit itself; otherwise the value overflows.
       */
      int bits_available_in_destination = BITS_IN_DESTINATION - shift;
      if (bits_available_in_destination < BITS_IN_DATA_FIELD)
        {
          int sign_bit_pos = bits_available_in_destination - 1;
          unsigned char sign_bit = (data_bits >> sign_bit_pos) & 0x01;
          unsigned char upper_mask = (unsigned char) (DATA_BIT_MASK & ~((1u << bits_available_in_destination) - 1u));
          unsigned char expected_upper = sign_bit ? upper_mask : 0;

          if ((data_bits & upper_mask) != expected_upper)
            {
              ret = -UNW_EINVAL;
              break;
            }
        }

      val |= ((unw_word_t)data_bits) << shift;
      shift += BITS_IN_DATA_FIELD;

      if ((next_byte & CONTINUE_BIT_MASK) == 0)
        {
          /*
           * For any but the longest possible stream, sign-extend negative numbers.
           * The last few bits of the longest possible stream are handled above.
           */
          if ((shift < BITS_IN_DESTINATION) && (next_byte & SIGN_BIT_MASK))
            {
              val |= (~(unw_word_t)0) << shift;
            }

          ret = -UNW_ESUCCESS;
          *valp = val;
          break;
        }

      /*
       * Advance to the next byte in the stream. If the terminal byte hasn't
       * been seen yet and advancing would overflow the destination, fail.
       */
      if (shift > BITS_IN_DESTINATION)
        {
          ret = -UNW_EINVAL;
          break;
        }
    }

  return ret;
}
static ALWAYS_INLINE int
dwarf_read_encoded_pointer_inlined (unw_addr_space_t as, unw_accessors_t *a,
                                    unw_word_t *addr, unsigned char encoding,
                                    const unw_proc_info_t *pi,
                                    unw_word_t *valp, void *arg)
{
  unw_word_t val, initial_addr = *addr;
  uint16_t uval16;
  uint32_t uval32;
  uint64_t uval64;
  int16_t sval16 = 0;
  int32_t sval32 = 0;
  int64_t sval64 = 0;
  int ret;

  /* DW_EH_PE_omit and DW_EH_PE_aligned don't follow the normal
     format/application encoding.  Handle them first.  */
  if (encoding == DW_EH_PE_omit)
    {
      *valp = 0;
      return 0;
    }
  else if (encoding == DW_EH_PE_aligned)
    {
      int size = dwarf_addr_size (as);
      *addr = (initial_addr + size - 1) & -size;
      return dwarf_readw (as, a, addr, valp, arg);
    }

  switch (encoding & DW_EH_PE_FORMAT_MASK)
    {
    case DW_EH_PE_ptr:
      if ((ret = dwarf_readw (as, a, addr, &val, arg)) < 0)
        return ret;
      break;

    case DW_EH_PE_uleb128:
      if ((ret = dwarf_read_uleb128 (as, a, addr, &val, arg)) < 0)
        return ret;
      break;

    case DW_EH_PE_udata2:
      if ((ret = dwarf_readu16 (as, a, addr, &uval16, arg)) < 0)
        return ret;
      val = uval16;
      break;

    case DW_EH_PE_udata4:
      if ((ret = dwarf_readu32 (as, a, addr, &uval32, arg)) < 0)
        return ret;
      val = uval32;
      break;

    case DW_EH_PE_udata8:
      if ((ret = dwarf_readu64 (as, a, addr, &uval64, arg)) < 0)
        return ret;
      val = (unw_word_t) uval64;
      break;

    case DW_EH_PE_sleb128:
      if ((ret = dwarf_read_uleb128 (as, a, addr, &val, arg)) < 0)
        return ret;
      break;

    case DW_EH_PE_sdata2:
      if ((ret = dwarf_reads16 (as, a, addr, &sval16, arg)) < 0)
        return ret;
      val = sval16;
      break;

    case DW_EH_PE_sdata4:
      if ((ret = dwarf_reads32 (as, a, addr, &sval32, arg)) < 0)
        return ret;
      val = sval32;
      break;

    case DW_EH_PE_sdata8:
      if ((ret = dwarf_reads64 (as, a, addr, &sval64, arg)) < 0)
        return ret;
      val = (unw_word_t) sval64;
      break;

    default:
      Debug (1, "unexpected encoding format 0x%x\n",
             encoding & DW_EH_PE_FORMAT_MASK);
      return -UNW_EINVAL;
    }

  if (val == 0)
    {
      /* 0 is a special value and always absolute.  */
      *valp = 0;
      return 0;
    }

  switch (encoding & DW_EH_PE_APPL_MASK)
    {
    case DW_EH_PE_absptr:
      break;

    case DW_EH_PE_pcrel:
      val += initial_addr;
      break;

    case DW_EH_PE_datarel:
      /* XXX For now, assume that data-relative addresses are relative
         to the global pointer.  */
      val += pi->gp;
      break;

    case DW_EH_PE_funcrel:
      val += pi->start_ip;
      break;

    case DW_EH_PE_textrel:
      /* XXX For now we don't support text-rel values.  If there is a
         platform which needs this, we probably would have to add a
         "segbase" member to unw_proc_info_t.  */
    default:
      Debug (1, "unexpected application type 0x%x\n",
             encoding & DW_EH_PE_APPL_MASK);
      return -UNW_EINVAL;
    }

  /* Trim off any extra bits.  Assume that sign extension isn't
     required; the only place it is needed is MIPS kernel space
     addresses.  */
  if (sizeof (val) > dwarf_addr_size (as))
    {
      assert (dwarf_addr_size (as) == 4);
      val = (uint32_t) val;
    }

  if (encoding & DW_EH_PE_indirect)
    {
      unw_word_t indirect_addr = val;

      if ((ret = dwarf_readw (as, a, &indirect_addr, &val, arg)) < 0)
        return ret;
    }

  *valp = val;
  return 0;
}

#endif /* DWARF_I_H */

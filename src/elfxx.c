/* libunwind - a platform-independent unwind library
   Copyright (C) 2003-2005 Hewlett-Packard Co
   Copyright (C) 2007 David Mosberger-Tang
   Copyright 2026 Stephen M. Webb  <stephen.webb@bregmasoft.ca>
        Contributed by David Mosberger-Tang <dmosberger@gmail.com>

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

#include "libunwind_i.h"
#include "elfxx_i.h"

#include <limits.h>
#include <stdio.h>
#include <sys/param.h>

#if HAVE_LZMA
#include <lzma.h>
#endif /* HAVE_LZMA */

/**
 * A collection of data regarding a function in an ELF image.
 */
struct symbol_info
{
  const char         *name;      /**< Symbol name, NULL if st_name does not
                                      name a string in the string table */
  size_t              name_len;  /**< Number of bytes in `name` */
  const Elf_W (Sym)  *sym;       /**< Pointer to an ELF image SYMTAB entry */
  Elf_W (Addr)        start_ip;  /**< Pointer to the start address of a function */
};

/**
 * A collection of data regarding an IP being looked up in an ELF image.
 */
struct symbol_lookup_context
{
  unw_addr_space_t   as;
  unw_word_t         ip;
  struct elf_image  *ei;
  Elf_W (Addr)       load_offset;
  Elf_W (Addr)      *min_dist;
  void              *arg;
};

/**
 * A collection of data about where to write symbol information when it's found.
 */
struct symbol_callback_data
{
  char   *buf;      /**< Pointer to a buffer to contain a NTCS */
  size_t  buf_len;  /**< Number of bytes in `buf` */
};

struct ip_range_callback_data
{
  Elf_W (Addr) *start_ip;
  Elf_W (Addr) *end_ip;
};

/**
 * Function signature for symtab lookup callbacks
 */
typedef int (*symtab_lookup_function_t)(const struct symbol_lookup_context *,
                                        const struct symbol_info *,
                                        void *);

static Elf_W (Shdr)*
elf_w (section_table) (const struct elf_image *ei)
{
  Elf_W (Ehdr) *ehdr = ei->image;
  Elf_W (Off) soff;
  size_t table_size;

  soff = ehdr->e_shoff;
  table_size = (size_t) ehdr->e_shnum * ehdr->e_shentsize;
  if (soff > ei->size || table_size > ei->size - (size_t) soff)
    {
      Debug (1, "section table outside of image? (%lu + %zu > %zu)\n",
             (unsigned long) soff, table_size, ei->size);
      return NULL;
    }

  return (Elf_W (Shdr) *) ((char *) ei->image + soff);
}

static char*
elf_w (string_table) (const struct elf_image *ei, Elf_W (Word) section,
                      size_t *size)
{
  Elf_W (Ehdr) *ehdr = ei->image;
  Elf_W (Shdr) *shdr = elf_w (section_table) (ei);
  Elf_W (Shdr) *str_shdr;

  if (!shdr)
    return NULL;

  if (section >= ehdr->e_shnum)
    {
      Debug (1, "string table index outside of section table? (%lu >= %lu)\n",
             (unsigned long) section, (unsigned long) ehdr->e_shnum);
      return NULL;
    }
  str_shdr = (Elf_W (Shdr) *) ((char *) shdr
                               + (size_t) section * ehdr->e_shentsize);

  if (str_shdr->sh_offset > ei->size
      || str_shdr->sh_size > ei->size - str_shdr->sh_offset)
    {
      Debug (1, "string table outside of image? (%lu + %lu > %lu)\n",
             (unsigned long) str_shdr->sh_offset,
             (unsigned long) str_shdr->sh_size,
             (unsigned long) ei->size);
      return NULL;
    }

  Debug (16, "strtab=0x%lx\n", (long) str_shdr->sh_offset);
  *size = str_shdr->sh_size;
  return ei->image + str_shdr->sh_offset;
}

/* Return a pointer to the string at offset OFF of a string table of
   STRTAB_SIZE bytes, with its length in *LEN, or NULL if the file puts the
   string outside the table.  Name offsets come from the file, so one past
   the end of the table would otherwise be read out of the image.  */
static const char *
elf_w (string_at) (const char *strtab, size_t strtab_size, Elf_W (Word) off,
                   size_t *len)
{
  const char *str;
  const char *nul;

  if (off >= strtab_size)
    {
      Debug (1, "string offset outside of string table? (%lu >= %zu)\n",
             (unsigned long) off, strtab_size);
      return NULL;
    }

  str = strtab + off;
  nul = memchr (str, '\0', strtab_size - off);
  if (!nul)
    {
      Debug (1, "unterminated string at offset %lu of string table\n",
             (unsigned long) off);
      return NULL;
    }

  *len = (size_t) (nul - str);
  return str;
}

/* Return a pointer to the SIZE bytes at virtual address VA, which a dynamic
   section entry names, if the file contents of a PT_LOAD segment inside the
   image cover them, or NULL otherwise.  *AVAIL receives the number of bytes
   from VA to the end of that segment's file contents.  */
static const void *
elf_w (dynamic_va_to_pointer) (const struct elf_image *ei, Elf_W (Addr) va,
                               size_t size, const Elf_W (Phdr) *phdr,
                               size_t phnum, size_t *avail)
{
  for (size_t i = 0; i < phnum; ++i)
    {
      const uint8_t *seg, *seg_end;
      Elf_W (Addr) seg_off;
      size_t seg_size;

      if (phdr[i].p_type != PT_LOAD || va < phdr[i].p_vaddr)
        continue;

      seg = elf_w (get_program_segment) (ei, &phdr[i], &seg_end);
      if (!seg)
        continue;

      seg_off = va - phdr[i].p_vaddr;
      seg_size = (size_t) (seg_end - seg);
      if (seg_off > seg_size || size > seg_size - (size_t) seg_off)
        continue;

      *avail = seg_size - (size_t) seg_off;
      return seg + seg_off;
    }
  return NULL;
}

static int
elf_w (lookup_symbol_from_dynamic) (unw_addr_space_t                    as UNUSED,
                                    const struct symbol_lookup_context *context,
                                    symtab_lookup_function_t            symtab_lookup,
                                    void                               *data)

{
  struct elf_image *ei = context->ei;
  Elf_W (Addr) load_offset = context->load_offset;
  Elf_W (Ehdr) *ehdr = ei->image;
  const Elf_W (Sym) *sym = NULL, *symtab = NULL;
  const Elf_W (Phdr) *phdr;
  Elf_W (Word) sym_num = 0;
  const Elf_W (Word) *hash = NULL;
  const uint32_t *gnu_hash = NULL;
  Elf_W (Addr) symtab_va = 0, strtab_va = 0, hash_va = 0, gnu_hash_va = 0;
  size_t symtab_size = 0, strtab_size = 0, hash_size = 0, gnu_hash_size = 0;
  Elf_W (Addr) val;
  const char *strtab = NULL;
  int ret = -UNW_ENOINFO;
  size_t i;
  const Elf_W (Dyn) *dyn = NULL;
  const uint8_t *dyn_end = NULL;

  phdr = elf_w (program_header_table) (ei);
  if (!phdr)
    return -UNW_ENOINFO;

  for (i = 0; i < ehdr->e_phnum; ++i)
    if (phdr[i].p_type == PT_DYNAMIC)
      {
        dyn = (const Elf_W (Dyn) *) elf_w (get_program_segment) (ei, &phdr[i],
                                                                 &dyn_end);
        break;
      }

  if (!dyn)
    return -UNW_ENOINFO;

  /* The dynamic section comes from the file, so stop the walk at the end
     of its segment rather than at a DT_NULL that may never come.  */
  for (; (size_t) (dyn_end - (const uint8_t *) dyn) >= sizeof (*dyn)
         && dyn->d_tag != DT_NULL; ++dyn)
    {
      switch (dyn->d_tag)
        {
        case DT_SYMTAB:
          symtab_va = dyn->d_un.d_ptr;
          break;
        case DT_STRTAB:
          strtab_va = dyn->d_un.d_ptr;
          break;
        case DT_HASH:
          hash_va = dyn->d_un.d_ptr;
          break;
        case DT_GNU_HASH:
          gnu_hash_va = dyn->d_un.d_ptr;
          break;
        default:
          break;
        }
    }

  if (!symtab_va || !strtab_va || (!hash_va && !gnu_hash_va))
      return -UNW_ENOINFO;

  /* The addresses come from the file as well.  Resolve each through the
     PT_LOAD segments so that whatever it names is known to be in the image.  */
  symtab = elf_w (dynamic_va_to_pointer) (ei, symtab_va, sizeof (*symtab),
                                          phdr, ehdr->e_phnum, &symtab_size);
  strtab = elf_w (dynamic_va_to_pointer) (ei, strtab_va, 1,
                                          phdr, ehdr->e_phnum, &strtab_size);
  if (hash_va)
    hash = elf_w (dynamic_va_to_pointer) (ei, hash_va, 2 * sizeof (*hash),
                                          phdr, ehdr->e_phnum, &hash_size);
  if (gnu_hash_va)
    gnu_hash = elf_w (dynamic_va_to_pointer) (ei, gnu_hash_va,
                                              4 * sizeof (*gnu_hash),
                                              phdr, ehdr->e_phnum,
                                              &gnu_hash_size);

  if (!symtab || !strtab || (!hash && !gnu_hash))
      return -UNW_ENOINFO;

  if (elf_w (dynamic_symtab_count) (hash, hash_size, gnu_hash, gnu_hash_size,
                                    &sym_num) < 0)
    return -UNW_ENOINFO;

  /* The count comes from the hash table; keep the walk inside the segment
     that holds the symbol table.  */
  if (sym_num > symtab_size / sizeof (*symtab))
    return -UNW_ENOINFO;

  for (i = 0; i < sym_num; ++i)
    {
      sym = &symtab[i];
      if (ELF_W (ST_TYPE) (sym->st_info) == STT_FUNC && sym->st_shndx != SHN_UNDEF)
        {
          const char *name;
          size_t name_len = 0;

          val = sym->st_value;
          if (sym->st_shndx != SHN_ABS)
            val += load_offset;
          if (tdep_get_func_addr (as, val, &val, context->arg) < 0)
            continue;
          name = elf_w (string_at) (strtab, strtab_size, sym->st_name,
                                    &name_len);
          Debug (16, "0x%016lx info=0x%02x %s\n",
                 (long) val, sym->st_info, name ? name : "<unnamed>");

          struct symbol_info syminfo =
            {
              .name = name,
              .name_len = name_len,
              .sym = sym,
              .start_ip = val
            };
          ret = symtab_lookup (context, &syminfo, data);

          /* Keep going if the IP is not found in this symtab entry. */
          if (ret == -UNW_ENOINFO)
            {
              continue;
            }

          break;
        }
    }

  return ret;
}

static int
elf_w (lookup_symbol_closeness) (unw_addr_space_t                    as UNUSED,
                                 const struct symbol_lookup_context *context,
                                 symtab_lookup_function_t            symtab_lookup,
                                 void                               *data)
{
  struct elf_image *ei = context->ei;
  Elf_W (Addr) load_offset = context->load_offset;
  size_t syment_size;
  Elf_W (Ehdr) *ehdr = ei->image;
  Elf_W (Sym) *sym, *symtab, *symtab_end;
  Elf_W (Shdr) *shdr;
  Elf_W (Addr) val;
  int i, ret = -UNW_ENOINFO;
  char *strtab;
  size_t strtab_size;

  if (!elf_w (valid_object) (ei))
    return -UNW_ENOINFO;

  shdr = elf_w (section_table) (ei);
  if (!shdr)
    return -UNW_ENOINFO;

  for (i = 0; i < ehdr->e_shnum && ret == -UNW_ENOINFO; ++i)
    {
      switch (shdr->sh_type)
        {
        case SHT_SYMTAB:
        case SHT_DYNSYM:
          /* The section header comes from the file; keep the symbol table
             inside the image and make sure the walk below advances. */
          if (shdr->sh_offset > ei->size
              || shdr->sh_size > ei->size - shdr->sh_offset
              || shdr->sh_entsize < sizeof (Elf_W (Sym)))
            break;

          symtab = (Elf_W (Sym) *) ((char *) ei->image + shdr->sh_offset);
          symtab_end = (Elf_W (Sym) *) ((char *) symtab + shdr->sh_size);
          syment_size = shdr->sh_entsize;

          strtab = elf_w (string_table) (ei, shdr->sh_link, &strtab_size);
          if (!strtab)
            break;

          Debug (16, "symtab=0x%lx[%d]\n",
                 (long) shdr->sh_offset, shdr->sh_type);

          for (sym = symtab;
               sym < symtab_end
               && (size_t) ((char *) symtab_end - (char *) sym) >= sizeof (*sym);
               sym = (Elf_W (Sym) *) ((char *) sym + syment_size))
            {
              if (ELF_W (ST_TYPE) (sym->st_info) == STT_FUNC
                  && sym->st_shndx != SHN_UNDEF)
                {
                  const char *name;
                  size_t name_len = 0;

                  val = sym->st_value;
                  if (sym->st_shndx != SHN_ABS)
                    val += load_offset;
                  if (tdep_get_func_addr (as, val, &val, context->arg) < 0)
                    continue;
                  name = elf_w (string_at) (strtab, strtab_size,
                                            sym->st_name, &name_len);
                  Debug (16, "0x%016lx info=0x%02x %s\n",
                         (long) val, sym->st_info, name ? name : "<unnamed>");

                  struct symbol_info syminfo =
                    {
                      .name     = name,
                      .name_len = name_len,
                      .sym      = sym,
                      .start_ip = val
                    };
                  ret = symtab_lookup (context, &syminfo, data);

                  /* Keep going if the IP is not found in this symtab entry. */
                  if (ret == -UNW_ENOINFO)
                    {
                      continue;
                    }

                  break;
                }
            }
          break;

        default:
          break;
        }
      shdr = (Elf_W (Shdr) *) (((char *) shdr) + ehdr->e_shentsize);
    }

  /* If it wasn't found in the ELF symtab, check the synamic symtab. */
  if (ret == -UNW_ENOINFO)
    ret = elf_w (lookup_symbol_from_dynamic) (as, context, symtab_lookup, data);

  return ret;
}

/**
 * Finds the symbol in the symtab for an IP
 * @param[in]  context  Information on the IP being looked up
 * @param[in]  syminfo  Information on the SYMTAB entry found for the IP
 * @param[in]  data     Information on where to put the symbol name found
 *
 * @returns -UNW_ENOINFO if the context does not match the symtab
 * @returns -UNW_ENOMEM if the found symbol will not fit in the buffer
 * @returns UNE_ESUCCESS otherwise
 */
static int
elf_w (lookup_symbol_callback)(const struct symbol_lookup_context *context,
                               const struct symbol_info           *syminfo,
                               void                               *data)
{
  struct symbol_callback_data *d = data;
  int ret = -UNW_ENOINFO;

  if (syminfo->name == NULL)
    return ret;

  if (context->ip >= syminfo->start_ip &&
      context->ip < (syminfo->start_ip + syminfo->sym->st_size))
    {
      if ((Elf_W (Addr)) (context->ip - syminfo->start_ip) < *(context->min_dist))
        {
          *(context->min_dist) = (Elf_W (Addr)) (context->ip - syminfo->start_ip);
          char const* const sym_name     = syminfo->name;
          size_t            sym_name_len = syminfo->name_len;
          Debug (1, "candidate sym: %s@%#010lx\n", sym_name, syminfo->start_ip);
          if (sym_name_len >= d->buf_len)
            {
              Debug (1, "symbol length %zu exceeds buffer of length %zu\n",
                     sym_name_len+1, d->buf_len);
              sym_name_len = d->buf_len - 1; /* adjust for null terminator */
              ret = -UNW_ENOMEM; /* indicate truncation of symbol name */
            }
          else
            {
              ret = UNW_ESUCCESS;
            }
          memcpy(d->buf, sym_name, sym_name_len);
          d->buf[sym_name_len] = 0; /* null terminate */
        }
    }

  return ret;
}

static int
elf_w (lookup_symbol) (unw_addr_space_t as,
                       unw_word_t ip, struct elf_image *ei,
                       Elf_W (Addr) load_offset,
                       char *buf, size_t buf_len, Elf_W (Addr) *min_dist,
                       void *arg)
{
  struct symbol_lookup_context context =
    {
      .as = as,
      .ip = ip,
      .ei = ei,
      .load_offset = load_offset,
      .min_dist = min_dist,
      .arg = arg,
    };
  struct symbol_callback_data data =
    {
      .buf = buf, 
      .buf_len = buf_len,
    };
  return elf_w (lookup_symbol_closeness) (as,
                                          &context,
                                          elf_w (lookup_symbol_callback),
                                          &data);
}

static int
elf_w (lookup_ip_range_callback)(const struct symbol_lookup_context *context,
                                 const struct symbol_info *syminfo, void *data)
{
  int ret = -UNW_ENOINFO;
  struct ip_range_callback_data *d = data;

  if (context->ip < syminfo->start_ip ||
      context->ip >= (syminfo->start_ip + syminfo->sym->st_size))
    return -UNW_ENOINFO;

  if ((Elf_W (Addr)) (context->ip - syminfo->start_ip) < *(context->min_dist))
    {
      *(context->min_dist) = (Elf_W (Addr)) (context->ip - syminfo->start_ip);
      *(d->start_ip) = syminfo->start_ip;
      *(d->end_ip) = syminfo->start_ip + syminfo->sym->st_size;

      ret = UNW_ESUCCESS;
    }

  return ret;
}

static int
elf_w (lookup_ip_range)(unw_addr_space_t as,
                        unw_word_t ip, struct elf_image *ei,
                        Elf_W (Addr) load_offset, Elf_W (Addr) *start_ip,
                        Elf_W (Addr) *end_ip, Elf_W (Addr) *min_dist,
                        void *arg)
{
  struct symbol_lookup_context context =
    {
      .as = as,
      .ip = ip,
      .ei = ei,
      .load_offset = load_offset,
      .min_dist = min_dist,
      .arg = arg,
    };
  struct ip_range_callback_data data =
    {
      .start_ip = start_ip,
      .end_ip = end_ip
    };
  return elf_w (lookup_symbol_closeness) (as,
                                          &context,
                                          elf_w (lookup_ip_range_callback),
                                          &data);
}

static Elf_W (Addr)
elf_w (get_load_offset) (struct elf_image *ei, unsigned long segbase)
{
  Elf_W (Addr) offset = 0;
  Elf_W (Ehdr) *ehdr;
  Elf_W (Phdr) *phdr;
  int i;
  // mapoff is obtained from mmap information, so it is always aligned on a page size.
  // PT_LOAD program headers p_offset however is not guaranteed to be aligned on a
  // page size, ld.lld generate libraries where this is not the case. So we must
  // make sure we compare both values with the same alignment.
  unsigned long pagesize_alignment_mask = ~(unw_page_size - 1UL);

  ehdr = ei->image;
  phdr = elf_w (program_header_table) (ei);
  if (!phdr)
    return offset;

  for (i = 0; i < ehdr->e_phnum; ++i)
    if (phdr[i].p_type == PT_LOAD && phdr[i].p_flags & PF_X)
      {
        offset = segbase - phdr[i].p_vaddr + (phdr[i].p_offset & (~pagesize_alignment_mask));
        break;
      }

  return offset;
}

#if HAVE_LZMA

#define XZ_MAX_ALLOCS 16
struct xz_allocator_data {
  struct {
    void   *ptr;
    size_t  size;
  } allocations[XZ_MAX_ALLOCS];
  uint8_t n_allocs;
};

static void*
xz_alloc (void *opaque, size_t nmemb, size_t size)
{
  struct xz_allocator_data *data = opaque;
  if (XZ_MAX_ALLOCS == data->n_allocs)
    return NULL;
  size = UNW_ALIGN(size * nmemb, unw_page_size);
  void *ptr;
  GET_MEMORY (ptr, size);
  if (!ptr) return ptr;
  data->allocations[data->n_allocs].ptr  = ptr;
  data->allocations[data->n_allocs].size = size;
  ++data->n_allocs;
  return ptr;
}

static void
xz_free (void *opaque, void *ptr)
{
  struct xz_allocator_data *data = opaque;
  for (uint8_t i = data->n_allocs; i-- > 0;)
    {
      if (data->allocations[i].ptr == ptr)
        {
          mi_munmap (ptr, data->allocations[i].size);
          --data->n_allocs;
          if (i != data->n_allocs)
            {
              data->allocations[i] = data->allocations[data->n_allocs];
            }
          return;
        }
    }
}

static void
xz_free_all (struct xz_allocator_data *data)
{
  while (data->n_allocs-- > 0)
    {
      mi_munmap (data->allocations[data->n_allocs].ptr, data->allocations[data->n_allocs].size);
    }
}

static size_t
xz_uncompressed_size (lzma_allocator *xz_allocator, uint8_t *compressed, size_t length)
{
  uint64_t memlimit = UINT64_MAX;
  size_t ret = 0, pos = 0;
  lzma_stream_flags options;
  lzma_index *index;

  if (length < LZMA_STREAM_HEADER_SIZE)
    return 0;

  uint8_t *footer = compressed + length - LZMA_STREAM_HEADER_SIZE;
  if (lzma_stream_footer_decode (&options, footer) != LZMA_OK)
    return 0;

  if (length < LZMA_STREAM_HEADER_SIZE + options.backward_size)
    return 0;

  uint8_t *indexdata = footer - options.backward_size;
  if (lzma_index_buffer_decode (&index, &memlimit, xz_allocator, indexdata,
                                &pos, options.backward_size) != LZMA_OK)
    return 0;

  if (lzma_index_size (index) == options.backward_size)
    {
      ret = lzma_index_uncompressed_size (index);
    }

  lzma_index_end (index, xz_allocator);
  return ret;
}

static int
elf_w (extract_minidebuginfo) (struct elf_image *ei, struct elf_image *mdi)
{
  Elf_W (Shdr) *shdr;
  uint8_t *compressed = NULL;
  uint64_t memlimit = UINT64_MAX; /* no memory limit */
  size_t compressed_len, uncompressed_len;

  struct xz_allocator_data allocator_data;
  lzma_allocator xz_allocator =
  {
    .alloc  = xz_alloc,
    .free   = xz_free,
    .opaque = &allocator_data
  };
  memset (&allocator_data, 0, sizeof(allocator_data));

  shdr = elf_w (find_section) (ei, ".gnu_debugdata");
  if (!shdr)
    return 0;

  compressed = ((uint8_t *) ei->image) + shdr->sh_offset;
  compressed_len = shdr->sh_size;

  uncompressed_len = xz_uncompressed_size (&xz_allocator, compressed, compressed_len);
  if (uncompressed_len == 0)
    {
      xz_free_all (&allocator_data);
      Debug (1, "invalid .gnu_debugdata contents\n");
      return 0;
    }

  mdi->size = uncompressed_len;
  GET_MEMORY (mdi->image, uncompressed_len);

  if (!mdi->image)
    {
      xz_free_all (&allocator_data);
      return 0;
    }

  size_t in_pos = 0, out_pos = 0;
  lzma_ret lret;
  lret = lzma_stream_buffer_decode (&memlimit, 0, &xz_allocator,
                                    compressed, &in_pos, compressed_len,
                                    mdi->image, &out_pos, mdi->size);
  xz_free_all (&allocator_data);

  if (lret != LZMA_OK)
    {
      Debug (1, "LZMA decompression failed: %d\n", lret);
      mi_munmap (mdi->image, mdi->size);
      return 0;
    }

  return 1;
}
#else
static int
elf_w (extract_minidebuginfo) (struct elf_image *ei UNUSED, struct elf_image *mdi UNUSED)
{
  return 0;
}
#endif /* !HAVE_LZMA */

/* Find the ELF image that contains IP and return the "closest"
   procedure name, if there is one.  With some caching, this could be
   sped up greatly, but until an application materializes that's
   sensitive to the performance of this routine, why bother...  */

HIDDEN int
elf_w (get_proc_name_in_image) (unw_addr_space_t as, struct elf_image *ei,
                       unsigned long segbase,
                       unw_word_t ip,
                       char *buf, size_t buf_len, unw_word_t *offp, void *arg)
{
  Elf_W (Addr) load_offset;
  Elf_W (Addr) min_dist = ~(Elf_W (Addr))0;
  int ret;

  load_offset = elf_w (get_load_offset) (ei, segbase);
  ret = elf_w (lookup_symbol) (as, ip, ei, load_offset, buf, buf_len, &min_dist, arg);

  /* If the ELF image has MiniDebugInfo embedded in it, look up the symbol in
     there as well and replace the previously found if it is closer. */
  struct elf_image mdi;
  if (elf_w (extract_minidebuginfo) (ei, &mdi))
    {
      int ret_mdi = elf_w (lookup_symbol) (as, ip, &mdi, load_offset, buf,
                                           buf_len, &min_dist, arg);

      /* Closer symbol was found (possibly truncated). */
      if (ret_mdi == 0 || ret_mdi == -UNW_ENOMEM)
        {
          ret = ret_mdi;
        }

      mi_munmap (mdi.image, mdi.size);
    }

  if (min_dist >= ei->size)
    return -UNW_ENOINFO;                /* not found */
  if (offp)
    *offp = min_dist;
  return ret;
}

HIDDEN int
elf_w (get_proc_name) (unw_addr_space_t as, pid_t pid, unw_word_t ip,
                       char *buf, size_t buf_len, unw_word_t *offp, void *arg)
{
  unsigned long segbase, mapoff;
  struct elf_image ei;
  int ret;
  char file[PATH_MAX];

  ret = tdep_get_elf_image (as, &ei, pid, ip, &segbase, &mapoff, file, PATH_MAX, arg);
  if (ret < 0)
    return ret;

  ret = elf_w (load_debuginfo) (file, &ei, 1);
  if (ret < 0)
    return ret;

  ret = elf_w (get_proc_name_in_image) (as, &ei, segbase, ip, buf, buf_len, offp, arg);

  mi_munmap (ei.image, ei.size);
  ei.image = NULL;

  return ret;
}

HIDDEN int
elf_w (get_proc_ip_range_in_image) (unw_addr_space_t as, struct elf_image *ei,
                       unsigned long segbase,
                       unw_word_t ip,
                       unw_word_t *start, unw_word_t *end, void *arg)
{
  Elf_W (Addr) load_offset;
  Elf_W (Addr) min_dist = ~(Elf_W (Addr))0;
  int ret;

  load_offset = elf_w (get_load_offset) (ei, segbase);
  ret = elf_w (lookup_ip_range) (as, ip, ei, load_offset, start, end, &min_dist, arg);

  /* If the ELF image has MiniDebugInfo embedded in it, look up the symbol in
     there as well and replace the previously found if it is closer. */
  struct elf_image mdi;
  if (elf_w (extract_minidebuginfo) (ei, &mdi))
    {
      int ret_mdi = elf_w (lookup_ip_range) (as, ip, &mdi, load_offset, start,
                                             end, &min_dist, arg);

      /* Closer symbol was found (possibly truncated). */
      if (ret_mdi == 0 || ret_mdi == -UNW_ENOMEM)
        {
          ret = ret_mdi;
        }

      mi_munmap (mdi.image, mdi.size);
    }

  if (min_dist >= ei->size)
    return -UNW_ENOINFO;                /* not found */
  return ret;
}

HIDDEN int
elf_w (get_proc_ip_range) (unw_addr_space_t as, pid_t pid, unw_word_t ip,
                           unw_word_t *start, unw_word_t *end, void *arg)
{
  unsigned long segbase, mapoff;
  struct elf_image ei;
  int ret;
  char file[PATH_MAX];

  ret = tdep_get_elf_image (as, &ei, pid, ip, &segbase, &mapoff, file, PATH_MAX, arg);
  if (ret < 0)
    return ret;

  ret = elf_w (load_debuginfo) (file, &ei, 1);
  if (ret < 0)
    return ret;

  ret = elf_w (get_proc_ip_range_in_image) (as, &ei, segbase, ip, start, end, arg);

  mi_munmap (ei.image, ei.size);
  ei.image = NULL;

  return ret;
}

HIDDEN int
elf_w (get_elf_filename) (unw_addr_space_t as UNUSED, pid_t pid, unw_word_t ip,
                          char *buf, size_t buf_len, unw_word_t *offp, void *arg)
{
  unsigned long segbase, mapoff;
  int ret = UNW_ESUCCESS;

  // use NULL to no map elf image
  ret = tdep_get_elf_image (as, NULL, pid, ip, &segbase, &mapoff, buf, buf_len, arg);
  if (ret < 0)
    return ret;

  if (offp)
      *offp = ip - segbase + mapoff;
  return ret;
}

HIDDEN Elf_W (Shdr)*
elf_w (find_section) (const struct elf_image *ei, const char* secname)
{
  Elf_W (Ehdr) *ehdr = ei->image;
  Elf_W (Shdr) *shdr;
  char *strtab;
  size_t strtab_size;
  int i;

  if (!elf_w (valid_object) (ei))
    return 0;

  shdr = elf_w (section_table) (ei);
  if (!shdr)
    return 0;

  strtab = elf_w (string_table) (ei, ehdr->e_shstrndx, &strtab_size);
  if (!strtab)
    return 0;

  for (i = 0; i < ehdr->e_shnum; ++i)
    {
      size_t name_len;
      const char *name = elf_w (string_at) (strtab, strtab_size,
                                            shdr->sh_name, &name_len);

      if (name != NULL && strcmp (name, secname) == 0)
        {
          if (shdr->sh_offset > ei->size
              || shdr->sh_size > ei->size - shdr->sh_offset)
            {
              Debug (1, "section \"%s\" outside image? (0x%lx + 0x%lx > 0x%lx)\n",
                     secname,
                     (unsigned long) shdr->sh_offset,
                     (unsigned long) shdr->sh_size,
                     (unsigned long) ei->size);
              return 0;
            }

          Debug (16, "found section \"%s\" at 0x%lx\n",
                 secname, (unsigned long) shdr->sh_offset);
          return shdr;
        }

      shdr = (Elf_W (Shdr) *) (((char *) shdr) + ehdr->e_shentsize);
    }

  /* section not found */
  return 0;
}


static char *
elf_w (add_hex_byte) (char *str, uint8_t byte)
{
  const char hex[] = "0123456789abcdef";

  *str++ = hex[byte >> 4];
  *str++ = hex[byte & 0xf];
  *str = 0;

  return str;
}


static int
elf_w (find_build_id_path) (const struct elf_image *ei, char *path, unsigned path_len)
{
/*
 * build-id is only available on GNU plaforms. So on non-GNU platforms this
 * function just returns fail (-1).
 */
#if defined(ELF_NOTE_GNU) && defined(NT_GNU_BUILD_ID)
  const Elf_W (Ehdr) *ehdr = ei->image;
  const Elf_W (Phdr) *phdr;
  unsigned i;

  if (!elf_w (valid_object) (ei))
    return -1;

  phdr = elf_w (program_header_table) (ei);
  if (!phdr)
    return -1;

  for (i = 0; i < ehdr->e_phnum; ++i, ++phdr)
    {
      const uint8_t *notes;
      const uint8_t *notes_end;

      /* The build-id is in a note section */
      if (phdr->p_type != PT_NOTE)
        continue;

      notes = elf_w (get_program_segment) (ei, phdr, &notes_end);

      while((size_t) (notes_end - notes) >= sizeof(Elf_W(Nhdr)))
        {
          const char prefix[] = "/usr/lib/debug/.build-id/";

          /* See "man 5 elf" for notes about alignment in Nhdr */
          const Elf_W(Nhdr) *nhdr = (const Elf_W(Nhdr) *) notes;
          const Elf_W(Word) namesz = nhdr->n_namesz;
          const Elf_W(Word) descsz = nhdr->n_descsz;
          const size_t nameasz = UNW_ALIGN(namesz, 4); /* Aligned size */
          const size_t descasz = UNW_ALIGN(descsz, 4);
          const size_t avail = (size_t) (notes_end - notes) - sizeof(*nhdr);
          const char *name = (const char *) (nhdr + 1);
          const uint8_t *desc = (const uint8_t *) name + nameasz;
          unsigned j;

          /* The note sizes come from the file: keep name and desc inside the
             segment, as _UCD_elf_visit_notes() does for core file notes. */
          if (nameasz > avail || descasz > avail - nameasz)
            break;

          notes += sizeof(*nhdr) + nameasz + descasz;

          if ((namesz != sizeof(ELF_NOTE_GNU)) ||  /* Spec says must be "GNU" with a NULL */
              (nhdr->n_type != NT_GNU_BUILD_ID) || /* Spec says must be NT_GNU_BUILD_ID   */
              (descsz == 0) ||                     /* Need at least one byte of build-id  */
              (strcmp(name, ELF_NOTE_GNU) != 0))   /* Must be "GNU" with NULL termination */
            continue;

          /* Validate that we have enough space */
          if (path_len < (sizeof(prefix) +     /* Path prefix inc NULL */
                          2 +                  /* Subdirectory         */
                          1 +                  /* Directory separator  */
                          (2 * (descsz - 1)) + /* Leaf filename        */
                          6))                  /* .debug extension     */
            return -1;

          memcpy(path, prefix, sizeof(prefix));

          path = elf_w (add_hex_byte) (path + sizeof(prefix) - 1, *desc);
          *path++ = '/';

          for(j = 1, ++desc; j < descsz; ++j, ++desc)
            path = elf_w (add_hex_byte) (path, *desc);

          strcat(path, ".debug");

          return 0;
        }
    }
#endif /* defined(ELF_NOTE_GNU) */

  return -1;
}

/* Compute the CRC-32 checksum stored in a .gnu_debuglink section.
 *
 * This is the ordinary CRC-32 (the reversed 0x04c11db7 polynomial, as used by
 * zlib), computed over the entire contents of the separate debug file.  The
 * nibble-wide table keeps the table small at the cost of two lookups per byte.
 */
static uint32_t
debuglink_crc32 (const uint8_t *buf, size_t len)
{
  static const uint32_t table[16] =
    {
      0x00000000, 0x1db71064, 0x3b6e20c8, 0x26d930ac,
      0x76dc4190, 0x6b6b51f4, 0x4db26158, 0x5005713c,
      0xedb88320, 0xf00f9344, 0xd6d6a3e8, 0xcb61b38c,
      0x9b64c2b0, 0x86d3d2d4, 0xa00ae278, 0xbdbdf21c
    };
  uint32_t crc = 0xffffffff;
  size_t i;

  for (i = 0; i < len; ++i)
    {
      crc ^= buf[i];
      crc = (crc >> 4) ^ table[crc & 0xf];
      crc = (crc >> 4) ^ table[crc & 0xf];
    }

  return ~crc;
}

/* Load a candidate separate debug file named by a .gnu_debuglink section.
 *
 * The file is accepted only if its CRC-32 matches the one recorded in the
 * .gnu_debuglink section.  Without that check a stripped file with a matching
 * name (typically the executable itself, since the debug link need not carry
 * a .debug suffix) would be accepted in place of the real debug file, or a
 * mismatched debug file would produce bogus symbolic decodes.
 *
 * Returns 0 on success, -1 otherwise.  On failure ei->image is NULL.
 */
static int
elf_w (load_debuglink_file) (const char *file, struct elf_image *ei, uint32_t crc)
{
  uint32_t file_crc;

  if (elf_w (load_debuginfo) (file, ei, -1) != 0)
    {
      ei->image = NULL;
      return -1;
    }

  file_crc = debuglink_crc32 (ei->image, ei->size);
  if (file_crc != crc)
    {
      Debug (1, "CRC mismatch for debug file %s (%08x, expected %08x)\n",
             file, file_crc, crc);
      mi_munmap (ei->image, ei->size);
      ei->image = NULL;
      return -1;
    }

  return 0;
}

/* Load a debug section, following .gnu_debuglink if appropriate
 * Loads ei from file if not already mapped.
 * If is_local, will also search sys directories /usr/local/dbg
 *
 * Returns 0 on success, failure otherwise.
 * ei will be mapped to file or the located .gnu_debuglink from file
 */
HIDDEN int
elf_w (load_debuginfo) (const char* file, struct elf_image *ei, int is_local)
{
  int ret;
  Elf_W (Shdr) *shdr;
  Elf_W (Ehdr) *prev_image;
  off_t prev_size;
  char path[PATH_MAX];

  if (!ei->image)
    {
      ret = elf_map_image(ei, file);
      if (ret)
        return ret;
    }

  prev_image = ei->image;
  prev_size = ei->size;

  /* Ignore separate debug files which contain a .gnu_debuglink section. */
  if (is_local == -1) {
    return 0;
  }

  ret = elf_w (find_build_id_path) (ei, path, sizeof(path));
  if (ret == 0)
    {
      ei->image = NULL;

      ret = elf_w (load_debuginfo) (path, ei, -1);
      if (ret == 0)
        {
          mi_munmap (prev_image, prev_size);
          return 0;
        }

      ei->image = prev_image;
      ei->size  = prev_size;
    }

  shdr = elf_w (find_section) (ei, ".gnu_debuglink");
  if (shdr) {
    if (shdr->sh_size >= PATH_MAX ||
	shdr->sh_offset > ei->size ||
	shdr->sh_size > ei->size - shdr->sh_offset)
      return 0;

    {
      char linkbuf[shdr->sh_size];
      char *link = ((char *) ei->image) + shdr->sh_offset;
      const char *p;
      static const char *debugdir = "/usr/lib/debug";
      char basedir[strlen(file) + 1];
      char newname[shdr->sh_size + strlen (debugdir) + strlen (file) + 9];
      size_t crc_offset;
      uint32_t crc;

      memcpy(linkbuf, link, shdr->sh_size);

      if (memchr (linkbuf, 0, shdr->sh_size) == NULL)
	return 0;

      /* The section holds the NUL-terminated file name, padded to a
	 four-byte boundary, followed by the CRC-32 of the debug file.  */
      crc_offset = UNW_ALIGN (strlen (linkbuf) + 1, 4);
      if (crc_offset + sizeof (crc) > shdr->sh_size)
	{
	  Debug (1, "Malformed .gnu_debuglink section in %s\n", file);
	  return 0;
	}
      memcpy (&crc, linkbuf + crc_offset, sizeof (crc));

      ei->image = NULL;

      Debug(1, "Found debuglink section, following %s\n", linkbuf);

      p = strrchr (file, '/');
      if (p != NULL)
	{
	  memcpy (basedir, file, p - file);
	  basedir[p - file] = '\0';
	}
      else
	basedir[0] = 0;

      strcpy (newname, basedir);
      strcat (newname, "/");
      strcat (newname, linkbuf);
      ret = elf_w (load_debuglink_file) (newname, ei, crc);

      if (ret == -1)
	{
	  strcpy (newname, basedir);
	  strcat (newname, "/.debug/");
	  strcat (newname, linkbuf);
	  ret = elf_w (load_debuglink_file) (newname, ei, crc);
	}

      if (ret == -1 && is_local == 1)
	{
	  strcpy (newname, debugdir);
	  strcat (newname, basedir);
	  strcat (newname, "/");
	  strcat (newname, linkbuf);
	  ret = elf_w (load_debuglink_file) (newname, ei, crc);
	}

      if (ret == -1)
        {
          /* No debuglink file found even though .gnu_debuglink existed */
          ei->image = prev_image;
          ei->size = prev_size;

          return 0;
        }
      else
        {
          mi_munmap (prev_image, prev_size);
        }

      return ret;
    }
  }

  return 0;
}

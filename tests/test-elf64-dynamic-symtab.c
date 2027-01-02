#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include "unw_test.h"

#include <string.h>

#include "elf64.h"

/* The dynamic section of an ELF image names its symbol table, string table
   and hash table by virtual address, and the hash table supplies the symbol
   count.  All of that comes from the file being unwound, so
   lookup_symbol_from_dynamic() has to resolve each address through the
   PT_LOAD segments and keep the symbol walk inside the segment that holds
   the table.  The image here has no section headers, so symbol lookup goes
   through the dynamic section.  It is followed by a decoy symbol table and
   string table, so that a walk which leaves the image finds a symbol there
   instead of faulting and the checks below stay deterministic.  */

#define PHOFF             sizeof (Elf64_Ehdr)
#define NPHDR             2
#define DYN_OFF           (PHOFF + NPHDR * sizeof (Elf64_Phdr))
#define NDYN              4
#define HASH_OFF          (DYN_OFF + NDYN * sizeof (Elf64_Dyn))
#define NSYMS             2
#define HASH_LEN          ((2 + 1 + NSYMS) * sizeof (Elf64_Word))
#define SYMTAB_OFF        UNW_ALIGN (HASH_OFF + HASH_LEN, 8)
#define STRTAB_OFF        (SYMTAB_OFF + NSYMS * sizeof (Elf64_Sym))
#define STRTAB_LEN        48
#define IMAGE_LEN         (STRTAB_OFF + STRTAB_LEN)
#define DECOY_SYMTAB_OFF  IMAGE_LEN
#define DECOY_STRTAB_OFF  (DECOY_SYMTAB_OFF + NSYMS * sizeof (Elf64_Sym))
#define DECOY_LEN         (NSYMS * sizeof (Elf64_Sym) + STRTAB_LEN)

#define SEGBASE           0x10000
#define FUNC_IP           (SEGBASE + 0x1004)

static union
  {
    char bytes[IMAGE_LEN + DECOY_LEN];
    Elf64_Ehdr align;
  }
backing;

#define IMAGE backing.bytes

/* Build a well-formed image whose dynamic section describes one function
   symbol, "func", covering FUNC_IP.  */
static void
build_image (struct elf_image *ei)
{
  Elf64_Ehdr *ehdr = (Elf64_Ehdr *) IMAGE;
  Elf64_Phdr *phdr = (Elf64_Phdr *) (IMAGE + PHOFF);
  Elf64_Dyn *dyn = (Elf64_Dyn *) (IMAGE + DYN_OFF);
  Elf64_Word *hash = (Elf64_Word *) (IMAGE + HASH_OFF);
  Elf64_Sym *sym = (Elf64_Sym *) (IMAGE + SYMTAB_OFF);
  Elf64_Sym *decoy = (Elf64_Sym *) (IMAGE + DECOY_SYMTAB_OFF);

  memset (&backing, 0, sizeof (backing));

  memcpy (ehdr->e_ident, ELFMAG, SELFMAG);
  ehdr->e_ident[EI_CLASS] = ELFCLASS64;
  ehdr->e_ident[EI_DATA] = ELFDATA2LSB;
  ehdr->e_ident[EI_VERSION] = EV_CURRENT;
  ehdr->e_type = ET_DYN;
  ehdr->e_version = EV_CURRENT;
  ehdr->e_phoff = PHOFF;
  ehdr->e_phentsize = sizeof (Elf64_Phdr);
  ehdr->e_phnum = NPHDR;
  ehdr->e_shentsize = sizeof (Elf64_Shdr);

  /* One segment maps the whole image at virtual address 0.  */
  phdr[0].p_type = PT_LOAD;
  phdr[0].p_flags = PF_R | PF_X;
  phdr[0].p_filesz = phdr[0].p_memsz = IMAGE_LEN;
  phdr[0].p_align = 0x1000;

  phdr[1].p_type = PT_DYNAMIC;
  phdr[1].p_flags = PF_R | PF_W;
  phdr[1].p_offset = phdr[1].p_vaddr = DYN_OFF;
  phdr[1].p_filesz = phdr[1].p_memsz = NDYN * sizeof (Elf64_Dyn);

  dyn[0].d_tag = DT_HASH;
  dyn[0].d_un.d_ptr = HASH_OFF;
  dyn[1].d_tag = DT_STRTAB;
  dyn[1].d_un.d_ptr = STRTAB_OFF;
  dyn[2].d_tag = DT_SYMTAB;
  dyn[2].d_un.d_ptr = SYMTAB_OFF;
  dyn[3].d_tag = DT_NULL;

  /* One bucket leading to symbol 1, then a chain entry per symbol.  */
  hash[0] = 1;
  hash[1] = NSYMS;
  hash[2] = 1;

  /* "\0func\0decoy\0", in the image and again in the decoy area.  */
  memcpy (IMAGE + STRTAB_OFF + 1, "func", 4);
  memcpy (IMAGE + STRTAB_OFF + 6, "decoy", 5);
  memcpy (IMAGE + DECOY_STRTAB_OFF + 1, "func", 4);
  memcpy (IMAGE + DECOY_STRTAB_OFF + 6, "decoy", 5);

  sym[1].st_name = 1;
  sym[1].st_info = ELF64_ST_INFO (STB_GLOBAL, STT_FUNC);
  sym[1].st_shndx = 1;
  sym[1].st_value = 0x1000;
  sym[1].st_size = 0x10;

  /* The decoy covers the same address but lies past the end of the image.  */
  decoy[1] = sym[1];
  decoy[1].st_name = 6;

  ei->image = IMAGE;
  ei->size = IMAGE_LEN;
}

/* The address space only matters to ppc64, where tdep_get_func_addr() reads
   a function descriptor through it; that target skips this test.  */
static int
lookup (struct elf_image *ei, char *buf, size_t buf_len, unw_word_t *off)
{
  memset (buf, 0, buf_len);
  *off = 0;
  return _Uelf64_get_proc_name_in_image (NULL, ei, SEGBASE, FUNC_IP, buf,
                                         buf_len, off, NULL);
}

int
main (void)
{
#ifdef UNW_TARGET_PPC64
  /* ELFv1 resolves a symbol value through a function descriptor read from
     the address space, which this synthetic image cannot provide.  */
  return UNW_TEST_EXIT_SKIP;
#endif

  struct elf_image ei;
  Elf64_Dyn *dyn = (Elf64_Dyn *) (IMAGE + DYN_OFF);
  Elf64_Word *hash = (Elf64_Word *) (IMAGE + HASH_OFF);
  Elf64_Sym *sym = (Elf64_Sym *) (IMAGE + SYMTAB_OFF);
  char buf[32];
  unw_word_t off;
  int ret;

  build_image (&ei);
  ret = lookup (&ei, buf, sizeof (buf), &off);
  UNW_TEST_ASSERT (ret == 0,
		   "lookup in a well-formed image failed with %d", ret);
  UNW_TEST_ASSERT (strcmp (buf, "func") == 0,
		   "expected symbol func, got \"%s\"", buf);
  UNW_TEST_ASSERT (off == 4,
		   "expected offset 4, got %lu", (unsigned long) off);

  /* DT_SYMTAB and DT_STRTAB name addresses that no PT_LOAD segment maps.  */
  build_image (&ei);
  dyn[1].d_un.d_ptr = DECOY_STRTAB_OFF;
  dyn[2].d_un.d_ptr = DECOY_SYMTAB_OFF;
  ret = lookup (&ei, buf, sizeof (buf), &off);
  UNW_TEST_ASSERT (ret == -UNW_ENOINFO,
		   "symbol table outside the loaded segments was accepted "
		   "(ret %d, symbol \"%s\")", ret, buf);

  /* The hash table claims more symbols than the segment holds.  The real
     symbol no longer covers the address, so a walk that trusts the count
     runs off the end of the image and reaches the decoy.  */
  build_image (&ei);
  sym[1].st_size = 0;
  hash[1] = (IMAGE_LEN - SYMTAB_OFF) / sizeof (Elf64_Sym) + 2;
  ret = lookup (&ei, buf, sizeof (buf), &off);
  UNW_TEST_ASSERT (ret == -UNW_ENOINFO,
		   "symbol count past the loaded segment was accepted "
		   "(ret %d, symbol \"%s\")", ret, buf);

  /* The symbol's st_name reaches past the end of the string table, to a
     decoy name that lies outside the image.  */
  build_image (&ei);
  sym[1].st_name = (Elf64_Word) (DECOY_STRTAB_OFF - STRTAB_OFF + 1);
  ret = lookup (&ei, buf, sizeof (buf), &off);
  UNW_TEST_ASSERT (ret == -UNW_ENOINFO,
		   "symbol name outside the string table was accepted "
		   "(ret %d, symbol \"%s\")", ret, buf);

  return UNW_TEST_EXIT_PASS;
}

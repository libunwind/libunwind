/* libunwind - a platform-independent unwind library
   Copyright (C) 2003, 2005 Hewlett-Packard Co
   Copyright (C) 2007 David Mosberger-Tang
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

#ifndef elfxx_i_h
#define elfxx_i_h

/* Compute the number of dynamic symbols from the SYSV hash table HASH or,
   failing that, the GNU hash table GNU_HASH.  HASH_SIZE and GNU_HASH_SIZE
   are the bytes available at each table.  The tables come from the file,
   so neither the header fields nor the chain walk may read past them.  */
static inline int
elf_w (dynamic_symtab_count) (const Elf_W (Word) *hash, size_t hash_size,
                              const uint32_t *gnu_hash, size_t gnu_hash_size,
                              Elf_W (Word) *sym_num)
{

  if (!sym_num || (!hash && !gnu_hash))
    return -UNW_ENOINFO;

  /* Prefer the SYSV hash table when present since, unlike the GNU
     hash, it directly encodes the symbol count. */
  if (hash)
    {
      if (hash_size < 2 * sizeof (*hash))
	return -UNW_ENOINFO;
      *sym_num = hash[1];
    }
  else
    {
      const size_t bloom_word_size = sizeof (Elf_W (Addr)) / sizeof (uint32_t);
      size_t words = gnu_hash_size / sizeof (uint32_t);
      uint32_t nbuckets, symoffset, bloom_size;
      const uint32_t *buckets;
      uint32_t i;
      Elf_W (Word) count;

      if (words < 4)
	return -UNW_ENOINFO;
      nbuckets   = gnu_hash[0];
      symoffset  = gnu_hash[1];
      bloom_size = gnu_hash[2];
      words -= 4;

      /* The bloom filter and the buckets must fit in the table; what is
	 left after them holds the chains. */
      if (bloom_size > words / bloom_word_size)
	return -UNW_ENOINFO;
      words -= bloom_size * bloom_word_size;
      if (nbuckets > words)
	return -UNW_ENOINFO;
      buckets = gnu_hash + 4 + bloom_size * bloom_word_size;
      words -= nbuckets;

      for (i = 0, count = 0; i < nbuckets; ++i)
	if (buckets[i] != 0)
	  {
	    if (buckets[i] < count)
	      return -UNW_ENOINFO;
	    count = buckets[i];
	  }

      if (count)
	{
	  const uint32_t *hashval, *chain_end = buckets + nbuckets + words;

	  if (count < symoffset || count - symoffset >= words)
	    return -UNW_ENOINFO;

	  hashval = buckets + nbuckets + (count - symoffset);
	  do
	    {
	      ++count;
	      if (hashval >= chain_end)
		return -UNW_ENOINFO;
	    }
	  while (!(*hashval++ & 1));
	}

      *sym_num = count;
    }

  return 0;
}

#endif /* elfxx_i_h */

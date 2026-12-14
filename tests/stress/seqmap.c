/* seqmap.c - xem seqmap.h. */
#include <stddef.h>
#include <sys/mman.h>

#include "seqmap.h"

int seqmap_init(struct seqmap *m, unsigned nwriters, uint64_t maxseq)
{
	size_t size = (size_t)nwriters * (maxseq / 8);

	m->bits = mmap(NULL, size, PROT_READ | PROT_WRITE,
		       MAP_SHARED | MAP_ANONYMOUS, -1, 0);
	if (m->bits == MAP_FAILED)
		return -1;
	m->nwriters = nwriters;
	m->maxseq = maxseq;
	return 0;
}

int seqmap_mark(struct seqmap *m, unsigned writer, uint64_t seq)
{
	uint64_t bit = (uint64_t)writer * m->maxseq + seq;
	uint8_t mask = 1u << (bit & 7);
	uint8_t old = __atomic_fetch_or(&m->bits[bit >> 3], mask, __ATOMIC_RELAXED);
	return (old & mask) != 0;
}

int seqmap_test(const struct seqmap *m, unsigned writer, uint64_t seq)
{
	uint64_t bit = (uint64_t)writer * m->maxseq + seq;
	return (m->bits[bit >> 3] >> (bit & 7)) & 1;
}

void seqmap_count(const struct seqmap *m, unsigned writer, uint64_t written,
		  uint64_t *got, uint64_t *extra)
{
	const uint8_t *bm = m->bits + (size_t)writer * (m->maxseq / 8);

	*got = *extra = 0;
	for (uint64_t s = 0; s < m->maxseq; s += 8) {
		uint8_t b = bm[s >> 3];
		if (!b)
			continue;
		for (int k = 0; k < 8; k++) {
			if (!(b & (1u << k)))
				continue;
			if (s + k < written)
				(*got)++;
			else
				(*extra)++;	/* seq chưa bao giờ được ghi xong */
		}
	}
}

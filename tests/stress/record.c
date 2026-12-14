/* record.c - xem record.h. */
#include <string.h>

#include "record.h"

uint32_t fnv1a(const void *p, size_t n)
{
	const uint8_t *b = p;
	uint32_t h = 2166136261u;
	for (size_t i = 0; i < n; i++)
		h = (h ^ b[i]) * 16777619u;
	return h;
}

void rec_make(struct rec *r, unsigned writer, uint64_t seq)
{
	r->magic = REC_MAGIC;
	r->writer = (uint16_t)writer;
	r->pad = 0;
	r->seq = seq;
	for (int i = 0; i < 44; i++)
		r->payload[i] = (uint8_t)(seq * 131 + writer * 17 + i * 7);
	r->csum = fnv1a(r, offsetof(struct rec, csum));
}

enum rec_status rec_check(const struct rec *r, unsigned nwriters, uint64_t maxseq)
{
	struct rec exp;

	if (r->magic != REC_MAGIC || r->writer >= nwriters || r->seq >= maxseq)
		return REC_BAD_HEADER;
	rec_make(&exp, r->writer, r->seq);
	return memcmp(r, &exp, REC_SIZE) ? REC_BAD_CONTENT : REC_OK;
}

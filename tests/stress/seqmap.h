/*
 * seqmap.h - đánh dấu (writer, seq) đã nhận, dùng chung giữa luồng/tiến trình.
 *
 * Bitmap nằm trong vùng MAP_SHARED nên dùng được cả khi reader là các tiến
 * trình fork(). seqmap_mark() là test-and-set nguyên tử: trả 1 nếu bản ghi
 * đã được nhận trước đó (tức là bị đọc HAI lần).
 */
#ifndef SBPIPE_SEQMAP_H
#define SBPIPE_SEQMAP_H

#include <stdint.h>

struct seqmap {
	uint8_t *bits;		/* nwriters * maxseq bit */
	unsigned nwriters;
	uint64_t maxseq;
};

int seqmap_init(struct seqmap *m, unsigned nwriters, uint64_t maxseq);	/* 0 hoặc -1 */
int seqmap_mark(struct seqmap *m, unsigned writer, uint64_t seq);
int seqmap_test(const struct seqmap *m, unsigned writer, uint64_t seq);

/* Đếm bản ghi của writer đã nhận: got = seq < written, extra = seq >= written. */
void seqmap_count(const struct seqmap *m, unsigned writer, uint64_t written,
		  uint64_t *got, uint64_t *extra);

#endif /* SBPIPE_SEQMAP_H */

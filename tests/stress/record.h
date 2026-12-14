/*
 * record.h - bản ghi 64 byte tự kiểm chứng dùng trong stress test.
 *
 *   magic | writer id | seq | 44 byte payload sinh từ (writer, seq) | FNV-1a
 *
 * 64 byte = kích thước ghi nguyên khối tối đa của sbpipe, nên mỗi bản ghi
 * phải đến reader liền một khối, không bị trộn với bản ghi khác.
 */
#ifndef SBPIPE_RECORD_H
#define SBPIPE_RECORD_H

#include <stddef.h>
#include <stdint.h>

#define REC_MAGIC 0x53425049u	/* "SBPI" */
#define REC_SIZE  64

struct rec {
	uint32_t magic;
	uint16_t writer;
	uint16_t pad;
	uint64_t seq;
	uint8_t payload[44];
	uint32_t csum;
};
_Static_assert(sizeof(struct rec) == REC_SIZE, "record must be 64 bytes");

enum rec_status {
	REC_OK,
	REC_BAD_HEADER,		/* magic sai hoặc writer/seq ngoài phạm vi */
	REC_BAD_CONTENT,	/* header đúng nhưng payload/checksum sai (bị trộn) */
};

uint32_t fnv1a(const void *p, size_t n);
void rec_make(struct rec *r, unsigned writer, uint64_t seq);
enum rec_status rec_check(const struct rec *r, unsigned nwriters, uint64_t maxseq);

#endif /* SBPIPE_RECORD_H */

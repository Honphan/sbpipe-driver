/*
 * workers.c - writer và reader của stress test.
 *
 * Writer ghi các bản ghi 64 byte (record.h) với seq tăng dần.
 * Reader đọc k * 64 byte (k = 1..8 ngẫu nhiên) và kiểm tra:
 *   - số byte nhận được là bội của 64 (nếu không: byte bị mất / bị trộn);
 *   - magic, checksum, payload đúng (không bị trộn lẫn với writer khác);
 *   - mỗi (writer, seq) chỉ nhận một lần (seqmap, test-and-set);
 *   - seq của từng writer nhận được bởi một reader tăng dần (FIFO).
 */
#include <sched.h>

#include "stress.h"

void writer(int w, int fd)
{
	struct rec r;
	int nb = cfg.use_nb && (w & 1);
	uint64_t seq = 0;

	if (nb)
		fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) | O_NONBLOCK);
	while (!__atomic_load_n(&S->stop, __ATOMIC_RELAXED) && seq < cfg.maxseq) {
		rec_make(&r, w, seq);
		ssize_t n = write(fd, &r, REC_SIZE);
		if (n == REC_SIZE) {
			seq++;
			__atomic_store_n(&S->written[w], seq, __ATOMIC_RELEASE);
			continue;
		}
		if (n < 0 && errno == EAGAIN && nb) {
			struct pollfd p = { .fd = fd, .events = POLLOUT };
			INC(S->eagain_w);
			if (poll(&p, 1, 100) > 0)
				sched_yield();	/* có chỗ nhưng có thể < 64 byte */
			continue;
		}
		if (n < 0 && errno == EINTR)
			continue;
		if (n >= 0) {
			INC(S->err_short_write);
			report("writer %d: write(64) tra ve %zd (khong atomic)", w, n);
		} else {
			INC(S->err_io);
			report("writer %d: write loi errno=%d (%s)", w, errno, strerror(errno));
		}
		/* bản ghi này coi như đã ghi một phần -> không tăng seq, dừng writer */
		break;
	}
	close(fd);
	INC(S->writers_done);
}

/* Kiểm tra một bản ghi nhận được; cập nhật bộ đếm lỗi. */
static void check_record(int id, const struct rec *r, int64_t *last)
{
	switch (rec_check(r, cfg.nw, cfg.maxseq)) {
	case REC_BAD_HEADER:
		INC(S->err_corrupt);
		report("reader %d: ban ghi hong (magic=%08x writer=%u seq=%llu)", id,
		       r->magic, r->writer, (unsigned long long)r->seq);
		return;
	case REC_BAD_CONTENT:
		INC(S->err_corrupt);
		report("reader %d: ban ghi writer=%u seq=%llu bi tron/sai noi dung",
		       id, r->writer, (unsigned long long)r->seq);
		return;
	case REC_OK:
		break;
	}
	if (seqmap_mark(&seen, r->writer, r->seq)) {
		INC(S->err_dup);
		report("reader %d: ban ghi writer=%u seq=%llu bi doc HAI lan", id,
		       r->writer, (unsigned long long)r->seq);
	}
	if ((int64_t)r->seq <= last[r->writer]) {
		INC(S->err_order);
		report("reader %d: writer=%u seq=%llu den sau seq=%lld (sai thu tu FIFO)",
		       id, r->writer, (unsigned long long)r->seq, (long long)last[r->writer]);
	}
	last[r->writer] = r->seq;
	INC(S->recs_read[id]);
}

void reader(int id, int fd)
{
	int nb = cfg.use_nb && (id & 1);
	int64_t last[MAXW];
	uint8_t buf[8 * REC_SIZE];
	uint32_t rnd = 2463534242u + id * 7919;

	for (int i = 0; i < MAXW; i++)
		last[i] = -1;
	if (nb)
		fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) | O_NONBLOCK);
	for (;;) {
		rnd ^= rnd << 13; rnd ^= rnd >> 17; rnd ^= rnd << 5;
		size_t len = REC_SIZE * (1 + rnd % 8);
		ssize_t n = read(fd, buf, len);
		if (n == 0)
			break;				/* EOF: mọi writer đã đóng */
		if (n < 0) {
			if (errno == EAGAIN && nb) {
				struct pollfd p = { .fd = fd, .events = POLLIN };
				INC(S->eagain_r);
				poll(&p, 1, 100);
				continue;
			}
			if (errno == EINTR)
				continue;
			INC(S->err_io);
			report("reader %d: read loi errno=%d (%s)", id, errno, strerror(errno));
			break;
		}
		__atomic_fetch_add(&S->bytes_read, n, __ATOMIC_RELAXED);
		if (n % REC_SIZE) {
			INC(S->err_misaligned);
			report("reader %d: read(%zu) tra ve %zd byte, khong phai boi so 64 "
			       "-> byte bi mat/tron", id, len, n);
		}
		for (ssize_t off = 0; off + REC_SIZE <= n; off += REC_SIZE)
			check_record(id, (const struct rec *)(buf + off), last);
	}
	close(fd);
	INC(S->readers_done);
}

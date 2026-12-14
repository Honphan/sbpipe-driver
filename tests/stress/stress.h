/*
 * stress.h - trạng thái dùng chung của stress test (xem main.c).
 */
#ifndef SBPIPE_STRESS_H
#define SBPIPE_STRESS_H

#include <stdint.h>

#include "testlib.h"
#include "record.h"
#include "seqmap.h"

#define MAXW 32
#define MAXR 32

/* Cấu hình từ dòng lệnh. */
struct stress_cfg {
	const char *dev;
	int nw, nr;		/* số writer / reader */
	int secs;		/* thời gian ghi */
	int use_nb;		/* worker chỉ số lẻ dùng O_NONBLOCK + poll */
	int stall_sec;		/* không tiến triển quá lâu -> treo */
	int proc_mode;		/* 0: pthreads, 1: fork() */
	uint64_t maxseq;	/* số bản ghi tối đa mỗi writer */
};

/* Bộ đếm, nằm trong vùng MAP_SHARED. */
struct shared {
	volatile int stop;
	volatile int writers_done;
	volatile int readers_done;
	uint64_t written[MAXW];
	uint64_t recs_read[MAXR];
	uint64_t bytes_read;
	uint64_t err_misaligned, err_corrupt, err_dup, err_order, err_short_write, err_io;
	uint64_t eagain_r, eagain_w;
	int errors_printed;
};

extern struct stress_cfg cfg;
extern struct shared *S;
extern struct seqmap seen;

#define INC(x) __atomic_fetch_add(&(x), 1, __ATOMIC_RELAXED)

/* In một dòng [ERR] (tối đa 20 dòng), ghi cả dòng bằng một write(). */
void report(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

/* workers.c */
void writer(int w, int fd);
void reader(int id, int fd);

#endif /* SBPIPE_STRESS_H */

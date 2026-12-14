/*
 * testlib.h - thư viện dùng chung cho các chương trình kiểm thử sbpipe.
 *
 *   - in kết quả: INFO, CHECK (đếm vào g_failures), DIE
 *   - thời gian:  now_sec, msleep, gettid_
 *   - thiết bị:   xopen, dev_capacity, drain, fill_nb, pattern, poll_now
 *   - luồng:      thread_state (đọc trạng thái S/R/D trong /proc)
 */
#ifndef SBPIPE_TESTLIB_H
#define SBPIPE_TESTLIB_H

#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <unistd.h>

#define SB_ATOMIC_MAX 64	/* write() <= 64 byte phải nguyên khối */

extern const char *g_dev0;	/* mặc định /dev/sbpipe0, đổi bằng SBPIPE_DEV0 */
extern const char *g_dev1;	/* mặc định /dev/sbpipe1, đổi bằng SBPIPE_DEV1 */
extern int g_failures;		/* số CHECK thất bại của test đang chạy */

/* ---- in kết quả ---------------------------------------------------------- */
#define INFO(...)  do { printf("    "); printf(__VA_ARGS__); printf("\n"); fflush(stdout); } while (0)

#define CHECK(cond, ...) do {                                              \
	if (cond) {                                                        \
		printf("    [ok]   "); printf(__VA_ARGS__); printf("\n");      \
	} else {                                                           \
		printf("    [FAIL] "); printf(__VA_ARGS__);                    \
		printf("   (%s:%d: %s)\n", __FILE__, __LINE__, #cond);         \
		g_failures++;                                              \
	}                                                                  \
	fflush(stdout);                                                    \
} while (0)

#define DIE(...) do { printf("    [FAIL] "); printf(__VA_ARGS__);            \
	printf(" (errno=%d %s)\n", errno, strerror(errno));                  \
	fflush(stdout); exit(1); } while (0)

/* ---- thời gian ----------------------------------------------------------- */
double now_sec(void);			/* CLOCK_MONOTONIC, giây */
void msleep(int ms);			/* ngủ ms mili giây (bỏ qua EINTR) */
pid_t gettid_(void);

/* ---- thiết bị ------------------------------------------------------------ */
void testlib_init_from_env(void);	/* đọc SBPIPE_DEV0/SBPIPE_DEV1 */
int xopen(const char *path, int flags);	/* open() hoặc DIE */
size_t dev_capacity(void);		/* /sys/module/<mod>/parameters/capacity */
void drain(const char *path);		/* đọc không chặn cho đến khi rỗng */
size_t fill_nb(int fd, size_t len, unsigned char seed);	/* ghi tối đa len byte */
unsigned char *pattern(size_t len, unsigned seed);	/* malloc + dữ liệu mẫu */
short poll_now(int fd);			/* poll(timeout = 0), trả revents */

/* ---- luồng --------------------------------------------------------------- */
char thread_state(pid_t tid);		/* 'S' ngủ ngắt được, 'R' chạy, ... */

#endif /* SBPIPE_TESTLIB_H */

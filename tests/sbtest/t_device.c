/* t_device.c - test cấu trúc thiết bị */
#include "tests.h"
#include <sys/stat.h>
#include <sys/sysmacros.h>

/* T12: hai thiết bị, major động, trạng thái độc lập */
void t12(void)
{
	struct stat s0, s1;
	char buf[64];
	CHECK(stat(g_dev0, &s0) == 0 && S_ISCHR(s0.st_mode), "%s la character device", g_dev0);
	CHECK(stat(g_dev1, &s1) == 0 && S_ISCHR(s1.st_mode), "%s la character device", g_dev1);
	CHECK(major(s0.st_rdev) == major(s1.st_rdev) && minor(s0.st_rdev) == 0 &&
	      minor(s1.st_rdev) == 1, "cung major %u, minor 0 va 1", major(s0.st_rdev));
	FILE *f = fopen("/proc/devices", "r");
	unsigned maj = 0, m;
	char name[64];
	if (f) {
		char line[128];
		while (fgets(line, sizeof(line), f))
			if (sscanf(line, "%u %63s", &m, name) == 2 && !strcmp(name, "sbpipe"))
				maj = m;
		fclose(f);
	}
	CHECK(maj == major(s0.st_rdev), "/proc/devices: sbpipe major %u (cap phat dong) khop voi /dev", maj);

	drain(g_dev0);
	drain(g_dev1);
	int f0 = xopen(g_dev0, O_RDWR | O_NONBLOCK), f1 = xopen(g_dev1, O_RDWR | O_NONBLOCK);
	CHECK(write(f0, "zero", 4) == 4, "ghi \"zero\" vao sbpipe0");
	errno = 0;
	CHECK(read(f1, buf, 64) == -1 && errno == EAGAIN, "sbpipe1 van rong");
	CHECK(write(f1, "one", 3) == 3, "ghi \"one\" vao sbpipe1");
	ssize_t r0 = read(f0, buf, 64);
	CHECK(r0 == 4 && !memcmp(buf, "zero", 4), "sbpipe0 tra ve dung \"zero\"");
	ssize_t r1 = read(f1, buf, 64);
	CHECK(r1 == 3 && !memcmp(buf, "one", 3), "sbpipe1 tra ve dung \"one\"");

	size_t cap = dev_capacity();
	CHECK(fill_nb(f0, cap, 0) == cap, "lap day sbpipe0");
	CHECK(poll_now(f1) & POLLOUT, "sbpipe1 van ghi duoc (POLLOUT)");

	/* Reader ngủ trên sbpipe1 không bị đánh thức bởi dữ liệu ở sbpipe0. */
	drain(g_dev0);
	int r1fd = xopen(g_dev1, O_RDONLY);
	struct blocking_op op = { .kind = OP_READ, .fd = r1fd, .buf = buf, .len = 64 };
	op_start(&op);
	CHECK(op_is_sleeping(&op, SLEEP_MS), "reader tren sbpipe1 ngu");
	CHECK(write(f0, "x", 1) == 1, "ghi vao sbpipe0");
	CHECK(op_is_sleeping(&op, SLEEP_MS), "reader sbpipe1 van ngu (khong dung chung trang thai)");
	CHECK(write(f1, "y", 1) == 1, "ghi vao sbpipe1");
	int woke = op_wait(&op, WAKE_MS);
	CHECK(woke && op.ret == 1 && buf[0] == 'y', "reader sbpipe1 nhan 'y'");
	close(r1fd);
	close(f0);
	close(f1);
	drain(g_dev0);
	drain(g_dev1);
}

/* T13: tham số capacity (runner nạp module với capacity=256) */
void t13(void)
{
	const char *e = getenv("EXPECT_CAP");
	size_t expect = e ? strtoul(e, NULL, 0) : 256;
	size_t cap = dev_capacity();
	CHECK(cap == expect, "/sys/module/.../parameters/capacity = %zu (mong doi %zu)", cap, expect);
	for (int d = 0; d < 2; d++) {
		const char *path = d ? g_dev1 : g_dev0;
		drain(path);
		int fd = xopen(path, O_RDWR | O_NONBLOCK);
		unsigned char *p = pattern(expect + 500, 4);
		ssize_t r = write(fd, p, expect + 500);
		CHECK(r == (ssize_t)expect, "%s: write(%zu) chi luu duoc %zd = capacity", path, expect + 500, r);
		errno = 0;
		CHECK(write(fd, p, 1) == -1 && errno == EAGAIN, "%s: day sau %zu byte", path, expect);
		unsigned char *q = malloc(expect + 500);
		r = read(fd, q, expect + 500);
		CHECK(r == (ssize_t)expect && !memcmp(p, q, expect), "%s: doc lai dung %zu byte", path, expect);
		free(p); free(q);
		close(fd);
	}
}

/* T14: thiết bị kiểu stream -> lseek() trả -ESPIPE */
void t14(void)
{
	char buf[8];
	int fd = xopen(g_dev0, O_RDWR | O_NONBLOCK);
	errno = 0;
	CHECK(lseek(fd, 0, SEEK_SET) == -1 && errno == ESPIPE, "lseek(fd, 0, SEEK_SET) -> ESPIPE");
	errno = 0;
	CHECK(lseek(fd, 10, SEEK_CUR) == -1 && errno == ESPIPE, "lseek(fd, 10, SEEK_CUR) -> ESPIPE");
	errno = 0;
	CHECK(lseek(fd, 0, SEEK_END) == -1 && errno == ESPIPE, "lseek(fd, 0, SEEK_END) -> ESPIPE");
	errno = 0;
	CHECK(pwrite(fd, "ab", 2, 0) == -1 && errno == ESPIPE, "pwrite() -> ESPIPE");
	errno = 0;
	CHECK(pread(fd, buf, 2, 0) == -1 && errno == ESPIPE, "pread() -> ESPIPE");
	close(fd);
}

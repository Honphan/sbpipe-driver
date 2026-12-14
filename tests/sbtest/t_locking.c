/* t_locking.c - test không ngủ khi giữ lock */
#include "tests.h"

/* T15: không ngủ khi đang giữ lock mà phía đánh thức cần */
void t15(void)
{
	size_t cap = dev_capacity();
	char buf[256];
	int err;
	drain(g_dev0);

	/* (a) Reader ngủ trên buffer rỗng -> writer khác vẫn ghi được ngay. */
	int wfd = xopen(g_dev0, O_RDWR | O_NONBLOCK);
	int rfd = xopen(g_dev0, O_RDONLY);
	struct blocking_op op = { .kind = OP_READ, .fd = rfd, .buf = buf, .len = sizeof(buf) };
	op_start(&op);
	CHECK(op_is_sleeping(&op, SLEEP_MS), "reader ngu tren buffer rong");
	double t0 = now_sec();
	ssize_t r = timed_io(OP_POLL, wfd, NULL, 0, WAKE_MS, &err);
	CHECK(r >= 0, "poll() khong bi chan khi reader dang ngu (%.1f ms)", (now_sec() - t0) * 1000);
	t0 = now_sec();
	r = timed_io(OP_WRITE, wfd, "ping", 4, WAKE_MS, &err);
	CHECK(r == 4, "writer ghi \"ping\" trong khi reader ngu: hoan thanh sau %.1f ms (r=%zd%s)",
	      (now_sec() - t0) * 1000, r, r == -2 ? ", TREO - lock dang bi giu khi ngu" : "");
	int woke = op_wait(&op, WAKE_MS);
	CHECK(woke && op.ret == 4, "reader thuc day nhan \"ping\"");
	if (!woke) {
		printf("    [FAIL] driver ngu khi giu lock: dung test de tranh treo\n");
		fflush(stdout);
		_exit(1);
	}

	/* (b) Writer ngủ trên buffer đầy -> reader khác vẫn đọc được ngay. */
	CHECK(fill_nb(wfd, cap, 0) == cap, "lap day buffer");
	int bw = xopen(g_dev0, O_WRONLY);
	unsigned char src[100];
	memset(src, 'W', sizeof(src));
	op = (struct blocking_op){ .kind = OP_WRITE, .fd = bw, .buf = src, .len = sizeof(src) };
	op_start(&op);
	CHECK(op_is_sleeping(&op, SLEEP_MS), "writer ngu tren buffer day");
	t0 = now_sec();
	r = timed_io(OP_READ, wfd, buf, 100, WAKE_MS, &err);
	CHECK(r == 100, "reader doc 100 byte trong khi writer ngu: hoan thanh sau %.1f ms (r=%zd%s)",
	      (now_sec() - t0) * 1000, r, r == -2 ? ", TREO" : "");
	woke = op_wait(&op, WAKE_MS);
	CHECK(woke && op.ret == 100, "writer thuc day va ghi 100 byte");
	if (!woke) {
		fflush(stdout);
		_exit(1);
	}

	/* (c) Thiết bị kia không bị ảnh hưởng khi thiết bị này có tiến trình ngủ. */
	drain(g_dev0);
	op = (struct blocking_op){ .kind = OP_READ, .fd = rfd, .buf = buf, .len = sizeof(buf) };
	op_start(&op);
	CHECK(op_is_sleeping(&op, SLEEP_MS), "reader ngu tren sbpipe0");
	int f1 = xopen(g_dev1, O_RDWR | O_NONBLOCK);
	r = timed_io(OP_WRITE, f1, "q", 1, WAKE_MS, &err);
	CHECK(r == 1, "sbpipe1 van ghi duoc ngay");
	r = timed_io(OP_READ, f1, buf + 128, 10, WAKE_MS, &err);
	CHECK(r == 1, "sbpipe1 van doc duoc ngay");
	close(f1);
	CHECK(write(wfd, "e", 1) == 1, "danh thuc reader sbpipe0");
	op_wait(&op, WAKE_MS);
	close(bw); close(rfd); close(wfd);
	drain(g_dev0);
}

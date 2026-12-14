/* t_errors.c - test signal khi đang ngủ và con trỏ user lỗi */
#include "tests.h"

static void *volatile g_bad_ptr = (void *)1;	/* địa chỉ user không hợp lệ */

/* T08: nhận signal khi đang ngủ -> -ERESTARTSYS */
static volatile sig_atomic_t g_sigcount;
static void on_sig(int s) { (void)s; g_sigcount++; }

static void set_handler(int restart)
{
	struct sigaction sa;
	memset(&sa, 0, sizeof(sa));
	sa.sa_handler = on_sig;
	sa.sa_flags = restart ? SA_RESTART : 0;
	sigemptyset(&sa.sa_mask);
	sigaction(SIGUSR1, &sa, NULL);
}

void t08(void)
{
	size_t cap = dev_capacity();
	char buf[256];
	drain(g_dev0);
	int wfd = xopen(g_dev0, O_WRONLY);
	int rfd = xopen(g_dev0, O_RDONLY);
	int nfd = xopen(g_dev0, O_RDWR | O_NONBLOCK);

	/* (a) Không SA_RESTART: -ERESTARTSYS được chuyển thành EINTR. */
	set_handler(0);
	struct blocking_op op = { .kind = OP_READ, .fd = rfd, .buf = buf, .len = sizeof(buf) };
	op_start(&op);
	CHECK(op_is_sleeping(&op, SLEEP_MS), "read() dang ngu tren buffer rong");
	pthread_kill(op.th, SIGUSR1);
	int woke = op_wait(&op, WAKE_MS);
	CHECK(woke && op.ret == -1 && op.err == EINTR,
	      "nhan SIGUSR1 (khong SA_RESTART): read() tra ve -1, errno=EINTR (err=%d)", op.err);
	errno = 0;
	CHECK(read(nfd, buf, 1) == -1 && errno == EAGAIN, "buffer van rong sau khi bi ngat");

	CHECK(fill_nb(nfd, cap, 5) == cap, "lap day buffer");
	unsigned char src[100];
	memset(src, 'Q', sizeof(src));
	op = (struct blocking_op){ .kind = OP_WRITE, .fd = wfd, .buf = src, .len = 100 };
	op_start(&op);
	CHECK(op_is_sleeping(&op, SLEEP_MS), "write() dang ngu tren buffer day");
	pthread_kill(op.th, SIGUSR1);
	woke = op_wait(&op, WAKE_MS);
	CHECK(woke && op.ret == -1 && op.err == EINTR,
	      "nhan SIGUSR1 (khong SA_RESTART): write() tra ve -1, errno=EINTR (err=%d)", op.err);
	unsigned char *all = malloc(cap + 10);
	ssize_t r = read(nfd, all, cap + 10);
	int same = r == (ssize_t)cap;
	for (size_t i = 0; same && i < cap; i++)
		same = all[i] == (unsigned char)(5 + i);
	CHECK(same, "buffer khong thay doi sau write() bi ngat (%zd byte, khong co 'Q')", r);
	free(all);

	/* (b) Có SA_RESTART: lời gọi tự chạy lại -> driver trả -ERESTARTSYS */
	set_handler(1);
	g_sigcount = 0;
	op = (struct blocking_op){ .kind = OP_READ, .fd = rfd, .buf = buf, .len = sizeof(buf) };
	op_start(&op);
	CHECK(op_is_sleeping(&op, SLEEP_MS), "read() dang ngu");
	pthread_kill(op.th, SIGUSR1);
	msleep(SLEEP_MS);
	CHECK(g_sigcount == 1 && !op.done && thread_state(op.tid) == 'S',
	      "SA_RESTART: handler da chay (%d) va read() duoc khoi dong lai, van ngu",
	      (int)g_sigcount);
	CHECK(write(wfd, "R", 1) == 1, "ghi 1 byte");
	woke = op_wait(&op, WAKE_MS);
	CHECK(woke && op.ret == 1 && buf[0] == 'R', "read() khoi dong lai nhan duoc du lieu");

	CHECK(fill_nb(nfd, cap, 0) == cap, "lap day buffer");
	op = (struct blocking_op){ .kind = OP_WRITE, .fd = wfd, .buf = src, .len = 10 };
	op_start(&op);
	CHECK(op_is_sleeping(&op, SLEEP_MS), "write() dang ngu");
	pthread_kill(op.th, SIGUSR1);
	msleep(SLEEP_MS);
	CHECK(g_sigcount == 2 && !op.done, "SA_RESTART: write() duoc khoi dong lai, van ngu");
	CHECK(read(nfd, buf, 100) == 100, "doc 100 byte giai phong cho");
	woke = op_wait(&op, WAKE_MS);
	CHECK(woke && op.ret == 10, "write() khoi dong lai ghi xong 10 byte");

	signal(SIGUSR1, SIG_DFL);
	close(nfd); close(rfd); close(wfd);
	drain(g_dev0);
}

/* T09: con trỏ user không hợp lệ -> -EFAULT, buffer giữ nguyên */
void t09(void)
{
	size_t cap = dev_capacity();
	char buf[128];
	long pg = sysconf(_SC_PAGESIZE);
	drain(g_dev0);
	int fd = xopen(g_dev0, O_RDWR | O_NONBLOCK);
	void *bad = g_bad_ptr;	/* qua biến volatile để _FORTIFY_SOURCE không chặn lúc biên dịch */

	errno = 0;
	CHECK(write(fd, bad, 10) == -1 && errno == EFAULT, "write(con tro 0x1, 10) -> EFAULT");
	errno = 0;
	CHECK(read(fd, buf, 10) == -1 && errno == EAGAIN, "buffer van rong");

	CHECK(write(fd, "hello", 5) == 5, "ghi \"hello\"");
	errno = 0;
	CHECK(write(fd, bad, 1000) == -1 && errno == EFAULT, "write(con tro 0x1, 1000) -> EFAULT");
	errno = 0;
	CHECK(read(fd, bad, 100) == -1 && errno == EFAULT, "read(con tro 0x1, 100) -> EFAULT");
	ssize_t r = read(fd, buf, 100);
	CHECK(r == 5 && memcmp(buf, "hello", 5) == 0,
	      "buffer khong thay doi: van doc duoc dung \"hello\" (r=%zd)", r);

	/* Con trỏ hợp lệ một phần: 8 byte cuối của trang, trang sau đã unmap. */
	char *map = mmap(NULL, 2 * pg, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
	munmap(map + pg, pg);
	char *edge = map + pg - 8;
	memset(map, 'E', pg);
	errno = 0;
	CHECK(write(fd, edge, 32) == -1 && errno == EFAULT,
	      "write 32 byte, 8 byte dau hop le, phan sau khong -> EFAULT");
	errno = 0;
	CHECK(read(fd, buf, 10) == -1 && errno == EAGAIN, "khong byte nao duoc luu (buffer rong)");
	unsigned char pat[64];
	for (int i = 0; i < 64; i++) pat[i] = (unsigned char)(200 + i);
	CHECK(write(fd, pat, 32) == 32, "ghi 32 byte mau");
	errno = 0;
	CHECK(read(fd, edge, 32) == -1 && errno == EFAULT, "read 32 byte vao vung hop le mot phan -> EFAULT");
	r = read(fd, buf, 100);
	CHECK(r == 32 && memcmp(buf, pat, 32) == 0, "32 byte mau van con nguyen (r=%zd)", r);

	/* Vòng qua cuối ring: đoạn đầu chép được, đoạn sau lỗi (đã đọc 37 byte) */
	size_t consumed = 5 + 32;
	unsigned char *tmp = malloc(cap);
	size_t x = (2 * cap - 10 - consumed % cap) % cap;
	CHECK(fill_nb(fd, x, 0) == x && read(fd, tmp, cap) == (ssize_t)x,
	      "ghi roi doc %zu byte de dua head den vi tri cap-10", x);
	CHECK(write(fd, pat, 30) == 30, "ghi 30 byte vong qua cuoi ring (10 + 20)");
	errno = 0;
	CHECK(read(fd, map + pg - 10, 30) == -1 && errno == EFAULT,
	      "read 30 byte: doan 1 (10 byte) chep duoc, doan 2 loi -> EFAULT");
	r = read(fd, buf, 100);
	CHECK(r == 30 && memcmp(buf, pat, 30) == 0, "30 byte van con nguyen va dung thu tu (r=%zd)", r);
	CHECK(fill_nb(fd, cap - 30, 0) == cap - 30 && read(fd, tmp, cap) == (ssize_t)(cap - 30),
	      "dua head ve lai vi tri cap-10");
	free(tmp);
	errno = 0;
	CHECK(write(fd, map + pg - 20, 40) == -1 && errno == EFAULT,
	      "write 40 byte vong qua cuoi ring, nguon loi o doan 2 -> EFAULT");
	errno = 0;
	CHECK(read(fd, buf, 10) == -1 && errno == EAGAIN, "khong byte nao duoc luu");
	munmap(map, pg);
	close(fd);
}

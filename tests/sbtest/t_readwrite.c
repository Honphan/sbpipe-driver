/* t_readwrite.c - test read/write không cần ngủ */
#include "tests.h"

/* T01: read() khi có dữ liệu */
void t01(void)
{
	char buf[256];
	size_t cap = dev_capacity();

	drain(g_dev0);
	int fd = xopen(g_dev0, O_RDWR | O_NONBLOCK);

	CHECK(write(fd, "0123456789", 10) == 10, "write 10 byte \"0123456789\"");
	ssize_t r = read(fd, buf, 4);
	CHECK(r == 4 && memcmp(buf, "0123", 4) == 0,
	      "read(4) tra ve 4 byte cu nhat \"0123\" (r=%zd)", r);
	r = read(fd, buf, 100);
	CHECK(r == 6 && memcmp(buf, "456789", 6) == 0,
	      "read(100) chi tra ve 6 byte con lai \"456789\" (r=%zd)", r);
	errno = 0;
	r = read(fd, buf, 100);
	CHECK(r == -1 && errno == EAGAIN, "du lieu da bi xoa: buffer rong -> EAGAIN");

	/* So 20000 thao tác ngẫu nhiên với một FIFO mô phỏng */
	unsigned char *model = malloc(cap), *tmp = malloc(cap + 200), *rd = malloc(cap + 200);
	size_t mhead = 0, mcount = 0, mism = 0, nops = 20000, wrapped = 0;
	unsigned seed = 12345;
	for (size_t op = 0; op < nops; op++) {
		seed = seed * 1103515245u + 12345u;
		size_t len = 1 + (seed >> 8) % (op % 7 == 0 ? cap + 100 : 200);
		if ((seed >> 4) & 1) {				/* write */
			for (size_t i = 0; i < len; i++)
				tmp[i] = (unsigned char)(op + i * 13);
			size_t free_ = cap - mcount;
			ssize_t expect;
			if (free_ == 0 || (len <= SB_ATOMIC_MAX && free_ < len))
				expect = -1;
			else
				expect = len < free_ ? len : free_;
			errno = 0;
			ssize_t got = write(fd, tmp, len);
			if (got != expect || (got < 0 && errno != EAGAIN)) {
				if (mism++ < 5)
					INFO("op %zu write(%zu): got %zd expect %zd", op, len, got, expect);
				break;
			}
			for (ssize_t i = 0; i < got; i++)
				model[(mhead + mcount + i) % cap] = tmp[i];
			if (got > 0 && mhead + mcount + got > cap)
				wrapped++;
			if (got > 0)
				mcount += got;
		} else {					/* read */
			ssize_t expect = mcount ? (ssize_t)(len < mcount ? len : mcount) : -1;
			errno = 0;
			ssize_t got = read(fd, rd, len);
			if (got != expect || (got < 0 && errno != EAGAIN)) {
				if (mism++ < 5)
					INFO("op %zu read(%zu): got %zd expect %zd", op, len, got, expect);
				break;
			}
			for (ssize_t i = 0; i < got; i++) {
				if (rd[i] != model[(mhead + i) % cap]) {
					if (mism++ < 5)
						INFO("op %zu: byte %zd sai", op, i);
					break;
				}
			}
			if (got > 0) {
				mhead = (mhead + got) % cap;
				mcount -= got;
			}
		}
	}
	CHECK(mism == 0, "mo hinh FIFO: %zu thao tac ngau nhien, %zu lan vong qua cuoi "
	      "ring, 0 sai khac (thuc te %zu)", nops, wrapped, mism);
	free(model); free(tmp); free(rd);
	close(fd);
	drain(g_dev0);
}

/* T03: read() rỗng, không còn writer -> trả 0 (EOF) */
void t03(void)
{
	char buf[64];
	int err;
	drain(g_dev0);

	int rfd = xopen(g_dev0, O_RDONLY);
	double t0 = now_sec();
	ssize_t r = timed_io(OP_READ, rfd, buf, sizeof(buf), WAKE_MS, &err);
	CHECK(r == 0, "chi co reader (khong writer), buffer rong: read() = 0 ngay (r=%zd, %.1f ms)",
	      r, (now_sec() - t0) * 1000);

	int wfd = xopen(g_dev0, O_WRONLY);
	CHECK(write(wfd, "abc", 3) == 3, "writer ghi \"abc\" roi dong");
	close(wfd);
	r = read(rfd, buf, sizeof(buf));
	CHECK(r == 3 && memcmp(buf, "abc", 3) == 0, "reader van doc duoc \"abc\" con lai (r=%zd)", r);
	r = timed_io(OP_READ, rfd, buf, sizeof(buf), WAKE_MS, &err);
	CHECK(r == 0, "sau do read() = 0 (EOF) (r=%zd)", r);

	/* Reader đang ngủ phải được đánh thức khi writer CUỐI CÙNG đóng. */
	int w1 = xopen(g_dev0, O_WRONLY), w2 = xopen(g_dev0, O_RDWR);
	struct blocking_op op = { .kind = OP_READ, .fd = rfd, .buf = buf, .len = sizeof(buf) };
	op_start(&op);
	CHECK(op_is_sleeping(&op, SLEEP_MS), "co 2 writer: reader ngu");
	close(w1);
	CHECK(op_is_sleeping(&op, SLEEP_MS), "dong 1 writer (con 1 writer O_RDWR): reader van ngu");
	close(w2);
	int woke = op_wait(&op, WAKE_MS);
	CHECK(woke && op.ret == 0, "dong writer cuoi cung: reader thuc day va nhan 0 (EOF)");
	close(rfd);
}

/* T04: write() còn chỗ -> ghi được bao nhiêu ghi bấy nhiêu */
void t04(void)
{
	size_t cap = dev_capacity();
	drain(g_dev0);
	int fd = xopen(g_dev0, O_RDWR | O_NONBLOCK);
	unsigned char *a = pattern(cap, 1), *b = pattern(300, 2), *out = malloc(cap + 10);

	ssize_t r = write(fd, a, cap - 100);
	CHECK(r == (ssize_t)(cap - 100), "write(%zu) vao buffer rong -> %zd", cap - 100, r);
	r = write(fd, b, 300);
	CHECK(r == 100, "write(300) khi chi con 100 byte trong -> luu 100, tra ve %zd", r);
	errno = 0;
	r = write(fd, b, 1);
	CHECK(r == -1 && errno == EAGAIN, "buffer day: write(1) khong luu them gi (EAGAIN)");
	r = read(fd, out, cap + 10);
	CHECK(r == (ssize_t)cap && memcmp(out, a, cap - 100) == 0 &&
	      memcmp(out + cap - 100, b, 100) == 0,
	      "doc lai dung %zu byte: (cap-100) byte cua lan 1 + 100 byte dau cua lan 2", cap);

	/* Fd chặn: ghi quá chỗ trống phải trả về ngay, không chờ ghi hết */
	int bfd = xopen(g_dev0, O_RDWR);
	CHECK(fill_nb(fd, cap - 50, 0) == cap - 50, "lap day buffer, chi con 50 byte trong");
	int err;
	unsigned char *big = pattern(1000, 3);
	r = timed_io(OP_WRITE, bfd, big, 1000, WAKE_MS, &err);
	CHECK(r == 50, "fd che do chan: write(1000) voi 50 byte trong tra ve ngay 50 (r=%zd)", r);
	free(a); free(b); free(out); free(big);
	close(bfd);
	close(fd);
	drain(g_dev0);
}

/* T07: O_NONBLOCK -> trả -EAGAIN thay vì ngủ */
void t07(void)
{
	size_t cap = dev_capacity();
	char buf[2048];
	drain(g_dev0);
	int fd = xopen(g_dev0, O_RDWR | O_NONBLOCK);
	double t0 = now_sec();
	errno = 0;
	ssize_t r = read(fd, buf, 10);
	CHECK(r == -1 && errno == EAGAIN, "read() khong chan tren buffer rong (con writer) -> EAGAIN");
	CHECK(fill_nb(fd, cap, 0) == cap, "lap day buffer");
	errno = 0;
	r = write(fd, buf, 1);
	CHECK(r == -1 && errno == EAGAIN, "write(1) khong chan tren buffer day -> EAGAIN");
	errno = 0;
	r = write(fd, buf, 64);
	CHECK(r == -1 && errno == EAGAIN, "write(64) khong chan tren buffer day -> EAGAIN");
	errno = 0;
	r = write(fd, buf, 2000);
	CHECK(r == -1 && errno == EAGAIN, "write(2000) khong chan tren buffer day -> EAGAIN");
	double dt = (now_sec() - t0) * 1000;
	CHECK(dt < 1000, "cac loi goi tra ve ngay, khong ngu (%.1f ms)", dt);
	close(fd);
	drain(g_dev0);

	/* Bật O_NONBLOCK bằng fcntl trên fd vốn chặn. */
	int bfd = xopen(g_dev0, O_RDWR);
	fcntl(bfd, F_SETFL, fcntl(bfd, F_GETFL) | O_NONBLOCK);
	errno = 0;
	r = read(bfd, buf, 10);
	CHECK(r == -1 && errno == EAGAIN, "O_NONBLOCK dat bang fcntl(): read() -> EAGAIN");
	close(bfd);

	/* Rỗng và không còn writer: read() không phải ngủ -> trả 0, không EAGAIN. */
	int rfd = xopen(g_dev0, O_RDONLY | O_NONBLOCK);
	r = read(rfd, buf, 10);
	CHECK(r == 0, "O_NONBLOCK nhung khong con writer: read() = 0 (khong phai EAGAIN)");
	close(rfd);
}

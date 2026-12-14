/* t_blocking.c - test ngủ/đánh thức và ghi nguyên khối */
#include "tests.h"

/* T02: read() rỗng, còn writer -> ngủ đến khi có dữ liệu */
void t02(void)
{
	char buf[128];
	drain(g_dev0);
	int wfd = xopen(g_dev0, O_WRONLY);
	int rfd = xopen(g_dev0, O_RDONLY);

	struct blocking_op op = { .kind = OP_READ, .fd = rfd, .buf = buf, .len = sizeof(buf) };
	double t0 = now_sec();
	op_start(&op);
	CHECK(op_is_sleeping(&op, SLEEP_MS),
	      "read() tren buffer rong (con writer) dang ngu, trang thai luong = '%c'",
	      thread_state(op.tid));
	CHECK(write(wfd, "hello", 5) == 5, "writer ghi \"hello\"");
	int woke = op_wait(&op, WAKE_MS);
	CHECK(woke && op.ret == 5 && memcmp(buf, "hello", 5) == 0,
	      "reader duoc danh thuc, nhan dung \"hello\" (ret=%zd) sau %.0f ms",
	      woke ? op.ret : -2, (now_sec() - t0) * 1000);

	/* 4 reader cùng ngủ: mỗi byte chỉ đánh thức đúng một reader */
	enum { NR = 4 };
	struct blocking_op ops[NR];
	char bufs[NR][16];
	int fds[NR];
	for (int i = 0; i < NR; i++) {
		fds[i] = xopen(g_dev0, O_RDONLY);
		ops[i] = (struct blocking_op){ .kind = OP_READ, .fd = fds[i],
					       .buf = bufs[i], .len = sizeof(bufs[i]) };
		op_start(&ops[i]);
	}
	msleep(SLEEP_MS);
	int sleeping = 0;
	for (int i = 0; i < NR; i++)
		sleeping += !ops[i].done && thread_state(ops[i].tid) == 'S';
	CHECK(sleeping == NR, "%d reader cung ngu tren buffer rong", sleeping);
	int ok = 1;
	for (int k = 1; k <= NR - 1; k++) {
		CHECK(write(wfd, "x", 1) == 1, "ghi 1 byte lan %d", k);
		msleep(SLEEP_MS);
		int done = 0, still = 0;
		for (int i = 0; i < NR; i++) {
			if (ops[i].done)
				done++;
			else if (thread_state(ops[i].tid) == 'S')
				still++;
		}
		if (done != k || still != NR - k)
			ok = 0;
		INFO("sau %d byte: %d reader da tra ve, %d reader van ngu", k, done, still);
	}
	CHECK(ok, "moi byte chi dung mot reader nhan, cac reader khac kiem tra lai va ngu tiep");
	close(wfd);			/* writer cuối cùng đóng -> reader còn lại nhận EOF */
	int eof_ok = 1, total = 0;
	for (int i = 0; i < NR; i++) {
		if (!op_wait(&ops[i], WAKE_MS)) { eof_ok = 0; continue; }
		if (ops[i].ret == 1) total++;
		else if (ops[i].ret != 0) eof_ok = 0;
		close(fds[i]);
	}
	CHECK(eof_ok && total == NR - 1, "tong cong %d byte duoc doc dung mot lan, reader cuoi nhan 0 (EOF)", total);
	close(rfd);
}

/* T05: write() khi đầy -> ngủ đến khi có chỗ trống */
void t05(void)
{
	size_t cap = dev_capacity();
	unsigned char buf[200];
	drain(g_dev0);
	int nfd = xopen(g_dev0, O_RDWR | O_NONBLOCK);
	int wfd = xopen(g_dev0, O_WRONLY);
	CHECK(fill_nb(nfd, cap, 10) == cap, "lap day buffer (%zu byte)", cap);

	unsigned char *src = pattern(100, 9);
	struct blocking_op op = { .kind = OP_WRITE, .fd = wfd, .buf = src, .len = 100 };
	op_start(&op);
	CHECK(op_is_sleeping(&op, SLEEP_MS), "write(100) tren buffer day dang ngu (trang thai '%c')",
	      thread_state(op.tid));
	CHECK(read(nfd, buf, 50) == 50, "reader doc 50 byte -> giai phong 50 byte");
	int woke = op_wait(&op, WAKE_MS);
	CHECK(woke && op.ret == 50, "writer thuc day, luu 50 byte (nhieu nhat co the) (ret=%zd)",
	      woke ? op.ret : -2);

	/* Dữ liệu: cap-50 byte cũ, rồi 50 byte đầu của src. */
	unsigned char *all = malloc(cap + 10), *exp = malloc(cap);
	for (size_t i = 0; i < cap; i++)
		exp[i] = (unsigned char)(10 + i);
	ssize_t r = read(nfd, all, cap + 10);
	CHECK(r == (ssize_t)cap && memcmp(all, exp + 50, cap - 50) == 0 &&
	      memcmp(all + cap - 50, src, 50) == 0, "thu tu du lieu dung sau khi writer duoc danh thuc");

	/* 3 writer cùng ngủ: đọc 64 byte chỉ cho đúng 1 writer ghi xong */
	enum { NW = 3 };
	CHECK(fill_nb(nfd, cap, 0) == cap, "lap day lai buffer");
	struct blocking_op ops[NW];
	unsigned char blk[NW][64];
	int fds[NW];
	for (int i = 0; i < NW; i++) {
		memset(blk[i], 'A' + i, 64);
		fds[i] = xopen(g_dev0, O_WRONLY);
		ops[i] = (struct blocking_op){ .kind = OP_WRITE, .fd = fds[i], .buf = blk[i], .len = 64 };
		op_start(&ops[i]);
	}
	msleep(SLEEP_MS);
	int sl = 0;
	for (int i = 0; i < NW; i++)
		sl += !ops[i].done && thread_state(ops[i].tid) == 'S';
	CHECK(sl == NW, "%d writer cung ngu tren buffer day", sl);
	int ok = 1;
	for (int k = 1; k <= NW; k++) {
		CHECK(read(nfd, buf, 64) == 64, "doc 64 byte lan %d", k);
		msleep(SLEEP_MS);
		int done = 0;
		for (int i = 0; i < NW; i++)
			done += ops[i].done;
		INFO("sau lan doc %d: %d writer da xong", k, done);
		if (done != k)
			ok = 0;
	}
	CHECK(ok, "moi 64 byte giai phong chi cho dung 1 writer hoan thanh");
	for (int i = 0; i < NW; i++) {
		op_wait(&ops[i], WAKE_MS);
		close(fds[i]);
	}
	free(src); free(all); free(exp);
	close(wfd);
	close(nfd);
	drain(g_dev0);
}

/* T06: write() <= 64 byte luôn được ghi nguyên khối */
struct t06_writer { int id; int nrec; int fd; };

static void *t06_writer_fn(void *arg)
{
	struct t06_writer *w = arg;
	int fd = w->fd;
	unsigned seed = 777 + w->id;
	unsigned char rec[SB_ATOMIC_MAX];
	for (int i = 0; i < w->nrec; i++) {
		seed = seed * 1103515245u + 12345u;
		int L = 2 + (seed >> 10) % (SB_ATOMIC_MAX - 1);	/* 2..64 */
		rec[0] = (unsigned char)L;
		memset(rec + 1, 'A' + w->id, L - 1);
		ssize_t r = write(fd, rec, L);
		if (r != L) {
			printf("    [FAIL] writer %d: write(%d) = %zd\n", w->id, L, r);
			g_failures++;
			break;
		}
	}
	close(fd);
	return NULL;
}

void t06(void)
{
	size_t cap = dev_capacity();
	unsigned char buf[256];
	drain(g_dev0);
	int nfd = xopen(g_dev0, O_RDWR | O_NONBLOCK);

	CHECK(fill_nb(nfd, cap - 10, 0) == cap - 10, "lap day buffer, con 10 byte trong");
	memset(buf, 'Z', 64);
	errno = 0;
	ssize_t r = write(nfd, buf, 64);
	CHECK(r == -1 && errno == EAGAIN, "write(64) voi 10 byte trong: khong ghi tung phan, EAGAIN");
	r = write(nfd, buf, 11);
	CHECK(r == -1 && errno == EAGAIN, "write(11) voi 10 byte trong: EAGAIN");
	r = write(nfd, buf, 65);
	CHECK(r == 10, "write(65) (>64, khong yeu cau atomic) luu duoc 10 byte (r=%zd)", r);
	drain(g_dev0);

	/* Writer chặn 64 byte: chỉ thức khi có >= 64 byte trống. */
	int wfd = xopen(g_dev0, O_WRONLY);
	CHECK(fill_nb(nfd, cap - 10, 0) == cap - 10, "lap day lai, con 10 byte trong");
	struct blocking_op op = { .kind = OP_WRITE, .fd = wfd, .buf = buf, .len = 64 };
	op_start(&op);
	CHECK(op_is_sleeping(&op, SLEEP_MS), "write(64) chan dang ngu (10 byte trong)");
	CHECK(read(nfd, buf + 100, 30) == 30, "doc 30 byte -> 40 byte trong");
	CHECK(op_is_sleeping(&op, SLEEP_MS), "40 < 64: writer van ngu, khong ghi tung phan");
	CHECK(read(nfd, buf + 100, 30) == 30, "doc them 30 byte -> 70 byte trong");
	int woke = op_wait(&op, WAKE_MS);
	CHECK(woke && op.ret == 64, "writer ghi tron 64 byte mot lan (ret=%zd)", woke ? op.ret : -2);
	unsigned char *all = malloc(cap);
	r = read(nfd, all, cap);
	int contiguous = r == (ssize_t)(cap - 70 + 64);
	for (int i = 0; contiguous && i < 64; i++)
		contiguous = all[r - 64 + i] == 'Z';
	CHECK(contiguous, "64 byte 'Z' nam lien nhau o cuoi buffer");
	free(all);
	close(wfd);
	close(nfd);

	/* 4 writer ghi bản ghi 2..64 byte, mỗi bản ghi phải còn nguyên */
	enum { NW = 4, NREC = 20000 };
	drain(g_dev0);
	int rfd = xopen(g_dev0, O_RDONLY);
	pthread_t th[NW];
	struct t06_writer ws[NW];
	/* Mở fd của mọi writer TRƯỚC khi chạy, để reader không gặp EOF sớm. */
	for (int i = 0; i < NW; i++)
		ws[i] = (struct t06_writer){ i, NREC, xopen(g_dev0, O_WRONLY) };
	for (int i = 0; i < NW; i++)
		pthread_create(&th[i], NULL, t06_writer_fn, &ws[i]);
	size_t cnt[NW] = { 0 }, bad = 0, total_bytes = 0;
	unsigned char rbuf[512], cur = 0, curid = 0;
	int need = 0;	/* số byte còn thiếu của bản ghi hiện tại */
	unsigned seed = 99;
	for (;;) {
		seed = seed * 1103515245u + 12345u;
		size_t len = 1 + (seed >> 8) % sizeof(rbuf);
		ssize_t n = read(rfd, rbuf, len);
		if (n < 0) { bad++; break; }
		if (n == 0) break;
		total_bytes += n;
		for (ssize_t i = 0; i < n; i++) {
			unsigned char c = rbuf[i];
			if (need == 0) {
				if (c < 2 || c > SB_ATOMIC_MAX) { bad++; continue; }
				cur = c; need = c - 1; curid = 0;
			} else {
				if (curid == 0) {
					curid = c;
					if (c < 'A' || c >= 'A' + NW) bad++;
				} else if (c != curid) {
					bad++;
				}
				if (--need == 0 && curid >= 'A' && curid < 'A' + NW)
					cnt[curid - 'A']++;
			}
		}
	}
	(void)cur;
	for (int i = 0; i < NW; i++)
		pthread_join(th[i], NULL);
	CHECK(bad == 0, "khong co ban ghi nao bi tron byte cua writer khac (loi = %zu)", bad);
	CHECK(cnt[0] == NREC && cnt[1] == NREC && cnt[2] == NREC && cnt[3] == NREC,
	      "nhan du ban ghi tu moi writer: %zu %zu %zu %zu / %d", cnt[0], cnt[1], cnt[2], cnt[3], NREC);
	close(rfd);
}

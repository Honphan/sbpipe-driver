/* t_poll.c - test poll() */
#include "tests.h"
#include <sys/epoll.h>

/* T10: poll() báo đúng trạng thái đọc/ghi */
void t10(void)
{
	size_t cap = dev_capacity();
	char buf[256];
	drain(g_dev0);
	int fd = xopen(g_dev0, O_RDWR | O_NONBLOCK);
	short ev = poll_now(fd);
	CHECK(!(ev & POLLIN) && (ev & POLLOUT), "buffer rong: POLLOUT, khong POLLIN (revents=0x%x)", ev);
	CHECK(write(fd, "a", 1) == 1, "ghi 1 byte");
	ev = poll_now(fd);
	CHECK((ev & POLLIN) && (ev & POLLOUT) && (ev & POLLRDNORM) && (ev & POLLWRNORM),
	      "co du lieu va con cho: POLLIN|POLLOUT (revents=0x%x)", ev);
	CHECK(fill_nb(fd, cap - 1, 0) == cap - 1, "lap day buffer");
	ev = poll_now(fd);
	CHECK((ev & POLLIN) && !(ev & POLLOUT), "buffer day: POLLIN, khong POLLOUT (revents=0x%x)", ev);
	CHECK(read(fd, buf, 1) == 1, "doc 1 byte");
	ev = poll_now(fd);
	CHECK((ev & POLLIN) && (ev & POLLOUT), "con 1 byte trong: POLLOUT tro lai (revents=0x%x)", ev);
	CHECK(fill_nb(fd, 1, 0) == 1, "lap day lai");

	/* poll() chặn chờ POLLOUT, được đánh thức khi reader đọc. */
	struct blocking_op op = { .kind = OP_POLL, .fd = fd, .events = POLLOUT, .poll_timeout = 10000 };
	op_start(&op);
	CHECK(op_is_sleeping(&op, SLEEP_MS), "poll(POLLOUT) tren buffer day dang ngu");
	CHECK(read(fd, buf, 10) == 10, "doc 10 byte");
	int woke = op_wait(&op, WAKE_MS);
	CHECK(woke && op.ret == 1 && (op.revents & POLLOUT), "poll() thuc day voi POLLOUT");
	drain(g_dev0);

	/* poll() chặn chờ POLLIN, được đánh thức khi writer ghi. */
	op = (struct blocking_op){ .kind = OP_POLL, .fd = fd, .events = POLLIN, .poll_timeout = 10000 };
	op_start(&op);
	CHECK(op_is_sleeping(&op, SLEEP_MS), "poll(POLLIN) tren buffer rong dang ngu");
	int wfd = xopen(g_dev0, O_WRONLY);
	CHECK(write(wfd, "z", 1) == 1, "writer ghi 1 byte");
	woke = op_wait(&op, WAKE_MS);
	CHECK(woke && op.ret == 1 && (op.revents & POLLIN), "poll() thuc day voi POLLIN");

	/* epoll cũng dùng cùng cơ chế poll_wait. */
	int ep = epoll_create1(0);
	struct epoll_event e = { .events = EPOLLIN }, out;
	epoll_ctl(ep, EPOLL_CTL_ADD, fd, &e);
	CHECK(epoll_wait(ep, &out, 1, 0) == 1, "epoll: bao EPOLLIN khi co du lieu");
	CHECK(read(fd, buf, 10) == 1, "doc het");
	CHECK(epoll_wait(ep, &out, 1, 0) == 0, "epoll: khong bao EPOLLIN khi rong");
	close(ep);
	close(wfd);
	close(fd);

	/* Rỗng và không còn writer: POLLHUP (read() sẽ trả 0 ngay). */
	int rfd = xopen(g_dev0, O_RDONLY | O_NONBLOCK);
	struct pollfd p = { .fd = rfd, .events = POLLIN };
	CHECK(poll(&p, 1, 0) == 1 && (p.revents & POLLHUP) && !(p.revents & POLLIN),
	      "rong va khong con writer: POLLHUP, khong POLLIN (revents=0x%x)", p.revents);
	close(rfd);
}

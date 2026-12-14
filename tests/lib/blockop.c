/* blockop.c - xem blockop.h. */
#include "testlib.h"
#include "blockop.h"

static void *blocking_op_thread(void *arg)
{
	struct blocking_op *op = arg;
	op->tid = gettid_();
	__atomic_store_n(&op->started, 1, __ATOMIC_SEQ_CST);
	errno = 0;
	if (op->kind == OP_READ) {
		op->ret = read(op->fd, op->buf, op->len);
	} else if (op->kind == OP_WRITE) {
		op->ret = write(op->fd, op->buf, op->len);
	} else {
		struct pollfd p = { .fd = op->fd, .events = op->events };
		op->ret = poll(&p, 1, op->poll_timeout);
		op->revents = p.revents;
	}
	op->err = errno;
	__atomic_store_n(&op->done, 1, __ATOMIC_SEQ_CST);
	return NULL;
}

void op_start(struct blocking_op *op)
{
	op->started = op->done = 0;
	op->tid = 0;
	if (pthread_create(&op->th, NULL, blocking_op_thread, op))
		DIE("pthread_create");
	while (!__atomic_load_n(&op->started, __ATOMIC_SEQ_CST))
		msleep(1);
}

int op_wait(struct blocking_op *op, int timeout_ms)
{
	double end = now_sec() + timeout_ms / 1000.0;
	while (!__atomic_load_n(&op->done, __ATOMIC_SEQ_CST)) {
		if (now_sec() > end)
			return 0;
		msleep(2);
	}
	pthread_join(op->th, NULL);
	return 1;
}

int op_is_sleeping(struct blocking_op *op, int ms)
{
	msleep(ms);
	if (__atomic_load_n(&op->done, __ATOMIC_SEQ_CST))
		return 0;
	return thread_state(op->tid) == 'S';
}

ssize_t timed_io(enum op_kind kind, int fd, void *buf, size_t len,
		 int timeout_ms, int *err)
{
	struct blocking_op *op = calloc(1, sizeof(*op));
	op->kind = kind; op->fd = fd; op->buf = buf; op->len = len;
	op->events = POLLIN | POLLOUT; op->poll_timeout = 0;
	op_start(op);
	if (!op_wait(op, timeout_ms)) {
		/* rò rỉ op có chủ ý: luồng vẫn kẹt trong kernel */
		if (err)
			*err = ETIMEDOUT;
		return -2;
	}
	ssize_t r = op->ret;
	if (err)
		*err = op->err;
	free(op);
	return r;
}

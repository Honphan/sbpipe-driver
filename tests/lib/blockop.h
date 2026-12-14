/*
 * blockop.h - chạy một lời gọi có thể chặn (read/write/poll) trong luồng riêng
 * để test kiểm tra được "đang ngủ" / "đã được đánh thức" một cách khách quan.
 *
 *   op_start()       khởi động luồng thực hiện lời gọi
 *   op_is_sleeping() sau ms mili giây lời gọi chưa xong VÀ luồng ở trạng thái S
 *   op_wait()        chờ lời gọi xong (tối đa timeout_ms)
 *   timed_io()       một lời gọi có thời hạn: treo -> trả -2 thay vì treo test
 */
#ifndef SBPIPE_BLOCKOP_H
#define SBPIPE_BLOCKOP_H

#include <pthread.h>
#include <sys/types.h>

enum op_kind { OP_READ, OP_WRITE, OP_POLL };

struct blocking_op {
	enum op_kind kind;
	int fd;
	void *buf;
	size_t len;
	short events;		/* cho OP_POLL */
	int poll_timeout;	/* ms */
	/* kết quả */
	volatile pid_t tid;
	volatile int started;
	volatile int done;
	ssize_t ret;
	int err;
	short revents;
	pthread_t th;
};

void op_start(struct blocking_op *op);
int op_wait(struct blocking_op *op, int timeout_ms);	/* 1 nếu đã xong */
int op_is_sleeping(struct blocking_op *op, int ms);
ssize_t timed_io(enum op_kind kind, int fd, void *buf, size_t len,
		 int timeout_ms, int *err);

#endif /* SBPIPE_BLOCKOP_H */

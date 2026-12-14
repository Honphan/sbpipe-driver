/* tests.h - khai báo các test case của sbtest (danh sách nằm trong main.c) */
#ifndef SBPIPE_SBTEST_TESTS_H
#define SBPIPE_SBTEST_TESTS_H

#include <pthread.h>
#include <signal.h>
#include <sys/mman.h>

#include "testlib.h"
#include "blockop.h"

#define SLEEP_MS   300	/* thời gian chờ trước khi kết luận "đang ngủ" */
#define WAKE_MS    3000	/* thời hạn tối đa để một tiến trình ngủ được đánh thức */

/* t_readwrite.c */
void t01(void);		/* read() khi có dữ liệu */
void t03(void);		/* read() rỗng, không còn writer -> 0 */
void t04(void);		/* write() còn chỗ -> lưu nhiều nhất có thể */
void t07(void);		/* O_NONBLOCK -> -EAGAIN */
/* t_blocking.c */
void t02(void);		/* read() rỗng + còn writer -> ngủ */
void t05(void);		/* write() đầy -> ngủ */
void t06(void);		/* write() <= 64 byte nguyên khối */
/* t_errors.c */
void t08(void);		/* signal khi ngủ -> -ERESTARTSYS */
void t09(void);		/* con trỏ user lỗi -> -EFAULT */
/* t_poll.c */
void t10(void);		/* poll() */
/* t_device.c */
void t12(void);		/* hai thiết bị độc lập */
void t13(void);		/* tham số capacity */
void t14(void);		/* lseek() -> -ESPIPE */
/* t_locking.c */
void t15(void);		/* không ngủ khi giữ lock */

#endif /* SBPIPE_SBTEST_TESTS_H */

/* SPDX-License-Identifier: GPL-2.0 */
/*
 * sbpipe.h - khai báo dùng chung giữa các file của driver sbpipe.
 */
#ifndef SBPIPE_H
#define SBPIPE_H

#include <linux/cdev.h>
#include <linux/device.h>
#include <linux/fs.h>
#include <linux/mutex.h>
#include <linux/wait.h>

#include "ringbuf.h"

#define SBPIPE_NAME		"sbpipe"	
#define SBPIPE_NR_DEVS		2
#define SBPIPE_ATOMIC_MAX	64
#define SBPIPE_MIN_CAPACITY	SBPIPE_ATOMIC_MAX
#define SBPIPE_MAX_CAPACITY	(1U << 20)	/* 1 MiB */

/*
 * SBPIPE_BUG 
 *   0 - driver đúng;
 *   1 - cố ý BỎ LOCK;
 *   2 - cố ý NGỦ KHI GIỮ LOCK mà phía đánh thức cần.
 */
#ifndef SBPIPE_BUG
#define SBPIPE_BUG 0
#endif

/*
 * Một thiết bị sbpipe. rb.head, rb.count, nreaders, nwriters được bảo vệ bởi
 * lock; rb.data, rb.size, cdev, device không đổi sau sbpipe_dev_create().
 * nwriters (nreaders) = số struct file đang mở với FMODE_WRITE (FMODE_READ).
 */
struct sbpipe_dev {
	struct ringbuf rb;		/* dữ liệu của pipe */
	unsigned int nreaders;		/* số file mở để đọc */
	unsigned int nwriters;		/* số file mở để ghi */
	struct mutex lock;		/* lock riêng của thiết bị */
	wait_queue_head_t readq;	/* tiến trình đọc chờ dữ liệu / EOF */
	wait_queue_head_t writeq;	/* tiến trình ghi chờ chỗ trống */
	struct cdev cdev;
	struct device *device;
	bool cdev_added;
};

/* sbpipe_fops.c */
extern const struct file_operations sbpipe_fops;

/* sbpipe_dev.c */
int sbpipe_dev_create(struct sbpipe_dev *dev, struct class *cls, dev_t devt,
		      int minor, size_t capacity);
void sbpipe_dev_destroy(struct sbpipe_dev *dev, struct class *cls);

#endif 

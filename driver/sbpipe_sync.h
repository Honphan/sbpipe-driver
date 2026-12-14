/* SPDX-License-Identifier: GPL-2.0 */
/*
 * sbpipe_sync.h - lock và trình tự ngủ/đánh thức của một thiết bị sbpipe.
 */
#ifndef SBPIPE_SYNC_H
#define SBPIPE_SYNC_H

#include <linux/mutex.h>
#include <linux/wait.h>

#include "sbpipe.h"

/* ---- Lock --- */
#if SBPIPE_BUG == 1	/* LỖI CỐ Ý: bỏ lock hoàn toàn */
static inline int sbpipe_lock_interruptible(struct sbpipe_dev *dev) { return 0; }
static inline void sbpipe_lock(struct sbpipe_dev *dev) { }
static inline void sbpipe_unlock(struct sbpipe_dev *dev) { }
#else
static inline int sbpipe_lock_interruptible(struct sbpipe_dev *dev)
{
	return mutex_lock_interruptible(&dev->lock);
}

static inline void sbpipe_lock(struct sbpipe_dev *dev)
{
	mutex_lock(&dev->lock);
}

static inline void sbpipe_unlock(struct sbpipe_dev *dev)
{
	mutex_unlock(&dev->lock);
}
#endif

/* điều kiện đánh thức  */
static inline bool sbpipe_readable(struct sbpipe_dev *dev)
{
	return !ringbuf_empty(&dev->rb) || READ_ONCE(dev->nwriters) == 0;
}

static inline bool sbpipe_writable(struct sbpipe_dev *dev, size_t need)
{
	return ringbuf_space(&dev->rb) >= need;
}

#if SBPIPE_BUG == 2	/* LỖI CỐ Ý: ngủ trong khi vẫn giữ lock */
#define sbpipe_wait(dev, wq, cond)					\
({									\
	int __ret = wait_event_interruptible(wq, cond);			\
	if (__ret)							\
		sbpipe_unlock(dev);					\
	__ret;								\
})
#else
#define sbpipe_wait(dev, wq, cond)					\
({									\
	int __ret;							\
	sbpipe_unlock(dev);				\
	__ret = wait_event_interruptible(wq, cond);	\
	if (!__ret && sbpipe_lock_interruptible(dev))		\
		__ret = -ERESTARTSYS;					\
	__ret;								\
})
#endif

#endif 

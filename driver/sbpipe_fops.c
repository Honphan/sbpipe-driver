// SPDX-License-Identifier: GPL-2.0
/*
 * sbpipe_fops.c - các thao tác file của sbpipe: hành vi của một pipe.
 *
 *   open   
 *   read    
 *   write   
 *   poll    
 *   release
 */
#include <linux/module.h>
#include <linux/fs.h>
#include <linux/poll.h>
#include <linux/sched.h>

#include "sbpipe.h"
#include "sbpipe_sync.h"

static int sbpipe_open(struct inode *inode, struct file *filp)
{
	struct sbpipe_dev *dev = container_of(inode->i_cdev, struct sbpipe_dev, cdev);
	int ret;

	ret = stream_open(inode, filp);	/* bỏ FMODE_LSEEK/PREAD/PWRITE */
	if (ret)
		return ret;
	filp->private_data = dev;

	sbpipe_lock(dev);
	if (filp->f_mode & FMODE_READ)
		dev->nreaders++;
	if (filp->f_mode & FMODE_WRITE)
		dev->nwriters++;
	sbpipe_unlock(dev);
	return 0;
}

static int sbpipe_release(struct inode *inode, struct file *filp)
{
	struct sbpipe_dev *dev = filp->private_data;
	bool last_writer = false;

	sbpipe_lock(dev);
	if (filp->f_mode & FMODE_READ)
		dev->nreaders--;
	if (filp->f_mode & FMODE_WRITE) {
		dev->nwriters--;
		last_writer = (dev->nwriters == 0);
	}
	sbpipe_unlock(dev);

	/* Reader đang ngủ trên buffer rỗng phải thức để trả về EOF */
	if (last_writer)
		wake_up_interruptible(&dev->readq);
	return 0;
}

static ssize_t sbpipe_read(struct file *filp, char __user *ubuf, size_t len,
			   loff_t *ppos)
{
	struct sbpipe_dev *dev = filp->private_data;
	ssize_t ret;

	if (len == 0)
		return 0;
	if (sbpipe_lock_interruptible(dev))
		return -ERESTARTSYS;

	/* Điều kiện luôn được kiểm tra, sau mỗi lần thức */
	while (ringbuf_empty(&dev->rb)) {
		if (READ_ONCE(dev->nwriters) == 0) {	/* rỗng + hết writer */
			ret = 0;			/* EOF */
			goto out_unlock;
		}
		if (filp->f_flags & O_NONBLOCK) {
			ret = -EAGAIN;
			goto out_unlock;
		}
		if (sbpipe_wait(dev, dev->readq, sbpipe_readable(dev)))
			return -ERESTARTSYS;
	}

	ret = ringbuf_to_user(&dev->rb, ubuf, len);

out_unlock:
	sbpipe_unlock(dev);
	if (ret > 0)
		wake_up_interruptible(&dev->writeq);	/* đã có chỗ trống */
	return ret;
}

static ssize_t sbpipe_write(struct file *filp, const char __user *ubuf,
			    size_t len, loff_t *ppos)
{
	struct sbpipe_dev *dev = filp->private_data;
	size_t need;
	ssize_t ret;

	if (len == 0)
		return 0;

	/* <= 64 byte: cần đủ chỗ cho cả khối. Lớn hơn: 1 byte. */
	need = (len <= SBPIPE_ATOMIC_MAX) ? len : 1;

	if (sbpipe_lock_interruptible(dev))
		return -ERESTARTSYS;

	while (!sbpipe_writable(dev, need)) {	
		if (filp->f_flags & O_NONBLOCK) {
			ret = -EAGAIN;
			goto out_unlock;
		}
		if (sbpipe_wait(dev, dev->writeq, sbpipe_writable(dev, need)))
			return -ERESTARTSYS;
	}

	ret = ringbuf_from_user(&dev->rb, ubuf, len);

out_unlock:
	sbpipe_unlock(dev);
	if (ret > 0)
		wake_up_interruptible(&dev->readq);	/* đã có dữ liệu */
	return ret;
}

static __poll_t sbpipe_poll(struct file *filp, poll_table *wait)
{
	struct sbpipe_dev *dev = filp->private_data;
	__poll_t mask = 0;

	poll_wait(filp, &dev->readq, wait);
	poll_wait(filp, &dev->writeq, wait);

	sbpipe_lock(dev);
	if (!ringbuf_empty(&dev->rb))
		mask |= EPOLLIN | EPOLLRDNORM;		/* đọc được */
	else if (dev->nwriters == 0)
		mask |= EPOLLHUP;			/* rỗng và hết writer: EOF */
	if (!ringbuf_full(&dev->rb))
		mask |= EPOLLOUT | EPOLLWRNORM;		/* ghi được */
	sbpipe_unlock(dev);

	return mask;
}

const struct file_operations sbpipe_fops = {
	.owner		= THIS_MODULE,
	.open		= sbpipe_open,
	.release	= sbpipe_release,
	.read		= sbpipe_read,
	.write		= sbpipe_write,
	.poll		= sbpipe_poll,
};

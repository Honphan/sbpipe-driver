// SPDX-License-Identifier: GPL-2.0
/*
 * sbpipe_dev.c - vòng đời một thiết bị sbpipe: ring buffer, lock, wait queue,
 * cdev và node /dev/sbpipeN.
 */
#include <linux/module.h>
#include <linux/err.h>

#include "sbpipe.h"

int sbpipe_dev_create(struct sbpipe_dev *dev, struct class *cls, dev_t devt,
		      int minor, size_t capacity)
{
	struct device *d;
	int ret;

	ret = ringbuf_init(&dev->rb, capacity);
	if (ret)
		return ret;
	dev->nreaders = 0;
	dev->nwriters = 0;
	mutex_init(&dev->lock);
	init_waitqueue_head(&dev->readq);
	init_waitqueue_head(&dev->writeq);

	cdev_init(&dev->cdev, &sbpipe_fops);
	dev->cdev.owner = THIS_MODULE;
	ret = cdev_add(&dev->cdev, devt, 1);
	if (ret)
		goto fail;
	dev->cdev_added = true;

	d = device_create(cls, NULL, devt, NULL, SBPIPE_NAME "%d", minor);
	if (IS_ERR(d)) {
		ret = PTR_ERR(d);
		goto fail;
	}
	dev->device = d;
	return 0;

fail:
	sbpipe_dev_destroy(dev, cls);
	return ret;
}

/* Gỡ những cái đã tạo, an toàn với thiết bị tạo dở hoặc chưa tạo. */
void sbpipe_dev_destroy(struct sbpipe_dev *dev, struct class *cls)
{
	if (dev->device)
		device_destroy(cls, dev->cdev.dev);
	if (dev->cdev_added)
		cdev_del(&dev->cdev);
	ringbuf_destroy(&dev->rb);
	dev->device = NULL;
	dev->cdev_added = false;
}

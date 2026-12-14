// SPDX-License-Identifier: GPL-2.0
/*
 * sbpipe_main.c - module sbpipe: character device hoạt động như một pipe.
 */
#include <linux/module.h>
#include <linux/init.h>
#include <linux/fs.h>
#include <linux/err.h>
#include <linux/version.h>

#include "sbpipe.h"

static unsigned int capacity = 4096;
module_param(capacity, uint, 0444);
MODULE_PARM_DESC(capacity,
		 "Dung luong ring buffer cua moi thiet bi (byte, 64..1048576, mac dinh 4096)");

static dev_t sbpipe_devt;
static struct class *sbpipe_class;
static struct sbpipe_dev sbpipe_devs[SBPIPE_NR_DEVS];

#if LINUX_VERSION_CODE >= KERNEL_VERSION(6, 2, 0)
static char *sbpipe_devnode(const struct device *dev, umode_t *mode)
#else
static char *sbpipe_devnode(struct device *dev, umode_t *mode)
#endif
{
	if (mode)
		*mode = 0666;	/* cho phép người dùng thường đọc/ghi */
	return NULL;
}

static void sbpipe_cleanup(void)
{
	int i;

	for (i = 0; i < SBPIPE_NR_DEVS; i++)
		sbpipe_dev_destroy(&sbpipe_devs[i], sbpipe_class);
	if (sbpipe_class)
		class_destroy(sbpipe_class);
	sbpipe_class = NULL;
	unregister_chrdev_region(sbpipe_devt, SBPIPE_NR_DEVS);
}

static int __init sbpipe_init(void)
{
	int i, ret;

	if (capacity < SBPIPE_MIN_CAPACITY || capacity > SBPIPE_MAX_CAPACITY) {
		pr_err("sbpipe: capacity=%u khong hop le (phai trong [%d, %u])\n",
		       capacity, SBPIPE_MIN_CAPACITY, SBPIPE_MAX_CAPACITY);
		return -EINVAL;
	}

	ret = alloc_chrdev_region(&sbpipe_devt, 0, SBPIPE_NR_DEVS, SBPIPE_NAME);
	if (ret)
		return ret;

#if LINUX_VERSION_CODE >= KERNEL_VERSION(6, 4, 0)
	sbpipe_class = class_create(SBPIPE_NAME);
#else
	sbpipe_class = class_create(THIS_MODULE, SBPIPE_NAME);
#endif
	if (IS_ERR(sbpipe_class)) {
		ret = PTR_ERR(sbpipe_class);
		sbpipe_class = NULL;
		goto fail;
	}
	sbpipe_class->devnode = sbpipe_devnode;

	for (i = 0; i < SBPIPE_NR_DEVS; i++) {
		ret = sbpipe_dev_create(&sbpipe_devs[i], sbpipe_class,
					MKDEV(MAJOR(sbpipe_devt), i), i, capacity);
		if (ret)
			goto fail;
	}

	pr_info("sbpipe: loaded, major=%d, %d devices, capacity=%u, bug_mode=%d\n",
		MAJOR(sbpipe_devt), SBPIPE_NR_DEVS, capacity, SBPIPE_BUG);
	return 0;

fail:
	sbpipe_cleanup();
	return ret;
}

static void __exit sbpipe_exit(void)
{
	sbpipe_cleanup();
	pr_info("sbpipe: unloaded\n");
}

module_init(sbpipe_init);
module_exit(sbpipe_exit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("Phan Xuân Hơn");
MODULE_DESCRIPTION("sbpipe - character device hoạt động như một pipe, dùng ring buffer");

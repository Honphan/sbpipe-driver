// SPDX-License-Identifier: GPL-2.0
#include <linux/errno.h>
#include <linux/slab.h>
#include <linux/mm.h>
#include <linux/uaccess.h>

#include "ringbuf.h"

int ringbuf_init(struct ringbuf *rb, size_t size)
{
	rb->data = kvzalloc(size, GFP_KERNEL);
	if (!rb->data)
		return -ENOMEM;
	rb->size = size;
	rb->head = 0;
	rb->count = 0;
	return 0;
}

void ringbuf_destroy(struct ringbuf *rb)
{
	kvfree(rb->data);
	rb->data = NULL;
	rb->size = 0;
	rb->head = 0;
	rb->count = 0;
}

ssize_t ringbuf_to_user(struct ringbuf *rb, char __user *dst, size_t len)
{
	size_t head = READ_ONCE(rb->head) % rb->size;
	size_t n = min(len, ringbuf_used(rb));
	size_t first = min(n, rb->size - head);	/*  head -> cuối mảng */

	/* Sao chép cả hai đoạn trước, cập nhật sau */
	if (copy_to_user(dst, rb->data + head, first) ||
	    copy_to_user(dst + first, rb->data, n - first))
		return -EFAULT;

	WRITE_ONCE(rb->head, (head + n) % rb->size);
	WRITE_ONCE(rb->count, rb->count - n);
	return n;
}

ssize_t ringbuf_from_user(struct ringbuf *rb, const char __user *src, size_t len)
{
	size_t head = READ_ONCE(rb->head) % rb->size;
	size_t used = ringbuf_used(rb);
	size_t n = min(len, rb->size - used);		/* nhiều nhất có thể */
	size_t tail = (head + used) % rb->size;		
	size_t first = min(n, rb->size - tail);		/* tail -> cuối mảng */

	/* Ghi vào vùng TRỐNG; count chỉ tăng khi sao chép thành công */
	if (copy_from_user(rb->data + tail, src, first) ||
	    copy_from_user(rb->data, src + first, n - first))
		return -EFAULT;

	WRITE_ONCE(rb->count, rb->count + n);
	return n;
}

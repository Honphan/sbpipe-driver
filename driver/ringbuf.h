/* SPDX-License-Identifier: GPL-2.0 */
/*
 * ringbuf.h - ring buffer byte dùng lại được, sao chép thẳng từ/đến user space.
 * Bất biến:
 *   I1: 0 <= count <= size
 *   I2: 0 <= head  <  size
 *   I3: vị trí ghi kế tiếp tail = (head + count) % size  
 *   I4: dữ liệu hợp lệ là count byte bắt đầu tại data[head], vòng qua cuối mảng
 *   I6: head/count chỉ thay đổi sau khi sao chép user <-> kernel thành công
 *       hoàn toàn -> lỗi -EFAULT không làm buffer thay đổi.
 */
#ifndef SBPIPE_RINGBUF_H
#define SBPIPE_RINGBUF_H

#include <linux/types.h>
#include <linux/compiler.h>
#include <linux/minmax.h>

struct ringbuf {
	char *data;		/* vùng nhớ size byte, cố định sau ringbuf_init() */
	size_t size;		/* dung lượng, hằng số sau ringbuf_init() */
	size_t head;		/* chỉ số byte cũ nhất */
	size_t count;		/* số byte đang lưu */
};

int ringbuf_init(struct ringbuf *rb, size_t size);
void ringbuf_destroy(struct ringbuf *rb);

/* Lấy tối đa len byte cũ nhất ra user space. Trả số byte hoặc -EFAULT. */
ssize_t ringbuf_to_user(struct ringbuf *rb, char __user *dst, size_t len);

/* Thêm tối đa len byte từ user space. Trả số byte hoặc -EFAULT. */
ssize_t ringbuf_from_user(struct ringbuf *rb, const char __user *src, size_t len);

/* Số byte đang lưu, kẹp trong [0, size] để mọi phép tính chỉ số luôn an toàn. */
static inline size_t ringbuf_used(const struct ringbuf *rb)
{
	return min(READ_ONCE(rb->count), rb->size);
}

static inline size_t ringbuf_space(const struct ringbuf *rb)
{
	return rb->size - ringbuf_used(rb);
}

static inline bool ringbuf_empty(const struct ringbuf *rb)
{
	return ringbuf_used(rb) == 0;
}

static inline bool ringbuf_full(const struct ringbuf *rb)
{
	return ringbuf_used(rb) == rb->size;
}

#endif

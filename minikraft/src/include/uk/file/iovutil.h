#ifndef __UK_FILE_IOVUTIL_H__
#define __UK_FILE_IOVUTIL_H__

#include "../essentials.h"
#include "../socket_driver.h"
#include <stddef.h>

/* Forward declaration - memcpy is provided by kernel/string.c */
void *memcpy(void *dest, const void *src, size_t n);

/* Scatter data from a buffer into iovec array */
static inline __sz uk_iov_scatter(struct iovec *iov, int iovcnt,
				  const void *buf, __sz len,
				  __sz *iovi, __sz *cur)
{
	__sz total = 0;
	__sz remaining = len;
	const __u8 *src = (const __u8 *)buf;

	if (!iovi || !cur)
		return 0;

	while (*iovi < (__sz)iovcnt && remaining > 0) {
		__sz iov_remaining = iov[*iovi].iov_len - *cur;
		__sz to_copy = MIN(remaining, iov_remaining);

		if (to_copy > 0) {
			memcpy((__u8 *)iov[*iovi].iov_base + *cur, src, to_copy);
			src += to_copy;
			total += to_copy;
			remaining -= to_copy;
			*cur += to_copy;

			if (*cur >= iov[*iovi].iov_len) {
				*cur = 0;
				(*iovi)++;
			}
		} else {
			break;
		}
	}

	return total;
}

/* Gather data from iovec array into a buffer */
static inline __sz uk_iov_gather(void *buf, __sz len,
				 const struct iovec *iov, int iovcnt,
				 __sz *iovi, __sz *cur)
{
	__sz total = 0;
	__sz remaining = len;
	__u8 *dst = (__u8 *)buf;

	if (!iovi || !cur)
		return 0;

	while (*iovi < (__sz)iovcnt && remaining > 0) {
		__sz iov_remaining = iov[*iovi].iov_len - *cur;
		__sz to_copy = MIN(remaining, iov_remaining);

		if (to_copy > 0) {
			memcpy(dst, (__u8 *)iov[*iovi].iov_base + *cur, to_copy);
			dst += to_copy;
			total += to_copy;
			remaining -= to_copy;
			*cur += to_copy;

			if (*cur >= iov[*iovi].iov_len) {
				*cur = 0;
				(*iovi)++;
			}
		} else {
			break;
		}
	}

	return total;
}

#endif /* __UK_FILE_IOVUTIL_H__ */


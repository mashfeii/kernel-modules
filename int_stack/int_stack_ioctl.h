/*
 * Shared between the kernel module and the userspace CLI: ioctl
 * command numbers for /dev/int_stack. Keep this header free of
 * kernel-only includes so userspace can include it directly.
 */

#ifndef INT_STACK_IOCTL_H
#define INT_STACK_IOCTL_H

#include <linux/ioctl.h>

#define INT_STACK_IOC_MAGIC 'S'

/*
 * Set the maximum stack capacity. Argument: pointer to unsigned int.
 * Returns 0 on success, -EINVAL if size == 0 or smaller than the
 * current count, -ENOMEM if reallocation fails.
 */
#define INT_STACK_SET_SIZE _IOW(INT_STACK_IOC_MAGIC, 1, unsigned int)

#endif /* INT_STACK_IOCTL_H */

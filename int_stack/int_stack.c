// SPDX-License-Identifier: GPL-2.0
/*
 * int_stack.ko — chardev exposing a stack<int> over /dev/int_stack.
 *
 * Operations:
 *   open/release  - no-op; the stack is a single shared global
 *   read          - pop one int (returns 0 if empty → userspace prints "NULL")
 *   write         - push one int (returns -ERANGE if full)
 *   ioctl         - SET_SIZE(unsigned int): change capacity
 *
 * Synchronisation: a single struct mutex covers every op
 *
 */

#include <linux/cdev.h>
#include <linux/device.h>
#include <linux/errno.h>
#include <linux/fs.h>
#include <linux/init.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/slab.h>
#include <linux/uaccess.h>
#include <linux/version.h>

#include "int_stack_ioctl.h"

#define DRV_NAME       "int_stack"
#define DEFAULT_CAP    16

struct int_stack {
	int *data;
	size_t size;
	size_t capacity;
	struct mutex lock;
};

static struct int_stack stk;

static dev_t            ist_devnum;
static struct cdev      ist_cdev;
static struct class    *ist_class;
static struct device   *ist_device;

static int ist_open(struct inode *inode, struct file *filp)
{
	return 0;
}

static int ist_release(struct inode *inode, struct file *filp)
{
	return 0;
}

static ssize_t ist_read(struct file *filp, char __user *buf, size_t len, loff_t *off)
{
	int v;

	if (len < sizeof(v))
		return -EINVAL;

	if (mutex_lock_interruptible(&stk.lock))
		return -EINTR;

	if (stk.size == 0) {
		mutex_unlock(&stk.lock);
		return 0;
	}
	v = stk.data[--stk.size];
	mutex_unlock(&stk.lock);

	if (copy_to_user(buf, &v, sizeof(v)))
		return -EFAULT;
	return sizeof(v);
}

static ssize_t ist_write(struct file *filp, const char __user *buf, size_t len, loff_t *off)
{
	int v;

	if (len != sizeof(v))
		return -EINVAL;
	if (copy_from_user(&v, buf, sizeof(v)))
		return -EFAULT;

	if (mutex_lock_interruptible(&stk.lock))
		return -EINTR;

	if (stk.size >= stk.capacity) {
		mutex_unlock(&stk.lock);
		return -ERANGE;
	}
	stk.data[stk.size++] = v;
	mutex_unlock(&stk.lock);
	return sizeof(v);
}

static long ist_set_size(unsigned int new_cap)
{
	int *new_data;

	if (new_cap == 0)
		return -EINVAL;

	if (mutex_lock_interruptible(&stk.lock))
		return -EINTR;

	if (new_cap < stk.size) {
		mutex_unlock(&stk.lock);
		return -EINVAL;
	}
	new_data = krealloc_array(stk.data, new_cap, sizeof(*stk.data), GFP_KERNEL);
	if (!new_data) {
		mutex_unlock(&stk.lock);
		return -ENOMEM;
	}
	stk.data = new_data;
	stk.capacity = new_cap;
	mutex_unlock(&stk.lock);
	return 0;
}

static long ist_ioctl(struct file *filp, unsigned int cmd, unsigned long arg)
{
	unsigned int v;

	switch (cmd) {
	case INT_STACK_SET_SIZE:
		if (copy_from_user(&v, (void __user *)arg, sizeof(v)))
			return -EFAULT;
		return ist_set_size(v);
	default:
		return -ENOTTY;
	}
}

static const struct file_operations ist_fops = {
	.owner          = THIS_MODULE,
	.open           = ist_open,
	.release        = ist_release,
	.read           = ist_read,
	.write          = ist_write,
	.unlocked_ioctl = ist_ioctl,
};

static char *ist_devnode(const struct device *dev, umode_t *mode)
{
	if (mode)
		*mode = 0666;
	return NULL;
}

static int __init int_stack_init(void)
{
	int err;

	err = alloc_chrdev_region(&ist_devnum, 0, 1, DRV_NAME);
	if (err)
		return err;

	cdev_init(&ist_cdev, &ist_fops);
	ist_cdev.owner = THIS_MODULE;
	err = cdev_add(&ist_cdev, ist_devnum, 1);
	if (err)
		goto err_unreg;

#if LINUX_VERSION_CODE >= KERNEL_VERSION(6, 4, 0)
	ist_class = class_create(DRV_NAME);
#else
	ist_class = class_create(THIS_MODULE, DRV_NAME);
#endif
	if (IS_ERR(ist_class)) {
		err = PTR_ERR(ist_class);
		goto err_del;
	}
	ist_class->devnode = ist_devnode;

	ist_device = device_create(ist_class, NULL, ist_devnum, NULL, DRV_NAME);
	if (IS_ERR(ist_device)) {
		err = PTR_ERR(ist_device);
		goto err_class;
	}

	mutex_init(&stk.lock);
	stk.capacity = DEFAULT_CAP;
	stk.size = 0;
	stk.data = kmalloc_array(stk.capacity, sizeof(*stk.data), GFP_KERNEL);
	if (!stk.data) {
		err = -ENOMEM;
		goto err_device;
	}

	pr_info(DRV_NAME ": loaded, /dev/%s ready, capacity=%zu, major=%u\n",
		DRV_NAME, stk.capacity, MAJOR(ist_devnum));
	return 0;

err_device:
	device_destroy(ist_class, ist_devnum);
err_class:
	class_destroy(ist_class);
err_del:
	cdev_del(&ist_cdev);
err_unreg:
	unregister_chrdev_region(ist_devnum, 1);
	return err;
}

static void __exit int_stack_exit(void)
{
	kfree(stk.data);
	mutex_destroy(&stk.lock);
	device_destroy(ist_class, ist_devnum);
	class_destroy(ist_class);
	cdev_del(&ist_cdev);
	unregister_chrdev_region(ist_devnum, 1);
	pr_info(DRV_NAME ": unloaded\n");
}

module_init(int_stack_init);
module_exit(int_stack_exit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("Timofei Mashenkov");
MODULE_DESCRIPTION("chardev: stack<int> with ioctl-tunable max size");
MODULE_VERSION("1.0");

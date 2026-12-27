// SPDX-License-Identifier: GPL-2.0-only
/*
 * Driver for the device "triman,demo" in the signed device tree (qemu-virt-demo.dts).
 * The device has nothing but an interrupt: GPIO line 3, which QEMU pulses for "system_powerdown".
 * Programs wait for it with read() or poll() on /dev/triman-demo.
 */
#include <linux/fs.h>
#include <linux/interrupt.h>
#include <linux/kref.h>
#include <linux/ktime.h>
#include <linux/miscdevice.h>
#include <linux/mod_devicetable.h>
#include <linux/module.h>
#include <linux/platform_device.h>
#include <linux/poll.h>
#include <linux/slab.h>
#include <linux/spinlock.h>
#include <linux/uaccess.h>
#include <linux/wait.h>

#include "triman-demo.h"

/* One for each device, never global. Lives until the driver and every program have let go of it. */
struct triman_demo {
	struct kref users;
	struct miscdevice misc;
	wait_queue_head_t wait;

	spinlock_t lock;	/* protects the rest; also taken by the hard handler */
	u64 number;		/* number of the last interrupt, never reset */
	u64 time_ns;
	u32 count;		/* the same for programs, can be reset */
	bool gone;		/* the device was removed */
};

/* One for each open file, so that every program sees every interrupt. */
struct triman_demo_reader {
	struct triman_demo *demo;
	u64 seen;		/* number of the last interrupt this file has reported */
};

static void triman_demo_free(struct kref *users)
{
	kfree(container_of(users, struct triman_demo, users));
}

static void triman_demo_put(void *data)
{
	struct triman_demo *demo = data;

	kref_put(&demo->users, triman_demo_free);
}

/*
 * Runs at once, on top of whatever the CPU was doing, with interrupts off on this CPU. It must not sleep.
 * It counts here and not in the thread: two quick interrupts may start the thread only once.
 */
static irqreturn_t triman_demo_hard_irq(int irq, void *data)
{
	struct triman_demo *demo = data;

	spin_lock(&demo->lock);
	demo->number++;
	demo->count++;
	demo->time_ns = ktime_get_ns();
	spin_unlock(&demo->lock);
	return IRQ_WAKE_THREAD;
}

/* Runs in a kernel thread of its own and may take its time. */
static irqreturn_t triman_demo_irq_thread(int irq, void *data)
{
	struct triman_demo *demo = data;

	wake_up_interruptible(&demo->wait);
	return IRQ_HANDLED;
}

/* Is there anything to tell this reader? */
static bool triman_demo_has_news(struct triman_demo_reader *reader)
{
	struct triman_demo *demo = reader->demo;
	unsigned long flags;
	bool news;

	spin_lock_irqsave(&demo->lock, flags);
	news = demo->gone || demo->number != reader->seen;
	spin_unlock_irqrestore(&demo->lock, flags);
	return news;
}

/* The misc device layer holds a lock here that triman_demo_remove() needs too, so the device cannot vanish. */
static int triman_demo_open(struct inode *inode, struct file *file)
{
	struct triman_demo *demo = container_of(file->private_data, struct triman_demo, misc);
	struct triman_demo_reader *reader;

	reader = kzalloc(sizeof(*reader), GFP_KERNEL);
	if (!reader)
		return -ENOMEM;
	kref_get(&demo->users);
	reader->demo = demo;
	spin_lock_irq(&demo->lock);
	reader->seen = demo->number;	/* only interrupts from now on */
	spin_unlock_irq(&demo->lock);
	file->private_data = reader;
	return stream_open(inode, file);
}

static int triman_demo_release(struct inode *inode, struct file *file)
{
	struct triman_demo_reader *reader = file->private_data;

	triman_demo_put(reader->demo);
	kfree(reader);
	return 0;
}

static ssize_t triman_demo_read(struct file *file, char __user *buffer, size_t size, loff_t *offset)
{
	struct triman_demo_reader *reader = file->private_data;
	struct triman_demo *demo = reader->demo;
	struct triman_demo_event event = {};
	int ret;

	if (size < sizeof(event))
		return -EINVAL;

	while (true) {
		spin_lock_irq(&demo->lock);
		if (demo->gone) {
			spin_unlock_irq(&demo->lock);
			return -ENODEV;
		}
		if (demo->number != reader->seen) {
			event.time_ns = demo->time_ns;
			event.count = demo->count;
			event.missed = demo->number - reader->seen - 1;
			reader->seen = demo->number;
			spin_unlock_irq(&demo->lock);
			break;
		}
		spin_unlock_irq(&demo->lock);

		if (file->f_flags & O_NONBLOCK)
			return -EAGAIN;
		/* Sleeps without using the CPU. A signal such as Ctrl-C ends it too. */
		ret = wait_event_interruptible(demo->wait, triman_demo_has_news(reader));
		if (ret)
			return ret;
	}

	/* Not under the lock: this may sleep. It also checks the address that the program gave us. */
	if (copy_to_user(buffer, &event, sizeof(event)))
		return -EFAULT;
	return sizeof(event);
}

static __poll_t triman_demo_poll(struct file *file, poll_table *wait)
{
	struct triman_demo_reader *reader = file->private_data;

	poll_wait(file, &reader->demo->wait, wait);
	if (READ_ONCE(reader->demo->gone))
		return EPOLLERR | EPOLLHUP;
	return triman_demo_has_news(reader) ? EPOLLIN | EPOLLRDNORM : 0;
}

static long triman_demo_ioctl(struct file *file, unsigned int command, unsigned long argument)
{
	struct triman_demo_reader *reader = file->private_data;
	struct triman_demo *demo = reader->demo;
	u32 count;

	if (READ_ONCE(demo->gone))
		return -ENODEV;

	switch (command) {
	case TRIMAN_DEMO_GET_COUNT:
		count = READ_ONCE(demo->count);
		return put_user(count, (u32 __user *)argument);
	case TRIMAN_DEMO_RESET:
		if (!(file->f_mode & FMODE_WRITE))
			return -EPERM;
		spin_lock_irq(&demo->lock);
		demo->count = 0;
		spin_unlock_irq(&demo->lock);
		return 0;
	default:
		return -ENOTTY;
	}
}

static const struct file_operations triman_demo_fops = {
	.owner = THIS_MODULE,	/* no rmmod while a program has the file open */
	.open = triman_demo_open,
	.release = triman_demo_release,
	.read = triman_demo_read,
	.poll = triman_demo_poll,
	.unlocked_ioctl = triman_demo_ioctl,
	.compat_ioctl = compat_ptr_ioctl,
};

/*
 * Called once for each device whose "compatible" is in the table below. When the driver leaves or probe
 * fails, the kernel undoes the devm_ steps in reverse order: first the interrupt, then our memory.
 */
static int triman_demo_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct triman_demo *demo;
	int irq, ret;

	/* Not devm_kzalloc: a program may still have the file open after the device is gone */
	demo = kzalloc(sizeof(*demo), GFP_KERNEL);
	if (!demo)
		return -ENOMEM;
	kref_init(&demo->users);
	spin_lock_init(&demo->lock);
	init_waitqueue_head(&demo->wait);
	ret = devm_add_action_or_reset(dev, triman_demo_put, demo);
	if (ret)
		return ret;

	irq = platform_get_irq(pdev, 0);	/* prints its own error */
	if (irq < 0)
		return irq;

	/* No trigger flags: "rising edge" comes from the device tree */
	ret = devm_request_threaded_irq(dev, irq, triman_demo_hard_irq, triman_demo_irq_thread, 0,
					dev_name(dev), demo);
	if (ret)
		return dev_err_probe(dev, ret, "cannot get interrupt %d\n", irq);

	/* Last, because programs can open it from now on */
	demo->misc.minor = MISC_DYNAMIC_MINOR;
	demo->misc.name = "triman-demo";
	demo->misc.fops = &triman_demo_fops;
	demo->misc.parent = dev;
	ret = misc_register(&demo->misc);
	if (ret)
		return dev_err_probe(dev, ret, "cannot create /dev/%s\n", demo->misc.name);

	platform_set_drvdata(pdev, demo);
	dev_info(dev, "ready, interrupt %d, /dev/%s\n", irq, demo->misc.name);
	return 0;
}

static void triman_demo_remove(struct platform_device *pdev)
{
	struct triman_demo *demo = platform_get_drvdata(pdev);

	misc_deregister(&demo->misc);	/* nobody can open it any more */
	spin_lock_irq(&demo->lock);
	demo->gone = true;
	spin_unlock_irq(&demo->lock);
	wake_up_interruptible(&demo->wait);	/* waiting programs get ENODEV */
	dev_info(&pdev->dev, "removed\n");
}

/* What this driver is responsible for. The build also writes it into modules.alias, so udev can load it. */
static const struct of_device_id triman_demo_of_match[] = {
	{ .compatible = "triman,demo" },
	{ }
};
MODULE_DEVICE_TABLE(of, triman_demo_of_match);

static struct platform_driver triman_demo_driver = {
	.probe = triman_demo_probe,
	.remove_new = triman_demo_remove,
	.driver = {
		.name = "triman-demo",
		.of_match_table = triman_demo_of_match,
	},
};
module_platform_driver(triman_demo_driver);

MODULE_DESCRIPTION("Demo driver with a real interrupt");
MODULE_AUTHOR("Triman Singh Kandola");
MODULE_LICENSE("GPL");

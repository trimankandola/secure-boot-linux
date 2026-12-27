/* SPDX-License-Identifier: GPL-2.0-only WITH Linux-syscall-note */
/* What a program needs to use /dev/triman-demo. Shared by the driver and the programs. */
#ifndef TRIMAN_DEMO_H
#define TRIMAN_DEMO_H

#include <linux/ioctl.h>
#include <linux/types.h>

/* read() waits for the next interrupt and returns one of these. The buffer must have room for it. */
struct triman_demo_event {
	__u64 time_ns;	/* when the last interrupt came, CLOCK_MONOTONIC */
	__u32 count;	/* interrupts since the driver was loaded or the count was reset */
	__u32 missed;	/* how many more came since the last read() than this one reports */
};

/* 0xE6 is not used in the kernel's list, Documentation/userspace-api/ioctl/ioctl-number.rst */
#define TRIMAN_DEMO_GET_COUNT	_IOR(0xE6, 0, __u32)
#define TRIMAN_DEMO_RESET	_IO(0xE6, 1)	/* needs a file opened for writing */

#endif

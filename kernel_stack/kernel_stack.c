/*
 * kernel_stack — userspace CLI for /dev/int_stack
 */

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include "int_stack_ioctl.h"

#define DEV "/dev/int_stack"

static int do_set_size(int fd, const char *arg)
{
	long n = strtol(arg, NULL, 10);

	if (n <= 0) {
		fprintf(stderr, "ERROR: size should be > 0\n");
		return 1;
	}
	unsigned int v = (unsigned int)n;
	if (ioctl(fd, INT_STACK_SET_SIZE, &v) < 0) {
		fprintf(stderr, "ERROR: ioctl: %s\n", strerror(errno));
		return -errno;
	}
	return 0;
}

static int do_push(int fd, const char *arg)
{
	int v = (int)strtol(arg, NULL, 10);
	ssize_t n = write(fd, &v, sizeof(v));

	if (n < 0) {
		if (errno == ERANGE) {
			fprintf(stderr, "ERROR: stack is full\n");
			return -ERANGE;
		}
		fprintf(stderr, "ERROR: write: %s\n", strerror(errno));
		return -errno;
	}
	return 0;
}

static int do_pop(int fd)
{
	int v;
	ssize_t n = read(fd, &v, sizeof(v));

	if (n == 0) {
		printf("NULL\n");
		return 0;
	}
	if (n < 0) {
		fprintf(stderr, "ERROR: read: %s\n", strerror(errno));
		return -errno;
	}
	printf("%d\n", v);
	return 0;
}

static int do_unwind(int fd)
{
	for (;;) {
		int v;
		ssize_t n = read(fd, &v, sizeof(v));

		if (n == 0)
			return 0;
		if (n < 0) {
			fprintf(stderr, "ERROR: read: %s\n", strerror(errno));
			return -errno;
		}
		printf("%d\n", v);
	}
}

static void usage(const char *prog)
{
	fprintf(stderr,
		"usage:\n"
		"  %s set-size N\n"
		"  %s push V\n"
		"  %s pop\n"
		"  %s unwind\n",
		prog, prog, prog, prog);
}

int main(int argc, char **argv)
{
	if (argc < 2) {
		usage(argv[0]);
		return 2;
	}

	int fd = open(DEV, O_RDWR);
	if (fd < 0) {
		fprintf(stderr, "ERROR: open " DEV ": %s\n", strerror(errno));
		return 1;
	}

	int rc;
	if (!strcmp(argv[1], "set-size") && argc == 3)
		rc = do_set_size(fd, argv[2]);
	else if (!strcmp(argv[1], "push") && argc == 3)
		rc = do_push(fd, argv[2]);
	else if (!strcmp(argv[1], "pop") && argc == 2)
		rc = do_pop(fd);
	else if (!strcmp(argv[1], "unwind") && argc == 2)
		rc = do_unwind(fd);
	else {
		usage(argv[0]);
		rc = 2;
	}

	close(fd);
	return rc;
}

# kernel_stack/Makefile

CROSS_COMPILE ?= arm-linux-gnueabihf-
CC            := $(CROSS_COMPILE)gcc
CFLAGS        ?= -O2 -Wall -Wextra
INCLUDES      ?= -I../int_stack

override LDFLAGS += -static

kernel_stack: kernel_stack.c ../int_stack/int_stack_ioctl.h
    $(CC) $(CFLAGS) $(INCLUDES) -o $@ $< $(LDFLAGS)

.PHONY: clean
clean:
    rm -f kernel_stack

# int_stack/Makefile

KDIR          ?= $(HOME)/lab3/linux
ARCH          ?= arm
CROSS_COMPILE ?= arm-linux-gnueabihf-

obj-m := int_stack.o

PWD := $(shell pwd)

all:
	$(MAKE) -C $(KDIR) M=$(PWD) ARCH=$(ARCH) CROSS_COMPILE=$(CROSS_COMPILE) modules

clean:
	$(MAKE) -C $(KDIR) M=$(PWD) ARCH=$(ARCH) CROSS_COMPILE=$(CROSS_COMPILE) clean

.PHONY: all clean

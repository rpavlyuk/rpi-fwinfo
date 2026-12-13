# SPDX-License-Identifier: GPL-2.0-only
# Copyright (C) 2026 Roman Pavlyuk

obj-m := rpi_fwinfo.o

KDIR ?= /lib/modules/$(shell uname -r)/build
PWD := $(shell pwd)

.PHONY: all clean

all:
	$(MAKE) -C $(KDIR) M=$(PWD) modules

clean:
	$(MAKE) -C $(KDIR) M=$(PWD) clean

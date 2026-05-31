MODULE_NAME = 7-register-bus-and-attr

# 编译内核模块
obj-m += $(MODULE_NAME).o

# 编译普通程序
TARGET = $(MODULE_NAME)_app
SRCS = $(MODULE_NAME).c

KDIR ?= /home/ubuntu/src/linux-imx-rel_imx_4.1.15_2.1.0_ga
ARCH ?= arm
CROSS_COMPILE ?= /opt/toolchains/gcc-linaro-4.9.4-2017.01-x86_64_arm-linux-gnueabihf/bin/arm-linux-gnueabihf-
PWD := $(shell pwd)

# 分别编译
modules:
	$(MAKE) -C $(KDIR) M=$(PWD) ARCH=$(ARCH) CROSS_COMPILE=$(CROSS_COMPILE) modules

app:
	$(CROSS_COMPILE)gcc $(SRCS) -o $(TARGET)

clean:
	$(MAKE) -C $(KDIR) M=$(PWD) ARCH=$(ARCH) CROSS_COMPILE=$(CROSS_COMPILE) clean
	rm -f $(TARGET)
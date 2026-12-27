obj-m := triman-demo.o

SRC := $(shell pwd)

all:
	$(MAKE) -C $(KERNEL_SRC) M=$(SRC) W=1

modules_install:
	$(MAKE) -C $(KERNEL_SRC) M=$(SRC) modules_install

# BitBake calls this before it builds a changed version
clean:
	$(MAKE) -C $(KERNEL_SRC) M=$(SRC) clean

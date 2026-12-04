# Host test of the Bluetooth/USB CAT bridge (btcat/btcat.c, #387): `make` builds it and runs it. btcat's own main()
# runs in a thread, its bind mount and Bluetooth calls wrapped (-Wl,--wrap). `make compare` runs the same test on
# btcat.c of v0.3.13.2 (BASE), where the cases of #387 fail. No PC build needed. See btcat_test.c for the cases.
TOP    := ../..
CFLAGS := -std=gnu11 -O1 -g -pthread -Wall -Wextra
WRAP   := -Wl,--wrap=mount,--wrap=umount2,--wrap=socket,--wrap=setsockopt,--wrap=bind,--wrap=listen,--wrap=accept4,--wrap=fopen
BASE   ?= 58c9c3ec1bcdccc6374c8a1be2981f5c32b28461

all: test

btcat_test: btcat_test.c $(TOP)/btcat/btcat.c
	$(CC) $(CFLAGS) -Dmain=btcat_main -c -o btcat.o $(TOP)/btcat/btcat.c
	$(CC) $(CFLAGS) -o $@ btcat_test.c btcat.o $(WRAP) -lutil

test: btcat_test
	./btcat_test

# The same cases on the bridge before #387: they are expected to fail there (a negative control)
compare: btcat_test.c
	git -C $(TOP) show $(BASE):btcat/btcat.c > btcat_base.c
	$(CC) $(CFLAGS) -Dmain=btcat_main -c -o btcat_base.o btcat_base.c
	$(CC) $(CFLAGS) -o btcat_test_base btcat_test.c btcat_base.o $(WRAP) -lutil
	-./btcat_test_base

clean:
	rm -f btcat_test btcat_test_base btcat_base.c *.o

.PHONY: all test compare clean

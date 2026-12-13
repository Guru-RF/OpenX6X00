# Host test of the CAT port's CI-V line (src/cat_link.h, #387): `make` builds it and runs it. The CAT thread's own
# loop on a pty, a program on the other end talking as Hamlib does to this radio while the knob turns. Header only:
# no LVGL, no PC build needed. See cat_link_test.cpp for the cases.
TOP      := ../..
SRC      := $(TOP)/src
CXXFLAGS := -std=gnu++17 -O1 -g -pthread -Wall -Wextra -I $(SRC)

all: test

cat_link_test: cat_link_test.cpp $(SRC)/cat_link.h $(SRC)/common/queue.h
	$(CXX) $(CXXFLAGS) -o $@ cat_link_test.cpp -lutil -pthread

test: cat_link_test
	./cat_link_test

clean:
	rm -f cat_link_test

.PHONY: all test clean

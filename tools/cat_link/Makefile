# Host tests on a pty. cat_link_test runs the CAT thread's loop while the knob turns (#387).
# cat_ptt_test runs cat.cpp and the scheduler with a stub radio, settings and display (#663).
# No LVGL or PC build needed.
TOP      := ../..
SRC      := $(TOP)/src
CXXFLAGS := -std=gnu++17 -O1 -g -pthread -I $(SRC)
PTT      := -Istub_include -DHOST_BUILD=1 -DBOARD_X6200=1 -DBOARD_DATA='"$(CURDIR)/build"'

all: test

cat_link_test: cat_link_test.cpp $(SRC)/cat_link.h $(SRC)/cat.h $(SRC)/common/queue.h
	$(CXX) $(CXXFLAGS) -Wall -Wextra -o $@ cat_link_test.cpp -lutil -pthread

# As in tools/rigctl, copy cat.cpp so the settings stub wins over the local quoted include.
build/cat_ptt_test: cat_ptt_test.cpp $(SRC)/cat.cpp $(SRC)/cat.h $(SRC)/cat_link.h $(SRC)/common/queue.h \
                    $(SRC)/scheduler.cpp $(SRC)/scheduler.h stub_include/cfg/settings_manager.h stub_include/lvgl/lvgl.h
	mkdir -p build && cp $(SRC)/cat.cpp build/
	$(CXX) $(PTT) $(CXXFLAGS) -c build/cat.cpp -o build/cat.o
	$(CXX) $(PTT) $(CXXFLAGS) -Wall -Wextra -o $@ cat_ptt_test.cpp build/cat.o $(SRC)/scheduler.cpp -lutil

test: cat_link_test build/cat_ptt_test
	./cat_link_test
	./build/cat_ptt_test

clean:
	rm -f cat_link_test build/cat_ptt_test build/cat.cpp build/cat.o

.PHONY: all test clean

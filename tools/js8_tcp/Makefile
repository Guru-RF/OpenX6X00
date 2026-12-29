# Standalone host check. Link just the parser from directed_msg.cpp, no modem or GUI.
SRC := ../../src
BUILD ?= ../../build-host
CXXFLAGS += -std=c++20 -Wall -Wextra -DHOST_BUILD=1 -I$(SRC) -I../../third-party/js8core/include
.PHONY: test
test:
	mkdir -p "$(BUILD)"
	$(CC) $(CFLAGS) -c $(SRC)/cJSON.c -o "$(BUILD)/js8_tcp_cJSON.o"
	$(CXX) $(CXXFLAGS) -UNDEBUG -ffunction-sections -Wl,--gc-sections js8_tcp_test.cpp \
		$(SRC)/js8/js8_tcp.cpp $(SRC)/js8/directed_msg.cpp "$(BUILD)/js8_tcp_cJSON.o" -o "$(BUILD)/js8_tcp_test"
	"$(BUILD)/js8_tcp_test"

# Run host/build.sh build first. Use the actual host libraries, no radio or audio device.
BUILD ?= ../../build-host
CXXFLAGS += -std=c++20 -Wall -Wextra -pthread -I../../third-party/js8core/include -I../../src/js8
.PHONY: test
test:
	cmake --build "$(BUILD)" --target JS8
	$(CXX) $(CXXFLAGS) -UNDEBUG js8_core_test.cpp "$(BUILD)/src/js8/libJS8.a" "$(BUILD)/third-party/js8core/libjs8core.a" -lfftw3f -o "$(BUILD)/js8_core_test"
	cd "$(BUILD)" && ./js8_core_test

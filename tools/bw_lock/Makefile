# Host tests of the DFL knobs with the real settings and an in-memory database.
# Use the LVGL submodule and ft8_lib headers from host/build.sh.
TOP := ../..
SRC := $(TOP)/src
DEPS ?= $(TOP)/build-host/deps
CPPFLAGS := -DHOST_BUILD=1 -DLV_CONF_INCLUDE_SIMPLE -DLV_LVGL_H_INCLUDE_SIMPLE -DBOARD_DATA='"$(CURDIR)/build"' \
            -I$(TOP) -I$(SRC) -I$(SRC)/cfg -I$(DEPS)/include -isystem $(TOP)/lvgl
CFG := $(wildcard $(SRC)/cfg/*.c $(SRC)/cfg/*.cpp)
OBJ := $(addsuffix .o,$(notdir $(CFG))) test.cpp.o stubs.cpp.o
X6100 := $(addprefix build/x6100/,$(OBJ))
X6200 := $(addprefix build/x6200/,$(OBJ))
vpath %.cpp $(SRC)/cfg ../wfm_filter
vpath %.c $(SRC)/cfg

.PHONY: test clean
test: build/x6100/test build/x6200/test
	./build/x6100/test $(TOP)/sql/params.sql
	./build/x6200/test $(TOP)/sql/params.sql

build/x6100/test: $(X6100)
build/x6200/test: $(X6200)
build/x6100/test build/x6200/test:
	$(CXX) -o $@ $^ -lsqlite3 -lpthread

$(X6200): CPPFLAGS += -DBOARD_X6200=1
$(X6100): build/x6100/%.o: %
$(X6200): build/x6200/%.o: %
$(X6100) $(X6200):
	@mkdir -p $(@D)
	$(if $(filter %.cpp,$<),$(CXX) -std=gnu++17,$(CC) -std=gnu11) $(CPPFLAGS) -MMD -c -o $@ $<

clean:
	rm -rf build

-include $(wildcard build/*/*.d)

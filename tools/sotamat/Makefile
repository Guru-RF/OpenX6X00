# Host only. Needs lvgl and host/build.sh's dependencies. No backend or audio device.
TOP := ../..
SRC := $(TOP)/src
DEPS ?= $(TOP)/build-host/deps
FLAGS := -std=gnu11 -O1 -g -pthread -DHOST_BUILD=1 -DBOARD_DATA='"build"' -DLV_CONF_INCLUDE_SIMPLE -DLV_DRAW_NEON=0 \
         -I$(TOP) -I$(SRC) -I$(DEPS)/include -ffunction-sections -fdata-sections
FILES := sotamat_test.c $(addprefix $(SRC)/,field/sotamat.c ft8/tx_worker.c ft8/worker.c ft8/gfsk.c ft8/utils.c tx_player.c)
HEADERS := $(SRC)/field/sotamat.h $(wildcard $(SRC)/ft8/*.h) $(SRC)/tx_player.h
LINK := -Wl,--gc-sections,--wrap=tx_player_stream,--wrap=ft8_encode,--wrap=clock_gettime,--wrap=usleep,--wrap=nanosleep \
        -L$(DEPS)/lib -Wl,-rpath,$(abspath $(DEPS)/lib) -lft8 -lm

test: build/x6100 build/x6200
	./build/x6100
	./build/x6200

build/x6200: FLAGS += -DBOARD_X6200=1
build/x6100 build/x6200: $(FILES) $(HEADERS) Makefile
	mkdir -p build
	$(CC) $(FLAGS) -o $@ $(FILES) $(LINK)

clean:
	rm -rf build

.PHONY: test clean

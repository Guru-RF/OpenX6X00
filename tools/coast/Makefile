# SPDX-License-Identifier: LGPL-2.1-or-later
SRC := ../../src
CFLAGS ?= -O2 -g

test: build/coast_test
	@set -e; dir=$$(mktemp -d build/data.XXXXXX); trap 'rm -rf "$$dir"' EXIT; \
	    (cd "$$dir" && ../coast_test)

build/coast_test: coast_test.c stub/lvgl/lvgl.h $(addprefix $(SRC)/,map_draw.c map_draw.h map_geo.c map_geo.h world_map.h board.h)
	mkdir -p build
	$(CC) -std=gnu11 -Wall -Wextra $(CFLAGS) -UNDEBUG -Istub -I$(SRC) -DBOARD_DATA='"."' \
	    coast_test.c $(SRC)/map_draw.c $(SRC)/map_geo.c -lm -o $@

clean:
	rm -rf build

.PHONY: test clean

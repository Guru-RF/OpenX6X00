# Host test of the SSTV encoder. Only libpng and libm are needed.
SSTV := ../../src/sstv
SOURCES := sstv_tx_test.c $(addprefix $(SSTV)/,sstv_tx.c sstv_mode.c sstv_png.c)
CFLAGS := -std=gnu11 -O2 -g -Wall -Wextra -I$(SSTV)

test: sstv_tx_test
	./sstv_tx_test

sstv_tx_test: $(SOURCES) $(wildcard $(SSTV)/*.h)
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $(SOURCES) -lpng -lm

clean:
	rm -f sstv_tx_test

.PHONY: test clean

# Host test of the WSPR transmit path. No radio, LVGL, FFTW or liquid-dsp.
SRC := ../../src
WSPRD := ../../third-party/wsprd
SOURCES := wspr_tx_test.c $(SRC)/wspr/wspr_tx.c $(SRC)/qth/qth.c \
           $(addprefix $(WSPRD)/,wsprsim_utils.c wsprd_utils.c nhash.c fano.c tab.c)
CFLAGS := -std=gnu11 -O1 -g -Wall -Wextra -Wno-implicit-fallthrough -Wno-format-truncation -I$(SRC) -I$(WSPRD)

test: wspr_tx_test
	./wspr_tx_test

wspr_tx_test: $(SOURCES) $(SRC)/wspr/wspr.h $(SRC)/qth/qth.h $(wildcard $(WSPRD)/*.h)
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $(SOURCES) -lm

clean:
	rm -f wspr_tx_test

.PHONY: test clean

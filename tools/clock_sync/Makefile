# Host test of the clock in the field: `make` builds and runs clock_test. The rule (src/clock_rule.c): what keeps the
# clock (ntpd's source, the kernel's flag), who may move it (GPS and NTP keep it, a time station moves it and holds
# FT8 off an hour, FT8 only with Auto Sync, Time Sync by hand), ntpd's mode 6 answers made up here, a learned value.
# The time station's minute marker (src/time_station.c) on audio made up here: RWM's carrier keyed with its second
# pulses, WWV's 1000 Hz tone with its ticks, CHU's 500 ms tone among its 300 ms seconds, WWVH's 1200 Hz unheard by a
# WWV listener, noise only, a clock off by a known amount found to the ms, blocks of audio coming late, a restart.
# WWV's time code (src/time_code.c), its signal and a clock made up here from NIST SP 250-67: the publication's own
# example read, a clock hours or years off set only by two minutes that agree, not by one, by a wrong one, with Listen
# off or stopped, under NTP or the GPS, after another hand; over the New Year, on a rough path. This PC's clock is
# neither read nor set. The X6200 FM tests use a fake I2C base and the same station rule.
TOP    := ../..
SRC    := $(TOP)/src
CFLAGS := -std=gnu11 -Wall -Wextra -O2 -g -pthread -I $(SRC)
OURS   := $(SRC)/clock_rule.c $(SRC)/time_station.c $(SRC)/time_code.c $(SRC)/rds_clock.c $(SRC)/hw/x6200/rds_report.c
HDRS   := $(SRC)/clock_sync.h $(SRC)/time_station.h $(SRC)/time_code.h $(SRC)/rds_clock.h $(SRC)/rds_report.h $(SRC)/radio_types.h

all: test

clock_test: clock_test.c $(OURS) $(HDRS)
	$(CC) $(CFLAGS) -o $@ clock_test.c $(OURS) -lm

test: clock_test
	./clock_test

clean:
	rm -f clock_test

.PHONY: all test clean

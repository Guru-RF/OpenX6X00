# The real server with a stub radio and GUI timer. RIGCTL may point to a local Hamlib build.
SRC := ../../src
RIGCTL ?= rigctl

test: build/rigctl_host
	python3 -I client_test.py "$(RIGCTL)"

# Wire tests alone on a PC without Hamlib.
protocol: build/rigctl_host
	python3 -I client_test.py

# Local quoted includes must pick up the stubs before src/.
build/rigctl_host: host.c $(SRC)/rigctl_server.c $(SRC)/rigctl_server.h $(wildcard stub_include/*.h)
	mkdir -p build
	cp $(SRC)/rigctl_server.c build/
	$(CC) -std=gnu11 -Wall -Wextra -Werror -g $(CFLAGS) -Istub_include -I$(SRC) -o $@ host.c

clean:
	$(RM) build/rigctl_host build/rigctl_server.c
	@if test -d build; then rmdir build; fi

.PHONY: test protocol clean

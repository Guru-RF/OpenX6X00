# The WRL worker and web tests use ephemeral credentials and a private loopback stand-in.
# Run in a loopback-only network namespace. The host GUI probe has its own sandbox.
BOTTLE ?= $(patsubst %/,%,$(dir $(firstword $(wildcard \
              ../../../AetherX6100Buildroot/build/build/python-bottle-*/bottle.py \
              ../../../AetherX6200Buildroot/build/build/python-bottle-*/bottle.py))))

.PHONY: test
test:
	python3 -I -B producer_test.py
	python3 -I -B wrl_worker_test.py
	BOTTLE=$(abspath $(BOTTLE)) python3 -I -B wrl_web_test.py

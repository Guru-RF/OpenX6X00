# The host/build.sh Ninja build supplies the GUI objects and factory database.
BUILD ?= ../../build-host

.PHONY: test cq log_power
test cq log_power:
	cmake --build "$(BUILD)" --target x6100_gui params_sqlite
	python3 run.py "$(BUILD)" $@

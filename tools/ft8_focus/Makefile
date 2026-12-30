# The host/build.sh Ninja build supplies the GUI objects and factory database.
BUILD ?= ../../build-host

.PHONY: test log_power
test log_power:
	cmake --build "$(BUILD)" --target x6100_gui params_sqlite
	python3 run.py "$(BUILD)" $@

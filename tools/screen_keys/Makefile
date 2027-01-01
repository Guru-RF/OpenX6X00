# Headless screen keys regression. Run host/build.sh build first (host/README.md).
BUILD ?= ../../build-host

.PHONY: test
test:
	cmake --build "$(BUILD)" --target x6100_gui params_sqlite
	python3 run.py "$(BUILD)"
	python3 run.py "$(BUILD)" --rds

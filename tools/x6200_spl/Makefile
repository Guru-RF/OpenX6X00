# Host test of the SPL in the X6200's card image (buildroot/x6200/spl, issue #47): `make` builds it again from U-Boot
# 2017.11's source, compares its SHA-256 and has it written into a card image made here. About half a minute, once
# U-Boot's source and the compiler (108 MB) are in $HOME/.cache/openx6x00/x6200-spl. See spl_test.py for the cases.
all: test

test:
	mkdir -p build
	python3 -I -B spl_test.py build

clean:
	rm -rf build

.PHONY: all test clean

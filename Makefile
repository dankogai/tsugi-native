# Builds the translator: tsugi makes a module of it, which runs under wasmtime
# once, to translate itself. From then on it is a native program.
#
#   make              build/translate, which bin/tsugi-native runs
#   make test         the collector's own test, and tsugi's golden tests as
#                     native programs
#
# TSUGI is the command of a checkout of tsugi.

TSUGI ?= ../tsugi/bin/tsugi

all: build/translate

build/translate.wasm: $(wildcard src/*.tsugi)
	mkdir -p build
	$(TSUGI) build src/main.tsugi $@

build/translate.c: build/translate.wasm
	wasmtime run -O gc-heap-initial-size=1073741824 --dir . $< $< $@

build/translate: build/translate.c $(wildcard runtime/*.h) bin/tsugi-native
	bin/tsugi-native --c build/translate.c $@

test: build/translate
	bin/tsugi-native --c tests/collector.c build/collector
	build/collector
	TSUGI=$(TSUGI) sh tests/golden.sh

clean:
	rm -rf build

.PHONY: all test clean

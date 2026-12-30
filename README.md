# tsugi-native

Native programs from [tsugi](https://github.com/dankogai/tsugi): it takes a
`.wasm` that tsugi made and makes a program that runs by itself, with no wasm
engine.

```sh
make                                 # once
../tsugi/bin/tsugi build hello.tsugi # writes hello.wasm
bin/tsugi-native hello.wasm          # writes hello
./hello
```

`make` wants a checkout of tsugi beside this one, or `TSUGI=` with the way to
its `bin/tsugi`, [wasmtime](https://wasmtime.dev), and a C compiler, GCC or
clang. After that only the C compiler is needed, and a program that was made
needs nothing. `CC` and `CFLAGS` choose another compiler and other options:
`CC=gcc CFLAGS=-O3 bin/tsugi-native hello.wasm`.

It runs on Linux, on x86-64 and arm64, and on macOS on an Apple chip, by GCC and
by clang. `make test` runs 561 of tsugi's golden tests and examples as native
programs, each twice, the second time with a collection after every 128 KiB, and
all of them print what they should. Those for JavaScript are not among them, nor
are `trap` and `world_url`, which want more than to be run and compared.
[A workflow](.github/workflows/linux.yml) does that on Linux for each push, and
has tsugi's compiler, made native, build itself. On macOS all of them were run
with clang, and some with GCC.

## What it is

- **For tsugi's modules only.** It is not a translator of any `.wasm`. It knows
  the instructions that tsugi's compilers use, and stops at any other, saying
  which. What is built with `--js` or `--lib` is for a JavaScript engine, and is
  refused too.
- **By way of C.** It writes C, and the C compiler of the machine makes the
  program. The C is only a step on the way.
- **Written in tsugi**, with a small runtime in C: a garbage collector, and the
  calls of WASI that tsugi's programs make. It translates itself, and is a
  native program.
- **An extra.** tsugi itself emits wasm and nothing else, and does not change.

A program made so has all the rights of the user who runs it. There is no
sandbox around it, as there is under a wasm engine.

## How fast it is

On 2026-12-30, on an Apple M1, the twelve tasks of tsugi's `benchmark/general`
took this long, where the same in C takes 1:

|                                        | Time |
| -------------------------------------- | ---- |
| tsugi-native with clang 21             | 1.30 |
| tsugi-native with GCC 15               | 1.21 |
| wasmtime 52, the module compiled ahead | 2.30 |

tsugi's own compiler, 4.5 MB of wasm, is 14 MB of C, and takes `clang -O1` some
30 seconds. It then builds itself, byte for byte, in 3.1 seconds with
`TSUGI_GC_STEP` as below, and in 5.7 without.

## The collector

It marks and sweeps, and moves nothing. The stack and the registers it reads as
they are: whatever could be the address of an object keeps that.

It collects after every 256 MB that a program makes, or as much as the program
kept the last time if that is more. `TSUGI_GC_STEP` in the environment is
another number of bytes to begin with. A program that keeps much is faster with
a larger one: the compiler with `TSUGI_GC_STEP=1610612736`, which is 1.5 GB.

## Where things are

| File                  | Has                                                   |
| --------------------- | ----------------------------------------------------- |
| `src/wasm.tsugi`      | reads a module into its parts                         |
| `src/ops.tsugi`       | the instructions on numbers, vectors and the memory   |
| `src/translate.tsugi` | writes the C                                          |
| `runtime/number.h`    | those instructions in C, by their own names           |
| `runtime/vector.h`    | and those on vectors                                  |
| `runtime/object.h`    | objects, the collector and exceptions                 |
| `runtime/wasi.h`      | files, the clock and the rest, by the calls of POSIX  |
| `runtime/start.h`     | how a program starts, and what stops one              |
| `bin/tsugi-native`    | the command: translates, and calls the C compiler     |
| `tests/golden.sh`     | tsugi's golden tests, as native programs: `make test` |

## What is left

- A Mac with an Intel chip, which nobody has tried.
- Collecting by a better measure than a fixed step, giving back to the system
  what small objects took, and objects that the C compiler refers to only by an
  address past their end.
- The C in several files, compiled side by side.

The plan is under "Native programs" in tsugi's
[TODO.md](https://github.com/dankogai/tsugi/blob/main/TODO.md).

## License

[MIT](LICENSE)

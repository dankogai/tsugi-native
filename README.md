# tsugi-native

Native programs from [tsugi](https://github.com/dankogai/tsugi): it takes a
`.wasm` that tsugi made and makes a program that runs by itself, with no wasm
engine.

```mermaid
%%{init: {"flowchart": {"nodeSpacing": 25}}}%%
graph TD
  classDef file   fill:#0066cc,stroke:none,color:#fff
  classDef engine fill:#6b6b6b,stroke:none,color:#fff
  classDef native fill:#b85c00,stroke:none,color:#fff

  source(hello.tsugi):::file
  module(hello.wasm):::file
  binary("native binary (NEW!)"):::native
  js("browsers<br>(Chrome, Safari,<br>Firefox ...),<br>deno, node, bun"):::engine
  wasmtime(wasmtime):::engine

  source -- "tsugi build" --> module
  module -- "tsugi-native" --> binary
  module -- "tsugi-js" --> js
  module -- "wasmtime run" --> wasmtime
```

```sh
tsugi build hello.tsugi     # writes hello.wasm
tsugi-native hello.wasm     # writes hello
./hello
```

Since 0.7.16 tsugi does both at once, by the `tsugi-native` in your `PATH`:

```sh
tsugi build --native hello.tsugi   # writes hello
tsugi run --native hello.tsugi     # runs it, and keeps nothing
```

## Installing it

Each [release](https://github.com/dankogai/tsugi-native/releases) has it built:

| For                                    | Package                                  |
| -------------------------------------- | ---------------------------------------- |
| Linux with glibc 2.28 or newer, x86-64 | `tsugi-native-linux-glibc-x86_64.tar.gz` |
| the same, arm64                        | `tsugi-native-linux-glibc-arm64.tar.gz`  |
| macOS 11 or newer, on an Apple chip    | `tsugi-native-macos-arm64.tar.gz`        |

Unpack it where it is to stay, and link to the command from a directory of your
`PATH`:

```sh
release=https://github.com/dankogai/tsugi-native/releases/download/v0.1.0
mkdir -p ~/.local/bin
curl -fsSL $release/tsugi-native-macos-arm64.tar.gz | tar xz -C ~/.local
ln -s ~/.local/tsugi-native/bin/tsugi-native ~/.local/bin/tsugi-native
```

It wants a C compiler, GCC or clang, and nothing else: on macOS that is
`xcode-select --install`, and on Debian and Ubuntu `apt install gcc libc6-dev`.
A program that was made needs nothing. `CC` and `CFLAGS` choose another compiler
and other options: `CC=gcc CFLAGS=-O3 tsugi-native hello.wasm`. The packages are
not signed by Apple, so macOS stops what a browser downloaded; `curl`, as above,
is fine.

tsugi-native 0.1.0 is tested with tsugi 0.8.0. If a newer tsugi uses what it
does not know, it stops and says what.

To build it, run `make`. That wants a checkout of tsugi beside this one, or
`TSUGI=` with the way to its `bin/tsugi`, and [wasmtime](https://wasmtime.dev)
as well.

## Where it runs

It runs on Linux, on x86-64 and arm64, and on macOS on an Apple chip, by GCC and
by clang. `make test` runs tsugi's golden tests and examples as native programs,
688 of them in tsugi 0.8.0, and all of them print what they should. Each runs
twice, the second time with a collection after every 128 KiB, or as much as was
kept if that is more, and with all that is taken back wiped. Those for
JavaScript are not among them, nor are `trap` and `world_url`, which want more
than to be run and compared. [A workflow](.github/workflows/linux.yml) does that
on Linux for each push, with tsugi 0.8.0, and has tsugi's compiler, made native,
build itself. [Another](.github/workflows/daily.yml) does the same each day with
tsugi's main as it is then.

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
| tsugi-native with clang 21             | 1.25 |
| tsugi-native with GCC 15               | 1.17 |
| wasmtime 52, the module compiled ahead | 2.30 |

tsugi's own compiler, 4.5 MB of wasm, is 14 MB of C, and takes `clang -O2` some
40 seconds. It then builds itself, byte for byte, in 3.1 seconds, where it takes
4.5 under wasmtime.

## The collector

It marks and sweeps, and moves nothing. The stack and the registers it reads as
they are: whatever could be the address of an object, or of a place in one, or
of where an array ends, keeps that.

It collects when a program has made six times as much as it kept the last time,
but no less than 32 MB, and no more than 1 GB unless it kept more than that. So
a program that keeps little takes some 40 MB, and one that keeps much takes a
few times what it keeps: the compiler takes 1.6 GB. With `TSUGI_GC_STEP` in the
environment it collects each time that so many bytes were made, or as many as it
kept if that is more: `TSUGI_GC_STEP=16777216` takes less memory, and more time.
To look for a mistake of the collector's, `TSUGI_GC_CHECK=50` has it collect at
every 50th object made as well, and wipe all that it takes back.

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
| `tests/collector.c`   | what the collector must keep, which that runs too     |

## What is left

- A Mac with an Intel chip, which nobody has tried.
- Giving back to the system what small objects took.
- The C in several files, compiled side by side.

The plan is under "Native programs" in tsugi's
[TODO.md](https://github.com/dankogai/tsugi/blob/main/TODO.md).

## License

[MIT](LICENSE)

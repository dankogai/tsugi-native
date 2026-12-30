# tsugi-native

Native programs from [tsugi](https://github.com/dankogai/tsugi): it is to take
a `.wasm` that tsugi made and make a program that runs by itself, with no wasm
engine.

**Nothing works yet.** This is the place where it will be written.

## What it is to be

- **For tsugi's modules only.** It is not a translator of any `.wasm`. It knows
  the instructions that tsugi's compilers use, and stops at any other, saying
  which.
- **By way of C.** It writes C, and the C compiler of the machine, GCC or clang,
  makes the program. The C is only a step on the way.
- **Written in tsugi**, with a small runtime in C: a garbage collector, and the
  calls of WASI that tsugi's programs make.
- **An extra.** tsugi itself emits wasm and nothing else, and does not change.

A program made so has all the rights of the user who runs it. There is no
sandbox around it, as there is under a wasm engine.

The plan, and what a prototype measured, are under "Native programs" in tsugi's
[TODO.md](https://github.com/dankogai/tsugi/blob/main/TODO.md).

## License

[MIT](LICENSE)

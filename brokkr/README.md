# brokkr

The LLVM back end of Ymir: the YIL the `ymirc` frontend produces, lowered to an LLVM module through
the LLVM C API, and emitted by an LLVM target machine. It is the counterpart of
[gymir](https://github.com/GNU-Ymir/gymir), which hands the same YIL to GCC.

```sh
gyllir build      # ./brokkr
gyllir test
```

`ymirc` is the [bootstrap](https://github.com/GNU-Ymir/bootstrap) release that `gyllir.toml`
names, pinned to a commit by `gyllir.lock` (`gyllir update ymirc` moves it). `brokkr` is built by
the `gyc` that `[compiler]` pins, with the toolchain `YMIR_VERSION` records. It links
`libLLVM-21` (`apt install llvm-21-dev`).

```sh
brokkr main.yr                  # a.out, linked with midgard as gyc does
brokkr main.yr -c               # main.o
brokkr main.yr --emit-llvm      # main.ll, the textual IR
brokkr main.yr -S -O2 -o main.s
```

```sh
brokkr main.yr -fmodule main.yr -fmodule util.yr -fyil yil -fdump-deps deps
```

writes `yil/<module>.yil` for each `-fmodule` (the whole package when there is none), and their
`.deps` / `.syms` files into `deps/`, without generating code: it is the way `gyllir` compiles the
modules of a package apart, a `brokkr` being usable as its `compiler`. `-fPIC` and `-fv` are accepted as gyc does.

```sh
brokkr a.yil b.yil -c -o x.o          # YIL files generated in one module
brokkr a.yil b.yil -fyil clean        # the same files in clean/, one definition per symbol
```

`.yil` files are imported together, keeping one definition per symbol (strong over weak, the newest between two
of a kind). With `-fyil`, they are instead written again into its directory holding only the definitions kept, so that
blocks of them can be compiled apart and merged with `ld -r`: the clean phase of `gyllir`.

Options: `-c`, `-fsyntax-only` (validate without generating code), `-o <file>`, `-l <lib>`, `-L <dir>`, `--nomidgardlib`, `-O <0-3>`, `-g`, `-I <dir>`, `--iprefix <dir>` (the prefix of
`include/ymir/<std>`, `/usr` by default), `--fversion <v>`, `--nostdinc`, `--target <triple>` (the
host's by default), `-v`; `brokkr --help` lists them.

The command line is gyc's: `-fversion=<ident>[=<value>]`, `-O3`, `-Idir`, `-iprefix <dir>`, `-imultilib <dir>` (ignored), and the link line: `-lm`, `-Ldir`, `-Wl,...` (soname, `-Bsymbolic`, rpath, `--whole-archive`), `-shared`, `-rdynamic`, `-static`, `-pie`, `-nomidgardlib`,
`-funittest`, `-fno-coverage`, and the `.o`, `.a` and `.so` inputs, handed to `cc` in the order they are written. `--version` prints the `Ymir version` and `Midgard version` lines gyllir reads.

`-funittest` compiles the `__test` frames and the test main of the frontend, with the code coverage instrumentation it adds
unless `-fno-coverage` is given, which `libgymidgard-tests` reads: `gyllir test` runs the tests of midgard with a `brokkr` compiler,
with and without `-cov`, and reports the coverage gyc does. Executables are linked `-no-pie` as gyc's are, which the coverage
symbols lookup of midgard relies on, and C sources (`gyllir` compiles the ones of a package with its compiler) are handed to `cc`.

## Layout

| module | role |
|---|---|
| `main.yr` | the driver: options, frontend, generator, emission |
| `brokkr::frontend` | sets the ymirc state for the target, and parses a file into YIL |
| `brokkr::generator` | lowers the YIL nodes into an LLVM module, and the types |
| `brokkr::frame` | lowers the body of a frame into an LLVM function |
| `brokkr::region` | a try part being lowered: its landing pad and its finally part |
| `brokkr::constant` | lowers a YIL value into an LLVM constant, the initializer of a global |
| `brokkr::abi` | how tuples and arrays are passed to functions, and returned |
| `brokkr::linker` | links the object file into an executable |
| `brokkr::target` | the LLVM target machine and its data layout |
| `brokkr::llvm` | the declarations of the LLVM C API |

## State

The generator lowers the YIL types (ints, floats, pointers, arrays, tuples and unions), and the body
of every frame: variables, affectations, operators, casts, calls, labels and jumps, fields, array
accesses and literals, and the constants and global variables (weak, thread local, aligned as their type is). Tuples and arrays cross calls as the x86-64 System V ABI passes them
(`brokkr::abi`), so the code of brokkr and the one of gyc call each other.

`try` / `catch` / `finally` are lowered to `invoke` and `landingpad` naming `__gyc_personality_v0`, so
the exceptions cross the frames of brokkr and of gyc alike.

Package constructors are registered in `llvm.global_ctors` with the priority gyc gives them (65535), in the order of
their frames, and the `clz` / `ctz` builtins (and their `l`, `ll` and `__builtin_` forms) are the `llvm.ctlz` and
`llvm.cttz` intrinsics. The module goes through the `default<O0..O3>` pipeline of the LLVM pass manager (`-O`, which also sets the
code generation level of the target machine) before it is emitted, `--emit-llvm` included.

What brokkr does not lower it lists as not supported, exits with 1, writing the `--emit-llvm` IR of
what it lowered first. Only the x86 back end of LLVM is initialized. brokkr links the object file with `cc`, `libgymidgard-<release|debug>_<version>`,
`pthread`, `m` and `dwarf` (`libgymidgard-tests` before midgard with `-funittest`, none of them with `-nomidgardlib`).

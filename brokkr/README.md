# brokkr

The LLVM back end of Ymir: the YIL the `ymirc` frontend produces, lowered to an LLVM module through
the LLVM C API, and emitted by an LLVM target machine. It is the counterpart of
[gymir](https://github.com/GNU-Ymir/gymir), which hands the same YIL to GCC.

```sh
gyllir build brokkr      # brokkr/bin/brokkr, from the root of the repository
gyllir test brokkr
```

`brokkr` is a target of the root `gyllir.toml`, linking its `ymirc` path target, the package
`../ymirc/`. It is built by the compiler of that manifest, with the gyllir its `[gyllir]` table names. It links
`libLLVM-21` (`apt install llvm-21-dev`), and `native/native.cc`, what the C API of LLVM does not expose, which
`tools/build-native.sh` compiles before the build.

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
modules of a package apart, a `brokkr` being usable as its `compiler`. `-fPIC` and `-fv` are accepted as gyc does, `-c` and `-o`
refused, `-fyil` and `-fylib` writing no object file.

```sh
brokkr a.yil b.yil -c -o x.o          # YIL files generated in one module
brokkr a.yil b.yil -fyil clean        # the same files in clean/, one definition per symbol
```

`.yil` files are imported together, keeping one definition per symbol (strong over weak, the newest between two
of a kind). With `-fyil`, they are instead written again into its directory holding only the definitions kept, so that
blocks of them can be compiled apart and merged with `ld -r`: the clean phase of `gyllir`.

```sh
brokkr __lib__.yr a.yil -fylib libx.ylib  # a library of YIL
brokkr main.yr libx.ylib -I x -o main     # linked at the level of the YIL
```

`-fylib` writes a library of YIL instead of generating code: a zip archive of stored entries, one per module named
after its `.yil` file, the `.yr` files given compiled to YIL first and cleaned with the `.yil` files as `-fyil` cleans
them, and a `MANIFEST` naming the target, its architecture and the version of the encoding of the YIL. It holds no C
source, whose objects go into a `.a` built apart. A `.ylib` given among the files is imported with the other YIL of
the compilation, the `.yr` files compiled to YIL then imported with it, so that a symbol is defined once across
packages, the date of an entry choosing between two definitions as the one of a file does; one compiled for another
target, architecture or version of the YIL is refused.

```sh
brokkr main.yr -O1 -fdump-ymir
```

writes, as gyc does, the text of what the frontend makes of `main.yr` next to it: the declarations before and after
validation (`main.yr.ydump-decls.1`, `.2`), the semantic generators (`.ydump-sem`), the expanded YIL (`.ydump-yil`),
the YIL after each optimization pass (`.ydump-yil.<n>.<pass>`) and once optimized (`.ydump-yil-opt`).

Options: `-c`, `-fsyntax-only` (validate without generating code), `-o <file>`, `-l <lib>`, `-L <dir>`, `--nomidgardlib`, `-O <0-3>` (or `g`, `s`, `z` and `fast`, as gcc reads them, the last `-O` winning), `-g`, `-I <dir>`, `--iprefix <dir>` (the prefix of
`include/ymir/<std>`, `/usr` by default), `--fversion <v>`, `--nostdinc`, `--target <triple>` (the
host's by default), `-freport-obligations` (report the obligations of the contracts and the bounds checks the compiler cannot
prove, checked at run time, with their goal and what is known where they stand, and the holes `invariant none`
and `ensures none` with the goals depending on them, which a normal compilation keeps silent), `-Werror` (fail the compilation on a warning, which is only
printed otherwise, except the ones of `-freport-obligations`), `-v`; `brokkr --help` lists them.

`-fdiagnostics-format=json` prints the errors and the warnings on the error output as JSON instead of text, one object per
line, all of them where the text stops at the first ones without `-v`: an LSP `Diagnostic` (`range`, `severity`, `code`,
`message`, `relatedInformation`), with the file in `uri`, absent from an error that names no place. The lines and the
characters start at 0, the characters are counted in bytes. A malformed command line, and what the C compiler, the linker,
`-v` and `-fproofs` print, are still text.

`-fcodegen-jobs <n>` generates the code of an ELF object with `n` threads (one by default, and for any other output). The module is
cleaned up (`sroa`, `early-cse`, `simplifycfg`), then cut into parts of about the same number of instructions, four per thread
and none under 5000, each optimized and emitted in an LLVM context of its own. A symbol is defined in one part; the others
import the body of a function of at most 200 instructions, to inline it. `ld -r` merges the parts, and `objcopy
--localize-hidden` makes the symbols they share local again, the section groups being dissolved (`--force-group-allocation`)
for the linker not to drop one holding a local symbol, as the reference of LLVM to the personality routine.

`-fwhole-program` drops what an executable does not use before the optimizations: its Ymir symbols become internal, the weak
ones, which midgard may define as well, are kept only when used. It is refused with `-shared` and `-rdynamic`, and is not to be
given for an object whose Ymir symbols another one, or a library loaded at run time, names.

The command line is gyc's: `-fversion=<ident>[=<value>]`, `-O3`, `-Idir`, `-iprefix <dir>`, `-imultilib <dir>` (ignored), and the link line: `-lm`, `-Ldir`, `-Wl,...` (soname, `-Bsymbolic`, rpath, `--whole-archive`), `-shared`, `-rdynamic`, `-static`, `-pie`, `-nomidgardlib`,
`-funittest`, `-fno-coverage`, and the `.o`, `.a` and `.so` inputs, handed to `cc` in the order they are written. The argument
after an option taking a value is that value, whatever it looks like (`-fyil out.o`). A command line that is malformed, or asks for
what brokkr cannot do, is refused with the status 2. `--version` prints `brokkr <version> (<commit> <date>)`, the versions `BROKKR_COMMIT` and `BROKKR_COMMIT_DATE` of the brokkr target, which `tools/set-version.sh` writes into `gyllir.toml.override` (`-dirty` when a tracked file differs from the commit, no parenthesis when they are empty); midgard is released with brokkr, under its version, which gyllir reads from that line.

`-funittest` compiles the `__test` frames and the test main of the frontend, with the code coverage instrumentation it adds
unless `-fno-coverage` is given, which `libgymidgard-tests` reads: `gyllir test` runs the tests of midgard with a `brokkr` compiler,
with and without `-cov`, and reports the coverage gyc does. Executables are linked `-no-pie` as gyc's are, which the coverage
symbols lookup of midgard relies on. A command line of C sources (`gyllir` compiles the ones of a package with its compiler) is handed whole
to `cc`; the C sources along Ymir ones are compiled by `cc` with `-O`, `-g`, `-I` and `-fPIC` (`brokkr x.yr lib.c -o x`), into objects linked
where they are written, or with `-c` and `-S` into the basename of each source, `-o` being refused then as gcc does.

## Layout

Each package exports through its root module only what the others use, one class or record per module.

| module | role |
|---|---|
| `main.yr` | creates the `BrokkrManager` of the command line, and runs it |
| `brokkr::driver` | the `BrokkrOptions` read and checked from the command line of gyc, the `BrokkrManager` dispatching on the `BrokkrAction` they ask for to the `ModuleCompiler`, the `LibraryWriter` of `-fylib`, the `Linker` of the object files with midgard, or the `CRunner` handing a command line of C sources to `cc`, and the `CCompiler` of the C sources along Ymir ones |
| `brokkr::frontend` | sets the ymirc state for the target, and parses a file into YIL |
| `brokkr::codegen` | the `Generator` lowering the YIL nodes and types into an LLVM module, the `Target` machine and its data layout, and the `Abi` passing tuples and arrays to functions |
| `brokkr::codegen::frame` | lowers the body of a frame into an LLVM function |
| `brokkr::codegen::region` | a try part being lowered: its landing pad (its catch switch or cleanup pad on WebAssembly) and its finally part |
| `brokkr::codegen::shadow_stack` | links a WebAssembly function to the shadow stack of `llvm_gc_root_chain`, its slots holding a pointer moved into its entry |
| `brokkr::codegen::constant` | lowers a YIL value into an LLVM constant, the initializer of a global |
| `brokkr::codegen::debug` | the debug info of the module: its compile unit, the subprograms, locations, variables and types |
| `brokkr::error` | `BackendError`, a failure of LLVM or of the link |
| `brokkr::llvm` | the declarations of the LLVM C API |
| `brokkr::native` | the declarations of `native/native.cc`, what LLVM exposes in C++ only |

## State

The generator lowers the YIL types (ints, floats, pointers, arrays, tuples and unions), and the body
of every frame: variables, affectations, operators, casts, calls, labels and jumps, fields, array
accesses and literals, and the constants and global variables (weak, thread local, aligned as their type is). Tuples and arrays cross calls as the calling convention
of the target passes them (`brokkr::codegen::abi`): the x86-64 System V ABI (`sysv`), so the code of brokkr and the one of gyc
call each other, and on aarch64 the AAPCS64 as clang follows it (`aapcs64`), up to four floats of one size in the
floating point registers, any other tuple of at most 16 bytes in general registers, a larger one by a pointer to a copy
of the caller, and on Darwin the ints of less than 4 bytes extended by the caller. On WebAssembly they cross as clang passes them
for C (`wasm`): a tuple holding a single scalar as that scalar, any other by a pointer to a copy (`byval`) or to the
result (`sret`), the ints of less than 4 bytes extended.

`try` / `catch` / `finally` are lowered to `invoke` and `landingpad` naming `__gyc_personality_v0`, so
the exceptions cross the frames of brokkr and of gyc alike. On WebAssembly they are lowered to funclets naming
`__gxx_wasm_personality_v0`, the one name LLVM recognizes as the wasm personality: a try part unwinds to a `catchswitch`
whose `catchpad` catches every exception, reads it with `llvm.wasm.get.exception` and leaves by a `catchret` to the catch
part, and a finally part runs on the way of an exception in a `cleanuppad`, left by a `cleanupret`, its calls carrying
the `funclet` bundle of the pad.

`-g` builds the DWARF 5 of the module with a DIBuilder (`brokkr::codegen::debug`) from the locations of the YIL, read
from the source or from the location table of the `.yil` files: a compile unit named after the first input, a subprogram per
frame named as its symbol is, a line per instruction and call, and the parameters and variables with their types, a tuple
being the struct `tuple_<uid>` of its fields, as gyc emits them. The `.debug_aranges` section, where the stack traces of
midgard look for the compile unit of an address, is emitted, and the producer is named `clang LLVM (brokkr)`, as rustc
names it, gdb skipping the prologue of an LLVM function by its line table only.

Package constructors are registered in `llvm.global_ctors` with the priority gyc gives them (65535), in the order of
their frames, and the `clz` / `ctz` builtins (and their `l`, `ll` and `__builtin_` forms) are the `llvm.ctlz` and
`llvm.cttz` intrinsics. The module goes through the `default<O0..O3>` pipeline of the LLVM pass manager (`-O`, which also sets the
code generation level of the target machine) before it is emitted, `--emit-llvm` included.

What brokkr does not lower it lists as not supported, exits with 1, writing the `--emit-llvm` IR of
what it lowered first. The x86, aarch64 and WebAssembly back ends of LLVM are initialized, `--target aarch64-apple-darwin -c` writing a
Mach-O object. brokkr links the object file with `cc`, and LLD when `ld.lld` is in the `PATH` and no `-fuse-ld=` names another linker,
`libgymidgard-<release|debug>_<version>`,
`pthread`, `m` and `dwarf` (`libgymidgard-tests` before midgard with `-funittest`, none of them with `-nomidgardlib`).

`--target wasm32-wasip1` (the versions `WebAssembly` and `WASI`, and `NO_THREADS` without the `-threads` of
`wasm32-wasip1-threads`, under which a `spawn` does not compile, pointers of 32 bits) compiles the C sources and links with the
clang of the [wasi-sdk](https://github.com/WebAssembly/wasi-sdk) of `WASI_SDK_PATH` (`/opt/wasi-sdk` when unset), passing it
the triple and `-fwasm-exceptions`, a stack of 8MiB (wasm-ld gives it 64KiB), the midgard of `<iprefix>/lib/<triple>` before any
other directory, and no library of the system after midgard but `libunwind` and the `printf` of a `long double`
(`c-printscan-long-double`), its libc holding the others; a command line of C sources naming a wasm
`--target` goes to that clang as well, never position independent, the directories of the libraries dropped when it only compiles. The object file, or the assembly, of the module needs no wasi-sdk: its target machine,
made by `native/native.cc`, lowers the exceptions in their exnref form, which one of the C API of LLVM, having no exception model, lowers away. The `main` of the program is `__main_argc_argv`, as the C runtime of WASI calls it, and hands
the runtime a frame of the type it calls the main of the program with, a WebAssembly indirect call trapping on a callee of another
type, which catches what the main lets through and hands it to `_yrt_exc_uncaught`: the unwinder of WebAssembly throws an
exception out of the program when no frame catches it. A function only known by its address (a vtable entry) is declared as
a function, wasm-ld refusing a function referenced as data. The output runs under a WASI runtime with the exceptions of
WebAssembly, `wasmtime -W exceptions=y main.wasm`.

The stack of WebAssembly is out of reach of a scan, so a wasm function making a call links its stack slots holding a pointer
(a pointer, a tuple or an array holding one, a union with one among its fields) to a shadow stack the collector walks from
`llvm_gc_root_chain`, its entry laid out as the one of LLVM's shadow-stack GC: the next entry, a frame map
`{ i32 NumRoots, i32 NumMeta }`, then the slots, zeroed, NumRoots words to scan, NumMeta being 0. The entry is pushed in the
entry block and popped at the returns, and an exception leaves the entries of the frames it unwinds on the chain, which every
`catchpad` and `cleanuppad` takes back to the entry of its frame, or to the head it had on entry for a frame holding no
pointer. brokkr builds the entries itself: the `shadow-stack` GC strategy of LLVM pops them in a `landingpad` the funclets
of WebAssembly cannot have. The collector of midgard walks that chain, the frames of the linear memory and the data of the
module, collecting in the single thread of the program with it stopped; a call traps on WebAssembly when the types of its
callee differ, so the runtime calls pass their sizes as `usize`, the `size_t` of the C runtime.

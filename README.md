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

Options: `-c`, `-o <file>`, `-l <lib>`, `-L <dir>`, `--nomidgardlib`, `-O <0-3>`, `-g`, `-I <dir>`, `--iprefix <dir>` (the prefix of
`include/ymir/<std>`, `/usr` by default), `--fversion <v>`, `--nostdinc`, `--target <triple>` (the
host's by default), `-v`; `brokkr --help` lists them.

## Layout

| module | role |
|---|---|
| `main.yr` | the driver: options, frontend, generator, emission |
| `brokkr::frontend` | sets the ymirc state for the target, and parses a file into YIL |
| `brokkr::generator` | lowers the YIL nodes into an LLVM module |
| `brokkr::target` | the LLVM target machine and its data layout |
| `brokkr::llvm` | the declarations of the LLVM C API |

## State

The generator lowers the YIL types (ints, floats, pointers, arrays, tuples and unions) and declares
the function of every frame. It does not lower bodies, constants or global variables yet: brokkr
lists them as not supported and exits with 1, writing the `--emit-llvm` IR of what it lowered
first. Only the x86 back end of LLVM is initialized, and the unit tests (`-funittest`) are not supported. brokkr links the object file with
`cc`, `libgymidgard-<release|debug>_<version>`, `pthread`, `m` and `dwarf`, but until bodies are lowered no
program reaches the link.

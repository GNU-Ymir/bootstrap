# Ymir

The Ymir compiler, self-hosted: `ymirc`, the frontend (`ymirc/`), `brokkr`, the
compiler that lowers what `ymirc` produces through LLVM (`brokkr/`), `midgard`, the standard
library they ship with (`midgard/`), and `ymirfmt`, the formatter (`ymirfmt/`). `brokkr`,
`midgard` and `ymirfmt` are released together, as one `brokkr_<version>_amd64.deb`, the midgard
of `wasm32-wasip1` beside it as `midgard-wasm32-wasip1_<version>.zip`.

## Frontend

This frontend provides code verification and generation to a middle-level intermediate
language (YIL). All symbols of the intermediate language can be found in the module
`ymirc::semantic::generator`.

The frontend pipeline has three stages:

1. **Syntax** — lexing and parsing of source files into a syntax tree
   (`ymirc::lexing`, `ymirc::syntax`).
2. **Validation** — symbol declaration, type checking, and semantic validation, producing the
   typed generators (`ymirc::semantic`).
3. **Expansion** — lowering of the validated generators into YIL nodes: operator desugaring,
   control-flow normalization, destructor scheduling, and type finalization
   (`ymirc::lint`).

All three stages are driven by the `Parser` class (`ymirc/src/ymirc/parser.yr`).

`ymirc/`, `ymirfmt/` and `midgard/` are packages with a `gyllir.toml` of their own, which the `gyllir.toml` of
the root declares as path targets, each building its artifacts in its folder. The root declares
`brokkr` itself, linking the `ymirc` path target:

| target | artifact |
|---|---|
| `ymirc` | `ymirc/libymirc.ylib`, the frontend library, which other packages (ymir-lsp) depend on with `link-targets = ["ymirc"]` |
| `brokkr` | `brokkr/bin/brokkr`, the compiler |
| `ymirfmt.ymirfmt` | `ymirfmt/libymirfmt.ylib`, the formatter library, writing the canonical form of a source |
| `ymirfmt.cli` | `ymirfmt/bin/ymirfmt`, the command line of the formatter |
| `midgard.gymidgard_release`, `midgard.gymidgard_debug`, `midgard.gymidgard_tests` | `midgard/libgymidgard_*.a`, the runtime of midgard |
| `midgard.midgard_tests` | midgard's test suite |
| `midgard.gymidgard_wasm_release`, `midgard.gymidgard_wasm_debug`, `midgard.gymidgard_wasm_tests` | `midgard/libgymidgard_wasm_*.a`, the runtime of midgard for `wasm32-wasip1`, built with the clang of a wasi-sdk |

A command run from the root builds every package with the compiler of the root (its `gyllir.toml`
and `gyllir.toml.override`), and resolves their dependencies into its `.deps/`; one run from
`ymirc/`, `ymirfmt/` or `midgard/` builds that package alone.

## Requirements

- `brokkr`: gyllir installs the release the `[compiler]` table of `gyllir.toml` pins, for a command run from the root. A
  package built from its own folder takes the one of `PATH`.
- The [`gyllir`](https://github.com/GNU-Ymir/Gyllir) build tool, of the release the `[gyllir]` table of `gyllir.toml` names or later.
- `gmp`, `mpfr` and `llvm-21` development libraries, `LLVM_PREFIX` naming the root of an LLVM installed elsewhere than
  `/usr/lib/llvm-21`, and a C++ compiler.
- `lld`, which brokkr links with when it is installed.

## Building

```sh
gyllir build ymirc                                # ymirc/libymirc.ylib
gyllir build brokkr --release                     # brokkr/bin/brokkr, ymirc included
gyllir build midgard.gymidgard_release --release  # midgard, with -nostdinc: a brokkr of these sources builds it
gyllir build ymirfmt.cli --release                # ymirfmt/bin/ymirfmt
tools/make-deb.sh <dir> --with-midgard --with-ymirfmt  # <dir>/brokkr_<version>_amd64.deb from what the lines above built
tools/make-wasm-zip.sh <dir>                      # <dir>/midgard-wasm32-wasip1_<version>.zip from the midgard.gymidgard_wasm_* archives
```

A release is built in three stages (`Dockerfile`): the compiler `.github/scripts/stage0-version.sh`
names (the last brokkr of the minor before the one being built) builds brokkr, which builds midgard, and that pair
builds everything again, and `ymirfmt`; the stage `wasm` then has that brokkr build the midgard of `wasm32-wasip1` with the
wasi-sdk gyllir installs. The version comes from the pull requests merged since the last tag
(`.github/scripts/next-version.sh`): a minor for a `[feat]` or a `[breaking]`, a patch for `[fix]`
only. `release.yml` runs on a commit whose CI passed, pushes the `chore: release <version>` commit
and its tag, and publishes the .deb and the zip, which `sudo unzip <zip> -d /usr` extracts into the
`lib/wasm32-wasip1` where brokkr searches the midgard of that target.

## Formatting

The .deb installs `ymirfmt` as `/usr/bin/ymirfmt`, beside `brokkr`, with its bash completion.

```sh
ymirfmt FILE...           # rewrites the files in their canonical form, the ones already in it not being written
ymirfmt --check FILE...   # writes no file, prints the diff to the canonical form
ymirfmt --remove-use 3:5,4:12 FILE   # removes the imports ending at these lines and columns, the ones of a warning E3038
ymirfmt < FILE            # writes the canonical form of the standard input, `--check` printing its diff
```

`--width N` sets the maximal width of the lines, 120 by default. A file that has no canonical form, not
parsing for instance, is left as it is and reported on the error output, the others being formatted. A
directory is refused. The exit status is 1 if a file is refused or `--check` finds a difference, 2 if the
command line is malformed.

## Testing

The project has an extensive self-test suite comparing compiler output against golden files.

```sh
gyllir test ymirc
gyllir test ymirfmt.ymirfmt   # the formatter alone, `ymirfmt` being ymirc's suite as well
gyllir test ymirfmt.cli       # its command line
```

This builds and runs `ymirc/ymirc.test`, from `ymirc/`, where it reads its `test_resources/`. To
run a subset of tests, or otherwise interact with the test binary directly, from `ymirc/`:

```sh
./ymirc.test --filter <substring>   # run only tests matching a substring
./ymirc.test --resume               # re-run only tests that failed last time
./ymirc.test --stop-first           # stop at the first failure
```

Each test category lives in `ymirc/test/<category>.yr` (registered in `test/__test__.yr`) and drives
one or more `.yr` files under `test_resources/<category>/`. A test compiles its source file and
compares the result against golden files sharing the same basename:

- `.err` — expected formatted error, for inputs that should fail to compile.
- `.sem` — expected dump of the validated semantic generators, for inputs that should compile.
- `.yil` — expected dump of the expanded YIL (only checked when this file is present).

## Project layout

```
ymirc/src/ymirc/
├── lexing/     tokenizing of source files
├── syntax/     parsing into the syntax tree (declarations, expressions, visitors)
├── semantic/   symbol declaration, validation, and typed generators
│   ├── declarator/  symbol declaration from the syntax tree
│   ├── symbol/      symbol table entities
│   ├── validator/   semantic checks (types, values, templates, pragmas, ...)
│   ├── generator/   typed IR (values and types)
│   ├── interpret/   compile-time expression evaluation
│   └── template_/   generics instantiation
├── lint/       lowering to YIL (expansion, optimization, serialization)
├── errors/     diagnostic messages and formatting
├── global/     process-wide compiler state
└── utils/      bigint/bigfloat, formatting, logging helpers

ymirc/test/            self-test suite sources
ymirc/test_resources/  inputs and golden output files used by the self-tests
ymirc/docs/errors/     one page per diagnostic code, indexed by ymirc/docs/errors/README.md
brokkr/                the LLVM compiler, its sources (src/), its C++ part (native/) and unit tests (test/)
ymirfmt/               the formatter library, its sources (src/), tests (test/) and their cases (test_resources/), and its command line (cli/)
midgard/               the standard library (midgard/), its runtime (rt/, test-rt/) and tests (tests/)
packaging/             the control file of the .deb and the bash completions of brokkr and ymirfmt
tools/                 the scripts of the repository (set-version, make-deb, gc-stats, ...)
```

## Diagnostics

Every user-facing diagnostic carries a stable code, printed next to its severity:

```text
Error[E4020] : class A has no method named foo
 --> main.yr:(8,15)
```

The code is allocated once and never reused or renumbered, and it names the stage that
raised it (`E1xxx` lexing, `E2xxx` parsing, `E3xxx` declaration, `E4xxx` validation,
`E5xxx` lowering). [`ymirc/docs/errors/`](ymirc/docs/errors/README.md) has one page per code: what
it means, an example, and how to fix it. The messages themselves live in one catalogue
per stage (`ymirc/src/ymirc/*/errors.yr`), where each entry pairs its code with its text.

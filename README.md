# Ymir

The Ymir compiler, self-hosted: `ymirc`, the frontend (this directory's `src/`), `brokkr`, the
compiler that lowers what `ymirc` produces through LLVM (`brokkr/`), and `midgard`, the standard
library they ship with (`midgard/`). They are released together, as one `brokkr_<version>_amd64.deb`.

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

All three stages are driven by the `Parser` class (`src/ymirc/parser.yr`).

`gyllir.toml` declares one target per artifact:

| target | artifact |
|---|---|
| `ymirc` | `libymirc.a`, the frontend library, which other packages (ymir-lsp) depend on with `link-targets = ["ymirc"]` |
| `brokkr` | `bin/brokkr`, the compiler |
| `gymidgard_release`, `gymidgard_debug`, `gymidgard_tests` | `libgymidgard_*.a`, the runtime of midgard |
| `midgard_tests` | midgard's test suite |

## Requirements

- A `brokkr` on `PATH`, the compiler a package is built with when it pins none.
- The [`gyllir`](https://github.com/GNU-Ymir/Gyllir) build tool.
- `gmp`, `mpfr` and `llvm-21` development libraries.

## Building

```sh
gyllir build ymirc                      # libymirc.a
gyllir build brokkr --release           # bin/brokkr, ymirc included
gyllir build gymidgard_release          # midgard, with -nostdinc: a brokkr of these sources builds it
tools/make-deb.sh <dir> --with-midgard  # <dir>/brokkr_<version>_amd64.deb from what the lines above built
```

A release is built in three stages (`Dockerfile`): the last release of the minor before the one
being built (`.github/scripts/stage0-version.sh`) builds brokkr, which builds midgard, and that pair
builds everything again. The version comes from the pull requests merged since the last tag
(`.github/scripts/next-version.sh`): a minor for a `[feat]` or a `[breaking]`, a patch for `[fix]`
only. `release.yml` runs on a commit whose CI passed, pushes the `chore: release <version>` commit
and its tag, and publishes the .deb.

## Testing

The project has an extensive self-test suite comparing compiler output against golden files.

```sh
gyllir test ymirc
```

This builds and runs `ymirc.test`. To run a subset of tests, or otherwise interact with the
test binary directly:

```sh
./ymirc.test --filter <substring>   # run only tests matching a substring
./ymirc.test --resume               # re-run only tests that failed last time
./ymirc.test --stop-first           # stop at the first failure
```

Each test category lives in `test/<category>.yr` (registered in `test/__test__.yr`) and drives
one or more `.yr` files under `test_resources/<category>/`. A test compiles its source file and
compares the result against golden files sharing the same basename:

- `.err` — expected formatted error, for inputs that should fail to compile.
- `.sem` — expected dump of the validated semantic generators, for inputs that should compile.
- `.yil` — expected dump of the expanded YIL (only checked when this file is present).

## Project layout

```
src/ymirc/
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

test/            self-test suite sources
test_resources/  inputs and golden output files used by the self-tests
docs/errors/     one page per diagnostic code, indexed by docs/errors/README.md
brokkr/          the LLVM compiler, its sources (src/) and unit tests (test/)
midgard/         the standard library (midgard/), its runtime (rt/, test-rt/) and tests (tests/)
packaging/       the control file of the .deb
```

## Diagnostics

Every user-facing diagnostic carries a stable code, printed next to its severity:

```text
Error[E4020] : class A has no method named foo
 --> main.yr:(8,15)
```

The code is allocated once and never reused or renumbered, and it names the stage that
raised it (`E1xxx` lexing, `E2xxx` parsing, `E3xxx` declaration, `E4xxx` validation,
`E5xxx` lowering). [`docs/errors/`](docs/errors/README.md) has one page per code: what
it means, an example, and how to fix it. The messages themselves live in one catalogue
per stage (`src/ymirc/*/errors.yr`), where each entry pairs its code with its text.

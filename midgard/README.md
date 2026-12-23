# Midgard

Midgard is the standard library for [GNU-Ymir](https://github.com/GNU-Ymir) (`gyc`), covering
everything under the `std`, `core`, and `etc` module roots — collections, algorithms, I/O,
filesystem, networking, concurrency (threads/task pools/futures), formatting, config parsing, and
low-level runtime/C bindings. The HTTP server and the actor system, built on top of it, live in
[heimdall](https://github.com/GNU-Ymir/heimdall).

It is one component of a larger Ymir toolchain checkout: `gyc` (the GCC-based Ymir compiler)
builds and links against Midgard, and the `midgard` sources are installed as system-wide Ymir
includes.

## Layout

- `midgard/` — the library sources, organized as three top-level modules:
  - `std/` — general-purpose standard library (`algorithm`, `collection`, `io`, `fs`, `net`,
    `concurrency`, `format`, `config`, `conv`, `time`, `stream`, `syntax`, ...).
  - `core/` — language-support runtime types (`exception`, `types`, `reflect`, `atom`, `math`,
    `concurrency`).
  - `etc/` — bindings to the C runtime and other externals (`etc::c`, `etc::runtime::*`).
- `rt/` — the C runtime backing Midgard (memory/GC, exceptions/stacktraces, threading,
  low-level utils). Compiled directly into each Midgard static library target (`c-sources` in
  `gyllir.toml`), rather than as a standalone runtime library.
- `tests/` — the Ymir test suite (`__test { ... }` blocks), mirroring the `std`/`core` module
  layout.
- `test-rt/` — the unit-test runner and its support library (`utils::runner`, `utils::args`,
  `utils::filters`, `utils::coverage::*`): test registration, CLI argument parsing, filtering,
  and code coverage collection/reporting.

## Building

Requires `gyllir`, which installs the brokkr release the root `gyllir.toml` pins. From the root of the
repository:

```sh
gyllir build midgard.gymidgard_release --release
gyllir build midgard.midgard_tests
```

Intermediate objects land under `midgard/.target/`, and the artifacts in `midgard/`:

- `libgymidgard_release.a` / `libgymidgard_debug.a` — the compiled Midgard library (release and
  debug builds).
- `libgymidgard_tests.a` — the test-runner support library.
- `midgard_tests` — the compiled Midgard test suite binary.

The .deb of brokkr installs the libraries and the `.yr` sources (`tools/make-deb.sh`).

## Running tests

```sh
./midgard_tests
```

Useful flags (see `test-rt/utils/args.yr`):

- `-f, --filter <pattern>` — only run tests whose name matches `<pattern>`, a `::`-separated path
  of glob segments (`*` within one segment) with as many segments as the name. Repeatable: a
  test runs when it matches any of them, and once even when several do.
- `-sf, --stop-first` — stop after the first failing test.
- `--resume` — re-run only tests that failed (or didn't run) last time.
- `--cases <n>` — the number of points sampled from the domain of a test whose parameters range
  over intervals, when it is too large to run point by point and the test sets no `@cases` (256
  by default).
- `--seed <s>` — the seed those points are drawn from (0 by default). A failing sampled test names
  it, and the run ends with a `[SAMPLED]` line per sampled test. Its first failing case is then
  reduced, each parameter in turn brought towards 0 (or the lower bound of its interval) as long
  as the test still fails, within at most 1000 runs: it is reported once, by its initial case, the
  minimal one, and the number of its other failing cases.
- `-cov, --coverage` — print a branch/line coverage report after the run.
- `-ct, --call-tree` — print a call-tree report after the run.
- `-m, --missing` — list the uncovered lines (and half taken branches) of each file, as line
  ranges, under its entry of the coverage report (implies `-cov`).
- `-s, --no-capture` — print what the tests print as they run, and log each test that runs,
  passes or fails. By default a test's stdout/stderr is captured and only shown, with its error,
  once the run is over if it failed.

## Contributing

- Every change is tracked by a [Linear](https://linear.app) issue in the **Ymir** team (key
  `YMI`) — open one before starting work if it doesn't already exist.
- Name the branch after the issue: `YMI-<issue_number>-<short-description>` (e.g.
  `YMI-34-coverage-by-files`).
- Name the pull request the same way, prefixed with the issue key (e.g.
  `YMI-34: Coverage by files`), so it's traceable back to the Linear issue.

## License

GPLv3 — see [LICENSE.txt](LICENSE.txt).

# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## What this is

`ymirc` is the frontend of the Ymir language compiler, self-hosted: it is written in Ymir
and compiled by `brokkr`, in the package `ymirc/`. It parses Ymir source, performs semantic
validation, and lowers the result to an intermediate language (YIL). This repository also holds `brokkr/`, the compiler
lowering that YIL through LLVM (its own `brokkr/CLAUDE.md`), and `midgard/`, the standard library
(`midgard/CLAUDE.md`), and `ymirfmt/`, the formatter, a library and its command line, released together as one .deb; see `README.md` for the targets and the
three stages a release is built in.

## Issue tracking (Plane)

Project **YMI**, (key `YMI`), workspace `ymir-bootstrap`. Use the plane MCP
tools.

## Pull request titles

PR titles must read `[YMI-XXX][kind] Log` — `YMI-XXX` is the Linear issue, and `[kind]` is
optional and defaults to a feature. Known kinds: `feat`/`feature`, `fix`, `perf`, `refactor`,
`doc(s)`, `test(s)`, `chore`/`ci`/`build`/`style`, `breaking`. This is not cosmetic: the release
notes are generated from these titles by `.github/scripts/changelog.sh`, one entry per merged PR
(the commits inside a PR are never listed), grouped by kind. The PRs are asked to GitHub, since
merging a stack leaves a single commit titled after its top PR; a commit of `master` no PR names,
merged by hand, is listed by its own subject. **A PR whose title does not follow
the format — no issue key, or a kind outside that list — is left out of the release notes
entirely**; the skip is logged on stderr by the release job, but the change goes unannounced.

## Policy

Consice comment:
- only describe what the functions do, not what the current work is adding
- don't write comment inside a code unless it's absolutely necessary for understanding
- a comment of more than 3 lines is generally too verbose

Code layout:
- one class or struct (record) per module, the free functions serving it beside it; the parent
  module declares the submodule and re-exports the type with a `pub def` (cf.
  `syntax/expression/control.yr`)

Error messages:
- direct: one statement saying what is wrong, never a second part after a comma, a dash or a
  semicolon (the explanation belongs in a note or in `docs/errors/`)
- never in the passive tense: name what acts (`the hole cannot share ...`, not `it is written ...`)

Commit policy:
- split work in logical commits
- a commit is one piece: one module, or one behavior. A feature spread over several modules is
  one commit per module, never a single commit adding them all
- order the commits like the pipeline they touch: chore, then syntax, then sem, then tests, then
  docs
- a commit never uses what a later one declares, even though compilation within the branch is
  not required: what is shared comes before what uses it, and a dispatch comes after everything
  it dispatches to
- rewrite history when a new commit it modifying something that was introduced by another commit of the same branch
- There's no need for tests to pass, and code to compile between commits as long as the last commit of the branch compiles and test succeed
- don't add co-authors
- commit message are just one line long

Before committing, run `tools/yr-optimize-imports.sh`: it rewrites the `use` block of every
`.yr` file under the `src/` and `test/` of `ymirc/` and `ymirfmt/` the branch changed into its canonical form — nested groups
merged, duplicates dropped, roots sorted with `std` last. With no argument it finds those files
itself, it is idempotent, and it rewrites nothing when a file is already tidy (so it never bumps
an mtime and never makes `gyllir` recompile an untouched tree). It never touches
`test_resources/`, whose files are compiler inputs. It shells out to yr-mode's
`yr-optimize-imports`, so it needs `emacs` and `~/.elisp/yr-mode.el` (override with
`YR_MODE_EL`). It can reorder imports the branch never wrote, in a file the branch did touch —
that is the canonical form, keep it. **Rebuild after it: dropping or merging a `use` can break
compilation**, so the run belongs before the final `gyllir test`, not after.

## Build / run / test

Build system is `gyllir` (the release the `[gyllir]` table names or later), run with the brokkr the
`[compiler]` table pins. The root
`gyllir.toml` declares `ymirc`, `ymirfmt` and `midgard` as path targets, the packages of `ymirc/`, `ymirfmt/` and
`midgard/` with a `gyllir.toml` of their own, and `brokkr` linking `ymirc`. Run the commands from
the root, where they share its compiler and `.deps/`; they name the `ymirc` target, `brokkr`,
`midgard` and `midgard.<target>` being the others. Each package keeps its `.target/` and its
artifacts in its own folder.

- `gyllir build ymirc` → `ymirc/libymirc.ylib`. **The `ymirc` target is a library**, so it does *not*
  link a runnable compiler. Any `ymirc`, `ymirc.test` or `libymirc.a` sitting in the repo root is a
  leftover from an older layout and is almost certainly stale — do not use it to check
  behavior. To run the compiler over a `.yr` snippet, write a test (see below), or use the
  ymir-dev preview gyc to also run it (see *Execution tests*).
- `gyllir test ymirc` → builds `ymirc/ymirc.test` and runs it from `ymirc/`. `gyllir test ymirc
  --dry` builds the binary without running it, which is what you want before invoking
  `./ymirc.test` yourself, from `ymirc/`. Results are cached in `ymirc/.ymir_test_success`. The
  build jobs of `gyllir test` are `--build-jobs N`, its `-j` is the one of the test runner.
  The binary is instrumented only when the build is asked a report: `./ymirc.test -cov` prints
  `TOTAL:0/0` after a plain `--dry`, so build it with `gyllir test ymirc --dry -cov` (`-m`, `-ct`).
- `gyllir test ymirfmt.ymirfmt` → builds and runs `ymirfmt/ymirfmt.test`. `gyllir test ymirfmt` also
  builds and runs the tests of `ymirc`, its path target. A case is `ymirfmt/test_resources/format/<name>.yr`
  and its canonical form `<name>.fmt`, listed in `CASES` of `ymirfmt/test/format.yr`.
- `gyllir build ymirfmt.cli` → `ymirfmt/bin/ymirfmt`, the command line, of the sources `ymirfmt/cli/src/`;
  `gyllir test ymirfmt.cli` → its tests, `ymirfmt/cli/test/`, run as `ymirfmt/bin/ymirfmt.test`.
- `gyllir build --release` / `gyllir test --release` for release-mode builds.

### Measuring allocation

`perf` is unusable here (`perf_event_paranoid = 4`), so perf work is measured with the counters of
the nidhogg collector (`NIDHOGG_STATS=1`): `tools/gc-stats.sh [--release] [-j N] [--gyc COMPILER] [-C DIR] [-t TARGET] [REV]`
makes a full build of a gyllir project (this one by default, `-C DIR` for another, `-t
midgard.gymidgard_release` for midgard alone) at a revision (the working tree by default) in a
scratch directory, leaving the `.target/` alone, and prints the collector cycles, bytes allocated, GC time against user CPU, and peak
live heap. With no `--gyc`, it builds with the brokkr the `[compiler]` table pins. What it measures is the frontend of the compiler, not the one of the tree: a frontend change
is measured by rebuilding the ymir-dev preview (`uv run preview --no-midgard`) on each side of it
and passing `--gyc ymirc`, with the same project, REV and `-j` both times.

### Running tests

`ymirc.test` runs from `ymirc/`, which its test cases are read relative to: the paths of this
section and the next ones (`src/`, `test/`, `test_resources/`) are relative to it.

```
cd ymirc && ./ymirc.test -f "integration::<module>::*"
```

- The filter matches the **test module path**, not the resource directory, and the trailing
  `::*` is required. `integration::class_ops::*` works; neither `integration::class_ops` nor
  `integration::class_ops*` matches anything. A submodule is one segment deeper, so
  `integration::for_loops::*::*` is what reaches its tests.
- A serie of cases is one parameterized `__test`, registered as one test per case named
  `<test>[<k>]` — so `-f "integration::class_ops::class_operators[5]"` runs that single case,
  and `--resume` re-runs only the cases that failed. **`k` is the position in the parameter
  list, not the number in the file name**: with the usual `utils::range (1, N)`, `[0]` is
  `test1.yr`.
- **A filter that matches nothing prints nothing and exits 0.** Empty output means "no test
  ran", never "everything passed". Always confirm you see `[SUCCESS] : integration::<module>…`.
- The module name often differs from the resource directory — e.g. `test_resources/lit_class/operators`
  is registered by `test/integration/class_ops.yr`. Find the owner with
  `grep -rn "<resource-dir>" test/`.
- Golden diffs are written to **stderr** while the test log goes to stdout, so capture them
  separately (`2>err.txt`) and strip ANSI codes (`sed -e 's/\x1b\[[0-9;]*m//g'`) before reading.
- Other flags: `-sf/--stop-first`, `--resume` (re-run only previously-failed tests),
  `-j/--jobs`, `-cov/--coverage`, `-ct/--call-tree`.

### Test layout

Test categories live under `test/integration/`: `test/integration.yr` lists them as
`mod ::<category>;`, each backed by `test/integration/<category>.yr` containing a
`__test { ... }` block. (`test/__test__.yr` only pulls in `integration` and `ymirc_test`.)
Those blocks call, from `test/integration/utils.yr`, either:

- `utils::registerTest("test_resources/<dir>/testN.yr")` — a single case, or
- `utils::registerCase("test_resources/<dir>", i)` — the case `test<i>.yr` of a numbered serie.
  A serie is one parameterized `__test`, so that every case is a test of its own, run,
  selected and resumed independently. `@parameters` takes a **generator**, not a slice:
  `utils::range` (also from `test/integration/utils.yr`) yields both of its bounds included.

  ```
  @parameters(utils::range (1, 24))
  __test type_aliases (i: i32) {
      utils::registerCase ("test_resources/aka", i);
  }
  ```

  A slice there — `copy [i for i in 1 ... 24]` — is rejected with `E4288 the parameters of a
  unit test are produced as mut [mut i32], but a generator was expected`.

`registerTest(..., withOverlay-> dir)` compiles the case with the files of `dir` as unsaved
buffers (`Parser(file, overlay)`), each replacing the source file at the same path relative to
the directory of the root file, existing on the disk or not — see `test_resources/overlay/`.

`withRecovery-> true` compiles the case with error recovery (`state::activateErrorRecovery()`):
the syntax errors are deferred (`errors::diagnostic::defer`) instead of thrown, the partial tree is
validated, and they fail the compilation along with the validation error once it is over — see
`test_resources/error_recovery/`. Without it, the syntax step still recovers at the next
declaration or instruction (`SyntaxVisitor.recover`), so every syntax error of a file is thrown
at once (`test_resources/syntax_recovery/`).

`withProofs-> dir` applies the proofs of `dir`, the `<hash>.proof` files `gyllir verify` writes,
to the exported YIL of the case written into a YIL file and read back, as a backend reads it
(`SmtProver::applyProofs`): the goals they prove removed, the
values failing an obligation for certain thrown as the error of the case, and any other refuted goal kept. The proofs of
`test_resources/smt/proofs/` are answers of z3 to the queries of the `.smt` goldens, named by
their hash, so a change of a query is a new hash and leaves its proof behind: write the proof
again from the answer of a solver to the new query.

Either way, each case:

1. Compiles the given `.yr` file through the real `Parser` pipeline.
2. Compares the result against golden files with the same basename:
   - `testN.stx` — expected formatted dump of the *syntax* tree (`Formatter`-rendered
     `Declaration`), if this file exists. This is the only thing that exercises the
     `Formattable` impls of the syntax nodes, so it is compared whether or not the case
     compiles: the tree is produced by the syntax step, before anything can fail.
     `test_resources/syntax/` is the directory dedicated to it, one case per construct family.
   - `testN.err` — expected formatted `ErrorMsg` output, if compilation is expected to fail.
   - `testN.sem` — expected formatted dump of the semantic generators (`Formatter`-rendered),
     if compilation is expected to succeed.
   - `testN.yil` — expected formatted dump of the expanded YIL nodes/types (only compared if
     this file exists, since not every test needs to check lowering). This is the *raw*
     expander output, whatever the optimization level, so it stays valid when a case is
     optimized.
   - `testN.yil.opt` — the same dump after the optimizer ran. A case carrying this file is
     compiled at `-O1` instead of `-O0`; absent, no pass runs. This is where a pass is
     regression tested, one case per pass under `test_resources/optimizer/`.
   - `testN.yil.low` — the same dump once lowered (`getFinalYILNodes`): what the backend is
     handed, the write barriers of the garbage collector inserted. `test_resources/barriers/`
     is the directory dedicated to it.
   - `testN.warn` — expected formatted dump of the warnings reported without aborting the
     compilation. Absent, the case is compiled with fatal warnings (`-Werror`), so that a warning
     fails it as any other error. Compared whether or not the case compiles, so a case can carry both a `.warn`
     and an `.err`. `test_resources/warnings/` is the directory dedicated to it.
   - `testN.idx` — expected dump of the semantic index (`semantic::index`), one line per
     token of the package declaring or referring to an entity, and per entity it names. A case carrying this file is
     compiled with `Parser(..., index-> true)`; compared whether or not the case compiles, the
     occurrences met before an error being recorded. `test_resources/index/` is the directory
     dedicated to it.
   - `testN.lsp` — expected JSON dump of the reported warnings and the thrown error as LSP
     `Diagnostic` objects (`errors::lsp`), the current directory written `$ROOT` in the URIs.
     Compared whether or not the case compiles, and a case carrying it needs no `.err` to
     fail. `test_resources/lsp/` is the directory dedicated to it.
   - `testN.smt` — expected queries of the goals the zones leave undecided in the exported
     YIL (`SmtProver::queries`), each after a line `; <hash>` naming it, the integers written
     as bounded integers. `test_resources/smt/` is the directory dedicated to it.
   - `testN.yil.prv` — expected dump of the exported YIL once the proofs of `withProofs` are
     applied.

If a case has *no* golden file at all, the only assertion is "compilation raised no error" —
and when it does raise one, the full formatted error is printed to stderr. That makes a
golden-less case the way to see what the compiler currently does with a snippet.

Every test compile also runs the YIL verifier (`activateYilVerify()` in `compileFile`), which
checks the well-formedness of every frame after every pass — see below.

When you change validator/semantic behavior, the golden `.sem`/`.err`/`.yil` files are the
source of truth for expected behavior — treat a diff against them as a real regression/fix
signal, not just noise to silence. When behavior intentionally changes, regenerate/update the
corresponding golden file rather than special-casing the test.


### Regenerating a golden file

**Every failing case writes what it actually produced to `/tmp/ymir_errors/`**, one file per
case, named after its path with `/` replaced by `_`
(`test_resources/<dir>/testN.err` → `/tmp/ymir_errors/test_resources_<dir>_testN.err`). That
file is the golden the run would need, already free of the diff gutter and the ANSI codes, so
regenerating one is a copy:

```sh
./ymirc.test -f "integration::<module>::*" >/dev/null 2>&1
cp /tmp/ymir_errors/test_resources_<dir>_testN.err test_resources/<dir>/testN.err
```

The same holds for a brand-new case: register it with an empty golden, run once, and copy.
Do **not** reconstruct a golden by stripping the `+`/`| ` gutter out of the printed diff — a
diff against a non-empty golden elides unchanged regions as `...`, so it cannot be rebuilt
from that, and the produced file has no such gap.

Re-run afterwards to confirm `[SUCCESS]`, and read the new golden before committing it — the
point is to check the new behavior is what you intended, not to make the test go green.

A golden showing midgard (a frame of the core in a `.sem` or a `.yil`, an `.err` pointing into it)
depends on it twice:

- **The sources.** Every test compile reads the core from the `midgard/midgard` of the repository
  (`utils::MIDGARD_CORE`, installed by `utils::resetState` and in a session by
  `utils::newSession`), never from `/usr/include/ymir/<version>`.
- **The runtime.** `ymirc.test` runs on the midgard library of the brokkr that built it, which
  decides for instance the order of the maps of the frontend. The CI builds it with the brokkr of
  the tree; the one `gyllir.toml` pins is a release.

To regenerate such a golden as the CI sees it, build `ymirc.test` with the preview brokkr of
ymir-dev, whose library is the midgard of the tree at its last `preview` (not `--no-midgard`):

```sh
(cd ../.. && uv run preview)
printf '\n[compiler]\nbin = "%s"\n' "$(realpath ../../target/bin/brokkr)" >> gyllir.toml.override
rm -rf ymirc/.target && gyllir test ymirc --dry
```

Remove that `[compiler]` table and `ymirc/.target` again to go back to the brokkr `gyllir.toml` pins.

`test_resources/diagnostics/test17.err` fails on any checkout not rooted at `/bootstrap`: the
golden embeds the absolute path of the file. It is unrelated to whatever you are changing.

### Creating a temporary throwaway test

To exercise the compiler on an ad-hoc snippet (there is no runnable binary to do it directly):

1. `mkdir test_resources/tmpcheck` and write `test1.yr` … `testN.yr` there, contiguous, one
   case per behavior you want to probe. Write **no** golden files — then a case passes iff it
   compiles, and prints its error to stderr if it doesn't.
2. Create `test/integration/tmpcheck.yr`:
   ```
   in tmpcheck;

   use ymirc::utils::_;
   use utils;

   @parameters(utils::range (1, N))
   __test cases (i: i32) {
       utils::registerCase ("test_resources/tmpcheck", i);
   }
   ```
3. Add `mod ::tmpcheck;` to `test/integration.yr`.
4. `gyllir test ymirc --dry` then `./ymirc.test -f "integration::tmpcheck::*" 2>err.txt`. **Check the
   build really succeeded**: a compile error in the new module is printed near the top of the
   `gyllir` output, which then keeps going and leaves the previous `ymirc.test` in place — the
   filter matches nothing, prints nothing and exits 0, which looks exactly like a passing run.
   `./ymirc.test -l | grep tmpcheck` says whether the module registered at all.

Probe *both* directions of whatever you are testing (the accepted form and the rejected one),
and prefer cases whose outcome is observable in the type system — e.g. give two overloads
different return types and assign the result to a typed variable — so a "compiles" result tells
you which one was selected.

Afterwards, delete `test_resources/tmpcheck/` and `test/integration/tmpcheck.yr`, revert the
`mod ::tmpcheck;` line, and re-run `gyllir test ymirc --dry` so the built binary no longer references
the removed module. Verify with `git status` that nothing temporary is left behind.

### Execution tests (ymir-dev)

The golden tests stop at YIL. To check what a program actually *does* once compiled and run, use
the ymir-dev checkout this repo lives in, `../../` (commands run from there):

```sh
uv run preview --no-midgard     # rebuild the preview gyc from this checkout, uncommitted changes included
uv run tests                    # compile and run ../../tests/**/*.yr, in debug (-g) and release (-O2)
uv run tests generators -m debug
uv run exec main.yr -o main     # compile an ad-hoc program with the preview gyc
uv run preview --wasm           # also build the midgard of wasm32-wasip1, with the wasi-sdk of ../../toolchain/wasm
uv run tests --wasm             # compile the cases for wasm32-wasip1 and run them under its wasmtime
```

`uv run tests` only sees what the last `preview` built, so rebuild after changing the frontend
(incremental, but it recompiles the changed frontend modules). A case is
`tests/<suite>/<name>.yr` with its exact stdout in `<name>.out`, and optionally `.status` (exit
code or `SIGABRT`), `.stderr` (lines it must contain), `.in` (stdin), `.flags` (extra gyc
flags), `.lib` (packages of the suite built first into a `.ylib` or a `.a`, and compiled with), `.cerr` (lines the
compilation must print, the case failing to compile). A new case: write the `.yr`, run `uv run tests <name> --update`, then **read the `.out`
it wrote** — it records what the program did, not what it should do. A failing run leaves its
outputs in `../../build/tests/`. `--wasm` leaves out the suites a WebAssembly program cannot run
(`WASM_UNSUPPORTED` of `ymir_dev/tests.py`) and the cases with a `<name>.nowasm`, which says why.

Gotchas: gyc prints its diagnostics on stdout; a warning (e.g. an unused `use`) is fatal with
`-Werror` only; a panic drops the stdout still buffered, so a panicking case should
not rely on what it printed before.

## Architecture: the pipeline

The whole frontend is orchestrated by `Parser` (`ymirc/src/ymirc/parser.yr`), in three stages:

1. **Syntax** (`ymirc/src/ymirc/lexing`, `ymirc/src/ymirc/syntax`): lexes and parses a root module into a
   `Declaration` tree (`syntax/declaration`) built from `Expression` nodes
   (`syntax/expression`); `syntax/visitor` drives the actual recursive-descent parsing per
   construct (function, class, enum, trait, etc.).

2. **Validation** (`ymirc/src/ymirc/semantic`): the largest part of the codebase.
   - `semantic/declarator`: declares symbols from the syntax tree into the symbol table.
   - `semantic/symbol`: symbol table entities (modules, classes, enums, templates, etc.).
   - `semantic/validator`: the semantic checker — turns syntax `Expression`s into typed
     `Value`s and enforces language rules. Organized by what's being validated:
     `validator/type`, `validator/value` (further split by expression kind: `control`,
     `operator`, `instruction`, `memory`, `variable`, ...), `validator/symbol`,
     `validator/template_`, `validator/pragma`, and `validator/context` (the
     `ValidationContext` — the single mutable object threaded through validation, tracking
     scopes, current function, scope-guard/unsafe/throw state, etc. — see
     `context.yr`/`context/`).
   - `semantic/generator`: the typed IR produced by validation (`Value`s and `Type`s), split
     into `generator/value`, `generator/type`, `generator/global`. This is what golden `.sem`
     files are a dump of.
   - `semantic/interpret`: the compile-time (CTE) interpreter/reducer that folds constant
     expressions during validation.
   - `semantic/template_`: template (generics) instantiation and resolution.

3. **Expansion / lowering** (`ymirc/src/ymirc/lint`): lowers semantic generators into `YILNode`s
   (`lint/node`) — desugaring operators, normalizing control flow, scheduling destructors,
   finalizing types (`lint/expander`, `lint/optimizer`), and optionally serializing YIL
   (`lint/serialize`). After the optimizer, at every `-O`, `lint/lowering` checks that the
   frames of the `@nogc` functions never allocate on the GC heap (on the expander output), makes
   the runtime allocate a slice whose elements hold no pointer where the collector never scans it
   (the `_noscan` variants of the slice functions, `lint/lowering/noscan`, the library testing the
   same with `__pragma!has_pointers`), and makes every store of a pointer out of the frame a call
   to the write barrier of the concurrent collector (`_yrt_nh_store_ptr`, `_yrt_nh_store` for an aggregate), which tests whether it marks
   and stores with no handshake in between. That lowered YIL is what is exported
   (`getExportYILNodes`), the obligations of the contracts no prover decided still in it with
   their assumptions; a backend lowers them to run-time checks when it reads it back
   (`ContractLowering::lowerChecks`, what `getFinalYILNodes` holds).

   `lint/smt` hands those undecided goals, obligations and bounds checks, to an SMT solver
   through the files of a directory, for `gyllir verify`: `brokkr -fsmt-queries <dir>` writes the
   query of each, `<hash>.smt2`, built from the exported YIL, the build tool runs the solver and
   writes its answer as `<hash>.proof`, and `brokkr -fproofs <dir> -fyil <out>` rewrites the YIL
   files without the goals the proofs prove. The values failing an obligation are an error when
   they are certain (`SmtQuery.isCertain`: no loop, call, read of memory the frame did not write or clause left out decides
   the goal); any other refuted goal keeps its run-time check.
   What is left unknown is warned of or listed (`smt/report`), unless an interval test reached it:
   a unittest build marks its undecided goals (`lint/tested`, `_yrt_unittest_reach_goal`), the runner
   of midgard writes the ones the passing interval tests reach into `.ymir_tested_goals`, and
   `-fproofs` reads it. A goal is named by the text of its function, its place in it and its clause.
   `FrameEncoder` encodes a goal in SSA over the control flow graph, cut at the heads of the
   loops, in a theory of `SmtTheory`: bounded integers by default, bitvectors with
   `-fsmt-bitvectors`. A location reached through a pointer is followed by the name of the pointer
   and its fields (`SmtMemory`): a write forgets the ones it may alias, a call that is not `@pure`
   all of them but the immutable fields of the class instances. Two calls of a `@pure` function on the
   same arguments and memory are one value. A clause whose evaluation calls or branches is assumed
   without being run (`ClauseFacts`, `lint/expander/contract/facts`): a block declaring its variables
   and assuming what each is equal to, which the lowering removes whole.

   
Cross-cutting: `ymirc/src/ymirc/errors` (the `ErrorMsg` type and its pretty-printing/formatting —
this is what both compiler diagnostics and `.err` golden files render through),
`ymirc/src/ymirc/global` (process-wide compiler state, versions, include dirs, debug/dump flags —
`global::state::resetToDefault()` is called between test compiles to reset this; a
`ymirc::session::Session` keeps the state of a workspace instead, installed for the length of a
`Parser::inSession` compile, with the syntax trees it already read and the token cancelling it),
`ymirc/src/ymirc/utils` (bigint/bigfloat, string/formatting helpers, logging), `ymirc/src/ymirc/query` (the
queries of a language server — hover, definition, references, outline, completion — answered from
the semantic index `semantic::index` a `Parser(..., index-> true)` records during validation).

### Key control-flow/validation invariant worth knowing

Scope guards (`exit`/`success`/`failure` blocks) and `throw`/try-catch interact non-trivially:
a `throw` is only illegal inside a scope-guard body if it can actually escape that body
uncaught. A `throw` inside a nested block that has its own `catch` handling all thrown types
does not count as crossing the guard, even though it's lexically inside one — see
`ValueValidation::validateTryBlock` in `ymirc/src/ymirc/semantic/validator/value/validate.yr` and the
`THROW_SCOPE_GUARD`/`THROW_SCOPE_GUARD_RETHROW` errors in `validator/errors.yr` for the
distinction. `ValidationContext`'s `_inScopeGuard` flag is per function-frame, not per block, so
this had to be explicitly suspended/restored around caught try-bodies.

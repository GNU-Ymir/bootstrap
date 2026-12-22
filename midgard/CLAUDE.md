# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this
repository.

## Issue tracking (Plane)

Project **YMI** of the repository (see the root `CLAUDE.md`), module `midgard`. The open items of
the former Midgard project (`MID`) moved there; a `MID-` key of an older commit or PR names the
cancelled original, whose comment gives its `YMI-` key.

## Pull request titles

PR titles must read `[YMI-XXX][kind] Log` — `YMI-XXX` is the Plane work item, and `[kind]` is
optional and defaults to a feature. Known kinds: `feat`/`feature`, `fix`, `perf`, `refactor`,
`doc(s)`, `test(s)`, `chore`/`ci`/`build`/`style`, `breaking`. This is not cosmetic: the release
notes are generated from these titles by `.github/scripts/changelog.sh`, one entry per merged PR
(the commits inside a PR are never listed), grouped by kind. **A PR whose title does not follow
the format — no issue key, or a kind outside that list — is left out of the release notes
entirely**; the skip is logged on stderr by the release job, but the change goes unannounced.

The leading tag is also the only thing tying a PR to Plane. `.github/workflows/plane-sync.yml`
takes the work item from it and nowhere else — a body merely mentioning another item cannot
attach the PR to it — then attaches the PR as a link, comments on open, close and merge, and
moves the item to In Progress when the PR opens and to Done when it merges. A title without a
valid tag is skipped in silence, so it costs both the release note and the tracker update.

The branch currently checked out is generally named `MID-<issue_number>-<short-description>`
(e.g. `MID-60-plane-ci`) — the `MID-<issue_number>` part is the Plane work item key, so it
can be used to look up the item this branch's work is tracked against.

## Policy

Consice comment:
- only describe what the functions do, not what the current work is adding
- don't write comment inside a code unless it's absolutely necessary for understanding
- a comment of more than 3 lines is generally too verbose

Commit policy:
- split work in logical commits
- rewrite history when a new commit it modifying something that was introduced by another commit of the same branch
- There's no need for tests to pass, and code to compile between commits as long as the last commit of the branch compiles and test succeed
- don't add co-authors
- commit message are just one line long


## What this is

Midgard is the standard library for GNU-Ymir (`gyc`), written in Ymir (`.yr`) with a small C
runtime underneath. It provides the `std`, `core`, and `etc` module trees that every Ymir
program compiled with `gyc` links against. This repo is a sibling of the `gyc`/`gcc` compiler
checkout, not a standalone app — changes here affect what `use std::...` / `use core::...`
resolves to for all Ymir code on the system once installed.

## Ymir's memory model: `dmut` / `alias` / `copy`

Ymir is garbage-collected, so `dmut`/`alias` are **not** an ownership or lifetime system like
Rust's borrow checker — there's no dangling-pointer problem for them to solve, the GC already
handles that. What they actually are is an access-privilege annotation enforced at the point a
mutable handle is *created*: writing `alias a` at a call site or `let` is how you tell (and
prove to the compiler) that the callee/new binding is being granted write access to `a`'s data.
The payoff is readability — anyone reading a function signature or a call site can tell from
`dmut`/`alias` alone which arguments the callee might mutate as a side effect, without reading
the callee's body. If you don't want the callee to be able to mutate your data (or don't want to
grant that privilege at all), pass a `copy` instead. The rules below were verified empirically
against the installed `gyc`, not just inferred from docs.

- **`dmut T`** marks a binding/parameter as giving *deeply mutable* access to `T` (e.g.
  `let dmut a = copy [1, 2, 3];`). A plain `let a = ...` (no `dmut`) is a read-only view: you
  can still read through it even if the underlying value is mutated elsewhere (see `alias`
  below) — it is not a snapshot/copy.
- **Assigning or passing a `dmut` value to another `dmut` binding/parameter without saying so
  explicitly is a compile error**, because it would silently hand out a second mutable handle to
  the same memory:
  ```
  let dmut a = copy [1, 2, 3];
  let dmut b = a;   // Error: "discard the constant property is prohibited" /
                     // "implicit alias of type ... is prohibited, it implicitly
                     //  gives up on borrowings of mutable values"
  ```
  The fix is the explicit `alias` keyword at the use site:
  ```
  let dmut b = alias a;   // OK — b and a now share the same underlying array
  b[0] = 42;               // a[0] is also 42 after this
  ```
  The same rule applies at call sites: a function parameter declared `dmut` requires the
  argument to be written `foo(alias a)`, not `foo(a)` (`foo(a)` fails the same way as the
  `let` case above). This applies uniformly to arrays/slices **and classes** — the error for a
  class is the same "implicit alias ... is prohibited" message, just with a class type instead
  of an array type.
- **You cannot manufacture mutability out of nothing.** Both `let dmut b = a;` and
  `let dmut b = alias a;` are errors if `a` itself is not `dmut` (errors: "discard the constant
  property is prohibited ... from `[i32]` to `mut [mut i32]`", or "value of type `[i32]` is not
  a lvalue" for the `alias` form). Narrowing the other direction — binding a `dmut` value to a
  non-`dmut` name, or passing it to a non-`dmut` parameter — is always fine and needs no `alias`:
  ```
  let dmut a = copy [1, 2, 3];
  let b = a;         // OK, no alias needed; b is a read-only view of the same array
  a[0] = 9;
  println(b);        // prints [9, 2, 3] — b is not a copy, mutation is visible through it
  ```
- **`copy` allocates a genuinely independent value**, breaking aliasing: `let dmut b = copy a;`
  gives `b` its own storage, so mutating `b` afterwards does not affect `a` (and vice versa).
  For arrays/slices this works natively. **Copying an existing class instance is spelled `dcopy`,
  not `copy`, and requires the class to implement `core::types::Copiable`
  (`fn deepCopy(self)-> dmut(typeof self);`)** — `dcopy` calls that method, and `copy
  someClassInstance` fails with "no copy exists for type ..." whether or not the trait is
  implemented. `copy` is still how objects are constructed in the first place, e.g.
  `copy TaskPool(nbThreads-> 12u64)`, `copy [1, 2, 3]`.
- **`alias`/`dmut` do not make any exclusivity guarantee** — because that isn't their job. A
  plain (non-`dmut`) parameter or binding is not a frozen snapshot; it's still a live view of
  the same GC'd memory, so it can change if *anything else* holding a `dmut` handle to that
  memory mutates it. E.g. `bar(a, alias a)` compiles and runs fine, and inside `bar` the plain
  parameter observes the mutation made through the `dmut` one, because they're the same
  underlying array. The rule to internalize: `dmut`/`alias` tell you who is *granted the
  privilege* to mutate, not whether the data is otherwise stable — if you need a value that
  genuinely won't change under you, that's what `copy` is for.
### `ref`: rebinding the caller's storage slot, vs. `dmut`/`alias` mutating its pointee

`dmut`/`alias` only grant write access *through the pointer a compound value already carries*
(an array/slice's backing buffer, a class's fields) — they never let a callee replace what the
caller's own variable is bound to. `ref` is the separate, orthogonal mechanism for that: it
passes the address of the caller's storage slot itself. Confirmed by compiling with
`-fdump-ymir` and reading the lowered `.ydump-yil` output (dumps `.ydump-decls.{1,2}`,
`.ydump-sem`, `.ydump-yil` next to the source file):

- `fn foo(ref mut x: i32) {...}` lowers `x`'s parameter type to a raw pointer (`P_8 *(i32)`),
  `x = 42` inside `foo` lowers to `*x(#1) = 42`, and a call `foo(ref a)` lowers to
  `foo(&a(#1))` — i.e. `ref` is literally pass-by-address, and scalars (`i32`, ...) can *only*
  get write-back this way, since (unlike an array/class) a scalar has no inner pointer for
  `dmut`/`alias` to grant access to. Confirmed directly: `fn foo(dmut x: i32)` is rejected
  outright with "a parameter cannot be mutable, if it is not a reference or does not borrow
  mutable data" — that's the compiler's own description of the two mechanisms.
- Just like `alias`, a **mutable `ref` requires the explicit `ref` keyword at the call site**:
  `foo(a)` against a `ref mut x: i32` parameter fails ("cannot pass value of type mut i32 as
  ref"); `foo(ref a)` is required. And just like `alias`, **the argument must already be a
  mutable (`dmut`) lvalue** — `foo(ref a)` where `a` is plain `let a = 1;` fails with "left
  operand of type i32 is immutable".
- A **read-only `ref x: i32` (no `mut`) needs no `ref` at the call site** — `foo(a)` compiles,
  and the YIL dump shows the compiler silently inserts the address-of (`&a(#1)`) for you. Same
  pattern as `dmut`→plain narrowing being implicit: no `ref`/`alias` keyword is required unless
  the operation would hand out new write privilege.
- **`ref` and `dmut`/`alias` compose on compound types, and this is where the difference between
  "mutate the pointee" and "rebind the slot" becomes concrete:**
  ```
  fn mutateContents (dmut x : [i32]) { x[0] = 9; }         // x is a local copy of the slice
                                                              // header (len, ptr); x[0]=9 writes
                                                              // through the shared ptr
  fn reseat         (ref dmut x : [i32]) { x = copy [9, 9, 9]; }  // x is a pointer to the
                                                                    // caller's own slice-header
                                                                    // slot; assigning x replaces
                                                                    // what the caller's variable
                                                                    // itself points to
  let dmut a = copy [1, 2, 3];
  mutateContents (alias a);       // a is now [9, 2, 3]  — same backing array, contents changed
  reseat (ref a);                 // a is now [9, 9, 9]  — a's slice header was replaced outright
  ```
  Without `ref`, reassigning the parameter inside the callee (`x = copy [...]`) only rebinds the
  callee's local copy of the slice header and is invisible to the caller — `alias` alone can
  never do what `ref` does here.

- Heap-allocated values (`copy [...]`, `copy SomeClass(...)`) are GC-managed, so returning an
  `alias` of a local out of a function is safe and does not dangle — the GC keeps the backing
  storage alive as long as any handle (aliased or not) references it.

## Build / run / test

Build system is `gyllir` (`gyllir.toml` in this folder, a path target of the root `gyllir.toml`:
`gyllir build midgard.<target>` from the root), driven by targets that each invoke the
Ymir compiler, looked up as `gyc` on `PATH` (`compiler = "gyc"` in `gyllir.toml`). CMake
(`CMakeLists.txt`) has been removed — do not reintroduce a `.build/`/`cmake ..`/`make` flow.

The tree targets the gyc named by `YMIR_BOOTSTRAP_VERSION` in `YMIR_VERSION`, which may not be
released yet; an older gyc on `PATH` is not expected to compile it (1.5.3, for instance, lacks the
`__key` macro rule `std::config::json` uses and still emits the slice ABI of parameterized tests).
Until that release is installed, build with the in-development compiler: edit `compiler` in
`gyllir.toml` to an absolute path (`compiler = "/home/emile/ymir/gcc/gcc-install/bin/gyc"`), and
**`gyllir clean` first**: `.target/` is keyed by target and build kind only, never by compiler,
so switching without a clean relinks objects the other compiler produced. gyllir has no env-var or
`--compiler` override — the toml key is the only knob. Keep gyc's unused-import check,
`Warning[E3038] : no symbol is resolved through the use of ...`, at zero.
Note that it only credits a `use` when a symbol is reached through the *shortened* path, so
`use std::env;` pairs with `setVar(...)`, not with `std::env::setVar(...)`.

Two separate versions live at the repo root, and mixing them up is the classic bug here:

- `gyllir.toml`'s top-level `version` — midgard's own release (also the git tag each release is
  cut under), and the version `install` derives `MIDGARD_SHORT_VERSION` (major.minor, e.g. `1.2`)
  from for the install include dir below. It has to be this one: `gyc` resolves
  `include/ymir/<ver>` from the midgard release *it* was built against. It is the only copy (the
  old root `VERSION` file is gone); read it with `.github/scripts/midgard-version.sh`.
- `YMIR_VERSION` (`YMIR_BOOTSTRAP_VERSION`/`GYLLIR_VERSION`/`GCC_VERSION`) — the gyc/gyllir release
  this library is *built with*, used to fetch those compilers' `.deb`s in CI/the `Dockerfile`. It
  runs ahead of midgard's version and must never leak into an artifact name.

- Build: `gyllir build`. Builds every target in `gyllir.toml` in dependency order: `gymidgard_debug`
  and `gymidgard_release` (compile `midgard/__lib__.yr`), `gymidgard_debug_unit` (same, with
  `-funittest`), `gymidgard_tests` (compiles `test-rt/__lib__.yr`) — each bundling the C sources
  under `rt/*.c` (`c-sources` in its `gyllir.toml` target) alongside its own `.yr` object code —
  then `midgard_tests`, the compiled test binary, linked against `gymidgard_debug_unit` and
  `gymidgard_tests`. Intermediate objects land under `.target/`; the final artifacts
  (`libgymidgard_debug.a`, `libgymidgard_release.a`, `libgymidgard_tests.a`, `libgymidgard_debug_unit.a`,
  `midgard_tests`) are copied to the repo root — unversioned names, unlike the old CMake
  `gymidgard-*_<midgardShortVersion>` scheme.
- The optimization of the libraries is in their flags, Ymir and C alike: `-O3` for
  `gymidgard_release`, `-O1 -g` for `gymidgard_debug`. The `Dockerfile` and the preview build
  `gymidgard_release` (and `gymidgard_wasm_release`) with `--release`, gyllir then compiling the YIL
  of every module in one brokkr: without it, it compiles blocks of modules apart, with `-g`, and a
  call from a block to another is never inlined.
- Run tests: `./midgard_tests` (add `-f <pattern>` to filter, `-sf` to stop on first failure,
  `--resume` to re-run only previously-failed tests, `-cov` for a coverage report, `-ct` for a
  call-tree report, `-m` to list each file's uncovered lines under the coverage report, `-d` to
  list the slowest tests once the run is over, `-l` to list the tests `-f`/`--resume`
  select without running them, `-j N` to run on N worker threads, `-s` to print the tests'
  output as they run instead of capturing it, `--cases N`/`--seed S` to set how a domain too
  large to run point by point is sampled — see
  `test-rt/utils/args.yr`). `-f` is **not** a substring match: the pattern is a `::`-separated
  path of glob segments (`*` the only wildcard, matched within one segment), and it must have
  exactly as many segments as the test name. So `-f rand` selects nothing, `-f "rand::*"` runs
  that module, and a test one level deeper needs the matching depth — `-f "algorithm::*"` selects
  nothing while `-f "algorithm::*::*"` or `-f "algorithm::sorting::*"` works. `-f` can be
  repeated, a test running (once) when it passes any of the patterns: `-f "algorithm::*" -f
  "algorithm::*::*"` reaches both depths. `-l` lists what the patterns select without running it
  (`test-rt/utils/filters.yr`).
- `sudo ./install` copies `midgard/**/*.yr` into `/usr/include/ymir/<midgardShortVersion>` and the
  `gyc` internal include dir (version component from `gyllir.toml`, GCC major from `YMIR_VERSION`).
  There is currently no equivalent step for installing the built static libs system-wide (the old
  `sudo make install` rule went away with `CMakeLists.txt`) — copy `libgymidgard_*.a` to
  `/usr/lib/` by hand if you need that, until this is scripted.
- `./.ymir_test_success` (repo root, not `.build/`) caches per-test pass/fail state, consumed by
  `--resume`.
- `dev/check-examples.sh` compiles the code examples of the doc comments (`-j N` for parallelism,
  `-f SUBSTR` to restrict to source paths matching `SUBSTR`, `-t TRIPLE` to compile for a target,
  `-k` to keep the generated files, `-v` for the full compiler output of a failure). It runs as its
  own CI job — see "Doc example checking" below.
- The `*_wasm_*` targets build midgard and its tests for `wasm32-wasip1`, with the clang of the
  wasi-sdk brokkr finds through `WASI_SDK_PATH`. gyllir archives with the `ar` of the `PATH` and merges
  the objects of a target with its `ld -r`, so the build needs a `PATH` where they are the `llvm-ar` and
  the `wasm-ld` of the sdk (`ld` a script running it, lld picking its flavor from its name): ymir-dev's
  `uv run preview --wasm` does it. The test binary runs under
  `wasmtime run -W exceptions=y -W max-wasm-stack=4194304 --dir .::. --dir /tmp::/tmp midgard_wasm_tests`.

### The ymir-dev workspace (`../..`)

This checkout is `repos/midgard` of the ymir-dev workspace (`/home/emile/ymir/ymir-dev`, a git
repository of its own, see its `README.md`). It clones gymir, bootstrap, midgard and gcc under
`repos/` and builds a preview gyc from them into `target/`, midgard included:

- `uv run preview` (from `../..`) rebuilds the preview from whatever the repos have checked out,
  uncommitted changes included. It is incremental, but still minutes long.
- `ymirc` (`~/.local/bin/ymirc`) is that preview gyc (`target/bin/gyc -iprefix target`), so it
  sees the midgard of the last `preview`, not the working tree. To compile against the working tree
  without a new preview, pass `-nostdinc -I <this repo>/midgard` (enough for template code, which
  is compiled into the user's program; a change to non-template code needs the rebuilt lib).
- To build this repo with it, set `compiler = "/home/emile/.local/bin/ymirc"` in `gyllir.toml`
  after a `gyllir clean`, and restore it before committing. `GYC=ymirc dev/check-examples.sh`
  checks the doc examples with it.
- `../../tests/<suite>/<name>.yr` are execution tests of the preview gyc, compiled and run by
  `uv run tests [filter] [--update]` against `<name>.out` (and `.status`, `.stderr`, `.in`,
  `.flags`). A midgard feature visible to user programs gets its case there too, committed in
  ymir-dev, after a `preview` that includes it.
- `../bootstrap/test_resources/<topic>/` (the compiler's test cases, each opening with a comment on
  what it checks) is the quickest reference on what a language feature allows, e.g. `type_union/`.

## Architecture

### `midgard/` — the library itself

Three top-level modules declared in `midgard/__lib__.yr`:

- `std` (`midgard/std.yr`): general-purpose stdlib — `algorithm`, `any`, `box`, `char`,
  `collection`, `concurrency`, `config`, `conv`, `env`, `format`, `fs`, `io`, `log`, `math`, `net`, `pack`,
  `rand`, `stream`, `syntax`, `time`, `traits`, `unit`, `uuid`. `std::log` is the logging
  facility: library code reports through a named `Logger` rather than `println`, so the
  application picks the level and sinks. `std::concurrency::reactor` is the leaf side of async IO:
  one thread per process calls the waker of an async once its fd is ready (`register`, one-shot,
  and the leaves `Readable`/`Writable`); an fd is deregistered before it is closed, which the `dispose`
  of the pipes and sockets does. The `Reactor` keeps the wakers and the generations, and polls through the
  `Poller` of its system: `reactor/epoll.yr` (an eventfd waking it) on Linux, `reactor/kqueue.yr` (an
  `EVFILT_USER` waking it, one `EV_DISPATCH` filter per direction, closing an fd dropping its filters, which
  `arm` finds missing) on macOS, both modules attached and each empty on the other system. A pipe holds its fd in a `Descriptor`, which its leaves register under its
  lock and `take` empties under the same lock before deregistering, so that an async woken by a `dispose` on
  another thread cannot register the fd again before it is closed (MID-196). The pipes (`IPipe`/`OPipe`) and `SubProcess` read, write and wait as asyncs
  over it (`wait` awaits a descriptor readable once the child exits, `_yrt_pidfd_open`: a pidfd on Linux, a kqueue watching
  `EVFILT_PROC`/`NOTE_EXIT` on macOS, which the reactor reads as any fd); their blocking forms carry a `Blocking` suffix and wait with
  `poll` on `EAGAIN`, so they block on a non-blocking pipe too. `TcpStream` sends and receives the same way
  (`MSG_DONTWAIT` on a socket left blocking, the timeouts applying to the blocking forms only), and `TcpListener`
  accepts on a non-blocking socket. The reactor keeps one waker per fd and direction, so one async at a time
  awaits a given socket for reading (a single async `accept` per listener). A socket is marked closed and shut
  down before its deregistration, so that an async registering it in between is woken at once. gyc does not pack a `@packed` record (`::size` says 12, the layout is
  16, YMI-334), so `etc::c::poll::epoll_data_t` holds no 8-aligned member, keeping glibc's packed
  `epoll_event` at 12 bytes: its 64 bits are `words`, two `u32`.
  `std::fs::File` owns a `FileHandle`, the class async code holds: its async reads and writes run their
  `Blocking` form on a thread of their own (epoll refuses regular files, kqueue reports them always ready), and `close` marks it closed at once,
  the stream being closed by the last operation in flight.
  `std::collection` adds no slice or map type: its `slice`
  and `map` modules are functions over the builtin ones (a set is `[K => ()]`), next to `Ring`,
  `PriorityQueue` and the AVL-backed `OrderedMap`/`OrderedSet`. Shortening a slice
  (`_yrt_truncate_slice`) gives the room back to its block, so it takes `[mut T]` only. `std::pack` packs values into bytes and rebuilds them
  (classes and records opt in with `#[packable]`, a field left out tagged `#[nopack]`); its generic code splits enums off in one entry
  point per operation (`write`, `read`, `schema`, `minWire`), because a pattern like
  `{T of [U], U}` also matches an enum through its proxy type. A packet is a payload inside an
  envelope (`Header`); `Signer` tags it with HMAC-SHA-256, and `Verifier` checks the tag and the
  sequence number before any of the payload is read. Whether
  a packet must be signed is the receiver's choice, never a header flag.
- `core` (`midgard/core.yr`): language-support types — `atom`, `exception`, `concurrency`,
  `math`, `nidhogg`, `types`, `reflect`, `unittest`. `core::unittest::points` walks the domain of
  a unit test whose parameters range over intervals (`p: T in lo .. hi`, which ymirc compiles to a
  call to it): every point up to its limit, a sample past it, its boundaries first. Asked by the
  runner (`reduce`, `setFailed`, `takeReduction`), it replays the first failing point of a sample
  and yields the smaller ones its `Reducer` tries, a parameter at a time, halving its distance to
  0 or to its lower bound, the later bounds recomputed.
  The runner (`test-rt/utils/goals.yr`) also records the goals the compiler left unknown that each
  test over intervals reaches (`_yrt_unittest_reach_goal`), and writes those of the tests that passed
  with every case run into `.ymir_tested_goals`, which `gyllir verify` reads to ask no test for them.
  `core::exception::Exception` is the root of the exception
  hierarchy; in `DEBUG_LIB` builds it captures a stack trace at construction. `core::nidhogg` is
  the garbage collector (see below).
- `etc` (`midgard/etc.yr`): externals — `etc::c` (raw C bindings) and `etc::runtime::*`
  (`dwarf`, `elf`, `env`, `errno`, `exception`, `files`, `gc`, `macho`, `memory`, `threads` — thin
  Ymir wrappers around `rt/`), and `etc::dl`: `SharedLibrary` opens a shared library at run time
  (`dlopen`, `RTLD_NOW`) and looks up an `extern (C)` function as a typed function pointer
  (`symbol!{fn (...)-> R}`). A library loaded later needs nothing more from the runtime: its
  `.init_array` (tag registrations) runs at open, the collector re-reads the writable segments and
  the TLS modules of every loaded object each cycle, and `close` collects before `dlclose` so the finalizers of its
  unreachable objects run while its code is mapped. Its objects still alive at close are not.
  `etc::c` and `etc::runtime::errno` bind glibc on x86_64, and under `#if OSX` (set by brokkr for an
  Apple triple) the layouts and values of macOS: a record or a constant that differs is declared once
  per system (`sockaddr` leads with `sin_len`, `addrinfo` swaps `ai_addr` and `ai_canonname`, the errno,
  signal, socket and EAI values), and a function libSystem lacks is written in Ymir (`htons`,
  `getrandom` over `getentropy`). `brokkr --target aarch64-apple-darwin --fsyntax-only` checks that side.
  Under `#if WASI` (brokkr's `--target wasm32-wasip1`) they bind the libc of WASI, its errno values,
  `dirent`, its `DT_` values and the `tm` whose `tm_gmtoff` is a `long` (an `isize`), `getrandom` over
  `getentropy`, and the rt writes the `mkdtemp` it lacks. What WASI lacks is put out with `#if !WASI`,
  the body of the module emptied so that a use fails to compile: `std::net`, `SubProcess`, the pipes
  of `core::concurrency`, the reactor, `etc::dl`, the signals, `lockf`, the network interfaces of
  `std::env`; what creates a thread with `#if !NO_THREADS` (set for a target without threads): `TaskPool`,
  the async reads and writes of `FileHandle`. Their tests are put out the same way, and a
  doc example using them names the condition on its fence (see "Doc example checking").
  `delay` keeps its timer thread only with threads: under `NO_THREADS` its deadlines are served by the
  run of an async (`_yrt_async_run`), which, while pending and not woken, calls the idle function of
  `_yrt_async_set_idle` that sleeps until the next deadline and fires it. On WebAssembly a pending run
  with nothing left to wait for is a deadlock, which panics. Without `TaskPool`, several asyncs run at once
  through `gather` (`std::concurrency::gathering`): it polls its asyncs and futures of `void` in turns, and
  calls no waker when all are pending, so that the run goes idle and serves their deadlines.
  A frame of a stack trace (resolved only when the program is built with `-g`) takes its function from
  `__ELF_LOADER__` and its file and line from `__DWARF_LOADER__`: the ELF of the image and its DWARF on
  Linux; on macOS the Mach-O symbol table of the image (`etc::runtime::macho`, slid as dyld loaded it) and
  the DWARF of its dSYM, `<image>.dSYM/Contents/Resources/DWARF/<name>`, which brokkr makes with `dsymutil`
  when it links with `-g`, read only if it carries the uuid of the image. The objects of the debug map are
  not read: brokkr removes them once linked. With no symbol, the frame takes the name `dladdr` gives.
  libdwarf (Homebrew `dwarfutils`) reads the dSYM, so it stays a dependency on macOS.

### `rt/` — the C runtime

Backs the language runtime independent of Ymir compilation: `rt/memory` (allocation,
class/type info, printing), `rt/nidhogg` (the C shim of the collector), `rt/except` (exception raising, stack unwinding, DWARF-based
stacktraces), `rt/concurrency` (threads, futures), `rt/utils` (demangling, env, errno, files,
math, string helpers), `rt/run.c` (process entry glue). Built once as `libruntime.a` and also
folded into both `gymidgard-*` static libs.

**Every external symbol `rt/` defines must carry a prefix the runtime owns** — `_yrt_` for the
public C ABI (what compiled code, `etc::runtime::*` and gymir's bindings call) and `_yrt_i_` for
helpers shared between `rt/*.c` but called from nowhere else. Nothing else is available: these
objects are archived into `libgymidgard_*.a`, which is linked into every Ymir program, so a helper
named `str_create` or `installHandler` either collides with the user's own C or, through archive
link order, silently answers a call meant for theirs. `static` is not an escape hatch for most of
them — they are used across translation units — and hidden visibility does nothing in a static
archive. `.github/scripts/check-symbols.sh` (the `symbols` CI job) runs `nm -g --defined-only` over
every archive and fails on anything outside `_yrt_*`, `_Y*`, `__*`, `DW.ref.*`, `main` and the head of the shadow
stack of WebAssembly, `llvm_gc_root_chain`; run it
after touching `rt/`. MID-62 is what it exists to prevent: YMI-141 dropped the `_yrt_` prefix from
76 helpers it took to be internal, one of which (`_yrt_exc_init`) gymir's
`binding/binding/parser.yr` actually calls, and the breakage shipped in a patch release as a bare
link failure. **A rename inside `_yrt_*` is an ABI change** — it belongs in a minor release with a
release note, and anything gymir calls has to be changed there in the same breath.

### `core::nidhogg` — the garbage collector

Níðhöggr replaced Boehm: a concurrent, non-moving tri-color mark and sweep collector, close to
Go's, that never stops all the threads at once. It marks while the program runs, interrupts a few
threads at a time through a handshake (`SIGPWR`, `SIGURG` on macOS: the thread does the task of the round itself in
the handler, `doTask`, copying its stack, registers, TLS blocks and grey objects into a record of the
copies the collector scans once the round let the threads go, or handing the spans of its cache back,
and goes on; the stack from the interrupted stack pointer less the red zone, the registers from the
context of the signal (`_yrt_i_nh_save_regs`), never the frame of the signal itself, whose parts the
kernel does not write hold stale words of older frames (MID-192); it parks on a futex (the `__ulock` calls on macOS) for the collector to do it only when the copies, 64MiB reserved, have no
room for it; a thread local stores no barrier, so its TLS blocks go with its stack: the static one of
the executable, and those of the shared objects, read from glibc's dynamic thread vector through
the thread pointer (`_yrt_i_nh_dynamic_tls`, x86_64 only) for the modules `_yrt_i_nh_data_segments`
lists at every cycle (on macOS, where dyld allocates the block of every image on demand, the static
one included, from the slot of the pthread key of each image in the thread specific data, whose base
is the thread pointer `TPIDRRO_EL0`); a thread caught in a barrier or an assist does it once it is done, from `leaveBusy`; a
round signals `WINDOW` threads ahead and serves them in the order they park, since a thread in a
barrier can wait for a lock a parked one holds). A pause is therefore the time a thread takes to
copy its own stack, microseconds, not the time the collector takes to get a processor. It relies
on the write barrier the compiler makes every store of a pointer out of a frame go through
(`_yrt_nh_store_ptr`, `_yrt_nh_store` for an aggregate): it tests `_yrt_nh_marking`, shades both
the overwritten and the stored pointer, and stores while the thread is busy, so that no handshake
falls between the test and the store. `busy` is a thread local of the shim, read only by the thread
and its handler (no fence); `quiesce` waits for the barriers with a `ROUND_ACK` round.
`_yrt_nh_wb` and `_yrt_nh_wb_range` remain for code testing the flag itself, which leaves that gap.
Stacks, registers and objects are scanned conservatively, interior pointers included.

- `doc/nidhogg.md` is the proof that it never frees a reachable object, step by step against the
  functions it relies on: a change to the barriers, the handshakes, the allocation or the sweep
  has to keep the lemma that names it true, or say which one it breaks. It assumes the program
  has no data race on a pointer field (A6). Its §8 is the gap of a store testing the flag before
  calling the barrier, which the stores through `_yrt_nh_store_ptr` close. `formal/Nidhogg.tla`
  models the same algorithm for TLC (`java -cp tla2tools.jar tlc2.TLC -config formal/Small2T.cfg
  formal/Nidhogg.tla`). A change to the protocol goes into the model too: the passing
  configurations must still pass, and each failing one must still fail.
- It is written in Ymir, every function `@nogc` (no barrier, no coverage hook, no GC allocation,
  no call to a non-`@nogc` function — the frontend checks it), its memory coming from `calloc` and
  `mmap`; `rt/nidhogg/shim.c` holds only what Ymir cannot express (atomics, locks, the signal
  handler, threads, `dl_iterate_phdr` or the images of dyld on macOS, and the stores through the barrier, built on its thread
  locals and inlined there, since a call per store of a pointer is what they cost). Building midgard therefore needs a `gyc` that knows
  `@nogc` and emits the barriers (YMI-269).
- A slice whose elements hold no pointer is allocated where the collector never scans it
  (`NH_NOSCAN`): ymirc lowers its allocations, copies, concatenations and appends to the `_noscan`
  variants of the slice functions of `rt/memory/alloc.c`, `allocArray!T` tests
  `__pragma!has_pointers (T)`, the byte strings of the rt call the variants, and a block grown,
  reserved or shrunk keeps the flag of the old one (`_yrt_nh_noscan`). An address held only as an
  integer keeps nothing alive, as a store of one takes no barrier anyway.
- C code storing a pointer into collected memory goes through the barrier too: the helpers of
  `rt/utils/gc.h` (`_yrt_i_gc_store`, `_yrt_i_gc_store_ptr`, `_yrt_i_gc_clear`, calling the stores
  of the shim, and
  `_yrt_i_gc_copy_new` to copy into a fresh block). A plain store of a pointer into a collected
  object can free what it points to; memory out of the collector holding collected pointers is
  registered as a root (`_yrt_nh_add_roots`, as the exception headers are).
- A thread the runtime creates registers before any Ymir code runs on it (`_yrt_i_thread_create`).
- The pacing is Go's: a cycle starts at its trigger, the goal (`GOGC` percent past what the last
  marking found reachable) minus the growth of the heap during the last marking, so that the
  marking ends at the goal (`triggerOf`). Each 64KiB a thread allocates during a marking adds to its
  debt the scan work they call for, the work the marking expects left (what the last one scanned)
  over the heap left before the goal (`assistRatio`); it pays it from the credit the collector
  earns scanning (`publishWork`), then by scanning grey buffers itself (`assist`), the collector
  handing it part of its mark stack when `work` is empty. No thread assists before the `ROUND_ACK`
  round ended (`assisting`): an object it scanned then could take, without a barrier, the store of
  a thread that read the flag at 0 (`formal/AssistEarly.cfg`). A thread still owing more than
  `DEBT_MAX` once the heap is past the goal (the expected work counts the objects holding no
  pointer, an overestimate), or allocating past the hard limit (the goal plus as much again) while
  a cycle runs, waits in `pace`, out of the allocation: what is allocated during a marking is black, nothing else
  bounds a thread allocating faster than the collector marks.
- `NIDHOGG_MEMLIMIT` (bytes, or with a `K`/`M`/`G`/`T` suffix, `iB` optional) lowers the goal to
  15/16 of the limit and the hard limit to the limit, never closer to the live heap than 1MiB or a
  sixteenth of it (`limits`): a live heap past the limit makes the cycles run back to back, not
  fail. The pages a span frees stay mapped and dirty, unless a limit has them given back at once: a
  large object reusing them zeroes them, out of the heap lock, a small object being zeroed anyway,
  so that a program allocating a large object at each step does not page fault on every page of it.
  At the end of a cycle, a chunk left entirely free by two cycles in a row is unmapped while the
  chunks left hold the goal and the most pages the heap used during the last two windows of 16
  cycles (the garbage of a cycle takes them again, a peak coming back every few cycles), and any
  entirely free one while the heap maps more than the limit; then a dirty free run of 8 pages or
  more, free for two cycles, is given back to the system while the heap holds more than that. A cycle a thread asked for (`_yrt_gc_collect`), a cycle under a
  limit, and the collector once idle for 100ms give back every free chunk and run past the goal at
  once (`releaseChunks`, after the sweep, under the heap lock: Lemma 7 of `doc/nidhogg.md`;
  `releaseZeroed`: `MADV_DONTNEED` on Linux, a new `MAP_FIXED` mapping on macOS, whose
  `MADV_DONTNEED` keeps the content, and whose pages are 16KiB, twice the ones of the heap).
- On WebAssembly (`#if WebAssembly`, wasm32-wasi, brokkr's `--target wasm32-wasip1`) a program has one
  thread and nidhogg collects with it stopped: `rt/nidhogg/wasm.c` replaces the threaded parts of the
  shim (no lock, no handshake signal, no thread of the collector, stores through the barrier that just
  store), a cycle runs before an allocation once the heap reached its trigger (`collectIfDue`) or in
  `_yrt_nh_collect`, a round works on the calling thread (`roundAlone`), and the finalizers run after
  the cycle (`runFinalizers`). The roots of the stack are the shadow stack brokkr links from
  `llvm_gc_root_chain` and the frames in the linear memory (`scanAlone`), the data segment those
  of `__global_base` to `__data_end`. The words are `WORD` (`usize::size`) bytes, the page map two levels
  for 32 bits, the chunks from `aligned_alloc` and never given back. The rt passes what Ymir types `usize`
  as `size_t` and `uintptr_t`, never `uint64_t`, which a wasm call traps on; threads and futures
  are refused with a panic, `fork` fails with `ENOSYS`, the stack traces are empty.
- The segfault handler leaves the faulty thread out of the collector (`_yrt_nh_crash`: it
  allocates from `calloc` and never parks, the fault may have left a lock of the collector held)
  and aborts anyway after 5 seconds (`alarm`), if the trace cannot be resolved.
- The mark stack (64Mi entries reserved) never aborts the process when full: `markPush` leaves the
  object marked and sets `markOverflow`, and `drainStack` then rescans every marked object of the
  heap (`rescan`).
- `NIDHOGG_GOGC` (heap growth before the next cycle, 100 by default), `NIDHOGG_STATS=1` (cycles,
  allocations, peak, collector time, the longest per-thread pause, from the handshake to the
  release, with what it was made of, the average one, the longest time a handshake signal took to
  reach a thread, not a pause, the rescans of the heap, the bytes the assists scanned, the grey
  buffers the collector handed them, and the chunks unmapped, at exit; `NIDHOGG_STATS=2` adds a
  line per cycle: its number, the bytes it found reachable, the ones it freed and the next goal,
  `printCycle`), `NIDHOGG_MARK_STACK=N` (a mark
  stack of N entries, to exercise its rescans) and `NIDHOGG_VERIFY=1` (after each mark, every thread
  parked at once, aborts if a marked object, root or data segment points into an unmarked object —
  the stacks are not checked, their stale words would be false positives) are read at the first
  allocation. The `nidhogg verify` CI job runs the suite under
  `NIDHOGG_VERIFY=1 NIDHOGG_GOGC=10`.
- The verification cannot see a corrupted heap (a span used twice, a page map naming the wrong
  span), nor a pointer held by a stack only: the stress tests of the collector are the
  `tests/nidhogg/` cases of the ymir-dev workspace (`uv run tests nidhogg`), threads moving
  pointers, growing slices and maps, large objects, finalizers, forks and short-lived threads, a
  heap given back to the system (`release`) and one held under `NIDHOGG_MEMLIMIT` (`memlimit`),
  each run again at `NIDHOGG_GOGC=1` and under the verification (their `.env`).
- `etc::runtime::gc` exposes `_yrt_gc_collect` (a whole cycle, waited for),
  `_yrt_gc_wait_finalizers`, `_yrt_gc_allocated_bytes` (every byte allocated so far, the
  threads' unflushed batches included, exact while no other thread allocates) and
  `_yrt_gc_live_bytes` (`heapMarked`, what the last completed cycle found reachable: read after
  `_yrt_gc_collect` at each repetition of an action, it grows if the action leaks reachable
  objects); finalizers run unordered on a thread of their own, and once more at exit.

### `tests/` — the test suite

Mirrors the `std`/`core` layout (`tests/algorithm/`, `tests/fs/`, `tests/concurrency/`, ...).
Each file uses `__test { ... }` blocks with `assert(...)`; there's no separate golden-file
comparison like the compiler frontend's test suite — assertions are the pass/fail signal.
`tests/__lib__.yr` is the aggregate root compiled into `midgard_tests`.

### `test-rt/` — the test runner and coverage system

`test-rt/__lib__.yr` wires the `_yrt_register_unittest_impl` /
`_yrt_register_parameterized_unittest_impl` / `_yrt_run_unittests_impl` extern hooks (called by
compiler-generated `__test` glue) into `utils::runner::UnittestLauncher`, and wires
`_yrt_unittest_coverage_hit_{branch,enter,exit}` into the calling thread's
`utils::coverage::tree` CoverageTree (`tree::threadTree`). The tree is per-thread because the
enter/exit stack it maintains is one thread's call stack; every tree handed out is registered in a
process-global list, and `tree::mergedTree` folds them together at store time, so what ran on a
`TaskPool` worker is not lost with the thread that ran it.

- `utils::args` — CLI parsing (`TestRunnerArgument`, built on `std::config::ArgumentParser`).
- `utils::filters` — include/exclude test-name filtering used by the runner, plus reading and
  writing the `.ymir_test_success` file behind `--resume`.
- `utils::colors` — terminal color helpers for pass/fail/coverage output.
- `utils::runner` — `UnittestLauncher`: registers tests (a parameterized `__test` as its two
  frames: a provider returning a generator of pointers to boxed parameter sets, and the test
  taking one such pointer). A parameterized test is never drained up front: `forEachCase`
  resumes its generator (`_yrt_next_parameter_set` in `test-rt/run.c`) while the run goes on,
  names the k-th yielded set `module::test[k]`, and applies `-f`/`--resume` to each case as it
  comes (`TestFilters::select`) before running it or handing it to the pool. So `-l` lists such a
  test as `module::test[*]`, and `TestFilters::mayPassCaseFilters` only decides whether its
  generator is worth starting. `[k]` filters and `--resume` rely on the generator yielding the
  same sets in the same order on every run. This ABI pairs with gyc's YMI-110: a midgard and a
  gyc from different sides of it do not work together. It runs them (respecting filters,
  stop-first, resume-from-`.ymir_test_success`, and `-j`/`--jobs` parallelism across a
  `TaskPool` of worker threads), and drives coverage/call-tree reporting.
- `utils::coverage::tree` — `CoverageTree`/`CoverageInfo`: in-memory record of branch/enter/exit
  hits per function, keyed by ELF/DWARF frame info from `etc::runtime::elf`/`dwarf`.
- `utils::coverage::list` — per-function hit-list bookkeeping backing the tree.
- `utils::coverage::store` — JSON-encodes a `CoverageTree` into a `&Config`
  (`CoverageStore::toConfig`), and writes it to this process's own coverage file
  `.ymir_coverage_<pid>.json` (`CoverageStore::storePid`/`PID_FILE_PREFIX`/`PID_FILE_SUFFIX`),
  so multiple runs never clobber each other's coverage. `CoverageStore::removePidFiles` deletes
  a given list of these files. Whenever a report is printed (`-cov`/`-m`/`-ct`), the merged
  report it was computed from is also written to `.ymir_coverage.json`
  (`CoverageStore::storeReport`/`REPORT_FILE`, same format as the pid files): unlike them it
  includes the functions never entered, which only the test binary itself can list (from its own
  ELF), so it is what an external tool (`gyllir doc --coverage`) reads to match the `TOTAL:` line.
  Every run deletes it on start, so it never outlives the run that wrote it.
- `utils::coverage::load` — `CoverageLoad::listPidFiles` finds every `.ymir_coverage_*.json` in
  the cwd, `CoverageLoad::load`/`loadAll` parse one/many of them back into `&Config`.
- `utils::coverage::conv` — `CoverageConv::fromConfig(s)`/`merge`: converts the `&Config`(s)
  produced by `store`/`load` into plain `CoverageReport`/`CoverageFunctionEntry`/`CoverageCaller`/
  `CoverageCallee` records (merging several reports' hit counts/call counts together when more
  than one coverage file is loaded), so downstream code never has to touch `&Config` directly.
- `utils::coverage::format` — renders a `CoverageReport` as a human-readable report, grouped by
  file (most recent work on this repo has been here — see `git log --oneline` for the
  progression from "load/store as JSON" through "format module" to "group by files" to "convert
  Config to a plain record before formatting" to "persist/merge coverage across pid files").

### Doc example checking (`dev/check-examples.sh`), if you're extending it

Almost every public symbol carries an `@example:` doc comment, and those blocks are what the
exported HTML documentation shows, so they have to compile. `dev/extract-examples.awk` pulls every
fenced block out of every `/** ... */` comment in `midgard/**/*.yr` and writes each one as a
standalone `.yr` file under `.examples/` (gitignored), which `dev/check-examples.sh` then hands to
`gyc -fsyntax-only -funittest -nostdinc -nomidgardlib -I midgard` — the working tree, never the
installed midgard. Compiling is enough; the examples are not run, several of them open sockets,
spawn processes or write files. A doc comment ends where the lexer ends it: a `/* */` inside it
nests, a backslash escaping the character after it, so an example may open with a comment of its own.

Because an example is a fragment rather than a whole program, the extractor wraps it: top level
declarations found in the block (`use`, `fn`, `class`, `record`, ...) are hoisted out and the rest
goes into a `__test` body, which - unlike `fn main` - needs no `throws` annotation. The module the
documented symbol lives in is injected on top (walking up to the closest publicly declared parent,
since a submodule declared `mod ::stream;` is not importable on its own), plus `use std::io;` when
the block calls print/println - neither when the block imports it already. Because gyc credits a
`use` only for a symbol reached through the shortened path, an example made only of operator or
UFCS calls gets the injected module reported unused (E3038); `check-examples.sh` then drops that
line - it is marked `// injected` - and compiles the example again before calling it broken.
Everything else an example needs it must import itself, the way a reader copying it would have to.

A bare ```` ``` ```` fence (or ```` ```ymir ````/```` ```yr ````) is compiled; any other info
string is the opt-out marker for a block that is not meant to compile - a grammar in
`std/format.yr`, the internals of the private `std::syntax::tokenizer::node` module. Use
```` ```text ```` for those, and keep them rare: a skipped block is a block free to rot again.

With `-t TRIPLE` the examples are compiled for that target (`--target`), and the extractor evaluates
the `#if` of the sources against the versions brokkr sets for it (`versions_of`): an example in a part
an `#if` leaves out is skipped, and so is a block whose fence names a condition that does not hold,
```` ```ymir !WASI ```` - for the doc of a module, which comes before the `#if` emptying its body, and
the examples of a symbol kept that use one put out.

Note that `gyc` stops compiling on an unused symbol (it prints it as a `Warning`, then terminates),
so an example that declares a value it never uses does not compile for a reader either - `println`
it rather than dropping the diagnostic.

### Coverage/call-tree feature, if you're extending it

The pipeline is: `gyc`-instrumented test binary hits the three `_yrt_unittest_coverage_hit_*`
externs during execution → the calling thread's `CoverageTree` accumulates hits. At the start
of `UnittestLauncher::run`, unless `--resume` was passed, every existing `.ymir_coverage_*.json`
is deleted (`resetCoverageUnlessResuming`) so a plain run always starts from a clean slate; with
`--resume`, old files are left in place so this run's coverage adds to them instead of replacing
them. After running the tests, every thread's tree is folded into one (`tree::mergedTree`) and
written to this process's own `.ymir_coverage_<pid>.json` (`storeCoverage` →
`CoverageStore::storePid`).

The denominator is not a source scan: `CoverageConv::rootReport` walks the linked binary's ELF
symbol table for `__COI__` records — one per function the compiler instrumented — and seeds each
at zero hits, which is what makes a never-called function show up at 0%. That makes the link order
load-bearing. The compiler emits a function's `__COI__` record *and* its hit calls in the module
that declares it, but a library template re-instantiated while compiling `tests/` is emitted a
second time, hookless, in `midgard_tests.a`; both copies are weak, the linker keeps the first group
it sees, and the hookless one shadowing the instrumented one reports 0% forever however many tests
exercise it. gyllir therefore passes the dependency archives `--whole-archive` ahead of the target's
own object when `-funittest` is in play (`Gyllir/src/gyllir/repo/builder.yr`, `createLinkOptions` →
`isInstrumented`). To check a build, compare the `__COI__` symbols against the bodies that actually
call `_yrt_unittest_coverage_hit_enter` — anything in the first set and not the second is
uncoverable, and the count should be zero. If none of the tests
failed *and* `--coverage`/`--call-tree` was passed, every `.ymir_coverage_*.json` still on disk
(this run's, plus any kept from `--resume`) is loaded and merged into one `CoverageReport`
(`reportCoverage` → `CoverageLoad::listPidFiles`/`loadAll` → `CoverageConv::fromConfigs`/`merge`),
which `utils::coverage::format` prints. That flag guard is not cosmetic: the merge goes through
the slow JSON parser and costs ~35% of a plain run's wall time, and `CoverageFormat::report`
prints nothing without one of the two flags anyway. When touching this path, check
that `store`/`load`/`conv` stay in sync with `CoverageTree`'s field set and the JSON shape they
produce, that `conv`'s merge logic still dedupes by (file, func) rather than double-counting
hits/call-counts across files, and that generated/compiler-synthesized functions (e.g.
`nextCtors`, lambdas) are still filtered out where expected (see commit `54babf5`).

### Parallel test execution (`-j`/`--jobs`), if you're extending it

`UnittestLauncher::run` defaults to `-j 1` (sequential, on the main thread, via `runList`). With
`-j N` (`N > 1`) and more than one test to run, `runParallel` runs them on a
`std::concurrency::TaskPool` of N threads, in the one test process:

- The master walks the tests (`forEachCase`, resuming parameterized generators as it goes) and
  submits one task per case, closing over its `TestCase`. A worker never touches the registry: `runOne(test)` runs the test on the
  calling thread and returns a `TestOutcome`, which the task sends to a
  `std::concurrency::MailBox` and reports to the shared `utils::progress::Progress`.
- Once `pool:.join()` returns (every task has finished), the master drains that mailbox into
  `already`/`durations` (`collect`, the sequential path goes through the same mailbox), and
  everything downstream (success file, `-d`, coverage) is unchanged.
  Coverage needs no special handling: each thread fills its own `CoverageTree`, and
  `tree::mergedTree` folds them all together when the run stores its coverage.
- `--stop-first` is a shared flag: a failing task sets it, tasks not started yet skip their test,
  the ones already running finish normally.

Things that will bite you here:

- **Tests run concurrently in one address space**, so anything process-global they touch (env,
  cwd, files at fixed paths, stdout) has to be safe to share — MID-79 is the pass that made the
  runtime and the suite so. A test that creates threads must release them (`TaskPool::dispose`,
  `.value` on a `spawn`): a leaked pool stays parked in the process for
  the rest of the run.
- **A panic fails its test, a crash takes the whole run down.** `TestCase::run` runs the body in
  `catchPanic`, a panic (a violated contract, an access out of bounds) being reported, and reduced,
  as an exception is. A segfault, a stack overflow, a panic during the unwinding of another one or in
  a thread the test spawned still aborts: there is no worker process to lose.
- **SIGINT and SIGTERM keep a handler of the runner** (`test-rt/run.c`) that does what `SIG_DFL`
  does: SDL and the like install theirs only over `SIG_DFL`, turning Ctrl+C into a quit event no
  test polls, and the run went on with gyllir gone (MID-189). Don't remove it as a no-op.
- **Stack trace resolution is serialized** (`__YRT_STACK_TRACE_MUTEX__` in
  `rt/except/stacktrace.c`, around the shared `__ELF_LOADER__`/`__DWARF_LOADER__`). The DWARF
  loader keeps its parsed compile units for the whole process — loading one sorts its line table
  under coverage hooks, and costs seconds. The tests formatting exceptions (`errors::*`,
  `config::args::errorsToStream`, ...) queue on that lock and dominate a `-j 8` run's tail.

What a test prints is captured, unless `-s` is passed: `runOne` wraps it in
`_yrt_capture_begin`/`_yrt_capture_end` (`rt/memory/capture.c`), which swap the stream
`_yrt_stdout()`/`_yrt_stderr()` return *for the calling thread* — `std::io` and `rt/memory/print.c`
write through those, never through `stdout`/`stderr` directly. A thread created while a capture is
active inherits it (`rt/concurrency/thread.c`), so a test's `spawn`/`TaskPool` are captured
with it. Not captured: child processes (they inherit fd 1/2) and raw C writes to `stdout`. The
output of a passing test is dropped; failures, with their error and output, are only printed once
every test completed (`reportFailures`), under the progress bar. During the run, stdout carries
`utils::progress` alone: on a terminal a line per worker (its test and how long it has been running)
above the bar, redrawn every 100ms by a thread of its own, a line every 10% otherwise. The runner logs through
`std::log` as `test-rt::runner` (`run`/`passed`/`failed` at `DEBUG`, shown with `-s`), and `run`
points the process's sinks at stdout — a test that wants to capture logs adds a `StringSink` and
removes it, it never replaces the sinks.

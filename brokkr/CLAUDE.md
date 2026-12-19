# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this
repository.

## What this is

`brokkr`, the LLVM back end of Ymir, written in Ymir on top of the `ymirc` frontend library (the
`brokkr` target of the root `gyllir.toml` links its `ymirc` path target, the package `../ymirc/`). It lowers the YIL `ymirc`
produces into LLVM IR through the LLVM C API (`src/brokkr/llvm.yr`), as gymir
(`../gymir/binding/binding/generator/visitor.yr`) lowers it into GCC trees: that visitor is the
reference for what each YIL node means. See `README.md` for the build.

## Issue tracking (Plane)

Project **YMI** of the repository (see the root `CLAUDE.md`), module `brokkr`. The open items of
the former Bifrost project (`BIFRO`) moved there; a `BIFRO-` key of an older commit or PR names
the cancelled original, whose comment gives its `YMI-` key.

## Pull request titles

As for the whole repository: `[YMI-XXX][kind] Log`, see the root `CLAUDE.md`.

## Policy

Code layout:
- one class (or record) per file
- a package (`codegen`, `driver`) declares its modules private (`mod ::x;`) and exports through
  `pub def X: x::X;` in its root module only what other packages or the tests use; its modules see
  those aliases without importing one another for them
- `main.yr` only creates the `BrokkrManager` of the command line and runs it, as gyllir does; the manager only
  dispatches on the `BrokkrAction` of its `BrokkrOptions`, to one record per job (`ModuleCompiler`,
  `LibraryWriter`, `CRunner`), as `GyllirManager` does to its `Repo*` records

Concise comments:
- only describe what the functions do, not what the current work is adding
- don't write comments inside code unless absolutely necessary for understanding
- a comment of more than 3 lines is generally too verbose

Commits:
- split work in logical commits
- rewrite history when a new commit modifies something introduced by another commit of the same
  branch
- tests don't need to pass, nor the code to compile, between commits, as long as the last commit
  of the branch compiles and its tests succeed
- commit messages are one line long
- don't add co-authors

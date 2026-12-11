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

Project **Bifrost** (key `BIFRO`), workspace `ymir-bootstrap`. Use the plane MCP tools.

## Pull request titles

PR titles must read `[BIFRO-XXX][kind] Log`, `[kind]` being optional. The Plane sync
(`.github/workflows/plane-sync.yml`) attaches a PR to the work item of the leading `[BIFRO-XXX]`
tag of its title, and of nothing else: a PR without it is never mirrored onto Plane.

## Policy

Code layout:
- one class (or record) per file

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

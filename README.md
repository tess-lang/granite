# `granite` — Standalone Self-Hosted SSA Compiler Backend

`granite` is a standalone, reusable, C11/C++17-bindable SSA IR, mid-end optimizer, Braun-Hack SSA register allocator, native machine code generator (`x86_64` and `aarch64`), and object file emitter (`ELF64`, `Mach-O 64`, `COFF/PE64`) written in freestanding Tess on top of [`mica`](https://github.com/tess-lang/mica).

## Documentation

- **[Tess Usage Guide](docs/tess-usage.md)** — adding `granite` to `package.tess`, building SSA modules, C-ABI aggregates, optimizing, and compiling to native object files on `native` and `wasm32`.
- **[C / C++ Usage Guide](docs/c-usage.md)** — building and linking `libgranite` (`.a`/`.so`/`.dylib`/`.lib`) + `granite.h` (`gr_*` / `Gr*` / `GR_*`), full C11 examples, target/object matrix, and ownership rules.

## Build & Verify

```sh
tess build              # Build libgranite + granite.h and run native, wasm32, C11/C++17, and fmt-check suites
tess build libs         # Emit tess-out/lib/libgranite.{a,so} and tess-out/include/granite.h
tess build test-native  # Run Tess unit & property tests natively
tess build test-wasm    # Run the same tests on wasm32 (freestanding verification)
tess build test-c       # Verify granite.h hygiene and run strict C11/C++17 consumer tests
```

## Architecture

- `src/target.tess` — Target triples (`x86_64`/`aarch64`, `linux`/`macos`/`windows`, `small`/`pic`), calling conventions, and scalar/aggregate ABI descriptors.
- `src/ir/` — Block-parameter SSA IR (`Module`, `Function`, `Block`, `Inst`), ergonomic `FuncBuilder`, strict dominance/CFG/type verifier (`verify`), and deterministic lossless `.tssa` printer & parser (`format`, `parse`).
- `src/opt/` — Dominator tree & loop-depth CFG analysis (`cfg`), constant folding & algebraic simplification (`fold`), dominator-scoped GVN/CSE & DCE (`gvn`), Cytron dominance-frontier `mem2reg` (`mem2reg`), and pipeline driver (`pipeline`).
- `src/c_api.tess` — Clean C11/C++17 `libgranite` facade (`gr_*` / `Gr*` / `GR_*`) with distinct opaque handles, fixed-width enums, and capability-driven `const` qualifiers.

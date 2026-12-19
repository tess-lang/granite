# Using `granite` from Tess

`granite` is a freestanding, pure-Tess `0.2` SSA compiler backend built on `/mica/*` (`x86_64` and `aarch64`). It provides a target-independent SSA IR with block parameters, CFG/dominator analysis, pruned-SSA `mem2reg`, constant folding, dominator-scoped GVN, dead block-parameter & instruction DCE, Braun-Hack two-phase SSA register allocation, direct machine-code lowering, and relocatable object emitters for **ELF64**, **Mach-O 64**, and **COFF/PE64** (with `.eh_frame` / SEH `.pdata`+`.xdata` unwind metadata and on-demand disassembly).

Because the entire compiler core allocates exclusively in caller-provided regions `R` and performs zero OS/libc calls, it compiles and runs identically on both `native` and `wasm32` targets.

---

## 1. Adding `granite` as a Package Dependency

In your project's `package.tess`, add `granite` (which transitively pulls in `mica`):

```tess
{
    .name = "my_compiler"
    .version = "0.1.0"
    .src = "src"
    .entry = "src/main.tess"
    .target = "native"
    .deps = {
        .granite = "../granite"
        ;; Or pin from git:
        ;; .granite = { .git = "https://github.com/tess-lang/granite.git", .tag = "v0.1.0", .hash = "sha256-..." }
    }
}
```

Import sub-modules via `/granite/*`:

```tess
stgt = /granite/target
sids = /granite/ir/ids
sop = /granite/ir/op
sm = /granite/ir/module
sb = /granite/ir/builder
sver = /granite/ir/verify
sfmt = /granite/ir/format
scomp = /granite/compile
```

---

## 2. Building an SSA Module & Compiling to a Native Object File

```tess
stgt = /granite/target
sids = /granite/ir/ids
sm = /granite/ir/module
sb = /granite/ir/builder
scomp = /granite/compile

public compileAddObj = fun R: Region -> scomp/CompileOutput R
    with [/mem/ReadWrite R, /mem/Alloc R, /ctrl/Err].
        target = stgt/Target{ .arch = .x86_64, .os = .linux, .code_model = .small }
        mod = local (sm/Module R).init target
        defer mod.deinit ()

        fid = mod.addFunc "add_i64" .export_sym (stgt/defaultCallConv target)
        f = mod.getFuncPtr fid
        f.abi_params.append stgt/AbiParam{ .ty = .i64, .kind = .scalar }
        f.abi_params.append stgt/AbiParam{ .ty = .i64, .kind = .scalar }
        f.abi_ret <- stgt/AbiParam{ .ty = .i64, .kind = .scalar }

        entry = f.createBlock ()
        a = f.addBlockParam entry .i64
        b = f.addBlockParam entry .i64

        bld = local sb/Builder.init entry
        sum = bld.add f .i64 a b
        bld.ret f sum

        scomp/compileModule R @mod scomp/CompileOptions{
            .opt_level = .full
            .verify_ir = true
            .emit_disasm = true
        }
```

`CompileOutput R` contains:
- `.obj_bytes: ArrayList R U8` — deterministic relocatable ELF64 (`.o`), Mach-O 64 (`.o`), or COFF/PE64 (`.obj`) bytes ready to write to disk or pass to a linker.
- `.disasm: ArrayList R U8` — optional text disassembly rendered via `/mica/x86_64` or `/mica/aarch64` when `.emit_disasm = true`.
- `.debug_ranges: ArrayList R DebugRange` — per-variable register/spill live-range entries for source-level debug info emitters.
- `.verify_res: VerifyResult` — IR verifier status (`sver/isOk out.verify_res`).

---

## 3. C-ABI Aggregate Passing & Returning (`AggLayout`, `CallSig`)

Register aggregate layouts once on `Module`, then reference them in `AbiParam{ .ty = .ptr, .kind = .by_val, .agg_id = aid.raw () }`:

```tess
fields = local [
    stgt/AggField{ .byte_off = 0, .ty = .i64 }
    stgt/AggField{ .byte_off = 8, .ty = .i64 }
]
pair_agg = mod.addAgg 16 8 fields[0 ..< 2]
pair_param = stgt/AbiParam{ .ty = .ptr, .kind = .by_val, .agg_id = pair_agg.raw () }

sig_id = mod.addCallSig (stgt/defaultCallConv target) [pair_param][0 ..< 1] pair_param false
```

The backends automatically classify aggregates according to the target ABI:
- **SysV AMD64 (`x86_64` Linux/macOS):** Eightbyte classification into GPR/XMM register pairs (`<= 16 B`) or hidden `sret` / stack memory (`> 16 B` or unaligned).
- **Win64 (`x86_64` Windows):** Power-of-two `1/2/4/8 B` aggregates in GPRs; all other sizes via caller-allocated hidden copy / `sret` pointer, with 32-byte shadow space and SEH `.pdata`/`.xdata`.
- **AAPCS64 / Darwin AAPCS64 (`aarch64` Linux/macOS):** HFA (`1..4` homogeneous `F32`/`F64` fields) in `v0..v7`, `<= 16 B` composites in `x0..x7`, and larger aggregates indirectly (`x8` for `sret`).

---

## 4. Text IR Formatting, Parsing & Mid-End Pipeline

Round-trip textual SSA IR for tests and compiler diagnostics (`tess dump ssa` / `--emit-ssa`):

- `sfmt/formatModule mod @out` — renders deterministic canonical SSA IR text.
- `sfmt/parseModule R text` — parses canonical SSA IR text back into a `Module R`.
- `sver/verifyModule R @mod` — validates SSA dominance, types, block-parameter arities, and terminators.
- `sopt/optimizeModule R @mod .full` — runs pruned-SSA `mem2reg`, constant folding / branch simplification, dominator-scoped GVN, and dead block-parameter & instruction DCE.

---

## 5. Verification

From the `ssa/` directory:

```sh
tess build
```

This runs native + `wasm32` IR/optimizer/backend unit tests, Linux ELF64 (`small` + PIC) and Win64 COFF/SEH (under Wine) execution oracles, builds `libssa.a`/`libssa.so` + `ssa.h`, links & executes strict C11/C++17 consumers, and checks formatting (`tess fmt --check`).

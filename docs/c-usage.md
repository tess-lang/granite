# Using `libssa` from C / C++

`ssa` publishes a standalone C11/C++17-bindable compiler backend library (`libssa.a` / `libssa.so` / `libssa.dylib` / `ssa.lib`) paired with a compiler-generated header (`ssa.h`).

`ssa.h` uses typed opaque handles (`SsaModule*`, `SsaBuilder*`, `SsaBuffer*`), ABI-exact fixed-width `enum` typedefs (`SsaArch`, `SsaOs`, `SsaType`, `SsaOpcode`, `SsaOptLevel`, ...), capability-derived `const` pointers, and `extern "C"` guards for clean inclusion from both C11 and C++17.

---

## 1. Building `libssa` and `ssa.h`

From the `ssa/` directory:

```sh
tess build libs -Dmode=release-safe
```

Artifacts are emitted to:
- `tess-out/include/ssa.h`
- `tess-out/lib/libssa.a` (or `ssa.lib` on Windows)
- `tess-out/lib/libssa.so` (`.dylib` on macOS, `ssa.dll` on Windows)

---

## 2. Linking into a C11 or C++17 Project

### Static linking

```sh
cc -std=c11 -Wall -Wextra -Werror -Wpedantic \
    -I ssa/tess-out/include \
    app.c \
    ssa/tess-out/lib/libssa.a \
    -lm -lpthread -o app
```

### Shared linking (Linux / macOS)

```sh
cc -std=c11 -Wall -Wextra -Werror -Wpedantic \
    -I ssa/tess-out/include \
    app.c \
    ssa/tess-out/lib/libssa.so \
    -Wl,-rpath,ssa/tess-out/lib \
    -lm -lpthread -o app
```

### C++17

```sh
c++ -std=c++17 -Wall -Wextra -Werror \
    -I ssa/tess-out/include \
    app.cpp \
    ssa/tess-out/lib/libssa.a \
    -lm -lpthread -o app
```

---

## 3. Complete C11 Example (Build SSA → Optimize → Emit ELF64 Object & Disassembly)

```c
#include "ssa.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

int main(void) {
    SsaTarget tgt = ssa_target_make(SSA_ARCH_X86_64, SSA_OS_LINUX, SSA_CODE_MODEL_SMALL);
    SsaCallConv cc = ssa_target_default_cc(tgt);

    SsaModule* mod = ssa_module_new(tgt);
    assert(mod != NULL);

    uint32_t f0 = ssa_module_add_func(mod, "sum_n", SSA_LINKAGE_EXPORT, cc);
    SsaBuilder* b = ssa_builder_new(mod, f0);

    SsaAbiParam p_i64 = { SSA_TYPE_I64, SSA_ABI_KIND_SCALAR, 0xFFFFFFFFu };
    ssa_builder_add_abi_param(b, p_i64);
    ssa_builder_set_abi_ret(b, p_i64);

    uint32_t entry = ssa_builder_create_block(b);
    uint32_t loop_hdr = ssa_builder_create_block(b);
    uint32_t loop_body = ssa_builder_create_block(b);
    uint32_t exit_blk = ssa_builder_create_block(b);

    uint32_t n = ssa_builder_add_block_param(b, entry, SSA_TYPE_I64);
    uint32_t i_phi = ssa_builder_add_block_param(b, loop_hdr, SSA_TYPE_I64);
    uint32_t acc_phi = ssa_builder_add_block_param(b, loop_hdr, SSA_TYPE_I64);

    ssa_builder_switch_to(b, entry);
    uint32_t zero = ssa_build_iconst(b, SSA_TYPE_I64, 0);
    uint32_t init_args[2] = { zero, zero };
    ssa_build_jmp(b, loop_hdr, init_args, 2);

    ssa_builder_switch_to(b, loop_hdr);
    uint32_t cond = ssa_build_icmp(b, SSA_ICMP_SLT, i_phi, n);
    ssa_build_br_if(b, cond, loop_body, NULL, 0, exit_blk, NULL, 0);

    ssa_builder_switch_to(b, loop_body);
    uint32_t one = ssa_build_iconst(b, SSA_TYPE_I64, 1);
    uint32_t next_acc = ssa_build_binary(b, SSA_OPCODE_ADD, SSA_TYPE_I64, acc_phi, i_phi);
    uint32_t next_i = ssa_build_binary(b, SSA_OPCODE_ADD, SSA_TYPE_I64, i_phi, one);
    uint32_t back_args[2] = { next_i, next_acc };
    ssa_build_jmp(b, loop_hdr, back_args, 2);

    ssa_builder_switch_to(b, exit_blk);
    ssa_build_ret(b, true, acc_phi);
    ssa_builder_free(b);

    SsaVerifyResult vr = ssa_module_verify(mod);
    assert(vr.err == SSA_VERIFY_ERROR_OK);

    /* Emit relocatable ELF64 object (.o) directly into memory */
    SsaBuffer* obj = ssa_module_compile_object(mod, SSA_OPT_LEVEL_FULL);
    assert(obj != NULL);
    printf("Compiled ELF64 object: %zu bytes\n", (size_t)ssa_buffer_len(obj));

    /* Emit text disassembly for inspection */
    SsaBuffer* dis = ssa_module_disasm(mod, SSA_OPT_LEVEL_FULL);
    assert(dis != NULL);
    printf("%s\n", ssa_buffer_cstr(dis));

    ssa_buffer_free(dis);
    ssa_buffer_free(obj);
    ssa_module_free(mod);
    return 0;
}
```

---

## 4. Target & Object Format Matrix

Select any supported target via `ssa_target_make(arch, os, code_model)`:

| `SsaArch` | `SsaOs` | Default `SsaCallConv` | Emitted Object Format |
|---|---|---|---|
| `SSA_ARCH_X86_64` | `SSA_OS_LINUX` | `SSA_CALL_CONV_SYSV_X64` | ELF64 (`.o`) + `.eh_frame` |
| `SSA_ARCH_X86_64` | `SSA_OS_MACOS` | `SSA_CALL_CONV_SYSV_X64` | Mach-O 64 (`.o`) |
| `SSA_ARCH_X86_64` | `SSA_OS_WINDOWS` | `SSA_CALL_CONV_WIN64` | COFF/PE64 (`.obj`) + SEH `.pdata`/`.xdata` |
| `SSA_ARCH_AARCH64` | `SSA_OS_LINUX` | `SSA_CALL_CONV_AAPCS64` | ELF64 (`.o`) + `.eh_frame` |
| `SSA_ARCH_AARCH64` | `SSA_OS_MACOS` | `SSA_CALL_CONV_DARWIN_AAPCS64` | Mach-O 64 (`.o`) |
| `SSA_ARCH_AARCH64` | `SSA_OS_WINDOWS` | `SSA_CALL_CONV_AAPCS64` | COFF/PE64 (`.obj`) |

---

## 5. Ownership & Thread Safety

- Every `SsaModule*`, `SsaBuilder*`, and `SsaBuffer*` owns its backing heap allocations and must be released with `ssa_module_free`, `ssa_builder_free`, and `ssa_buffer_free`.
- Free `SsaBuilder*` before freeing its parent `SsaModule*`.
- `ssa_buffer_cstr(buf)` always returns a NUL-terminated `const char*` valid until `ssa_buffer_free(buf)`.
- Independent `SsaModule*` instances share zero mutable global state and can be built and compiled concurrently from multiple OS threads.

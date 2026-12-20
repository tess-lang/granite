# Using `libgranite` from C / C++

`granite` publishes a standalone C11/C++17-bindable compiler backend library (`libgranite.a` / `libgranite.so` / `libgranite.dylib` / `granite.lib`) paired with a compiler-generated header (`granite.h`).

`granite.h` uses short `gr_` / `Gr` / `GR_` prefixes with typed opaque handles (`GrModule*`, `GrBuilder*`, `GrBuffer*`), ABI-exact fixed-width `enum` typedefs (`GrArch`, `GrOs`, `GrType`, `GrOpcode`, `GrOptLevel`, ...), capability-derived `const` pointers, and `extern "C"` guards for clean inclusion from both C11 and C++17.

---

## 1. Building `libgranite` and `granite.h`

From the `granite/` directory:

```sh
tess build libs -Dmode=release-safe
```

Artifacts are emitted to:
- `tess-out/include/granite.h`
- `tess-out/lib/libgranite.a` (or `granite.lib` on Windows)
- `tess-out/lib/libgranite.so` (`.dylib` on macOS, `granite.dll` on Windows)

---

## 2. Linking into a C11 or C++17 Project

### Static linking

```sh
cc -std=c11 -Wall -Wextra -Werror -Wpedantic \
    -I granite/tess-out/include \
    app.c \
    granite/tess-out/lib/libgranite.a \
    -lm -lpthread -o app
```

### Shared linking (Linux / macOS)

```sh
cc -std=c11 -Wall -Wextra -Werror -Wpedantic \
    -I granite/tess-out/include \
    app.c \
    granite/tess-out/lib/libgranite.so \
    -Wl,-rpath,granite/tess-out/lib \
    -lm -lpthread -o app
```

### C++17

```sh
c++ -std=c++17 -Wall -Wextra -Werror \
    -I granite/tess-out/include \
    app.cpp \
    granite/tess-out/lib/libgranite.a \
    -lm -lpthread -o app
```

---

## 3. Complete C11 Example (Build SSA → Optimize → Emit ELF64 Object & Disassembly)

```c
#include "granite.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

int main(void) {
    GrTarget tgt = gr_target_make(GR_ARCH_X86_64, GR_OS_LINUX, GR_CODE_MODEL_SMALL);
    GrCallConv cc = gr_target_default_cc(tgt);

    GrModule* mod = gr_module_new(tgt);
    assert(mod != NULL);

    uint32_t f0 = gr_module_add_func(mod, "sum_n", GR_LINKAGE_EXPORT, cc);
    GrBuilder* b = gr_builder_new(mod, f0);

    GrAbiParam p_i64 = { GR_TYPE_I64, GR_ABI_KIND_SCALAR, 0xFFFFFFFFu };
    gr_builder_add_abi_param(b, p_i64);
    gr_builder_set_abi_ret(b, p_i64);

    uint32_t entry = gr_builder_create_block(b);
    uint32_t loop_hdr = gr_builder_create_block(b);
    uint32_t loop_body = gr_builder_create_block(b);
    uint32_t exit_blk = gr_builder_create_block(b);

    uint32_t n = gr_builder_add_block_param(b, entry, GR_TYPE_I64);
    uint32_t i_phi = gr_builder_add_block_param(b, loop_hdr, GR_TYPE_I64);
    uint32_t acc_phi = gr_builder_add_block_param(b, loop_hdr, GR_TYPE_I64);

    gr_builder_switch_to(b, entry);
    uint32_t zero = gr_build_iconst(b, GR_TYPE_I64, 0);
    uint32_t init_args[2] = { zero, zero };
    gr_build_jmp(b, loop_hdr, init_args, 2);

    gr_builder_switch_to(b, loop_hdr);
    uint32_t cond = gr_build_icmp(b, GR_ICMP_SLT, i_phi, n);
    gr_build_br_if(b, cond, loop_body, NULL, 0, exit_blk, NULL, 0);

    gr_builder_switch_to(b, loop_body);
    uint32_t one = gr_build_iconst(b, GR_TYPE_I64, 1);
    uint32_t next_acc = gr_build_binary(b, GR_OPCODE_ADD, GR_TYPE_I64, acc_phi, i_phi);
    uint32_t next_i = gr_build_binary(b, GR_OPCODE_ADD, GR_TYPE_I64, i_phi, one);
    uint32_t back_args[2] = { next_i, next_acc };
    gr_build_jmp(b, loop_hdr, back_args, 2);

    gr_builder_switch_to(b, exit_blk);
    gr_build_ret(b, true, acc_phi);
    gr_builder_free(b);

    GrVerifyResult vr = gr_module_verify(mod);
    assert(vr.err == GR_VERIFY_ERROR_OK);

    /* Emit relocatable ELF64 object (.o) directly into memory */
    GrBuffer* obj = gr_module_compile_object(mod, GR_OPT_LEVEL_FULL);
    assert(obj != NULL);
    printf("Compiled ELF64 object: %zu bytes\n", (size_t)gr_buffer_len(obj));

    /* Emit text disassembly for inspection */
    GrBuffer* dis = gr_module_disasm(mod, GR_OPT_LEVEL_FULL);
    assert(dis != NULL);
    printf("%s\n", gr_buffer_cstr(dis));

    gr_buffer_free(dis);
    gr_buffer_free(obj);
    gr_module_free(mod);
    return 0;
}
```

---

## 4. Target & Object Format Matrix

Select any supported target via `gr_target_make(arch, os, code_model)`:

| `GrArch` | `GrOs` | Default `GrCallConv` | Emitted Object Format |
|---|---|---|---|
| `GR_ARCH_X86_64` | `GR_OS_LINUX` | `GR_CALL_CONV_SYSV_X64` | ELF64 (`.o`) + `.eh_frame` |
| `GR_ARCH_X86_64` | `GR_OS_MACOS` | `GR_CALL_CONV_SYSV_X64` | Mach-O 64 (`.o`) |
| `GR_ARCH_X86_64` | `GR_OS_WINDOWS` | `GR_CALL_CONV_WIN64` | COFF/PE64 (`.obj`) + SEH `.pdata`/`.xdata` |
| `GR_ARCH_AARCH64` | `GR_OS_LINUX` | `GR_CALL_CONV_AAPCS64` | ELF64 (`.o`) + `.eh_frame` |
| `GR_ARCH_AARCH64` | `GR_OS_MACOS` | `GR_CALL_CONV_DARWIN_AAPCS64` | Mach-O 64 (`.o`) |
| `GR_ARCH_AARCH64` | `GR_OS_WINDOWS` | `GR_CALL_CONV_AAPCS64` | COFF/PE64 (`.obj`) |

---

## 5. Ownership & Thread Safety

- Every `GrModule*`, `GrBuilder*`, and `GrBuffer*` owns its backing heap allocations and must be released with `gr_module_free`, `gr_builder_free`, and `gr_buffer_free`.
- Free `GrBuilder*` before freeing its parent `GrModule*`.
- `gr_buffer_cstr(buf)` always returns a NUL-terminated `const char*` valid until `gr_buffer_free(buf)`.
- Independent `GrModule*` instances share zero mutable global state and can be built and compiled concurrently from multiple OS threads.

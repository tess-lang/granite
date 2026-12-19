# Using `libgranite` from C / C++

`granite` publishes a standalone C11/C++17-bindable compiler backend library (`libgranite.a` / `libgranite.so` / `libgranite.dylib` / `granite.lib`) paired with a compiler-generated header (`granite.h`).

`granite.h` uses typed opaque handles (`GraniteModule*`, `GraniteBuilder*`, `GraniteBuffer*`), ABI-exact fixed-width `enum` typedefs (`GraniteArch`, `GraniteOs`, `GraniteType`, `GraniteOpcode`, `GraniteOptLevel`, ...), capability-derived `const` pointers, and `extern "C"` guards for clean inclusion from both C11 and C++17.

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
    GraniteTarget tgt = granite_target_make(GRANITE_ARCH_X86_64, GRANITE_OS_LINUX, GRANITE_CODE_MODEL_SMALL);
    GraniteCallConv cc = granite_target_default_cc(tgt);

    GraniteModule* mod = granite_module_new(tgt);
    assert(mod != NULL);

    uint32_t f0 = granite_module_add_func(mod, "sum_n", GRANITE_LINKAGE_EXPORT, cc);
    GraniteBuilder* b = granite_builder_new(mod, f0);

    GraniteAbiParam p_i64 = { GRANITE_TYPE_I64, GRANITE_ABI_KIND_SCALAR, 0xFFFFFFFFu };
    granite_builder_add_abi_param(b, p_i64);
    granite_builder_set_abi_ret(b, p_i64);

    uint32_t entry = granite_builder_create_block(b);
    uint32_t loop_hdr = granite_builder_create_block(b);
    uint32_t loop_body = granite_builder_create_block(b);
    uint32_t exit_blk = granite_builder_create_block(b);

    uint32_t n = granite_builder_add_block_param(b, entry, GRANITE_TYPE_I64);
    uint32_t i_phi = granite_builder_add_block_param(b, loop_hdr, GRANITE_TYPE_I64);
    uint32_t acc_phi = granite_builder_add_block_param(b, loop_hdr, GRANITE_TYPE_I64);

    granite_builder_switch_to(b, entry);
    uint32_t zero = granite_build_iconst(b, GRANITE_TYPE_I64, 0);
    uint32_t init_args[2] = { zero, zero };
    granite_build_jmp(b, loop_hdr, init_args, 2);

    granite_builder_switch_to(b, loop_hdr);
    uint32_t cond = granite_build_icmp(b, GRANITE_ICMP_SLT, i_phi, n);
    granite_build_br_if(b, cond, loop_body, NULL, 0, exit_blk, NULL, 0);

    granite_builder_switch_to(b, loop_body);
    uint32_t one = granite_build_iconst(b, GRANITE_TYPE_I64, 1);
    uint32_t next_acc = granite_build_binary(b, GRANITE_OPCODE_ADD, GRANITE_TYPE_I64, acc_phi, i_phi);
    uint32_t next_i = granite_build_binary(b, GRANITE_OPCODE_ADD, GRANITE_TYPE_I64, i_phi, one);
    uint32_t back_args[2] = { next_i, next_acc };
    granite_build_jmp(b, loop_hdr, back_args, 2);

    granite_builder_switch_to(b, exit_blk);
    granite_build_ret(b, true, acc_phi);
    granite_builder_free(b);

    GraniteVerifyResult vr = granite_module_verify(mod);
    assert(vr.err == GRANITE_VERIFY_ERROR_OK);

    /* Emit relocatable ELF64 object (.o) directly into memory */
    GraniteBuffer* obj = granite_module_compile_object(mod, GRANITE_OPT_LEVEL_FULL);
    assert(obj != NULL);
    printf("Compiled ELF64 object: %zu bytes\n", (size_t)granite_buffer_len(obj));

    /* Emit text disassembly for inspection */
    GraniteBuffer* dis = granite_module_disasm(mod, GRANITE_OPT_LEVEL_FULL);
    assert(dis != NULL);
    printf("%s\n", granite_buffer_cstr(dis));

    granite_buffer_free(dis);
    granite_buffer_free(obj);
    granite_module_free(mod);
    return 0;
}
```

---

## 4. Target & Object Format Matrix

Select any supported target via `granite_target_make(arch, os, code_model)`:

| `GraniteArch` | `GraniteOs` | Default `GraniteCallConv` | Emitted Object Format |
|---|---|---|---|
| `GRANITE_ARCH_X86_64` | `GRANITE_OS_LINUX` | `GRANITE_CALL_CONV_SYSV_X64` | ELF64 (`.o`) + `.eh_frame` |
| `GRANITE_ARCH_X86_64` | `GRANITE_OS_MACOS` | `GRANITE_CALL_CONV_SYSV_X64` | Mach-O 64 (`.o`) |
| `GRANITE_ARCH_X86_64` | `GRANITE_OS_WINDOWS` | `GRANITE_CALL_CONV_WIN64` | COFF/PE64 (`.obj`) + SEH `.pdata`/`.xdata` |
| `GRANITE_ARCH_AARCH64` | `GRANITE_OS_LINUX` | `GRANITE_CALL_CONV_AAPCS64` | ELF64 (`.o`) + `.eh_frame` |
| `GRANITE_ARCH_AARCH64` | `GRANITE_OS_MACOS` | `GRANITE_CALL_CONV_DARWIN_AAPCS64` | Mach-O 64 (`.o`) |
| `GRANITE_ARCH_AARCH64` | `GRANITE_OS_WINDOWS` | `GRANITE_CALL_CONV_AAPCS64` | COFF/PE64 (`.obj`) |

---

## 5. Ownership & Thread Safety

- Every `GraniteModule*`, `GraniteBuilder*`, and `GraniteBuffer*` owns its backing heap allocations and must be released with `granite_module_free`, `granite_builder_free`, and `granite_buffer_free`.
- Free `GraniteBuilder*` before freeing its parent `GraniteModule*`.
- `granite_buffer_cstr(buf)` always returns a NUL-terminated `const char*` valid until `granite_buffer_free(buf)`.
- Independent `GraniteModule*` instances share zero mutable global state and can be built and compiled concurrently from multiple OS threads.

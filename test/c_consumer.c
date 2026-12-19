#include "granite.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

_Static_assert(sizeof(GraniteArch) == 1, "GraniteArch must be uint8_t");
_Static_assert(sizeof(GraniteOs) == 1, "GraniteOs must be uint8_t");
_Static_assert(sizeof(GraniteType) == 1, "GraniteType must be uint8_t");
_Static_assert(sizeof(GraniteOpcode) == 1, "GraniteOpcode must be uint8_t");
_Static_assert(sizeof(GraniteVerifyError) == 1, "GraniteVerifyError must be uint8_t");

int main(void) {
    const char* ver = granite_version();
    assert(ver != NULL && strlen(ver) > 0);

    GraniteTarget tgt = granite_target_make(GRANITE_ARCH_X86_64, GRANITE_OS_LINUX, GRANITE_CODE_MODEL_SMALL);
    GraniteCallConv cc = granite_target_default_cc(tgt);
    assert(cc == GRANITE_CALL_CONV_SYSV_X64);

    GraniteModule* mod = granite_module_new(tgt);
    assert(mod != NULL);

    uint32_t f0 = granite_module_add_func(mod, "sum_n", GRANITE_LINKAGE_EXPORT, cc);
    assert(f0 == 0);
    assert(granite_module_func_count(mod) == 1);

    GraniteBuilder* b = granite_builder_new(mod, f0);
    assert(b != NULL);

    GraniteAbiParam p_i64 = { GRANITE_TYPE_I64, GRANITE_ABI_KIND_SCALAR, 0xFFFFFFFFu };
    assert(granite_builder_add_abi_param(b, p_i64));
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
    assert(granite_build_jmp(b, loop_hdr, init_args, 2));

    granite_builder_switch_to(b, loop_hdr);
    uint32_t cond = granite_build_icmp(b, GRANITE_ICMP_SLT, i_phi, n);
    assert(granite_build_br_if(b, cond, loop_body, NULL, 0, exit_blk, NULL, 0));

    granite_builder_switch_to(b, loop_body);
    uint32_t one = granite_build_iconst(b, GRANITE_TYPE_I64, 1);
    uint32_t next_acc = granite_build_binary(b, GRANITE_OPCODE_ADD, GRANITE_TYPE_I64, acc_phi, i_phi);
    uint32_t next_i = granite_build_binary(b, GRANITE_OPCODE_ADD, GRANITE_TYPE_I64, i_phi, one);
    uint32_t back_args[2] = { next_i, next_acc };
    assert(granite_build_jmp(b, loop_hdr, back_args, 2));

    granite_builder_switch_to(b, exit_blk);
    assert(granite_build_ret(b, true, acc_phi));

    granite_builder_free(b);

    GraniteVerifyResult vr = granite_module_verify(mod);
    assert(vr.err == GRANITE_VERIFY_ERROR_OK);

    assert(granite_module_optimize(mod, GRANITE_OPT_LEVEL_FULL));
    vr = granite_module_verify(mod);
    assert(vr.err == GRANITE_VERIFY_ERROR_OK);

    GraniteBuffer* txt1 = granite_module_format(mod);
    assert(txt1 != NULL);
    assert(granite_buffer_len(txt1) > 0);
    assert(strstr(granite_buffer_cstr(txt1), "@sum_n") != NULL);

    GraniteModule* mod2 = granite_module_parse(granite_buffer_ptr(txt1), granite_buffer_len(txt1));
    assert(mod2 != NULL);
    GraniteVerifyResult vr2 = granite_module_verify(mod2);
    assert(vr2.err == GRANITE_VERIFY_ERROR_OK);

    GraniteBuffer* txt2 = granite_module_format(mod2);
    assert(txt2 != NULL);
    assert(granite_buffer_len(txt1) == granite_buffer_len(txt2));
    assert(strcmp(granite_buffer_cstr(txt1), granite_buffer_cstr(txt2)) == 0);

    /* Compile to ELF64 object and verify header + Intel disassembly */
    GraniteBuffer* obj = granite_module_compile_object(mod, GRANITE_OPT_LEVEL_FULL);
    assert(obj != NULL);
    assert(granite_buffer_len(obj) >= 64);
    const uint8_t* ob = granite_buffer_ptr(obj);
    assert(ob[0] == 0x7F && ob[1] == 'E' && ob[2] == 'L' && ob[3] == 'F');
    assert(ob[4] == 2 && ob[16] == 1 && ob[18] == 62);

    GraniteBuffer* dis = granite_module_disasm(mod2, GRANITE_OPT_LEVEL_FULL);
    assert(dis != NULL);
    assert(strstr(granite_buffer_cstr(dis), "sum_n:") != NULL);
    assert(strstr(granite_buffer_cstr(dis), "ret") != NULL);

    granite_buffer_free(dis);
    granite_buffer_free(obj);
    granite_buffer_free(txt2);
    granite_buffer_free(txt1);
    granite_module_free(mod2);
    granite_module_free(mod);

    printf("C11_LIBGRANITE_OK\n");
    return 0;
}

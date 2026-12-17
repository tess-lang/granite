#include "ssa.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

_Static_assert(sizeof(SsaArch) == 1, "SsaArch must be uint8_t");
_Static_assert(sizeof(SsaOs) == 1, "SsaOs must be uint8_t");
_Static_assert(sizeof(SsaType) == 1, "SsaType must be uint8_t");
_Static_assert(sizeof(SsaOpcode) == 1, "SsaOpcode must be uint8_t");
_Static_assert(sizeof(SsaVerifyError) == 1, "SsaVerifyError must be uint8_t");

int main(void) {
    const char* ver = ssa_version();
    assert(ver != NULL && strlen(ver) > 0);

    SsaTarget tgt = ssa_target_make(SSA_ARCH_X86_64, SSA_OS_LINUX, SSA_CODE_MODEL_SMALL);
    SsaCallConv cc = ssa_target_default_cc(tgt);
    assert(cc == SSA_CALL_CONV_SYSV_X64);

    SsaModule* mod = ssa_module_new(tgt);
    assert(mod != NULL);

    uint32_t f0 = ssa_module_add_func(mod, "sum_n", SSA_LINKAGE_EXPORT, cc);
    assert(f0 == 0);
    assert(ssa_module_func_count(mod) == 1);

    SsaBuilder* b = ssa_builder_new(mod, f0);
    assert(b != NULL);

    SsaAbiParam p_i64 = { SSA_TYPE_I64, SSA_ABI_KIND_SCALAR, 0xFFFFFFFFu };
    assert(ssa_builder_add_abi_param(b, p_i64));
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
    assert(ssa_build_jmp(b, loop_hdr, init_args, 2));

    ssa_builder_switch_to(b, loop_hdr);
    uint32_t cond = ssa_build_icmp(b, SSA_ICMP_SLT, i_phi, n);
    assert(ssa_build_br_if(b, cond, loop_body, NULL, 0, exit_blk, NULL, 0));

    ssa_builder_switch_to(b, loop_body);
    uint32_t one = ssa_build_iconst(b, SSA_TYPE_I64, 1);
    uint32_t next_acc = ssa_build_binary(b, SSA_OPCODE_ADD, SSA_TYPE_I64, acc_phi, i_phi);
    uint32_t next_i = ssa_build_binary(b, SSA_OPCODE_ADD, SSA_TYPE_I64, i_phi, one);
    uint32_t back_args[2] = { next_i, next_acc };
    assert(ssa_build_jmp(b, loop_hdr, back_args, 2));

    ssa_builder_switch_to(b, exit_blk);
    assert(ssa_build_ret(b, true, acc_phi));

    ssa_builder_free(b);

    SsaVerifyResult vr = ssa_module_verify(mod);
    assert(vr.err == SSA_VERIFY_ERROR_OK);

    assert(ssa_module_optimize(mod, SSA_OPT_LEVEL_FULL));
    vr = ssa_module_verify(mod);
    assert(vr.err == SSA_VERIFY_ERROR_OK);

    SsaBuffer* txt1 = ssa_module_format(mod);
    assert(txt1 != NULL);
    assert(ssa_buffer_len(txt1) > 0);
    assert(strstr(ssa_buffer_cstr(txt1), "@sum_n") != NULL);

    SsaModule* mod2 = ssa_module_parse(ssa_buffer_ptr(txt1), ssa_buffer_len(txt1));
    assert(mod2 != NULL);
    SsaVerifyResult vr2 = ssa_module_verify(mod2);
    assert(vr2.err == SSA_VERIFY_ERROR_OK);

    SsaBuffer* txt2 = ssa_module_format(mod2);
    assert(txt2 != NULL);
    assert(ssa_buffer_len(txt1) == ssa_buffer_len(txt2));
    assert(strcmp(ssa_buffer_cstr(txt1), ssa_buffer_cstr(txt2)) == 0);

    /* Compile to ELF64 object and verify header + Intel disassembly */
    SsaBuffer* obj = ssa_module_compile_object(mod, SSA_OPT_LEVEL_FULL);
    assert(obj != NULL);
    assert(ssa_buffer_len(obj) >= 64);
    const uint8_t* ob = ssa_buffer_ptr(obj);
    assert(ob[0] == 0x7F && ob[1] == 'E' && ob[2] == 'L' && ob[3] == 'F');
    assert(ob[4] == 2 && ob[16] == 1 && ob[18] == 62);

    SsaBuffer* dis = ssa_module_disasm(mod2, SSA_OPT_LEVEL_FULL);
    assert(dis != NULL);
    assert(strstr(ssa_buffer_cstr(dis), "sum_n:") != NULL);
    assert(strstr(ssa_buffer_cstr(dis), "ret") != NULL);

    ssa_buffer_free(dis);
    ssa_buffer_free(obj);
    ssa_buffer_free(txt2);
    ssa_buffer_free(txt1);
    ssa_module_free(mod2);
    ssa_module_free(mod);

    printf("C11_LIBSSA_OK\n");
    return 0;
}

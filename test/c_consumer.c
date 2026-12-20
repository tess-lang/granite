#include "granite.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

_Static_assert(sizeof(GrArch) == 1, "GrArch must be uint8_t");
_Static_assert(sizeof(GrOs) == 1, "GrOs must be uint8_t");
_Static_assert(sizeof(GrType) == 1, "GrType must be uint8_t");
_Static_assert(sizeof(GrOpcode) == 1, "GrOpcode must be uint8_t");
_Static_assert(sizeof(GrVerifyError) == 1, "GrVerifyError must be uint8_t");

int main(void) {
    const char* ver = gr_version();
    assert(ver != NULL && strlen(ver) > 0);

    GrTarget tgt = gr_target_make(GR_ARCH_X86_64, GR_OS_LINUX, GR_CODE_MODEL_SMALL);
    GrCallConv cc = gr_target_default_cc(tgt);
    assert(cc == GR_CALL_CONV_SYSV_X64);

    GrModule* mod = gr_module_new(tgt);
    assert(mod != NULL);

    uint32_t f0 = gr_module_add_func(mod, "sum_n", GR_LINKAGE_EXPORT, cc);
    assert(f0 == 0);
    assert(gr_module_func_count(mod) == 1);

    GrBuilder* b = gr_builder_new(mod, f0);
    assert(b != NULL);

    GrAbiParam p_i64 = { GR_TYPE_I64, GR_ABI_KIND_SCALAR, 0xFFFFFFFFu };
    assert(gr_builder_add_abi_param(b, p_i64));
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
    assert(gr_build_jmp(b, loop_hdr, init_args, 2));

    gr_builder_switch_to(b, loop_hdr);
    uint32_t cond = gr_build_icmp(b, GR_ICMP_SLT, i_phi, n);
    assert(gr_build_br_if(b, cond, loop_body, NULL, 0, exit_blk, NULL, 0));

    gr_builder_switch_to(b, loop_body);
    uint32_t one = gr_build_iconst(b, GR_TYPE_I64, 1);
    uint32_t next_acc = gr_build_binary(b, GR_OPCODE_ADD, GR_TYPE_I64, acc_phi, i_phi);
    uint32_t next_i = gr_build_binary(b, GR_OPCODE_ADD, GR_TYPE_I64, i_phi, one);
    uint32_t back_args[2] = { next_i, next_acc };
    assert(gr_build_jmp(b, loop_hdr, back_args, 2));

    gr_builder_switch_to(b, exit_blk);
    assert(gr_build_ret(b, true, acc_phi));

    gr_builder_free(b);

    GrVerifyResult vr = gr_module_verify(mod);
    assert(vr.err == GR_VERIFY_ERROR_OK);

    assert(gr_module_optimize(mod, GR_OPT_LEVEL_FULL));
    vr = gr_module_verify(mod);
    assert(vr.err == GR_VERIFY_ERROR_OK);

    GrBuffer* txt1 = gr_module_format(mod);
    assert(txt1 != NULL);
    assert(gr_buffer_len(txt1) > 0);
    assert(strstr(gr_buffer_cstr(txt1), "@sum_n") != NULL);

    GrModule* mod2 = gr_module_parse(gr_buffer_ptr(txt1), gr_buffer_len(txt1));
    assert(mod2 != NULL);
    GrVerifyResult vr2 = gr_module_verify(mod2);
    assert(vr2.err == GR_VERIFY_ERROR_OK);

    GrBuffer* txt2 = gr_module_format(mod2);
    assert(txt2 != NULL);
    assert(gr_buffer_len(txt1) == gr_buffer_len(txt2));
    assert(strcmp(gr_buffer_cstr(txt1), gr_buffer_cstr(txt2)) == 0);

    /* Compile to ELF64 object and verify header + Intel disassembly */
    GrBuffer* obj = gr_module_compile_object(mod, GR_OPT_LEVEL_FULL);
    assert(obj != NULL);
    assert(gr_buffer_len(obj) >= 64);
    const uint8_t* ob = gr_buffer_ptr(obj);
    assert(ob[0] == 0x7F && ob[1] == 'E' && ob[2] == 'L' && ob[3] == 'F');
    assert(ob[4] == 2 && ob[16] == 1 && ob[18] == 62);

    GrBuffer* dis = gr_module_disasm(mod2, GR_OPT_LEVEL_FULL);
    assert(dis != NULL);
    assert(strstr(gr_buffer_cstr(dis), "sum_n:") != NULL);
    assert(strstr(gr_buffer_cstr(dis), "ret") != NULL);

    gr_buffer_free(dis);
    gr_buffer_free(obj);
    gr_buffer_free(txt2);
    gr_buffer_free(txt1);
    gr_module_free(mod2);
    gr_module_free(mod);

    printf("C11_LIBGRANITE_OK\n");
    return 0;
}

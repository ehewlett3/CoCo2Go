#ifndef COCO2GO_XROAR_DEBUG_H
#define COCO2GO_XROAR_DEBUG_H

#include <stdbool.h>
#include <stdint.h>
#include "delegate.h"

enum debug_endian { debug_endian_big = 0, debug_endian_little = 1 };

enum debug_cpu_flag {
    debug_cpu_flag_carry = 0,
    debug_cpu_flag_overflow = 1,
    debug_cpu_flag_zero = 2,
    debug_cpu_flag_negative = 3
};

enum debug_feature_base_type {
    debug_feature_base_type_flags = 0,
    debug_feature_base_type_uint8 = 1,
    debug_feature_base_type_uint16 = 2,
    debug_feature_base_type_code_ptr16 = 3
};

struct debug_feature_field {
    const char *name;
    int start;
    int end;
};

struct debug_feature_type {
    enum debug_feature_base_type type;
    const char *id;
    int size;
    struct {
        unsigned nfields;
        const struct debug_feature_field *fields;
    } as_struct;
};

struct debug_feature_reg {
    const char *name;
    int bitsize;
    const struct debug_feature_type *type;
};

struct debug_feature {
    const char *name;
    unsigned ntypes;
    const struct debug_feature_type *const *types;
    unsigned nregs;
    const struct debug_feature_reg *regs;
};

struct debug_cpu {
    const char *architecture;
    enum debug_endian endian;
    int register_ps;
    int register_sp;
    int register_pc;
    DELEGATE_T1(bool, int) get_flag;
    DELEGATE_T2(void, int, bool) set_flag;
};

struct debug_part {
    unsigned nfeatures;
    const struct debug_feature *const *feature;
    DELEGATE_T1(uint32, int) get_register;
    DELEGATE_T2(void, int, uint32) set_register;
};

extern const struct debug_feature_type debug_feature_type_uint8;
extern const struct debug_feature_type debug_feature_type_uint16;
extern const struct debug_feature_type debug_feature_type_code_ptr16;

#endif

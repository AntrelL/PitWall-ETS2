#pragma once
#include "scssdk.h"

typedef unsigned int scs_value_type_t;
#define SCS_VALUE_TYPE_INVALID      ((scs_value_type_t) 0)
#define SCS_VALUE_TYPE_bool         ((scs_value_type_t) 1)
#define SCS_VALUE_TYPE_s32          ((scs_value_type_t) 2)
#define SCS_VALUE_TYPE_u32          ((scs_value_type_t) 3)
#define SCS_VALUE_TYPE_u64          ((scs_value_type_t) 4)
#define SCS_VALUE_TYPE_float        ((scs_value_type_t) 5)
#define SCS_VALUE_TYPE_double       ((scs_value_type_t) 6)
#define SCS_VALUE_TYPE_fvector      ((scs_value_type_t) 7)
#define SCS_VALUE_TYPE_dvector      ((scs_value_type_t) 8)
#define SCS_VALUE_TYPE_euler        ((scs_value_type_t) 9)
#define SCS_VALUE_TYPE_fplacement   ((scs_value_type_t)10)
#define SCS_VALUE_TYPE_dplacement   ((scs_value_type_t)11)
#define SCS_VALUE_TYPE_string       ((scs_value_type_t)12)
#define SCS_VALUE_TYPE_s64          ((scs_value_type_t)13)

struct scs_value_fvector_t { scs_float_t  x, y, z; };
struct scs_value_dvector_t { scs_double_t x, y, z; };
struct scs_value_euler_t   { scs_float_t  heading, pitch, roll; };

struct scs_value_fplacement_t {
    scs_value_fvector_t position;
    scs_value_euler_t   orientation;
};
struct scs_value_dplacement_t {
    scs_value_dvector_t position;
    scs_value_euler_t   orientation;
};

// All SCS value types in a discriminated union.
// Layout: type (4) + _pad (4) + union (36) = 44 bytes on x64.
struct scs_value_t {
    scs_value_type_t type;
    scs_u32_t        _pad;
    union {
        scs_u8_t               bool_value;
        scs_s32_t              s32_value;
        scs_u32_t              u32_value;
        scs_u64_t              u64_value;
        scs_float_t            float_value;
        scs_double_t           double_value;
        scs_value_fvector_t    fvector_value;
        scs_value_dvector_t    dvector_value;
        scs_value_euler_t      euler_value;
        scs_value_fplacement_t fplacement_value;
        scs_value_dplacement_t dplacement_value;
        const char*            string_value;
        scs_s64_t              s64_value;
    } value;
};

// Named value — used in configuration event attribute arrays.
struct scs_named_value_t {
    const char*  name;   // attribute name, nullptr marks end of array
    scs_u32_t    index;  // SCS_U32_NIL for non-indexed
    scs_u32_t    _pad;
    scs_value_t  value;
};

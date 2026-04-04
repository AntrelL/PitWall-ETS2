#pragma once
/**
 * SCS SDK base types — minimal subset for PitWall ETS2 plugin.
 * Derived from the public SCS Software Modding API documentation.
 */
#include <stdint.h>

typedef uint8_t   scs_u8_t;
typedef uint32_t  scs_u32_t;
typedef uint64_t  scs_u64_t;
typedef int32_t   scs_s32_t;
typedef int64_t   scs_s64_t;
typedef float     scs_float_t;
typedef double    scs_double_t;

typedef int scs_result_t;
#define SCS_RESULT_ok                  ((scs_result_t) 0)
#define SCS_RESULT_unsupported         ((scs_result_t)-1)
#define SCS_RESULT_invalid_parameter   ((scs_result_t)-2)
#define SCS_RESULT_already_registered  ((scs_result_t)-3)
#define SCS_RESULT_not_found           ((scs_result_t)-4)
#define SCS_RESULT_unsupported_type    ((scs_result_t)-5)
#define SCS_RESULT_not_now             ((scs_result_t)-6)
#define SCS_RESULT_generic_error       ((scs_result_t)-9)

// Represents "no value" / "all indices"
#define SCS_U32_NIL ((scs_u32_t)0xFFFFFFFFu)

typedef unsigned int scs_log_type_t;
#define SCS_LOG_TYPE_message 0
#define SCS_LOG_TYPE_warning 1
#define SCS_LOG_TYPE_error   2

typedef const void* scs_context_t;

typedef void(__cdecl *scs_log_t)(
    scs_log_type_t  type,
    const char*     message);

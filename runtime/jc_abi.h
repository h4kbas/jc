/* Portable C ABI classification and call bridge.
 *
 * The generated Java code and the runtime use a uniform i64 register
 * calling convention, so this layer is the single place that knows the
 * machine-level C ABI (register classes, aggregate returns, varargs
 * register assignment, stack layout and alignment).  Future JNI/FFM bridges
 * build on it instead of duplicating per-target rules.
 */
#ifndef JC_ABI_H
#define JC_ABI_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
  JC_ABI_PLATFORM_AUTO = 0,
  JC_ABI_PLATFORM_SYSV_X86_64,
  JC_ABI_PLATFORM_WIN_X64,
  JC_ABI_PLATFORM_AAPCS64,
  JC_ABI_PLATFORM_APPLE_ARM64,
  JC_ABI_PLATFORM_WIN_ARM64,
  JC_ABI_PLATFORM_RISCV64,
  JC_ABI_PLATFORM_PPC64LE
} jc_abi_platform;

typedef enum {
  JC_ABI_VOID = 0,
  JC_ABI_I8,
  JC_ABI_U8,
  JC_ABI_I16,
  JC_ABI_U16,
  JC_ABI_I32,
  JC_ABI_U32,
  JC_ABI_I64,
  JC_ABI_U64,
  JC_ABI_F32,
  JC_ABI_F64,
  JC_ABI_PTR,
  JC_ABI_STRUCT
} jc_abi_kind;

#define JC_ABI_MAX_FIELDS 16
#define JC_ABI_MAX_SLOTS 96
#define JC_ABI_MAX_GPR 10
#define JC_ABI_MAX_FPR 13

typedef struct {
  uint16_t offset;
  jc_abi_kind kind;
  uint16_t size;
} jc_abi_field;

/* A struct type is described by its flattened scalar fields.  size/align
 * are the complete object layout; fields carry their byte offsets. */
typedef struct {
  jc_abi_kind kind;
  uint16_t size;
  uint16_t align;
  uint8_t nfields;
  jc_abi_field fields[JC_ABI_MAX_FIELDS];
} jc_abi_type;

typedef enum {
  JC_ABI_SLOT_NONE = 0,
  JC_ABI_SLOT_GPR,
  JC_ABI_SLOT_FPR,
  JC_ABI_SLOT_STACK
} jc_abi_slot_kind;

typedef struct {
  jc_abi_slot_kind kind;
  uint8_t reg;       /* register number for GPR/FPR slots */
  uint8_t size;      /* bytes transferred (1..8) */
  uint8_t by_ref;    /* slot holds a pointer to the value */
  uint8_t _pad;
  uint16_t offset;   /* byte offset in the argument/return value */
  uint16_t stack_off;/* only meaningful for STACK slots */
  uint16_t arg;      /* argument index, 0 for the return value */
} jc_abi_slot;

typedef struct {
  jc_abi_platform platform; /* resolved platform (never AUTO) */
  int32_t nslots;
  jc_abi_slot slots[JC_ABI_MAX_SLOTS];
  int32_t nret;
  jc_abi_slot ret_slots[4];
  int32_t ret_via_memory;   /* hidden pointer argument carries result */
  int32_t hidden_ret_gpr;   /* register holding the hidden pointer */
  int32_t n_gpr;
  int32_t n_fpr;
  int32_t stack_size;
  int32_t stack_align;
  int32_t nfixed;           /* <0: non-variadic; >=0: first nfixed fixed */
} jc_abi_signature;

/* One argument value.  data points to size bytes in host byte order. */
typedef struct {
  const void *data;
  size_t size;
} jc_abi_value;

/* Raw call frame shared with the assembly trampolines in jc_abi.c.
 * Keep the offsets in sync with those trampolines (checked by static
 * asserts). */
typedef struct {
  void *fn;                  /* +0 */
  uint64_t gpr[JC_ABI_MAX_GPR]; /* +8 */
  uint64_t fpr[JC_ABI_MAX_FPR]; /* +88 */
  void *stack_data;          /* +192 */
  uint32_t stack_size;       /* +200 */
  uint32_t n_fpr;            /* +204 */
  uint32_t flags;            /* +208 */
  uint32_t _pad;             /* +212 */
  uint64_t ret_gpr[4];       /* +216 */
  uint64_t ret_fpr[4];       /* +248 */
} jc_abi_call_frame;

/* Construct scalar type descriptions. */
jc_abi_type jc_abi_scalar(jc_abi_kind kind);

/* Fill a struct description.  fields must remain valid only during the
 * call to jc_abi_finish_struct. */
void jc_abi_finish_struct(jc_abi_type *t, uint16_t size, uint16_t align,
                          const jc_abi_field *fields, uint8_t nfields);

/* Resolve AUTO to the compile-time target ABI. */
jc_abi_platform jc_abi_host_platform(void);

/* Classify arguments and the return value.  nfixed < 0 means a non-variadic
 * function; otherwise args[nfixed..] are variadic and receive the C default
 * argument promotions.  Returns 0 on success, negative on bad input. */
int jc_abi_classify(jc_abi_platform platform,
                    const jc_abi_type *ret,
                    const jc_abi_type *args, int nargs, int nfixed,
                    jc_abi_signature *out);

/* Invoke a C function pointer using the classified ABI.  Returns 0 on
 * success or a negative error code.  retval may be NULL for void returns. */
int jc_abi_call(void *fn,
                const jc_abi_type *ret,
                const jc_abi_type *args, int nargs, int nfixed,
                const jc_abi_value *argvals,
                void *retval);

/* Returns non-zero when a native call trampoline is compiled for this target. */
int jc_abi_call_supported(jc_abi_platform platform);

#ifdef __cplusplus
}
#endif

#endif

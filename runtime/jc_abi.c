#include "jc_abi.h"

#include <stddef.h>
#include <stdlib.h>
#include <string.h>

/* Layout exported to the assembly trampolines below. */
_Static_assert(offsetof(jc_abi_call_frame, fn) == 0, "frame.fn");
_Static_assert(offsetof(jc_abi_call_frame, gpr) == 8, "frame.gpr");
_Static_assert(offsetof(jc_abi_call_frame, fpr) == 88, "frame.fpr");
_Static_assert(offsetof(jc_abi_call_frame, stack_data) == 192, "frame.stack_data");
_Static_assert(offsetof(jc_abi_call_frame, stack_size) == 200, "frame.stack_size");
_Static_assert(offsetof(jc_abi_call_frame, n_fpr) == 204, "frame.n_fpr");
_Static_assert(offsetof(jc_abi_call_frame, ret_gpr) == 216, "frame.ret_gpr");
_Static_assert(offsetof(jc_abi_call_frame, ret_fpr) == 248, "frame.ret_fpr");
_Static_assert(sizeof(jc_abi_call_frame) == 280, "frame size");

/* ------------------------------------------------------------------ types */

jc_abi_type jc_abi_scalar(jc_abi_kind kind) {
  jc_abi_type t;
  memset(&t, 0, sizeof t);
  t.kind = kind;
  switch (kind) {
  case JC_ABI_I8:
  case JC_ABI_U8:
    t.size = 1;
    t.align = 1;
    break;
  case JC_ABI_I16:
  case JC_ABI_U16:
    t.size = 2;
    t.align = 2;
    break;
  case JC_ABI_I32:
  case JC_ABI_U32:
  case JC_ABI_F32:
    t.size = 4;
    t.align = 4;
    break;
  case JC_ABI_I64:
  case JC_ABI_U64:
  case JC_ABI_F64:
  case JC_ABI_PTR:
    t.size = 8;
    t.align = 8;
    break;
  case JC_ABI_VOID:
  case JC_ABI_STRUCT:
  default:
    t.align = 1;
    break;
  }
  return t;
}

void jc_abi_finish_struct(jc_abi_type *t, uint16_t size, uint16_t align,
                          const jc_abi_field *fields, uint8_t nfields) {
  memset(t, 0, sizeof *t);
  t->kind = JC_ABI_STRUCT;
  t->size = size;
  t->align = align ? align : 1;
  t->nfields = nfields > JC_ABI_MAX_FIELDS ? JC_ABI_MAX_FIELDS : nfields;
  if (fields != NULL) {
    for (uint8_t i = 0; i < t->nfields; i++) t->fields[i] = fields[i];
  }
}

jc_abi_platform jc_abi_host_platform(void) {
#if defined(_WIN32) && defined(__x86_64__)
  return JC_ABI_PLATFORM_WIN_X64;
#elif defined(_WIN32) && defined(__aarch64__)
  return JC_ABI_PLATFORM_WIN_ARM64;
#elif defined(__x86_64__)
  return JC_ABI_PLATFORM_SYSV_X86_64;
#elif defined(__aarch64__) && defined(__APPLE__)
  return JC_ABI_PLATFORM_APPLE_ARM64;
#elif defined(__aarch64__)
  return JC_ABI_PLATFORM_AAPCS64;
#elif defined(__riscv) && __riscv_xlen == 64
  return JC_ABI_PLATFORM_RISCV64;
#elif defined(__powerpc64__)
  return JC_ABI_PLATFORM_PPC64LE;
#else
  return JC_ABI_PLATFORM_SYSV_X86_64;
#endif
}

static uint16_t type_size(const jc_abi_type *t) {
  if (t == NULL) return 0;
  if (t->kind != JC_ABI_STRUCT) return jc_abi_scalar(t->kind).size;
  return t->size;
}

static uint16_t type_align(const jc_abi_type *t) {
  if (t == NULL) return 1;
  if (t->kind != JC_ABI_STRUCT) return jc_abi_scalar(t->kind).align;
  return t->align ? t->align : 1;
}

static int kind_is_float(jc_abi_kind k) { return k == JC_ABI_F32 || k == JC_ABI_F64; }

static jc_abi_type normalize_type(const jc_abi_type *t, int vararg) {
  if (t == NULL) return jc_abi_scalar(JC_ABI_VOID);
  jc_abi_type out = *t;
  if (!vararg || t->kind == JC_ABI_STRUCT || t->kind == JC_ABI_VOID) return out;
  switch (t->kind) {
  case JC_ABI_F32:
    return jc_abi_scalar(JC_ABI_F64);
  case JC_ABI_I8:
  case JC_ABI_I16:
  case JC_ABI_U8:
  case JC_ABI_U16:
    return jc_abi_scalar(JC_ABI_I32);
  default:
    return out;
  }
}

static int is_hfa(const jc_abi_type *t, uint16_t *elem_size, int *count) {
  if (t->kind != JC_ABI_STRUCT || t->nfields == 0 || t->nfields > 4) return 0;
  jc_abi_kind k = t->fields[0].kind;
  if (!kind_is_float(k)) return 0;
  uint16_t esz = k == JC_ABI_F32 ? 4 : 8;
  for (uint8_t i = 0; i < t->nfields; i++) {
    if (t->fields[i].kind != k) return 0;
    if (t->fields[i].offset != (uint16_t)(i * esz)) return 0;
    if (t->fields[i].size != esz) return 0;
  }
  if (t->size != (uint16_t)(t->nfields * esz)) return 0;
  *elem_size = esz;
  *count = t->nfields;
  return 1;
}

static int all_fields_float(const jc_abi_type *t) {
  if (t->kind != JC_ABI_STRUCT || t->nfields == 0) return 0;
  for (uint8_t i = 0; i < t->nfields; i++) {
    if (!kind_is_float(t->fields[i].kind)) return 0;
  }
  return 1;
}

/* System V AMD64 eightbyte classification. */
enum { SYSV_INT = 1, SYSV_SSE = 2 };

static int sysv_classes(const jc_abi_type *t, int *cls) {
  int chunks = (t->size + 7) / 8;
  if (chunks > 2) return 0;
  for (int c = 0; c < chunks; c++) {
    int cstart = c * 8;
    int cend = cstart + 8;
    int has_int = 0, has_sse = 0;
    for (uint8_t i = 0; i < t->nfields; i++) {
      const jc_abi_field *f = &t->fields[i];
      int fstart = f->offset;
      int fsize = f->size ? f->size : (int)jc_abi_scalar(f->kind).size;
      int fend = fstart + fsize;
      if (fend <= cstart || fstart >= cend) continue;
      if (kind_is_float(f->kind)) {
        if (f->offset % fsize != 0) return 0;
        has_sse = 1;
      } else {
        has_int = 1;
      }
    }
    if (has_int) cls[c] = SYSV_INT;
    else if (has_sse) cls[c] = SYSV_SSE;
    else cls[c] = SYSV_INT;
  }
  return chunks;
}

/* ------------------------------------------------------------ classifier */

typedef struct {
  jc_abi_signature *sig;
  jc_abi_platform plat;
  int gpr_used;
  int fpr_used;
  int pos_used;
  int stack_off;
  int error;
} classify_ctx;

static void add_slot(classify_ctx *c, jc_abi_slot_kind kind, int reg,
                     int size, int by_ref, int offset, int stack_off, int arg) {
  if (c->error) return;
  if (c->sig->nslots >= JC_ABI_MAX_SLOTS || size <= 0 || size > 8) {
    c->error = -2;
    return;
  }
  jc_abi_slot *s = &c->sig->slots[c->sig->nslots++];
  memset(s, 0, sizeof *s);
  s->kind = (uint8_t)kind;
  s->reg = (uint8_t)reg;
  s->size = (uint8_t)size;
  s->by_ref = (uint8_t)(by_ref ? 1 : 0);
  s->offset = (uint16_t)offset;
  s->stack_off = (uint16_t)stack_off;
  s->arg = (uint16_t)arg;
}

static int add_ret_slot(classify_ctx *c, jc_abi_slot_kind kind, int reg,
                        int size, int offset) {
  if (c->sig->nret >= 4) return -2;
  jc_abi_slot *s = &c->sig->ret_slots[c->sig->nret++];
  memset(s, 0, sizeof *s);
  s->kind = (uint8_t)kind;
  s->reg = (uint8_t)reg;
  s->size = (uint8_t)size;
  s->offset = (uint16_t)offset;
  return 0;
}

static int align_up_int(int v, int a) { return (v + a - 1) / a * a; }

static int alloc_stack_area(classify_ctx *c, int size, int align) {
  if (align < 8) align = 8;
  if (align > 16) align = 16;
  int off = align_up_int(c->stack_off, align);
  int inc = align_up_int(size > 0 ? size : 8, 8);
  c->stack_off = off + inc;
  if (c->stack_off > 1 << 20) {
    c->error = -2;
    return 0;
  }
  return off;
}

/* Apple arm64 packs non-variadic stack arguments at their natural
 * alignment and size, while variadic arguments still use 8-byte slots. */
static int alloc_arg_stack(classify_ctx *c, int size, int align, int is_vararg) {
  if (c->plat != JC_ABI_PLATFORM_APPLE_ARM64 || is_vararg)
    return alloc_stack_area(c, size, align);
  if (align < 1) align = 1;
  if (align > 16) align = 16;
  int off = align_up_int(c->stack_off, align);
  int inc = size > 0 ? size : 1;
  c->stack_off = off + inc;
  if (c->stack_off > 1 << 20) {
    c->error = -2;
    return 0;
  }
  return off;
}

static void classify_return(classify_ctx *c, const jc_abi_type *ret) {
  jc_abi_signature *sig = c->sig;
  if (ret == NULL || ret->kind == JC_ABI_VOID) return;
  int ts = type_size(ret);
  if (ret->kind != JC_ABI_STRUCT) {
    if (kind_is_float(ret->kind)) {
      if (add_ret_slot(c, JC_ABI_SLOT_FPR, 0, ts, 0) != 0) c->error = -2;
    } else {
      if (add_ret_slot(c, JC_ABI_SLOT_GPR, 0, ts, 0) != 0) c->error = -2;
    }
    return;
  }

  switch (c->plat) {
  case JC_ABI_PLATFORM_WIN_X64:
    if (ts == 1 || ts == 2 || ts == 4 || ts == 8) {
      if (add_ret_slot(c, JC_ABI_SLOT_GPR, 0, ts, 0) != 0) c->error = -2;
    } else {
      sig->ret_via_memory = 1;
      sig->hidden_ret_gpr = 0;
      c->gpr_used = 1;
      c->pos_used = 1;
    }
    return;
  case JC_ABI_PLATFORM_AAPCS64:
  case JC_ABI_PLATFORM_APPLE_ARM64:
  case JC_ABI_PLATFORM_WIN_ARM64: {
    uint16_t esz = 0;
    int count = 0;
    if (is_hfa(ret, &esz, &count)) {
      for (int i = 0; i < count; i++) {
        if (add_ret_slot(c, JC_ABI_SLOT_FPR, i, esz, ret->fields[i].offset) != 0) {
          c->error = -2;
          return;
        }
      }
      return;
    }
    if (ts > 16) {
      sig->ret_via_memory = 1;
      sig->hidden_ret_gpr = 8;
      return;
    }
    int chunks = (ts + 7) / 8;
    for (int i = 0; i < chunks; i++) {
      int sz = ts - i * 8;
      if (sz > 8) sz = 8;
      if (add_ret_slot(c, JC_ABI_SLOT_GPR, i, sz, i * 8) != 0) c->error = -2;
    }
    return;
  }
  case JC_ABI_PLATFORM_RISCV64:
  case JC_ABI_PLATFORM_PPC64LE: {
    if (ts > 16) {
      sig->ret_via_memory = 1;
      sig->hidden_ret_gpr = 0;
      c->gpr_used = 1;
      return;
    }
    int chunks = (ts + 7) / 8;
    int use_fpr = all_fields_float(ret);
    for (int i = 0; i < chunks; i++) {
      int sz = ts - i * 8;
      if (sz > 8) sz = 8;
      if (add_ret_slot(c, use_fpr ? JC_ABI_SLOT_FPR : JC_ABI_SLOT_GPR, i, sz, i * 8) != 0) {
        c->error = -2;
        return;
      }
    }
    return;
  }
  case JC_ABI_PLATFORM_SYSV_X86_64:
  default: {
    int cls[2] = {0, 0};
    int chunks = 0;
    if (ts <= 16) chunks = sysv_classes(ret, cls);
    if (chunks <= 0) {
      sig->ret_via_memory = 1;
      sig->hidden_ret_gpr = 0;
      c->gpr_used = 1;
      return;
    }
    int int_reg = 0, fpr_reg = 0;
    for (int i = 0; i < chunks; i++) {
      int sz = ts - i * 8;
      if (sz > 8) sz = 8;
      if (cls[i] == SYSV_SSE) {
        if (add_ret_slot(c, JC_ABI_SLOT_FPR, fpr_reg++, sz, i * 8) != 0) c->error = -2;
      } else {
        if (add_ret_slot(c, JC_ABI_SLOT_GPR, int_reg++, sz, i * 8) != 0) c->error = -2;
      }
    }
    return;
  }
  }
}

static void add_stack_scalar(classify_ctx *c, const jc_abi_type *t, int arg,
                             int is_vararg) {
  int off = alloc_arg_stack(c, type_size(t), type_align(t), is_vararg);
  add_slot(c, JC_ABI_SLOT_STACK, 0, type_size(t), 0, 0, off, arg);
}

static void add_byref_arg(classify_ctx *c, int arg, int max_gpr) {
  if (c->gpr_used < max_gpr) {
    add_slot(c, JC_ABI_SLOT_GPR, c->gpr_used++, 8, 1, 0, 0, arg);
  } else {
    int off = alloc_stack_area(c, 8, 8);
    add_slot(c, JC_ABI_SLOT_STACK, 0, 8, 1, 0, off, arg);
  }
}

static void classify_arg(classify_ctx *c, const jc_abi_type *t,
                         int is_vararg, int arg) {
  int ts = type_size(t);
  switch (c->plat) {
  case JC_ABI_PLATFORM_WIN_X64: {
    /* One shared 4-slot positional counter: integer, floating and
       by-reference arguments all consume a position in RCX/RDX/R8/R9
       (or XMM0..XMM3 at the same position). */
    int pos = c->pos_used++;
    if (t->kind != JC_ABI_STRUCT) {
      if (kind_is_float(t->kind)) {
        if (pos < 4) {
          add_slot(c, JC_ABI_SLOT_FPR, pos, ts, 0, 0, 0, arg);
          if (pos + 1 > c->fpr_used) c->fpr_used = pos + 1;
          /* The Windows x64 variadic ABI mirrors floating arguments in the
             corresponding integer register while one is still available. */
          if (is_vararg) {
            add_slot(c, JC_ABI_SLOT_GPR, pos, ts, 0, 0, 0, arg);
            if (pos + 1 > c->gpr_used) c->gpr_used = pos + 1;
          }
        } else {
          add_stack_scalar(c, t, arg, is_vararg);
        }
      } else if (pos < 4) {
        add_slot(c, JC_ABI_SLOT_GPR, pos, ts, 0, 0, 0, arg);
        if (pos + 1 > c->gpr_used) c->gpr_used = pos + 1;
      } else {
        add_stack_scalar(c, t, arg, is_vararg);
      }
      return;
    }
    if (ts == 1 || ts == 2 || ts == 4 || ts == 8) {
      if (pos < 4) {
        add_slot(c, JC_ABI_SLOT_GPR, pos, ts, 0, 0, 0, arg);
        if (pos + 1 > c->gpr_used) c->gpr_used = pos + 1;
      } else {
        add_stack_scalar(c, t, arg, is_vararg);
      }
    } else if (pos < 4) {
      add_slot(c, JC_ABI_SLOT_GPR, pos, 8, 1, 0, 0, arg);
      if (pos + 1 > c->gpr_used) c->gpr_used = pos + 1;
    } else {
      int off = alloc_stack_area(c, 8, 8);
      add_slot(c, JC_ABI_SLOT_STACK, 0, 8, 1, 0, off, arg);
    }
    return;
  }

  case JC_ABI_PLATFORM_AAPCS64:
  case JC_ABI_PLATFORM_APPLE_ARM64:
  case JC_ABI_PLATFORM_WIN_ARM64: {
    int force_stack = is_vararg && c->plat == JC_ABI_PLATFORM_APPLE_ARM64;
    if (t->kind != JC_ABI_STRUCT) {
      if (kind_is_float(t->kind)) {
        if (!force_stack && c->fpr_used < 8) {
          add_slot(c, JC_ABI_SLOT_FPR, c->fpr_used++, ts, 0, 0, 0, arg);
        } else {
          add_stack_scalar(c, t, arg, is_vararg);
        }
      } else if (!force_stack && c->gpr_used < 8) {
        add_slot(c, JC_ABI_SLOT_GPR, c->gpr_used++, ts, 0, 0, 0, arg);
      } else {
        add_stack_scalar(c, t, arg, is_vararg);
      }
      return;
    }
    uint16_t esz = 0;
    int count = 0;
    if (is_hfa(t, &esz, &count)) {
      if (!force_stack && c->fpr_used + count <= 8) {
        for (int i = 0; i < count; i++) {
          add_slot(c, JC_ABI_SLOT_FPR, c->fpr_used++, esz, 0,
                   t->fields[i].offset, 0, arg);
        }
      } else {
        int base = alloc_arg_stack(c, ts, type_align(t), is_vararg);
        for (int i = 0; i < count; i++) {
          add_slot(c, JC_ABI_SLOT_STACK, 0, esz, 0,
                   t->fields[i].offset, base + t->fields[i].offset, arg);
        }
      }
      return;
    }
    if (ts > 16) {
      add_byref_arg(c, arg, 8);
      return;
    }
    int chunks = (ts + 7) / 8;
    if (!force_stack && c->gpr_used + chunks <= 8) {
      for (int i = 0; i < chunks; i++) {
        int sz = ts - i * 8;
        if (sz > 8) sz = 8;
        add_slot(c, JC_ABI_SLOT_GPR, c->gpr_used++, sz, 0, i * 8, 0, arg);
      }
    } else {
      int base = alloc_arg_stack(c, ts, type_align(t), is_vararg);
      for (int i = 0; i < chunks; i++) {
        int sz = ts - i * 8;
        if (sz > 8) sz = 8;
        add_slot(c, JC_ABI_SLOT_STACK, 0, sz, 0, i * 8, base + i * 8, arg);
      }
    }
    return;
  }

  case JC_ABI_PLATFORM_RISCV64:
  case JC_ABI_PLATFORM_PPC64LE: {
    int max_gpr = 8;
    int max_fpr = c->plat == JC_ABI_PLATFORM_PPC64LE ? 13 : 8;
    if (t->kind != JC_ABI_STRUCT) {
      if (kind_is_float(t->kind)) {
        if (c->fpr_used < max_fpr) {
          add_slot(c, JC_ABI_SLOT_FPR, c->fpr_used++, ts, 0, 0, 0, arg);
        } else {
          add_stack_scalar(c, t, arg, is_vararg);
        }
      } else if (c->gpr_used < max_gpr) {
        add_slot(c, JC_ABI_SLOT_GPR, c->gpr_used++, ts, 0, 0, 0, arg);
      } else {
        add_stack_scalar(c, t, arg, is_vararg);
      }
      return;
    }
    if (ts > 16) {
      add_byref_arg(c, arg, max_gpr);
      return;
    }
    int chunks = (ts + 7) / 8;
    int use_fpr = all_fields_float(t);
    if (!use_fpr && c->gpr_used + chunks <= max_gpr) {
      for (int i = 0; i < chunks; i++) {
        int sz = ts - i * 8;
        if (sz > 8) sz = 8;
        add_slot(c, JC_ABI_SLOT_GPR, c->gpr_used++, sz, 0, i * 8, 0, arg);
      }
    } else if (use_fpr && c->fpr_used + chunks <= max_fpr) {
      for (int i = 0; i < chunks; i++) {
        int sz = ts - i * 8;
        if (sz > 8) sz = 8;
        add_slot(c, JC_ABI_SLOT_FPR, c->fpr_used++, sz, 0, i * 8, 0, arg);
      }
    } else {
      int base = alloc_stack_area(c, ts, type_align(t));
      for (int i = 0; i < chunks; i++) {
        int sz = ts - i * 8;
        if (sz > 8) sz = 8;
        add_slot(c, JC_ABI_SLOT_STACK, 0, sz, 0, i * 8, base + i * 8, arg);
      }
    }
    return;
  }

  case JC_ABI_PLATFORM_SYSV_X86_64:
  default:
    if (t->kind != JC_ABI_STRUCT) {
      if (kind_is_float(t->kind)) {
        if (c->fpr_used < 8) {
          add_slot(c, JC_ABI_SLOT_FPR, c->fpr_used++, ts, 0, 0, 0, arg);
        } else {
          add_stack_scalar(c, t, arg, is_vararg);
        }
      } else if (c->gpr_used < 6) {
        add_slot(c, JC_ABI_SLOT_GPR, c->gpr_used++, ts, 0, 0, 0, arg);
      } else {
        add_stack_scalar(c, t, arg, is_vararg);
      }
      return;
    }
    if (ts > 16) {
      /* System V passes MEMORY-class aggregates by value on the stack. */
      int base = alloc_stack_area(c, ts, type_align(t));
      int chunks = (ts + 7) / 8;
      for (int i = 0; i < chunks; i++) {
        int sz = ts - i * 8;
        if (sz > 8) sz = 8;
        add_slot(c, JC_ABI_SLOT_STACK, 0, sz, 0, i * 8, base + i * 8, arg);
      }
      return;
    }
    int cls[2] = {0, 0};
    int chunks = sysv_classes(t, cls);
    if (chunks <= 0) {
      int base = alloc_stack_area(c, ts, type_align(t));
      int nchunks = (ts + 7) / 8;
      for (int i = 0; i < nchunks; i++) {
        int sz = ts - i * 8;
        if (sz > 8) sz = 8;
        add_slot(c, JC_ABI_SLOT_STACK, 0, sz, 0, i * 8, base + i * 8, arg);
      }
      return;
    }
    int need_g = 0, need_f = 0;
    for (int i = 0; i < chunks; i++) {
      if (cls[i] == SYSV_SSE) need_f++;
      else need_g++;
    }
    if (c->gpr_used + need_g <= 6 && c->fpr_used + need_f <= 8) {
      for (int i = 0; i < chunks; i++) {
        int sz = ts - i * 8;
        if (sz > 8) sz = 8;
        if (cls[i] == SYSV_SSE) {
          add_slot(c, JC_ABI_SLOT_FPR, c->fpr_used++, sz, 0, i * 8, 0, arg);
        } else {
          add_slot(c, JC_ABI_SLOT_GPR, c->gpr_used++, sz, 0, i * 8, 0, arg);
        }
      }
    } else {
      int base = alloc_stack_area(c, ts, type_align(t));
      for (int i = 0; i < chunks; i++) {
        int sz = ts - i * 8;
        if (sz > 8) sz = 8;
        add_slot(c, JC_ABI_SLOT_STACK, 0, sz, 0, i * 8, base + i * 8, arg);
      }
    }
    return;
  }
}

int jc_abi_classify(jc_abi_platform platform,
                    const jc_abi_type *ret,
                    const jc_abi_type *args, int nargs, int nfixed,
                    jc_abi_signature *out) {
  if (out == NULL || nargs < 0 || (nargs > 0 && args == NULL)) return -1;
  if (nfixed > nargs) return -1;
  memset(out, 0, sizeof *out);
  if (platform == JC_ABI_PLATFORM_AUTO) platform = jc_abi_host_platform();
  out->platform = platform;
  out->nfixed = nfixed;
  out->stack_align = 16;

  classify_ctx c;
  memset(&c, 0, sizeof c);
  c.sig = out;
  c.plat = platform;
  classify_return(&c, ret);
  if (c.error) return c.error;

  for (int i = 0; i < nargs; i++) {
    if (args[i].kind == JC_ABI_VOID) return -1;
    int vararg = nfixed >= 0 && i >= nfixed;
    jc_abi_type eff = normalize_type(&args[i], vararg);
    classify_arg(&c, &eff, vararg, i);
    if (c.error) return c.error;
  }
  out->n_gpr = c.gpr_used;
  out->n_fpr = c.fpr_used;
  out->stack_size = align_up_int(c.stack_off, 8);
  return 0;
}

/* ---------------------------------------------------------- assembly shims */

#if defined(__APPLE__)
/* Mach-O prefixes C symbols with an underscore; ELF does not. */
#define JC_ABI_RAW_SYM "_jc_abi_call_raw"
#else
#define JC_ABI_RAW_SYM "jc_abi_call_raw"
#endif

#if defined(__x86_64__) && !defined(_WIN32)
__asm__(
    ".text\n"
    ".globl " JC_ABI_RAW_SYM "\n"
    JC_ABI_RAW_SYM ":\n"
    ".cfi_startproc\n"
    "  pushq %rbp\n"
    ".cfi_def_cfa_offset 16\n"
    ".cfi_offset %rbp, -16\n"
    "  movq %rsp, %rbp\n"
    ".cfi_def_cfa_register %rbp\n"
    "  pushq %rbx\n"
    ".cfi_offset %rbx, -24\n"
    "  pushq %r12\n"
    ".cfi_offset %r12, -32\n"
    "  movq %rdi, %rbx\n"
    "  movq 0(%rbx), %r12\n"
    "  movl 200(%rbx), %eax\n"
    "  addq $15, %rax\n"
    "  andq $-16, %rax\n"
    "  subq %rax, %rsp\n"
    "  movq 192(%rbx), %rsi\n"
    "  movq %rsp, %rdi\n"
    "  movl 200(%rbx), %ecx\n"
    "  cld\n"
    "  rep movsb\n"
    "  movsd 88(%rbx), %xmm0\n"
    "  movsd 96(%rbx), %xmm1\n"
    "  movsd 104(%rbx), %xmm2\n"
    "  movsd 112(%rbx), %xmm3\n"
    "  movsd 120(%rbx), %xmm4\n"
    "  movsd 128(%rbx), %xmm5\n"
    "  movsd 136(%rbx), %xmm6\n"
    "  movsd 144(%rbx), %xmm7\n"
    "  movq 8(%rbx), %rdi\n"
    "  movq 16(%rbx), %rsi\n"
    "  movq 24(%rbx), %rdx\n"
    "  movq 32(%rbx), %rcx\n"
    "  movq 40(%rbx), %r8\n"
    "  movq 48(%rbx), %r9\n"
    "  movl 204(%rbx), %eax\n"
    "  callq *%r12\n"
    "  movq %rax, 216(%rbx)\n"
    "  movq %rdx, 224(%rbx)\n"
    "  movsd %xmm0, 248(%rbx)\n"
    "  movsd %xmm1, 256(%rbx)\n"
    "  movq %rbp, %rsp\n"
    "  movq -8(%rbp), %rbx\n"
    "  movq -16(%rbp), %r12\n"
    "  popq %rbp\n"
    ".cfi_def_cfa %rsp, 8\n"
    "  retq\n"
    ".cfi_endproc\n"
);
#define JC_ABI_ASM_HOST 1
#define JC_ABI_ASM_X86_64_SYSV 1
#elif defined(_WIN32) && defined(__x86_64__)
__asm__(
    ".text\n"
    ".globl jc_abi_call_raw\n"
    ".def jc_abi_call_raw; .scl 2; .type 32; .endef\n"
    ".seh_proc jc_abi_call_raw\n"
    "jc_abi_call_raw:\n"
    "  pushq %rbp\n"
    "  .seh_pushreg %rbp\n"
    "  pushq %rbx\n"
    "  .seh_pushreg %rbx\n"
    "  pushq %r12\n"
    "  .seh_pushreg %r12\n"
    "  subq $2080, %rsp\n"
    "  .seh_stackalloc 2080\n"
    "  .seh_endprologue\n"
    "  movq %rcx, %rbx\n"
    "  movq 0(%rbx), %r12\n"
    "  xorl %eax, %eax\n"
    "  movq %rax, 0(%rsp)\n"
    "  movq %rax, 8(%rsp)\n"
    "  movq %rax, 16(%rsp)\n"
    "  movq %rax, 24(%rsp)\n"
    "  leaq 32(%rsp), %rdi\n"
    "  movq 192(%rbx), %rsi\n"
    "  movl 200(%rbx), %ecx\n"
    "  cld\n"
    "  rep movsb\n"
    "  movsd 88(%rbx), %xmm0\n"
    "  movsd 96(%rbx), %xmm1\n"
    "  movsd 104(%rbx), %xmm2\n"
    "  movsd 112(%rbx), %xmm3\n"
    "  movq 8(%rbx), %rcx\n"
    "  movq 16(%rbx), %rdx\n"
    "  movq 24(%rbx), %r8\n"
    "  movq 32(%rbx), %r9\n"
    "  callq *%r12\n"
    "  movq %rax, 216(%rbx)\n"
    "  movsd %xmm0, 248(%rbx)\n"
    "  addq $2080, %rsp\n"
    "  popq %r12\n"
    "  popq %rbx\n"
    "  popq %rbp\n"
    "  retq\n"
    ".seh_endproc\n");
#define JC_ABI_ASM_HOST 1
#define JC_ABI_ASM_X86_64_WIN 1
#elif defined(__aarch64__) && !defined(_WIN32)
__asm__(
    ".text\n"
    ".globl " JC_ABI_RAW_SYM "\n"
    JC_ABI_RAW_SYM ":\n"
    ".cfi_startproc\n"
    "  stp x29, x30, [sp, #-16]!\n"
    ".cfi_def_cfa_offset 16\n"
    ".cfi_offset 29, -16\n"
    ".cfi_offset 30, -8\n"
    "  mov x29, sp\n"
    ".cfi_def_cfa_register 29\n"
    "  stp x19, x20, [sp, #-16]!\n"
    ".cfi_offset 19, -32\n"
    ".cfi_offset 20, -24\n"
    "  mov x19, x0\n"
    "  ldr x20, [x19, #0]\n"
    "  ldr w9, [x19, #200]\n"
    "  add w9, w9, #15\n"
    "  and w9, w9, #-16\n"
    "  sub sp, sp, x9\n"
    "  ldr x10, [x19, #192]\n"
    "  mov x11, sp\n"
    "  ldr w12, [x19, #200]\n"
    "  cbz w12, 2f\n"
    "1:\n"
    "  ldrb w13, [x10], #1\n"
    "  strb w13, [x11], #1\n"
    "  subs w12, w12, #1\n"
    "  b.ne 1b\n"
    "2:\n"
    "  ldr d0, [x19, #88]\n"
    "  ldr d1, [x19, #96]\n"
    "  ldr d2, [x19, #104]\n"
    "  ldr d3, [x19, #112]\n"
    "  ldr d4, [x19, #120]\n"
    "  ldr d5, [x19, #128]\n"
    "  ldr d6, [x19, #136]\n"
    "  ldr d7, [x19, #144]\n"
    "  ldr x0, [x19, #8]\n"
    "  ldr x1, [x19, #16]\n"
    "  ldr x2, [x19, #24]\n"
    "  ldr x3, [x19, #32]\n"
    "  ldr x4, [x19, #40]\n"
    "  ldr x5, [x19, #48]\n"
    "  ldr x6, [x19, #56]\n"
    "  ldr x7, [x19, #64]\n"
    "  ldr x8, [x19, #72]\n"
    "  blr x20\n"
    "  str x0, [x19, #216]\n"
    "  str x1, [x19, #224]\n"
    "  str d0, [x19, #248]\n"
    "  str d1, [x19, #256]\n"
    "  str d2, [x19, #264]\n"
    "  str d3, [x19, #272]\n"
    "  ldp x19, x20, [x29, #-16]\n"
    "  mov sp, x29\n"
    "  ldp x29, x30, [sp], #16\n"
    "  ret\n"
    ".cfi_endproc\n"
);
#define JC_ABI_ASM_HOST 1
#define JC_ABI_ASM_ARM64 1
#elif defined(__riscv) && __riscv_xlen == 64
__asm__(
    ".text\n"
    ".globl " JC_ABI_RAW_SYM "\n"
    JC_ABI_RAW_SYM ":\n"
    ".cfi_startproc\n"
    "  addi sp, sp, -32\n"
    ".cfi_def_cfa_offset 32\n"
    "  sd ra, 24(sp)\n"
    ".cfi_offset 1, -8\n"
    "  sd s0, 16(sp)\n"
    ".cfi_offset 8, -16\n"
    "  sd s1, 8(sp)\n"
    ".cfi_offset 9, -24\n"
    "  sd s2, 0(sp)\n"
    ".cfi_offset 18, -32\n"
    "  mv s0, a0\n"
    "  ld s1, 0(s0)\n"
    "  mv s2, sp\n"
    ".cfi_def_cfa 18, 32\n"
    "  lw t0, 200(s0)\n"
    "  addi t0, t0, 15\n"
    "  andi t0, t0, -16\n"
    "  sub sp, sp, t0\n"
    "  ld t1, 192(s0)\n"
    "  mv t2, sp\n"
    "  lw t3, 200(s0)\n"
    "  beqz t3, 2f\n"
    "1:\n"
    "  lb t4, 0(t1)\n"
    "  sb t4, 0(t2)\n"
    "  addi t1, t1, 1\n"
    "  addi t2, t2, 1\n"
    "  addi t3, t3, -1\n"
    "  bnez t3, 1b\n"
    "2:\n"
    "  fld fa0, 88(s0)\n"
    "  fld fa1, 96(s0)\n"
    "  fld fa2, 104(s0)\n"
    "  fld fa3, 112(s0)\n"
    "  fld fa4, 120(s0)\n"
    "  fld fa5, 128(s0)\n"
    "  fld fa6, 136(s0)\n"
    "  fld fa7, 144(s0)\n"
    "  ld a0, 8(s0)\n"
    "  ld a1, 16(s0)\n"
    "  ld a2, 24(s0)\n"
    "  ld a3, 32(s0)\n"
    "  ld a4, 40(s0)\n"
    "  ld a5, 48(s0)\n"
    "  ld a6, 56(s0)\n"
    "  ld a7, 64(s0)\n"
    "  jalr ra, 0(s1)\n"
    "  sd a0, 216(s0)\n"
    "  sd a1, 224(s0)\n"
    "  fsd fa0, 248(s0)\n"
    "  fsd fa1, 256(s0)\n"
    "  mv sp, s2\n"
    "  ld ra, 24(sp)\n"
    "  ld s0, 16(sp)\n"
    "  ld s1, 8(sp)\n"
    "  ld s2, 0(sp)\n"
    "  addi sp, sp, 32\n"
    ".cfi_def_cfa_offset 0\n"
    "  ret\n"
    ".cfi_endproc\n");
#define JC_ABI_ASM_HOST 1
#define JC_ABI_ASM_RISCV 1
#endif

#ifdef JC_ABI_ASM_HOST
extern void jc_abi_call_raw(jc_abi_call_frame *frame);
#endif

int jc_abi_call_supported(jc_abi_platform platform) {
#ifdef JC_ABI_ASM_HOST
  jc_abi_platform host = jc_abi_host_platform();
  if (platform == JC_ABI_PLATFORM_AUTO) platform = host;
  if (platform != host) return 0;
#if defined(JC_ABI_ASM_X86_64_SYSV)
  return host == JC_ABI_PLATFORM_SYSV_X86_64;
#elif defined(JC_ABI_ASM_X86_64_WIN)
  return host == JC_ABI_PLATFORM_WIN_X64;
#elif defined(JC_ABI_ASM_ARM64)
  return host == JC_ABI_PLATFORM_AAPCS64 || host == JC_ABI_PLATFORM_APPLE_ARM64;
#elif defined(JC_ABI_ASM_RISCV)
  return host == JC_ABI_PLATFORM_RISCV64;
#endif
#else
  (void)platform;
  return 0;
#endif
}

static int load_le(const void *p, int n, uint64_t *out) {
  uint64_t v = 0;
  if (n < 0 || n > 8) return -1;
  memcpy(&v, p, (size_t)n);
  *out = v;
  return 0;
}

/* Convert a variadic argument to the C default-promoted representation. */
static int promoted_value(const jc_abi_type *t, const jc_abi_value *src,
                          void *scratch, jc_abi_value *dst) {
  jc_abi_type pt = normalize_type(t, 1);
  if (pt.kind == t->kind && pt.size == t->size) {
    *dst = *src;
    return 0;
  }
  if (src->data == NULL || src->size < t->size) return -1;
  if (t->kind == JC_ABI_F32 && pt.kind == JC_ABI_F64) {
    float f = 0;
    double d = 0;
    memcpy(&f, src->data, sizeof f);
    d = (double)f;
    memcpy(scratch, &d, sizeof d);
    dst->data = scratch;
    dst->size = sizeof d;
    return 0;
  }
  /* Narrow integers promote to int32. */
  int32_t v = 0;
  if (t->kind == JC_ABI_I8) {
    int8_t x = 0;
    memcpy(&x, src->data, 1);
    v = x;
  } else if (t->kind == JC_ABI_U8) {
    uint8_t x = 0;
    memcpy(&x, src->data, 1);
    v = x;
  } else if (t->kind == JC_ABI_I16) {
    int16_t x = 0;
    memcpy(&x, src->data, 2);
    v = x;
  } else if (t->kind == JC_ABI_U16) {
    uint16_t x = 0;
    memcpy(&x, src->data, 2);
    v = x;
  } else {
    return -1;
  }
  memcpy(scratch, &v, sizeof v);
  dst->data = scratch;
  dst->size = sizeof v;
  return 0;
}

int jc_abi_call(void *fn,
                const jc_abi_type *ret,
                const jc_abi_type *args, int nargs, int nfixed,
                const jc_abi_value *argvals,
                void *retval) {
  if (fn == NULL) return -1;
  if (nargs > 0 && (args == NULL || argvals == NULL)) return -1;
  jc_abi_platform host = jc_abi_host_platform();
  if (!jc_abi_call_supported(host)) return -3;

  jc_abi_signature sig;
  int err = jc_abi_classify(host, ret, args, nargs, nfixed, &sig);
  if (err != 0) return err;
  if (host == JC_ABI_PLATFORM_WIN_X64 && sig.stack_size > 2048) return -3;
  if (sig.ret_via_memory && retval == NULL) return -1;

  jc_abi_value *vals = NULL;
  jc_abi_type *ptypes = NULL;
  unsigned char *promoted = NULL;
  int rc = -1;
  if (nargs > 0) {
    vals = (jc_abi_value *)calloc((size_t)nargs, sizeof *vals);
    ptypes = (jc_abi_type *)calloc((size_t)nargs, sizeof *ptypes);
    promoted = (unsigned char *)calloc((size_t)nargs, 16);
    if (!vals || !ptypes || !promoted) goto done;
    for (int i = 0; i < nargs; i++) {
      int vararg = nfixed >= 0 && i >= nfixed;
      ptypes[i] = normalize_type(&args[i], vararg);
      if (args[i].kind == JC_ABI_STRUCT || !vararg) {
        vals[i] = argvals[i];
      } else {
        if (promoted_value(&args[i], &argvals[i], promoted + (size_t)i * 16, &vals[i]) != 0)
          goto done;
      }
    }
  }

  jc_abi_call_frame frame;
  memset(&frame, 0, sizeof frame);
  frame.fn = fn;
  frame.n_fpr = (uint32_t)sig.n_fpr;
  unsigned char *stack = NULL;
  if (sig.stack_size > 0) {
    stack = (unsigned char *)calloc((size_t)sig.stack_size + 16, 1);
    if (!stack) goto done;
  }
  frame.stack_data = stack;
  frame.stack_size = (uint32_t)sig.stack_size;

  if (sig.ret_via_memory) {
    frame.gpr[sig.hidden_ret_gpr] = (uint64_t)(uintptr_t)retval;
  }

  for (int i = 0; i < sig.nslots; i++) {
    jc_abi_slot *s = &sig.slots[i];
    if (s->arg >= (uint16_t)nargs) {
      rc = -1;
      goto cleanup;
    }
    const jc_abi_value *v = &vals[s->arg];
    uint64_t bits = 0;
    if (s->by_ref) {
      if (v->data == NULL) {
        rc = -1;
        goto cleanup;
      }
      bits = (uint64_t)(uintptr_t)v->data;
    } else {
      if (v->data == NULL) {
        rc = -1;
        goto cleanup;
      }
      int avail = (int)v->size - s->offset;
      int n = s->size;
      if (avail < n) {
        rc = -1;
        goto cleanup;
      }
      if (load_le((const unsigned char *)v->data + s->offset, n, &bits) != 0) {
        rc = -1;
        goto cleanup;
      }
    }
    switch (s->kind) {
    case JC_ABI_SLOT_GPR:
      if (s->reg >= JC_ABI_MAX_GPR) {
        rc = -1;
        goto cleanup;
      }
      frame.gpr[s->reg] = bits;
      break;
    case JC_ABI_SLOT_FPR:
      if (s->reg >= JC_ABI_MAX_FPR) {
        rc = -1;
        goto cleanup;
      }
      frame.fpr[s->reg] = bits;
      break;
    case JC_ABI_SLOT_STACK:
      if (stack == NULL || (int)s->stack_off + s->size > sig.stack_size) {
        rc = -1;
        goto cleanup;
      }
      if (s->by_ref) memcpy(stack + s->stack_off, &bits, 8);
      else memcpy(stack + s->stack_off, &bits, s->size);
      break;
    default:
      rc = -1;
      goto cleanup;
    }
  }

#ifdef JC_ABI_ASM_HOST
  jc_abi_call_raw(&frame);
#endif

  if (ret != NULL && ret->kind != JC_ABI_VOID && !sig.ret_via_memory) {
    if (retval == NULL) {
      rc = -1;
      goto cleanup;
    }
    int rsz = ret->kind == JC_ABI_STRUCT ? ret->size : type_size(ret);
    memset(retval, 0, (size_t)rsz);
    for (int i = 0; i < sig.nret; i++) {
      jc_abi_slot *s = &sig.ret_slots[i];
      uint64_t bits = s->kind == JC_ABI_SLOT_FPR ? frame.ret_fpr[s->reg] : frame.ret_gpr[s->reg];
      if ((int)s->offset + s->size > rsz) {
        rc = -1;
        goto cleanup;
      }
      memcpy((unsigned char *)retval + s->offset, &bits, s->size);
    }
  }
  rc = 0;

cleanup:
  free(stack);
done:
  free(vals);
  free(ptypes);
  free(promoted);
  return rc;
}

#ifndef JC_PS_INTERNAL_H
#define JC_PS_INTERNAL_H
#include "jc.h"
#include "jc_ps_consts.h"

#define JC_PS_A14 int64_t a0, int64_t a1, int64_t a2, int64_t a3, int64_t a4, int64_t a5, int64_t a6, int64_t a7, int64_t a8, int64_t a9, int64_t a10, int64_t a11, int64_t a12, int64_t a13

int64_t jc_pr_dispatch(int32_t op, int64_t o, JC_PS_A14);
int64_t jc_snd_dispatch(int32_t op, int64_t o, JC_PS_A14);
int64_t jc_pr_static_obj_spec(const char *spec);
int64_t jc_snd_static_obj_spec(const char *spec);
int64_t jc_ps_static_obj(int32_t idx);
int64_t jc_ps_static_str(int32_t idx);
int64_t jc_ps_obj_toString(int64_t o);
#endif

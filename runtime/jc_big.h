#ifndef JC_BIG_H
#define JC_BIG_H

#include <stdint.h>

void jc_bigint_init(int64_t self, int64_t s);
int64_t jc_bigint_add(int64_t o, int64_t other);
int64_t jc_bigint_subtract(int64_t o, int64_t other);
int64_t jc_bigint_multiply(int64_t o, int64_t other);
int64_t jc_bigint_divide(int64_t o, int64_t other);
int64_t jc_bigint_remainder(int64_t o, int64_t other);
int64_t jc_bigint_mod(int64_t o, int64_t other);
int64_t jc_bigint_negate(int64_t o);
int64_t jc_bigint_abs(int64_t o);
int32_t jc_bigint_signum(int64_t o);
int32_t jc_bigint_compareTo(int64_t o, int64_t other);
int64_t jc_bigint_add(int64_t o, int64_t other);
int64_t jc_bigint_subtract(int64_t o, int64_t other);
int64_t jc_bigint_multiply(int64_t o, int64_t other);
int64_t jc_bigint_divide(int64_t o, int64_t other);
int64_t jc_bigint_remainder(int64_t o, int64_t other);
int64_t jc_bigint_mod(int64_t o, int64_t other);
int64_t jc_bigint_negate(int64_t o);
int64_t jc_bigint_abs(int64_t o);
int32_t jc_bigint_signum(int64_t o);
int32_t jc_bigint_compareTo(int64_t o, int64_t other);
int64_t jc_bigint_valueOf(int64_t v);
int32_t jc_bigint_bitLength(int64_t o);
int32_t jc_bigint_intValue(int64_t o);
int64_t jc_bigint_longValue(int64_t o);
int64_t jc_bigint_toString(int64_t o);
int64_t jc_bigint_zero(void);
int64_t jc_bigint_one(void);
int64_t jc_bigint_ten(void);

void jc_bigdec_init(int64_t self, int64_t s);
int64_t jc_bigdec_add(int64_t o, int64_t other);
int64_t jc_bigdec_subtract(int64_t o, int64_t other);
int64_t jc_bigdec_multiply(int64_t o, int64_t other);
int64_t jc_bigdec_divide(int64_t o, int64_t other, int32_t scale, int32_t mode);
int64_t jc_bigdec_divide_exact(int64_t o, int64_t other);
int64_t jc_bigdec_divide_mode(int64_t o, int64_t other, int32_t mode);
int64_t jc_bigdec_negate(int64_t o);
int64_t jc_bigdec_abs(int64_t o);
int32_t jc_bigdec_signum(int64_t o);
int32_t jc_bigdec_scale(int64_t o);
void jc_bigdec_set_long(int64_t self, int64_t v);
int64_t jc_bigdec_setScale(int64_t o, int32_t scale);
int64_t jc_bigdec_setScale_mode(int64_t o, int32_t scale, int32_t mode);
int64_t jc_bigdec_valueOf(long long v);
int64_t jc_bigdec_valueOf_double(int64_t bits);
int32_t jc_bigdec_equals(int64_t o, int64_t other);
int32_t jc_bigdec_hashCode(int64_t o);
int64_t jc_bigdec_longValue(int64_t o);
int32_t jc_bigdec_intValue(int64_t o);
int64_t jc_bigdec_add(int64_t o, int64_t other);
int64_t jc_bigdec_subtract(int64_t o, int64_t other);
int64_t jc_bigdec_multiply(int64_t o, int64_t other);
int64_t jc_bigdec_divide(int64_t o, int64_t other, int32_t scale, int32_t mode);
int64_t jc_bigdec_divide_exact(int64_t o, int64_t other);
int64_t jc_bigdec_divide_mode(int64_t o, int64_t other, int32_t mode);
int64_t jc_bigdec_negate(int64_t o);
int64_t jc_bigdec_abs(int64_t o);
int32_t jc_bigdec_signum(int64_t o);
int32_t jc_bigdec_scale(int64_t o);
int64_t jc_bigdec_setScale(int64_t o, int32_t scale);
int64_t jc_bigdec_setScale_mode(int64_t o, int32_t scale, int32_t mode);
int64_t jc_bigdec_valueOf(long long v);
int64_t jc_bigdec_valueOf_double(int64_t bits);
int32_t jc_bigdec_equals(int64_t o, int64_t other);
int32_t jc_bigdec_hashCode(int64_t o);
int64_t jc_bigdec_toString(int64_t o);
int32_t jc_bigdec_compareTo(int64_t o, int64_t other);
int64_t jc_bigdec_toBigInteger(int64_t o);
int64_t jc_bigdec_double(int64_t o);
int64_t jc_bigdec_zero(void);
int64_t jc_bigdec_one(void);
int64_t jc_bigdec_ten(void);

#endif

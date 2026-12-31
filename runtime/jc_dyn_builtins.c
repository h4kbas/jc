/* Runtime dispatch for JDK builtin methods used by the dynamic bytecode interpreter.
 * Generated from core internal/compile intrinsic metadata. */
#include <stdint.h>
#include <stddef.h>
#include <string.h>

typedef struct JcDynBuiltinCall {
  int64_t args[16];
  int32_t argc;
  void *caller_cls;
  void *owner_cls;
} JcDynBuiltinCall;

void *jc_class_for_name(const char *name);

extern int64_t jc_module_isExported2(int64_t, int64_t, int64_t);
extern int64_t jc_module_isOpen2(int64_t, int64_t, int64_t);
extern int64_t jc_layer_boot(void);
extern int64_t jc_layer_configuration(int64_t);
extern int64_t jc_layer_define_many(int64_t, int64_t, int64_t);
extern int64_t jc_layer_define_many_static(int64_t, int64_t, int64_t);
extern int64_t jc_layer_define_one(int64_t, int64_t, int64_t);
extern int64_t jc_layer_define_one_static(int64_t, int64_t, int64_t);
extern int64_t jc_layer_empty(void);
extern int64_t jc_layer_findLoader(int64_t, int64_t);
extern int64_t jc_layer_findModule(int64_t, int64_t);
extern int64_t jc_layer_modules(int64_t);
extern int64_t jc_layer_parents(int64_t);
extern int64_t jc_layer_controller_layer(int64_t);
extern int64_t jc_layer_toString(int64_t);
extern int64_t jc_config_empty(void);
extern int64_t jc_config_findModule(int64_t, int64_t);
extern int64_t jc_config_modules(int64_t);
extern int64_t jc_config_parents(int64_t);
extern int64_t jc_config_resolve3(int64_t, int64_t, int64_t);
extern int64_t jc_config_resolve4(int64_t, int64_t, int64_t, int64_t);
extern int64_t jc_config_resolve_and_bind3(int64_t, int64_t, int64_t);
extern int64_t jc_config_resolve_and_bind4(int64_t, int64_t, int64_t, int64_t);
extern int32_t jc_md_equals(int64_t, int64_t);
extern int64_t jc_md_exports(int64_t);
extern int32_t jc_md_hashCode(int64_t);
extern int32_t jc_md_isAutomatic(int64_t);
extern int32_t jc_md_isOpen(int64_t);
extern int64_t jc_md_mainClass(int64_t);
extern int64_t jc_md_modifiers(int64_t);
extern int64_t jc_md_name(int64_t);
extern int64_t jc_md_opens(int64_t);
extern int64_t jc_md_packages(int64_t);
extern int64_t jc_md_provides(int64_t);
extern int64_t jc_md_rawVersion(int64_t);
extern int64_t jc_md_requires(int64_t);
extern int64_t jc_md_toNameAndVersion(int64_t);
extern int64_t jc_md_toString(int64_t);
extern int64_t jc_md_uses(int64_t);
extern int64_t jc_md_version(int64_t);
extern int64_t jc_mf_find(int64_t, int64_t);
extern int64_t jc_mf_findAll(int64_t);
extern int64_t jc_mf_of(int64_t);
extern int64_t jc_mf_ofSystem(void);
extern int64_t jc_mref_descriptor(int64_t);
extern int64_t jc_mref_location(int64_t);
extern int32_t jc_rm_equals(int64_t, int64_t);
extern int32_t jc_rm_hashCode(int64_t);
extern int64_t jc_rm_name(int64_t);
extern int64_t jc_rm_reference(int64_t);
extern int64_t jc_rm_toString(int64_t);
extern int64_t jc_annotated_array_getComponent(int64_t);
extern int64_t jc_annotated_param_getArgs(int64_t);
extern int64_t jc_annotated_param_getOwner(int64_t);
extern int64_t jc_annotated_type_getAnnotation(int64_t, int64_t);
extern int64_t jc_annotated_type_getAnnotations(int64_t);
extern int64_t jc_annotated_type_getAnnotationsByType(int64_t, int64_t);
extern int64_t jc_annotated_type_getDeclaredAnnotationsByType(int64_t, int64_t);
extern int64_t jc_annotated_type_getOwner(int64_t);
extern int64_t jc_annotated_type_getType(int64_t);
extern int32_t jc_annotated_type_isAnnotationPresent(int64_t, int64_t);
extern int64_t jc_annotated_typevar_getBounds(int64_t);
extern int64_t jc_annotated_wildcard_getLower(int64_t);
extern int64_t jc_annotated_wildcard_getUpper(int64_t);
extern int64_t jc_array_newInstance(int64_t, int32_t);
extern void jc_arraycopy(int64_t, int32_t, int64_t, int32_t, int32_t);
extern int32_t jc_arraylength(int64_t);
extern int64_t jc_arrays_as_list(int64_t);
extern int32_t jc_arrays_binary_search(int64_t, int32_t, int32_t, int64_t, int64_t, int32_t);
extern int32_t jc_arrays_binary_search_all(int64_t, int64_t, int64_t, int32_t);
extern int64_t jc_arrays_copy_of(int64_t, int32_t);
extern int64_t jc_arrays_copy_of_range(int64_t, int32_t, int32_t);
extern int32_t jc_arrays_deep_equals(int64_t, int64_t);
extern int64_t jc_arrays_deep_to_string(int64_t);
extern int32_t jc_arrays_equals(int64_t, int64_t, int32_t);
extern void jc_arrays_fill(int64_t, int32_t, int32_t);
extern void jc_arrays_fill_range(int64_t, int32_t, int32_t, int32_t, int32_t);
extern int32_t jc_arrays_hashCode(int64_t, int32_t);
extern void jc_arrays_sort_byte(int64_t);
extern void jc_arrays_sort_char(int64_t);
extern void jc_arrays_sort_double(int64_t);
extern void jc_arrays_sort_float(int64_t);
extern void jc_arrays_sort_int(int64_t);
extern void jc_arrays_sort_long(int64_t);
extern void jc_arrays_sort_obj(int64_t, int32_t, int32_t, void *);
extern void jc_arrays_sort_obj_all(int64_t, void *);
extern void jc_arrays_sort_obj_cmp(int64_t, int32_t, int32_t, int64_t);
extern void jc_arrays_sort_obj_cmp_all(int64_t, int64_t);
extern void jc_arrays_sort_range(int64_t, int32_t, int32_t, int32_t);
extern void jc_arrays_sort_short(int64_t);
extern int64_t jc_arrays_to_string_boolean(int64_t);
extern int64_t jc_arrays_to_string_byte(int64_t);
extern int64_t jc_arrays_to_string_char(int64_t);
extern int64_t jc_arrays_to_string_double(int64_t);
extern int64_t jc_arrays_to_string_float(int64_t);
extern int64_t jc_arrays_to_string_int(int64_t);
extern int64_t jc_arrays_to_string_long(int64_t);
extern int64_t jc_arrays_to_string_obj(int64_t);
extern int64_t jc_arrays_to_string_short(int64_t);
extern int32_t jc_atomic_addAndGet(int64_t, int32_t);
extern int32_t jc_atomic_compareAndSet(int64_t, int64_t, int64_t);
extern int32_t jc_atomic_decrementAndGet(int64_t);
extern int64_t jc_atomic_get(int64_t);
extern int32_t jc_atomic_getAndAdd(int64_t, int32_t);
extern int32_t jc_atomic_getAndIncrement(int64_t);
extern int64_t jc_atomic_getAndSet(int64_t, int64_t);
extern int32_t jc_atomic_incrementAndGet(int64_t);
extern void jc_atomic_set(int64_t, int64_t);
extern void jc_bais_init(int64_t, int64_t, int32_t, int32_t);
extern void jc_baos_init(int64_t);
extern void jc_baos_reset(int64_t);
extern int32_t jc_baos_size(int64_t);
extern int64_t jc_baos_toByteArray(int64_t);
extern int64_t jc_baos_to_string(int64_t);
extern void jc_baos_write(int64_t, int64_t, int32_t, int32_t);
extern void jc_baos_write1(int64_t, int32_t);
extern void jc_baos_writeTo(int64_t, int64_t);
extern int64_t jc_base64_decoder(int32_t);
extern int64_t jc_base64_encoder(int32_t);
extern int64_t jc_bigdec_abs(int64_t);
extern int64_t jc_bigdec_abs_mc(int64_t, int64_t);
extern int64_t jc_bigdec_add(int64_t, int64_t);
extern int64_t jc_bigdec_add_mc(int64_t, int64_t, int64_t);
extern int32_t jc_bigdec_byteValue(int64_t);
extern int32_t jc_bigdec_byteValueExact(int64_t);
extern int32_t jc_bigdec_compareTo(int64_t, int64_t);
extern int64_t jc_bigdec_divide(int64_t, int64_t, int32_t, int32_t);
extern int64_t jc_bigdec_divideAndRemainder(int64_t, int64_t);
extern int64_t jc_bigdec_divideAndRemainder_mc(int64_t, int64_t, int64_t);
extern int64_t jc_bigdec_divideToIntegralValue(int64_t, int64_t);
extern int64_t jc_bigdec_divideToIntegralValue_mc(int64_t, int64_t, int64_t);
extern int64_t jc_bigdec_divide_exact(int64_t, int64_t);
extern int64_t jc_bigdec_divide_mc(int64_t, int64_t, int64_t);
extern int64_t jc_bigdec_divide_rm(int64_t, int64_t, int64_t);
extern int64_t jc_bigdec_divide_rm_scale(int64_t, int64_t, int32_t, int64_t);
extern int64_t jc_bigdec_doubleValue(int64_t);
extern int32_t jc_bigdec_equals(int64_t, int64_t);
extern int64_t jc_bigdec_floatValue(int64_t);
extern int32_t jc_bigdec_hashCode(int64_t);
extern void jc_bigdec_init(int64_t, int64_t);
extern void jc_bigdec_init_bigint(int64_t, int64_t);
extern void jc_bigdec_init_bigint_scale(int64_t, int64_t, int32_t);
extern void jc_bigdec_init_bigint_scale_mc(int64_t, int64_t, int32_t, int64_t);
extern void jc_bigdec_init_double(int64_t, int64_t);
extern void jc_bigdec_init_mc(int64_t, int64_t, int64_t);
extern int32_t jc_bigdec_intValue(int64_t);
extern int32_t jc_bigdec_intValueExact(int64_t);
extern int64_t jc_bigdec_longValue(int64_t);
extern int64_t jc_bigdec_longValueExact(int64_t);
extern int64_t jc_bigdec_max(int64_t, int64_t);
extern int64_t jc_bigdec_min(int64_t, int64_t);
extern int64_t jc_bigdec_movePointLeft(int64_t, int32_t);
extern int64_t jc_bigdec_movePointRight(int64_t, int32_t);
extern int64_t jc_bigdec_multiply(int64_t, int64_t);
extern int64_t jc_bigdec_multiply_mc(int64_t, int64_t, int64_t);
extern int64_t jc_bigdec_negate(int64_t);
extern int64_t jc_bigdec_negate_mc(int64_t, int64_t);
extern int64_t jc_bigdec_plus(int64_t);
extern int64_t jc_bigdec_plus_mc(int64_t, int64_t);
extern int64_t jc_bigdec_pow(int64_t, int32_t);
extern int64_t jc_bigdec_pow_mc(int64_t, int32_t, int64_t);
extern int32_t jc_bigdec_precision(int64_t);
extern int64_t jc_bigdec_remainder(int64_t, int64_t);
extern int64_t jc_bigdec_remainder_mc(int64_t, int64_t, int64_t);
extern int64_t jc_bigdec_round(int64_t, int64_t);
extern int32_t jc_bigdec_scale(int64_t);
extern int64_t jc_bigdec_scaleByPowerOfTen(int64_t, int32_t);
extern int64_t jc_bigdec_setScale(int64_t, int32_t);
extern int64_t jc_bigdec_setScale_mode(int64_t, int32_t, int32_t);
extern int64_t jc_bigdec_setScale_rm(int64_t, int32_t, int64_t);
extern void jc_bigdec_set_long(int64_t, int64_t);
extern int32_t jc_bigdec_shortValue(int64_t);
extern int32_t jc_bigdec_shortValueExact(int64_t);
extern int32_t jc_bigdec_signum(int64_t);
extern int64_t jc_bigdec_sqrt(int64_t, int64_t);
extern int64_t jc_bigdec_stripTrailingZeros(int64_t);
extern int64_t jc_bigdec_subtract(int64_t, int64_t);
extern int64_t jc_bigdec_subtract_mc(int64_t, int64_t, int64_t);
extern int64_t jc_bigdec_toBigInteger(int64_t);
extern int64_t jc_bigdec_toBigIntegerExact(int64_t);
extern int64_t jc_bigdec_toEngineeringString(int64_t);
extern int64_t jc_bigdec_toPlainString(int64_t);
extern int64_t jc_bigdec_toString(int64_t);
extern int64_t jc_bigdec_ulp(int64_t);
extern int64_t jc_bigdec_unscaledValue(int64_t);
extern int64_t jc_bigdec_valueOf(int64_t);
extern int64_t jc_bigdec_valueOf_double(int64_t);
extern int64_t jc_bigdec_valueOf_scale(int64_t, int32_t);
extern int64_t jc_bigint_abs(int64_t);
extern int64_t jc_bigint_add(int64_t, int64_t);
extern int64_t jc_bigint_and(int64_t, int64_t);
extern int64_t jc_bigint_andNot(int64_t, int64_t);
extern int32_t jc_bigint_bitCount(int64_t);
extern int32_t jc_bigint_bitLength(int64_t);
extern int32_t jc_bigint_byteValue(int64_t);
extern int32_t jc_bigint_byteValueExact(int64_t);
extern int64_t jc_bigint_clearBit(int64_t, int32_t);
extern int32_t jc_bigint_compareTo(int64_t, int64_t);
extern int64_t jc_bigint_divide(int64_t, int64_t);
extern int64_t jc_bigint_divideAndRemainder(int64_t, int64_t);
extern int64_t jc_bigint_doubleValue(int64_t);
extern int32_t jc_bigint_equals(int64_t, int64_t);
extern int64_t jc_bigint_flipBit(int64_t, int32_t);
extern int64_t jc_bigint_floatValue(int64_t);
extern int64_t jc_bigint_gcd(int64_t, int64_t);
extern int32_t jc_bigint_getLowestSetBit(int64_t);
extern int32_t jc_bigint_hashCode(int64_t);
extern void jc_bigint_init(int64_t, int64_t);
extern void jc_bigint_init_bytes(int64_t, int64_t);
extern void jc_bigint_init_radix(int64_t, int64_t, int32_t);
extern void jc_bigint_init_sign_bytes(int64_t, int32_t, int64_t);
extern int32_t jc_bigint_intValue(int64_t);
extern int32_t jc_bigint_intValueExact(int64_t);
extern int64_t jc_bigint_longValue(int64_t);
extern int64_t jc_bigint_longValueExact(int64_t);
extern int64_t jc_bigint_max(int64_t, int64_t);
extern int64_t jc_bigint_min(int64_t, int64_t);
extern int64_t jc_bigint_mod(int64_t, int64_t);
extern int64_t jc_bigint_modInverse(int64_t, int64_t);
extern int64_t jc_bigint_modPow(int64_t, int64_t, int64_t);
extern int64_t jc_bigint_multiply(int64_t, int64_t);
extern int64_t jc_bigint_negate(int64_t);
extern int64_t jc_bigint_not(int64_t);
extern int64_t jc_bigint_or(int64_t, int64_t);
extern int64_t jc_bigint_pow(int64_t, int32_t);
extern int64_t jc_bigint_remainder(int64_t, int64_t);
extern int64_t jc_bigint_setBit(int64_t, int32_t);
extern int64_t jc_bigint_shiftLeft(int64_t, int32_t);
extern int64_t jc_bigint_shiftRight(int64_t, int32_t);
extern int32_t jc_bigint_shortValue(int64_t);
extern int32_t jc_bigint_shortValueExact(int64_t);
extern int32_t jc_bigint_signum(int64_t);
extern int64_t jc_bigint_subtract(int64_t, int64_t);
extern int32_t jc_bigint_testBit(int64_t, int32_t);
extern int64_t jc_bigint_toByteArray(int64_t);
extern int64_t jc_bigint_toString(int64_t);
extern int64_t jc_bigint_toString_radix(int64_t, int32_t);
extern int64_t jc_bigint_valueOf(int64_t);
extern int64_t jc_bigint_xor(int64_t, int64_t);
extern int64_t jc_bool_to_string(int32_t);
extern int32_t jc_boolean_parse(int64_t);
extern int64_t jc_boolean_valueOf(int64_t);
extern int64_t jc_box(void *, int64_t);
extern int32_t jc_box_equals(int64_t, int64_t);
extern int32_t jc_box_hashCode(int64_t);
extern void jc_box_init(int64_t, int64_t);
extern int32_t jc_box_isinfinite(int64_t);
extern int32_t jc_box_isnan(int64_t);
extern int64_t jc_box_to_string(int64_t);
extern void jc_buffered_in_init(int64_t, int64_t);
extern void jc_buffered_out_init(int64_t, int64_t);
extern int32_t jc_byte_parseByte(int64_t);
extern int32_t jc_byte_parseByte_radix(int64_t, int32_t);
extern int64_t jc_callsite_dynamic_invoker(int64_t);
extern int64_t jc_lambda_metafactory(int64_t, int64_t, int64_t, int64_t, int64_t, int64_t);
extern int64_t jc_callsite_get_target(int64_t);
extern int64_t jc_callsite_init_const(int64_t, int64_t);
extern int64_t jc_callsite_init_const_type(int64_t, int64_t, int64_t);
extern int64_t jc_callsite_init_mutable_target(int64_t, int64_t);
extern int64_t jc_callsite_init_mutable_type(int64_t, int64_t);
extern int64_t jc_callsite_init_volatile_target(int64_t, int64_t);
extern int64_t jc_callsite_init_volatile_type(int64_t, int64_t);
extern int64_t jc_callsite_set_target(int64_t, int64_t);
extern void jc_callsite_sync_all(int64_t);
extern int64_t jc_callsite_type(int64_t);
extern int32_t jc_char_charCount(int32_t);
extern int32_t jc_char_codePointAt_arr(int64_t, int32_t);
extern int32_t jc_char_codePointAt_arr_range(int64_t, int32_t, int32_t);
extern int32_t jc_char_codePointAt_seq(int64_t, int32_t);
extern int32_t jc_char_codePointBefore_arr(int64_t, int32_t);
extern int32_t jc_char_codePointBefore_arr_range(int64_t, int32_t, int32_t);
extern int32_t jc_char_codePointBefore_seq(int64_t, int32_t);
extern int32_t jc_char_codePointCount_arr(int64_t, int32_t, int32_t);
extern int32_t jc_char_codePointCount_seq(int64_t, int32_t, int32_t);
extern int32_t jc_char_compare(int32_t, int32_t);
extern int32_t jc_char_digit(int32_t, int32_t);
extern int32_t jc_char_forDigit(int32_t, int32_t);
extern int32_t jc_char_getDirectionality(int32_t);
extern int32_t jc_char_getNumericValue(int32_t);
extern int32_t jc_char_getType(int32_t);
extern int32_t jc_char_hashCode(int32_t);
extern int32_t jc_char_highSurrogate(int32_t);
extern int32_t jc_char_isAlphabetic(int32_t);
extern int32_t jc_char_isBMPCodePoint(int32_t);
extern int32_t jc_char_isDefined(int32_t);
extern int32_t jc_char_isDigit(int32_t);
extern int32_t jc_char_isEmoji(int32_t);
extern int32_t jc_char_isEmojiComponent(int32_t);
extern int32_t jc_char_isEmojiModifier(int32_t);
extern int32_t jc_char_isEmojiModifierBase(int32_t);
extern int32_t jc_char_isEmojiPresentation(int32_t);
extern int32_t jc_char_isExtendedPictographic(int32_t);
extern int32_t jc_char_isHighSurrogate(int32_t);
extern int32_t jc_char_isISOControl(int32_t);
extern int32_t jc_char_isIdentifierIgnorable(int32_t);
extern int32_t jc_char_isIdeographic(int32_t);
extern int32_t jc_char_isJavaIdentifierPart(int32_t);
extern int32_t jc_char_isJavaIdentifierStart(int32_t);
extern int32_t jc_char_isJavaLetter(int32_t);
extern int32_t jc_char_isJavaLetterOrDigit(int32_t);
extern int32_t jc_char_isLetter(int32_t);
extern int32_t jc_char_isLetterOrDigit(int32_t);
extern int32_t jc_char_isLowSurrogate(int32_t);
extern int32_t jc_char_isLowerCase(int32_t);
extern int32_t jc_char_isMirrored(int32_t);
extern int32_t jc_char_isSpace(int32_t);
extern int32_t jc_char_isSpaceChar(int32_t);
extern int32_t jc_char_isSupplementaryCodePoint(int32_t);
extern int32_t jc_char_isSurrogate(int32_t);
extern int32_t jc_char_isSurrogatePair(int32_t, int32_t);
extern int32_t jc_char_isTitleCase(int32_t);
extern int32_t jc_char_isUnicodeIdentifierPart(int32_t);
extern int32_t jc_char_isUnicodeIdentifierStart(int32_t);
extern int32_t jc_char_isUpperCase(int32_t);
extern int32_t jc_char_isValidCodePoint(int32_t);
extern int32_t jc_char_isWhitespace(int32_t);
extern int32_t jc_char_lowSurrogate(int32_t);
extern int32_t jc_char_offsetByCodePoints_arr(int64_t, int32_t, int32_t, int32_t, int32_t);
extern int32_t jc_char_offsetByCodePoints_seq(int64_t, int32_t, int32_t);
extern int32_t jc_char_reverseBytes(int32_t);
extern int64_t jc_char_toChars(int32_t);
extern int32_t jc_char_toChars_into(int32_t, int64_t, int32_t);
extern int32_t jc_char_toCodePoint(int32_t, int32_t);
extern int32_t jc_char_toLowerCase(int32_t);
extern int64_t jc_char_toString_cp(int32_t);
extern int32_t jc_char_toTitleCase(int32_t);
extern int32_t jc_char_toUpperCase(int32_t);
extern int64_t jc_char_to_string(int32_t);
extern void jc_chararray_reader_init(int64_t, int64_t, int32_t, int32_t);
extern int64_t jc_class_asSubclass(int64_t, int64_t);
extern int64_t jc_class_cast(void *, int64_t);
extern int64_t jc_class_getAnnotatedInterfaces(int64_t);
extern int64_t jc_class_getAnnotatedSuperclass(int64_t);
extern int64_t jc_class_getAnnotation(int64_t, int64_t);
extern int64_t jc_class_getAnnotations(int64_t);
extern int64_t jc_class_getAnnotationsByType(int64_t, int64_t);
extern int64_t jc_class_getCanonicalName(int64_t);
extern int64_t jc_class_getClasses(int64_t);
extern int64_t jc_class_getComponentType(int64_t);
extern int64_t jc_class_getDeclaredAnnotations(int64_t);
extern int64_t jc_class_getDeclaredAnnotationsByType(int64_t, int64_t);
extern int64_t jc_class_getDeclaredClasses(int64_t);
extern int64_t jc_class_getDeclaringClass(int64_t);
extern int64_t jc_class_getEnclosingClass(int64_t);
extern int64_t jc_class_getEnumConstants(int64_t);
extern int64_t jc_class_getGenericInterfaces(int64_t);
extern int64_t jc_class_getGenericSuperclass(int64_t);
extern int64_t jc_class_getInterfaces(int64_t);
extern int32_t jc_class_getModifiers(int64_t);
extern int64_t jc_class_getModule(int64_t);
extern int64_t jc_class_getName(void *);
extern int64_t jc_class_getNestHost(int64_t);
extern int64_t jc_class_getNestMembers(int64_t);
extern int64_t jc_class_getPackage(int64_t);
extern int64_t jc_class_getPackageName(int64_t);
extern int64_t jc_class_getPermittedSubclasses(int64_t);
extern int64_t jc_class_getProtectionDomain(int64_t);
extern int64_t jc_class_getResource(int64_t, int64_t);
extern int64_t jc_class_getSimpleName(int64_t);
extern int64_t jc_class_getSuperclass(int64_t);
extern int64_t jc_class_get_classloader(int64_t);
extern int32_t jc_class_isAnnotation(int64_t);
extern int32_t jc_class_isAnnotationPresent(int64_t, int64_t);
extern int32_t jc_class_isAnonymousClass(int64_t);
extern int32_t jc_class_isArray(void *);
extern int32_t jc_class_isHidden(int64_t);
extern int32_t jc_class_isAssignableFrom(void *, void *);
extern int32_t jc_class_isEnum(int64_t);
extern int32_t jc_class_isInstance(void *, int64_t);
extern int32_t jc_class_isInterface(int64_t);
extern int32_t jc_class_isLocalClass(int64_t);
extern int32_t jc_class_isMemberClass(int64_t);
extern int32_t jc_class_isNestmateOf(int64_t, int64_t);
extern int32_t jc_class_isPrimitive(int64_t);
extern int32_t jc_class_isSealed(int64_t);
extern int32_t jc_class_isSynthetic(int64_t);
extern int64_t jc_class_resource_stream(int64_t, int64_t);
extern int64_t jc_class_signers(int64_t);
extern int64_t jc_classloader_defineClass(int64_t, int64_t, int64_t, int32_t, int32_t);
extern int64_t jc_classloader_defineClass_pd(int64_t, int64_t, int64_t, int32_t, int32_t, int64_t);
extern int64_t jc_classloader_definePackage(int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t);
extern int64_t jc_classloader_findClass(int64_t, int64_t);
extern int64_t jc_classloader_findLoadedClass(int64_t, int64_t);
extern int64_t jc_classloader_findResource(int64_t, int64_t);
extern int64_t jc_classloader_findResources(int64_t, int64_t);
extern int64_t jc_classloader_getDefinedPackage(int64_t, int64_t);
extern int64_t jc_classloader_getDefinedPackages(int64_t);
extern int64_t jc_classloader_getParent(int64_t);
extern int64_t jc_classloader_getName(int64_t);
extern int64_t jc_classloader_v_getName(int64_t);
extern int64_t jc_classloader_getPlatform(void);
extern int64_t jc_classloader_getResource(int64_t, int64_t);
extern int64_t jc_classloader_getResourceAsStream(int64_t, int64_t);
extern int64_t jc_classloader_getResources(int64_t, int64_t);
extern int64_t jc_classloader_getSystem(void);
extern int64_t jc_classloader_getSystemResource(int64_t);
extern int64_t jc_classloader_getSystemResourceAsStream(int64_t);
extern int64_t jc_classloader_getSystemResources(int64_t);
extern int64_t jc_classloader_getUnnamedModule(int64_t);
extern void jc_classloader_init(int64_t);
extern void jc_classloader_init_name(int64_t, int64_t, int64_t);
extern void jc_classloader_init_parent(int64_t, int64_t);
extern int32_t jc_classloader_isParallelCapable(int64_t);
extern int64_t jc_classloader_loadClass(int64_t, int64_t);
extern int64_t jc_classloader_loadClass2(int64_t, int64_t, int32_t);
extern int32_t jc_classloader_registerAsParallelCapable(void *);
extern void jc_classloader_setSigners(int64_t, int64_t, int64_t);
extern int64_t jc_classloader_v_findClass(int64_t, int64_t);
extern int64_t jc_classloader_v_findResource(int64_t, int64_t);
extern int64_t jc_classloader_v_findResources(int64_t, int64_t);
extern int64_t jc_classloader_v_getResource(int64_t, int64_t);
extern int64_t jc_classloader_v_getResourceAsStream(int64_t, int64_t);
extern int64_t jc_classloader_v_getResources(int64_t, int64_t);
extern int64_t jc_classloader_v_loadClass(int64_t, int64_t);
extern int64_t jc_classloader_v_loadClass2(int64_t, int64_t, int32_t);
extern int32_t jc_coll_add(int64_t, int64_t);
extern int32_t jc_coll_addAll(int64_t, int64_t);
extern void jc_coll_clear(int64_t);
extern int32_t jc_coll_contains(int64_t, int64_t);
extern int32_t jc_coll_containsAll(int64_t, int64_t);
extern int32_t jc_coll_isEmpty(int64_t);
extern int64_t jc_coll_iterator(int64_t);
extern int32_t jc_coll_removeAll(int64_t, int64_t);
extern int32_t jc_coll_remove_obj(int64_t, int64_t);
extern int32_t jc_coll_retainAll(int64_t, int64_t);
extern int32_t jc_coll_size(int64_t);
extern int64_t jc_coll_to_array(int64_t, int64_t);
extern int64_t jc_coll_to_string(int64_t);
extern int32_t jc_collections_addAll(int64_t, int64_t);
extern void jc_collections_copy(int64_t, int64_t);
extern int64_t jc_collections_empty_iterator(void);
extern int64_t jc_collections_empty_list(void);
extern int64_t jc_collections_empty_map(void);
extern int64_t jc_collections_empty_set(void);
extern void jc_collections_fill(int64_t, int64_t);
extern int32_t jc_collections_frequency(int64_t, int64_t);
extern int64_t jc_collections_list_enum(int64_t);
extern int64_t jc_collections_enumeration(int64_t);
extern int64_t jc_collections_max(int64_t);
extern int64_t jc_collections_max_cmp(int64_t, int64_t);
extern int64_t jc_collections_min(int64_t);
extern int64_t jc_collections_min_cmp(int64_t, int64_t);
extern int64_t jc_collections_nCopies(int32_t, int64_t);
extern int64_t jc_collections_newSetFromMap(int64_t);
extern void jc_collections_reverse(int64_t);
extern int64_t jc_collections_reverse_order_cmp(int64_t);
extern int64_t jc_collections_singleton_list(int64_t);
extern int64_t jc_collections_singleton_map(int64_t, int64_t);
extern int64_t jc_collections_singleton_set(int64_t);
extern void jc_collections_sort(int64_t);
extern void jc_collections_sort_cmp(int64_t, int64_t);
extern void jc_collections_swap(int64_t, int32_t, int32_t);
extern int64_t jc_collections_synchronized_collection(int64_t, int32_t);
extern int64_t jc_collections_synchronized_list(int64_t);
extern int64_t jc_collections_synchronized_map(int64_t);
extern int64_t jc_collections_synchronized_navigable_map(int64_t);
extern int64_t jc_collections_synchronized_navigable_set(int64_t);
extern int64_t jc_collections_synchronized_set(int64_t);
extern int64_t jc_collections_synchronized_sorted_map(int64_t);
extern int64_t jc_collections_synchronized_sorted_set(int64_t);
extern int64_t jc_collections_unmodifiable_collection(int64_t, int32_t);
extern int64_t jc_collections_unmodifiable_list(int64_t);
extern int64_t jc_collections_unmodifiable_map(int64_t);
extern int64_t jc_collections_unmodifiable_navigable_map(int64_t);
extern int64_t jc_collections_unmodifiable_navigable_set(int64_t);
extern int64_t jc_collections_unmodifiable_set(int64_t);
extern int64_t jc_collections_unmodifiable_sorted_map(int64_t);
extern int64_t jc_collections_unmodifiable_sorted_set(int64_t);
extern int64_t jc_collector_counting(void);
extern int64_t jc_collector_joining(void);
extern int64_t jc_collector_joining3(int64_t, int64_t, int64_t);
extern int64_t jc_collector_joining_sep(int64_t);
extern int64_t jc_collector_toList(void);
extern int64_t jc_collector_toSet(void);
extern int64_t jc_comparator_comparing(int64_t);
extern int64_t jc_comparator_comparing_cmp(int64_t, int64_t);
extern int64_t jc_comparator_comparing_int(int64_t);
extern int64_t jc_comparator_natural(void);
extern int64_t jc_comparator_nulls_first(int64_t);
extern int64_t jc_comparator_nulls_last(int64_t);
extern int64_t jc_comparator_reverse(void);
extern int64_t jc_comparator_reversed_cmp(int64_t);
extern int64_t jc_comparator_then_comparing(int64_t, int64_t);
extern int64_t jc_comparator_then_comparing_cmp(int64_t, int64_t, int64_t);
extern int64_t jc_comparator_then_comparing_comparator(int64_t, int64_t);
extern int64_t jc_comparator_then_comparing_int(int64_t, int64_t);
extern int64_t jc_configuration_empty(void);
extern int64_t jc_configuration_findModule(int64_t, int64_t);
extern int64_t jc_configuration_modules(int64_t);
extern int64_t jc_configuration_parents(int64_t);
extern int64_t jc_configuration_resolve(int64_t, int64_t, int64_t, int64_t);
extern int64_t jc_configuration_resolveAndBind(int64_t, int64_t, int64_t, int64_t);
extern int64_t jc_configuration_resolveAndBind_inst(int64_t, int64_t, int64_t, int64_t);
extern int64_t jc_configuration_resolve_inst(int64_t, int64_t, int64_t, int64_t);
extern int64_t jc_console_charset(int64_t);
extern void jc_console_flush(int64_t);
extern int64_t jc_console_format(int64_t, int64_t, int64_t);
extern int64_t jc_console_printf(int64_t, int64_t, int64_t);
extern int64_t jc_console_readLine(int64_t);
extern int64_t jc_console_readLine_prompt(int64_t, int64_t, int64_t);
extern int64_t jc_console_readPassword(int64_t);
extern int64_t jc_console_readPassword_prompt(int64_t, int64_t, int64_t);
extern int64_t jc_console_reader(int64_t);
extern int64_t jc_console_writer(int64_t);
extern int32_t jc_date_after(int64_t, int64_t);
extern int32_t jc_date_before(int64_t, int64_t);
extern int32_t jc_date_compareTo(int64_t, int64_t);
extern int32_t jc_date_equals(int64_t, int64_t);
extern int64_t jc_date_getTime(int64_t);
extern int32_t jc_date_hashCode(int64_t);
extern void jc_date_init(int64_t);
extern void jc_date_init_long(int64_t, int64_t);
extern void jc_date_setTime(int64_t, int64_t);
extern int64_t jc_date_toString(int64_t);
extern int32_t jc_dis_available(int64_t);
extern void jc_dis_close(int64_t);
extern void jc_dis_init(int64_t, int64_t);
extern int32_t jc_dis_read(int64_t, int64_t, int32_t, int32_t);
extern int32_t jc_dis_read1(int64_t);
extern int32_t jc_dis_readBoolean(int64_t);
extern int32_t jc_dis_readByte(int64_t);
extern int32_t jc_dis_readChar(int64_t);
extern int64_t jc_dis_readDouble(int64_t);
extern int64_t jc_dis_readFloat(int64_t);
extern void jc_dis_readFully(int64_t, int64_t);
extern void jc_dis_readFully_range(int64_t, int64_t, int32_t, int32_t);
extern int32_t jc_dis_readInt(int64_t);
extern int64_t jc_dis_readLine(int64_t);
extern int64_t jc_dis_readLong(int64_t);
extern int32_t jc_dis_readShort(int64_t);
extern int64_t jc_dis_readUTF(int64_t);
extern int32_t jc_dis_readUnsignedByte(int64_t);
extern int32_t jc_dis_readUnsignedShort(int64_t);
extern int64_t jc_dis_skipBytes(int64_t, int64_t);
extern void jc_dos_close(int64_t);
extern void jc_dos_flush(int64_t);
extern void jc_dos_init(int64_t, int64_t);
extern int32_t jc_dos_size(int64_t);
extern void jc_dos_write(int64_t, int64_t, int32_t, int32_t);
extern void jc_dos_write1(int64_t, int32_t);
extern void jc_dos_writeBoolean(int64_t, int32_t);
extern void jc_dos_writeByte(int64_t, int32_t);
extern void jc_dos_writeBytes(int64_t, int64_t);
extern void jc_dos_writeChar(int64_t, int32_t);
extern void jc_dos_writeChars(int64_t, int64_t);
extern void jc_dos_writeDouble(int64_t, int64_t);
extern void jc_dos_writeFloat(int64_t, int64_t);
extern void jc_dos_writeInt(int64_t, int32_t);
extern void jc_dos_writeLong(int64_t, int64_t);
extern void jc_dos_writeShort(int64_t, int32_t);
extern void jc_dos_writeUTF(int64_t, int64_t);
extern int64_t jc_double_bits(int64_t);
extern int32_t jc_double_compare(int64_t, int64_t);
extern int32_t jc_double_isfinite(int64_t);
extern int32_t jc_double_isinfinite(int64_t);
extern int32_t jc_double_isnan(int64_t);
extern int64_t jc_double_parse(int64_t);
extern int64_t jc_double_to_string(int64_t);
extern int64_t jc_double_valueOf_str(int64_t);
extern void jc_eie_init_cause(int64_t, int64_t);
extern int64_t jc_element_getAnnotation(int64_t, int64_t);
extern int64_t jc_element_getAnnotations(int64_t);
extern int64_t jc_element_getAnnotationsByType(int64_t, int64_t);
extern int64_t jc_element_getDeclaredAnnotations(int64_t);
extern int64_t jc_element_getDeclaredAnnotationsByType(int64_t, int64_t);
extern int32_t jc_element_isAnnotationPresent(int64_t, int64_t);
extern int32_t jc_enum_compareTo(int64_t, int64_t);
extern void jc_enum_init(int64_t, int64_t, int32_t);
extern int64_t jc_enum_name(int64_t);
extern int32_t jc_enum_ordinal(int64_t);
extern int64_t jc_enum_valueOf(int64_t, int64_t);
extern void jc_exit(int32_t);
extern int32_t jc_false(void);
extern void jc_fd_init(int64_t);
extern void jc_fd_sync(int64_t);
extern int32_t jc_fd_valid(int64_t);
extern int32_t jc_file_canExecute(int64_t);
extern int32_t jc_file_canRead(int64_t);
extern int32_t jc_file_canWrite(int64_t);
extern int32_t jc_file_createNewFile(int64_t);
extern int32_t jc_file_delete(int64_t);
extern void jc_file_deleteOnExit(int64_t);
extern int32_t jc_file_exists(int64_t);
extern int64_t jc_file_getAbsoluteFile(int64_t);
extern int64_t jc_file_getAbsolutePath(int64_t);
extern int64_t jc_file_getCanonicalFile(int64_t);
extern int64_t jc_file_getCanonicalPath(int64_t);
extern int64_t jc_file_getName(int64_t);
extern int64_t jc_file_getParent(int64_t);
extern int64_t jc_file_getParentFile(int64_t);
extern int64_t jc_file_getPath(int64_t);
extern void jc_file_init_parent(int64_t, int64_t, int64_t);
extern void jc_file_init_parent_str(int64_t, int64_t, int64_t);
extern void jc_file_init_str(int64_t, int64_t);
extern int32_t jc_file_isAbsolute(int64_t);
extern int32_t jc_file_isDirectory(int64_t);
extern int32_t jc_file_isFile(int64_t);
extern int32_t jc_file_isHidden(int64_t);
extern int64_t jc_file_lastModified(int64_t);
extern int64_t jc_file_length(int64_t);
extern int64_t jc_file_list(int64_t);
extern int64_t jc_file_listFiles(int64_t);
extern int32_t jc_file_mkdir(int64_t);
extern int32_t jc_file_mkdirs(int64_t);
extern int32_t jc_file_setLastModified(int64_t, int64_t);
extern int64_t jc_file_toPath(int64_t);
extern int64_t jc_file_toString(int64_t);
extern int64_t jc_file_toURI(int64_t);
extern int64_t jc_file_toURL(int64_t);
extern void jc_filter_in_init(int64_t, int64_t);
extern void jc_filter_out_init(int64_t, int64_t);
extern void jc_filter_reader_init(int64_t, int64_t);
extern int32_t jc_float_bits(int64_t);
extern int32_t jc_float_compare(int64_t, int64_t);
extern int32_t jc_float_isfinite(int64_t);
extern int32_t jc_float_isinfinite(int64_t);
extern int32_t jc_float_isnan(int64_t);
extern int64_t jc_float_parse(int64_t);
extern int64_t jc_float_to_string(int64_t);
extern int64_t jc_float_valueOf_str(int64_t);
extern int64_t jc_format(int64_t, int64_t);
extern int64_t jc_format_locale(int64_t, int64_t, int64_t);
extern int64_t jc_function_identity(void);
extern int64_t jc_generic_array_getComponentType(int64_t);
extern int64_t jc_generic_getTypeParameters(int64_t);
extern void jc_hashset_init(int64_t);
extern void jc_hashset_init_cap(int64_t, int32_t);
extern void jc_hashset_init_coll(int64_t, int64_t);
extern int32_t jc_int_bitCount(int32_t);
extern int64_t jc_int_bits_to_float(int32_t);
extern int32_t jc_int_compare(int32_t, int32_t);
extern int32_t jc_int_compareUnsigned(int32_t, int32_t);
extern int64_t jc_int_decode(int64_t);
extern int32_t jc_int_divideUnsigned(int32_t, int32_t);
extern int32_t jc_int_highestOneBit(int32_t);
extern int32_t jc_int_lowestOneBit(int32_t);
extern int32_t jc_int_numberOfLeadingZeros(int32_t);
extern int32_t jc_int_numberOfTrailingZeros(int32_t);
extern int32_t jc_int_parseUnsigned(int64_t);
extern int32_t jc_int_parseUnsigned_radix(int64_t, int32_t);
extern int32_t jc_int_remainderUnsigned(int32_t, int32_t);
extern int32_t jc_int_reverse(int32_t);
extern int32_t jc_int_reverseBytes(int32_t);
extern int32_t jc_int_rotateLeft(int32_t, int32_t);
extern int32_t jc_int_rotateRight(int32_t, int32_t);
extern int32_t jc_int_signum(int32_t);
extern int64_t jc_int_toStringRadix(int32_t, int32_t);
extern int64_t jc_int_toUnsignedLong(int32_t);
extern int64_t jc_int_toUnsignedString(int32_t);
extern int64_t jc_int_toUnsignedStringRadix(int32_t, int32_t);
extern int64_t jc_int_to_binary(int32_t);
extern int64_t jc_int_to_hex(int32_t);
extern int64_t jc_int_to_octal(int32_t);
extern int64_t jc_int_to_string(int32_t);
extern int64_t jc_int_valueOf_str(int64_t);
extern int64_t jc_intstream_boxed(int64_t);
extern int64_t jc_intstream_map(int64_t, int64_t);
extern int64_t jc_intstream_maxopt(int64_t);
extern int64_t jc_intstream_minopt(int64_t);
extern int64_t jc_intstream_of_array(int64_t);
extern int64_t jc_intstream_range(int32_t, int32_t, int32_t);
extern int32_t jc_intstream_sum(int64_t);
extern int64_t jc_intstream_toArray(int64_t);
extern int32_t jc_is_available(int64_t);
extern void jc_is_close(int64_t);
extern int64_t jc_is_getFD(int64_t);
extern void jc_is_init_fd(int64_t, int64_t);
extern void jc_is_init_file(int64_t, int64_t);
extern void jc_is_init_file_obj(int64_t, int64_t);
extern void jc_is_mark(int64_t, int32_t);
extern int32_t jc_is_markSupported(int64_t);
extern int32_t jc_is_read1(int64_t);
extern int64_t jc_is_read_all_bytes(int64_t);
extern int32_t jc_is_read_arr(int64_t, int64_t, int32_t, int32_t);
extern int32_t jc_is_read_arr_all(int64_t, int64_t);
extern int64_t jc_is_read_nbytes(int64_t, int32_t);
extern int32_t jc_is_read_nbytes_arr(int64_t, int64_t, int32_t, int32_t);
extern void jc_is_reset(int64_t);
extern int64_t jc_is_skip(int64_t, int64_t);
extern void jc_is_skipNBytes(int64_t, int64_t);
extern int64_t jc_is_transferTo(int64_t, int64_t);
extern int32_t jc_iter_hasNext(int64_t);
extern int64_t jc_iter_next(int64_t);
extern void jc_iter_remove(int64_t);
extern int32_t jc_line_reader_getLineNumber(int64_t);
extern void jc_line_reader_setLineNumber(int64_t, int32_t);
extern int32_t jc_list_add(int64_t, int64_t);
extern void jc_list_add_at(int64_t, int32_t, int64_t);
extern void jc_list_clear(int64_t);
extern int32_t jc_list_contains(int64_t, int64_t);
extern int64_t jc_list_descending_iterator(int64_t);
extern void jc_list_ensure(int64_t, int32_t);
extern int32_t jc_list_equals(int64_t, int64_t);
extern int64_t jc_list_get(int64_t, int32_t);
extern int64_t jc_list_get_first(int64_t);
extern int64_t jc_list_get_last(int64_t);
extern int32_t jc_list_hashCode(int64_t);
extern int32_t jc_list_index_of(int64_t, int64_t);
extern void jc_list_init(int64_t);
extern void jc_list_init_cap(int64_t, int32_t);
extern void jc_list_init_coll(int64_t, int64_t);
extern int32_t jc_list_isEmpty(int64_t);
extern int64_t jc_list_iterator(int64_t);
extern int32_t jc_list_last_index_of(int64_t, int64_t);
extern int64_t jc_list_peek_first(int64_t);
extern int64_t jc_list_peek_last(int64_t);
extern int64_t jc_list_poll(int64_t);
extern int64_t jc_list_poll_last(int64_t);
extern int64_t jc_list_pop(int64_t);
extern void jc_list_push(int64_t, int64_t);
extern int64_t jc_list_remove_at(int64_t, int32_t);
extern int64_t jc_list_remove_first(int64_t);
extern int64_t jc_list_remove_last(int64_t);
extern int32_t jc_list_remove_last_obj(int64_t, int64_t);
extern int32_t jc_list_remove_obj(int64_t, int64_t);
extern int64_t jc_list_set(int64_t, int32_t, int64_t);
extern int32_t jc_list_size(int64_t);
extern int64_t jc_list_to_array(int64_t, int64_t);
extern int64_t jc_list_to_string(int64_t);
extern int64_t jc_locale_clone(int64_t);
extern int32_t jc_locale_equals(int64_t, int64_t);
extern int64_t jc_locale_forLanguageTag(int64_t);
extern int64_t jc_locale_getAvailableLocales(void);
extern int64_t jc_locale_getCountry(int64_t);
extern int64_t jc_locale_getDefault(void);
extern int64_t jc_locale_getDefault_cat(int64_t);
extern int64_t jc_locale_getDisplayCountry(int64_t);
extern int64_t jc_locale_getDisplayCountry_loc(int64_t, int64_t);
extern int64_t jc_locale_getDisplayLanguage(int64_t);
extern int64_t jc_locale_getDisplayLanguage_loc(int64_t, int64_t);
extern int64_t jc_locale_getDisplayName(int64_t);
extern int64_t jc_locale_getDisplayName_loc(int64_t, int64_t);
extern int64_t jc_locale_getDisplayScript(int64_t);
extern int64_t jc_locale_getDisplayScript_loc(int64_t, int64_t);
extern int64_t jc_locale_getDisplayVariant(int64_t);
extern int64_t jc_locale_getDisplayVariant_loc(int64_t, int64_t);
extern int64_t jc_locale_getISO3Country(int64_t);
extern int64_t jc_locale_getISO3Language(int64_t);
extern int64_t jc_locale_getISOCountries(void);
extern int64_t jc_locale_getISOLanguages(void);
extern int64_t jc_locale_getLanguage(int64_t);
extern int64_t jc_locale_getScript(int64_t);
extern int64_t jc_locale_getVariant(int64_t);
extern int32_t jc_locale_hashCode(int64_t);
extern void jc_locale_init(int64_t);
extern void jc_locale_init_lc(int64_t, int64_t, int64_t);
extern void jc_locale_init_lcv(int64_t, int64_t, int64_t, int64_t);
extern void jc_locale_init_str(int64_t, int64_t);
extern void jc_locale_setDefault(int64_t);
extern void jc_locale_setDefault_cat(int64_t, int64_t);
extern int64_t jc_locale_toLanguageTag(int64_t);
extern int64_t jc_locale_toString(int64_t);
extern int32_t jc_long_bitCount(int64_t);
extern int32_t jc_long_compare(int64_t, int64_t);
extern int32_t jc_long_compareUnsigned(int64_t, int64_t);
extern int64_t jc_long_decode(int64_t);
extern int64_t jc_long_divideUnsigned(int64_t, int64_t);
extern int64_t jc_long_highestOneBit(int64_t);
extern int64_t jc_long_lowestOneBit(int64_t);
extern int32_t jc_long_numberOfLeadingZeros(int64_t);
extern int32_t jc_long_numberOfTrailingZeros(int64_t);
extern int64_t jc_long_parseUnsigned(int64_t);
extern int64_t jc_long_parseUnsigned_radix(int64_t, int32_t);
extern int64_t jc_long_remainderUnsigned(int64_t, int64_t);
extern int64_t jc_long_reverse(int64_t);
extern int64_t jc_long_reverseBytes(int64_t);
extern int64_t jc_long_rotateLeft(int64_t, int32_t);
extern int64_t jc_long_rotateRight(int64_t, int32_t);
extern int32_t jc_long_signum(int64_t);
extern int64_t jc_long_toStringRadix(int64_t, int32_t);
extern int64_t jc_long_toUnsignedString(int64_t);
extern int64_t jc_long_toUnsignedStringRadix(int64_t, int32_t);
extern int64_t jc_long_to_hex(int64_t);
extern int64_t jc_long_to_string(int64_t);
extern int64_t jc_long_valueOf_str(int64_t);
extern void jc_map_clear(int64_t);
extern int64_t jc_map_clone(int64_t);
extern int64_t jc_map_compute(int64_t, int64_t, int64_t);
extern int64_t jc_map_computeIfAbsent(int64_t, int64_t, int64_t);
extern int64_t jc_map_computeIfPresent(int64_t, int64_t, int64_t);
extern int32_t jc_map_contains(int64_t, int64_t);
extern int32_t jc_map_contains_value(int64_t, int64_t);
extern int64_t jc_map_entrySet(int64_t);
extern int32_t jc_map_equals(int64_t, int64_t);
extern void jc_map_forEach(int64_t, int64_t);
extern int64_t jc_map_get(int64_t, int64_t);
extern int64_t jc_map_get_or(int64_t, int64_t, int64_t);
extern int32_t jc_map_hashCode(int64_t);
extern void jc_map_init(int64_t);
extern void jc_map_init_access_f(int64_t, int32_t, int64_t, int32_t);
extern void jc_map_init_cap(int64_t, int32_t);
extern void jc_map_init_cap_f(int64_t, int32_t, int64_t);
extern void jc_map_init_copy_flags(int64_t, int64_t, int32_t);
extern int32_t jc_map_isEmpty(int64_t);
extern int64_t jc_map_keySet(int64_t);
extern int64_t jc_map_merge(int64_t, int64_t, int64_t, int64_t);
extern int64_t jc_map_put(int64_t, int64_t, int64_t);
extern int64_t jc_map_putIfAbsent(int64_t, int64_t, int64_t);
extern void jc_map_put_all(int64_t, int64_t);
extern int64_t jc_map_remove(int64_t, int64_t);
extern int32_t jc_map_remove_kv(int64_t, int64_t, int64_t);
extern int64_t jc_map_replace(int64_t, int64_t, int64_t);
extern void jc_map_replaceAll(int64_t, int64_t);
extern int32_t jc_map_replace_kvv(int64_t, int64_t, int64_t, int64_t);
extern int64_t jc_map_search(int64_t, int64_t);
extern int32_t jc_map_size(int64_t);
extern int64_t jc_map_to_string(int64_t);
extern int64_t jc_map_values(int64_t);
extern int32_t jc_math_abs_i(int32_t);
extern int64_t jc_math_abs_l(int64_t);
extern int64_t jc_math_absd(int64_t);
extern int64_t jc_math_absf(int64_t);
extern int64_t jc_math_acos(int64_t);
extern int32_t jc_math_addExact_i(int32_t, int32_t);
extern int64_t jc_math_asin(int64_t);
extern int64_t jc_math_atan(int64_t);
extern int64_t jc_math_atan2(int64_t, int64_t);
extern int64_t jc_math_cbrt(int64_t);
extern int64_t jc_math_ceil(int64_t);
extern int64_t jc_math_copysign(int64_t, int64_t);
extern int64_t jc_math_cos(int64_t);
extern int64_t jc_math_exp(int64_t);
extern int64_t jc_math_expm1(int64_t);
extern int64_t jc_math_floor(int64_t);
extern int32_t jc_math_floorDiv_i(int32_t, int32_t);
extern int32_t jc_math_floorMod_i(int32_t, int32_t);
extern int64_t jc_math_floorMod_l(int64_t, int64_t);
extern int64_t jc_math_hypot(int64_t, int64_t);
extern int64_t jc_math_ieeeremainder(int64_t, int64_t);
extern int64_t jc_math_log(int64_t);
extern int64_t jc_math_log10(int64_t);
extern int64_t jc_math_log1p(int64_t);
extern int64_t jc_math_max_d(int64_t, int64_t);
extern int64_t jc_math_max_f(int64_t);
extern int32_t jc_math_max_i(int32_t, int32_t);
extern int64_t jc_math_max_l(int64_t, int64_t);
extern int64_t jc_math_min_d(int64_t, int64_t);
extern int64_t jc_math_min_f(int64_t);
extern int32_t jc_math_min_i(int32_t, int32_t);
extern int64_t jc_math_min_l(int64_t, int64_t);
extern int32_t jc_math_multiplyExact_i(int32_t, int32_t);
extern int64_t jc_math_pow(int64_t, int64_t);
extern int64_t jc_math_random(void);
extern int64_t jc_math_rint(int64_t);
extern int64_t jc_math_round_d(int64_t);
extern int32_t jc_math_round_f(int64_t);
extern int64_t jc_math_signum(int64_t);
extern int64_t jc_math_sin(int64_t);
extern int64_t jc_math_sqrt(int64_t);
extern int32_t jc_math_sum_i(int32_t, int32_t);
extern int64_t jc_math_sum_l(int64_t, int64_t);
extern int64_t jc_math_tan(int64_t);
extern int64_t jc_math_toDegrees(int64_t);
extern int32_t jc_math_toIntExact(int64_t);
extern int64_t jc_math_toRadians(int64_t);
extern int64_t jc_math_ulp(int64_t);
extern int32_t jc_mathcontext_equals(int64_t, int64_t);
extern int32_t jc_mathcontext_getPrecision(int64_t);
extern int64_t jc_mathcontext_getRoundingMode(int64_t);
extern int32_t jc_mathcontext_hashCode(int64_t);
extern void jc_mathcontext_init_int(int64_t, int32_t);
extern void jc_mathcontext_init_rm(int64_t, int32_t, int64_t);
extern void jc_mathcontext_init_str(int64_t, int64_t);
extern int64_t jc_mathcontext_toString(int64_t);
extern int64_t jc_member_class(int64_t);
extern int64_t jc_member_getAnnotatedExceptionTypes(int64_t);
extern int64_t jc_member_getAnnotatedParameterTypes(int64_t);
extern int64_t jc_member_getAnnotatedReceiverType(int64_t);
extern int64_t jc_member_getAnnotatedReturnType(int64_t);
extern int64_t jc_member_getAnnotatedType(int64_t);
extern int64_t jc_member_getAnnotation(int64_t, int64_t);
extern int64_t jc_member_getAnnotations(int64_t);
extern int64_t jc_member_getAnnotationsByType(int64_t, int64_t);
extern int64_t jc_member_getDeclaredAnnotationsByType(int64_t, int64_t);
extern int64_t jc_member_getGenericExceptionTypes(int64_t);
extern int64_t jc_member_getGenericParameterTypes(int64_t);
extern int64_t jc_member_getGenericReturnType(int64_t);
extern int64_t jc_member_getGenericType(int64_t);
extern int32_t jc_member_isAnnotationPresent(int64_t, int64_t);
extern int64_t jc_mgmt_bean_threadAllIds(int64_t);
extern int32_t jc_mgmt_bean_threadCount(int64_t);
extern int32_t jc_mgmt_bean_threadDaemon(int64_t);
extern int32_t jc_mgmt_bean_threadPeak(int64_t);
extern void jc_mgmt_bean_threadResetPeak(int64_t);
extern int64_t jc_mgmt_bean_threadTotal(int64_t);
extern int32_t jc_mgmt_cl_isVerbose(int64_t);
extern int32_t jc_mgmt_cl_loaded(int64_t);
extern void jc_mgmt_cl_setVerbose(int64_t, int32_t);
extern int64_t jc_mgmt_cl_totalLoaded(int64_t);
extern int64_t jc_mgmt_cl_unloaded(int64_t);
extern int64_t jc_mgmt_comp_name(int64_t);
extern int32_t jc_mgmt_comp_supported(int64_t);
extern int64_t jc_mgmt_comp_time(int64_t);
extern int64_t jc_mgmt_gc_count(int64_t);
extern int64_t jc_mgmt_gc_time(int64_t);
extern int64_t jc_mgmt_getObjectName(int64_t);
extern int64_t jc_mgmt_lock_className(int64_t);
extern int32_t jc_mgmt_lock_identityHashCode(int64_t);
extern int64_t jc_mgmt_lock_toString(int64_t);
extern int64_t jc_mgmt_manager_name(int64_t);
extern int64_t jc_mgmt_manager_poolNames(int64_t);
extern int32_t jc_mgmt_manager_valid(int64_t);
extern void jc_mgmt_memory_gc(int64_t);
extern int64_t jc_mgmt_memory_heap(int64_t);
extern int32_t jc_mgmt_memory_isVerbose(int64_t);
extern int64_t jc_mgmt_memory_nonheap(int64_t);
extern int32_t jc_mgmt_memory_pendingFinal(int64_t);
extern void jc_mgmt_memory_setVerbose(int64_t, int32_t);
extern int64_t jc_mgmt_memory_type_toString(int64_t);
extern int64_t jc_mgmt_memory_type_valueOf(int64_t);
extern int64_t jc_mgmt_memory_type_values(void);
extern int64_t jc_mgmt_memusage_getCommitted(int64_t);
extern int64_t jc_mgmt_memusage_getInit(int64_t);
extern int64_t jc_mgmt_memusage_getMax(int64_t);
extern int64_t jc_mgmt_memusage_getUsed(int64_t);
extern void jc_mgmt_memusage_init(int64_t, int64_t, int64_t, int64_t, int64_t);
extern int64_t jc_mgmt_memusage_toString(int64_t);
extern int64_t jc_mgmt_mf_bean(int64_t);
extern int64_t jc_mgmt_mf_beans(int64_t);
extern int64_t jc_mgmt_mf_conn_bean(int64_t, int64_t);
extern int64_t jc_mgmt_mf_conn_beans(int64_t, int64_t);
extern int64_t jc_mgmt_mf_gcs(void);
extern int64_t jc_mgmt_mf_get(int32_t);
extern int64_t jc_mgmt_mf_interfaces(void);
extern int64_t jc_mgmt_mf_managers(void);
extern int64_t jc_mgmt_mf_platform_server(void);
extern int64_t jc_mgmt_mf_pools(void);
extern int64_t jc_mgmt_mf_proxy(int64_t, int64_t, int64_t);
extern int64_t jc_mgmt_os_arch(int64_t);
extern int32_t jc_mgmt_os_cpus(int64_t);
extern int64_t jc_mgmt_os_loadAverage(int64_t);
extern int64_t jc_mgmt_os_name(int64_t);
extern int64_t jc_mgmt_os_version(int64_t);
extern int32_t jc_mgmt_pool_collExceeded(int64_t);
extern int64_t jc_mgmt_pool_collThreshold(int64_t);
extern int64_t jc_mgmt_pool_collThresholdCount(int64_t);
extern int32_t jc_mgmt_pool_collThresholdSupported(int64_t);
extern int64_t jc_mgmt_pool_collectionUsage(int64_t);
extern int64_t jc_mgmt_pool_managerNames(int64_t);
extern int64_t jc_mgmt_pool_name(int64_t);
extern int64_t jc_mgmt_pool_peakUsage(int64_t);
extern void jc_mgmt_pool_resetPeak(int64_t);
extern void jc_mgmt_pool_setCollThreshold(int64_t, int64_t);
extern void jc_mgmt_pool_setUsageThreshold(int64_t, int64_t);
extern int64_t jc_mgmt_pool_type(int64_t);
extern int64_t jc_mgmt_pool_usage(int64_t);
extern int32_t jc_mgmt_pool_usageExceeded(int64_t);
extern int64_t jc_mgmt_pool_usageThreshold(int64_t);
extern int64_t jc_mgmt_pool_usageThresholdCount(int64_t);
extern int32_t jc_mgmt_pool_usageThresholdSupported(int64_t);
extern int32_t jc_mgmt_pool_valid(int64_t);
extern int64_t jc_mgmt_runtime_args(int64_t);
extern int64_t jc_mgmt_runtime_bootClassPath(int64_t);
extern int32_t jc_mgmt_runtime_bootSupported(int64_t);
extern int64_t jc_mgmt_runtime_classPath(int64_t);
extern int64_t jc_mgmt_runtime_libraryPath(int64_t);
extern int64_t jc_mgmt_runtime_mgmtSpecVersion(int64_t);
extern int64_t jc_mgmt_runtime_name(int64_t);
extern int64_t jc_mgmt_runtime_pid(int64_t);
extern int64_t jc_mgmt_runtime_props(int64_t);
extern int64_t jc_mgmt_runtime_specName(int64_t);
extern int64_t jc_mgmt_runtime_specVendor(int64_t);
extern int64_t jc_mgmt_runtime_specVersion(int64_t);
extern int64_t jc_mgmt_runtime_startTime(int64_t);
extern int64_t jc_mgmt_runtime_uptime(int64_t);
extern int64_t jc_mgmt_runtime_vmName(int64_t);
extern int64_t jc_mgmt_runtime_vmVendor(int64_t);
extern int64_t jc_mgmt_runtime_vmVersion(int64_t);
extern int32_t jc_mgmt_thread_contEnabled(int64_t);
extern int32_t jc_mgmt_thread_contSupported(int64_t);
extern int32_t jc_mgmt_thread_cpuEnabled(int64_t);
extern int32_t jc_mgmt_thread_cpuSupported(int64_t);
extern int64_t jc_mgmt_thread_cpuTime(int64_t, int64_t);
extern int64_t jc_mgmt_thread_curCpuTime(int64_t);
extern int64_t jc_mgmt_thread_curUserTime(int64_t);
extern int64_t jc_mgmt_thread_deadlocked(int64_t);
extern int64_t jc_mgmt_thread_dumpAll(int64_t, int32_t, int32_t, int32_t);
extern int32_t jc_mgmt_thread_false(int64_t);
extern int64_t jc_mgmt_thread_info_1(int64_t, int64_t, int32_t);
extern int64_t jc_mgmt_thread_info_arr(int64_t, int64_t, int32_t);
extern int64_t jc_mgmt_thread_info_arr_dump(int64_t, int64_t, int32_t, int32_t, int32_t);
extern int64_t jc_mgmt_thread_obj_state(int64_t);
extern void jc_mgmt_thread_setCont(int64_t, int32_t);
extern void jc_mgmt_thread_setCpu(int64_t, int32_t);
extern int64_t jc_mgmt_thread_state_valueOf(int64_t);
extern int64_t jc_mgmt_thread_state_values(void);
extern int64_t jc_mgmt_thread_userTime(int64_t, int64_t);
extern int64_t jc_mgmt_ti_emptyLocks(int64_t);
extern int64_t jc_mgmt_ti_emptyMonitors(int64_t);
extern int64_t jc_mgmt_ti_from(int64_t);
extern int64_t jc_mgmt_ti_getBlockedCount(int64_t);
extern int64_t jc_mgmt_ti_getBlockedTime(int64_t);
extern int64_t jc_mgmt_ti_getLockInfo(int64_t);
extern int64_t jc_mgmt_ti_getLockName(int64_t);
extern int64_t jc_mgmt_ti_getLockOwnerId(int64_t);
extern int64_t jc_mgmt_ti_getLockOwnerName(int64_t);
extern int32_t jc_mgmt_ti_getPriority(int64_t);
extern int64_t jc_mgmt_ti_getStackTrace(int64_t);
extern int64_t jc_mgmt_ti_getThreadId(int64_t);
extern int64_t jc_mgmt_ti_getThreadName(int64_t);
extern int64_t jc_mgmt_ti_getThreadState(int64_t);
extern int64_t jc_mgmt_ti_getWaitedCount(int64_t);
extern int64_t jc_mgmt_ti_getWaitedTime(int64_t);
extern int32_t jc_mgmt_ti_isDaemon(int64_t);
extern int32_t jc_mgmt_ti_isInNative(int64_t);
extern int32_t jc_mgmt_ti_isSuspended(int64_t);
extern int64_t jc_mgmt_ti_toString(int64_t);
extern int64_t jc_mh_array_constructor(int64_t);
extern int64_t jc_mh_array_getter(int64_t);
extern int64_t jc_mh_array_length(int64_t);
extern int64_t jc_mh_array_setter(int64_t);
extern int64_t jc_mh_as_collector(int64_t, int64_t, int32_t);
extern int64_t jc_mh_as_collector_pos(int64_t, int32_t, int64_t, int32_t);
extern int64_t jc_mh_as_fixed_arity(int64_t);
extern int64_t jc_mh_as_spreader(int64_t, int64_t, int32_t);
extern int64_t jc_mh_as_spreader_pos(int64_t, int32_t, int64_t, int32_t);
extern int64_t jc_mh_as_type(int64_t, int64_t);
extern int64_t jc_mh_as_varargs_collector(int64_t, int64_t);
extern int64_t jc_mh_bind_to(int64_t, int64_t);
extern int64_t jc_mh_collect_arguments(int64_t, int32_t, int64_t);
extern int64_t jc_mh_constant(int64_t, int64_t);
extern int64_t jc_mh_drop_arguments(int64_t, int32_t, int64_t);
extern int64_t jc_mh_drop_arguments_list(int64_t, int32_t, int64_t);
extern int64_t jc_mh_empty(int64_t);
extern int64_t jc_mh_exact_invoker(int64_t);
extern int64_t jc_mh_explicit_cast(int64_t, int64_t);
extern int64_t jc_mh_feather_arguments(int64_t, int32_t, int64_t);
extern int64_t jc_mh_filter_return_value(int64_t, int64_t);
extern int64_t jc_mh_fold_arguments(int64_t, int32_t, int64_t);
extern int64_t jc_mh_fold_arguments_default(int64_t, int64_t);
extern int64_t jc_mh_guard_with_test(int64_t, int64_t, int64_t);
extern int64_t jc_mh_identity(int64_t);
extern int64_t jc_mh_insert_arguments(int64_t, int32_t, int64_t);
extern int64_t jc_mh_invoke_array(int64_t, int64_t);
extern int64_t jc_mh_invoke_list(int64_t, int64_t);
extern int64_t jc_mh_invoker(int64_t);
extern int64_t jc_mh_is_varargs_collector(int64_t);
extern int64_t jc_mh_lookup(void *);
extern int64_t jc_mh_lookup_access_class(int64_t, int64_t);
extern int64_t jc_mh_lookup_bind(int64_t, int64_t, int64_t, int64_t);
extern int64_t jc_mh_lookup_class(int64_t);
extern int64_t jc_mh_lookup_define_class(int64_t, int64_t);
extern int64_t jc_mh_lookup_define_hidden_class(int64_t, int64_t, int32_t, int64_t);
extern int64_t jc_mh_lookup_define_hidden_class_with_data(int64_t, int64_t, int64_t, int32_t, int64_t);
extern int64_t jc_mh_class_data(int64_t, int64_t, int64_t);
extern int64_t jc_mh_class_data_at(int64_t, int64_t, int64_t, int32_t);
extern int64_t jc_lookup_class_option_values(void);
extern int64_t jc_lookup_class_option_valueOf(int64_t);
extern int64_t jc_mh_lookup_drop(int64_t, int32_t);
extern int64_t jc_mh_lookup_ensure_initialized(int64_t, int64_t);
extern int64_t jc_mh_lookup_find_class(int64_t, int64_t);
extern int64_t jc_mh_lookup_find_ctor(int64_t, int64_t, int64_t);
extern int64_t jc_mh_lookup_find_getter(int64_t, int64_t, int64_t, int64_t);
extern int64_t jc_mh_lookup_find_setter(int64_t, int64_t, int64_t, int64_t);
extern int64_t jc_mh_lookup_find_special(int64_t, int64_t, int64_t, int64_t, int64_t);
extern int64_t jc_mh_lookup_find_static(int64_t, int64_t, int64_t, int64_t);
extern int64_t jc_mh_lookup_find_static_getter(int64_t, int64_t, int64_t, int64_t);
extern int64_t jc_mh_lookup_find_static_setter(int64_t, int64_t, int64_t, int64_t);
extern int64_t jc_mh_lookup_find_virtual(int64_t, int64_t, int64_t, int64_t);
extern int64_t jc_mh_lookup_has_full(int64_t);
extern int64_t jc_mh_lookup_has_private(int64_t);
extern int64_t jc_mh_lookup_in(int64_t, int64_t);
extern int64_t jc_mh_lookup_modes(int64_t);
extern int64_t jc_mh_lookup_prev_class(int64_t);
extern int64_t jc_mh_lookup_toString(int64_t);
extern int64_t jc_mh_private_lookup_in(int64_t, int64_t);
extern int64_t jc_mh_public_lookup(void);
extern int64_t jc_mh_spread_invoker(int64_t, int32_t);
extern int64_t jc_mh_toString(int64_t);
extern int64_t jc_mh_type(int64_t);
extern int64_t jc_mh_zero(int64_t);
extern int32_t jc_modifier_isAbstract(int32_t);
extern int32_t jc_modifier_isFinal(int32_t);
extern int32_t jc_modifier_isInterface(int32_t);
extern int32_t jc_modifier_isNative(int32_t);
extern int32_t jc_modifier_isPrivate(int32_t);
extern int32_t jc_modifier_isProtected(int32_t);
extern int32_t jc_modifier_isPublic(int32_t);
extern int32_t jc_modifier_isStatic(int32_t);
extern int32_t jc_modifier_isSynchronized(int32_t);
extern int32_t jc_modifier_isTransient(int32_t);
extern int32_t jc_modifier_isVolatile(int32_t);
extern int64_t jc_modifier_toString(int32_t);
extern int64_t jc_module_addExports(int64_t, int64_t, int64_t);
extern int64_t jc_module_addOpens(int64_t, int64_t, int64_t);
extern int64_t jc_module_addReads(int64_t, int64_t);
extern int32_t jc_module_canRead(int64_t, int64_t);
extern int64_t jc_module_descriptor_empty_optional(int64_t);
extern int64_t jc_module_descriptor_empty_set(int64_t);
extern int32_t jc_module_descriptor_equals(int64_t, int64_t);
extern int32_t jc_module_descriptor_hashCode(int64_t);
extern int64_t jc_module_descriptor_mainClass(int64_t);
extern int64_t jc_module_descriptor_name(int64_t);
extern int64_t jc_module_descriptor_packages(int64_t);
extern int64_t jc_module_descriptor_toString(int64_t);
extern int64_t jc_module_finder_find(int64_t, int64_t);
extern int64_t jc_module_finder_findAll(int64_t);
extern int64_t jc_module_finder_of(int64_t);
extern int64_t jc_module_finder_ofSystem(void);
extern int64_t jc_module_finder_of_strings(int64_t);
extern int64_t jc_module_getClassLoader(int64_t);
extern int64_t jc_module_getDescriptor(int64_t);
extern int64_t jc_module_getLayer(int64_t);
extern int64_t jc_module_getName(int64_t);
extern int64_t jc_module_getPackages(int64_t);
extern int64_t jc_module_getResourceAsStream(int64_t, int64_t);
extern int32_t jc_module_isExported(int64_t, int64_t, int64_t);
extern int32_t jc_module_isExported1(int64_t, int64_t);
extern int32_t jc_module_isNamed(int64_t);
extern int32_t jc_module_isOpen(int64_t, int64_t, int64_t);
extern int32_t jc_module_isOpen1(int64_t, int64_t);
extern int32_t jc_module_isUnnamed(int64_t);
extern int64_t jc_module_layer_boot(void);
extern int64_t jc_module_layer_configuration(int64_t);
extern int64_t jc_module_layer_controller_layer(int64_t);
extern int64_t jc_module_layer_define_many_inst(int64_t, int64_t, int64_t);
extern int64_t jc_module_layer_define_many_static(int64_t, int64_t, int64_t);
extern int64_t jc_module_layer_define_one_inst(int64_t, int64_t, int64_t);
extern int64_t jc_module_layer_define_one_static(int64_t, int64_t, int64_t);
extern int64_t jc_module_layer_empty(void);
extern int64_t jc_module_layer_findLoader(int64_t, int64_t);
extern int64_t jc_module_layer_findModule(int64_t, int64_t);
extern int64_t jc_module_layer_modules(int64_t);
extern int64_t jc_module_layer_parents(int64_t);
extern int64_t jc_module_layer_toString(int64_t);
extern int64_t jc_module_reference_descriptor(int64_t);
extern int64_t jc_module_reference_location(int64_t);
extern void jc_monitor_notify(int64_t, int32_t);
extern void jc_monitor_wait(int64_t, int64_t);
extern void jc_monitor_wait2(int64_t, int64_t, int32_t);
extern int64_t jc_mt_append_params(int64_t, int64_t);
extern int64_t jc_mt_append_params_list(int64_t, int64_t);
extern int64_t jc_mt_change_param(int64_t, int32_t, int64_t);
extern int64_t jc_mt_change_return(int64_t, int64_t);
extern int64_t jc_mt_descriptor(int64_t);
extern int64_t jc_mt_drop_params(int64_t, int32_t, int32_t);
extern int64_t jc_mt_equals(int64_t, int64_t);
extern int64_t jc_mt_erase(int64_t);
extern int64_t jc_mt_from_desc(int64_t, int64_t);
extern int64_t jc_mt_generic(int64_t);
extern int64_t jc_mt_has_primitives(int64_t);
extern int64_t jc_mt_has_wrappers(int64_t);
extern int64_t jc_mt_hashCode(int64_t);
extern int64_t jc_mt_insert_params(int64_t, int32_t, int64_t);
extern int64_t jc_mt_insert_params_list(int64_t, int32_t, int64_t);
extern int64_t jc_mt_last_param_type(int64_t);
extern int64_t jc_mt_of1(int64_t);
extern int64_t jc_mt_of2(int64_t, int64_t);
extern int64_t jc_mt_of2_var(int64_t, int64_t, int64_t);
extern int64_t jc_mt_of_array(int64_t, int64_t);
extern int64_t jc_mt_of_list(int64_t, int64_t);
extern int64_t jc_mt_of_mt(int64_t, int64_t);
extern int64_t jc_mt_param_array(int64_t);
extern int64_t jc_mt_param_count(int64_t);
extern int64_t jc_mt_param_list(int64_t);
extern int64_t jc_mt_param_type(int64_t, int32_t);
extern int64_t jc_mt_return_type(int64_t);
extern int64_t jc_mt_toString(int64_t);
extern int64_t jc_mt_to_desc(int64_t);
extern int64_t jc_mt_unwrap(int64_t);
extern int64_t jc_mt_wrap(int64_t);
extern void jc_noop(int64_t);
extern int64_t jc_null_obj(void);
extern int64_t jc_number_double(int64_t);
extern int64_t jc_number_float(int64_t);
extern int32_t jc_number_int(int64_t);
extern int64_t jc_number_long(int64_t);
extern int64_t jc_obj_class(int64_t);
extern int64_t jc_obj_clone(int64_t);
extern int32_t jc_obj_equals(int64_t, int64_t);
extern int32_t jc_obj_hashCode(int64_t);
extern int32_t jc_obj_isnull(int64_t);
extern int32_t jc_obj_nonnull(int64_t);
extern int64_t jc_obj_toString(int64_t);
extern int32_t jc_objects_checkFromIndexSize(int32_t, int32_t, int32_t);
extern int32_t jc_objects_checkFromToIndex(int32_t, int32_t, int32_t);
extern int32_t jc_objects_checkIndex(int32_t, int32_t);
extern int32_t jc_objects_hash(int64_t);
extern int32_t jc_objects_hashCode(int64_t);
extern int64_t jc_objects_requireNonNull_supplier(int64_t, int64_t);
extern int64_t jc_objects_toString(int64_t);
extern int64_t jc_objects_toString_null(int64_t, int64_t);
extern int64_t jc_optional_empty(void);
extern int64_t jc_optional_filter(int64_t, int64_t);
extern int64_t jc_optional_flatMap(int64_t, int64_t);
extern int64_t jc_optional_get(int64_t);
extern void jc_optional_ifPresent(int64_t, int64_t);
extern void jc_optional_ifPresentOrElse(int64_t, int64_t, int64_t);
extern int32_t jc_optional_isEmpty(int64_t);
extern int32_t jc_optional_isPresent(int64_t);
extern int64_t jc_optional_map(int64_t, int64_t);
extern int64_t jc_optional_of(int64_t);
extern int64_t jc_optional_of_nullable(int64_t);
extern int64_t jc_optional_or(int64_t, int64_t);
extern int64_t jc_optional_orElse(int64_t, int64_t);
extern int64_t jc_optional_orElseGet(int64_t, int64_t);
extern int64_t jc_optional_toString(int64_t);
extern void jc_os_close(int64_t);
extern void jc_os_flush(int64_t);
extern int64_t jc_os_getFD(int64_t);
extern void jc_os_init_fd(int64_t, int64_t);
extern void jc_os_init_file(int64_t, int64_t, int32_t);
extern void jc_os_init_file_obj(int64_t, int64_t, int32_t);
extern void jc_os_write1(int64_t, int32_t);
extern void jc_os_write_arr(int64_t, int64_t, int32_t, int32_t);
extern int32_t jc_package_equals(int64_t, int64_t);
extern int64_t jc_package_getImplementationTitle(int64_t);
extern int64_t jc_package_getImplementationVendor(int64_t);
extern int64_t jc_package_getImplementationVersion(int64_t);
extern int64_t jc_package_getName(int64_t);
extern int64_t jc_package_getSpecificationTitle(int64_t);
extern int64_t jc_package_getSpecificationVendor(int64_t);
extern int64_t jc_package_getSpecificationVersion(int64_t);
extern int32_t jc_package_hashCode(int64_t);
extern int32_t jc_package_isSealed(int64_t);
extern int32_t jc_package_isSealed_url(int64_t, int64_t);
extern int64_t jc_package_toString(int64_t);
extern int64_t jc_parameterized_getActualTypeArguments(int64_t);
extern int64_t jc_parameterized_getOwnerType(int64_t);
extern int64_t jc_parameterized_getRawType(int64_t);
extern void jc_piped_in_connect(int64_t, int64_t);
extern void jc_piped_in_init(int64_t, int32_t);
extern void jc_piped_in_init_out(int64_t, int64_t, int32_t);
extern void jc_piped_out_connect(int64_t, int64_t);
extern void jc_piped_out_init(int64_t);
extern void jc_piped_out_init_in(int64_t, int64_t);
extern void jc_piped_reader_connect(int64_t, int64_t);
extern void jc_piped_reader_init(int64_t, int32_t);
extern void jc_piped_reader_init_writer(int64_t, int64_t, int32_t);
extern int32_t jc_piped_reader_ready(int64_t);
extern void jc_piped_writer_connect(int64_t, int64_t);
extern void jc_piped_writer_init(int64_t);
extern void jc_piped_writer_init_reader(int64_t, int64_t);
extern void jc_print_stack_trace(int64_t);
extern int64_t jc_props_get(int64_t, int64_t);
extern int64_t jc_props_get_or(int64_t, int64_t, int64_t);
extern void jc_props_init(int64_t);
extern void jc_props_init_defaults(int64_t, int64_t);
extern void jc_props_load_stream(int64_t, int64_t);
extern int64_t jc_props_names(int64_t);
extern int64_t jc_props_set(int64_t, int64_t, int64_t);
extern int32_t jc_props_size(int64_t);
extern void jc_props_store_stream(int64_t, int64_t, int64_t);
extern int64_t jc_proxy_get_handler(int64_t);
extern int32_t jc_proxy_is_proxy(int64_t);
extern int64_t jc_proxy_new_instance(int64_t, int64_t, int64_t);
extern void jc_ps_append_range(int64_t, int64_t, int32_t, int32_t);
extern int64_t jc_ps_charset(int64_t);
extern int32_t jc_ps_checkError_r(int64_t);
extern void jc_ps_close(int64_t);
extern void jc_ps_flush(int64_t);
extern void jc_ps_init_file(int64_t, int64_t);
extern void jc_ps_init_file_cs(int64_t, int64_t, int64_t);
extern void jc_ps_init_file_obj(int64_t, int64_t);
extern void jc_ps_init_file_obj_cs(int64_t, int64_t, int64_t);
extern void jc_ps_init_stream(int64_t, int64_t);
extern void jc_ps_init_stream_flush(int64_t, int64_t, int32_t);
extern void jc_ps_init_stream_flush_cs(int64_t, int64_t, int32_t, int64_t);
extern void jc_ps_print_bool(int64_t, int32_t);
extern void jc_ps_print_char(int64_t, int32_t);
extern void jc_ps_print_chars(int64_t, int64_t);
extern void jc_ps_print_double(int64_t, int64_t);
extern void jc_ps_print_float(int64_t, int64_t);
extern void jc_ps_print_int(int64_t, int32_t);
extern void jc_ps_print_long(int64_t, int64_t);
extern void jc_ps_print_obj(int64_t, int64_t);
extern void jc_ps_print_str(int64_t, int64_t);
extern void jc_ps_printf(int64_t, int64_t, int64_t);
extern void jc_ps_printf_locale(int64_t, int64_t, int64_t, int64_t);
extern void jc_ps_println_bool(int64_t, int32_t);
extern void jc_ps_println_char(int64_t, int32_t);
extern void jc_ps_println_chars(int64_t, int64_t);
extern void jc_ps_println_double(int64_t, int64_t);
extern void jc_ps_println_float(int64_t, int64_t);
extern void jc_ps_println_int(int64_t, int32_t);
extern void jc_ps_println_long(int64_t, int64_t);
extern void jc_ps_println_nl(int64_t);
extern void jc_ps_println_obj(int64_t, int64_t);
extern void jc_ps_println_str(int64_t, int64_t);
extern void jc_ps_writeBytes(int64_t, int64_t);
extern void jc_pushback_in_init(int64_t, int64_t, int32_t);
extern void jc_pushback_in_unread1(int64_t, int32_t);
extern void jc_pushback_in_unread_arr(int64_t, int64_t, int32_t, int32_t);
extern void jc_pushback_reader_init(int64_t, int64_t, int32_t);
extern void jc_pushback_reader_unread1(int64_t, int32_t);
extern void jc_pushback_reader_unread_chars(int64_t, int64_t, int32_t, int32_t);
extern void jc_pw_append_range(int64_t, int64_t, int32_t, int32_t);
extern void jc_pw_append_seq(int64_t, int64_t);
extern int32_t jc_pw_checkError_r(int64_t);
extern void jc_pw_close(int64_t);
extern void jc_pw_flush(int64_t);
extern void jc_pw_print_bool(int64_t, int32_t);
extern void jc_pw_print_char(int64_t, int32_t);
extern void jc_pw_print_chars(int64_t, int64_t);
extern void jc_pw_print_double(int64_t, int64_t);
extern void jc_pw_print_float(int64_t, int64_t);
extern void jc_pw_print_int(int64_t, int32_t);
extern void jc_pw_print_long(int64_t, int64_t);
extern void jc_pw_print_object(int64_t, int64_t);
extern void jc_pw_print_str(int64_t, int64_t);
extern void jc_pw_printf(int64_t, int64_t, int64_t);
extern void jc_pw_printf_locale(int64_t, int64_t, int64_t, int64_t);
extern void jc_pw_println_bool(int64_t, int32_t);
extern void jc_pw_println_char(int64_t, int32_t);
extern void jc_pw_println_chars(int64_t, int64_t);
extern void jc_pw_println_double(int64_t, int64_t);
extern void jc_pw_println_float(int64_t, int64_t);
extern void jc_pw_println_int(int64_t, int32_t);
extern void jc_pw_println_long(int64_t, int64_t);
extern void jc_pw_println_nl(int64_t);
extern void jc_pw_println_object(int64_t, int64_t);
extern void jc_pw_println_str(int64_t, int64_t);
extern void jc_raf_close(int64_t);
extern int64_t jc_raf_getChannel(int64_t);
extern void jc_raf_init(int64_t, int64_t, int64_t);
extern void jc_raf_init_file(int64_t, int64_t, int64_t);
extern int64_t jc_raf_length(int64_t);
extern int64_t jc_raf_pos(int64_t);
extern int32_t jc_raf_read(int64_t);
extern int32_t jc_raf_read_arr(int64_t, int64_t, int32_t, int32_t);
extern void jc_raf_read_fully(int64_t, int64_t, int32_t, int32_t);
extern void jc_raf_seek(int64_t, int64_t);
extern void jc_raf_set_length(int64_t, int64_t);
extern void jc_raf_write1(int64_t, int32_t);
extern void jc_raf_write_arr(int64_t, int64_t, int32_t, int32_t);
extern void jc_random_init(int64_t);
extern void jc_random_init_seed(int64_t, int64_t);
extern int32_t jc_random_nextBoolean(int64_t);
extern int64_t jc_random_nextDouble(int64_t);
extern int64_t jc_random_nextFloat(int64_t);
extern int32_t jc_random_nextInt(int64_t);
extern int32_t jc_random_nextIntBound(int64_t, int32_t);
extern int64_t jc_random_nextLong(int64_t);
extern void jc_random_setSeed(int64_t, int64_t);
extern void jc_reader_close(int64_t);
extern int64_t jc_reader_encoding(int64_t);
extern void jc_reader_init(int64_t, int64_t);
extern int64_t jc_reader_lines(int64_t);
extern void jc_reader_mark(int64_t, int32_t);
extern int32_t jc_reader_markSupported(int64_t);
extern int64_t jc_reader_null(void);
extern void jc_reader_open_fd(int64_t, int64_t);
extern void jc_reader_open_file(int64_t, int64_t);
extern void jc_reader_open_file_cs(int64_t, int64_t, int64_t);
extern void jc_reader_open_file_obj(int64_t, int64_t);
extern void jc_reader_open_file_obj_cs(int64_t, int64_t, int64_t);
extern int32_t jc_reader_read1(int64_t);
extern int64_t jc_reader_readLine(int64_t);
extern int32_t jc_reader_read_arr(int64_t, int64_t);
extern int32_t jc_reader_read_arr_range(int64_t, int64_t, int32_t, int32_t);
extern int32_t jc_reader_ready(int64_t);
extern void jc_reader_reset(int64_t);
extern int64_t jc_reader_skip(int64_t, int64_t);
extern int64_t jc_reader_transferTo(int64_t, int64_t);
extern void jc_reader_wrap(int64_t, int64_t);
extern void jc_reader_wrap_size(int64_t, int64_t, int32_t);
extern void jc_reader_wrap_stream(int64_t, int64_t);
extern void jc_reader_wrap_stream_charset(int64_t, int64_t, int64_t);
extern int64_t jc_cleaner_create(void);
extern int64_t jc_cleaner_create_factory(int64_t);
extern int64_t jc_cleaner_register(int64_t, int64_t, int64_t);
extern void jc_cleanable_clean(int64_t);
extern void jc_ref_clear(int64_t);
extern int32_t jc_ref_enqueue(int64_t);
extern int64_t jc_ref_get(int64_t);
extern void jc_ref_init_phantom(int64_t, int64_t, int64_t);
extern void jc_ref_init_soft(int64_t, int64_t, int64_t);
extern void jc_ref_init_weak(int64_t, int64_t, int64_t);
extern int32_t jc_ref_isEnqueued(int64_t);
extern int64_t jc_reflect_array_get(int64_t, int32_t);
extern void jc_reflect_array_set(int64_t, int32_t, int64_t);
extern int64_t jc_reflect_class_getRecordComponents(int64_t);
extern int32_t jc_reflect_class_isRecord(int64_t);
extern int64_t jc_reflect_class_newInstance_caller(int64_t, void *);
extern int64_t jc_reflect_constructor_newInstance_caller(int64_t, int64_t, void *);
extern int32_t jc_reflect_field_bool_caller(int64_t, int64_t, void *);
extern int64_t jc_reflect_field_get_caller(int64_t, int64_t, void *);
extern int32_t jc_reflect_field_int_caller(int64_t, int64_t, void *);
extern int64_t jc_reflect_field_long_caller(int64_t, int64_t, void *);
extern void jc_reflect_field_set_bool_caller(int64_t, int64_t, int32_t, void *);
extern void jc_reflect_field_set_caller(int64_t, int64_t, int64_t, void *);
extern void jc_reflect_field_set_int_caller(int64_t, int64_t, int32_t, void *);
extern void jc_reflect_field_set_long_caller(int64_t, int64_t, int64_t, void *);
extern int64_t jc_reflect_forName(int64_t);
extern int64_t jc_reflect_forName_init(int64_t, int32_t, int64_t);
extern int64_t jc_reflect_getConstructors(int64_t);
extern int64_t jc_reflect_getDeclaredConstructor(int64_t, int64_t);
extern int64_t jc_reflect_getDeclaredConstructors(int64_t);
extern int64_t jc_reflect_getDeclaredField(int64_t, int64_t);
extern int64_t jc_reflect_getDeclaredFields(int64_t);
extern int64_t jc_reflect_getDeclaredMethod(int64_t, int64_t, int64_t);
extern int64_t jc_reflect_getDeclaredMethods(int64_t);
extern int64_t jc_reflect_getEnclosingConstructor(int64_t);
extern int64_t jc_reflect_getEnclosingMethod(int64_t);
extern int64_t jc_reflect_getField(int64_t, int64_t);
extern int64_t jc_reflect_getMethod(int64_t, int64_t, int64_t);
extern int32_t jc_reflect_isAccessible(int64_t);
extern int64_t jc_reflect_member_getParameterAnnotations(int64_t);
extern int64_t jc_reflect_member_getParameters(int64_t);
extern int32_t jc_reflect_member_isBridge(int64_t);
extern int32_t jc_reflect_member_isDefault(int64_t);
extern int32_t jc_reflect_member_isEnumConstant(int64_t);
extern int32_t jc_reflect_member_isSynthetic(int64_t);
extern int32_t jc_reflect_member_isVarArgs(int64_t);
extern int32_t jc_reflect_member_modifiers(int64_t);
extern int64_t jc_reflect_member_name(int64_t);
extern int32_t jc_reflect_member_param_count(int64_t);
extern int64_t jc_reflect_member_params(int64_t);
extern int64_t jc_reflect_member_type(int64_t);
extern int64_t jc_reflect_method_invoke_caller(int64_t, int64_t, int64_t, void *);
extern int32_t jc_reflect_parameter_equals(int64_t, int64_t);
extern int64_t jc_reflect_parameter_getAnnotatedType(int64_t);
extern int64_t jc_reflect_parameter_getDeclaringExecutable(int64_t);
extern int32_t jc_reflect_parameter_getModifiers(int64_t);
extern int64_t jc_reflect_parameter_getName(int64_t);
extern int64_t jc_reflect_parameter_getParameterizedType(int64_t);
extern int64_t jc_reflect_parameter_getType(int64_t);
extern int32_t jc_reflect_parameter_hashCode(int64_t);
extern int32_t jc_reflect_parameter_isImplicit(int64_t);
extern int32_t jc_reflect_parameter_isNamePresent(int64_t);
extern int32_t jc_reflect_parameter_isSynthetic(int64_t);
extern int32_t jc_reflect_parameter_isVarArgs(int64_t);
extern int64_t jc_reflect_parameter_toString(int64_t);
extern int64_t jc_reflect_record_component_getAccessor(int64_t);
extern int64_t jc_reflect_record_component_getAnnotatedType(int64_t);
extern int64_t jc_reflect_record_component_getDeclaringRecord(int64_t);
extern int64_t jc_reflect_record_component_getGenericSignature(int64_t);
extern int64_t jc_reflect_record_component_getGenericType(int64_t);
extern int64_t jc_reflect_record_component_getName(int64_t);
extern int64_t jc_reflect_record_component_getType(int64_t);
extern int64_t jc_reflect_record_component_toString(int64_t);
extern void jc_reflect_setAccessible(int64_t, int32_t);
extern void jc_reflect_setAccessible_array(int64_t, int32_t);
extern int32_t jc_reflect_trySetAccessible(int64_t);
extern void jc_refqueue_init(int64_t);
extern int64_t jc_refqueue_peek(int64_t);
extern int64_t jc_refqueue_poll(int64_t);
extern int64_t jc_refqueue_remove(int64_t);
extern int64_t jc_refqueue_remove_timeout(int64_t, int64_t);
extern int64_t jc_require_nonnull(int64_t);
extern int32_t jc_resolved_module_equals(int64_t, int64_t);
extern int32_t jc_resolved_module_hashCode(int64_t);
extern int64_t jc_resolved_module_name(int64_t);
extern int64_t jc_resolved_module_reference(int64_t);
extern int64_t jc_resolved_module_toString(int64_t);
extern int64_t jc_roundingmode_name(int64_t);
extern int32_t jc_roundingmode_ordinal(int64_t);
extern int64_t jc_roundingmode_toString(int64_t);
extern int64_t jc_roundingmode_valueOf(int64_t);
extern int64_t jc_roundingmode_values(void);
extern void jc_runtime_addShutdownHook(int64_t, int64_t);
extern int64_t jc_runtime_getRuntime(void);
extern int64_t jc_runtime_freeMemory(int64_t);
extern int64_t jc_runtime_totalMemory(int64_t);
extern int64_t jc_runtime_maxMemory(int64_t);
extern void jc_runtime_gc(int64_t);
extern void jc_runtime_runFinalization(int64_t);
extern int32_t jc_runtime_availableProcessors(int64_t);
extern void jc_runtime_load(int64_t, int64_t);
extern void jc_runtime_loadLibrary(int64_t, int64_t);
extern int32_t jc_runtime_removeShutdownHook(int64_t, int64_t);
extern void jc_sb_append_bool(int64_t, int32_t);
extern void jc_sb_append_char(int64_t, int32_t);
extern void jc_sb_append_chars(int64_t, int64_t);
extern void jc_sb_append_chars_range(int64_t, int64_t, int32_t, int32_t);
extern void jc_sb_append_code_point(int64_t, int32_t);
extern void jc_sb_append_double(int64_t, int64_t);
extern void jc_sb_append_float(int64_t, int64_t);
extern void jc_sb_append_int(int64_t, int32_t);
extern void jc_sb_append_long(int64_t, int64_t);
extern void jc_sb_append_obj(int64_t, int64_t);
extern void jc_sb_append_seq(int64_t, int64_t);
extern void jc_sb_append_seq_range(int64_t, int64_t, int32_t, int32_t);
extern void jc_sb_append_str(int64_t, int64_t);
extern int32_t jc_sb_capacity(int64_t);
extern int32_t jc_sb_char_at(int64_t, int32_t);
extern int64_t jc_sb_chars(int64_t);
extern int32_t jc_sb_code_point_at(int64_t, int32_t);
extern int32_t jc_sb_code_point_before(int64_t, int32_t);
extern int32_t jc_sb_code_point_count(int64_t, int32_t, int32_t);
extern int64_t jc_sb_code_points(int64_t);
extern int32_t jc_sb_compareTo(int64_t, int64_t);
extern void jc_sb_delete_char_at(int64_t, int32_t);
extern void jc_sb_delete_range(int64_t, int32_t, int32_t);
extern void jc_sb_ensure_capacity(int64_t, int32_t);
extern void jc_sb_get_chars(int64_t, int32_t, int32_t, int64_t, int32_t);
extern int32_t jc_sb_index_of_char(int64_t, int32_t, int32_t);
extern int32_t jc_sb_index_of_str(int64_t, int64_t);
extern int32_t jc_sb_index_of_str_from(int64_t, int64_t, int32_t);
extern void jc_sb_init(int64_t);
extern void jc_sb_init_cap(int64_t, int32_t);
extern void jc_sb_init_seq(int64_t, int64_t);
extern void jc_sb_init_str(int64_t, int64_t);
extern void jc_sb_insert_bool(int64_t, int32_t, int32_t);
extern void jc_sb_insert_char(int64_t, int32_t, int32_t);
extern void jc_sb_insert_chars(int64_t, int32_t, int64_t, int32_t, int32_t);
extern void jc_sb_insert_double(int64_t, int32_t, int64_t);
extern void jc_sb_insert_float(int64_t, int32_t, int64_t);
extern void jc_sb_insert_int(int64_t, int32_t, int32_t);
extern void jc_sb_insert_long(int64_t, int32_t, int64_t);
extern void jc_sb_insert_obj(int64_t, int32_t, int64_t);
extern void jc_sb_insert_seq(int64_t, int32_t, int64_t);
extern void jc_sb_insert_seq_range(int64_t, int32_t, int64_t, int32_t, int32_t);
extern void jc_sb_insert_str(int64_t, int32_t, int64_t);
extern int32_t jc_sb_last_index_of_char(int64_t, int32_t, int32_t);
extern int32_t jc_sb_last_index_of_str(int64_t, int64_t);
extern int32_t jc_sb_last_index_of_str_from(int64_t, int64_t, int32_t);
extern int32_t jc_sb_length(int64_t);
extern int32_t jc_sb_offset_by_code_points(int64_t, int32_t, int32_t);
extern void jc_sb_replace_range(int64_t, int32_t, int32_t, int64_t);
extern void jc_sb_reverse(int64_t);
extern void jc_sb_set_char_at(int64_t, int32_t, int32_t);
extern void jc_sb_set_length(int64_t, int32_t);
extern int64_t jc_sb_substring(int64_t, int32_t, int32_t);
extern int64_t jc_sb_substring_from(int64_t, int32_t);
extern int64_t jc_sb_to_string(int64_t);
extern void jc_sequence_in_init2(int64_t, int64_t, int64_t);
extern void jc_sequence_in_init_enum(int64_t, int64_t);
extern int64_t jc_ser_class_forClass(int64_t);
extern int64_t jc_ser_class_getField(int64_t, int64_t);
extern int64_t jc_ser_class_getFields(int64_t);
extern int64_t jc_ser_class_getName(int64_t);
extern int64_t jc_ser_class_getSerialVersionUID(int64_t);
extern int64_t jc_ser_class_lookup(int64_t, int32_t);
extern int64_t jc_ser_class_toString(int64_t);
extern int64_t jc_ser_field_getName(int64_t);
extern int32_t jc_ser_field_getOffset(int64_t);
extern int64_t jc_ser_field_getType(int64_t);
extern int32_t jc_ser_field_getTypeCode(int64_t);
extern int64_t jc_ser_field_getTypeString(int64_t);
extern void jc_ser_field_init(int64_t, int64_t, int64_t);
extern void jc_ser_field_init_unshared(int64_t, int64_t, int64_t, int32_t);
extern int32_t jc_ser_field_isPrimitive(int64_t);
extern int32_t jc_ser_field_isUnshared(int64_t);
extern int64_t jc_ser_field_toString(int64_t);
extern int32_t jc_ser_read_available(int64_t);
extern int32_t jc_ser_read_boolean(int64_t);
extern int32_t jc_ser_read_byte(int64_t);
extern int32_t jc_ser_read_char(int64_t);
extern void jc_ser_read_close(int64_t);
extern void jc_ser_read_default(int64_t);
extern int64_t jc_ser_read_double(int64_t);
extern int64_t jc_ser_read_float(int64_t);
extern void jc_ser_read_fully(int64_t, int64_t);
extern void jc_ser_read_fully_range(int64_t, int64_t, int32_t, int32_t);
extern void jc_ser_read_init(int64_t, int64_t);
extern void jc_ser_read_init_null(int64_t);
extern int32_t jc_ser_read_int(int64_t);
extern int64_t jc_ser_read_long(int64_t);
extern int64_t jc_ser_read_object(int64_t);
extern int32_t jc_ser_read_replace_enable(int64_t, int32_t);
extern int32_t jc_ser_read_short(int64_t);
extern int32_t jc_ser_read_skip(int64_t, int32_t);
extern int64_t jc_ser_read_unshared(int64_t);
extern int32_t jc_ser_read_unsigned_byte(int64_t);
extern int32_t jc_ser_read_unsigned_short(int64_t);
extern int64_t jc_ser_read_utf(int64_t);
extern void jc_ser_write_boolean(int64_t, int32_t);
extern void jc_ser_write_byte(int64_t, int32_t);
extern void jc_ser_write_bytes(int64_t, int64_t);
extern void jc_ser_write_char(int64_t, int32_t);
extern void jc_ser_write_chars(int64_t, int64_t);
extern void jc_ser_write_close(int64_t);
extern void jc_ser_write_default(int64_t);
extern void jc_ser_write_double(int64_t, int64_t);
extern void jc_ser_write_float(int64_t, int64_t);
extern void jc_ser_write_flush(int64_t);
extern void jc_ser_write_init(int64_t, int64_t);
extern void jc_ser_write_init_null(int64_t);
extern void jc_ser_write_int(int64_t, int32_t);
extern void jc_ser_write_long(int64_t, int64_t);
extern void jc_ser_write_object(int64_t, int64_t);
extern void jc_ser_write_protocol(int64_t, int32_t);
extern int32_t jc_ser_write_replace_enable(int64_t, int32_t);
extern void jc_ser_write_reset(int64_t);
extern void jc_ser_write_short(int64_t, int32_t);
extern void jc_ser_write_unshared(int64_t, int64_t);
extern void jc_ser_write_utf(int64_t, int64_t);
extern int32_t jc_set_add(int64_t, int64_t);
extern void jc_set_clear(int64_t);
extern int32_t jc_set_contains(int64_t, int64_t);
extern int32_t jc_set_equals(int64_t, int64_t);
extern int32_t jc_set_hashCode(int64_t);
extern int32_t jc_set_isEmpty(int64_t);
extern int64_t jc_set_iterator(int64_t);
extern int32_t jc_set_remove(int64_t, int64_t);
extern int32_t jc_set_size(int64_t);
extern int64_t jc_set_to_string(int64_t);
extern int32_t jc_short_parseShort(int64_t);
extern int32_t jc_short_parseShort_radix(int64_t, int32_t);
extern void jc_sj_add(int64_t, int64_t);
extern void jc_sj_init(int64_t, int64_t);
extern void jc_sj_init3(int64_t, int64_t, int64_t, int64_t);
extern int32_t jc_sj_length(int64_t);
extern void jc_sj_merge(int64_t, int64_t);
extern void jc_sj_setEmptyValue(int64_t, int64_t);
extern int64_t jc_sj_toString(int64_t);
extern void jc_st_commentChar(int64_t, int32_t);
extern void jc_st_eolIsSignificant(int64_t, int32_t);
extern void jc_st_init_reader(int64_t, int64_t);
extern void jc_st_init_stream(int64_t, int64_t);
extern int32_t jc_st_lineno(int64_t);
extern void jc_st_lowerCaseMode(int64_t, int32_t);
extern int32_t jc_st_nextToken(int64_t);
extern void jc_st_ordinaryChar(int64_t, int32_t);
extern void jc_st_ordinaryChars(int64_t, int32_t, int32_t);
extern void jc_st_parseNumbers(int64_t);
extern void jc_st_pushBack(int64_t);
extern void jc_st_quoteChar(int64_t, int32_t);
extern void jc_st_resetSyntax(int64_t);
extern void jc_st_slashSlashComments(int64_t, int32_t);
extern void jc_st_slashStarComments(int64_t, int32_t);
extern int64_t jc_st_toString(int64_t);
extern void jc_st_whitespaceChars(int64_t, int32_t, int32_t);
extern void jc_st_wordChars(int64_t, int32_t, int32_t);
extern int64_t jc_ste_class(int64_t);
extern int64_t jc_ste_classLoaderName(int64_t);
extern int32_t jc_ste_equals(int64_t, int64_t);
extern int64_t jc_ste_file(int64_t);
extern int32_t jc_ste_hashCode(int64_t);
extern void jc_ste_init(int64_t, int64_t, int64_t, int64_t, int32_t);
extern void jc_ste_init7(int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int32_t);
extern int32_t jc_ste_isNativeMethod(int64_t);
extern int32_t jc_ste_line(int64_t);
extern int64_t jc_ste_method(int64_t);
extern int64_t jc_ste_moduleName(int64_t);
extern int64_t jc_ste_moduleVersion(int64_t);
extern int64_t jc_ste_toString(int64_t);
extern int32_t jc_str_charAt(int64_t, int32_t);
extern int64_t jc_str_chars(int64_t);
extern int32_t jc_str_codePointAt(int64_t, int32_t);
extern int32_t jc_str_codePointBefore(int64_t, int32_t);
extern int32_t jc_str_codePointCount(int64_t, int32_t, int32_t);
extern int64_t jc_str_code_points(int64_t);
extern int32_t jc_str_compareTo(int64_t, int64_t);
extern int32_t jc_str_compareToIgnoreCase(int64_t, int64_t);
extern int64_t jc_str_concat(int64_t, int64_t);
extern int32_t jc_str_contentEquals(int64_t, int64_t);
extern int32_t jc_str_endsWith(int64_t, int64_t);
extern int32_t jc_str_equals(int64_t, int64_t);
extern int32_t jc_str_equalsIgnoreCase(int64_t, int64_t);
extern void jc_str_getChars(int64_t, int32_t, int32_t, int64_t, int32_t);
extern int64_t jc_str_getbytes_charset(int64_t, int64_t);
extern int64_t jc_str_getbytes_cs(int64_t, int64_t);
extern int64_t jc_str_getbytes_utf8(int64_t);
extern int32_t jc_str_hashCode(int64_t);
extern int32_t jc_str_indexOf_codePoint(int64_t, int32_t, int32_t);
extern int32_t jc_str_indexOf_str(int64_t, int64_t, int32_t);
extern void jc_str_init_bytes(int64_t, int64_t);
extern void jc_str_init_bytes_charset(int64_t, int64_t, int64_t);
extern void jc_str_init_bytes_cs(int64_t, int64_t, int64_t);
extern void jc_str_init_bytes_range(int64_t, int64_t, int32_t, int32_t);
extern void jc_str_init_bytes_range_cs(int64_t, int64_t, int32_t, int32_t, int64_t);
extern void jc_str_init_bytes_range_name(int64_t, int64_t, int32_t, int32_t, int64_t);
extern void jc_str_init_chars(int64_t, int64_t);
extern void jc_str_init_chars_range(int64_t, int64_t, int32_t, int32_t);
extern void jc_str_init_codepoints(int64_t, int64_t, int32_t, int32_t);
extern void jc_str_init_seq(int64_t, int64_t);
extern void jc_str_init_str(int64_t, int64_t);
extern int32_t jc_str_isBlank(int64_t);
extern int32_t jc_str_isEmpty(int64_t);
extern int32_t jc_str_lastIndexOf_char_from(int64_t, int32_t, int32_t);
extern int32_t jc_str_lastIndexOf_codePoint(int64_t, int32_t, int32_t);
extern int32_t jc_str_lastIndexOf_str_from(int64_t, int64_t, int32_t);
extern int32_t jc_str_length(int64_t);
extern int64_t jc_str_lines(int64_t);
extern int32_t jc_str_offsetByCodePoints(int64_t, int32_t, int32_t);
extern int32_t jc_str_regionMatches(int64_t, int32_t, int32_t, int64_t, int32_t, int32_t);
extern int32_t jc_str_regionMatches_plain(int64_t, int32_t, int64_t, int32_t, int32_t);
extern int64_t jc_str_repeat(int64_t, int32_t);
extern int64_t jc_str_replace_char(int64_t, int32_t, int32_t);
extern int64_t jc_str_replace_str(int64_t, int64_t, int64_t);
extern int32_t jc_str_startsWith(int64_t, int64_t, int32_t);
extern int64_t jc_str_strip(int64_t);
extern int64_t jc_str_strip_leading(int64_t);
extern int64_t jc_str_strip_trailing(int64_t);
extern int64_t jc_str_substring(int64_t, int32_t, int32_t);
extern int64_t jc_str_substring_from(int64_t, int32_t);
extern int64_t jc_str_toCharArray(int64_t);
extern int64_t jc_str_toLowerCase(int64_t);
extern int64_t jc_str_toLowerCase_locale(int64_t, int64_t);
extern int64_t jc_str_toString(int64_t);
extern int64_t jc_str_toUpperCase(int64_t);
extern int64_t jc_str_toUpperCase_locale(int64_t, int64_t);
extern int64_t jc_str_trim(int64_t);
extern int32_t jc_stream_allMatch(int64_t, int64_t);
extern int32_t jc_stream_anyMatch(int64_t, int64_t);
extern int64_t jc_stream_collect(int64_t, int64_t);
extern int64_t jc_stream_count(int64_t);
extern int64_t jc_stream_distinct(int64_t);
extern int64_t jc_stream_filter(int64_t, int64_t);
extern int64_t jc_stream_findFirst(int64_t);
extern void jc_stream_forEach(int64_t, int64_t);
extern int32_t jc_stream_isParallel(int64_t);
extern int64_t jc_stream_limit(int64_t, int32_t);
extern int64_t jc_stream_map(int64_t, int64_t);
extern int64_t jc_stream_mapToInt(int64_t, int64_t);
extern int32_t jc_stream_noneMatch(int64_t, int64_t);
extern int64_t jc_stream_of_array(int64_t);
extern int64_t jc_stream_parallel(int64_t);
extern int64_t jc_stream_reduce(int64_t, int64_t, int64_t);
extern int64_t jc_stream_reduce_opt(int64_t, int64_t);
extern int64_t jc_stream_sequential(int64_t);
extern int64_t jc_stream_skip(int64_t, int32_t);
extern int64_t jc_stream_sorted(int64_t);
extern int64_t jc_stream_sorted_cmp(int64_t, int64_t);
extern int64_t jc_stream_source(int64_t);
extern int64_t jc_stream_source_parallel(int64_t);
extern int64_t jc_stream_toArray(int64_t);
extern int64_t jc_stream_toArray_fill(int64_t, int64_t);
extern int32_t jc_string_contains(int64_t, int64_t);
extern int64_t jc_string_from_chars(int64_t);
extern int64_t jc_string_from_chars_range(int64_t, int32_t, int32_t);
extern int64_t jc_string_join_array(int64_t, int64_t);
extern int64_t jc_string_join_list(int64_t, int64_t);
extern int32_t jc_string_lastIndexOf_str(int64_t, int64_t);
extern int32_t jc_string_matches(int64_t, int64_t);
extern int64_t jc_string_replaceAll(int64_t, int64_t, int64_t);
extern int64_t jc_string_replaceFirst(int64_t, int64_t, int64_t);
extern int64_t jc_string_split(int64_t, int64_t);
extern int64_t jc_string_split_limit(int64_t, int64_t, int32_t);
extern int32_t jc_string_to_int(int64_t);
extern int32_t jc_string_to_int_radix(int64_t, int32_t);
extern int64_t jc_string_to_long(int64_t);
extern int64_t jc_string_to_long_radix(int64_t, int32_t);
extern int64_t jc_stringwriter_getBuffer(int64_t);
extern int64_t jc_system_clearProperty(int64_t);
extern int64_t jc_system_console(void);
extern int64_t jc_system_currentTimeMillis(void);
extern void jc_system_gc(void);
extern int64_t jc_system_getProperties(void);
extern int64_t jc_system_getProperty(int64_t);
extern int64_t jc_system_getPropertyOr(int64_t, int64_t);
extern int64_t jc_system_getenv(int64_t);
extern int32_t jc_system_identityHashCode(int64_t);
extern int64_t jc_system_lineSeparator(void);
extern void jc_system_load(int64_t);
extern void jc_system_loadLibrary(int64_t);
extern int64_t jc_system_mapLibraryName(int64_t);
extern int64_t jc_system_nanoTime(void);
extern void jc_system_runFinalization(void);
extern int64_t jc_system_setProperty(int64_t, int64_t);
extern void jc_system_setSecurityManager(int64_t);
extern int64_t jc_thread_current(void);
extern int64_t jc_thread_getContextClassLoader(int64_t);
extern int64_t jc_thread_getDefaultUncaughtExceptionHandler(void);
extern int64_t jc_thread_getName(int64_t);
extern int64_t jc_thread_getThreadGroup(int64_t);
extern int64_t jc_thread_getUncaughtExceptionHandler(int64_t);
extern int32_t jc_thread_holds_lock(int64_t);
extern int64_t jc_thread_id(int64_t);
extern void jc_thread_init(int64_t);
extern void jc_thread_init_ex(int64_t, int64_t, int64_t, int64_t);
extern void jc_thread_init_ex_stack(int64_t, int64_t, int64_t, int64_t, int64_t);
extern void jc_thread_init_group_name(int64_t, int64_t, int64_t);
extern void jc_thread_init_name(int64_t, int64_t);
extern void jc_thread_init_r(int64_t, int64_t);
extern void jc_thread_init_rn(int64_t, int64_t, int64_t);
extern void jc_thread_interrupt(int64_t);
extern int32_t jc_thread_interrupted_clear(void);
extern int32_t jc_thread_isAlive(int64_t);
extern int32_t jc_thread_isDaemon(int64_t);
extern int32_t jc_thread_isInterrupted(int64_t);
extern void jc_thread_join(int64_t);
extern void jc_thread_join_ms(int64_t, int64_t);
extern void jc_thread_join_nanos(int64_t, int64_t, int32_t);
extern int32_t jc_thread_priority(int64_t);
extern void jc_thread_setContextClassLoader(int64_t, int64_t);
extern void jc_thread_setDaemon(int64_t, int32_t);
extern void jc_thread_setDefaultUncaughtExceptionHandler(int64_t);
extern void jc_thread_setName(int64_t, int64_t);
extern void jc_thread_setPriority(int64_t, int32_t);
extern void jc_thread_setUncaughtExceptionHandler(int64_t, int64_t);
extern void jc_thread_sleep(int64_t);
extern void jc_thread_sleep2(int64_t, int32_t);
extern void jc_thread_start(int64_t);
extern int64_t jc_thread_toString(int64_t);
extern void jc_thread_yield(void);
extern int32_t jc_threadgroup_activeCount(int64_t);
extern void jc_threadgroup_destroy(int64_t);
extern int32_t jc_threadgroup_enumerate(int64_t, int64_t, int32_t);
extern int32_t jc_threadgroup_getMaxPriority(int64_t);
extern int64_t jc_threadgroup_getName(int64_t);
extern int64_t jc_threadgroup_getParent(int64_t);
extern void jc_threadgroup_init(int64_t, int64_t, int64_t);
extern void jc_threadgroup_init_name(int64_t, int64_t);
extern void jc_threadgroup_interrupt(int64_t);
extern int32_t jc_threadgroup_isDaemon(int64_t);
extern int32_t jc_threadgroup_parentOf(int64_t, int64_t);
extern void jc_threadgroup_setDaemon(int64_t, int32_t);
extern void jc_threadgroup_setMaxPriority(int64_t, int32_t);
extern int64_t jc_threadgroup_toString(int64_t);
extern void jc_threadgroup_uncaughtException(int64_t, int64_t, int64_t);
extern void jc_throwable_addSuppressed(int64_t, int64_t);
extern int64_t jc_throwable_fillInStackTrace(int64_t);
extern int64_t jc_throwable_getCause(int64_t);
extern int64_t jc_throwable_getMessage(int64_t);
extern int64_t jc_throwable_getStackTrace(int64_t);
extern int64_t jc_throwable_getSuppressed(int64_t);
extern void jc_throwable_init(int64_t, int64_t);
extern int64_t jc_throwable_initCause(int64_t, int64_t);
extern void jc_throwable_init_cause(int64_t, int64_t, int64_t);
extern void jc_throwable_init_cause_only(int64_t, int64_t);
extern void jc_throwable_init_obj(int64_t, int64_t);
extern int64_t jc_throwable_to_string(int64_t);
extern int64_t jc_tls_get(int64_t);
extern void jc_tls_init(int64_t);
extern void jc_tls_remove(int64_t);
extern void jc_tls_set(int64_t, int64_t);
extern int64_t jc_tls_with(int64_t);
extern void jc_tree_clear(int64_t);
extern int64_t jc_tree_comparator(int64_t);
extern int32_t jc_tree_contains(int64_t, int64_t);
extern int64_t jc_tree_descending_map(int64_t);
extern int64_t jc_tree_entrySet(int64_t);
extern int64_t jc_tree_firstKey(int64_t);
extern int64_t jc_tree_get(int64_t, int64_t);
extern int64_t jc_tree_get_or(int64_t, int64_t, int64_t);
extern int64_t jc_tree_head_map(int64_t, int64_t, int32_t);
extern int64_t jc_tree_head_map_i(int64_t, int64_t);
extern void jc_tree_init(int64_t);
extern void jc_tree_init_cmp(int64_t, int64_t);
extern void jc_tree_init_map(int64_t, int64_t);
extern void jc_tree_init_sorted(int64_t, int64_t);
extern int64_t jc_tree_keySet(int64_t);
extern int64_t jc_tree_lastKey(int64_t);
extern int64_t jc_tree_put(int64_t, int64_t, int64_t);
extern int64_t jc_tree_remove(int64_t, int64_t);
extern int64_t jc_tree_sub_map(int64_t, int64_t, int32_t, int64_t, int32_t);
extern int64_t jc_tree_sub_map_ii(int64_t, int64_t, int64_t);
extern int64_t jc_tree_tail_map(int64_t, int64_t, int32_t);
extern int64_t jc_tree_tail_map_i(int64_t, int64_t);
extern int64_t jc_tree_values(int64_t);
extern int32_t jc_treeset_add(int64_t, int64_t);
extern void jc_treeset_clear(int64_t);
extern int64_t jc_treeset_comparator(int64_t);
extern int32_t jc_treeset_contains(int64_t, int64_t);
extern int64_t jc_treeset_first(int64_t);
extern void jc_treeset_init(int64_t);
extern void jc_treeset_init_cmp(int64_t, int64_t);
extern void jc_treeset_init_coll(int64_t, int64_t);
extern int32_t jc_treeset_isEmpty(int64_t);
extern int64_t jc_treeset_iterator(int64_t);
extern int64_t jc_treeset_last(int64_t);
extern int32_t jc_treeset_remove(int64_t, int64_t);
extern int32_t jc_treeset_size(int64_t);
extern int64_t jc_treeset_to_string(int64_t);
extern int32_t jc_type_equals(int64_t, int64_t);
extern int64_t jc_type_getTypeName(int64_t);
extern int32_t jc_type_hashCode(int64_t);
extern int64_t jc_type_toString(int64_t);
extern int64_t jc_typevar_getAnnotatedBounds(int64_t);
extern int64_t jc_typevar_getBounds(int64_t);
extern int64_t jc_typevar_getGenericDeclaration(int64_t);
extern int64_t jc_typevar_getName(int64_t);
extern int64_t jc_unbox(int64_t);
extern int32_t jc_uuid_compareTo(int64_t, int64_t);
extern int32_t jc_uuid_equals(int64_t, int64_t);
extern int64_t jc_uuid_fromString(int64_t);
extern int64_t jc_uuid_getLeast(int64_t);
extern int64_t jc_uuid_getMost(int64_t);
extern int32_t jc_uuid_hashCode(int64_t);
extern void jc_uuid_init(int64_t, int64_t, int64_t);
extern int64_t jc_uuid_random(void);
extern int64_t jc_uuid_toString(int64_t);
extern int32_t jc_uuid_variant(int64_t);
extern int32_t jc_uuid_version(int64_t);
extern void jc_varhandle_fence(void);
extern int64_t jc_varhandle_new_array(int64_t);
extern int64_t jc_varhandle_new_field(int64_t, int64_t, int64_t, int64_t, int32_t);
extern int64_t jc_wildcard_getLowerBounds(int64_t);
extern int64_t jc_wildcard_getUpperBounds(int64_t);
extern void jc_writer_append_char(int64_t, int32_t);
extern void jc_writer_append_seq(int64_t, int64_t);
extern void jc_writer_append_seq_range(int64_t, int64_t, int32_t, int32_t);
extern void jc_writer_close(int64_t);
extern void jc_writer_fd_init(int64_t, int64_t, int32_t);
extern void jc_writer_file_init(int64_t, int64_t, int32_t);
extern void jc_writer_file_init_cs(int64_t, int64_t, int64_t, int32_t);
extern void jc_writer_file_init_cs0(int64_t, int64_t, int64_t);
extern void jc_writer_file_init_obj(int64_t, int64_t, int32_t);
extern void jc_writer_file_init_obj_cs(int64_t, int64_t, int64_t, int32_t);
extern void jc_writer_file_init_obj_cs0(int64_t, int64_t, int64_t);
extern void jc_writer_flush(int64_t);
extern void jc_writer_init(int64_t);
extern void jc_writer_newLine(int64_t);
extern void jc_writer_stream_init(int64_t, int64_t);
extern void jc_writer_stream_init_charset(int64_t, int64_t, int64_t);
extern void jc_writer_stream_init_flush(int64_t, int64_t, int32_t);
extern void jc_writer_stream_init_flush_cs(int64_t, int64_t, int32_t, int64_t);
extern int64_t jc_writer_to_string(int64_t);
extern void jc_writer_wrap(int64_t, int64_t);
extern void jc_writer_wrap_flush(int64_t, int64_t, int32_t);
extern void jc_writer_wrap_size(int64_t, int64_t, int32_t);
extern void jc_writer_write_char(int64_t, int32_t);
extern void jc_writer_write_chars(int64_t, int64_t, int32_t, int32_t);
extern void jc_writer_write_str(int64_t, int64_t);
extern void jc_writer_write_str_range(int64_t, int64_t, int32_t, int32_t);

static int64_t w0(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_buffered_in_init)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w1(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t))jc_buffered_in_init)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2]));
  return 0;
}
static int64_t w2(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_is_available)((int64_t)(c->args[0])));
}
static int64_t w3(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_is_close)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w4(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_is_mark)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return 0;
}
static int64_t w5(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_is_markSupported)((int64_t)(c->args[0])));
}
static int64_t w6(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_is_read1)((int64_t)(c->args[0])));
}
static int64_t w7(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_is_read_arr_all)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w8(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t, int32_t, int32_t))jc_is_read_arr)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2]), (int32_t)(c->args[3])));
}
static int64_t w9(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_is_reset)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w10(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_is_skip)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w11(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_buffered_out_init)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w12(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t))jc_buffered_out_init)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2]));
  return 0;
}
static int64_t w13(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_os_close)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w14(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_os_flush)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w15(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_os_write1)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return 0;
}
static int64_t w16(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t, int32_t))jc_os_write_arr)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(0), (int32_t)(-1));
  return 0;
}
static int64_t w17(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t, int32_t))jc_os_write_arr)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2]), (int32_t)(c->args[3]));
  return 0;
}
static int64_t w18(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_reader_wrap)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w19(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t))jc_reader_wrap_size)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2]));
  return 0;
}
static int64_t w20(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_reader_close)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w21(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_reader_lines)((int64_t)(c->args[0])));
}
static int64_t w22(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_reader_readLine)((int64_t)(c->args[0])));
}
static int64_t w23(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_writer_wrap)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w24(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t))jc_writer_wrap_size)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2]));
  return 0;
}
static int64_t w25(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_writer_close)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w26(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_writer_flush)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w27(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_writer_newLine)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w28(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_writer_write_char)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return 0;
}
static int64_t w29(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_writer_write_str)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w30(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t, int32_t))jc_writer_write_str_range)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2]), (int32_t)(c->args[3]));
  return 0;
}
static int64_t w31(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t, int32_t))jc_writer_write_chars)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2]), (int32_t)(c->args[3]));
  return 0;
}
static int64_t w32(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t, int32_t))jc_bais_init)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(0), (int32_t)(-1));
  return 0;
}
static int64_t w33(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t, int32_t))jc_bais_init)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2]), (int32_t)(c->args[3]));
  return 0;
}
static int64_t w34(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_is_available)((int64_t)(c->args[0])));
}
static int64_t w35(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_is_close)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w36(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_is_read1)((int64_t)(c->args[0])));
}
static int64_t w37(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_is_read_arr_all)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w38(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t, int32_t, int32_t))jc_is_read_arr)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2]), (int32_t)(c->args[3])));
}
static int64_t w39(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_is_skip)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w40(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_baos_init)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w41(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_baos_init)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return 0;
}
static int64_t w42(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_noop)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w43(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_noop)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w44(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_baos_reset)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w45(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_baos_size)((int64_t)(c->args[0])));
}
static int64_t w46(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_baos_toByteArray)((int64_t)(c->args[0])));
}
static int64_t w47(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_baos_to_string)((int64_t)(c->args[0])));
}
static int64_t w48(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_baos_to_string)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w49(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_baos_write1)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return 0;
}
static int64_t w50(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t, int32_t))jc_baos_write)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(0), (int32_t)(-1));
  return 0;
}
static int64_t w51(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t, int32_t))jc_baos_write)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2]), (int32_t)(c->args[3]));
  return 0;
}
static int64_t w52(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_baos_writeTo)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w53(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t, int32_t))jc_chararray_reader_init)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(0), (int32_t)(-1));
  return 0;
}
static int64_t w54(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t, int32_t))jc_chararray_reader_init)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2]), (int32_t)(c->args[3]));
  return 0;
}
static int64_t w55(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_throwable_init)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w56(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_console_charset)((int64_t)(c->args[0])));
}
static int64_t w57(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_console_flush)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w58(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int64_t))jc_console_format)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2])));
}
static int64_t w59(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int64_t))jc_console_printf)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2])));
}
static int64_t w60(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_console_readLine)((int64_t)(c->args[0])));
}
static int64_t w61(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int64_t))jc_console_readLine_prompt)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2])));
}
static int64_t w62(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_console_readPassword)((int64_t)(c->args[0])));
}
static int64_t w63(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int64_t))jc_console_readPassword_prompt)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2])));
}
static int64_t w64(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_console_reader)((int64_t)(c->args[0])));
}
static int64_t w65(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_console_writer)((int64_t)(c->args[0])));
}
static int64_t w66(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_dis_init)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w67(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_dis_available)((int64_t)(c->args[0])));
}
static int64_t w68(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_dis_close)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w69(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_dis_read1)((int64_t)(c->args[0])));
}
static int64_t w70(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t, int32_t, int32_t))jc_dis_read)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2]), (int32_t)(c->args[3])));
}
static int64_t w71(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t, int32_t, int32_t))jc_dis_read)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2]), (int32_t)(c->args[3])));
}
static int64_t w72(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_dis_readBoolean)((int64_t)(c->args[0])));
}
static int64_t w73(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_dis_readByte)((int64_t)(c->args[0])));
}
static int64_t w74(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_dis_readChar)((int64_t)(c->args[0])));
}
static int64_t w75(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_dis_readDouble)((int64_t)(c->args[0])));
}
static int64_t w76(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_dis_readFloat)((int64_t)(c->args[0])));
}
static int64_t w77(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_dis_readFully)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w78(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t, int32_t))jc_dis_readFully_range)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2]), (int32_t)(c->args[3]));
  return 0;
}
static int64_t w79(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_dis_readInt)((int64_t)(c->args[0])));
}
static int64_t w80(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_dis_readLine)((int64_t)(c->args[0])));
}
static int64_t w81(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_dis_readLong)((int64_t)(c->args[0])));
}
static int64_t w82(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_dis_readShort)((int64_t)(c->args[0])));
}
static int64_t w83(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_dis_readUTF)((int64_t)(c->args[0])));
}
static int64_t w84(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_dis_readUnsignedByte)((int64_t)(c->args[0])));
}
static int64_t w85(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_dis_readUnsignedShort)((int64_t)(c->args[0])));
}
static int64_t w86(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_dis_skipBytes)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w87(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_dos_init)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w88(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_dos_close)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w89(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_dos_flush)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w90(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_dos_size)((int64_t)(c->args[0])));
}
static int64_t w91(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_dos_write1)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return 0;
}
static int64_t w92(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t, int32_t))jc_dos_write)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(0), (int32_t)(-1));
  return 0;
}
static int64_t w93(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t, int32_t))jc_dos_write)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2]), (int32_t)(c->args[3]));
  return 0;
}
static int64_t w94(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_dos_writeBoolean)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return 0;
}
static int64_t w95(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_dos_writeByte)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return 0;
}
static int64_t w96(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_dos_writeBytes)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w97(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_dos_writeChar)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return 0;
}
static int64_t w98(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_dos_writeChars)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w99(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_dos_writeDouble)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w100(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_dos_writeFloat)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w101(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_dos_writeInt)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return 0;
}
static int64_t w102(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_dos_writeLong)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w103(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_dos_writeShort)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return 0;
}
static int64_t w104(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_dos_writeUTF)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w105(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int64_t))jc_file_init_parent)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2]));
  return 0;
}
static int64_t w106(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_file_init_str)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w107(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int64_t))jc_file_init_parent_str)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2]));
  return 0;
}
static int64_t w108(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_file_canExecute)((int64_t)(c->args[0])));
}
static int64_t w109(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_file_canRead)((int64_t)(c->args[0])));
}
static int64_t w110(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_file_canWrite)((int64_t)(c->args[0])));
}
static int64_t w111(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_file_createNewFile)((int64_t)(c->args[0])));
}
static int64_t w112(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_file_delete)((int64_t)(c->args[0])));
}
static int64_t w113(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_file_deleteOnExit)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w114(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_obj_equals)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w115(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_file_exists)((int64_t)(c->args[0])));
}
static int64_t w116(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_file_getAbsoluteFile)((int64_t)(c->args[0])));
}
static int64_t w117(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_file_getAbsolutePath)((int64_t)(c->args[0])));
}
static int64_t w118(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_file_getCanonicalFile)((int64_t)(c->args[0])));
}
static int64_t w119(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_file_getCanonicalPath)((int64_t)(c->args[0])));
}
static int64_t w120(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_file_getName)((int64_t)(c->args[0])));
}
static int64_t w121(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_file_getParent)((int64_t)(c->args[0])));
}
static int64_t w122(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_file_getParentFile)((int64_t)(c->args[0])));
}
static int64_t w123(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_file_getPath)((int64_t)(c->args[0])));
}
static int64_t w124(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_obj_hashCode)((int64_t)(c->args[0])));
}
static int64_t w125(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_file_isAbsolute)((int64_t)(c->args[0])));
}
static int64_t w126(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_file_isDirectory)((int64_t)(c->args[0])));
}
static int64_t w127(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_file_isFile)((int64_t)(c->args[0])));
}
static int64_t w128(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_file_isHidden)((int64_t)(c->args[0])));
}
static int64_t w129(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_file_lastModified)((int64_t)(c->args[0])));
}
static int64_t w130(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_file_length)((int64_t)(c->args[0])));
}
static int64_t w131(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_file_list)((int64_t)(c->args[0])));
}
static int64_t w132(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_file_listFiles)((int64_t)(c->args[0])));
}
static int64_t w133(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_file_mkdir)((int64_t)(c->args[0])));
}
static int64_t w134(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_file_mkdirs)((int64_t)(c->args[0])));
}
static int64_t w135(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_file_setLastModified)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w136(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_file_toPath)((int64_t)(c->args[0])));
}
static int64_t w137(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_file_toString)((int64_t)(c->args[0])));
}
static int64_t w138(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_file_toURI)((int64_t)(c->args[0])));
}
static int64_t w139(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_file_toURL)((int64_t)(c->args[0])));
}
static int64_t w140(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_fd_init)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w141(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_fd_sync)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w142(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_fd_valid)((int64_t)(c->args[0])));
}
static int64_t w143(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_is_init_file_obj)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w144(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_is_init_fd)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w145(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_is_init_file)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w146(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_is_available)((int64_t)(c->args[0])));
}
static int64_t w147(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_is_close)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w148(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_is_getFD)((int64_t)(c->args[0])));
}
static int64_t w149(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_is_read1)((int64_t)(c->args[0])));
}
static int64_t w150(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_is_read_arr_all)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w151(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t, int32_t, int32_t))jc_is_read_arr)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2]), (int32_t)(c->args[3])));
}
static int64_t w152(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_is_skip)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w153(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t))jc_os_init_file_obj)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(0));
  return 0;
}
static int64_t w154(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t))jc_os_init_file_obj)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2]));
  return 0;
}
static int64_t w155(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_os_init_fd)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w156(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t))jc_os_init_file)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(0));
  return 0;
}
static int64_t w157(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t))jc_os_init_file)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2]));
  return 0;
}
static int64_t w158(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_os_close)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w159(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_os_flush)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w160(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_os_getFD)((int64_t)(c->args[0])));
}
static int64_t w161(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_os_write1)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return 0;
}
static int64_t w162(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t, int32_t))jc_os_write_arr)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(0), (int32_t)(-1));
  return 0;
}
static int64_t w163(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t, int32_t))jc_os_write_arr)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2]), (int32_t)(c->args[3]));
  return 0;
}
static int64_t w164(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_reader_open_file_obj)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w165(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int64_t))jc_reader_open_file_obj_cs)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2]));
  return 0;
}
static int64_t w166(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_reader_open_fd)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w167(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_reader_open_file)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w168(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int64_t))jc_reader_open_file_cs)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2]));
  return 0;
}
static int64_t w169(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_reader_close)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w170(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t))jc_writer_file_init_obj)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(0));
  return 0;
}
static int64_t w171(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int64_t))jc_writer_file_init_obj_cs0)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2]));
  return 0;
}
static int64_t w172(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int64_t, int32_t))jc_writer_file_init_obj_cs)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2]), (int32_t)(c->args[3]));
  return 0;
}
static int64_t w173(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t))jc_writer_file_init_obj)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2]));
  return 0;
}
static int64_t w174(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t))jc_writer_fd_init)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(0));
  return 0;
}
static int64_t w175(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t))jc_writer_file_init)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(0));
  return 0;
}
static int64_t w176(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int64_t))jc_writer_file_init_cs0)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2]));
  return 0;
}
static int64_t w177(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int64_t, int32_t))jc_writer_file_init_cs)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2]), (int32_t)(c->args[3]));
  return 0;
}
static int64_t w178(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t))jc_writer_file_init)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2]));
  return 0;
}
static int64_t w179(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_filter_in_init)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w180(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_is_available)((int64_t)(c->args[0])));
}
static int64_t w181(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_is_close)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w182(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_is_read1)((int64_t)(c->args[0])));
}
static int64_t w183(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_is_read_arr_all)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w184(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t, int32_t, int32_t))jc_is_read_arr)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2]), (int32_t)(c->args[3])));
}
static int64_t w185(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_is_skip)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w186(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_filter_out_init)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w187(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_os_close)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w188(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_os_flush)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w189(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_os_write1)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return 0;
}
static int64_t w190(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t, int32_t))jc_os_write_arr)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(0), (int32_t)(-1));
  return 0;
}
static int64_t w191(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t, int32_t))jc_os_write_arr)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2]), (int32_t)(c->args[3]));
  return 0;
}
static int64_t w192(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_filter_reader_init)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w193(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_writer_wrap)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w194(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_is_available)((int64_t)(c->args[0])));
}
static int64_t w195(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_is_close)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w196(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_is_mark)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return 0;
}
static int64_t w197(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_is_markSupported)((int64_t)(c->args[0])));
}
static int64_t w198(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_is_read1)((int64_t)(c->args[0])));
}
static int64_t w199(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_is_read_arr_all)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w200(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t, int32_t, int32_t))jc_is_read_arr)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2]), (int32_t)(c->args[3])));
}
static int64_t w201(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_is_read_all_bytes)((int64_t)(c->args[0])));
}
static int64_t w202(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int32_t))jc_is_read_nbytes)((int64_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w203(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t, int32_t, int32_t))jc_is_read_nbytes_arr)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2]), (int32_t)(c->args[3])));
}
static int64_t w204(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_is_reset)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w205(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_is_skip)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w206(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_is_skipNBytes)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w207(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_is_transferTo)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w208(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_reader_wrap_stream)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w209(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int64_t))jc_reader_wrap_stream_charset)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2]));
  return 0;
}
static int64_t w210(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int64_t))jc_reader_wrap_stream_charset)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2]));
  return 0;
}
static int64_t w211(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_reader_encoding)((int64_t)(c->args[0])));
}
static int64_t w212(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_throwable_init)((int64_t)(c->args[0]), (int64_t)(0));
  return 0;
}
static int64_t w213(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_throwable_init)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w214(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_reader_wrap)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w215(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t))jc_reader_wrap_size)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2]));
  return 0;
}
static int64_t w216(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_line_reader_getLineNumber)((int64_t)(c->args[0])));
}
static int64_t w217(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_line_reader_setLineNumber)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return 0;
}
static int64_t w218(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_ser_read_available)((int64_t)(c->args[0])));
}
static int64_t w219(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_ser_read_close)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w220(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_ser_write_flush)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w221(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_ser_read_boolean)((int64_t)(c->args[0])));
}
static int64_t w222(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_ser_read_byte)((int64_t)(c->args[0])));
}
static int64_t w223(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_ser_read_char)((int64_t)(c->args[0])));
}
static int64_t w224(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_ser_read_double)((int64_t)(c->args[0])));
}
static int64_t w225(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_ser_read_float)((int64_t)(c->args[0])));
}
static int64_t w226(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_ser_read_fully)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w227(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t, int32_t))jc_ser_read_fully_range)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2]), (int32_t)(c->args[3]));
  return 0;
}
static int64_t w228(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_ser_read_int)((int64_t)(c->args[0])));
}
static int64_t w229(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_ser_read_long)((int64_t)(c->args[0])));
}
static int64_t w230(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_ser_read_object)((int64_t)(c->args[0])));
}
static int64_t w231(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_ser_read_short)((int64_t)(c->args[0])));
}
static int64_t w232(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_ser_read_utf)((int64_t)(c->args[0])));
}
static int64_t w233(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_ser_read_unshared)((int64_t)(c->args[0])));
}
static int64_t w234(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_ser_read_unsigned_byte)((int64_t)(c->args[0])));
}
static int64_t w235(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_ser_read_unsigned_short)((int64_t)(c->args[0])));
}
static int64_t w236(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int32_t))jc_ser_read_skip)((int64_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w237(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_ser_write_boolean)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return 0;
}
static int64_t w238(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_ser_write_byte)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return 0;
}
static int64_t w239(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_ser_write_bytes)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w240(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_ser_write_char)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return 0;
}
static int64_t w241(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_ser_write_chars)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w242(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_ser_write_double)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w243(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_ser_write_float)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w244(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_ser_write_int)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return 0;
}
static int64_t w245(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_ser_write_long)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w246(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_ser_write_object)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w247(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_ser_write_short)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return 0;
}
static int64_t w248(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_ser_write_utf)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w249(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_ser_write_unshared)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w250(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_ser_read_init_null)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w251(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_ser_read_init)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w252(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_ser_read_available)((int64_t)(c->args[0])));
}
static int64_t w253(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_ser_read_close)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w254(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_ser_read_default)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w255(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int32_t))jc_ser_read_replace_enable)((int64_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w256(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_ser_read_boolean)((int64_t)(c->args[0])));
}
static int64_t w257(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_ser_read_byte)((int64_t)(c->args[0])));
}
static int64_t w258(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_ser_read_char)((int64_t)(c->args[0])));
}
static int64_t w259(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_ser_read_double)((int64_t)(c->args[0])));
}
static int64_t w260(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_ser_read_float)((int64_t)(c->args[0])));
}
static int64_t w261(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_ser_read_fully)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w262(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t, int32_t))jc_ser_read_fully_range)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2]), (int32_t)(c->args[3]));
  return 0;
}
static int64_t w263(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_ser_read_int)((int64_t)(c->args[0])));
}
static int64_t w264(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_ser_read_long)((int64_t)(c->args[0])));
}
static int64_t w265(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_ser_read_object)((int64_t)(c->args[0])));
}
static int64_t w266(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_ser_read_short)((int64_t)(c->args[0])));
}
static int64_t w267(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_ser_read_utf)((int64_t)(c->args[0])));
}
static int64_t w268(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_ser_read_unshared)((int64_t)(c->args[0])));
}
static int64_t w269(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_ser_read_unsigned_byte)((int64_t)(c->args[0])));
}
static int64_t w270(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_ser_read_unsigned_short)((int64_t)(c->args[0])));
}
static int64_t w271(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int32_t))jc_ser_read_skip)((int64_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w272(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_ser_read_available)((int64_t)(c->args[0])));
}
static int64_t w273(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_ser_read_close)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w274(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_ser_write_flush)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w275(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_ser_read_boolean)((int64_t)(c->args[0])));
}
static int64_t w276(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_ser_read_byte)((int64_t)(c->args[0])));
}
static int64_t w277(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_ser_read_char)((int64_t)(c->args[0])));
}
static int64_t w278(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_ser_read_double)((int64_t)(c->args[0])));
}
static int64_t w279(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_ser_read_float)((int64_t)(c->args[0])));
}
static int64_t w280(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_ser_read_fully)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w281(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t, int32_t))jc_ser_read_fully_range)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2]), (int32_t)(c->args[3]));
  return 0;
}
static int64_t w282(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_ser_read_int)((int64_t)(c->args[0])));
}
static int64_t w283(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_ser_read_long)((int64_t)(c->args[0])));
}
static int64_t w284(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_ser_read_object)((int64_t)(c->args[0])));
}
static int64_t w285(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_ser_read_short)((int64_t)(c->args[0])));
}
static int64_t w286(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_ser_read_utf)((int64_t)(c->args[0])));
}
static int64_t w287(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_ser_read_unshared)((int64_t)(c->args[0])));
}
static int64_t w288(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_ser_read_unsigned_byte)((int64_t)(c->args[0])));
}
static int64_t w289(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_ser_read_unsigned_short)((int64_t)(c->args[0])));
}
static int64_t w290(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int32_t))jc_ser_read_skip)((int64_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w291(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_ser_write_boolean)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return 0;
}
static int64_t w292(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_ser_write_byte)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return 0;
}
static int64_t w293(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_ser_write_bytes)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w294(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_ser_write_char)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return 0;
}
static int64_t w295(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_ser_write_chars)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w296(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_ser_write_double)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w297(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_ser_write_float)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w298(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_ser_write_int)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return 0;
}
static int64_t w299(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_ser_write_long)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w300(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_ser_write_object)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w301(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_ser_write_short)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return 0;
}
static int64_t w302(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_ser_write_utf)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w303(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_ser_write_unshared)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w304(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_ser_write_init_null)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w305(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_ser_write_init)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w306(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_ser_write_close)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w307(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_ser_write_default)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w308(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int32_t))jc_ser_write_replace_enable)((int64_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w309(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_ser_write_flush)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w310(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_ser_write_reset)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w311(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_ser_write_protocol)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return 0;
}
static int64_t w312(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_ser_write_boolean)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return 0;
}
static int64_t w313(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_ser_write_byte)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return 0;
}
static int64_t w314(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_ser_write_bytes)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w315(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_ser_write_char)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return 0;
}
static int64_t w316(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_ser_write_chars)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w317(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_ser_write_double)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w318(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_ser_write_float)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w319(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_ser_write_int)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return 0;
}
static int64_t w320(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_ser_write_long)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w321(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_ser_write_object)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w322(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_ser_write_short)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return 0;
}
static int64_t w323(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_ser_write_utf)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w324(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_ser_write_unshared)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w325(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_ser_class_forClass)((int64_t)(c->args[0])));
}
static int64_t w326(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_ser_class_getField)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w327(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_ser_class_getFields)((int64_t)(c->args[0])));
}
static int64_t w328(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_ser_class_getName)((int64_t)(c->args[0])));
}
static int64_t w329(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_ser_class_getSerialVersionUID)((int64_t)(c->args[0])));
}
static int64_t w330(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int32_t))jc_ser_class_lookup)((int64_t)(c->args[0]), (int32_t)(0)));
}
static int64_t w331(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int32_t))jc_ser_class_lookup)((int64_t)(c->args[0]), (int32_t)(1)));
}
static int64_t w332(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_ser_class_toString)((int64_t)(c->args[0])));
}
static int64_t w333(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int64_t))jc_ser_field_init)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2]));
  return 0;
}
static int64_t w334(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int64_t, int32_t))jc_ser_field_init_unshared)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2]), (int32_t)(c->args[3]));
  return 0;
}
static int64_t w335(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_ser_field_getName)((int64_t)(c->args[0])));
}
static int64_t w336(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_ser_field_getOffset)((int64_t)(c->args[0])));
}
static int64_t w337(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_ser_field_getType)((int64_t)(c->args[0])));
}
static int64_t w338(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_ser_field_getTypeCode)((int64_t)(c->args[0])));
}
static int64_t w339(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_ser_field_getTypeString)((int64_t)(c->args[0])));
}
static int64_t w340(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_ser_field_isPrimitive)((int64_t)(c->args[0])));
}
static int64_t w341(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_ser_field_isUnshared)((int64_t)(c->args[0])));
}
static int64_t w342(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_ser_field_toString)((int64_t)(c->args[0])));
}
static int64_t w343(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_os_close)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w344(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_os_flush)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w345(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_os_write1)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return 0;
}
static int64_t w346(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t, int32_t))jc_os_write_arr)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(0), (int32_t)(-1));
  return 0;
}
static int64_t w347(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t, int32_t))jc_os_write_arr)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2]), (int32_t)(c->args[3]));
  return 0;
}
static int64_t w348(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_writer_stream_init)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w349(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int64_t))jc_writer_stream_init_charset)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2]));
  return 0;
}
static int64_t w350(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int64_t))jc_writer_stream_init_charset)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2]));
  return 0;
}
static int64_t w351(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_writer_close)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w352(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_writer_flush)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w353(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_reader_encoding)((int64_t)(c->args[0])));
}
static int64_t w354(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_writer_write_char)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return 0;
}
static int64_t w355(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_writer_write_str)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w356(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t, int32_t))jc_writer_write_str_range)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2]), (int32_t)(c->args[3]));
  return 0;
}
static int64_t w357(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t, int32_t))jc_writer_write_chars)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2]), (int32_t)(c->args[3]));
  return 0;
}
static int64_t w358(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_piped_in_init)((int64_t)(c->args[0]), (int32_t)(1024));
  return 0;
}
static int64_t w359(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_piped_in_init)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return 0;
}
static int64_t w360(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t))jc_piped_in_init_out)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(1024));
  return 0;
}
static int64_t w361(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t))jc_piped_in_init_out)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2]));
  return 0;
}
static int64_t w362(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_piped_in_connect)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w363(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_piped_out_init)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w364(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_piped_out_init_in)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w365(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_piped_out_connect)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w366(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_piped_reader_init)((int64_t)(c->args[0]), (int32_t)(1024));
  return 0;
}
static int64_t w367(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_piped_reader_init)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return 0;
}
static int64_t w368(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t))jc_piped_reader_init_writer)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(1024));
  return 0;
}
static int64_t w369(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t))jc_piped_reader_init_writer)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2]));
  return 0;
}
static int64_t w370(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_piped_reader_connect)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w371(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_piped_reader_ready)((int64_t)(c->args[0])));
}
static int64_t w372(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_piped_writer_init)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w373(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_piped_writer_init_reader)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w374(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_piped_writer_connect)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w375(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_ps_init_file_obj)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w376(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int64_t))jc_ps_init_file_obj_cs)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2]));
  return 0;
}
static int64_t w377(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int64_t))jc_ps_init_file_obj_cs)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2]));
  return 0;
}
static int64_t w378(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_ps_init_stream)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w379(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t))jc_ps_init_stream_flush)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2]));
  return 0;
}
static int64_t w380(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t, int64_t))jc_ps_init_stream_flush_cs)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2]), (int64_t)(c->args[3]));
  return 0;
}
static int64_t w381(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t, int64_t))jc_ps_init_stream_flush_cs)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2]), (int64_t)(c->args[3]));
  return 0;
}
static int64_t w382(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_ps_init_file)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w383(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int64_t))jc_ps_init_file_cs)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2]));
  return 0;
}
static int64_t w384(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int64_t))jc_ps_init_file_cs)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2]));
  return 0;
}
static int64_t w385(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_ps_print_char)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return c->args[0];
}
static int64_t w386(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_ps_print_obj)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return c->args[0];
}
static int64_t w387(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t, int32_t))jc_ps_append_range)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2]), (int32_t)(c->args[3]));
  return c->args[0];
}
static int64_t w388(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_ps_charset)((int64_t)(c->args[0])));
}
static int64_t w389(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_ps_checkError_r)((int64_t)(c->args[0])));
}
static int64_t w390(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_ps_close)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w391(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_ps_flush)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w392(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int64_t))jc_ps_printf)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2]));
  return c->args[0];
}
static int64_t w393(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int64_t, int64_t))jc_ps_printf_locale)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2]), (int64_t)(c->args[3]));
  return c->args[0];
}
static int64_t w394(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_ps_print_char)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return 0;
}
static int64_t w395(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_ps_print_double)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w396(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_ps_print_float)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w397(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_ps_print_int)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return 0;
}
static int64_t w398(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_ps_print_long)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w399(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_ps_print_obj)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w400(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_ps_print_str)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w401(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_ps_print_bool)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return 0;
}
static int64_t w402(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_ps_print_chars)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w403(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int64_t))jc_ps_printf)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2]));
  return c->args[0];
}
static int64_t w404(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int64_t, int64_t))jc_ps_printf_locale)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2]), (int64_t)(c->args[3]));
  return c->args[0];
}
static int64_t w405(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_ps_println_nl)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w406(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_ps_println_char)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return 0;
}
static int64_t w407(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_ps_println_double)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w408(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_ps_println_float)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w409(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_ps_println_int)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return 0;
}
static int64_t w410(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_ps_println_long)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w411(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_ps_println_obj)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w412(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_ps_println_str)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w413(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_ps_println_bool)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return 0;
}
static int64_t w414(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_ps_println_chars)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w415(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_os_write1)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return 0;
}
static int64_t w416(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t, int32_t))jc_os_write_arr)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(0), (int32_t)(-1));
  return 0;
}
static int64_t w417(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t, int32_t))jc_os_write_arr)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2]), (int32_t)(c->args[3]));
  return 0;
}
static int64_t w418(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_ps_writeBytes)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w419(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t))jc_writer_file_init_obj)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(0));
  return 0;
}
static int64_t w420(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int64_t))jc_writer_file_init_obj_cs0)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2]));
  return 0;
}
static int64_t w421(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int64_t))jc_writer_file_init_obj_cs0)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2]));
  return 0;
}
static int64_t w422(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_writer_stream_init)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w423(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t))jc_writer_stream_init_flush)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2]));
  return 0;
}
static int64_t w424(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t, int64_t))jc_writer_stream_init_flush_cs)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2]), (int64_t)(c->args[3]));
  return 0;
}
static int64_t w425(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_writer_wrap)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w426(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t))jc_writer_wrap_flush)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2]));
  return 0;
}
static int64_t w427(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t))jc_writer_file_init)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(0));
  return 0;
}
static int64_t w428(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int64_t))jc_writer_file_init_cs0)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2]));
  return 0;
}
static int64_t w429(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int64_t))jc_writer_file_init_cs0)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2]));
  return 0;
}
static int64_t w430(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_pw_print_char)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return c->args[0];
}
static int64_t w431(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_pw_append_seq)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return c->args[0];
}
static int64_t w432(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t, int32_t))jc_pw_append_range)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2]), (int32_t)(c->args[3]));
  return c->args[0];
}
static int64_t w433(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_pw_checkError_r)((int64_t)(c->args[0])));
}
static int64_t w434(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_pw_close)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w435(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_pw_flush)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w436(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int64_t))jc_pw_printf)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2]));
  return c->args[0];
}
static int64_t w437(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int64_t, int64_t))jc_pw_printf_locale)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2]), (int64_t)(c->args[3]));
  return c->args[0];
}
static int64_t w438(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_pw_print_char)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return 0;
}
static int64_t w439(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_pw_print_double)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w440(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_pw_print_float)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w441(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_pw_print_int)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return 0;
}
static int64_t w442(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_pw_print_long)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w443(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_pw_print_object)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w444(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_pw_print_str)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w445(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_pw_print_bool)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return 0;
}
static int64_t w446(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_pw_print_chars)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w447(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int64_t))jc_pw_printf)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2]));
  return c->args[0];
}
static int64_t w448(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int64_t, int64_t))jc_pw_printf_locale)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2]), (int64_t)(c->args[3]));
  return c->args[0];
}
static int64_t w449(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_pw_println_nl)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w450(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_pw_println_char)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return 0;
}
static int64_t w451(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_pw_println_double)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w452(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_pw_println_float)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w453(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_pw_println_int)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return 0;
}
static int64_t w454(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_pw_println_long)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w455(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_pw_println_object)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w456(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_pw_println_str)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w457(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_pw_println_bool)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return 0;
}
static int64_t w458(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_pw_println_chars)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w459(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_writer_write_char)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return 0;
}
static int64_t w460(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_writer_write_str)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w461(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t, int32_t))jc_writer_write_str_range)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2]), (int32_t)(c->args[3]));
  return 0;
}
static int64_t w462(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t, int32_t))jc_writer_write_chars)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(0), (int32_t)(-1));
  return 0;
}
static int64_t w463(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t, int32_t))jc_writer_write_chars)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2]), (int32_t)(c->args[3]));
  return 0;
}
static int64_t w464(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t))jc_pushback_in_init)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(1));
  return 0;
}
static int64_t w465(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t))jc_pushback_in_init)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2]));
  return 0;
}
static int64_t w466(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_pushback_in_unread1)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return 0;
}
static int64_t w467(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t, int32_t))jc_pushback_in_unread_arr)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(0), (int32_t)(-1));
  return 0;
}
static int64_t w468(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t, int32_t))jc_pushback_in_unread_arr)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2]), (int32_t)(c->args[3]));
  return 0;
}
static int64_t w469(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t))jc_pushback_reader_init)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(1));
  return 0;
}
static int64_t w470(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t))jc_pushback_reader_init)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2]));
  return 0;
}
static int64_t w471(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_pushback_reader_unread1)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return 0;
}
static int64_t w472(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t, int32_t))jc_pushback_reader_unread_chars)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(0), (int32_t)(-1));
  return 0;
}
static int64_t w473(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t, int32_t))jc_pushback_reader_unread_chars)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2]), (int32_t)(c->args[3]));
  return 0;
}
static int64_t w474(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int64_t))jc_raf_init_file)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2]));
  return 0;
}
static int64_t w475(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int64_t))jc_raf_init)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2]));
  return 0;
}
static int64_t w476(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_raf_close)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w477(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_raf_getChannel)((int64_t)(c->args[0])));
}
static int64_t w478(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_raf_pos)((int64_t)(c->args[0])));
}
static int64_t w479(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_raf_length)((int64_t)(c->args[0])));
}
static int64_t w480(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_raf_read)((int64_t)(c->args[0])));
}
static int64_t w481(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t, int32_t, int32_t))jc_raf_read_arr)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(0), (int32_t)(-1)));
}
static int64_t w482(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t, int32_t, int32_t))jc_raf_read_arr)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2]), (int32_t)(c->args[3])));
}
static int64_t w483(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t, int32_t))jc_raf_read_fully)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(0), (int32_t)(-1));
  return 0;
}
static int64_t w484(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t, int32_t))jc_raf_read_fully)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2]), (int32_t)(c->args[3]));
  return 0;
}
static int64_t w485(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_raf_seek)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w486(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_raf_set_length)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w487(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_raf_write1)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return 0;
}
static int64_t w488(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t, int32_t))jc_raf_write_arr)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(0), (int32_t)(-1));
  return 0;
}
static int64_t w489(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t, int32_t))jc_raf_write_arr)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2]), (int32_t)(c->args[3]));
  return 0;
}
static int64_t w490(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_reader_close)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w491(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_reader_mark)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return 0;
}
static int64_t w492(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_reader_markSupported)((int64_t)(c->args[0])));
}
static int64_t w493(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(void))jc_reader_null)());
}
static int64_t w494(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_reader_read1)((int64_t)(c->args[0])));
}
static int64_t w495(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_reader_read_arr)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w496(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t, int32_t, int32_t))jc_reader_read_arr_range)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2]), (int32_t)(c->args[3])));
}
static int64_t w497(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_reader_ready)((int64_t)(c->args[0])));
}
static int64_t w498(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_reader_reset)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w499(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_reader_skip)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w500(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_reader_transferTo)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w501(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int64_t))jc_sequence_in_init2)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2]));
  return 0;
}
static int64_t w502(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_sequence_in_init_enum)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w503(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_st_init_stream)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w504(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_st_init_reader)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w505(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_st_commentChar)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return 0;
}
static int64_t w506(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_st_eolIsSignificant)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return 0;
}
static int64_t w507(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_st_lineno)((int64_t)(c->args[0])));
}
static int64_t w508(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_st_lowerCaseMode)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return 0;
}
static int64_t w509(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_st_nextToken)((int64_t)(c->args[0])));
}
static int64_t w510(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_st_ordinaryChar)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return 0;
}
static int64_t w511(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t, int32_t))jc_st_ordinaryChars)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(c->args[2]));
  return 0;
}
static int64_t w512(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_st_parseNumbers)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w513(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_st_pushBack)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w514(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_st_quoteChar)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return 0;
}
static int64_t w515(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_st_resetSyntax)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w516(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_st_slashSlashComments)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return 0;
}
static int64_t w517(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_st_slashStarComments)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return 0;
}
static int64_t w518(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_st_toString)((int64_t)(c->args[0])));
}
static int64_t w519(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t, int32_t))jc_st_whitespaceChars)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(c->args[2]));
  return 0;
}
static int64_t w520(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t, int32_t))jc_st_wordChars)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(c->args[2]));
  return 0;
}
static int64_t w521(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_reader_init)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w522(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_writer_init)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w523(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_writer_init)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w524(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_writer_append_char)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return c->args[0];
}
static int64_t w525(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_writer_append_seq)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return c->args[0];
}
static int64_t w526(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t, int32_t))jc_writer_append_seq_range)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2]), (int32_t)(c->args[3]));
  return c->args[0];
}
static int64_t w527(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_stringwriter_getBuffer)((int64_t)(c->args[0])));
}
static int64_t w528(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_throwable_init_cause_only)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w529(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int64_t))jc_throwable_init_cause)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2]));
  return 0;
}
static int64_t w530(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_throwable_getCause)((int64_t)(c->args[0])));
}
static int64_t w531(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_writer_append_char)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return c->args[0];
}
static int64_t w532(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_writer_append_seq)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return c->args[0];
}
static int64_t w533(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t, int32_t))jc_writer_append_seq_range)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2]), (int32_t)(c->args[3]));
  return c->args[0];
}
static int64_t w534(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_writer_close)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w535(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_writer_flush)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w536(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_writer_to_string)((int64_t)(c->args[0])));
}
static int64_t w537(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_writer_write_char)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return 0;
}
static int64_t w538(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_writer_write_char)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return 0;
}
static int64_t w539(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_writer_write_str)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w540(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t, int32_t))jc_writer_write_str_range)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2]), (int32_t)(c->args[3]));
  return 0;
}
static int64_t w541(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t, int32_t))jc_writer_write_chars)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(0), (int32_t)(-1));
  return 0;
}
static int64_t w542(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t, int32_t))jc_writer_write_chars)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2]), (int32_t)(c->args[3]));
  return 0;
}
static int64_t w543(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_throwable_init)((int64_t)(c->args[0]), (int64_t)(0));
  return 0;
}
static int64_t w544(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_throwable_init)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w545(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_throwable_init_obj)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w546(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_box_init)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w547(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_unbox)((int64_t)(c->args[0])));
}
static int64_t w548(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_box_equals)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w549(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_box_hashCode)((int64_t)(c->args[0])));
}
static int64_t w550(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_boolean_parse)((int64_t)(c->args[0])));
}
static int64_t w551(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_box_to_string)((int64_t)(c->args[0])));
}
static int64_t w552(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int32_t))jc_bool_to_string)((int32_t)(c->args[0])));
}
static int64_t w553(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_boolean_valueOf)((int64_t)(c->args[0])));
}
static int64_t w554(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(void *, int64_t))jc_box)((void *)(intptr_t)(jc_class_for_name("java/lang/Boolean")), (int64_t)(c->args[0])));
}
static int64_t w555(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_throwable_init)((int64_t)(c->args[0]), (int64_t)(0));
  return 0;
}
static int64_t w556(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_throwable_init)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w557(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_box_init)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w558(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_unbox)((int64_t)(c->args[0])));
}
static int64_t w559(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_box_equals)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w560(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_box_hashCode)((int64_t)(c->args[0])));
}
static int64_t w561(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_byte_parseByte)((int64_t)(c->args[0])));
}
static int64_t w562(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int32_t))jc_byte_parseByte_radix)((int64_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w563(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_box_to_string)((int64_t)(c->args[0])));
}
static int64_t w564(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int32_t))jc_int_to_string)((int32_t)(c->args[0])));
}
static int64_t w565(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(void *, int64_t))jc_box)((void *)(intptr_t)(jc_class_for_name("java/lang/Byte")), (int64_t)(c->args[0])));
}
static int64_t w566(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int32_t))jc_str_charAt)((int64_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w567(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_str_length)((int64_t)(c->args[0])));
}
static int64_t w568(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_box_init)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w569(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_char_charCount)((int32_t)(c->args[0])));
}
static int64_t w570(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_unbox)((int64_t)(c->args[0])));
}
static int64_t w571(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int32_t))jc_char_codePointAt_seq)((int64_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w572(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int32_t))jc_char_codePointAt_arr)((int64_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w573(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int32_t, int32_t))jc_char_codePointAt_arr_range)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(c->args[2])));
}
static int64_t w574(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int32_t))jc_char_codePointBefore_seq)((int64_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w575(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int32_t))jc_char_codePointBefore_arr)((int64_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w576(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int32_t, int32_t))jc_char_codePointBefore_arr_range)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(c->args[2])));
}
static int64_t w577(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int32_t, int32_t))jc_char_codePointCount_seq)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(c->args[2])));
}
static int64_t w578(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int32_t, int32_t))jc_char_codePointCount_arr)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(c->args[2])));
}
static int64_t w579(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t, int32_t))jc_char_compare)((int32_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w580(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t, int32_t))jc_char_digit)((int32_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w581(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t, int32_t))jc_char_digit)((int32_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w582(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_box_equals)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w583(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t, int32_t))jc_char_forDigit)((int32_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w584(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_char_getDirectionality)((int32_t)(c->args[0])));
}
static int64_t w585(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_char_getDirectionality)((int32_t)(c->args[0])));
}
static int64_t w586(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_char_getNumericValue)((int32_t)(c->args[0])));
}
static int64_t w587(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_char_getNumericValue)((int32_t)(c->args[0])));
}
static int64_t w588(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_char_getType)((int32_t)(c->args[0])));
}
static int64_t w589(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_char_getType)((int32_t)(c->args[0])));
}
static int64_t w590(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_box_hashCode)((int64_t)(c->args[0])));
}
static int64_t w591(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_char_hashCode)((int32_t)(c->args[0])));
}
static int64_t w592(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_char_highSurrogate)((int32_t)(c->args[0])));
}
static int64_t w593(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_char_isAlphabetic)((int32_t)(c->args[0])));
}
static int64_t w594(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_char_isAlphabetic)((int32_t)(c->args[0])));
}
static int64_t w595(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_char_isBMPCodePoint)((int32_t)(c->args[0])));
}
static int64_t w596(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_char_isDefined)((int32_t)(c->args[0])));
}
static int64_t w597(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_char_isDefined)((int32_t)(c->args[0])));
}
static int64_t w598(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_char_isDigit)((int32_t)(c->args[0])));
}
static int64_t w599(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_char_isDigit)((int32_t)(c->args[0])));
}
static int64_t w600(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_char_isEmoji)((int32_t)(c->args[0])));
}
static int64_t w601(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_char_isEmoji)((int32_t)(c->args[0])));
}
static int64_t w602(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_char_isEmojiComponent)((int32_t)(c->args[0])));
}
static int64_t w603(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_char_isEmojiComponent)((int32_t)(c->args[0])));
}
static int64_t w604(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_char_isEmojiModifier)((int32_t)(c->args[0])));
}
static int64_t w605(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_char_isEmojiModifier)((int32_t)(c->args[0])));
}
static int64_t w606(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_char_isEmojiModifierBase)((int32_t)(c->args[0])));
}
static int64_t w607(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_char_isEmojiModifierBase)((int32_t)(c->args[0])));
}
static int64_t w608(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_char_isEmojiPresentation)((int32_t)(c->args[0])));
}
static int64_t w609(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_char_isEmojiPresentation)((int32_t)(c->args[0])));
}
static int64_t w610(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_char_isExtendedPictographic)((int32_t)(c->args[0])));
}
static int64_t w611(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_char_isExtendedPictographic)((int32_t)(c->args[0])));
}
static int64_t w612(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_char_isHighSurrogate)((int32_t)(c->args[0])));
}
static int64_t w613(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_char_isISOControl)((int32_t)(c->args[0])));
}
static int64_t w614(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_char_isISOControl)((int32_t)(c->args[0])));
}
static int64_t w615(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_char_isIdentifierIgnorable)((int32_t)(c->args[0])));
}
static int64_t w616(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_char_isIdentifierIgnorable)((int32_t)(c->args[0])));
}
static int64_t w617(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_char_isIdeographic)((int32_t)(c->args[0])));
}
static int64_t w618(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_char_isIdeographic)((int32_t)(c->args[0])));
}
static int64_t w619(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_char_isJavaIdentifierPart)((int32_t)(c->args[0])));
}
static int64_t w620(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_char_isJavaIdentifierPart)((int32_t)(c->args[0])));
}
static int64_t w621(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_char_isJavaIdentifierStart)((int32_t)(c->args[0])));
}
static int64_t w622(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_char_isJavaIdentifierStart)((int32_t)(c->args[0])));
}
static int64_t w623(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_char_isJavaLetter)((int32_t)(c->args[0])));
}
static int64_t w624(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_char_isJavaLetter)((int32_t)(c->args[0])));
}
static int64_t w625(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_char_isJavaLetterOrDigit)((int32_t)(c->args[0])));
}
static int64_t w626(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_char_isJavaLetterOrDigit)((int32_t)(c->args[0])));
}
static int64_t w627(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_char_isLetter)((int32_t)(c->args[0])));
}
static int64_t w628(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_char_isLetter)((int32_t)(c->args[0])));
}
static int64_t w629(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_char_isLetterOrDigit)((int32_t)(c->args[0])));
}
static int64_t w630(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_char_isLetterOrDigit)((int32_t)(c->args[0])));
}
static int64_t w631(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_char_isLowSurrogate)((int32_t)(c->args[0])));
}
static int64_t w632(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_char_isLowerCase)((int32_t)(c->args[0])));
}
static int64_t w633(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_char_isLowerCase)((int32_t)(c->args[0])));
}
static int64_t w634(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_char_isMirrored)((int32_t)(c->args[0])));
}
static int64_t w635(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_char_isMirrored)((int32_t)(c->args[0])));
}
static int64_t w636(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_char_isSpace)((int32_t)(c->args[0])));
}
static int64_t w637(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_char_isSpace)((int32_t)(c->args[0])));
}
static int64_t w638(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_char_isSpaceChar)((int32_t)(c->args[0])));
}
static int64_t w639(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_char_isSpaceChar)((int32_t)(c->args[0])));
}
static int64_t w640(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_char_isSupplementaryCodePoint)((int32_t)(c->args[0])));
}
static int64_t w641(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_char_isSurrogate)((int32_t)(c->args[0])));
}
static int64_t w642(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t, int32_t))jc_char_isSurrogatePair)((int32_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w643(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_char_isTitleCase)((int32_t)(c->args[0])));
}
static int64_t w644(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_char_isTitleCase)((int32_t)(c->args[0])));
}
static int64_t w645(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_char_isUnicodeIdentifierPart)((int32_t)(c->args[0])));
}
static int64_t w646(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_char_isUnicodeIdentifierPart)((int32_t)(c->args[0])));
}
static int64_t w647(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_char_isUnicodeIdentifierStart)((int32_t)(c->args[0])));
}
static int64_t w648(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_char_isUnicodeIdentifierStart)((int32_t)(c->args[0])));
}
static int64_t w649(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_char_isUpperCase)((int32_t)(c->args[0])));
}
static int64_t w650(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_char_isUpperCase)((int32_t)(c->args[0])));
}
static int64_t w651(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_char_isValidCodePoint)((int32_t)(c->args[0])));
}
static int64_t w652(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_char_isWhitespace)((int32_t)(c->args[0])));
}
static int64_t w653(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_char_isWhitespace)((int32_t)(c->args[0])));
}
static int64_t w654(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_char_lowSurrogate)((int32_t)(c->args[0])));
}
static int64_t w655(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int32_t, int32_t))jc_char_offsetByCodePoints_seq)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(c->args[2])));
}
static int64_t w656(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int32_t, int32_t, int32_t, int32_t))jc_char_offsetByCodePoints_arr)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(c->args[2]), (int32_t)(c->args[3]), (int32_t)(c->args[4])));
}
static int64_t w657(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_char_reverseBytes)((int32_t)(c->args[0])));
}
static int64_t w658(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int32_t))jc_char_toChars)((int32_t)(c->args[0])));
}
static int64_t w659(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t, int64_t, int32_t))jc_char_toChars_into)((int32_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2])));
}
static int64_t w660(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t, int32_t))jc_char_toCodePoint)((int32_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w661(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_char_toLowerCase)((int32_t)(c->args[0])));
}
static int64_t w662(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_char_toLowerCase)((int32_t)(c->args[0])));
}
static int64_t w663(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_box_to_string)((int64_t)(c->args[0])));
}
static int64_t w664(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int32_t))jc_char_to_string)((int32_t)(c->args[0])));
}
static int64_t w665(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int32_t))jc_char_toString_cp)((int32_t)(c->args[0])));
}
static int64_t w666(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_char_toTitleCase)((int32_t)(c->args[0])));
}
static int64_t w667(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_char_toTitleCase)((int32_t)(c->args[0])));
}
static int64_t w668(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_char_toUpperCase)((int32_t)(c->args[0])));
}
static int64_t w669(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_char_toUpperCase)((int32_t)(c->args[0])));
}
static int64_t w670(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(void *, int64_t))jc_box)((void *)(intptr_t)(jc_class_for_name("java/lang/Character")), (int64_t)(c->args[0])));
}
static int64_t w671(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_class_asSubclass)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w672(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(void *, int64_t))jc_class_cast)((void *)(intptr_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w673(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(void))jc_false)());
}
static int64_t w674(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_reflect_forName)((int64_t)(c->args[0])));
}
static int64_t w675(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int32_t, int64_t))jc_reflect_forName_init)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int64_t)(c->args[2])));
}
static int64_t w676(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_class_getAnnotatedInterfaces)((int64_t)(c->args[0])));
}
static int64_t w677(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_class_getAnnotatedSuperclass)((int64_t)(c->args[0])));
}
static int64_t w678(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_class_getAnnotation)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w679(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_class_getAnnotations)((int64_t)(c->args[0])));
}
static int64_t w680(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_class_getAnnotationsByType)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w681(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_class_getCanonicalName)((int64_t)(c->args[0])));
}
static int64_t w682(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_class_get_classloader)((int64_t)(c->args[0])));
}
static int64_t w683(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_class_getClasses)((int64_t)(c->args[0])));
}
static int64_t w684(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_class_getComponentType)((int64_t)(c->args[0])));
}
static int64_t w685(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_reflect_getDeclaredConstructor)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w686(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_reflect_getConstructors)((int64_t)(c->args[0])));
}
static int64_t w687(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_class_getDeclaredAnnotations)((int64_t)(c->args[0])));
}
static int64_t w688(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_class_getDeclaredAnnotationsByType)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w689(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_class_getDeclaredClasses)((int64_t)(c->args[0])));
}
static int64_t w690(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_reflect_getDeclaredConstructor)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w691(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_reflect_getDeclaredConstructors)((int64_t)(c->args[0])));
}
static int64_t w692(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_reflect_getDeclaredField)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w693(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_reflect_getDeclaredFields)((int64_t)(c->args[0])));
}
static int64_t w694(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int64_t))jc_reflect_getDeclaredMethod)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2])));
}
static int64_t w695(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_reflect_getDeclaredMethods)((int64_t)(c->args[0])));
}
static int64_t w696(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_class_getDeclaringClass)((int64_t)(c->args[0])));
}
static int64_t w697(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_class_getEnclosingClass)((int64_t)(c->args[0])));
}
static int64_t w698(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_reflect_getEnclosingConstructor)((int64_t)(c->args[0])));
}
static int64_t w699(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_reflect_getEnclosingMethod)((int64_t)(c->args[0])));
}
static int64_t w700(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_class_getEnumConstants)((int64_t)(c->args[0])));
}
static int64_t w701(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_reflect_getField)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w702(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_reflect_getDeclaredFields)((int64_t)(c->args[0])));
}
static int64_t w703(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_class_getGenericInterfaces)((int64_t)(c->args[0])));
}
static int64_t w704(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_class_getGenericSuperclass)((int64_t)(c->args[0])));
}
static int64_t w705(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_class_getInterfaces)((int64_t)(c->args[0])));
}
static int64_t w706(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int64_t))jc_reflect_getMethod)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2])));
}
static int64_t w707(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_reflect_getDeclaredMethods)((int64_t)(c->args[0])));
}
static int64_t w708(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_class_getModifiers)((int64_t)(c->args[0])));
}
static int64_t w709(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_class_getModule)((int64_t)(c->args[0])));
}
static int64_t w710(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(void *))jc_class_getName)((void *)(intptr_t)(c->args[0])));
}
static int64_t w711(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_class_getNestHost)((int64_t)(c->args[0])));
}
static int64_t w712(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_class_getNestMembers)((int64_t)(c->args[0])));
}
static int64_t w713(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_class_getPackage)((int64_t)(c->args[0])));
}
static int64_t w714(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_class_getPackageName)((int64_t)(c->args[0])));
}
static int64_t w715(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_class_getPermittedSubclasses)((int64_t)(c->args[0])));
}
static int64_t w716(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_class_getProtectionDomain)((int64_t)(c->args[0])));
}
static int64_t w717(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_reflect_class_getRecordComponents)((int64_t)(c->args[0])));
}
static int64_t w718(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_class_getResource)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w719(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_class_resource_stream)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w720(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_class_signers)((int64_t)(c->args[0])));
}
static int64_t w721(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_class_getSimpleName)((int64_t)(c->args[0])));
}
static int64_t w722(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_class_getSuperclass)((int64_t)(c->args[0])));
}
static int64_t w723(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_type_getTypeName)((int64_t)(c->args[0])));
}
static int64_t w724(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_generic_getTypeParameters)((int64_t)(c->args[0])));
}
static int64_t w725(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_class_isAnnotation)((int64_t)(c->args[0])));
}
static int64_t w726(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_class_isAnnotationPresent)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w727(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_class_isAnonymousClass)((int64_t)(c->args[0])));
}
static int64_t w728(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(void *))jc_class_isArray)((void *)(intptr_t)(c->args[0])));
}
static int64_t w729(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(void *, void *))jc_class_isAssignableFrom)((void *)(intptr_t)(c->args[0]), (void *)(intptr_t)(c->args[1])));
}
static int64_t w730(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_class_isEnum)((int64_t)(c->args[0])));
}
static int64_t w731(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(void *, int64_t))jc_class_isInstance)((void *)(intptr_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w732(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_class_isInterface)((int64_t)(c->args[0])));
}
static int64_t w733(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_class_isLocalClass)((int64_t)(c->args[0])));
}
static int64_t w734(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_class_isMemberClass)((int64_t)(c->args[0])));
}
static int64_t w735(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_class_isNestmateOf)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w736(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_class_isPrimitive)((int64_t)(c->args[0])));
}
static int64_t w737(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_reflect_class_isRecord)((int64_t)(c->args[0])));
}
static int64_t w738(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_class_isSealed)((int64_t)(c->args[0])));
}
static int64_t w739(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_class_isSynthetic)((int64_t)(c->args[0])));
}
static int64_t w740(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, void *))jc_reflect_class_newInstance_caller)((int64_t)(c->args[0]), (void *)(intptr_t)(c->caller_cls)));
}
static int64_t w741(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_classloader_init)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w742(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_classloader_init_parent)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w743(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int64_t))jc_classloader_init_name)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2]));
  return 0;
}
static int64_t w744(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int64_t, int32_t, int32_t))jc_classloader_defineClass)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2]), (int32_t)(c->args[3]), (int32_t)(c->args[4])));
}
static int64_t w745(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int64_t, int32_t, int32_t, int64_t))jc_classloader_defineClass_pd)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2]), (int32_t)(c->args[3]), (int32_t)(c->args[4]), (int64_t)(c->args[5])));
}
static int64_t w746(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t))jc_classloader_definePackage)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2]), (int64_t)(c->args[3]), (int64_t)(c->args[4]), (int64_t)(c->args[5]), (int64_t)(c->args[6]), (int64_t)(c->args[7]), (int64_t)(c->args[8])));
}
static int64_t w747(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_classloader_findClass)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w748(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_classloader_v_findClass)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w749(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_classloader_findLoadedClass)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w750(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_classloader_findResource)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w751(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_classloader_v_findResource)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w752(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_classloader_findResources)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w753(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_classloader_v_findResources)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w754(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_classloader_getDefinedPackage)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w755(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_classloader_getDefinedPackages)((int64_t)(c->args[0])));
}
static int64_t w756(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_classloader_getDefinedPackage)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w757(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_classloader_getDefinedPackages)((int64_t)(c->args[0])));
}
static int64_t w758(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_classloader_getParent)((int64_t)(c->args[0])));
}
static int64_t w759(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(void))jc_classloader_getPlatform)());
}
static int64_t w2801(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_classloader_getName)((int64_t)(c->args[0])));
}
static int64_t w2802(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_classloader_v_getName)((int64_t)(c->args[0])));
}
static int64_t w760(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_classloader_getResource)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w761(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_classloader_v_getResource)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w762(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_classloader_getResourceAsStream)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w763(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_classloader_v_getResourceAsStream)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w764(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_classloader_getResources)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w765(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_classloader_v_getResources)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w766(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(void))jc_classloader_getSystem)());
}
static int64_t w767(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_classloader_getSystemResource)((int64_t)(c->args[0])));
}
static int64_t w768(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_classloader_getSystemResourceAsStream)((int64_t)(c->args[0])));
}
static int64_t w769(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_classloader_getSystemResources)((int64_t)(c->args[0])));
}
static int64_t w770(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_classloader_getUnnamedModule)((int64_t)(c->args[0])));
}
static int64_t w771(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_classloader_isParallelCapable)((int64_t)(c->args[0])));
}
static int64_t w772(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_classloader_loadClass)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w773(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_classloader_v_loadClass)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w774(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int32_t))jc_classloader_loadClass2)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2])));
}
static int64_t w775(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int32_t))jc_classloader_v_loadClass2)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2])));
}
static int64_t w776(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(void *))jc_classloader_registerAsParallelCapable)((void *)(intptr_t)(c->caller_cls)));
}
static int64_t w777(JcDynBuiltinCall *c) {
  (void)c;
  return 0;
}
static int64_t w778(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int64_t))jc_classloader_setSigners)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2]));
  return 0;
}
static int64_t w779(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_box_init)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w780(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_double_compare)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w781(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_double_bits)((int64_t)(c->args[0])));
}
static int64_t w782(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_double_bits)((int64_t)(c->args[0])));
}
static int64_t w783(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_unbox)((int64_t)(c->args[0])));
}
static int64_t w784(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_box_equals)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w785(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_box_hashCode)((int64_t)(c->args[0])));
}
static int64_t w786(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_double_isfinite)((int64_t)(c->args[0])));
}
static int64_t w787(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_box_isinfinite)((int64_t)(c->args[0])));
}
static int64_t w788(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_double_isinfinite)((int64_t)(c->args[0])));
}
static int64_t w789(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_box_isnan)((int64_t)(c->args[0])));
}
static int64_t w790(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_double_isnan)((int64_t)(c->args[0])));
}
static int64_t w791(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_double_bits)((int64_t)(c->args[0])));
}
static int64_t w792(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_double_parse)((int64_t)(c->args[0])));
}
static int64_t w793(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_box_to_string)((int64_t)(c->args[0])));
}
static int64_t w794(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_double_to_string)((int64_t)(c->args[0])));
}
static int64_t w795(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(void *, int64_t))jc_box)((void *)(intptr_t)(jc_class_for_name("java/lang/Double")), (int64_t)(c->args[0])));
}
static int64_t w796(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_double_valueOf_str)((int64_t)(c->args[0])));
}
static int64_t w797(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t))jc_enum_init)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2]));
  return 0;
}
static int64_t w798(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_enum_compareTo)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w799(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_obj_equals)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w800(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_enum_name)((int64_t)(c->args[0])));
}
static int64_t w801(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_enum_ordinal)((int64_t)(c->args[0])));
}
static int64_t w802(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_enum_name)((int64_t)(c->args[0])));
}
static int64_t w803(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_enum_valueOf)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w804(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_throwable_init)((int64_t)(c->args[0]), (int64_t)(0));
  return 0;
}
static int64_t w805(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_eie_init_cause)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w806(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_throwable_getCause)((int64_t)(c->args[0])));
}
static int64_t w807(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_box_init)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w808(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_float_compare)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w809(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_box_equals)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w810(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_float_bits)((int64_t)(c->args[0])));
}
static int64_t w811(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_float_bits)((int64_t)(c->args[0])));
}
static int64_t w812(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_unbox)((int64_t)(c->args[0])));
}
static int64_t w813(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_box_hashCode)((int64_t)(c->args[0])));
}
static int64_t w814(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int32_t))jc_int_bits_to_float)((int32_t)(c->args[0])));
}
static int64_t w815(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_float_isfinite)((int64_t)(c->args[0])));
}
static int64_t w816(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_box_isinfinite)((int64_t)(c->args[0])));
}
static int64_t w817(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_float_isinfinite)((int64_t)(c->args[0])));
}
static int64_t w818(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_box_isnan)((int64_t)(c->args[0])));
}
static int64_t w819(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_float_isnan)((int64_t)(c->args[0])));
}
static int64_t w820(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_float_parse)((int64_t)(c->args[0])));
}
static int64_t w821(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_box_to_string)((int64_t)(c->args[0])));
}
static int64_t w822(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_float_to_string)((int64_t)(c->args[0])));
}
static int64_t w823(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(void *, int64_t))jc_box)((void *)(intptr_t)(jc_class_for_name("java/lang/Float")), (int64_t)(c->args[0])));
}
static int64_t w824(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_float_valueOf_str)((int64_t)(c->args[0])));
}
static int64_t w825(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_throwable_init)((int64_t)(c->args[0]), (int64_t)(0));
  return 0;
}
static int64_t w826(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_throwable_init)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w827(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_throwable_init)((int64_t)(c->args[0]), (int64_t)(0));
  return 0;
}
static int64_t w828(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_throwable_init)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w829(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_throwable_init)((int64_t)(c->args[0]), (int64_t)(0));
  return 0;
}
static int64_t w830(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_throwable_init)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w831(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_box_init)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w832(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_int_bitCount)((int32_t)(c->args[0])));
}
static int64_t w833(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t, int32_t))jc_int_compare)((int32_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w834(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t, int32_t))jc_int_compareUnsigned)((int32_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w835(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_int_decode)((int64_t)(c->args[0])));
}
static int64_t w836(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t, int32_t))jc_int_divideUnsigned)((int32_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w837(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_box_equals)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w838(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_box_hashCode)((int64_t)(c->args[0])));
}
static int64_t w839(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_int_highestOneBit)((int32_t)(c->args[0])));
}
static int64_t w840(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_unbox)((int64_t)(c->args[0])));
}
static int64_t w841(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_int_lowestOneBit)((int32_t)(c->args[0])));
}
static int64_t w842(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t, int32_t))jc_math_max_i)((int32_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w843(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t, int32_t))jc_math_min_i)((int32_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w844(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_int_numberOfLeadingZeros)((int32_t)(c->args[0])));
}
static int64_t w845(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_int_numberOfTrailingZeros)((int32_t)(c->args[0])));
}
static int64_t w846(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_string_to_int)((int64_t)(c->args[0])));
}
static int64_t w847(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int32_t))jc_string_to_int_radix)((int64_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w848(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_int_parseUnsigned)((int64_t)(c->args[0])));
}
static int64_t w849(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int32_t))jc_int_parseUnsigned_radix)((int64_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w850(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t, int32_t))jc_int_remainderUnsigned)((int32_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w851(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_int_reverse)((int32_t)(c->args[0])));
}
static int64_t w852(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_int_reverseBytes)((int32_t)(c->args[0])));
}
static int64_t w853(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t, int32_t))jc_int_rotateLeft)((int32_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w854(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t, int32_t))jc_int_rotateRight)((int32_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w855(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_int_signum)((int32_t)(c->args[0])));
}
static int64_t w856(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t, int32_t))jc_math_sum_i)((int32_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w857(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int32_t))jc_int_to_binary)((int32_t)(c->args[0])));
}
static int64_t w858(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int32_t))jc_int_to_hex)((int32_t)(c->args[0])));
}
static int64_t w859(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int32_t))jc_int_to_octal)((int32_t)(c->args[0])));
}
static int64_t w860(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_box_to_string)((int64_t)(c->args[0])));
}
static int64_t w861(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int32_t))jc_int_to_string)((int32_t)(c->args[0])));
}
static int64_t w862(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int32_t, int32_t))jc_int_toStringRadix)((int32_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w863(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int32_t))jc_int_toUnsignedLong)((int32_t)(c->args[0])));
}
static int64_t w864(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int32_t))jc_int_toUnsignedString)((int32_t)(c->args[0])));
}
static int64_t w865(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int32_t, int32_t))jc_int_toUnsignedStringRadix)((int32_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w866(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(void *, int64_t))jc_box)((void *)(intptr_t)(jc_class_for_name("java/lang/Integer")), (int64_t)(c->args[0])));
}
static int64_t w867(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_int_valueOf_str)((int64_t)(c->args[0])));
}
static int64_t w868(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_box_init)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w869(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_long_bitCount)((int64_t)(c->args[0])));
}
static int64_t w870(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_long_compare)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w871(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_long_compareUnsigned)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w872(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_long_decode)((int64_t)(c->args[0])));
}
static int64_t w873(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_long_divideUnsigned)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w874(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_box_equals)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w875(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_box_hashCode)((int64_t)(c->args[0])));
}
static int64_t w876(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_long_highestOneBit)((int64_t)(c->args[0])));
}
static int64_t w877(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_unbox)((int64_t)(c->args[0])));
}
static int64_t w878(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_long_lowestOneBit)((int64_t)(c->args[0])));
}
static int64_t w879(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_math_max_l)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w880(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_math_min_l)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w881(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_long_numberOfLeadingZeros)((int64_t)(c->args[0])));
}
static int64_t w882(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_long_numberOfTrailingZeros)((int64_t)(c->args[0])));
}
static int64_t w883(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_string_to_long)((int64_t)(c->args[0])));
}
static int64_t w884(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int32_t))jc_string_to_long_radix)((int64_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w885(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_long_parseUnsigned)((int64_t)(c->args[0])));
}
static int64_t w886(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int32_t))jc_long_parseUnsigned_radix)((int64_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w887(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_long_remainderUnsigned)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w888(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_long_reverse)((int64_t)(c->args[0])));
}
static int64_t w889(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_long_reverseBytes)((int64_t)(c->args[0])));
}
static int64_t w890(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int32_t))jc_long_rotateLeft)((int64_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w891(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int32_t))jc_long_rotateRight)((int64_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w892(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_long_signum)((int64_t)(c->args[0])));
}
static int64_t w893(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_math_sum_l)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w894(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_long_to_hex)((int64_t)(c->args[0])));
}
static int64_t w895(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_box_to_string)((int64_t)(c->args[0])));
}
static int64_t w896(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_long_to_string)((int64_t)(c->args[0])));
}
static int64_t w897(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int32_t))jc_long_toStringRadix)((int64_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w898(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_long_toUnsignedString)((int64_t)(c->args[0])));
}
static int64_t w899(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int32_t))jc_long_toUnsignedStringRadix)((int64_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w900(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(void *, int64_t))jc_box)((void *)(intptr_t)(jc_class_for_name("java/lang/Long")), (int64_t)(c->args[0])));
}
static int64_t w901(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_long_valueOf_str)((int64_t)(c->args[0])));
}
static int64_t w902(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_math_ieeeremainder)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w903(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_math_absd)((int64_t)(c->args[0])));
}
static int64_t w904(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_math_absf)((int64_t)(c->args[0])));
}
static int64_t w905(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_math_abs_i)((int32_t)(c->args[0])));
}
static int64_t w906(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_math_abs_l)((int64_t)(c->args[0])));
}
static int64_t w907(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_math_acos)((int64_t)(c->args[0])));
}
static int64_t w908(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t, int32_t))jc_math_addExact_i)((int32_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w909(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_math_asin)((int64_t)(c->args[0])));
}
static int64_t w910(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_math_atan)((int64_t)(c->args[0])));
}
static int64_t w911(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_math_atan2)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w912(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_math_cbrt)((int64_t)(c->args[0])));
}
static int64_t w913(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_math_ceil)((int64_t)(c->args[0])));
}
static int64_t w914(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_math_copysign)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w915(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_math_cos)((int64_t)(c->args[0])));
}
static int64_t w916(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_math_exp)((int64_t)(c->args[0])));
}
static int64_t w917(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_math_expm1)((int64_t)(c->args[0])));
}
static int64_t w918(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_math_floor)((int64_t)(c->args[0])));
}
static int64_t w919(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t, int32_t))jc_math_floorDiv_i)((int32_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w920(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t, int32_t))jc_math_floorMod_i)((int32_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w921(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_math_floorMod_l)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w922(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_math_hypot)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w923(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_math_log)((int64_t)(c->args[0])));
}
static int64_t w924(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_math_log10)((int64_t)(c->args[0])));
}
static int64_t w925(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_math_log1p)((int64_t)(c->args[0])));
}
static int64_t w926(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_math_max_d)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w927(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_math_max_f)((int64_t)(c->args[0])));
}
static int64_t w928(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t, int32_t))jc_math_max_i)((int32_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w929(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_math_max_l)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w930(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_math_min_d)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w931(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_math_min_f)((int64_t)(c->args[0])));
}
static int64_t w932(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t, int32_t))jc_math_min_i)((int32_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w933(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_math_min_l)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w934(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t, int32_t))jc_math_multiplyExact_i)((int32_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w935(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_math_pow)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w936(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(void))jc_math_random)());
}
static int64_t w937(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_math_rint)((int64_t)(c->args[0])));
}
static int64_t w938(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_math_round_d)((int64_t)(c->args[0])));
}
static int64_t w939(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_math_round_f)((int64_t)(c->args[0])));
}
static int64_t w940(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_math_signum)((int64_t)(c->args[0])));
}
static int64_t w941(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_math_sin)((int64_t)(c->args[0])));
}
static int64_t w942(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_math_sqrt)((int64_t)(c->args[0])));
}
static int64_t w943(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_math_tan)((int64_t)(c->args[0])));
}
static int64_t w944(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_math_toDegrees)((int64_t)(c->args[0])));
}
static int64_t w945(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_math_toIntExact)((int64_t)(c->args[0])));
}
static int64_t w946(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_math_toRadians)((int64_t)(c->args[0])));
}
static int64_t w947(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_math_ulp)((int64_t)(c->args[0])));
}
static int64_t w948(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int64_t))jc_module_addExports)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2])));
}
static int64_t w949(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int64_t))jc_module_addOpens)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2])));
}
static int64_t w950(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_module_addReads)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w951(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_module_canRead)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w952(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_module_getClassLoader)((int64_t)(c->args[0])));
}
static int64_t w953(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_module_getDescriptor)((int64_t)(c->args[0])));
}
static int64_t w954(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_module_getLayer)((int64_t)(c->args[0])));
}
static int64_t w955(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_module_getName)((int64_t)(c->args[0])));
}
static int64_t w956(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_module_getPackages)((int64_t)(c->args[0])));
}
static int64_t w957(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_module_getResourceAsStream)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w958(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_module_isExported1)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w959(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t, int64_t))jc_module_isExported2)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2])));
}
static int64_t w960(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_module_isNamed)((int64_t)(c->args[0])));
}
static int64_t w961(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_module_isOpen1)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w962(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t, int64_t))jc_module_isOpen2)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2])));
}
static int64_t w963(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_module_isUnnamed)((int64_t)(c->args[0])));
}
static int64_t w964(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(void))jc_layer_boot)());
}
static int64_t w965(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_layer_configuration)((int64_t)(c->args[0])));
}
static int64_t w966(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int64_t))jc_layer_define_many)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2])));
}
static int64_t w967(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int64_t))jc_layer_define_many_static)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2])));
}
static int64_t w968(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int64_t))jc_layer_define_one)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2])));
}
static int64_t w969(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int64_t))jc_layer_define_one_static)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2])));
}
static int64_t w970(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(void))jc_layer_empty)());
}
static int64_t w971(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_layer_findLoader)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w972(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_layer_findModule)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w973(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_layer_modules)((int64_t)(c->args[0])));
}
static int64_t w974(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_layer_parents)((int64_t)(c->args[0])));
}
static int64_t w975(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_layer_toString)((int64_t)(c->args[0])));
}
static int64_t w976(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_layer_controller_layer)((int64_t)(c->args[0])));
}
static int64_t w977(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_throwable_init)((int64_t)(c->args[0]), (int64_t)(0));
  return 0;
}
static int64_t w978(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_throwable_init)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w979(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_throwable_init)((int64_t)(c->args[0]), (int64_t)(0));
  return 0;
}
static int64_t w980(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_throwable_init)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w981(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_number_int)((int64_t)(c->args[0])));
}
static int64_t w982(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_number_double)((int64_t)(c->args[0])));
}
static int64_t w983(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_number_float)((int64_t)(c->args[0])));
}
static int64_t w984(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_number_int)((int64_t)(c->args[0])));
}
static int64_t w985(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_number_long)((int64_t)(c->args[0])));
}
static int64_t w986(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_number_int)((int64_t)(c->args[0])));
}
static int64_t w987(JcDynBuiltinCall *c) {
  (void)c;
  return 0;
}
static int64_t w988(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_obj_clone)((int64_t)(c->args[0])));
}
static int64_t w989(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_obj_equals)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w990(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_noop)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w991(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_obj_class)((int64_t)(c->args[0])));
}
static int64_t w992(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_obj_hashCode)((int64_t)(c->args[0])));
}
static int64_t w993(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_monitor_notify)((int64_t)(c->args[0]), (int32_t)(0));
  return 0;
}
static int64_t w994(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_monitor_notify)((int64_t)(c->args[0]), (int32_t)(1));
  return 0;
}
static int64_t w995(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_obj_toString)((int64_t)(c->args[0])));
}
static int64_t w996(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_monitor_wait)((int64_t)(c->args[0]), (int64_t)(-1));
  return 0;
}
static int64_t w997(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_monitor_wait)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w998(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t))jc_monitor_wait2)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2]));
  return 0;
}
static int64_t w999(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_package_equals)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1000(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_package_getImplementationTitle)((int64_t)(c->args[0])));
}
static int64_t w1001(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_package_getImplementationVendor)((int64_t)(c->args[0])));
}
static int64_t w1002(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_package_getImplementationVersion)((int64_t)(c->args[0])));
}
static int64_t w1003(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_package_getName)((int64_t)(c->args[0])));
}
static int64_t w1004(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_package_getSpecificationTitle)((int64_t)(c->args[0])));
}
static int64_t w1005(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_package_getSpecificationVendor)((int64_t)(c->args[0])));
}
static int64_t w1006(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_package_getSpecificationVersion)((int64_t)(c->args[0])));
}
static int64_t w1007(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_package_hashCode)((int64_t)(c->args[0])));
}
static int64_t w1008(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_package_isSealed)((int64_t)(c->args[0])));
}
static int64_t w1009(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_package_isSealed_url)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1010(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_package_toString)((int64_t)(c->args[0])));
}
static int64_t w1011(JcDynBuiltinCall *c) {
  (void)c;
  return 0;
}
static int64_t w1012(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_runtime_addShutdownHook)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w1013(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(void))jc_runtime_getRuntime)());
}
static int64_t w1014(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_runtime_load)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w1015(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_runtime_loadLibrary)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w1016(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_runtime_removeShutdownHook)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2773(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_runtime_freeMemory)((int64_t)(c->args[0])));
}
static int64_t w2774(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_runtime_totalMemory)((int64_t)(c->args[0])));
}
static int64_t w2775(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_runtime_maxMemory)((int64_t)(c->args[0])));
}
static int64_t w2776(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_runtime_gc)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w2777(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_runtime_runFinalization)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w2778(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_runtime_availableProcessors)((int64_t)(c->args[0])));
}
static int64_t w1017(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_box_init)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w1018(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_box_equals)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1019(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_box_hashCode)((int64_t)(c->args[0])));
}
static int64_t w1020(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_short_parseShort)((int64_t)(c->args[0])));
}
static int64_t w1021(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int32_t))jc_short_parseShort_radix)((int64_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w1022(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_unbox)((int64_t)(c->args[0])));
}
static int64_t w1023(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_box_to_string)((int64_t)(c->args[0])));
}
static int64_t w1024(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int32_t))jc_int_to_string)((int32_t)(c->args[0])));
}
static int64_t w1025(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(void *, int64_t))jc_box)((void *)(intptr_t)(jc_class_for_name("java/lang/Short")), (int64_t)(c->args[0])));
}
static int64_t w1026(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_ste_class)((int64_t)(c->args[0])));
}
static int64_t w1027(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_ste_file)((int64_t)(c->args[0])));
}
static int64_t w1028(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_ste_line)((int64_t)(c->args[0])));
}
static int64_t w1029(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_ste_method)((int64_t)(c->args[0])));
}
static int64_t w1030(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_ste_toString)((int64_t)(c->args[0])));
}
static int64_t w2809(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int64_t, int64_t, int32_t))jc_ste_init)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2]), (int64_t)(c->args[3]), (int32_t)(c->args[4]));
  return 0;
}
static int64_t w2810(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int32_t))jc_ste_init7)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2]), (int64_t)(c->args[3]), (int64_t)(c->args[4]), (int64_t)(c->args[5]), (int64_t)(c->args[6]), (int32_t)(c->args[7]));
  return 0;
}
static int64_t w2811(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_ste_classLoaderName)((int64_t)(c->args[0])));
}
static int64_t w2812(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_ste_moduleName)((int64_t)(c->args[0])));
}
static int64_t w2813(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_ste_moduleVersion)((int64_t)(c->args[0])));
}
static int64_t w2814(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_ste_isNativeMethod)((int64_t)(c->args[0])));
}
static int64_t w2815(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_ste_equals)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2816(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_ste_hashCode)((int64_t)(c->args[0])));
}
static int64_t w1031(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_math_ieeeremainder)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1032(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_math_absd)((int64_t)(c->args[0])));
}
static int64_t w1033(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_math_absf)((int64_t)(c->args[0])));
}
static int64_t w1034(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_math_acos)((int64_t)(c->args[0])));
}
static int64_t w1035(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t, int32_t))jc_math_addExact_i)((int32_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w1036(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_math_asin)((int64_t)(c->args[0])));
}
static int64_t w1037(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_math_atan)((int64_t)(c->args[0])));
}
static int64_t w1038(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_math_atan2)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1039(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_math_cbrt)((int64_t)(c->args[0])));
}
static int64_t w1040(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_math_ceil)((int64_t)(c->args[0])));
}
static int64_t w1041(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_math_copysign)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1042(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_math_cos)((int64_t)(c->args[0])));
}
static int64_t w1043(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_math_exp)((int64_t)(c->args[0])));
}
static int64_t w1044(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_math_expm1)((int64_t)(c->args[0])));
}
static int64_t w1045(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_math_floor)((int64_t)(c->args[0])));
}
static int64_t w1046(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t, int32_t))jc_math_floorDiv_i)((int32_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w1047(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t, int32_t))jc_math_floorMod_i)((int32_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w1048(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_math_floorMod_l)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1049(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_math_hypot)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1050(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_math_log)((int64_t)(c->args[0])));
}
static int64_t w1051(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_math_log10)((int64_t)(c->args[0])));
}
static int64_t w1052(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_math_log1p)((int64_t)(c->args[0])));
}
static int64_t w1053(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_math_max_d)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1054(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_math_max_f)((int64_t)(c->args[0])));
}
static int64_t w1055(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_math_min_d)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1056(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_math_min_f)((int64_t)(c->args[0])));
}
static int64_t w1057(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t, int32_t))jc_math_multiplyExact_i)((int32_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w1058(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_math_pow)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1059(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(void))jc_math_random)());
}
static int64_t w1060(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_math_rint)((int64_t)(c->args[0])));
}
static int64_t w1061(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_math_round_d)((int64_t)(c->args[0])));
}
static int64_t w1062(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_math_round_f)((int64_t)(c->args[0])));
}
static int64_t w1063(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_math_signum)((int64_t)(c->args[0])));
}
static int64_t w1064(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_math_sin)((int64_t)(c->args[0])));
}
static int64_t w1065(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_math_sqrt)((int64_t)(c->args[0])));
}
static int64_t w1066(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_math_tan)((int64_t)(c->args[0])));
}
static int64_t w1067(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_math_toDegrees)((int64_t)(c->args[0])));
}
static int64_t w1068(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_math_toIntExact)((int64_t)(c->args[0])));
}
static int64_t w1069(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_math_toRadians)((int64_t)(c->args[0])));
}
static int64_t w1070(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_math_ulp)((int64_t)(c->args[0])));
}
static int64_t w1071(JcDynBuiltinCall *c) {
  (void)c;
  return 0;
}
static int64_t w1072(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_str_init_str)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w1073(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_str_init_seq)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w1074(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_str_init_seq)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w1075(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_str_init_bytes)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w1076(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t, int32_t))jc_str_init_bytes_range)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2]), (int32_t)(c->args[3]));
  return 0;
}
static int64_t w1077(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t, int32_t, int64_t))jc_str_init_bytes_range_name)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2]), (int32_t)(c->args[3]), (int64_t)(c->args[4]));
  return 0;
}
static int64_t w1078(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t, int32_t, int64_t))jc_str_init_bytes_range_cs)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2]), (int32_t)(c->args[3]), (int64_t)(c->args[4]));
  return 0;
}
static int64_t w1079(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int64_t))jc_str_init_bytes_charset)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2]));
  return 0;
}
static int64_t w1080(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int64_t))jc_str_init_bytes_cs)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2]));
  return 0;
}
static int64_t w1081(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_str_init_chars)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w1082(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t, int32_t))jc_str_init_chars_range)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2]), (int32_t)(c->args[3]));
  return 0;
}
static int64_t w1083(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t, int32_t))jc_str_init_codepoints)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2]), (int32_t)(c->args[3]));
  return 0;
}
static int64_t w1084(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int32_t))jc_str_charAt)((int64_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w1085(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_str_chars)((int64_t)(c->args[0])));
}
static int64_t w1086(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int32_t))jc_str_codePointAt)((int64_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w1087(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int32_t))jc_str_codePointBefore)((int64_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w1088(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int32_t, int32_t))jc_str_codePointCount)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(c->args[2])));
}
static int64_t w1089(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_str_code_points)((int64_t)(c->args[0])));
}
static int64_t w1090(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_str_compareTo)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1091(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_str_compareToIgnoreCase)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1092(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_str_concat)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1093(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_string_contains)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1094(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_str_contentEquals)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1095(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_str_contentEquals)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1096(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_string_from_chars)((int64_t)(c->args[0])));
}
static int64_t w1097(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int32_t, int32_t))jc_string_from_chars_range)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(c->args[2])));
}
static int64_t w1098(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_str_endsWith)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1099(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_str_equals)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1100(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_str_equalsIgnoreCase)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1101(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_format)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1102(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int64_t))jc_format_locale)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2])));
}
static int64_t w1103(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_str_getbytes_utf8)((int64_t)(c->args[0])));
}
static int64_t w1104(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_str_getbytes_charset)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1105(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_str_getbytes_cs)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1106(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t, int32_t, int64_t, int32_t))jc_str_getChars)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(c->args[2]), (int64_t)(c->args[3]), (int32_t)(c->args[4]));
  return 0;
}
static int64_t w1107(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_str_hashCode)((int64_t)(c->args[0])));
}
static int64_t w1108(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int32_t, int32_t))jc_str_indexOf_codePoint)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(0)));
}
static int64_t w1109(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int32_t, int32_t))jc_str_indexOf_codePoint)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(c->args[2])));
}
static int64_t w1110(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t, int32_t))jc_str_indexOf_str)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(0)));
}
static int64_t w1111(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t, int32_t))jc_str_indexOf_str)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2])));
}
static int64_t w1112(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_str_isBlank)((int64_t)(c->args[0])));
}
static int64_t w1113(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_str_isEmpty)((int64_t)(c->args[0])));
}
static int64_t w1114(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_string_join_list)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1115(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_string_join_array)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1116(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int32_t, int32_t))jc_str_lastIndexOf_codePoint)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(2147483647)));
}
static int64_t w1117(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int32_t, int32_t))jc_str_lastIndexOf_char_from)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(c->args[2])));
}
static int64_t w1118(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_string_lastIndexOf_str)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1119(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t, int32_t))jc_str_lastIndexOf_str_from)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2])));
}
static int64_t w1120(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_str_length)((int64_t)(c->args[0])));
}
static int64_t w1121(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_str_lines)((int64_t)(c->args[0])));
}
static int64_t w1122(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_string_matches)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1123(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int32_t, int32_t))jc_str_offsetByCodePoints)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(c->args[2])));
}
static int64_t w1124(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int32_t, int64_t, int32_t, int32_t))jc_str_regionMatches_plain)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int64_t)(c->args[2]), (int32_t)(c->args[3]), (int32_t)(c->args[4])));
}
static int64_t w1125(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int32_t, int32_t, int64_t, int32_t, int32_t))jc_str_regionMatches)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(c->args[2]), (int64_t)(c->args[3]), (int32_t)(c->args[4]), (int32_t)(c->args[5])));
}
static int64_t w1126(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int32_t))jc_str_repeat)((int64_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w1127(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int32_t, int32_t))jc_str_replace_char)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(c->args[2])));
}
static int64_t w1128(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int64_t))jc_str_replace_str)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2])));
}
static int64_t w1129(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int64_t))jc_string_replaceAll)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2])));
}
static int64_t w1130(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int64_t))jc_string_replaceFirst)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2])));
}
static int64_t w1131(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_string_split)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1132(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int32_t))jc_string_split_limit)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2])));
}
static int64_t w1133(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t, int32_t))jc_str_startsWith)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(0)));
}
static int64_t w1134(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t, int32_t))jc_str_startsWith)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2])));
}
static int64_t w1135(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_str_strip)((int64_t)(c->args[0])));
}
static int64_t w1136(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_str_strip_leading)((int64_t)(c->args[0])));
}
static int64_t w1137(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_str_strip_trailing)((int64_t)(c->args[0])));
}
static int64_t w1138(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int32_t))jc_str_substring_from)((int64_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w1139(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int32_t, int32_t))jc_str_substring)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(c->args[2])));
}
static int64_t w1140(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_str_toCharArray)((int64_t)(c->args[0])));
}
static int64_t w1141(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_str_toLowerCase)((int64_t)(c->args[0])));
}
static int64_t w1142(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_str_toLowerCase_locale)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1143(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_str_toString)((int64_t)(c->args[0])));
}
static int64_t w1144(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_str_toUpperCase)((int64_t)(c->args[0])));
}
static int64_t w1145(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_str_toUpperCase_locale)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1146(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_str_trim)((int64_t)(c->args[0])));
}
static int64_t w1147(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int32_t))jc_char_to_string)((int32_t)(c->args[0])));
}
static int64_t w1148(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_double_to_string)((int64_t)(c->args[0])));
}
static int64_t w1149(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_float_to_string)((int64_t)(c->args[0])));
}
static int64_t w1150(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int32_t))jc_int_to_string)((int32_t)(c->args[0])));
}
static int64_t w1151(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_long_to_string)((int64_t)(c->args[0])));
}
static int64_t w1152(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_obj_toString)((int64_t)(c->args[0])));
}
static int64_t w1153(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_obj_toString)((int64_t)(c->args[0])));
}
static int64_t w1154(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int32_t))jc_bool_to_string)((int32_t)(c->args[0])));
}
static int64_t w1155(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_string_from_chars)((int64_t)(c->args[0])));
}
static int64_t w1156(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int32_t, int32_t))jc_string_from_chars_range)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(c->args[2])));
}
static int64_t w1157(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_sb_init)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w1158(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_sb_init_cap)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return 0;
}
static int64_t w1159(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_sb_init_seq)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w1160(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_sb_init_str)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w1161(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_sb_append_char)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return c->args[0];
}
static int64_t w1162(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_sb_append_double)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return c->args[0];
}
static int64_t w1163(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_sb_append_float)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return c->args[0];
}
static int64_t w1164(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_sb_append_int)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return c->args[0];
}
static int64_t w1165(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_sb_append_long)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return c->args[0];
}
static int64_t w1166(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_sb_append_seq)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return c->args[0];
}
static int64_t w1167(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t, int32_t))jc_sb_append_seq_range)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2]), (int32_t)(c->args[3]));
  return c->args[0];
}
static int64_t w1168(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_sb_append_obj)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return c->args[0];
}
static int64_t w1169(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_sb_append_str)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return c->args[0];
}
static int64_t w1170(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_sb_append_seq)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return c->args[0];
}
static int64_t w1171(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_sb_append_bool)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return c->args[0];
}
static int64_t w1172(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_sb_append_chars)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return c->args[0];
}
static int64_t w1173(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t, int32_t))jc_sb_append_chars_range)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2]), (int32_t)(c->args[3]));
  return c->args[0];
}
static int64_t w1174(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_sb_append_code_point)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return c->args[0];
}
static int64_t w1175(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_sb_capacity)((int64_t)(c->args[0])));
}
static int64_t w1176(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int32_t))jc_sb_char_at)((int64_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w1177(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_sb_chars)((int64_t)(c->args[0])));
}
static int64_t w1178(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int32_t))jc_sb_code_point_at)((int64_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w1179(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int32_t))jc_sb_code_point_before)((int64_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w1180(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int32_t, int32_t))jc_sb_code_point_count)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(c->args[2])));
}
static int64_t w1181(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_sb_code_points)((int64_t)(c->args[0])));
}
static int64_t w1182(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_sb_compareTo)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1183(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_sb_compareTo)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1184(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_sb_compareTo)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1185(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t, int32_t))jc_sb_delete_range)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(c->args[2]));
  return c->args[0];
}
static int64_t w1186(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_sb_delete_char_at)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return c->args[0];
}
static int64_t w1187(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_sb_ensure_capacity)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return 0;
}
static int64_t w1188(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t, int32_t, int64_t, int32_t))jc_sb_get_chars)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(c->args[2]), (int64_t)(c->args[3]), (int32_t)(c->args[4]));
  return 0;
}
static int64_t w1189(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int32_t, int32_t))jc_sb_index_of_char)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(0)));
}
static int64_t w1190(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int32_t, int32_t))jc_sb_index_of_char)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(c->args[2])));
}
static int64_t w1191(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_sb_index_of_str)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1192(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t, int32_t))jc_sb_index_of_str_from)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2])));
}
static int64_t w1193(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t, int32_t))jc_sb_insert_char)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(c->args[2]));
  return c->args[0];
}
static int64_t w1194(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t, int64_t))jc_sb_insert_double)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int64_t)(c->args[2]));
  return c->args[0];
}
static int64_t w1195(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t, int64_t))jc_sb_insert_float)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int64_t)(c->args[2]));
  return c->args[0];
}
static int64_t w1196(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t, int32_t))jc_sb_insert_int)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(c->args[2]));
  return c->args[0];
}
static int64_t w1197(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t, int64_t))jc_sb_insert_long)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int64_t)(c->args[2]));
  return c->args[0];
}
static int64_t w1198(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t, int64_t))jc_sb_insert_seq)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int64_t)(c->args[2]));
  return c->args[0];
}
static int64_t w1199(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t, int64_t, int32_t, int32_t))jc_sb_insert_seq_range)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int64_t)(c->args[2]), (int32_t)(c->args[3]), (int32_t)(c->args[4]));
  return c->args[0];
}
static int64_t w1200(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t, int64_t))jc_sb_insert_obj)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int64_t)(c->args[2]));
  return c->args[0];
}
static int64_t w1201(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t, int64_t))jc_sb_insert_str)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int64_t)(c->args[2]));
  return c->args[0];
}
static int64_t w1202(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t, int32_t))jc_sb_insert_bool)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(c->args[2]));
  return c->args[0];
}
static int64_t w1203(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t, int64_t, int32_t, int32_t))jc_sb_insert_chars)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int64_t)(c->args[2]), (int32_t)(0), (int32_t)(-1));
  return c->args[0];
}
static int64_t w1204(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t, int64_t, int32_t, int32_t))jc_sb_insert_chars)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int64_t)(c->args[2]), (int32_t)(c->args[3]), (int32_t)(c->args[4]));
  return c->args[0];
}
static int64_t w1205(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int32_t, int32_t))jc_sb_last_index_of_char)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(2147483647)));
}
static int64_t w1206(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int32_t, int32_t))jc_sb_last_index_of_char)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(c->args[2])));
}
static int64_t w1207(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_sb_last_index_of_str)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1208(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t, int32_t))jc_sb_last_index_of_str_from)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2])));
}
static int64_t w1209(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_sb_length)((int64_t)(c->args[0])));
}
static int64_t w1210(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int32_t, int32_t))jc_sb_offset_by_code_points)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(c->args[2])));
}
static int64_t w1211(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t, int32_t, int64_t))jc_sb_replace_range)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(c->args[2]), (int64_t)(c->args[3]));
  return c->args[0];
}
static int64_t w1212(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_sb_reverse)((int64_t)(c->args[0]));
  return c->args[0];
}
static int64_t w1213(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t, int32_t))jc_sb_set_char_at)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(c->args[2]));
  return 0;
}
static int64_t w1214(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_sb_set_length)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return 0;
}
static int64_t w1215(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int32_t, int32_t))jc_sb_substring)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(c->args[2])));
}
static int64_t w1216(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int32_t))jc_sb_substring_from)((int64_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w1217(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int32_t, int32_t))jc_sb_substring)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(c->args[2])));
}
static int64_t w1218(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_sb_to_string)((int64_t)(c->args[0])));
}
static int64_t w1219(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_noop)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w1220(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_sb_init)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w1221(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_sb_init_cap)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return 0;
}
static int64_t w1222(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_sb_init_seq)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w1223(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_sb_init_str)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w1224(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_sb_append_char)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return c->args[0];
}
static int64_t w1225(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_sb_append_double)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return c->args[0];
}
static int64_t w1226(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_sb_append_float)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return c->args[0];
}
static int64_t w1227(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_sb_append_int)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return c->args[0];
}
static int64_t w1228(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_sb_append_long)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return c->args[0];
}
static int64_t w1229(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_sb_append_seq)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return c->args[0];
}
static int64_t w1230(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t, int32_t))jc_sb_append_seq_range)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2]), (int32_t)(c->args[3]));
  return c->args[0];
}
static int64_t w1231(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_sb_append_obj)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return c->args[0];
}
static int64_t w1232(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_sb_append_str)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return c->args[0];
}
static int64_t w1233(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_sb_append_seq)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return c->args[0];
}
static int64_t w1234(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_sb_append_bool)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return c->args[0];
}
static int64_t w1235(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_sb_append_chars)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return c->args[0];
}
static int64_t w1236(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t, int32_t))jc_sb_append_chars_range)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2]), (int32_t)(c->args[3]));
  return c->args[0];
}
static int64_t w1237(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_sb_append_code_point)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return c->args[0];
}
static int64_t w1238(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_sb_capacity)((int64_t)(c->args[0])));
}
static int64_t w1239(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int32_t))jc_sb_char_at)((int64_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w1240(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_sb_chars)((int64_t)(c->args[0])));
}
static int64_t w1241(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int32_t))jc_sb_code_point_at)((int64_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w1242(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int32_t))jc_sb_code_point_before)((int64_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w1243(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int32_t, int32_t))jc_sb_code_point_count)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(c->args[2])));
}
static int64_t w1244(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_sb_code_points)((int64_t)(c->args[0])));
}
static int64_t w1245(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_sb_compareTo)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1246(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_sb_compareTo)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1247(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_sb_compareTo)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1248(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t, int32_t))jc_sb_delete_range)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(c->args[2]));
  return c->args[0];
}
static int64_t w1249(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_sb_delete_char_at)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return c->args[0];
}
static int64_t w1250(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_sb_ensure_capacity)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return 0;
}
static int64_t w1251(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t, int32_t, int64_t, int32_t))jc_sb_get_chars)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(c->args[2]), (int64_t)(c->args[3]), (int32_t)(c->args[4]));
  return 0;
}
static int64_t w1252(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int32_t, int32_t))jc_sb_index_of_char)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(0)));
}
static int64_t w1253(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int32_t, int32_t))jc_sb_index_of_char)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(c->args[2])));
}
static int64_t w1254(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_sb_index_of_str)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1255(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t, int32_t))jc_sb_index_of_str_from)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2])));
}
static int64_t w1256(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t, int32_t))jc_sb_insert_char)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(c->args[2]));
  return c->args[0];
}
static int64_t w1257(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t, int64_t))jc_sb_insert_double)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int64_t)(c->args[2]));
  return c->args[0];
}
static int64_t w1258(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t, int64_t))jc_sb_insert_float)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int64_t)(c->args[2]));
  return c->args[0];
}
static int64_t w1259(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t, int32_t))jc_sb_insert_int)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(c->args[2]));
  return c->args[0];
}
static int64_t w1260(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t, int64_t))jc_sb_insert_long)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int64_t)(c->args[2]));
  return c->args[0];
}
static int64_t w1261(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t, int64_t))jc_sb_insert_seq)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int64_t)(c->args[2]));
  return c->args[0];
}
static int64_t w1262(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t, int64_t, int32_t, int32_t))jc_sb_insert_seq_range)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int64_t)(c->args[2]), (int32_t)(c->args[3]), (int32_t)(c->args[4]));
  return c->args[0];
}
static int64_t w1263(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t, int64_t))jc_sb_insert_obj)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int64_t)(c->args[2]));
  return c->args[0];
}
static int64_t w1264(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t, int64_t))jc_sb_insert_str)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int64_t)(c->args[2]));
  return c->args[0];
}
static int64_t w1265(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t, int32_t))jc_sb_insert_bool)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(c->args[2]));
  return c->args[0];
}
static int64_t w1266(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t, int64_t, int32_t, int32_t))jc_sb_insert_chars)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int64_t)(c->args[2]), (int32_t)(0), (int32_t)(-1));
  return c->args[0];
}
static int64_t w1267(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t, int64_t, int32_t, int32_t))jc_sb_insert_chars)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int64_t)(c->args[2]), (int32_t)(c->args[3]), (int32_t)(c->args[4]));
  return c->args[0];
}
static int64_t w1268(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int32_t, int32_t))jc_sb_last_index_of_char)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(2147483647)));
}
static int64_t w1269(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int32_t, int32_t))jc_sb_last_index_of_char)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(c->args[2])));
}
static int64_t w1270(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_sb_last_index_of_str)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1271(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t, int32_t))jc_sb_last_index_of_str_from)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2])));
}
static int64_t w1272(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_sb_length)((int64_t)(c->args[0])));
}
static int64_t w1273(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int32_t, int32_t))jc_sb_offset_by_code_points)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(c->args[2])));
}
static int64_t w1274(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t, int32_t, int64_t))jc_sb_replace_range)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(c->args[2]), (int64_t)(c->args[3]));
  return c->args[0];
}
static int64_t w1275(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_sb_reverse)((int64_t)(c->args[0]));
  return c->args[0];
}
static int64_t w1276(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t, int32_t))jc_sb_set_char_at)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(c->args[2]));
  return 0;
}
static int64_t w1277(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_sb_set_length)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return 0;
}
static int64_t w1278(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int32_t, int32_t))jc_sb_substring)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(c->args[2])));
}
static int64_t w1279(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int32_t))jc_sb_substring_from)((int64_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w1280(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int32_t, int32_t))jc_sb_substring)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(c->args[2])));
}
static int64_t w1281(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_sb_to_string)((int64_t)(c->args[0])));
}
static int64_t w1282(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_noop)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w1283(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t, int64_t, int32_t, int32_t))jc_arraycopy)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int64_t)(c->args[2]), (int32_t)(c->args[3]), (int32_t)(c->args[4]));
  return 0;
}
static int64_t w1284(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_system_clearProperty)((int64_t)(c->args[0])));
}
static int64_t w1285(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(void))jc_system_console)());
}
static int64_t w1286(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(void))jc_system_currentTimeMillis)());
}
static int64_t w1287(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int32_t))jc_exit)((int32_t)(c->args[0]));
  return 0;
}
static int64_t w1288(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(void))jc_system_gc)();
  return 0;
}
static int64_t w1289(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(void))jc_system_getProperties)());
}
static int64_t w1290(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_system_getProperty)((int64_t)(c->args[0])));
}
static int64_t w1291(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_system_getPropertyOr)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1292(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(void))jc_null_obj)());
}
static int64_t w1293(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_system_getenv)((int64_t)(c->args[0])));
}
static int64_t w1294(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_system_identityHashCode)((int64_t)(c->args[0])));
}
static int64_t w1295(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(void))jc_system_lineSeparator)());
}
static int64_t w1296(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_system_load)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w1297(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_system_loadLibrary)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w1298(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_system_mapLibraryName)((int64_t)(c->args[0])));
}
static int64_t w1299(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(void))jc_system_nanoTime)());
}
static int64_t w1300(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(void))jc_system_runFinalization)();
  return 0;
}
static int64_t w1301(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_system_setProperty)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1302(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_system_setSecurityManager)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w1303(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_thread_init)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w1304(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_thread_init_r)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w1305(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int64_t))jc_thread_init_rn)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2]));
  return 0;
}
static int64_t w1306(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_thread_init_name)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w1307(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int64_t, int64_t))jc_thread_init_ex)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2]), (int64_t)(0));
  return 0;
}
static int64_t w1308(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int64_t, int64_t))jc_thread_init_ex)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2]), (int64_t)(c->args[3]));
  return 0;
}
static int64_t w1309(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int64_t, int64_t, int64_t))jc_thread_init_ex_stack)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2]), (int64_t)(c->args[3]), (int64_t)(c->args[4]));
  return 0;
}
static int64_t w1310(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int64_t))jc_thread_init_group_name)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2]));
  return 0;
}
static int64_t w1311(JcDynBuiltinCall *c) {
  (void)c;
  return 0;
}
static int64_t w1312(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(void))jc_thread_current)());
}
static int64_t w1313(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_thread_getContextClassLoader)((int64_t)(c->args[0])));
}
static int64_t w1314(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(void))jc_thread_getDefaultUncaughtExceptionHandler)());
}
static int64_t w1315(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_thread_id)((int64_t)(c->args[0])));
}
static int64_t w1316(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_thread_getName)((int64_t)(c->args[0])));
}
static int64_t w1317(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_thread_priority)((int64_t)(c->args[0])));
}
static int64_t w1318(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mgmt_thread_obj_state)((int64_t)(c->args[0])));
}
static int64_t w1319(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_thread_getThreadGroup)((int64_t)(c->args[0])));
}
static int64_t w1320(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_thread_getUncaughtExceptionHandler)((int64_t)(c->args[0])));
}
static int64_t w1321(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_thread_holds_lock)((int64_t)(c->args[0])));
}
static int64_t w1322(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_thread_interrupt)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w1323(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(void))jc_thread_interrupted_clear)());
}
static int64_t w1324(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_thread_isAlive)((int64_t)(c->args[0])));
}
static int64_t w1325(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_thread_isDaemon)((int64_t)(c->args[0])));
}
static int64_t w1326(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_thread_isInterrupted)((int64_t)(c->args[0])));
}
static int64_t w1327(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_thread_join)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w1328(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_thread_join_ms)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w1329(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t))jc_thread_join_nanos)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2]));
  return 0;
}
static int64_t w1330(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_noop)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w1331(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_thread_setContextClassLoader)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w1332(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_thread_setDaemon)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return 0;
}
static int64_t w1333(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_thread_setDefaultUncaughtExceptionHandler)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w1334(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_thread_setName)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w1335(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_thread_setPriority)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return 0;
}
static int64_t w1336(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_thread_setUncaughtExceptionHandler)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w1337(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_thread_sleep)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w1338(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_thread_sleep2)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return 0;
}
static int64_t w1339(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_thread_start)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w1340(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_thread_id)((int64_t)(c->args[0])));
}
static int64_t w1341(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_thread_toString)((int64_t)(c->args[0])));
}
static int64_t w1342(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(void))jc_thread_yield)();
  return 0;
}
static int64_t w1343(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mgmt_thread_state_valueOf)((int64_t)(c->args[0])));
}
static int64_t w1344(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(void))jc_mgmt_thread_state_values)());
}
static int64_t w1345(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_threadgroup_init_name)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w1346(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int64_t))jc_threadgroup_init)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2]));
  return 0;
}
static int64_t w1347(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_threadgroup_activeCount)((int64_t)(c->args[0])));
}
static int64_t w1348(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_noop)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w1349(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_threadgroup_destroy)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w1350(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t, int32_t))jc_threadgroup_enumerate)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(1)));
}
static int64_t w1351(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t, int32_t))jc_threadgroup_enumerate)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2])));
}
static int64_t w1352(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_threadgroup_getMaxPriority)((int64_t)(c->args[0])));
}
static int64_t w1353(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_threadgroup_getName)((int64_t)(c->args[0])));
}
static int64_t w1354(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_threadgroup_getParent)((int64_t)(c->args[0])));
}
static int64_t w1355(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_threadgroup_interrupt)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w1356(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_threadgroup_isDaemon)((int64_t)(c->args[0])));
}
static int64_t w1357(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_threadgroup_parentOf)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1358(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_threadgroup_setDaemon)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return 0;
}
static int64_t w1359(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_threadgroup_setMaxPriority)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return 0;
}
static int64_t w1360(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_threadgroup_toString)((int64_t)(c->args[0])));
}
static int64_t w1361(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int64_t))jc_threadgroup_uncaughtException)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2]));
  return 0;
}
static int64_t w1362(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_tls_init)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w1363(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_tls_get)((int64_t)(c->args[0])));
}
static int64_t w1364(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_tls_remove)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w1365(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_tls_set)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w1366(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_tls_with)((int64_t)(c->args[0])));
}
static int64_t w1367(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_throwable_init)((int64_t)(c->args[0]), (int64_t)(0));
  return 0;
}
static int64_t w1368(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_throwable_init)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w1369(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int64_t))jc_throwable_init_cause)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2]));
  return 0;
}
static int64_t w1370(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_throwable_init_cause_only)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w1371(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_throwable_addSuppressed)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w1372(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_throwable_fillInStackTrace)((int64_t)(c->args[0])));
}
static int64_t w1373(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_throwable_getCause)((int64_t)(c->args[0])));
}
static int64_t w1374(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_throwable_getMessage)((int64_t)(c->args[0])));
}
static int64_t w1375(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_throwable_getStackTrace)((int64_t)(c->args[0])));
}
static int64_t w1376(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_throwable_getSuppressed)((int64_t)(c->args[0])));
}
static int64_t w1377(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_throwable_initCause)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1378(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_print_stack_trace)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w1379(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_print_stack_trace)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w1380(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_print_stack_trace)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w1381(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_throwable_to_string)((int64_t)(c->args[0])));
}
static int64_t w1382(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_throwable_init)((int64_t)(c->args[0]), (int64_t)(0));
  return 0;
}
static int64_t w1383(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_throwable_init)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w1384(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_throwable_init)((int64_t)(c->args[0]), (int64_t)(0));
  return 0;
}
static int64_t w1385(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_throwable_init)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w1386(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_callsite_dynamic_invoker)((int64_t)(c->args[0])));
}
static int64_t w1387(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_callsite_get_target)((int64_t)(c->args[0])));
}
static int64_t w1388(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_callsite_set_target)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1389(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_callsite_type)((int64_t)(c->args[0])));
}
static int64_t w1390(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_callsite_init_const)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1391(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int64_t))jc_callsite_init_const_type)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2])));
}
static int64_t w1392(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int32_t, int64_t, int32_t))jc_mh_as_collector_pos)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int64_t)(c->args[2]), (int32_t)(c->args[3])));
}
static int64_t w1393(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int32_t))jc_mh_as_collector)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2])));
}
static int64_t w1394(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mh_as_fixed_arity)((int64_t)(c->args[0])));
}
static int64_t w1395(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int32_t, int64_t, int32_t))jc_mh_as_spreader_pos)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int64_t)(c->args[2]), (int32_t)(c->args[3])));
}
static int64_t w1396(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int32_t))jc_mh_as_spreader)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2])));
}
static int64_t w1397(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_mh_as_type)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1398(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_mh_as_varargs_collector)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1399(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_mh_bind_to)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1400(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_mh_invoke_list)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1401(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_mh_invoke_array)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1402(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mh_is_varargs_collector)((int64_t)(c->args[0])));
}
static int64_t w1403(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mh_toString)((int64_t)(c->args[0])));
}
static int64_t w1404(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mh_type)((int64_t)(c->args[0])));
}
static int64_t w1405(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mh_array_constructor)((int64_t)(c->args[0])));
}
static int64_t w1406(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mh_array_getter)((int64_t)(c->args[0])));
}
static int64_t w1407(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mh_array_setter)((int64_t)(c->args[0])));
}
static int64_t w1408(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_varhandle_new_array)((int64_t)(c->args[0])));
}
static int64_t w1409(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mh_array_length)((int64_t)(c->args[0])));
}
static int64_t w1410(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int32_t, int64_t))jc_mh_collect_arguments)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int64_t)(c->args[2])));
}
static int64_t w1411(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_mh_constant)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1412(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int32_t, int64_t))jc_mh_drop_arguments_list)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int64_t)(c->args[2])));
}
static int64_t w1413(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int32_t, int64_t))jc_mh_drop_arguments)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int64_t)(c->args[2])));
}
static int64_t w1414(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mh_empty)((int64_t)(c->args[0])));
}
static int64_t w1415(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mh_exact_invoker)((int64_t)(c->args[0])));
}
static int64_t w1416(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_mh_explicit_cast)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1417(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int32_t, int64_t))jc_mh_feather_arguments)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int64_t)(c->args[2])));
}
static int64_t w1418(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_mh_filter_return_value)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1419(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int32_t, int64_t))jc_mh_fold_arguments)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int64_t)(c->args[2])));
}
static int64_t w1420(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_mh_fold_arguments_default)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1421(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int64_t))jc_mh_guard_with_test)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2])));
}
static int64_t w1422(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mh_identity)((int64_t)(c->args[0])));
}
static int64_t w1423(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int32_t, int64_t))jc_mh_insert_arguments)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int64_t)(c->args[2])));
}
static int64_t w1424(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mh_invoker)((int64_t)(c->args[0])));
}
static int64_t w1425(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(void *))jc_mh_lookup)((void *)(intptr_t)(c->caller_cls)));
}
static int64_t w1426(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_mh_private_lookup_in)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1427(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(void))jc_mh_public_lookup)());
}
static int64_t w1428(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int32_t))jc_mh_spread_invoker)((int64_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w1429(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mh_zero)((int64_t)(c->args[0])));
}
static int64_t w1430(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_mh_lookup_access_class)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1431(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int64_t, int64_t))jc_mh_lookup_bind)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2]), (int64_t)(c->args[3])));
}
static int64_t w1432(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_mh_lookup_define_class)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1433(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int32_t))jc_mh_lookup_drop)((int64_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w1434(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_mh_lookup_ensure_initialized)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1435(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_mh_lookup_find_class)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1436(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int64_t))jc_mh_lookup_find_ctor)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2])));
}
static int64_t w1437(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int64_t, int64_t))jc_mh_lookup_find_getter)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2]), (int64_t)(c->args[3])));
}
static int64_t w1438(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int64_t, int64_t))jc_mh_lookup_find_setter)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2]), (int64_t)(c->args[3])));
}
static int64_t w1439(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int64_t, int64_t, int64_t))jc_mh_lookup_find_special)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2]), (int64_t)(c->args[3]), (int64_t)(c->args[4])));
}
static int64_t w1440(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int64_t, int64_t))jc_mh_lookup_find_static)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2]), (int64_t)(c->args[3])));
}
static int64_t w1441(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int64_t, int64_t))jc_mh_lookup_find_static_getter)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2]), (int64_t)(c->args[3])));
}
static int64_t w1442(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int64_t, int64_t))jc_mh_lookup_find_static_setter)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2]), (int64_t)(c->args[3])));
}
static int64_t w1443(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int64_t, int64_t, int32_t))jc_varhandle_new_field)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2]), (int64_t)(c->args[3]), (int32_t)(1)));
}
static int64_t w1444(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int64_t, int64_t, int32_t))jc_varhandle_new_field)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2]), (int64_t)(c->args[3]), (int32_t)(0)));
}
static int64_t w1445(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int64_t, int64_t))jc_mh_lookup_find_virtual)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2]), (int64_t)(c->args[3])));
}
static int64_t w1446(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mh_lookup_has_full)((int64_t)(c->args[0])));
}
static int64_t w1447(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mh_lookup_has_private)((int64_t)(c->args[0])));
}
static int64_t w1448(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_mh_lookup_in)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1449(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mh_lookup_class)((int64_t)(c->args[0])));
}
static int64_t w1450(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mh_lookup_modes)((int64_t)(c->args[0])));
}
static int64_t w1451(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mh_lookup_prev_class)((int64_t)(c->args[0])));
}
static int64_t w1452(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mh_lookup_toString)((int64_t)(c->args[0])));
}
static int64_t w1453(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_mt_append_params_list)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1454(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_mt_append_params)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1455(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int32_t, int64_t))jc_mt_change_param)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int64_t)(c->args[2])));
}
static int64_t w1456(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_mt_change_return)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1457(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mt_descriptor)((int64_t)(c->args[0])));
}
static int64_t w1458(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int32_t, int32_t))jc_mt_drop_params)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(c->args[2])));
}
static int64_t w1459(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_mt_equals)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1460(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mt_erase)((int64_t)(c->args[0])));
}
static int64_t w1461(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_mt_from_desc)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1462(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mt_generic)((int64_t)(c->args[0])));
}
static int64_t w1463(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mt_has_primitives)((int64_t)(c->args[0])));
}
static int64_t w1464(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mt_has_wrappers)((int64_t)(c->args[0])));
}
static int64_t w1465(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mt_hashCode)((int64_t)(c->args[0])));
}
static int64_t w1466(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int32_t, int64_t))jc_mt_insert_params_list)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int64_t)(c->args[2])));
}
static int64_t w1467(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int32_t, int64_t))jc_mt_insert_params)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int64_t)(c->args[2])));
}
static int64_t w1468(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mt_last_param_type)((int64_t)(c->args[0])));
}
static int64_t w1469(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mt_of1)((int64_t)(c->args[0])));
}
static int64_t w1470(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_mt_of2)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1471(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int64_t))jc_mt_of2_var)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2])));
}
static int64_t w1472(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_mt_of_mt)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1473(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_mt_of_list)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1474(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_mt_of_array)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1475(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mt_param_array)((int64_t)(c->args[0])));
}
static int64_t w1476(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mt_param_count)((int64_t)(c->args[0])));
}
static int64_t w1477(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mt_param_list)((int64_t)(c->args[0])));
}
static int64_t w1478(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int32_t))jc_mt_param_type)((int64_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w1479(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mt_return_type)((int64_t)(c->args[0])));
}
static int64_t w1480(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mt_to_desc)((int64_t)(c->args[0])));
}
static int64_t w1481(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mt_toString)((int64_t)(c->args[0])));
}
static int64_t w1482(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mt_unwrap)((int64_t)(c->args[0])));
}
static int64_t w1483(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mt_wrap)((int64_t)(c->args[0])));
}
static int64_t w1484(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_callsite_init_mutable_target)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1485(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_callsite_init_mutable_type)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1486(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_callsite_sync_all)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w1487(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(void))jc_varhandle_fence)();
  return 0;
}
static int64_t w1488(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(void))jc_varhandle_fence)();
  return 0;
}
static int64_t w1489(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_false)((int64_t)(c->args[0])));
}
static int64_t w1490(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(void))jc_varhandle_fence)();
  return 0;
}
static int64_t w1491(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(void))jc_varhandle_fence)();
  return 0;
}
static int64_t w1492(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(void))jc_varhandle_fence)();
  return 0;
}
static int64_t w1493(JcDynBuiltinCall *c) {
  (void)c;
  return c->args[0];
}
static int64_t w1494(JcDynBuiltinCall *c) {
  (void)c;
  return c->args[0];
}
static int64_t w1495(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_callsite_init_volatile_target)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1496(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_callsite_init_volatile_type)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1497(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mgmt_getObjectName)((int64_t)(c->args[0])));
}
static int64_t w1498(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_mgmt_cl_loaded)((int64_t)(c->args[0])));
}
static int64_t w1499(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mgmt_getObjectName)((int64_t)(c->args[0])));
}
static int64_t w1500(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mgmt_cl_totalLoaded)((int64_t)(c->args[0])));
}
static int64_t w1501(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mgmt_cl_unloaded)((int64_t)(c->args[0])));
}
static int64_t w1502(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_mgmt_cl_isVerbose)((int64_t)(c->args[0])));
}
static int64_t w1503(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_mgmt_cl_setVerbose)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return 0;
}
static int64_t w1504(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mgmt_comp_name)((int64_t)(c->args[0])));
}
static int64_t w1505(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mgmt_getObjectName)((int64_t)(c->args[0])));
}
static int64_t w1506(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mgmt_comp_time)((int64_t)(c->args[0])));
}
static int64_t w1507(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_mgmt_comp_supported)((int64_t)(c->args[0])));
}
static int64_t w1508(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mgmt_gc_count)((int64_t)(c->args[0])));
}
static int64_t w1509(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mgmt_gc_time)((int64_t)(c->args[0])));
}
static int64_t w1510(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mgmt_manager_poolNames)((int64_t)(c->args[0])));
}
static int64_t w1511(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mgmt_manager_name)((int64_t)(c->args[0])));
}
static int64_t w1512(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mgmt_getObjectName)((int64_t)(c->args[0])));
}
static int64_t w1513(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_mgmt_manager_valid)((int64_t)(c->args[0])));
}
static int64_t w1514(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mgmt_lock_className)((int64_t)(c->args[0])));
}
static int64_t w1515(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_mgmt_lock_identityHashCode)((int64_t)(c->args[0])));
}
static int64_t w1516(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mgmt_lock_toString)((int64_t)(c->args[0])));
}
static int64_t w1517(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int32_t))jc_mgmt_mf_get)((int32_t)(0)));
}
static int64_t w1518(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int32_t))jc_mgmt_mf_get)((int32_t)(5)));
}
static int64_t w1519(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(void))jc_mgmt_mf_gcs)());
}
static int64_t w1520(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int32_t))jc_mgmt_mf_get)((int32_t)(1)));
}
static int64_t w1521(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(void))jc_mgmt_mf_managers)());
}
static int64_t w1522(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(void))jc_mgmt_mf_pools)());
}
static int64_t w1523(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int32_t))jc_mgmt_mf_get)((int32_t)(4)));
}
static int64_t w1524(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(void))jc_mgmt_mf_platform_server)());
}
static int64_t w1525(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mgmt_mf_bean)((int64_t)(c->args[0])));
}
static int64_t w1526(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_mgmt_mf_conn_bean)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1527(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mgmt_mf_beans)((int64_t)(c->args[0])));
}
static int64_t w1528(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_mgmt_mf_conn_beans)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1529(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(void))jc_mgmt_mf_interfaces)());
}
static int64_t w1530(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int32_t))jc_mgmt_mf_get)((int32_t)(3)));
}
static int64_t w1531(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int32_t))jc_mgmt_mf_get)((int32_t)(2)));
}
static int64_t w1532(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int64_t))jc_mgmt_mf_proxy)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2])));
}
static int64_t w1533(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_mgmt_memory_gc)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w1534(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mgmt_memory_heap)((int64_t)(c->args[0])));
}
static int64_t w1535(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mgmt_memory_nonheap)((int64_t)(c->args[0])));
}
static int64_t w1536(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mgmt_getObjectName)((int64_t)(c->args[0])));
}
static int64_t w1537(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_mgmt_memory_pendingFinal)((int64_t)(c->args[0])));
}
static int64_t w1538(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_mgmt_memory_isVerbose)((int64_t)(c->args[0])));
}
static int64_t w1539(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_mgmt_memory_setVerbose)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return 0;
}
static int64_t w1540(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mgmt_manager_poolNames)((int64_t)(c->args[0])));
}
static int64_t w1541(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mgmt_manager_name)((int64_t)(c->args[0])));
}
static int64_t w1542(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mgmt_getObjectName)((int64_t)(c->args[0])));
}
static int64_t w1543(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_mgmt_manager_valid)((int64_t)(c->args[0])));
}
static int64_t w1544(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mgmt_pool_collectionUsage)((int64_t)(c->args[0])));
}
static int64_t w1545(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mgmt_pool_collThreshold)((int64_t)(c->args[0])));
}
static int64_t w1546(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mgmt_pool_collThresholdCount)((int64_t)(c->args[0])));
}
static int64_t w1547(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mgmt_pool_managerNames)((int64_t)(c->args[0])));
}
static int64_t w1548(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mgmt_pool_name)((int64_t)(c->args[0])));
}
static int64_t w1549(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mgmt_getObjectName)((int64_t)(c->args[0])));
}
static int64_t w1550(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mgmt_pool_peakUsage)((int64_t)(c->args[0])));
}
static int64_t w1551(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mgmt_pool_type)((int64_t)(c->args[0])));
}
static int64_t w1552(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mgmt_pool_usage)((int64_t)(c->args[0])));
}
static int64_t w1553(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mgmt_pool_usageThreshold)((int64_t)(c->args[0])));
}
static int64_t w1554(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mgmt_pool_usageThresholdCount)((int64_t)(c->args[0])));
}
static int64_t w1555(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_mgmt_pool_collExceeded)((int64_t)(c->args[0])));
}
static int64_t w1556(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_mgmt_pool_collThresholdSupported)((int64_t)(c->args[0])));
}
static int64_t w1557(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_mgmt_pool_usageExceeded)((int64_t)(c->args[0])));
}
static int64_t w1558(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_mgmt_pool_usageThresholdSupported)((int64_t)(c->args[0])));
}
static int64_t w1559(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_mgmt_pool_valid)((int64_t)(c->args[0])));
}
static int64_t w1560(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_mgmt_pool_resetPeak)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w1561(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_mgmt_pool_setCollThreshold)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w1562(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_mgmt_pool_setUsageThreshold)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w1563(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mgmt_memory_type_toString)((int64_t)(c->args[0])));
}
static int64_t w1564(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mgmt_memory_type_valueOf)((int64_t)(c->args[0])));
}
static int64_t w1565(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(void))jc_mgmt_memory_type_values)());
}
static int64_t w1566(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int64_t, int64_t, int64_t))jc_mgmt_memusage_init)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2]), (int64_t)(c->args[3]), (int64_t)(c->args[4]));
  return 0;
}
static int64_t w1567(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mgmt_memusage_getCommitted)((int64_t)(c->args[0])));
}
static int64_t w1568(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mgmt_memusage_getInit)((int64_t)(c->args[0])));
}
static int64_t w1569(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mgmt_memusage_getMax)((int64_t)(c->args[0])));
}
static int64_t w1570(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mgmt_memusage_getUsed)((int64_t)(c->args[0])));
}
static int64_t w1571(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mgmt_memusage_toString)((int64_t)(c->args[0])));
}
static int64_t w1572(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mgmt_lock_className)((int64_t)(c->args[0])));
}
static int64_t w1573(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_mgmt_lock_identityHashCode)((int64_t)(c->args[0])));
}
static int64_t w1574(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mgmt_lock_toString)((int64_t)(c->args[0])));
}
static int64_t w1575(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mgmt_os_arch)((int64_t)(c->args[0])));
}
static int64_t w1576(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_mgmt_os_cpus)((int64_t)(c->args[0])));
}
static int64_t w1577(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mgmt_os_name)((int64_t)(c->args[0])));
}
static int64_t w1578(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mgmt_getObjectName)((int64_t)(c->args[0])));
}
static int64_t w1579(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mgmt_os_loadAverage)((int64_t)(c->args[0])));
}
static int64_t w1580(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mgmt_os_version)((int64_t)(c->args[0])));
}
static int64_t w1581(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mgmt_getObjectName)((int64_t)(c->args[0])));
}
static int64_t w1582(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mgmt_runtime_bootClassPath)((int64_t)(c->args[0])));
}
static int64_t w1583(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mgmt_runtime_classPath)((int64_t)(c->args[0])));
}
static int64_t w1584(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mgmt_runtime_args)((int64_t)(c->args[0])));
}
static int64_t w1585(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mgmt_runtime_libraryPath)((int64_t)(c->args[0])));
}
static int64_t w1586(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mgmt_runtime_mgmtSpecVersion)((int64_t)(c->args[0])));
}
static int64_t w1587(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mgmt_runtime_name)((int64_t)(c->args[0])));
}
static int64_t w1588(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mgmt_getObjectName)((int64_t)(c->args[0])));
}
static int64_t w1589(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mgmt_runtime_pid)((int64_t)(c->args[0])));
}
static int64_t w1590(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mgmt_runtime_specName)((int64_t)(c->args[0])));
}
static int64_t w1591(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mgmt_runtime_specVendor)((int64_t)(c->args[0])));
}
static int64_t w1592(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mgmt_runtime_specVersion)((int64_t)(c->args[0])));
}
static int64_t w1593(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mgmt_runtime_startTime)((int64_t)(c->args[0])));
}
static int64_t w1594(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mgmt_runtime_props)((int64_t)(c->args[0])));
}
static int64_t w1595(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mgmt_runtime_uptime)((int64_t)(c->args[0])));
}
static int64_t w1596(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mgmt_runtime_vmName)((int64_t)(c->args[0])));
}
static int64_t w1597(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mgmt_runtime_vmVendor)((int64_t)(c->args[0])));
}
static int64_t w1598(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mgmt_runtime_vmVersion)((int64_t)(c->args[0])));
}
static int64_t w1599(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_mgmt_runtime_bootSupported)((int64_t)(c->args[0])));
}
static int64_t w1600(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mgmt_ti_from)((int64_t)(c->args[0])));
}
static int64_t w1601(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mgmt_ti_getBlockedCount)((int64_t)(c->args[0])));
}
static int64_t w1602(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mgmt_ti_getBlockedTime)((int64_t)(c->args[0])));
}
static int64_t w1603(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mgmt_ti_getLockInfo)((int64_t)(c->args[0])));
}
static int64_t w1604(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mgmt_ti_getLockName)((int64_t)(c->args[0])));
}
static int64_t w1605(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mgmt_ti_getLockOwnerId)((int64_t)(c->args[0])));
}
static int64_t w1606(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mgmt_ti_getLockOwnerName)((int64_t)(c->args[0])));
}
static int64_t w1607(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mgmt_ti_emptyMonitors)((int64_t)(c->args[0])));
}
static int64_t w1608(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mgmt_ti_emptyLocks)((int64_t)(c->args[0])));
}
static int64_t w1609(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_mgmt_ti_getPriority)((int64_t)(c->args[0])));
}
static int64_t w1610(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mgmt_ti_getStackTrace)((int64_t)(c->args[0])));
}
static int64_t w1611(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mgmt_ti_getThreadId)((int64_t)(c->args[0])));
}
static int64_t w1612(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mgmt_ti_getThreadName)((int64_t)(c->args[0])));
}
static int64_t w1613(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mgmt_ti_getThreadState)((int64_t)(c->args[0])));
}
static int64_t w1614(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mgmt_ti_getWaitedCount)((int64_t)(c->args[0])));
}
static int64_t w1615(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mgmt_ti_getWaitedTime)((int64_t)(c->args[0])));
}
static int64_t w1616(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_mgmt_ti_isDaemon)((int64_t)(c->args[0])));
}
static int64_t w1617(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_mgmt_ti_isInNative)((int64_t)(c->args[0])));
}
static int64_t w1618(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_mgmt_ti_isSuspended)((int64_t)(c->args[0])));
}
static int64_t w1619(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mgmt_ti_toString)((int64_t)(c->args[0])));
}
static int64_t w1620(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int32_t, int32_t, int32_t))jc_mgmt_thread_dumpAll)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(c->args[2]), (int32_t)(-1)));
}
static int64_t w1621(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int32_t, int32_t, int32_t))jc_mgmt_thread_dumpAll)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(c->args[2]), (int32_t)(c->args[3])));
}
static int64_t w1622(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mgmt_thread_deadlocked)((int64_t)(c->args[0])));
}
static int64_t w1623(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mgmt_thread_deadlocked)((int64_t)(c->args[0])));
}
static int64_t w1624(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mgmt_bean_threadAllIds)((int64_t)(c->args[0])));
}
static int64_t w1625(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mgmt_thread_curCpuTime)((int64_t)(c->args[0])));
}
static int64_t w1626(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mgmt_thread_curUserTime)((int64_t)(c->args[0])));
}
static int64_t w1627(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_mgmt_bean_threadDaemon)((int64_t)(c->args[0])));
}
static int64_t w1628(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mgmt_getObjectName)((int64_t)(c->args[0])));
}
static int64_t w1629(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_mgmt_bean_threadPeak)((int64_t)(c->args[0])));
}
static int64_t w1630(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_mgmt_bean_threadCount)((int64_t)(c->args[0])));
}
static int64_t w1631(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_mgmt_thread_cpuTime)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1632(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int32_t))jc_mgmt_thread_info_1)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(-1)));
}
static int64_t w1633(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int32_t))jc_mgmt_thread_info_1)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2])));
}
static int64_t w1634(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int32_t))jc_mgmt_thread_info_arr)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(-1)));
}
static int64_t w1635(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int32_t))jc_mgmt_thread_info_arr)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2])));
}
static int64_t w1636(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int32_t, int32_t, int32_t))jc_mgmt_thread_info_arr_dump)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2]), (int32_t)(c->args[3]), (int32_t)(-1)));
}
static int64_t w1637(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int32_t, int32_t, int32_t))jc_mgmt_thread_info_arr_dump)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2]), (int32_t)(c->args[3]), (int32_t)(c->args[4])));
}
static int64_t w1638(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_mgmt_thread_userTime)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1639(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mgmt_bean_threadTotal)((int64_t)(c->args[0])));
}
static int64_t w1640(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_mgmt_thread_cpuSupported)((int64_t)(c->args[0])));
}
static int64_t w1641(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_mgmt_thread_false)((int64_t)(c->args[0])));
}
static int64_t w1642(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_mgmt_thread_false)((int64_t)(c->args[0])));
}
static int64_t w1643(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_mgmt_thread_contEnabled)((int64_t)(c->args[0])));
}
static int64_t w1644(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_mgmt_thread_contSupported)((int64_t)(c->args[0])));
}
static int64_t w1645(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_mgmt_thread_cpuEnabled)((int64_t)(c->args[0])));
}
static int64_t w1646(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_mgmt_thread_cpuSupported)((int64_t)(c->args[0])));
}
static int64_t w1647(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_mgmt_bean_threadResetPeak)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w1648(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_mgmt_thread_setCont)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return 0;
}
static int64_t w1649(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_mgmt_thread_setCpu)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return 0;
}
static int64_t w1650(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(void))jc_config_empty)());
}
static int64_t w1651(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_config_findModule)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1652(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_config_modules)((int64_t)(c->args[0])));
}
static int64_t w1653(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_config_parents)((int64_t)(c->args[0])));
}
static int64_t w1654(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int64_t))jc_config_resolve3)((int64_t)(c->args[1]), (int64_t)(c->args[2]), (int64_t)(c->args[3])));
}
static int64_t w1655(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int64_t, int64_t))jc_config_resolve4)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2]), (int64_t)(c->args[3])));
}
static int64_t w1656(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int64_t))jc_config_resolve_and_bind3)((int64_t)(c->args[1]), (int64_t)(c->args[2]), (int64_t)(c->args[3])));
}
static int64_t w1657(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int64_t, int64_t))jc_config_resolve_and_bind4)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2]), (int64_t)(c->args[3])));
}
static int64_t w1658(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_md_equals)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1659(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_md_exports)((int64_t)(c->args[0])));
}
static int64_t w1660(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_md_hashCode)((int64_t)(c->args[0])));
}
static int64_t w1661(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_md_isAutomatic)((int64_t)(c->args[0])));
}
static int64_t w1662(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_md_isOpen)((int64_t)(c->args[0])));
}
static int64_t w1663(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_md_mainClass)((int64_t)(c->args[0])));
}
static int64_t w1664(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_md_modifiers)((int64_t)(c->args[0])));
}
static int64_t w1665(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_md_name)((int64_t)(c->args[0])));
}
static int64_t w1666(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_md_opens)((int64_t)(c->args[0])));
}
static int64_t w1667(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_md_packages)((int64_t)(c->args[0])));
}
static int64_t w1668(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_md_provides)((int64_t)(c->args[0])));
}
static int64_t w1669(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_md_rawVersion)((int64_t)(c->args[0])));
}
static int64_t w1670(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_md_requires)((int64_t)(c->args[0])));
}
static int64_t w1671(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_md_toNameAndVersion)((int64_t)(c->args[0])));
}
static int64_t w1672(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_md_toString)((int64_t)(c->args[0])));
}
static int64_t w1673(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_md_uses)((int64_t)(c->args[0])));
}
static int64_t w1674(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_md_version)((int64_t)(c->args[0])));
}
static int64_t w1675(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_mf_find)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1676(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mf_findAll)((int64_t)(c->args[0])));
}
static int64_t w1677(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_module_finder_of_strings)((int64_t)(c->args[0])));
}
static int64_t w1678(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mf_of)((int64_t)(c->args[0])));
}
static int64_t w1679(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(void))jc_mf_ofSystem)());
}
static int64_t w1680(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mref_descriptor)((int64_t)(c->args[0])));
}
static int64_t w1681(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mref_location)((int64_t)(c->args[0])));
}
static int64_t w1682(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_rm_equals)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1683(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_rm_hashCode)((int64_t)(c->args[0])));
}
static int64_t w1684(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_rm_name)((int64_t)(c->args[0])));
}
static int64_t w1685(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_rm_reference)((int64_t)(c->args[0])));
}
static int64_t w1686(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_rm_toString)((int64_t)(c->args[0])));
}
static int64_t w1687(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int64_t))jc_ref_init_phantom)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2]));
  return 0;
}
static int64_t w1688(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_ref_clear)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w1689(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_ref_enqueue)((int64_t)(c->args[0])));
}
static int64_t w1690(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_ref_get)((int64_t)(c->args[0])));
}
static int64_t w1691(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_ref_isEnqueued)((int64_t)(c->args[0])));
}
static int64_t w1692(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_refqueue_init)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w1693(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_refqueue_peek)((int64_t)(c->args[0])));
}
static int64_t w1694(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_refqueue_poll)((int64_t)(c->args[0])));
}
static int64_t w1695(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_refqueue_remove)((int64_t)(c->args[0])));
}
static int64_t w1696(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_refqueue_remove_timeout)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1697(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int64_t))jc_ref_init_soft)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(0));
  return 0;
}
static int64_t w1698(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int64_t))jc_ref_init_soft)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2]));
  return 0;
}
static int64_t w1699(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int64_t))jc_ref_init_weak)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(0));
  return 0;
}
static int64_t w1700(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int64_t))jc_ref_init_weak)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2]));
  return 0;
}
static int64_t w1701(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_reflect_isAccessible)((int64_t)(c->args[0])));
}
static int64_t w1702(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_reflect_setAccessible)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return 0;
}
static int64_t w1703(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_reflect_setAccessible_array)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return 0;
}
static int64_t w1704(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_reflect_trySetAccessible)((int64_t)(c->args[0])));
}
static int64_t w1705(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_annotated_array_getComponent)((int64_t)(c->args[0])));
}
static int64_t w1706(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_annotated_type_getOwner)((int64_t)(c->args[0])));
}
static int64_t w1707(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_annotated_type_getAnnotation)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1708(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_annotated_type_getAnnotations)((int64_t)(c->args[0])));
}
static int64_t w1709(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_annotated_type_getAnnotationsByType)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1710(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_annotated_type_getAnnotations)((int64_t)(c->args[0])));
}
static int64_t w1711(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_annotated_type_getDeclaredAnnotationsByType)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1712(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_annotated_type_getType)((int64_t)(c->args[0])));
}
static int64_t w1713(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_annotated_type_isAnnotationPresent)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1714(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_element_getAnnotation)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1715(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_element_getAnnotations)((int64_t)(c->args[0])));
}
static int64_t w1716(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_element_getAnnotationsByType)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1717(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_element_getDeclaredAnnotations)((int64_t)(c->args[0])));
}
static int64_t w1718(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_element_getDeclaredAnnotationsByType)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1719(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_element_isAnnotationPresent)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1720(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_annotated_param_getArgs)((int64_t)(c->args[0])));
}
static int64_t w1721(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_annotated_param_getOwner)((int64_t)(c->args[0])));
}
static int64_t w1722(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_annotated_type_getAnnotation)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1723(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_annotated_type_getAnnotations)((int64_t)(c->args[0])));
}
static int64_t w1724(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_annotated_type_getAnnotationsByType)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1725(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_annotated_type_getAnnotations)((int64_t)(c->args[0])));
}
static int64_t w1726(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_annotated_type_getDeclaredAnnotationsByType)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1727(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_annotated_type_getType)((int64_t)(c->args[0])));
}
static int64_t w1728(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_annotated_type_isAnnotationPresent)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1729(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_annotated_type_getOwner)((int64_t)(c->args[0])));
}
static int64_t w1730(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_annotated_type_getAnnotation)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1731(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_annotated_type_getAnnotations)((int64_t)(c->args[0])));
}
static int64_t w1732(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_annotated_type_getAnnotationsByType)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1733(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_annotated_type_getAnnotations)((int64_t)(c->args[0])));
}
static int64_t w1734(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_annotated_type_getDeclaredAnnotationsByType)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1735(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_annotated_type_getType)((int64_t)(c->args[0])));
}
static int64_t w1736(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_annotated_type_isAnnotationPresent)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1737(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_annotated_typevar_getBounds)((int64_t)(c->args[0])));
}
static int64_t w1738(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_annotated_type_getOwner)((int64_t)(c->args[0])));
}
static int64_t w1739(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_annotated_type_getAnnotation)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1740(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_annotated_type_getAnnotations)((int64_t)(c->args[0])));
}
static int64_t w1741(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_annotated_type_getAnnotationsByType)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1742(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_annotated_type_getAnnotations)((int64_t)(c->args[0])));
}
static int64_t w1743(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_annotated_type_getDeclaredAnnotationsByType)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1744(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_annotated_type_getType)((int64_t)(c->args[0])));
}
static int64_t w1745(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_annotated_type_isAnnotationPresent)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1746(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_annotated_wildcard_getLower)((int64_t)(c->args[0])));
}
static int64_t w1747(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_annotated_type_getOwner)((int64_t)(c->args[0])));
}
static int64_t w1748(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_annotated_wildcard_getUpper)((int64_t)(c->args[0])));
}
static int64_t w1749(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_annotated_type_getAnnotation)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1750(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_annotated_type_getAnnotations)((int64_t)(c->args[0])));
}
static int64_t w1751(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_annotated_type_getAnnotationsByType)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1752(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_annotated_type_getAnnotations)((int64_t)(c->args[0])));
}
static int64_t w1753(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_annotated_type_getDeclaredAnnotationsByType)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1754(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_annotated_type_getType)((int64_t)(c->args[0])));
}
static int64_t w1755(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_annotated_type_isAnnotationPresent)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1756(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int32_t))jc_reflect_array_get)((int64_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w1757(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_arraylength)((int64_t)(c->args[0])));
}
static int64_t w1758(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int32_t))jc_array_newInstance)((int64_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w1759(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t, int64_t))jc_reflect_array_set)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int64_t)(c->args[2]));
  return 0;
}
static int64_t w1760(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_member_getAnnotatedExceptionTypes)((int64_t)(c->args[0])));
}
static int64_t w1761(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_member_getAnnotatedParameterTypes)((int64_t)(c->args[0])));
}
static int64_t w1762(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_member_getAnnotatedReceiverType)((int64_t)(c->args[0])));
}
static int64_t w1763(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_member_getAnnotatedReturnType)((int64_t)(c->args[0])));
}
static int64_t w1764(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_member_getAnnotation)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1765(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_member_getAnnotations)((int64_t)(c->args[0])));
}
static int64_t w1766(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_member_getAnnotationsByType)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1767(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_member_getAnnotations)((int64_t)(c->args[0])));
}
static int64_t w1768(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_member_getDeclaredAnnotationsByType)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1769(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_member_class)((int64_t)(c->args[0])));
}
static int64_t w1770(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_member_getGenericExceptionTypes)((int64_t)(c->args[0])));
}
static int64_t w1771(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_member_getGenericParameterTypes)((int64_t)(c->args[0])));
}
static int64_t w1772(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_reflect_member_modifiers)((int64_t)(c->args[0])));
}
static int64_t w1773(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_reflect_member_name)((int64_t)(c->args[0])));
}
static int64_t w1774(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_reflect_member_param_count)((int64_t)(c->args[0])));
}
static int64_t w1775(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_reflect_member_params)((int64_t)(c->args[0])));
}
static int64_t w1776(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_generic_getTypeParameters)((int64_t)(c->args[0])));
}
static int64_t w1777(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_member_isAnnotationPresent)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1778(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_reflect_member_isSynthetic)((int64_t)(c->args[0])));
}
static int64_t w1779(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_reflect_member_isVarArgs)((int64_t)(c->args[0])));
}
static int64_t w1780(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, void *))jc_reflect_constructor_newInstance_caller)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (void *)(intptr_t)(c->caller_cls)));
}
static int64_t w1781(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_reflect_setAccessible)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return 0;
}
static int64_t w1782(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_member_getAnnotatedExceptionTypes)((int64_t)(c->args[0])));
}
static int64_t w1783(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_member_getAnnotatedParameterTypes)((int64_t)(c->args[0])));
}
static int64_t w1784(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_member_getAnnotatedReceiverType)((int64_t)(c->args[0])));
}
static int64_t w1785(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_member_getAnnotatedReturnType)((int64_t)(c->args[0])));
}
static int64_t w1786(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_member_getGenericExceptionTypes)((int64_t)(c->args[0])));
}
static int64_t w1787(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_member_getGenericParameterTypes)((int64_t)(c->args[0])));
}
static int64_t w1788(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_reflect_member_modifiers)((int64_t)(c->args[0])));
}
static int64_t w1789(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_reflect_member_name)((int64_t)(c->args[0])));
}
static int64_t w1790(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_reflect_member_getParameterAnnotations)((int64_t)(c->args[0])));
}
static int64_t w1791(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_reflect_member_param_count)((int64_t)(c->args[0])));
}
static int64_t w1792(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_reflect_member_params)((int64_t)(c->args[0])));
}
static int64_t w1793(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_reflect_member_getParameters)((int64_t)(c->args[0])));
}
static int64_t w1794(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_generic_getTypeParameters)((int64_t)(c->args[0])));
}
static int64_t w1795(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_reflect_member_isSynthetic)((int64_t)(c->args[0])));
}
static int64_t w1796(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_reflect_member_isVarArgs)((int64_t)(c->args[0])));
}
static int64_t w1797(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, void *))jc_reflect_field_get_caller)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (void *)(intptr_t)(c->caller_cls)));
}
static int64_t w1798(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_member_getAnnotatedType)((int64_t)(c->args[0])));
}
static int64_t w1799(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_member_getAnnotation)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1800(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_member_getAnnotations)((int64_t)(c->args[0])));
}
static int64_t w1801(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_member_getAnnotationsByType)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1802(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t, void *))jc_reflect_field_bool_caller)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (void *)(intptr_t)(c->caller_cls)));
}
static int64_t w1803(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_member_getAnnotations)((int64_t)(c->args[0])));
}
static int64_t w1804(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_member_getDeclaredAnnotationsByType)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1805(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_member_class)((int64_t)(c->args[0])));
}
static int64_t w1806(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_member_getGenericType)((int64_t)(c->args[0])));
}
static int64_t w1807(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t, void *))jc_reflect_field_int_caller)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (void *)(intptr_t)(c->caller_cls)));
}
static int64_t w1808(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, void *))jc_reflect_field_long_caller)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (void *)(intptr_t)(c->caller_cls)));
}
static int64_t w1809(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_reflect_member_modifiers)((int64_t)(c->args[0])));
}
static int64_t w1810(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_reflect_member_name)((int64_t)(c->args[0])));
}
static int64_t w1811(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_reflect_member_type)((int64_t)(c->args[0])));
}
static int64_t w1812(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_member_isAnnotationPresent)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1813(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_reflect_member_isEnumConstant)((int64_t)(c->args[0])));
}
static int64_t w1814(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_reflect_member_isSynthetic)((int64_t)(c->args[0])));
}
static int64_t w1815(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int64_t, void *))jc_reflect_field_set_caller)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2]), (void *)(intptr_t)(c->caller_cls));
  return 0;
}
static int64_t w1816(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_reflect_setAccessible)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return 0;
}
static int64_t w1817(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t, void *))jc_reflect_field_set_bool_caller)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2]), (void *)(intptr_t)(c->caller_cls));
  return 0;
}
static int64_t w1818(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t, void *))jc_reflect_field_set_int_caller)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2]), (void *)(intptr_t)(c->caller_cls));
  return 0;
}
static int64_t w1819(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int64_t, void *))jc_reflect_field_set_long_caller)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2]), (void *)(intptr_t)(c->caller_cls));
  return 0;
}
static int64_t w1820(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_type_equals)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1821(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_generic_array_getComponentType)((int64_t)(c->args[0])));
}
static int64_t w1822(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_type_getTypeName)((int64_t)(c->args[0])));
}
static int64_t w1823(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_type_hashCode)((int64_t)(c->args[0])));
}
static int64_t w1824(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_type_toString)((int64_t)(c->args[0])));
}
static int64_t w1825(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_generic_getTypeParameters)((int64_t)(c->args[0])));
}
static int64_t w1826(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_throwable_init_cause_only)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w1827(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int64_t))jc_throwable_init_cause)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2]));
  return 0;
}
static int64_t w1828(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_throwable_getCause)((int64_t)(c->args[0])));
}
static int64_t w1829(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_throwable_getCause)((int64_t)(c->args[0])));
}
static int64_t w1830(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_member_getAnnotatedExceptionTypes)((int64_t)(c->args[0])));
}
static int64_t w1831(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_member_getAnnotatedParameterTypes)((int64_t)(c->args[0])));
}
static int64_t w1832(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_member_getAnnotatedReceiverType)((int64_t)(c->args[0])));
}
static int64_t w1833(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_member_getAnnotatedReturnType)((int64_t)(c->args[0])));
}
static int64_t w1834(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_member_getAnnotation)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1835(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_member_getAnnotations)((int64_t)(c->args[0])));
}
static int64_t w1836(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_member_getAnnotationsByType)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1837(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_member_getAnnotations)((int64_t)(c->args[0])));
}
static int64_t w1838(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_member_getDeclaredAnnotationsByType)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1839(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_member_class)((int64_t)(c->args[0])));
}
static int64_t w1840(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_member_getGenericExceptionTypes)((int64_t)(c->args[0])));
}
static int64_t w1841(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_member_getGenericParameterTypes)((int64_t)(c->args[0])));
}
static int64_t w1842(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_member_getGenericReturnType)((int64_t)(c->args[0])));
}
static int64_t w1843(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_reflect_member_modifiers)((int64_t)(c->args[0])));
}
static int64_t w1844(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_reflect_member_name)((int64_t)(c->args[0])));
}
static int64_t w1845(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_reflect_member_param_count)((int64_t)(c->args[0])));
}
static int64_t w1846(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_reflect_member_params)((int64_t)(c->args[0])));
}
static int64_t w1847(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_reflect_member_type)((int64_t)(c->args[0])));
}
static int64_t w1848(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_generic_getTypeParameters)((int64_t)(c->args[0])));
}
static int64_t w1849(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int64_t, void *))jc_reflect_method_invoke_caller)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2]), (void *)(intptr_t)(c->caller_cls)));
}
static int64_t w1850(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_member_isAnnotationPresent)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1851(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_reflect_member_isBridge)((int64_t)(c->args[0])));
}
static int64_t w1852(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_reflect_member_isDefault)((int64_t)(c->args[0])));
}
static int64_t w1853(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_reflect_member_isSynthetic)((int64_t)(c->args[0])));
}
static int64_t w1854(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_reflect_member_isVarArgs)((int64_t)(c->args[0])));
}
static int64_t w1855(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_reflect_setAccessible)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return 0;
}
static int64_t w1856(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_modifier_isAbstract)((int32_t)(c->args[0])));
}
static int64_t w1857(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_modifier_isFinal)((int32_t)(c->args[0])));
}
static int64_t w1858(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_modifier_isInterface)((int32_t)(c->args[0])));
}
static int64_t w1859(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_modifier_isNative)((int32_t)(c->args[0])));
}
static int64_t w1860(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_modifier_isPrivate)((int32_t)(c->args[0])));
}
static int64_t w1861(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_modifier_isProtected)((int32_t)(c->args[0])));
}
static int64_t w1862(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_modifier_isPublic)((int32_t)(c->args[0])));
}
static int64_t w1863(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_modifier_isStatic)((int32_t)(c->args[0])));
}
static int64_t w1864(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_modifier_isSynchronized)((int32_t)(c->args[0])));
}
static int64_t w1865(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_modifier_isTransient)((int32_t)(c->args[0])));
}
static int64_t w1866(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t))jc_modifier_isVolatile)((int32_t)(c->args[0])));
}
static int64_t w2800(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int32_t))jc_modifier_toString)((int32_t)(c->args[0])));
}
static int64_t w1867(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_reflect_parameter_equals)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1868(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_reflect_parameter_getAnnotatedType)((int64_t)(c->args[0])));
}
static int64_t w1869(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_element_getAnnotation)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1870(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_element_getAnnotations)((int64_t)(c->args[0])));
}
static int64_t w1871(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_element_getAnnotationsByType)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1872(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_element_getDeclaredAnnotations)((int64_t)(c->args[0])));
}
static int64_t w1873(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_element_getDeclaredAnnotationsByType)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1874(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_reflect_parameter_getDeclaringExecutable)((int64_t)(c->args[0])));
}
static int64_t w1875(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_reflect_parameter_getModifiers)((int64_t)(c->args[0])));
}
static int64_t w1876(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_reflect_parameter_getName)((int64_t)(c->args[0])));
}
static int64_t w1877(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_reflect_parameter_getParameterizedType)((int64_t)(c->args[0])));
}
static int64_t w1878(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_reflect_parameter_getType)((int64_t)(c->args[0])));
}
static int64_t w1879(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_reflect_parameter_hashCode)((int64_t)(c->args[0])));
}
static int64_t w1880(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_element_isAnnotationPresent)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1881(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_reflect_parameter_isImplicit)((int64_t)(c->args[0])));
}
static int64_t w1882(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_reflect_parameter_isNamePresent)((int64_t)(c->args[0])));
}
static int64_t w1883(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_reflect_parameter_isSynthetic)((int64_t)(c->args[0])));
}
static int64_t w1884(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_reflect_parameter_isVarArgs)((int64_t)(c->args[0])));
}
static int64_t w1885(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_reflect_parameter_toString)((int64_t)(c->args[0])));
}
static int64_t w1886(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_type_equals)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1887(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_parameterized_getActualTypeArguments)((int64_t)(c->args[0])));
}
static int64_t w1888(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_parameterized_getOwnerType)((int64_t)(c->args[0])));
}
static int64_t w1889(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_parameterized_getRawType)((int64_t)(c->args[0])));
}
static int64_t w1890(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_type_getTypeName)((int64_t)(c->args[0])));
}
static int64_t w1891(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_type_hashCode)((int64_t)(c->args[0])));
}
static int64_t w1892(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_type_toString)((int64_t)(c->args[0])));
}
static int64_t w1893(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_proxy_get_handler)((int64_t)(c->args[0])));
}
static int64_t w1894(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_proxy_is_proxy)((int64_t)(c->args[0])));
}
static int64_t w1895(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int64_t))jc_proxy_new_instance)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2])));
}
static int64_t w1896(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_reflect_record_component_getAccessor)((int64_t)(c->args[0])));
}
static int64_t w1897(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_reflect_record_component_getAnnotatedType)((int64_t)(c->args[0])));
}
static int64_t w1898(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_element_getAnnotation)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1899(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_element_getAnnotations)((int64_t)(c->args[0])));
}
static int64_t w1900(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_element_getAnnotationsByType)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1901(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_element_getDeclaredAnnotations)((int64_t)(c->args[0])));
}
static int64_t w1902(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_element_getDeclaredAnnotationsByType)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1903(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_reflect_record_component_getDeclaringRecord)((int64_t)(c->args[0])));
}
static int64_t w1904(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_reflect_record_component_getGenericSignature)((int64_t)(c->args[0])));
}
static int64_t w1905(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_reflect_record_component_getGenericType)((int64_t)(c->args[0])));
}
static int64_t w1906(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_reflect_record_component_getName)((int64_t)(c->args[0])));
}
static int64_t w1907(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_reflect_record_component_getType)((int64_t)(c->args[0])));
}
static int64_t w1908(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_element_isAnnotationPresent)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1909(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_reflect_record_component_toString)((int64_t)(c->args[0])));
}
static int64_t w1910(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_type_equals)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1911(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_type_getTypeName)((int64_t)(c->args[0])));
}
static int64_t w1912(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_type_hashCode)((int64_t)(c->args[0])));
}
static int64_t w1913(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_type_toString)((int64_t)(c->args[0])));
}
static int64_t w1914(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_type_equals)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1915(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_typevar_getAnnotatedBounds)((int64_t)(c->args[0])));
}
static int64_t w1916(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_typevar_getBounds)((int64_t)(c->args[0])));
}
static int64_t w1917(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_typevar_getGenericDeclaration)((int64_t)(c->args[0])));
}
static int64_t w1918(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_typevar_getName)((int64_t)(c->args[0])));
}
static int64_t w1919(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_type_getTypeName)((int64_t)(c->args[0])));
}
static int64_t w1920(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_type_hashCode)((int64_t)(c->args[0])));
}
static int64_t w1921(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_type_toString)((int64_t)(c->args[0])));
}
static int64_t w1922(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_type_equals)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1923(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_wildcard_getLowerBounds)((int64_t)(c->args[0])));
}
static int64_t w1924(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_type_getTypeName)((int64_t)(c->args[0])));
}
static int64_t w1925(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_wildcard_getUpperBounds)((int64_t)(c->args[0])));
}
static int64_t w1926(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_type_hashCode)((int64_t)(c->args[0])));
}
static int64_t w1927(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_type_toString)((int64_t)(c->args[0])));
}
static int64_t w1928(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_bigdec_init_double)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w1929(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_bigdec_set_long)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w1930(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_bigdec_set_long)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w1931(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_bigdec_init)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w1932(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int64_t))jc_bigdec_init_mc)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2]));
  return 0;
}
static int64_t w1933(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_bigdec_init_bigint)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w1934(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t))jc_bigdec_init_bigint_scale)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2]));
  return 0;
}
static int64_t w1935(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t, int64_t))jc_bigdec_init_bigint_scale_mc)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2]), (int64_t)(c->args[3]));
  return 0;
}
static int64_t w1936(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_bigdec_abs)((int64_t)(c->args[0])));
}
static int64_t w1937(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_bigdec_abs_mc)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1938(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_bigdec_add)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1939(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int64_t))jc_bigdec_add_mc)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2])));
}
static int64_t w1940(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_bigdec_byteValue)((int64_t)(c->args[0])));
}
static int64_t w1941(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_bigdec_byteValueExact)((int64_t)(c->args[0])));
}
static int64_t w1942(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_bigdec_compareTo)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1943(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_bigdec_divide_exact)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1944(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int32_t, int32_t))jc_bigdec_divide)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2]), (int32_t)(c->args[3])));
}
static int64_t w1945(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int32_t, int64_t))jc_bigdec_divide_rm_scale)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2]), (int64_t)(c->args[3])));
}
static int64_t w1946(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int64_t))jc_bigdec_divide_mc)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2])));
}
static int64_t w1947(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int64_t))jc_bigdec_divide_rm)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2])));
}
static int64_t w1948(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_bigdec_divideAndRemainder)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1949(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int64_t))jc_bigdec_divideAndRemainder_mc)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2])));
}
static int64_t w1950(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_bigdec_divideToIntegralValue)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1951(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int64_t))jc_bigdec_divideToIntegralValue_mc)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2])));
}
static int64_t w1952(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_bigdec_doubleValue)((int64_t)(c->args[0])));
}
static int64_t w1953(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_bigdec_equals)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1954(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_bigdec_floatValue)((int64_t)(c->args[0])));
}
static int64_t w1955(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_bigdec_hashCode)((int64_t)(c->args[0])));
}
static int64_t w1956(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_bigdec_intValue)((int64_t)(c->args[0])));
}
static int64_t w1957(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_bigdec_intValueExact)((int64_t)(c->args[0])));
}
static int64_t w1958(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_bigdec_longValue)((int64_t)(c->args[0])));
}
static int64_t w1959(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_bigdec_longValueExact)((int64_t)(c->args[0])));
}
static int64_t w1960(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_bigdec_max)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1961(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_bigdec_min)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1962(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int32_t))jc_bigdec_movePointLeft)((int64_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w1963(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int32_t))jc_bigdec_movePointRight)((int64_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w1964(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_bigdec_multiply)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1965(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int64_t))jc_bigdec_multiply_mc)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2])));
}
static int64_t w1966(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_bigdec_negate)((int64_t)(c->args[0])));
}
static int64_t w1967(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_bigdec_negate_mc)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1968(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_bigdec_plus)((int64_t)(c->args[0])));
}
static int64_t w1969(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_bigdec_plus_mc)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1970(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int32_t))jc_bigdec_pow)((int64_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w1971(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int32_t, int64_t))jc_bigdec_pow_mc)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int64_t)(c->args[2])));
}
static int64_t w1972(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_bigdec_precision)((int64_t)(c->args[0])));
}
static int64_t w1973(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_bigdec_remainder)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1974(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int64_t))jc_bigdec_remainder_mc)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2])));
}
static int64_t w1975(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_bigdec_round)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1976(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_bigdec_scale)((int64_t)(c->args[0])));
}
static int64_t w1977(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int32_t))jc_bigdec_scaleByPowerOfTen)((int64_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w1978(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int32_t))jc_bigdec_setScale)((int64_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w1979(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int32_t, int32_t))jc_bigdec_setScale_mode)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(c->args[2])));
}
static int64_t w1980(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int32_t, int64_t))jc_bigdec_setScale_rm)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int64_t)(c->args[2])));
}
static int64_t w1981(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_bigdec_shortValue)((int64_t)(c->args[0])));
}
static int64_t w1982(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_bigdec_shortValueExact)((int64_t)(c->args[0])));
}
static int64_t w1983(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_bigdec_signum)((int64_t)(c->args[0])));
}
static int64_t w1984(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_bigdec_sqrt)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1985(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_bigdec_stripTrailingZeros)((int64_t)(c->args[0])));
}
static int64_t w1986(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_bigdec_subtract)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w1987(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int64_t))jc_bigdec_subtract_mc)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2])));
}
static int64_t w1988(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_bigdec_toBigInteger)((int64_t)(c->args[0])));
}
static int64_t w1989(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_bigdec_toBigIntegerExact)((int64_t)(c->args[0])));
}
static int64_t w1990(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_bigdec_toEngineeringString)((int64_t)(c->args[0])));
}
static int64_t w1991(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_bigdec_toPlainString)((int64_t)(c->args[0])));
}
static int64_t w1992(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_bigdec_toString)((int64_t)(c->args[0])));
}
static int64_t w1993(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_bigdec_ulp)((int64_t)(c->args[0])));
}
static int64_t w1994(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_bigdec_unscaledValue)((int64_t)(c->args[0])));
}
static int64_t w1995(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_bigdec_valueOf_double)((int64_t)(c->args[0])));
}
static int64_t w1996(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_bigdec_valueOf)((int64_t)(c->args[0])));
}
static int64_t w1997(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int32_t))jc_bigdec_valueOf_scale)((int64_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w1998(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t, int64_t))jc_bigint_init_sign_bytes)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int64_t)(c->args[2]));
  return 0;
}
static int64_t w1999(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_bigint_init)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w2000(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t))jc_bigint_init_radix)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2]));
  return 0;
}
static int64_t w2001(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_bigint_init_bytes)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w2002(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_bigint_abs)((int64_t)(c->args[0])));
}
static int64_t w2003(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_bigint_add)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2004(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_bigint_and)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2005(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_bigint_andNot)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2006(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_bigint_bitCount)((int64_t)(c->args[0])));
}
static int64_t w2007(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_bigint_bitLength)((int64_t)(c->args[0])));
}
static int64_t w2008(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_bigint_byteValue)((int64_t)(c->args[0])));
}
static int64_t w2009(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_bigint_byteValueExact)((int64_t)(c->args[0])));
}
static int64_t w2010(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int32_t))jc_bigint_clearBit)((int64_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w2011(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_bigint_compareTo)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2012(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_bigint_divide)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2013(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_bigint_divideAndRemainder)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2014(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_bigint_doubleValue)((int64_t)(c->args[0])));
}
static int64_t w2015(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_bigint_equals)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2016(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int32_t))jc_bigint_flipBit)((int64_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w2017(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_bigint_floatValue)((int64_t)(c->args[0])));
}
static int64_t w2018(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_bigint_gcd)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2019(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_bigint_getLowestSetBit)((int64_t)(c->args[0])));
}
static int64_t w2020(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_bigint_hashCode)((int64_t)(c->args[0])));
}
static int64_t w2021(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_bigint_intValue)((int64_t)(c->args[0])));
}
static int64_t w2022(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_bigint_intValueExact)((int64_t)(c->args[0])));
}
static int64_t w2023(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_bigint_longValue)((int64_t)(c->args[0])));
}
static int64_t w2024(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_bigint_longValueExact)((int64_t)(c->args[0])));
}
static int64_t w2025(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_bigint_max)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2026(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_bigint_min)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2027(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_bigint_mod)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2028(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_bigint_modInverse)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2029(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int64_t))jc_bigint_modPow)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2])));
}
static int64_t w2030(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_bigint_multiply)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2031(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_bigint_negate)((int64_t)(c->args[0])));
}
static int64_t w2032(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_bigint_not)((int64_t)(c->args[0])));
}
static int64_t w2033(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_bigint_or)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2034(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int32_t))jc_bigint_pow)((int64_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w2035(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_bigint_remainder)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2036(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int32_t))jc_bigint_setBit)((int64_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w2037(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int32_t))jc_bigint_shiftLeft)((int64_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w2038(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int32_t))jc_bigint_shiftRight)((int64_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w2039(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_bigint_shortValue)((int64_t)(c->args[0])));
}
static int64_t w2040(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_bigint_shortValueExact)((int64_t)(c->args[0])));
}
static int64_t w2041(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_bigint_signum)((int64_t)(c->args[0])));
}
static int64_t w2042(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_bigint_subtract)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2043(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int32_t))jc_bigint_testBit)((int64_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w2044(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_bigint_toByteArray)((int64_t)(c->args[0])));
}
static int64_t w2045(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_bigint_toString)((int64_t)(c->args[0])));
}
static int64_t w2046(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int32_t))jc_bigint_toString_radix)((int64_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w2047(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_bigint_valueOf)((int64_t)(c->args[0])));
}
static int64_t w2048(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_bigint_xor)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2049(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_mathcontext_init_int)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return 0;
}
static int64_t w2050(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t, int64_t))jc_mathcontext_init_rm)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int64_t)(c->args[2]));
  return 0;
}
static int64_t w2051(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_mathcontext_init_str)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w2052(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_mathcontext_equals)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2053(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_mathcontext_getPrecision)((int64_t)(c->args[0])));
}
static int64_t w2054(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mathcontext_getRoundingMode)((int64_t)(c->args[0])));
}
static int64_t w2055(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_mathcontext_hashCode)((int64_t)(c->args[0])));
}
static int64_t w2056(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_mathcontext_toString)((int64_t)(c->args[0])));
}
static int64_t w2057(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_roundingmode_name)((int64_t)(c->args[0])));
}
static int64_t w2058(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_roundingmode_ordinal)((int64_t)(c->args[0])));
}
static int64_t w2059(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_roundingmode_toString)((int64_t)(c->args[0])));
}
static int64_t w2060(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_roundingmode_valueOf)((int64_t)(c->args[0])));
}
static int64_t w2061(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(void))jc_roundingmode_values)());
}
static int64_t w2062(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_list_init)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w2063(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_list_init_cap)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return 0;
}
static int64_t w2064(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_list_init_coll)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w2065(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t, int64_t))jc_list_add_at)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int64_t)(c->args[2]));
  return 0;
}
static int64_t w2066(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_list_add)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2067(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_coll_addAll)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2068(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_list_clear)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w2069(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_list_contains)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2070(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_coll_containsAll)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2071(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_list_ensure)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return 0;
}
static int64_t w2072(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_list_equals)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2073(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int32_t))jc_list_get)((int64_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w2074(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_list_hashCode)((int64_t)(c->args[0])));
}
static int64_t w2075(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_list_index_of)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2076(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_list_isEmpty)((int64_t)(c->args[0])));
}
static int64_t w2077(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_list_iterator)((int64_t)(c->args[0])));
}
static int64_t w2078(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_list_last_index_of)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2079(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_stream_source_parallel)((int64_t)(c->args[0])));
}
static int64_t w2080(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int32_t))jc_list_remove_at)((int64_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w2081(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_list_remove_obj)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2082(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_coll_removeAll)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2083(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_coll_retainAll)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2084(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int32_t, int64_t))jc_list_set)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int64_t)(c->args[2])));
}
static int64_t w2085(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_list_size)((int64_t)(c->args[0])));
}
static int64_t w2086(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_stream_source)((int64_t)(c->args[0])));
}
static int64_t w2087(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_list_to_array)((int64_t)(c->args[0]), (int64_t)(0)));
}
static int64_t w2088(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_list_to_array)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2089(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_list_to_string)((int64_t)(c->args[0])));
}
static int64_t w2090(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_arrays_as_list)((int64_t)(c->args[0])));
}
static int64_t w2091(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t, int64_t, int32_t))jc_arrays_binary_search_all)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(0), (int32_t)(0)));
}
static int64_t w2092(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int32_t, int32_t, int64_t, int64_t, int32_t))jc_arrays_binary_search)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(c->args[2]), (int64_t)(c->args[3]), (int64_t)(0), (int32_t)(0)));
}
static int64_t w2093(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t, int64_t, int32_t))jc_arrays_binary_search_all)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(0), (int32_t)(1)));
}
static int64_t w2094(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int32_t, int32_t, int64_t, int64_t, int32_t))jc_arrays_binary_search)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(c->args[2]), (int64_t)(c->args[3]), (int64_t)(0), (int32_t)(1)));
}
static int64_t w2095(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t, int64_t, int32_t))jc_arrays_binary_search_all)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(0), (int32_t)(7)));
}
static int64_t w2096(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int32_t, int32_t, int64_t, int64_t, int32_t))jc_arrays_binary_search)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(c->args[2]), (int64_t)(c->args[3]), (int64_t)(0), (int32_t)(7)));
}
static int64_t w2097(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t, int64_t, int32_t))jc_arrays_binary_search_all)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(0), (int32_t)(6)));
}
static int64_t w2098(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int32_t, int32_t, int64_t, int64_t, int32_t))jc_arrays_binary_search)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(c->args[2]), (int64_t)(c->args[3]), (int64_t)(0), (int32_t)(6)));
}
static int64_t w2099(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t, int64_t, int32_t))jc_arrays_binary_search_all)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(0), (int32_t)(3)));
}
static int64_t w2100(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int32_t, int32_t, int64_t, int64_t, int32_t))jc_arrays_binary_search)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(c->args[2]), (int64_t)(c->args[3]), (int64_t)(0), (int32_t)(3)));
}
static int64_t w2101(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int32_t, int32_t, int64_t, int64_t, int32_t))jc_arrays_binary_search)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(c->args[2]), (int64_t)(c->args[3]), (int64_t)(0), (int32_t)(4)));
}
static int64_t w2102(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t, int64_t, int32_t))jc_arrays_binary_search_all)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(0), (int32_t)(4)));
}
static int64_t w2103(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int32_t, int32_t, int64_t, int64_t, int32_t))jc_arrays_binary_search)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(c->args[2]), (int64_t)(c->args[3]), (int64_t)(0), (int32_t)(5)));
}
static int64_t w2104(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int32_t, int32_t, int64_t, int64_t, int32_t))jc_arrays_binary_search)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(c->args[2]), (int64_t)(c->args[3]), (int64_t)(c->args[4]), (int32_t)(5)));
}
static int64_t w2105(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t, int64_t, int32_t))jc_arrays_binary_search_all)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(0), (int32_t)(5)));
}
static int64_t w2106(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t, int64_t, int32_t))jc_arrays_binary_search_all)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2]), (int32_t)(5)));
}
static int64_t w2107(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int32_t, int32_t, int64_t, int64_t, int32_t))jc_arrays_binary_search)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(c->args[2]), (int64_t)(c->args[3]), (int64_t)(0), (int32_t)(2)));
}
static int64_t w2108(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t, int64_t, int32_t))jc_arrays_binary_search_all)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(0), (int32_t)(2)));
}
static int64_t w2109(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int32_t))jc_arrays_copy_of)((int64_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w2110(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int32_t))jc_arrays_copy_of)((int64_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w2111(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int32_t))jc_arrays_copy_of)((int64_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w2112(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int32_t))jc_arrays_copy_of)((int64_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w2113(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int32_t))jc_arrays_copy_of)((int64_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w2114(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int32_t))jc_arrays_copy_of)((int64_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w2115(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int32_t))jc_arrays_copy_of)((int64_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w2116(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int32_t))jc_arrays_copy_of)((int64_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w2117(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int32_t))jc_arrays_copy_of)((int64_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w2118(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int32_t, int32_t))jc_arrays_copy_of_range)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(c->args[2])));
}
static int64_t w2119(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int32_t, int32_t))jc_arrays_copy_of_range)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(c->args[2])));
}
static int64_t w2120(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int32_t, int32_t))jc_arrays_copy_of_range)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(c->args[2])));
}
static int64_t w2121(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int32_t, int32_t))jc_arrays_copy_of_range)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(c->args[2])));
}
static int64_t w2122(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int32_t, int32_t))jc_arrays_copy_of_range)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(c->args[2])));
}
static int64_t w2123(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int32_t, int32_t))jc_arrays_copy_of_range)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(c->args[2])));
}
static int64_t w2124(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int32_t, int32_t))jc_arrays_copy_of_range)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(c->args[2])));
}
static int64_t w2125(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int32_t, int32_t))jc_arrays_copy_of_range)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(c->args[2])));
}
static int64_t w2126(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int32_t, int32_t))jc_arrays_copy_of_range)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(c->args[2])));
}
static int64_t w2127(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_arrays_deep_equals)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2128(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_arrays_deep_to_string)((int64_t)(c->args[0])));
}
static int64_t w2129(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t, int32_t))jc_arrays_equals)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(0)));
}
static int64_t w2130(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t, int32_t))jc_arrays_equals)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(1)));
}
static int64_t w2131(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t, int32_t))jc_arrays_equals)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(7)));
}
static int64_t w2132(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t, int32_t))jc_arrays_equals)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(6)));
}
static int64_t w2133(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t, int32_t))jc_arrays_equals)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(3)));
}
static int64_t w2134(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t, int32_t))jc_arrays_equals)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(4)));
}
static int64_t w2135(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t, int32_t))jc_arrays_equals)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(5)));
}
static int64_t w2136(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t, int32_t))jc_arrays_equals)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(2)));
}
static int64_t w2137(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t, int32_t))jc_arrays_equals)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(8)));
}
static int64_t w2138(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t, int32_t))jc_arrays_fill)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(0));
  return 0;
}
static int64_t w2139(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t, int32_t, int32_t, int32_t))jc_arrays_fill_range)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(c->args[2]), (int32_t)(c->args[3]), (int32_t)(0));
  return 0;
}
static int64_t w2140(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t, int32_t))jc_arrays_fill)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(1));
  return 0;
}
static int64_t w2141(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t, int32_t, int32_t, int32_t))jc_arrays_fill_range)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(c->args[2]), (int32_t)(c->args[3]), (int32_t)(1));
  return 0;
}
static int64_t w2142(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t))jc_arrays_fill)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(7));
  return 0;
}
static int64_t w2143(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t, int32_t, int64_t, int32_t))jc_arrays_fill_range)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(c->args[2]), (int64_t)(c->args[3]), (int32_t)(7));
  return 0;
}
static int64_t w2144(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t))jc_arrays_fill)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(6));
  return 0;
}
static int64_t w2145(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t, int32_t, int64_t, int32_t))jc_arrays_fill_range)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(c->args[2]), (int64_t)(c->args[3]), (int32_t)(6));
  return 0;
}
static int64_t w2146(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t, int32_t))jc_arrays_fill)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(3));
  return 0;
}
static int64_t w2147(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t, int32_t, int32_t, int32_t))jc_arrays_fill_range)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(c->args[2]), (int32_t)(c->args[3]), (int32_t)(3));
  return 0;
}
static int64_t w2148(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t, int32_t, int64_t, int32_t))jc_arrays_fill_range)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(c->args[2]), (int64_t)(c->args[3]), (int32_t)(4));
  return 0;
}
static int64_t w2149(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t))jc_arrays_fill)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(4));
  return 0;
}
static int64_t w2150(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t, int32_t, int64_t, int32_t))jc_arrays_fill_range)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(c->args[2]), (int64_t)(c->args[3]), (int32_t)(5));
  return 0;
}
static int64_t w2151(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t))jc_arrays_fill)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(5));
  return 0;
}
static int64_t w2152(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t, int32_t, int32_t, int32_t))jc_arrays_fill_range)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(c->args[2]), (int32_t)(c->args[3]), (int32_t)(2));
  return 0;
}
static int64_t w2153(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t, int32_t))jc_arrays_fill)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(2));
  return 0;
}
static int64_t w2154(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t, int32_t, int32_t, int32_t))jc_arrays_fill_range)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(c->args[2]), (int32_t)(c->args[3]), (int32_t)(8));
  return 0;
}
static int64_t w2155(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t, int32_t))jc_arrays_fill)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(8));
  return 0;
}
static int64_t w2156(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int32_t))jc_arrays_hashCode)((int64_t)(c->args[0]), (int32_t)(0)));
}
static int64_t w2157(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int32_t))jc_arrays_hashCode)((int64_t)(c->args[0]), (int32_t)(1)));
}
static int64_t w2158(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int32_t))jc_arrays_hashCode)((int64_t)(c->args[0]), (int32_t)(7)));
}
static int64_t w2159(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int32_t))jc_arrays_hashCode)((int64_t)(c->args[0]), (int32_t)(6)));
}
static int64_t w2160(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int32_t))jc_arrays_hashCode)((int64_t)(c->args[0]), (int32_t)(3)));
}
static int64_t w2161(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int32_t))jc_arrays_hashCode)((int64_t)(c->args[0]), (int32_t)(4)));
}
static int64_t w2162(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int32_t))jc_arrays_hashCode)((int64_t)(c->args[0]), (int32_t)(5)));
}
static int64_t w2163(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int32_t))jc_arrays_hashCode)((int64_t)(c->args[0]), (int32_t)(2)));
}
static int64_t w2164(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int32_t))jc_arrays_hashCode)((int64_t)(c->args[0]), (int32_t)(8)));
}
static int64_t w2165(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_arrays_sort_byte)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w2166(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t, int32_t, int32_t))jc_arrays_sort_range)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(c->args[2]), (int32_t)(0));
  return 0;
}
static int64_t w2167(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_arrays_sort_char)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w2168(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t, int32_t, int32_t))jc_arrays_sort_range)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(c->args[2]), (int32_t)(1));
  return 0;
}
static int64_t w2169(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_arrays_sort_double)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w2170(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t, int32_t, int32_t))jc_arrays_sort_range)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(c->args[2]), (int32_t)(7));
  return 0;
}
static int64_t w2171(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_arrays_sort_float)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w2172(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t, int32_t, int32_t))jc_arrays_sort_range)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(c->args[2]), (int32_t)(6));
  return 0;
}
static int64_t w2173(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_arrays_sort_int)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w2174(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t, int32_t, int32_t))jc_arrays_sort_range)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(c->args[2]), (int32_t)(3));
  return 0;
}
static int64_t w2175(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_arrays_sort_long)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w2176(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t, int32_t, int32_t))jc_arrays_sort_range)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(c->args[2]), (int32_t)(4));
  return 0;
}
static int64_t w2177(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, void *))jc_arrays_sort_obj_all)((int64_t)(c->args[0]), (void *)(intptr_t)(jc_class_for_name("java/lang/Comparable")));
  return 0;
}
static int64_t w2178(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t, int32_t, void *))jc_arrays_sort_obj)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(c->args[2]), (void *)(intptr_t)(jc_class_for_name("java/lang/Comparable")));
  return 0;
}
static int64_t w2179(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t, int32_t, int64_t))jc_arrays_sort_obj_cmp)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(c->args[2]), (int64_t)(c->args[3]));
  return 0;
}
static int64_t w2180(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_arrays_sort_obj_cmp_all)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w2181(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_arrays_sort_short)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w2182(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t, int32_t, int32_t))jc_arrays_sort_range)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(c->args[2]), (int32_t)(2));
  return 0;
}
static int64_t w2183(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_intstream_of_array)((int64_t)(c->args[0])));
}
static int64_t w2184(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_stream_of_array)((int64_t)(c->args[0])));
}
static int64_t w2185(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_arrays_to_string_byte)((int64_t)(c->args[0])));
}
static int64_t w2186(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_arrays_to_string_char)((int64_t)(c->args[0])));
}
static int64_t w2187(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_arrays_to_string_double)((int64_t)(c->args[0])));
}
static int64_t w2188(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_arrays_to_string_float)((int64_t)(c->args[0])));
}
static int64_t w2189(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_arrays_to_string_int)((int64_t)(c->args[0])));
}
static int64_t w2190(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_arrays_to_string_long)((int64_t)(c->args[0])));
}
static int64_t w2191(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_arrays_to_string_obj)((int64_t)(c->args[0])));
}
static int64_t w2192(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_arrays_to_string_short)((int64_t)(c->args[0])));
}
static int64_t w2193(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_arrays_to_string_boolean)((int64_t)(c->args[0])));
}
static int64_t w2194(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int32_t))jc_base64_decoder)((int32_t)(0)));
}
static int64_t w2195(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int32_t))jc_base64_encoder)((int32_t)(0)));
}
static int64_t w2196(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int32_t))jc_base64_decoder)((int32_t)(1)));
}
static int64_t w2197(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int32_t))jc_base64_encoder)((int32_t)(1)));
}
static int64_t w2198(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_coll_add)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2199(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_coll_addAll)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2200(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_coll_clear)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w2201(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_coll_contains)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2202(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_coll_containsAll)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2203(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_set_equals)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2204(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_set_hashCode)((int64_t)(c->args[0])));
}
static int64_t w2205(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_coll_isEmpty)((int64_t)(c->args[0])));
}
static int64_t w2206(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_coll_iterator)((int64_t)(c->args[0])));
}
static int64_t w2207(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_coll_add)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2208(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_stream_source_parallel)((int64_t)(c->args[0])));
}
static int64_t w2209(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_coll_remove_obj)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2210(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_coll_removeAll)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2211(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_coll_retainAll)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2212(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_coll_size)((int64_t)(c->args[0])));
}
static int64_t w2213(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_stream_source)((int64_t)(c->args[0])));
}
static int64_t w2214(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_coll_to_array)((int64_t)(c->args[0]), (int64_t)(0)));
}
static int64_t w2215(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_coll_to_array)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2216(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_coll_to_string)((int64_t)(c->args[0])));
}
static int64_t w2217(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_collections_addAll)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2218(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_collections_copy)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w2219(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(void))jc_collections_empty_iterator)());
}
static int64_t w2220(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(void))jc_collections_empty_list)());
}
static int64_t w2221(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(void))jc_collections_empty_map)());
}
static int64_t w2222(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(void))jc_collections_empty_set)());
}
static int64_t w2223(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_collections_fill)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w2224(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_collections_frequency)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2225(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_collections_list_enum)((int64_t)(c->args[0])));
}
static int64_t w2226(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_collections_max)((int64_t)(c->args[0])));
}
static int64_t w2227(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_collections_max_cmp)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2228(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_collections_min)((int64_t)(c->args[0])));
}
static int64_t w2229(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_collections_min_cmp)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2230(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int32_t, int64_t))jc_collections_nCopies)((int32_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2231(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_collections_newSetFromMap)((int64_t)(c->args[0])));
}
static int64_t w2232(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_collections_reverse)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w2233(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_collections_singleton_set)((int64_t)(c->args[0])));
}
static int64_t w2234(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_collections_singleton_list)((int64_t)(c->args[0])));
}
static int64_t w2235(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_collections_singleton_map)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2236(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_collections_sort)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w2237(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_collections_sort_cmp)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w2238(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t, int32_t))jc_collections_swap)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(c->args[2]));
  return 0;
}
static int64_t w2239(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int32_t))jc_collections_synchronized_collection)((int64_t)(c->args[0]), (int32_t)(0)));
}
static int64_t w2240(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_collections_synchronized_list)((int64_t)(c->args[0])));
}
static int64_t w2241(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_collections_synchronized_map)((int64_t)(c->args[0])));
}
static int64_t w2242(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_collections_synchronized_navigable_map)((int64_t)(c->args[0])));
}
static int64_t w2243(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_collections_synchronized_navigable_set)((int64_t)(c->args[0])));
}
static int64_t w2244(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_collections_synchronized_set)((int64_t)(c->args[0])));
}
static int64_t w2245(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_collections_synchronized_sorted_map)((int64_t)(c->args[0])));
}
static int64_t w2246(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_collections_synchronized_sorted_set)((int64_t)(c->args[0])));
}
static int64_t w2247(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int32_t))jc_collections_unmodifiable_collection)((int64_t)(c->args[0]), (int32_t)(0)));
}
static int64_t w2248(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_collections_unmodifiable_list)((int64_t)(c->args[0])));
}
static int64_t w2249(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_collections_unmodifiable_map)((int64_t)(c->args[0])));
}
static int64_t w2250(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_collections_unmodifiable_navigable_map)((int64_t)(c->args[0])));
}
static int64_t w2251(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_collections_unmodifiable_navigable_set)((int64_t)(c->args[0])));
}
static int64_t w2252(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_collections_unmodifiable_set)((int64_t)(c->args[0])));
}
static int64_t w2253(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_collections_unmodifiable_sorted_map)((int64_t)(c->args[0])));
}
static int64_t w2254(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_collections_unmodifiable_sorted_set)((int64_t)(c->args[0])));
}
static int64_t w2255(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_comparator_comparing)((int64_t)(c->args[0])));
}
static int64_t w2256(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_comparator_comparing_cmp)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2257(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_comparator_comparing_int)((int64_t)(c->args[0])));
}
static int64_t w2258(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(void))jc_comparator_natural)());
}
static int64_t w2259(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_comparator_nulls_first)((int64_t)(c->args[0])));
}
static int64_t w2260(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_comparator_nulls_last)((int64_t)(c->args[0])));
}
static int64_t w2261(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(void))jc_comparator_reverse)());
}
static int64_t w2262(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_comparator_reversed_cmp)((int64_t)(c->args[0])));
}
static int64_t w2263(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_comparator_then_comparing_comparator)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2264(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_comparator_then_comparing)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2265(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int64_t))jc_comparator_then_comparing_cmp)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2])));
}
static int64_t w2266(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_comparator_then_comparing_int)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2267(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_date_init)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w2268(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_date_init_long)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w2269(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_date_after)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2270(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_date_before)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2271(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_date_compareTo)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2272(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_date_equals)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2273(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_date_getTime)((int64_t)(c->args[0])));
}
static int64_t w2274(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_date_hashCode)((int64_t)(c->args[0])));
}
static int64_t w2275(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_date_setTime)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w2276(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_date_toString)((int64_t)(c->args[0])));
}
static int64_t w2277(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_map_init)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w2278(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_map_init_cap)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return 0;
}
static int64_t w2279(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t, int64_t))jc_map_init_cap_f)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int64_t)(c->args[2]));
  return 0;
}
static int64_t w2280(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t))jc_map_init_copy_flags)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(0));
  return 0;
}
static int64_t w2281(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_map_clear)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w2282(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_map_clone)((int64_t)(c->args[0])));
}
static int64_t w2283(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int64_t))jc_map_compute)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2])));
}
static int64_t w2284(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int64_t))jc_map_computeIfAbsent)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2])));
}
static int64_t w2285(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int64_t))jc_map_computeIfPresent)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2])));
}
static int64_t w2286(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_map_contains)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2287(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_map_contains_value)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2288(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_map_entrySet)((int64_t)(c->args[0])));
}
static int64_t w2289(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_map_equals)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2290(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_map_forEach)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w2291(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_map_get)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2292(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int64_t))jc_map_get_or)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2])));
}
static int64_t w2293(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_map_hashCode)((int64_t)(c->args[0])));
}
static int64_t w2294(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_map_isEmpty)((int64_t)(c->args[0])));
}
static int64_t w2295(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_map_keySet)((int64_t)(c->args[0])));
}
static int64_t w2296(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int64_t, int64_t))jc_map_merge)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2]), (int64_t)(c->args[3])));
}
static int64_t w2297(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int64_t))jc_map_put)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2])));
}
static int64_t w2298(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_map_put_all)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w2299(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int64_t))jc_map_putIfAbsent)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2])));
}
static int64_t w2300(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_map_remove)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2301(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t, int64_t))jc_map_remove_kv)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2])));
}
static int64_t w2302(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int64_t))jc_map_replace)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2])));
}
static int64_t w2303(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t, int64_t, int64_t))jc_map_replace_kvv)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2]), (int64_t)(c->args[3])));
}
static int64_t w2304(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_map_replaceAll)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w2305(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_map_search)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2306(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_map_size)((int64_t)(c->args[0])));
}
static int64_t w2307(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_map_to_string)((int64_t)(c->args[0])));
}
static int64_t w2308(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_map_values)((int64_t)(c->args[0])));
}
static int64_t w2309(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_hashset_init)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w2310(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_hashset_init_cap)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return 0;
}
static int64_t w2311(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_hashset_init_coll)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w2312(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_set_add)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2313(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_coll_addAll)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2314(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_set_clear)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w2315(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_set_contains)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2316(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_coll_containsAll)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2317(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_set_equals)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2318(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_set_hashCode)((int64_t)(c->args[0])));
}
static int64_t w2319(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_set_isEmpty)((int64_t)(c->args[0])));
}
static int64_t w2320(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_set_iterator)((int64_t)(c->args[0])));
}
static int64_t w2321(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_set_remove)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2322(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_coll_removeAll)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2323(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_coll_retainAll)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2324(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_set_size)((int64_t)(c->args[0])));
}
static int64_t w2325(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_set_to_string)((int64_t)(c->args[0])));
}
static int64_t w2326(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_iter_hasNext)((int64_t)(c->args[0])));
}
static int64_t w2327(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_iter_next)((int64_t)(c->args[0])));
}
static int64_t w2328(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_iter_remove)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w2329(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_map_init)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w2330(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_map_init_cap)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return 0;
}
static int64_t w2331(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t, int64_t))jc_map_init_cap_f)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int64_t)(c->args[2]));
  return 0;
}
static int64_t w2332(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t, int64_t, int32_t))jc_map_init_access_f)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int64_t)(c->args[2]), (int32_t)(c->args[3]));
  return 0;
}
static int64_t w2333(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int32_t))jc_map_init_copy_flags)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(0));
  return 0;
}
static int64_t w2334(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_map_clear)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w2335(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_map_clone)((int64_t)(c->args[0])));
}
static int64_t w2336(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int64_t))jc_map_compute)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2])));
}
static int64_t w2337(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int64_t))jc_map_computeIfAbsent)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2])));
}
static int64_t w2338(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int64_t))jc_map_computeIfPresent)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2])));
}
static int64_t w2339(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_map_contains)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2340(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_map_contains_value)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2341(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_map_entrySet)((int64_t)(c->args[0])));
}
static int64_t w2342(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_map_equals)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2343(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_map_forEach)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w2344(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_map_get)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2345(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int64_t))jc_map_get_or)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2])));
}
static int64_t w2346(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_map_hashCode)((int64_t)(c->args[0])));
}
static int64_t w2347(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_map_isEmpty)((int64_t)(c->args[0])));
}
static int64_t w2348(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_map_keySet)((int64_t)(c->args[0])));
}
static int64_t w2349(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int64_t, int64_t))jc_map_merge)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2]), (int64_t)(c->args[3])));
}
static int64_t w2350(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int64_t))jc_map_put)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2])));
}
static int64_t w2351(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_map_put_all)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w2352(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int64_t))jc_map_putIfAbsent)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2])));
}
static int64_t w2353(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_map_remove)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2354(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t, int64_t))jc_map_remove_kv)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2])));
}
static int64_t w2355(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int64_t))jc_map_replace)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2])));
}
static int64_t w2356(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t, int64_t, int64_t))jc_map_replace_kvv)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2]), (int64_t)(c->args[3])));
}
static int64_t w2357(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_map_replaceAll)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w2358(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_map_search)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2359(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_map_size)((int64_t)(c->args[0])));
}
static int64_t w2360(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_map_to_string)((int64_t)(c->args[0])));
}
static int64_t w2361(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_map_values)((int64_t)(c->args[0])));
}
static int64_t w2362(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_list_init)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w2363(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_list_init_cap)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return 0;
}
static int64_t w2364(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_list_init_coll)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w2365(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t, int64_t))jc_list_add_at)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int64_t)(c->args[2]));
  return 0;
}
static int64_t w2366(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_list_add)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2367(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_coll_addAll)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2368(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_list_push)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w2369(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_list_add)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2370(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_list_clear)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w2371(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_list_contains)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2372(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_coll_containsAll)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2373(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_list_descending_iterator)((int64_t)(c->args[0])));
}
static int64_t w2374(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_list_get_first)((int64_t)(c->args[0])));
}
static int64_t w2375(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_list_equals)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2376(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int32_t))jc_list_get)((int64_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w2377(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_list_get_first)((int64_t)(c->args[0])));
}
static int64_t w2378(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_list_get_last)((int64_t)(c->args[0])));
}
static int64_t w2379(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_list_hashCode)((int64_t)(c->args[0])));
}
static int64_t w2380(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_list_index_of)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2381(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_list_isEmpty)((int64_t)(c->args[0])));
}
static int64_t w2382(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_list_iterator)((int64_t)(c->args[0])));
}
static int64_t w2383(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_list_add)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2384(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_list_push)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2385(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_list_add)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2386(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_stream_source_parallel)((int64_t)(c->args[0])));
}
static int64_t w2387(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_list_peek_first)((int64_t)(c->args[0])));
}
static int64_t w2388(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_list_peek_first)((int64_t)(c->args[0])));
}
static int64_t w2389(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_list_peek_last)((int64_t)(c->args[0])));
}
static int64_t w2390(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_list_poll)((int64_t)(c->args[0])));
}
static int64_t w2391(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_list_poll)((int64_t)(c->args[0])));
}
static int64_t w2392(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_list_poll_last)((int64_t)(c->args[0])));
}
static int64_t w2393(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_list_pop)((int64_t)(c->args[0])));
}
static int64_t w2394(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_list_push)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w2395(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_list_remove_first)((int64_t)(c->args[0])));
}
static int64_t w2396(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int32_t))jc_list_remove_at)((int64_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w2397(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_list_remove_obj)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2398(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_coll_removeAll)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2399(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_list_remove_first)((int64_t)(c->args[0])));
}
static int64_t w2400(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_list_remove_obj)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2401(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_list_remove_last)((int64_t)(c->args[0])));
}
static int64_t w2402(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_list_remove_last_obj)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2403(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_coll_retainAll)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2404(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int32_t, int64_t))jc_list_set)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int64_t)(c->args[2])));
}
static int64_t w2405(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_list_size)((int64_t)(c->args[0])));
}
static int64_t w2406(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_stream_source)((int64_t)(c->args[0])));
}
static int64_t w2407(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_list_to_array)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2408(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_list_to_array)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2409(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_list_to_string)((int64_t)(c->args[0])));
}
static int64_t w2410(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t, int64_t))jc_list_add_at)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int64_t)(c->args[2]));
  return 0;
}
static int64_t w2411(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_list_add)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2412(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_coll_addAll)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2413(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_list_clear)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w2414(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_list_contains)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2415(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_coll_containsAll)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2416(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_list_equals)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2417(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_list_hashCode)((int64_t)(c->args[0])));
}
static int64_t w2418(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_list_index_of)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2419(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_list_isEmpty)((int64_t)(c->args[0])));
}
static int64_t w2420(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_list_last_index_of)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2421(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_stream_source_parallel)((int64_t)(c->args[0])));
}
static int64_t w2422(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int32_t))jc_list_remove_at)((int64_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w2423(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_list_remove_obj)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2424(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_coll_removeAll)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2425(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_coll_retainAll)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2426(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int32_t, int64_t))jc_list_set)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int64_t)(c->args[2])));
}
static int64_t w2427(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_list_size)((int64_t)(c->args[0])));
}
static int64_t w2428(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_stream_source)((int64_t)(c->args[0])));
}
static int64_t w2429(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_coll_to_array)((int64_t)(c->args[0]), (int64_t)(0)));
}
static int64_t w2430(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_coll_to_array)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2431(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_list_to_string)((int64_t)(c->args[0])));
}
static int64_t w2432(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_locale_init)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w2433(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_locale_init_str)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w2434(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int64_t))jc_locale_init_lc)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2]));
  return 0;
}
static int64_t w2435(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int64_t, int64_t))jc_locale_init_lcv)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2]), (int64_t)(c->args[3]));
  return 0;
}
static int64_t w2436(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_locale_clone)((int64_t)(c->args[0])));
}
static int64_t w2437(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_locale_equals)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2438(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_locale_forLanguageTag)((int64_t)(c->args[0])));
}
static int64_t w2439(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(void))jc_locale_getAvailableLocales)());
}
static int64_t w2440(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_locale_getCountry)((int64_t)(c->args[0])));
}
static int64_t w2441(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(void))jc_locale_getDefault)());
}
static int64_t w2442(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_locale_getDefault_cat)((int64_t)(c->args[0])));
}
static int64_t w2443(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_locale_getDisplayCountry)((int64_t)(c->args[0])));
}
static int64_t w2444(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_locale_getDisplayCountry_loc)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2445(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_locale_getDisplayLanguage)((int64_t)(c->args[0])));
}
static int64_t w2446(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_locale_getDisplayLanguage_loc)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2447(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_locale_getDisplayName)((int64_t)(c->args[0])));
}
static int64_t w2448(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_locale_getDisplayName_loc)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2449(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_locale_getDisplayScript)((int64_t)(c->args[0])));
}
static int64_t w2450(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_locale_getDisplayScript_loc)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2451(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_locale_getDisplayVariant)((int64_t)(c->args[0])));
}
static int64_t w2452(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_locale_getDisplayVariant_loc)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2453(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_locale_getISO3Country)((int64_t)(c->args[0])));
}
static int64_t w2454(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_locale_getISO3Language)((int64_t)(c->args[0])));
}
static int64_t w2455(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(void))jc_locale_getISOCountries)());
}
static int64_t w2456(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(void))jc_locale_getISOLanguages)());
}
static int64_t w2457(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_locale_getLanguage)((int64_t)(c->args[0])));
}
static int64_t w2458(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_locale_getScript)((int64_t)(c->args[0])));
}
static int64_t w2459(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_locale_getVariant)((int64_t)(c->args[0])));
}
static int64_t w2460(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_locale_hashCode)((int64_t)(c->args[0])));
}
static int64_t w2461(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_locale_setDefault_cat)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w2462(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_locale_setDefault)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w2463(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_locale_toLanguageTag)((int64_t)(c->args[0])));
}
static int64_t w2464(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_locale_toString)((int64_t)(c->args[0])));
}
static int64_t w2465(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_map_clear)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w2466(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int64_t))jc_map_compute)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2])));
}
static int64_t w2467(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int64_t))jc_map_computeIfAbsent)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2])));
}
static int64_t w2468(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int64_t))jc_map_computeIfPresent)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2])));
}
static int64_t w2469(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_map_contains)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2470(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_map_contains_value)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2471(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_map_entrySet)((int64_t)(c->args[0])));
}
static int64_t w2472(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_map_equals)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2473(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_map_forEach)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w2474(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_map_get)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2475(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int64_t))jc_map_get_or)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2])));
}
static int64_t w2476(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_map_hashCode)((int64_t)(c->args[0])));
}
static int64_t w2477(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_map_isEmpty)((int64_t)(c->args[0])));
}
static int64_t w2478(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_map_keySet)((int64_t)(c->args[0])));
}
static int64_t w2479(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int64_t, int64_t))jc_map_merge)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2]), (int64_t)(c->args[3])));
}
static int64_t w2480(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int64_t))jc_map_put)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2])));
}
static int64_t w2481(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_map_put_all)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w2482(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int64_t))jc_map_putIfAbsent)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2])));
}
static int64_t w2483(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_map_remove)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2484(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t, int64_t))jc_map_remove_kv)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2])));
}
static int64_t w2485(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int64_t))jc_map_replace)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2])));
}
static int64_t w2486(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t, int64_t, int64_t))jc_map_replace_kvv)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2]), (int64_t)(c->args[3])));
}
static int64_t w2487(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_map_replaceAll)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w2488(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_map_search)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2489(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_map_size)((int64_t)(c->args[0])));
}
static int64_t w2490(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_map_to_string)((int64_t)(c->args[0])));
}
static int64_t w2491(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_map_values)((int64_t)(c->args[0])));
}
static int64_t w2492(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t, int32_t, int32_t))jc_objects_checkFromIndexSize)((int32_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(c->args[2])));
}
static int64_t w2493(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t, int32_t, int32_t))jc_objects_checkFromToIndex)((int32_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(c->args[2])));
}
static int64_t w2494(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int32_t, int32_t))jc_objects_checkIndex)((int32_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w2495(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_obj_equals)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2496(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_objects_hash)((int64_t)(c->args[0])));
}
static int64_t w2497(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_objects_hashCode)((int64_t)(c->args[0])));
}
static int64_t w2498(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_obj_isnull)((int64_t)(c->args[0])));
}
static int64_t w2499(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_obj_nonnull)((int64_t)(c->args[0])));
}
static int64_t w2500(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_require_nonnull)((int64_t)(c->args[0])));
}
static int64_t w2501(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_require_nonnull)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2502(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_objects_requireNonNull_supplier)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2503(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_objects_toString)((int64_t)(c->args[0])));
}
static int64_t w2504(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_objects_toString_null)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2505(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(void))jc_optional_empty)());
}
static int64_t w2506(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_optional_filter)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2507(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_optional_flatMap)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2508(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_optional_get)((int64_t)(c->args[0])));
}
static int64_t w2509(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_optional_ifPresent)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w2510(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int64_t))jc_optional_ifPresentOrElse)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2]));
  return 0;
}
static int64_t w2511(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_optional_isEmpty)((int64_t)(c->args[0])));
}
static int64_t w2512(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_optional_isPresent)((int64_t)(c->args[0])));
}
static int64_t w2513(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_optional_map)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2514(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_optional_of)((int64_t)(c->args[0])));
}
static int64_t w2515(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_optional_of_nullable)((int64_t)(c->args[0])));
}
static int64_t w2516(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_optional_or)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2517(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_optional_orElse)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2518(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_optional_orElseGet)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2519(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_optional_toString)((int64_t)(c->args[0])));
}
static int64_t w2520(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_props_init)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w2521(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_props_init_defaults)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w2522(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_map_clear)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w2523(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_map_contains)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2524(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_map_get)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2525(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_props_get)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2526(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int64_t))jc_props_get_or)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2])));
}
static int64_t w2527(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_map_isEmpty)((int64_t)(c->args[0])));
}
static int64_t w2528(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_props_load_stream)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w2529(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int64_t))jc_map_put)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2])));
}
static int64_t w2530(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int64_t))jc_props_set)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2])));
}
static int64_t w2531(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_props_size)((int64_t)(c->args[0])));
}
static int64_t w2532(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int64_t))jc_props_store_stream)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2]));
  return 0;
}
static int64_t w2533(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_props_names)((int64_t)(c->args[0])));
}
static int64_t w2534(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_map_to_string)((int64_t)(c->args[0])));
}
static int64_t w2535(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_random_init)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w2536(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_random_init_seed)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w2537(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_random_nextBoolean)((int64_t)(c->args[0])));
}
static int64_t w2538(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_random_nextDouble)((int64_t)(c->args[0])));
}
static int64_t w2539(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_random_nextFloat)((int64_t)(c->args[0])));
}
static int64_t w2540(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_random_nextInt)((int64_t)(c->args[0])));
}
static int64_t w2541(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int32_t))jc_random_nextIntBound)((int64_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w2542(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_random_nextLong)((int64_t)(c->args[0])));
}
static int64_t w2543(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_random_setSeed)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w2544(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_coll_add)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2545(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_coll_addAll)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2546(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_coll_clear)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w2547(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_coll_contains)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2548(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_coll_containsAll)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2549(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_set_equals)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2550(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_set_hashCode)((int64_t)(c->args[0])));
}
static int64_t w2551(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_coll_isEmpty)((int64_t)(c->args[0])));
}
static int64_t w2552(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_coll_iterator)((int64_t)(c->args[0])));
}
static int64_t w2553(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_coll_add)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2554(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_stream_source_parallel)((int64_t)(c->args[0])));
}
static int64_t w2555(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_coll_remove_obj)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2556(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_coll_removeAll)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2557(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_coll_retainAll)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2558(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_coll_size)((int64_t)(c->args[0])));
}
static int64_t w2559(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_stream_source)((int64_t)(c->args[0])));
}
static int64_t w2560(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_coll_to_array)((int64_t)(c->args[0]), (int64_t)(0)));
}
static int64_t w2561(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_coll_to_array)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2562(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_coll_to_string)((int64_t)(c->args[0])));
}
static int64_t w2563(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_sj_init)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w2564(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int64_t, int64_t))jc_sj_init3)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2]), (int64_t)(c->args[3]));
  return 0;
}
static int64_t w2565(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_sj_add)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return c->args[0];
}
static int64_t w2566(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_sj_length)((int64_t)(c->args[0])));
}
static int64_t w2567(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_sj_merge)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return c->args[0];
}
static int64_t w2568(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_sj_setEmptyValue)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return c->args[0];
}
static int64_t w2569(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_sj_toString)((int64_t)(c->args[0])));
}
static int64_t w2570(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_tree_init)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w2571(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_tree_init_cmp)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w2572(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_tree_clear)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w2573(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int64_t))jc_map_compute)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2])));
}
static int64_t w2574(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int64_t))jc_map_computeIfAbsent)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2])));
}
static int64_t w2575(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int64_t))jc_map_computeIfPresent)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2])));
}
static int64_t w2576(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_tree_contains)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2577(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_map_contains_value)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2578(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_tree_descending_map)((int64_t)(c->args[0])));
}
static int64_t w2579(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_tree_entrySet)((int64_t)(c->args[0])));
}
static int64_t w2580(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_tree_firstKey)((int64_t)(c->args[0])));
}
static int64_t w2581(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_map_forEach)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w2582(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_tree_get)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2583(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int64_t))jc_tree_get_or)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2])));
}
static int64_t w2584(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_tree_head_map_i)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2585(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int32_t))jc_tree_head_map)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2])));
}
static int64_t w2586(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_map_isEmpty)((int64_t)(c->args[0])));
}
static int64_t w2587(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_tree_keySet)((int64_t)(c->args[0])));
}
static int64_t w2588(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_tree_lastKey)((int64_t)(c->args[0])));
}
static int64_t w2589(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int64_t, int64_t))jc_map_merge)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2]), (int64_t)(c->args[3])));
}
static int64_t w2590(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int64_t))jc_tree_put)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2])));
}
static int64_t w2591(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_map_put_all)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w2592(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int64_t))jc_map_putIfAbsent)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2])));
}
static int64_t w2593(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_tree_remove)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2594(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t, int64_t))jc_map_remove_kv)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2])));
}
static int64_t w2595(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int64_t))jc_map_replace)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2])));
}
static int64_t w2596(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t, int64_t, int64_t))jc_map_replace_kvv)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2]), (int64_t)(c->args[3])));
}
static int64_t w2597(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_map_replaceAll)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w2598(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_map_size)((int64_t)(c->args[0])));
}
static int64_t w2599(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int64_t))jc_tree_sub_map_ii)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2])));
}
static int64_t w2600(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int32_t, int64_t, int32_t))jc_tree_sub_map)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2]), (int64_t)(c->args[3]), (int32_t)(c->args[4])));
}
static int64_t w2601(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_tree_tail_map_i)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2602(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int32_t))jc_tree_tail_map)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2])));
}
static int64_t w2603(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_map_to_string)((int64_t)(c->args[0])));
}
static int64_t w2604(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_tree_values)((int64_t)(c->args[0])));
}
static int64_t w2605(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_treeset_init)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w2606(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_treeset_init_coll)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w2607(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_treeset_init_cmp)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w2608(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_treeset_init_coll)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w2609(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_treeset_add)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2610(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_coll_addAll)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2611(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_treeset_clear)((int64_t)(c->args[0]));
  return 0;
}
static int64_t w2612(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_treeset_comparator)((int64_t)(c->args[0])));
}
static int64_t w2613(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_treeset_contains)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2614(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_coll_containsAll)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2615(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_set_equals)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2616(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_treeset_first)((int64_t)(c->args[0])));
}
static int64_t w2617(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_set_hashCode)((int64_t)(c->args[0])));
}
static int64_t w2618(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_treeset_isEmpty)((int64_t)(c->args[0])));
}
static int64_t w2619(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_treeset_iterator)((int64_t)(c->args[0])));
}
static int64_t w2620(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_treeset_last)((int64_t)(c->args[0])));
}
static int64_t w2621(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_stream_source_parallel)((int64_t)(c->args[0])));
}
static int64_t w2622(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_treeset_remove)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2623(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_coll_removeAll)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2624(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_coll_retainAll)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2625(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_treeset_size)((int64_t)(c->args[0])));
}
static int64_t w2626(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_stream_source)((int64_t)(c->args[0])));
}
static int64_t w2627(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_treeset_to_string)((int64_t)(c->args[0])));
}
static int64_t w2628(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t, int64_t))jc_uuid_init)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2]));
  return 0;
}
static int64_t w2629(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_uuid_compareTo)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2630(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_uuid_equals)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2631(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_uuid_fromString)((int64_t)(c->args[0])));
}
static int64_t w2632(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_uuid_getLeast)((int64_t)(c->args[0])));
}
static int64_t w2633(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_uuid_getMost)((int64_t)(c->args[0])));
}
static int64_t w2634(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_uuid_hashCode)((int64_t)(c->args[0])));
}
static int64_t w2635(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(void))jc_uuid_random)());
}
static int64_t w2636(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_uuid_toString)((int64_t)(c->args[0])));
}
static int64_t w2637(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_uuid_variant)((int64_t)(c->args[0])));
}
static int64_t w2638(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_uuid_version)((int64_t)(c->args[0])));
}
static int64_t w2639(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(void))jc_noop)();
  return 0;
}
static int64_t w2640(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_atomic_set)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w2641(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_atomic_set)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return 0;
}
static int64_t w2642(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t, int64_t))jc_atomic_compareAndSet)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2])));
}
static int64_t w2643(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int32_t, int32_t))jc_atomic_compareAndSet)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(c->args[2])));
}
static int64_t w2644(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_atomic_get)((int64_t)(c->args[0])));
}
static int64_t w2645(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_atomic_get)((int64_t)(c->args[0])));
}
static int64_t w2646(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_atomic_getAndSet)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2647(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int32_t))jc_atomic_getAndSet)((int64_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w2648(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_atomic_set)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w2649(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_atomic_set)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w2650(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_atomic_set)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return 0;
}
static int64_t w2651(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(void))jc_noop)();
  return 0;
}
static int64_t w2652(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_atomic_set)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return 0;
}
static int64_t w2653(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_atomic_set)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w2654(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int32_t))jc_atomic_addAndGet)((int64_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w2655(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_atomic_addAndGet)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2656(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int32_t, int32_t))jc_atomic_compareAndSet)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(c->args[2])));
}
static int64_t w2657(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t, int64_t))jc_atomic_compareAndSet)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2])));
}
static int64_t w2658(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_atomic_decrementAndGet)((int64_t)(c->args[0])));
}
static int64_t w2659(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_atomic_decrementAndGet)((int64_t)(c->args[0])));
}
static int64_t w2660(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_atomic_get)((int64_t)(c->args[0])));
}
static int64_t w2661(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_atomic_get)((int64_t)(c->args[0])));
}
static int64_t w2662(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int32_t))jc_atomic_getAndAdd)((int64_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w2663(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_atomic_getAndAdd)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2664(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_atomic_getAndIncrement)((int64_t)(c->args[0])));
}
static int64_t w2665(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_atomic_getAndIncrement)((int64_t)(c->args[0])));
}
static int64_t w2666(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int32_t))jc_atomic_getAndSet)((int64_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w2667(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_atomic_getAndSet)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2668(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_atomic_incrementAndGet)((int64_t)(c->args[0])));
}
static int64_t w2669(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_atomic_incrementAndGet)((int64_t)(c->args[0])));
}
static int64_t w2670(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_atomic_get)((int64_t)(c->args[0])));
}
static int64_t w2671(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_atomic_set)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w2672(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_atomic_get)((int64_t)(c->args[0])));
}
static int64_t w2673(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_atomic_set)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return 0;
}
static int64_t w2674(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_atomic_set)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w2675(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(void))jc_noop)();
  return 0;
}
static int64_t w2676(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_atomic_set)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w2677(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_atomic_addAndGet)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2678(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t, int64_t))jc_atomic_compareAndSet)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2])));
}
static int64_t w2679(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_atomic_decrementAndGet)((int64_t)(c->args[0])));
}
static int64_t w2680(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_atomic_get)((int64_t)(c->args[0])));
}
static int64_t w2681(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_atomic_getAndAdd)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2682(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_atomic_getAndIncrement)((int64_t)(c->args[0])));
}
static int64_t w2683(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_atomic_getAndSet)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2684(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_atomic_incrementAndGet)((int64_t)(c->args[0])));
}
static int64_t w2685(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_atomic_get)((int64_t)(c->args[0])));
}
static int64_t w2686(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_atomic_set)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w2687(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_atomic_get)((int64_t)(c->args[0])));
}
static int64_t w2688(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_atomic_set)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w2689(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(void))jc_noop)();
  return 0;
}
static int64_t w2690(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_atomic_set)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w2691(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_atomic_set)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return 0;
}
static int64_t w2692(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t, int64_t))jc_atomic_compareAndSet)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2])));
}
static int64_t w2693(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int32_t, int32_t))jc_atomic_compareAndSet)((int64_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(c->args[2])));
}
static int64_t w2694(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_atomic_get)((int64_t)(c->args[0])));
}
static int64_t w2695(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_atomic_get)((int64_t)(c->args[0])));
}
static int64_t w2696(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_atomic_getAndSet)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2697(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int32_t))jc_atomic_getAndSet)((int64_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w2698(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_atomic_set)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w2699(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_atomic_set)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w2700(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int32_t))jc_atomic_set)((int64_t)(c->args[0]), (int32_t)(c->args[1]));
  return 0;
}
static int64_t w2701(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(void))jc_function_identity)());
}
static int64_t w2702(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(void))jc_collector_counting)());
}
static int64_t w2703(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(void))jc_collector_joining)());
}
static int64_t w2704(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_collector_joining_sep)((int64_t)(c->args[0])));
}
static int64_t w2705(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int64_t))jc_collector_joining3)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2])));
}
static int64_t w2706(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(void))jc_collector_toList)());
}
static int64_t w2707(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(void))jc_collector_toSet)());
}
static int64_t w2708(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(void))jc_collector_toList)());
}
static int64_t w2709(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_intstream_boxed)((int64_t)(c->args[0])));
}
static int64_t w2710(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_stream_count)((int64_t)(c->args[0])));
}
static int64_t w2711(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_stream_distinct)((int64_t)(c->args[0])));
}
static int64_t w2712(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_stream_filter)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2713(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_stream_forEach)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w2714(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_stream_isParallel)((int64_t)(c->args[0])));
}
static int64_t w2715(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int32_t))jc_stream_limit)((int64_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w2716(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_stream_map)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2717(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_intstream_maxopt)((int64_t)(c->args[0])));
}
static int64_t w2718(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_intstream_minopt)((int64_t)(c->args[0])));
}
static int64_t w2719(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_intstream_of_array)((int64_t)(c->args[0])));
}
static int64_t w2720(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_stream_parallel)((int64_t)(c->args[0])));
}
static int64_t w2721(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_stream_parallel)((int64_t)(c->args[0])));
}
static int64_t w2722(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_stream_parallel)((int64_t)(c->args[0])));
}
static int64_t w2723(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int32_t, int32_t, int32_t))jc_intstream_range)((int32_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(0)));
}
static int64_t w2724(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int32_t, int32_t, int32_t))jc_intstream_range)((int32_t)(c->args[0]), (int32_t)(c->args[1]), (int32_t)(1)));
}
static int64_t w2725(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_stream_sequential)((int64_t)(c->args[0])));
}
static int64_t w2726(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_stream_sequential)((int64_t)(c->args[0])));
}
static int64_t w2727(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_stream_sequential)((int64_t)(c->args[0])));
}
static int64_t w2728(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int32_t))jc_stream_skip)((int64_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w2729(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_stream_sorted)((int64_t)(c->args[0])));
}
static int64_t w2730(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_intstream_sum)((int64_t)(c->args[0])));
}
static int64_t w2731(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_intstream_toArray)((int64_t)(c->args[0])));
}
static int64_t w2732(JcDynBuiltinCall *c) {
  (void)c;
  return c->args[0];
}
static int64_t w2733(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_stream_allMatch)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2734(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_stream_anyMatch)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2735(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_stream_collect)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2736(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_stream_count)((int64_t)(c->args[0])));
}
static int64_t w2737(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_stream_distinct)((int64_t)(c->args[0])));
}
static int64_t w2738(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_stream_filter)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2739(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_stream_findFirst)((int64_t)(c->args[0])));
}
static int64_t w2740(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_stream_forEach)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w2741(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_stream_isParallel)((int64_t)(c->args[0])));
}
static int64_t w2742(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int32_t))jc_stream_limit)((int64_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w2743(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_stream_map)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2744(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_stream_mapToInt)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2745(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_stream_map)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2746(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t, int64_t))jc_stream_noneMatch)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2747(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_stream_of_array)((int64_t)(c->args[0])));
}
static int64_t w2748(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_stream_parallel)((int64_t)(c->args[0])));
}
static int64_t w2749(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_stream_parallel)((int64_t)(c->args[0])));
}
static int64_t w2750(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int64_t))jc_stream_reduce)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2])));
}
static int64_t w2751(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_stream_reduce_opt)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2752(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_stream_sequential)((int64_t)(c->args[0])));
}
static int64_t w2753(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_stream_sequential)((int64_t)(c->args[0])));
}
static int64_t w2754(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int32_t))jc_stream_skip)((int64_t)(c->args[0]), (int32_t)(c->args[1])));
}
static int64_t w2755(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_stream_sorted)((int64_t)(c->args[0])));
}
static int64_t w2756(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_stream_sorted_cmp)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2757(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_stream_toArray)((int64_t)(c->args[0])));
}
static int64_t w2758(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t))jc_stream_toArray_fill)((int64_t)(c->args[0]), (int64_t)(c->args[1])));
}
static int64_t w2759(JcDynBuiltinCall *c) {
  (void)c;
  return c->args[0];
}
static int64_t w2767(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(void))jc_cleaner_create)());
}
static int64_t w2768(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_cleaner_create_factory)((int64_t)(c->args[0])));
}
static int64_t w2769(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int64_t))jc_cleaner_register)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2])));
}
static int64_t w2770(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t))jc_cleanable_clean)((int64_t)(c->args[0]));
  return 0;
}

static int64_t w2779(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_collections_enumeration)((int64_t)(c->args[0])));
}
static int64_t w2760(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(int32_t)(((int32_t (*)(int64_t))jc_class_isHidden)((int64_t)(c->args[0])));
}
static int64_t w2761(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int64_t))jc_mh_class_data)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2])));
}
static int64_t w2762(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int64_t, int32_t))jc_mh_class_data_at)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2]), (int32_t)(c->args[3])));
}
static int64_t w2763(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int32_t, int64_t))jc_mh_lookup_define_hidden_class)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int32_t)(c->args[2]), (int64_t)(c->args[3])));
}
static int64_t w2764(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int64_t, int32_t, int64_t))jc_mh_lookup_define_hidden_class_with_data)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2]), (int32_t)(c->args[3]), (int64_t)(c->args[4])));
}
static int64_t w2765(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(void))jc_lookup_class_option_values)());
}
static int64_t w2766(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_lookup_class_option_valueOf)((int64_t)(c->args[0])));
}
static int64_t w2780(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_tree_init_map)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w2781(JcDynBuiltinCall *c) {
  (void)c;
  ((void (*)(int64_t, int64_t))jc_tree_init_sorted)((int64_t)(c->args[0]), (int64_t)(c->args[1]));
  return 0;
}
static int64_t w2782(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_tree_comparator)((int64_t)(c->args[0])));
}
static int64_t w2783(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t))jc_collections_reverse_order_cmp)((int64_t)(c->args[0])));
}
static int64_t w2784(JcDynBuiltinCall *c) {
  (void)c;
  return (int64_t)(((int64_t (*)(int64_t, int64_t, int64_t, int64_t, int64_t, int64_t))jc_lambda_metafactory)((int64_t)(c->args[0]), (int64_t)(c->args[1]), (int64_t)(c->args[2]), (int64_t)(c->args[3]), (int64_t)(c->args[4]), (int64_t)(c->args[5])));
}

typedef struct JcDynBuiltinEntry {
  const char *owner, *name, *desc;
  int64_t (*normal)(JcDynBuiltinCall *);
  int64_t (*virtual_fn)(JcDynBuiltinCall *);
} JcDynBuiltinEntry;

static const JcDynBuiltinEntry jc_dyn_builtins[] = {
  {"java/io/BufferedInputStream", "<init>", "(Ljava/io/InputStream;)V", w0, w0},
  {"java/io/BufferedInputStream", "<init>", "(Ljava/io/InputStream;I)V", w1, w1},
  {"java/io/BufferedInputStream", "available", "()I", w2, w2},
  {"java/io/BufferedInputStream", "close", "()V", w3, w3},
  {"java/io/BufferedInputStream", "mark", "(I)V", w4, w4},
  {"java/io/BufferedInputStream", "markSupported", "()Z", w5, w5},
  {"java/io/BufferedInputStream", "read", "()I", w6, w6},
  {"java/io/BufferedInputStream", "read", "([B)I", w7, w7},
  {"java/io/BufferedInputStream", "read", "([BII)I", w8, w8},
  {"java/io/BufferedInputStream", "reset", "()V", w9, w9},
  {"java/io/BufferedInputStream", "skip", "(J)J", w10, w10},
  {"java/io/BufferedOutputStream", "<init>", "(Ljava/io/OutputStream;)V", w11, w11},
  {"java/io/BufferedOutputStream", "<init>", "(Ljava/io/OutputStream;I)V", w12, w12},
  {"java/io/BufferedOutputStream", "close", "()V", w13, w13},
  {"java/io/BufferedOutputStream", "flush", "()V", w14, w14},
  {"java/io/BufferedOutputStream", "write", "(I)V", w15, w15},
  {"java/io/BufferedOutputStream", "write", "([B)V", w16, w16},
  {"java/io/BufferedOutputStream", "write", "([BII)V", w17, w17},
  {"java/io/BufferedReader", "<init>", "(Ljava/io/Reader;)V", w18, w18},
  {"java/io/BufferedReader", "<init>", "(Ljava/io/Reader;I)V", w19, w19},
  {"java/io/BufferedReader", "close", "()V", w20, w20},
  {"java/io/BufferedReader", "lines", "()Ljava/util/stream/Stream;", w21, w21},
  {"java/io/BufferedReader", "readLine", "()Ljava/lang/String;", w22, w22},
  {"java/io/BufferedWriter", "<init>", "(Ljava/io/Writer;)V", w23, w23},
  {"java/io/BufferedWriter", "<init>", "(Ljava/io/Writer;I)V", w24, w24},
  {"java/io/BufferedWriter", "close", "()V", w25, w25},
  {"java/io/BufferedWriter", "flush", "()V", w26, w26},
  {"java/io/BufferedWriter", "newLine", "()V", w27, w27},
  {"java/io/BufferedWriter", "write", "(I)V", w28, w28},
  {"java/io/BufferedWriter", "write", "(Ljava/lang/String;)V", w29, w29},
  {"java/io/BufferedWriter", "write", "(Ljava/lang/String;II)V", w30, w30},
  {"java/io/BufferedWriter", "write", "([CII)V", w31, w31},
  {"java/io/ByteArrayInputStream", "<init>", "([B)V", w32, w32},
  {"java/io/ByteArrayInputStream", "<init>", "([BII)V", w33, w33},
  {"java/io/ByteArrayInputStream", "available", "()I", w34, w34},
  {"java/io/ByteArrayInputStream", "close", "()V", w35, w35},
  {"java/io/ByteArrayInputStream", "read", "()I", w36, w36},
  {"java/io/ByteArrayInputStream", "read", "([B)I", w37, w37},
  {"java/io/ByteArrayInputStream", "read", "([BII)I", w38, w38},
  {"java/io/ByteArrayInputStream", "skip", "(J)J", w39, w39},
  {"java/io/ByteArrayOutputStream", "<init>", "()V", w40, w40},
  {"java/io/ByteArrayOutputStream", "<init>", "(I)V", w41, w41},
  {"java/io/ByteArrayOutputStream", "close", "()V", w42, w42},
  {"java/io/ByteArrayOutputStream", "flush", "()V", w43, w43},
  {"java/io/ByteArrayOutputStream", "reset", "()V", w44, w44},
  {"java/io/ByteArrayOutputStream", "size", "()I", w45, w45},
  {"java/io/ByteArrayOutputStream", "toByteArray", "()[B", w46, w46},
  {"java/io/ByteArrayOutputStream", "toString", "()Ljava/lang/String;", w47, w47},
  {"java/io/ByteArrayOutputStream", "toString", "(Ljava/lang/String;)Ljava/lang/String;", w48, w48},
  {"java/io/ByteArrayOutputStream", "write", "(I)V", w49, w49},
  {"java/io/ByteArrayOutputStream", "write", "([B)V", w50, w50},
  {"java/io/ByteArrayOutputStream", "write", "([BII)V", w51, w51},
  {"java/io/ByteArrayOutputStream", "writeTo", "(Ljava/io/OutputStream;)V", w52, w52},
  {"java/io/CharArrayReader", "<init>", "([C)V", w53, w53},
  {"java/io/CharArrayReader", "<init>", "([CII)V", w54, w54},
  {"java/io/CharConversionException", "<init>", "(Ljava/lang/String;)V", w55, w55},
  {"java/io/Console", "charset", "()Ljava/nio/charset/Charset;", w56, w56},
  {"java/io/Console", "flush", "()V", w57, w57},
  {"java/io/Console", "format", "(Ljava/lang/String;[Ljava/lang/Object;)Ljava/io/Console;", w58, w58},
  {"java/io/Console", "printf", "(Ljava/lang/String;[Ljava/lang/Object;)Ljava/io/Console;", w59, w59},
  {"java/io/Console", "readLine", "()Ljava/lang/String;", w60, w60},
  {"java/io/Console", "readLine", "(Ljava/lang/String;[Ljava/lang/Object;)Ljava/lang/String;", w61, w61},
  {"java/io/Console", "readPassword", "()[C", w62, w62},
  {"java/io/Console", "readPassword", "(Ljava/lang/String;[Ljava/lang/Object;)[C", w63, w63},
  {"java/io/Console", "reader", "()Ljava/io/Reader;", w64, w64},
  {"java/io/Console", "writer", "()Ljava/io/PrintWriter;", w65, w65},
  {"java/io/DataInputStream", "<init>", "(Ljava/io/InputStream;)V", w66, w66},
  {"java/io/DataInputStream", "available", "()I", w67, w67},
  {"java/io/DataInputStream", "close", "()V", w68, w68},
  {"java/io/DataInputStream", "read", "()I", w69, w69},
  {"java/io/DataInputStream", "read", "([B)I", w70, w70},
  {"java/io/DataInputStream", "read", "([BII)I", w71, w71},
  {"java/io/DataInputStream", "readBoolean", "()Z", w72, w72},
  {"java/io/DataInputStream", "readByte", "()B", w73, w73},
  {"java/io/DataInputStream", "readChar", "()C", w74, w74},
  {"java/io/DataInputStream", "readDouble", "()D", w75, w75},
  {"java/io/DataInputStream", "readFloat", "()F", w76, w76},
  {"java/io/DataInputStream", "readFully", "([B)V", w77, w77},
  {"java/io/DataInputStream", "readFully", "([BII)V", w78, w78},
  {"java/io/DataInputStream", "readInt", "()I", w79, w79},
  {"java/io/DataInputStream", "readLine", "()Ljava/lang/String;", w80, w80},
  {"java/io/DataInputStream", "readLong", "()J", w81, w81},
  {"java/io/DataInputStream", "readShort", "()S", w82, w82},
  {"java/io/DataInputStream", "readUTF", "()Ljava/lang/String;", w83, w83},
  {"java/io/DataInputStream", "readUnsignedByte", "()I", w84, w84},
  {"java/io/DataInputStream", "readUnsignedShort", "()I", w85, w85},
  {"java/io/DataInputStream", "skipBytes", "(I)I", w86, w86},
  {"java/io/DataOutputStream", "<init>", "(Ljava/io/OutputStream;)V", w87, w87},
  {"java/io/DataOutputStream", "close", "()V", w88, w88},
  {"java/io/DataOutputStream", "flush", "()V", w89, w89},
  {"java/io/DataOutputStream", "size", "()I", w90, w90},
  {"java/io/DataOutputStream", "write", "(I)V", w91, w91},
  {"java/io/DataOutputStream", "write", "([B)V", w92, w92},
  {"java/io/DataOutputStream", "write", "([BII)V", w93, w93},
  {"java/io/DataOutputStream", "writeBoolean", "(Z)V", w94, w94},
  {"java/io/DataOutputStream", "writeByte", "(I)V", w95, w95},
  {"java/io/DataOutputStream", "writeBytes", "(Ljava/lang/String;)V", w96, w96},
  {"java/io/DataOutputStream", "writeChar", "(I)V", w97, w97},
  {"java/io/DataOutputStream", "writeChars", "(Ljava/lang/String;)V", w98, w98},
  {"java/io/DataOutputStream", "writeDouble", "(D)V", w99, w99},
  {"java/io/DataOutputStream", "writeFloat", "(F)V", w100, w100},
  {"java/io/DataOutputStream", "writeInt", "(I)V", w101, w101},
  {"java/io/DataOutputStream", "writeLong", "(J)V", w102, w102},
  {"java/io/DataOutputStream", "writeShort", "(I)V", w103, w103},
  {"java/io/DataOutputStream", "writeUTF", "(Ljava/lang/String;)V", w104, w104},
  {"java/io/File", "<init>", "(Ljava/io/File;Ljava/lang/String;)V", w105, w105},
  {"java/io/File", "<init>", "(Ljava/lang/String;)V", w106, w106},
  {"java/io/File", "<init>", "(Ljava/lang/String;Ljava/lang/String;)V", w107, w107},
  {"java/io/File", "canExecute", "()Z", w108, w108},
  {"java/io/File", "canRead", "()Z", w109, w109},
  {"java/io/File", "canWrite", "()Z", w110, w110},
  {"java/io/File", "createNewFile", "()Z", w111, w111},
  {"java/io/File", "delete", "()Z", w112, w112},
  {"java/io/File", "deleteOnExit", "()V", w113, w113},
  {"java/io/File", "equals", "(Ljava/lang/Object;)Z", w114, w114},
  {"java/io/File", "exists", "()Z", w115, w115},
  {"java/io/File", "getAbsoluteFile", "()Ljava/io/File;", w116, w116},
  {"java/io/File", "getAbsolutePath", "()Ljava/lang/String;", w117, w117},
  {"java/io/File", "getCanonicalFile", "()Ljava/io/File;", w118, w118},
  {"java/io/File", "getCanonicalPath", "()Ljava/lang/String;", w119, w119},
  {"java/io/File", "getName", "()Ljava/lang/String;", w120, w120},
  {"java/io/File", "getParent", "()Ljava/lang/String;", w121, w121},
  {"java/io/File", "getParentFile", "()Ljava/io/File;", w122, w122},
  {"java/io/File", "getPath", "()Ljava/lang/String;", w123, w123},
  {"java/io/File", "hashCode", "()I", w124, w124},
  {"java/io/File", "isAbsolute", "()Z", w125, w125},
  {"java/io/File", "isDirectory", "()Z", w126, w126},
  {"java/io/File", "isFile", "()Z", w127, w127},
  {"java/io/File", "isHidden", "()Z", w128, w128},
  {"java/io/File", "lastModified", "()J", w129, w129},
  {"java/io/File", "length", "()J", w130, w130},
  {"java/io/File", "list", "()[Ljava/lang/String;", w131, w131},
  {"java/io/File", "listFiles", "()[Ljava/io/File;", w132, w132},
  {"java/io/File", "mkdir", "()Z", w133, w133},
  {"java/io/File", "mkdirs", "()Z", w134, w134},
  {"java/io/File", "setLastModified", "(J)Z", w135, w135},
  {"java/io/File", "toPath", "()Ljava/nio/file/Path;", w136, w136},
  {"java/io/File", "toString", "()Ljava/lang/String;", w137, w137},
  {"java/io/File", "toURI", "()Ljava/net/URI;", w138, w138},
  {"java/io/File", "toURL", "()Ljava/net/URL;", w139, w139},
  {"java/io/FileDescriptor", "<init>", "()V", w140, w140},
  {"java/io/FileDescriptor", "sync", "()V", w141, w141},
  {"java/io/FileDescriptor", "valid", "()Z", w142, w142},
  {"java/io/FileInputStream", "<init>", "(Ljava/io/File;)V", w143, w143},
  {"java/io/FileInputStream", "<init>", "(Ljava/io/FileDescriptor;)V", w144, w144},
  {"java/io/FileInputStream", "<init>", "(Ljava/lang/String;)V", w145, w145},
  {"java/io/FileInputStream", "available", "()I", w146, w146},
  {"java/io/FileInputStream", "close", "()V", w147, w147},
  {"java/io/FileInputStream", "getFD", "()Ljava/io/FileDescriptor;", w148, w148},
  {"java/io/FileInputStream", "read", "()I", w149, w149},
  {"java/io/FileInputStream", "read", "([B)I", w150, w150},
  {"java/io/FileInputStream", "read", "([BII)I", w151, w151},
  {"java/io/FileInputStream", "skip", "(J)J", w152, w152},
  {"java/io/FileOutputStream", "<init>", "(Ljava/io/File;)V", w153, w153},
  {"java/io/FileOutputStream", "<init>", "(Ljava/io/File;Z)V", w154, w154},
  {"java/io/FileOutputStream", "<init>", "(Ljava/io/FileDescriptor;)V", w155, w155},
  {"java/io/FileOutputStream", "<init>", "(Ljava/lang/String;)V", w156, w156},
  {"java/io/FileOutputStream", "<init>", "(Ljava/lang/String;Z)V", w157, w157},
  {"java/io/FileOutputStream", "close", "()V", w158, w158},
  {"java/io/FileOutputStream", "flush", "()V", w159, w159},
  {"java/io/FileOutputStream", "getFD", "()Ljava/io/FileDescriptor;", w160, w160},
  {"java/io/FileOutputStream", "write", "(I)V", w161, w161},
  {"java/io/FileOutputStream", "write", "([B)V", w162, w162},
  {"java/io/FileOutputStream", "write", "([BII)V", w163, w163},
  {"java/io/FileReader", "<init>", "(Ljava/io/File;)V", w164, w164},
  {"java/io/FileReader", "<init>", "(Ljava/io/File;Ljava/nio/charset/Charset;)V", w165, w165},
  {"java/io/FileReader", "<init>", "(Ljava/io/FileDescriptor;)V", w166, w166},
  {"java/io/FileReader", "<init>", "(Ljava/lang/String;)V", w167, w167},
  {"java/io/FileReader", "<init>", "(Ljava/lang/String;Ljava/nio/charset/Charset;)V", w168, w168},
  {"java/io/FileReader", "close", "()V", w169, w169},
  {"java/io/FileWriter", "<init>", "(Ljava/io/File;)V", w170, w170},
  {"java/io/FileWriter", "<init>", "(Ljava/io/File;Ljava/nio/charset/Charset;)V", w171, w171},
  {"java/io/FileWriter", "<init>", "(Ljava/io/File;Ljava/nio/charset/Charset;Z)V", w172, w172},
  {"java/io/FileWriter", "<init>", "(Ljava/io/File;Z)V", w173, w173},
  {"java/io/FileWriter", "<init>", "(Ljava/io/FileDescriptor;)V", w174, w174},
  {"java/io/FileWriter", "<init>", "(Ljava/lang/String;)V", w175, w175},
  {"java/io/FileWriter", "<init>", "(Ljava/lang/String;Ljava/nio/charset/Charset;)V", w176, w176},
  {"java/io/FileWriter", "<init>", "(Ljava/lang/String;Ljava/nio/charset/Charset;Z)V", w177, w177},
  {"java/io/FileWriter", "<init>", "(Ljava/lang/String;Z)V", w178, w178},
  {"java/io/FilterInputStream", "<init>", "(Ljava/io/InputStream;)V", w179, w179},
  {"java/io/FilterInputStream", "available", "()I", w180, w180},
  {"java/io/FilterInputStream", "close", "()V", w181, w181},
  {"java/io/FilterInputStream", "read", "()I", w182, w182},
  {"java/io/FilterInputStream", "read", "([B)I", w183, w183},
  {"java/io/FilterInputStream", "read", "([BII)I", w184, w184},
  {"java/io/FilterInputStream", "skip", "(J)J", w185, w185},
  {"java/io/FilterOutputStream", "<init>", "(Ljava/io/OutputStream;)V", w186, w186},
  {"java/io/FilterOutputStream", "close", "()V", w187, w187},
  {"java/io/FilterOutputStream", "flush", "()V", w188, w188},
  {"java/io/FilterOutputStream", "write", "(I)V", w189, w189},
  {"java/io/FilterOutputStream", "write", "([B)V", w190, w190},
  {"java/io/FilterOutputStream", "write", "([BII)V", w191, w191},
  {"java/io/FilterReader", "<init>", "(Ljava/io/Reader;)V", w192, w192},
  {"java/io/FilterWriter", "<init>", "(Ljava/io/Writer;)V", w193, w193},
  {"java/io/InputStream", "available", "()I", w194, w194},
  {"java/io/InputStream", "close", "()V", w195, w195},
  {"java/io/InputStream", "mark", "(I)V", w196, w196},
  {"java/io/InputStream", "markSupported", "()Z", w197, w197},
  {"java/io/InputStream", "read", "()I", w198, w198},
  {"java/io/InputStream", "read", "([B)I", w199, w199},
  {"java/io/InputStream", "read", "([BII)I", w200, w200},
  {"java/io/InputStream", "readAllBytes", "()[B", w201, w201},
  {"java/io/InputStream", "readNBytes", "(I)[B", w202, w202},
  {"java/io/InputStream", "readNBytes", "([BII)I", w203, w203},
  {"java/io/InputStream", "reset", "()V", w204, w204},
  {"java/io/InputStream", "skip", "(J)J", w205, w205},
  {"java/io/InputStream", "skipNBytes", "(J)V", w206, w206},
  {"java/io/InputStream", "transferTo", "(Ljava/io/OutputStream;)J", w207, w207},
  {"java/io/InputStreamReader", "<init>", "(Ljava/io/InputStream;)V", w208, w208},
  {"java/io/InputStreamReader", "<init>", "(Ljava/io/InputStream;Ljava/lang/String;)V", w209, w209},
  {"java/io/InputStreamReader", "<init>", "(Ljava/io/InputStream;Ljava/nio/charset/Charset;)V", w210, w210},
  {"java/io/InputStreamReader", "getEncoding", "()Ljava/lang/String;", w211, w211},
  {"java/io/InterruptedIOException", "<init>", "()V", w212, w212},
  {"java/io/InterruptedIOException", "<init>", "(Ljava/lang/String;)V", w213, w213},
  {"java/io/LineNumberReader", "<init>", "(Ljava/io/Reader;)V", w214, w214},
  {"java/io/LineNumberReader", "<init>", "(Ljava/io/Reader;I)V", w215, w215},
  {"java/io/LineNumberReader", "getLineNumber", "()I", w216, w216},
  {"java/io/LineNumberReader", "setLineNumber", "(I)V", w217, w217},
  {"java/io/ObjectInput", "available", "()I", w218, w218},
  {"java/io/ObjectInput", "close", "()V", w219, w219},
  {"java/io/ObjectInput", "flush", "()V", w220, w220},
  {"java/io/ObjectInput", "readBoolean", "()Z", w221, w221},
  {"java/io/ObjectInput", "readByte", "()B", w222, w222},
  {"java/io/ObjectInput", "readChar", "()C", w223, w223},
  {"java/io/ObjectInput", "readDouble", "()D", w224, w224},
  {"java/io/ObjectInput", "readFloat", "()F", w225, w225},
  {"java/io/ObjectInput", "readFully", "([B)V", w226, w226},
  {"java/io/ObjectInput", "readFully", "([BII)V", w227, w227},
  {"java/io/ObjectInput", "readInt", "()I", w228, w228},
  {"java/io/ObjectInput", "readLong", "()J", w229, w229},
  {"java/io/ObjectInput", "readObject", "()Ljava/lang/Object;", w230, w230},
  {"java/io/ObjectInput", "readShort", "()S", w231, w231},
  {"java/io/ObjectInput", "readUTF", "()Ljava/lang/String;", w232, w232},
  {"java/io/ObjectInput", "readUnshared", "()Ljava/lang/Object;", w233, w233},
  {"java/io/ObjectInput", "readUnsignedByte", "()I", w234, w234},
  {"java/io/ObjectInput", "readUnsignedShort", "()I", w235, w235},
  {"java/io/ObjectInput", "skipBytes", "(I)I", w236, w236},
  {"java/io/ObjectInput", "writeBoolean", "(Z)V", w237, w237},
  {"java/io/ObjectInput", "writeByte", "(I)V", w238, w238},
  {"java/io/ObjectInput", "writeBytes", "(Ljava/lang/String;)V", w239, w239},
  {"java/io/ObjectInput", "writeChar", "(I)V", w240, w240},
  {"java/io/ObjectInput", "writeChars", "(Ljava/lang/String;)V", w241, w241},
  {"java/io/ObjectInput", "writeDouble", "(D)V", w242, w242},
  {"java/io/ObjectInput", "writeFloat", "(F)V", w243, w243},
  {"java/io/ObjectInput", "writeInt", "(I)V", w244, w244},
  {"java/io/ObjectInput", "writeLong", "(J)V", w245, w245},
  {"java/io/ObjectInput", "writeObject", "(Ljava/lang/Object;)V", w246, w246},
  {"java/io/ObjectInput", "writeShort", "(I)V", w247, w247},
  {"java/io/ObjectInput", "writeUTF", "(Ljava/lang/String;)V", w248, w248},
  {"java/io/ObjectInput", "writeUnshared", "(Ljava/lang/Object;)V", w249, w249},
  {"java/io/ObjectInputStream", "<init>", "()V", w250, w250},
  {"java/io/ObjectInputStream", "<init>", "(Ljava/io/InputStream;)V", w251, w251},
  {"java/io/ObjectInputStream", "available", "()I", w252, w252},
  {"java/io/ObjectInputStream", "close", "()V", w253, w253},
  {"java/io/ObjectInputStream", "defaultReadObject", "()V", w254, w254},
  {"java/io/ObjectInputStream", "enableResolveObject", "(Z)Z", w255, w255},
  {"java/io/ObjectInputStream", "readBoolean", "()Z", w256, w256},
  {"java/io/ObjectInputStream", "readByte", "()B", w257, w257},
  {"java/io/ObjectInputStream", "readChar", "()C", w258, w258},
  {"java/io/ObjectInputStream", "readDouble", "()D", w259, w259},
  {"java/io/ObjectInputStream", "readFloat", "()F", w260, w260},
  {"java/io/ObjectInputStream", "readFully", "([B)V", w261, w261},
  {"java/io/ObjectInputStream", "readFully", "([BII)V", w262, w262},
  {"java/io/ObjectInputStream", "readInt", "()I", w263, w263},
  {"java/io/ObjectInputStream", "readLong", "()J", w264, w264},
  {"java/io/ObjectInputStream", "readObject", "()Ljava/lang/Object;", w265, w265},
  {"java/io/ObjectInputStream", "readShort", "()S", w266, w266},
  {"java/io/ObjectInputStream", "readUTF", "()Ljava/lang/String;", w267, w267},
  {"java/io/ObjectInputStream", "readUnshared", "()Ljava/lang/Object;", w268, w268},
  {"java/io/ObjectInputStream", "readUnsignedByte", "()I", w269, w269},
  {"java/io/ObjectInputStream", "readUnsignedShort", "()I", w270, w270},
  {"java/io/ObjectInputStream", "skipBytes", "(I)I", w271, w271},
  {"java/io/ObjectOutput", "available", "()I", w272, w272},
  {"java/io/ObjectOutput", "close", "()V", w273, w273},
  {"java/io/ObjectOutput", "flush", "()V", w274, w274},
  {"java/io/ObjectOutput", "readBoolean", "()Z", w275, w275},
  {"java/io/ObjectOutput", "readByte", "()B", w276, w276},
  {"java/io/ObjectOutput", "readChar", "()C", w277, w277},
  {"java/io/ObjectOutput", "readDouble", "()D", w278, w278},
  {"java/io/ObjectOutput", "readFloat", "()F", w279, w279},
  {"java/io/ObjectOutput", "readFully", "([B)V", w280, w280},
  {"java/io/ObjectOutput", "readFully", "([BII)V", w281, w281},
  {"java/io/ObjectOutput", "readInt", "()I", w282, w282},
  {"java/io/ObjectOutput", "readLong", "()J", w283, w283},
  {"java/io/ObjectOutput", "readObject", "()Ljava/lang/Object;", w284, w284},
  {"java/io/ObjectOutput", "readShort", "()S", w285, w285},
  {"java/io/ObjectOutput", "readUTF", "()Ljava/lang/String;", w286, w286},
  {"java/io/ObjectOutput", "readUnshared", "()Ljava/lang/Object;", w287, w287},
  {"java/io/ObjectOutput", "readUnsignedByte", "()I", w288, w288},
  {"java/io/ObjectOutput", "readUnsignedShort", "()I", w289, w289},
  {"java/io/ObjectOutput", "skipBytes", "(I)I", w290, w290},
  {"java/io/ObjectOutput", "writeBoolean", "(Z)V", w291, w291},
  {"java/io/ObjectOutput", "writeByte", "(I)V", w292, w292},
  {"java/io/ObjectOutput", "writeBytes", "(Ljava/lang/String;)V", w293, w293},
  {"java/io/ObjectOutput", "writeChar", "(I)V", w294, w294},
  {"java/io/ObjectOutput", "writeChars", "(Ljava/lang/String;)V", w295, w295},
  {"java/io/ObjectOutput", "writeDouble", "(D)V", w296, w296},
  {"java/io/ObjectOutput", "writeFloat", "(F)V", w297, w297},
  {"java/io/ObjectOutput", "writeInt", "(I)V", w298, w298},
  {"java/io/ObjectOutput", "writeLong", "(J)V", w299, w299},
  {"java/io/ObjectOutput", "writeObject", "(Ljava/lang/Object;)V", w300, w300},
  {"java/io/ObjectOutput", "writeShort", "(I)V", w301, w301},
  {"java/io/ObjectOutput", "writeUTF", "(Ljava/lang/String;)V", w302, w302},
  {"java/io/ObjectOutput", "writeUnshared", "(Ljava/lang/Object;)V", w303, w303},
  {"java/io/ObjectOutputStream", "<init>", "()V", w304, w304},
  {"java/io/ObjectOutputStream", "<init>", "(Ljava/io/OutputStream;)V", w305, w305},
  {"java/io/ObjectOutputStream", "close", "()V", w306, w306},
  {"java/io/ObjectOutputStream", "defaultWriteObject", "()V", w307, w307},
  {"java/io/ObjectOutputStream", "enableReplaceObject", "(Z)Z", w308, w308},
  {"java/io/ObjectOutputStream", "flush", "()V", w309, w309},
  {"java/io/ObjectOutputStream", "reset", "()V", w310, w310},
  {"java/io/ObjectOutputStream", "useProtocolVersion", "(I)V", w311, w311},
  {"java/io/ObjectOutputStream", "writeBoolean", "(Z)V", w312, w312},
  {"java/io/ObjectOutputStream", "writeByte", "(I)V", w313, w313},
  {"java/io/ObjectOutputStream", "writeBytes", "(Ljava/lang/String;)V", w314, w314},
  {"java/io/ObjectOutputStream", "writeChar", "(I)V", w315, w315},
  {"java/io/ObjectOutputStream", "writeChars", "(Ljava/lang/String;)V", w316, w316},
  {"java/io/ObjectOutputStream", "writeDouble", "(D)V", w317, w317},
  {"java/io/ObjectOutputStream", "writeFloat", "(F)V", w318, w318},
  {"java/io/ObjectOutputStream", "writeInt", "(I)V", w319, w319},
  {"java/io/ObjectOutputStream", "writeLong", "(J)V", w320, w320},
  {"java/io/ObjectOutputStream", "writeObject", "(Ljava/lang/Object;)V", w321, w321},
  {"java/io/ObjectOutputStream", "writeShort", "(I)V", w322, w322},
  {"java/io/ObjectOutputStream", "writeUTF", "(Ljava/lang/String;)V", w323, w323},
  {"java/io/ObjectOutputStream", "writeUnshared", "(Ljava/lang/Object;)V", w324, w324},
  {"java/io/ObjectStreamClass", "forClass", "()Ljava/lang/Class;", w325, w325},
  {"java/io/ObjectStreamClass", "getField", "(Ljava/lang/String;)Ljava/io/ObjectStreamField;", w326, w326},
  {"java/io/ObjectStreamClass", "getFields", "()[Ljava/io/ObjectStreamField;", w327, w327},
  {"java/io/ObjectStreamClass", "getName", "()Ljava/lang/String;", w328, w328},
  {"java/io/ObjectStreamClass", "getSerialVersionUID", "()J", w329, w329},
  {"java/io/ObjectStreamClass", "lookup", "(Ljava/lang/Class;)Ljava/io/ObjectStreamClass;", w330, w330},
  {"java/io/ObjectStreamClass", "lookupAny", "(Ljava/lang/Class;)Ljava/io/ObjectStreamClass;", w331, w331},
  {"java/io/ObjectStreamClass", "toString", "()Ljava/lang/String;", w332, w332},
  {"java/io/ObjectStreamField", "<init>", "(Ljava/lang/String;Ljava/lang/Class;)V", w333, w333},
  {"java/io/ObjectStreamField", "<init>", "(Ljava/lang/String;Ljava/lang/Class;Z)V", w334, w334},
  {"java/io/ObjectStreamField", "getName", "()Ljava/lang/String;", w335, w335},
  {"java/io/ObjectStreamField", "getOffset", "()I", w336, w336},
  {"java/io/ObjectStreamField", "getType", "()Ljava/lang/Class;", w337, w337},
  {"java/io/ObjectStreamField", "getTypeCode", "()C", w338, w338},
  {"java/io/ObjectStreamField", "getTypeString", "()Ljava/lang/String;", w339, w339},
  {"java/io/ObjectStreamField", "isPrimitive", "()Z", w340, w340},
  {"java/io/ObjectStreamField", "isUnshared", "()Z", w341, w341},
  {"java/io/ObjectStreamField", "toString", "()Ljava/lang/String;", w342, w342},
  {"java/io/OutputStream", "close", "()V", w343, w343},
  {"java/io/OutputStream", "flush", "()V", w344, w344},
  {"java/io/OutputStream", "write", "(I)V", w345, w345},
  {"java/io/OutputStream", "write", "([B)V", w346, w346},
  {"java/io/OutputStream", "write", "([BII)V", w347, w347},
  {"java/io/OutputStreamWriter", "<init>", "(Ljava/io/OutputStream;)V", w348, w348},
  {"java/io/OutputStreamWriter", "<init>", "(Ljava/io/OutputStream;Ljava/lang/String;)V", w349, w349},
  {"java/io/OutputStreamWriter", "<init>", "(Ljava/io/OutputStream;Ljava/nio/charset/Charset;)V", w350, w350},
  {"java/io/OutputStreamWriter", "close", "()V", w351, w351},
  {"java/io/OutputStreamWriter", "flush", "()V", w352, w352},
  {"java/io/OutputStreamWriter", "getEncoding", "()Ljava/lang/String;", w353, w353},
  {"java/io/OutputStreamWriter", "write", "(I)V", w354, w354},
  {"java/io/OutputStreamWriter", "write", "(Ljava/lang/String;)V", w355, w355},
  {"java/io/OutputStreamWriter", "write", "(Ljava/lang/String;II)V", w356, w356},
  {"java/io/OutputStreamWriter", "write", "([CII)V", w357, w357},
  {"java/io/PipedInputStream", "<init>", "()V", w358, w358},
  {"java/io/PipedInputStream", "<init>", "(I)V", w359, w359},
  {"java/io/PipedInputStream", "<init>", "(Ljava/io/PipedOutputStream;)V", w360, w360},
  {"java/io/PipedInputStream", "<init>", "(Ljava/io/PipedOutputStream;I)V", w361, w361},
  {"java/io/PipedInputStream", "connect", "(Ljava/io/PipedOutputStream;)V", w362, w362},
  {"java/io/PipedOutputStream", "<init>", "()V", w363, w363},
  {"java/io/PipedOutputStream", "<init>", "(Ljava/io/PipedInputStream;)V", w364, w364},
  {"java/io/PipedOutputStream", "connect", "(Ljava/io/PipedInputStream;)V", w365, w365},
  {"java/io/PipedReader", "<init>", "()V", w366, w366},
  {"java/io/PipedReader", "<init>", "(I)V", w367, w367},
  {"java/io/PipedReader", "<init>", "(Ljava/io/PipedWriter;)V", w368, w368},
  {"java/io/PipedReader", "<init>", "(Ljava/io/PipedWriter;I)V", w369, w369},
  {"java/io/PipedReader", "connect", "(Ljava/io/PipedWriter;)V", w370, w370},
  {"java/io/PipedReader", "ready", "()Z", w371, w371},
  {"java/io/PipedWriter", "<init>", "()V", w372, w372},
  {"java/io/PipedWriter", "<init>", "(Ljava/io/PipedReader;)V", w373, w373},
  {"java/io/PipedWriter", "connect", "(Ljava/io/PipedReader;)V", w374, w374},
  {"java/io/PrintStream", "<init>", "(Ljava/io/File;)V", w375, w375},
  {"java/io/PrintStream", "<init>", "(Ljava/io/File;Ljava/lang/String;)V", w376, w376},
  {"java/io/PrintStream", "<init>", "(Ljava/io/File;Ljava/nio/charset/Charset;)V", w377, w377},
  {"java/io/PrintStream", "<init>", "(Ljava/io/OutputStream;)V", w378, w378},
  {"java/io/PrintStream", "<init>", "(Ljava/io/OutputStream;Z)V", w379, w379},
  {"java/io/PrintStream", "<init>", "(Ljava/io/OutputStream;ZLjava/lang/String;)V", w380, w380},
  {"java/io/PrintStream", "<init>", "(Ljava/io/OutputStream;ZLjava/nio/charset/Charset;)V", w381, w381},
  {"java/io/PrintStream", "<init>", "(Ljava/lang/String;)V", w382, w382},
  {"java/io/PrintStream", "<init>", "(Ljava/lang/String;Ljava/lang/String;)V", w383, w383},
  {"java/io/PrintStream", "<init>", "(Ljava/lang/String;Ljava/nio/charset/Charset;)V", w384, w384},
  {"java/io/PrintStream", "append", "(C)Ljava/io/PrintStream;", w385, w385},
  {"java/io/PrintStream", "append", "(Ljava/lang/CharSequence;)Ljava/io/PrintStream;", w386, w386},
  {"java/io/PrintStream", "append", "(Ljava/lang/CharSequence;II)Ljava/io/PrintStream;", w387, w387},
  {"java/io/PrintStream", "charset", "()Ljava/nio/charset/Charset;", w388, w388},
  {"java/io/PrintStream", "checkError", "()Z", w389, w389},
  {"java/io/PrintStream", "close", "()V", w390, w390},
  {"java/io/PrintStream", "flush", "()V", w391, w391},
  {"java/io/PrintStream", "format", "(Ljava/lang/String;[Ljava/lang/Object;)Ljava/io/PrintStream;", w392, w392},
  {"java/io/PrintStream", "format", "(Ljava/util/Locale;Ljava/lang/String;[Ljava/lang/Object;)Ljava/io/PrintStream;", w393, w393},
  {"java/io/PrintStream", "print", "(C)V", w394, w394},
  {"java/io/PrintStream", "print", "(D)V", w395, w395},
  {"java/io/PrintStream", "print", "(F)V", w396, w396},
  {"java/io/PrintStream", "print", "(I)V", w397, w397},
  {"java/io/PrintStream", "print", "(J)V", w398, w398},
  {"java/io/PrintStream", "print", "(Ljava/lang/Object;)V", w399, w399},
  {"java/io/PrintStream", "print", "(Ljava/lang/String;)V", w400, w400},
  {"java/io/PrintStream", "print", "(Z)V", w401, w401},
  {"java/io/PrintStream", "print", "([C)V", w402, w402},
  {"java/io/PrintStream", "printf", "(Ljava/lang/String;[Ljava/lang/Object;)Ljava/io/PrintStream;", w403, w403},
  {"java/io/PrintStream", "printf", "(Ljava/util/Locale;Ljava/lang/String;[Ljava/lang/Object;)Ljava/io/PrintStream;", w404, w404},
  {"java/io/PrintStream", "println", "()V", w405, w405},
  {"java/io/PrintStream", "println", "(C)V", w406, w406},
  {"java/io/PrintStream", "println", "(D)V", w407, w407},
  {"java/io/PrintStream", "println", "(F)V", w408, w408},
  {"java/io/PrintStream", "println", "(I)V", w409, w409},
  {"java/io/PrintStream", "println", "(J)V", w410, w410},
  {"java/io/PrintStream", "println", "(Ljava/lang/Object;)V", w411, w411},
  {"java/io/PrintStream", "println", "(Ljava/lang/String;)V", w412, w412},
  {"java/io/PrintStream", "println", "(Z)V", w413, w413},
  {"java/io/PrintStream", "println", "([C)V", w414, w414},
  {"java/io/PrintStream", "write", "(I)V", w415, w415},
  {"java/io/PrintStream", "write", "([B)V", w416, w416},
  {"java/io/PrintStream", "write", "([BII)V", w417, w417},
  {"java/io/PrintStream", "writeBytes", "([B)V", w418, w418},
  {"java/io/PrintWriter", "<init>", "(Ljava/io/File;)V", w419, w419},
  {"java/io/PrintWriter", "<init>", "(Ljava/io/File;Ljava/lang/String;)V", w420, w420},
  {"java/io/PrintWriter", "<init>", "(Ljava/io/File;Ljava/nio/charset/Charset;)V", w421, w421},
  {"java/io/PrintWriter", "<init>", "(Ljava/io/OutputStream;)V", w422, w422},
  {"java/io/PrintWriter", "<init>", "(Ljava/io/OutputStream;Z)V", w423, w423},
  {"java/io/PrintWriter", "<init>", "(Ljava/io/OutputStream;ZLjava/nio/charset/Charset;)V", w424, w424},
  {"java/io/PrintWriter", "<init>", "(Ljava/io/Writer;)V", w425, w425},
  {"java/io/PrintWriter", "<init>", "(Ljava/io/Writer;Z)V", w426, w426},
  {"java/io/PrintWriter", "<init>", "(Ljava/lang/String;)V", w427, w427},
  {"java/io/PrintWriter", "<init>", "(Ljava/lang/String;Ljava/lang/String;)V", w428, w428},
  {"java/io/PrintWriter", "<init>", "(Ljava/lang/String;Ljava/nio/charset/Charset;)V", w429, w429},
  {"java/io/PrintWriter", "append", "(C)Ljava/io/PrintWriter;", w430, w430},
  {"java/io/PrintWriter", "append", "(Ljava/lang/CharSequence;)Ljava/io/PrintWriter;", w431, w431},
  {"java/io/PrintWriter", "append", "(Ljava/lang/CharSequence;II)Ljava/io/PrintWriter;", w432, w432},
  {"java/io/PrintWriter", "checkError", "()Z", w433, w433},
  {"java/io/PrintWriter", "close", "()V", w434, w434},
  {"java/io/PrintWriter", "flush", "()V", w435, w435},
  {"java/io/PrintWriter", "format", "(Ljava/lang/String;[Ljava/lang/Object;)Ljava/io/PrintWriter;", w436, w436},
  {"java/io/PrintWriter", "format", "(Ljava/util/Locale;Ljava/lang/String;[Ljava/lang/Object;)Ljava/io/PrintWriter;", w437, w437},
  {"java/io/PrintWriter", "print", "(C)V", w438, w438},
  {"java/io/PrintWriter", "print", "(D)V", w439, w439},
  {"java/io/PrintWriter", "print", "(F)V", w440, w440},
  {"java/io/PrintWriter", "print", "(I)V", w441, w441},
  {"java/io/PrintWriter", "print", "(J)V", w442, w442},
  {"java/io/PrintWriter", "print", "(Ljava/lang/Object;)V", w443, w443},
  {"java/io/PrintWriter", "print", "(Ljava/lang/String;)V", w444, w444},
  {"java/io/PrintWriter", "print", "(Z)V", w445, w445},
  {"java/io/PrintWriter", "print", "([C)V", w446, w446},
  {"java/io/PrintWriter", "printf", "(Ljava/lang/String;[Ljava/lang/Object;)Ljava/io/PrintWriter;", w447, w447},
  {"java/io/PrintWriter", "printf", "(Ljava/util/Locale;Ljava/lang/String;[Ljava/lang/Object;)Ljava/io/PrintWriter;", w448, w448},
  {"java/io/PrintWriter", "println", "()V", w449, w449},
  {"java/io/PrintWriter", "println", "(C)V", w450, w450},
  {"java/io/PrintWriter", "println", "(D)V", w451, w451},
  {"java/io/PrintWriter", "println", "(F)V", w452, w452},
  {"java/io/PrintWriter", "println", "(I)V", w453, w453},
  {"java/io/PrintWriter", "println", "(J)V", w454, w454},
  {"java/io/PrintWriter", "println", "(Ljava/lang/Object;)V", w455, w455},
  {"java/io/PrintWriter", "println", "(Ljava/lang/String;)V", w456, w456},
  {"java/io/PrintWriter", "println", "(Z)V", w457, w457},
  {"java/io/PrintWriter", "println", "([C)V", w458, w458},
  {"java/io/PrintWriter", "write", "(I)V", w459, w459},
  {"java/io/PrintWriter", "write", "(Ljava/lang/String;)V", w460, w460},
  {"java/io/PrintWriter", "write", "(Ljava/lang/String;II)V", w461, w461},
  {"java/io/PrintWriter", "write", "([C)V", w462, w462},
  {"java/io/PrintWriter", "write", "([CII)V", w463, w463},
  {"java/io/PushbackInputStream", "<init>", "(Ljava/io/InputStream;)V", w464, w464},
  {"java/io/PushbackInputStream", "<init>", "(Ljava/io/InputStream;I)V", w465, w465},
  {"java/io/PushbackInputStream", "unread", "(I)V", w466, w466},
  {"java/io/PushbackInputStream", "unread", "([B)V", w467, w467},
  {"java/io/PushbackInputStream", "unread", "([BII)V", w468, w468},
  {"java/io/PushbackReader", "<init>", "(Ljava/io/Reader;)V", w469, w469},
  {"java/io/PushbackReader", "<init>", "(Ljava/io/Reader;I)V", w470, w470},
  {"java/io/PushbackReader", "unread", "(I)V", w471, w471},
  {"java/io/PushbackReader", "unread", "([C)V", w472, w472},
  {"java/io/PushbackReader", "unread", "([CII)V", w473, w473},
  {"java/io/RandomAccessFile", "<init>", "(Ljava/io/File;Ljava/lang/String;)V", w474, w474},
  {"java/io/RandomAccessFile", "<init>", "(Ljava/lang/String;Ljava/lang/String;)V", w475, w475},
  {"java/io/RandomAccessFile", "close", "()V", w476, w476},
  {"java/io/RandomAccessFile", "getChannel", "()Ljava/nio/channels/FileChannel;", w477, w477},
  {"java/io/RandomAccessFile", "getFilePointer", "()J", w478, w478},
  {"java/io/RandomAccessFile", "length", "()J", w479, w479},
  {"java/io/RandomAccessFile", "read", "()I", w480, w480},
  {"java/io/RandomAccessFile", "read", "([B)I", w481, w481},
  {"java/io/RandomAccessFile", "read", "([BII)I", w482, w482},
  {"java/io/RandomAccessFile", "readFully", "([B)V", w483, w483},
  {"java/io/RandomAccessFile", "readFully", "([BII)V", w484, w484},
  {"java/io/RandomAccessFile", "seek", "(J)V", w485, w485},
  {"java/io/RandomAccessFile", "setLength", "(J)V", w486, w486},
  {"java/io/RandomAccessFile", "write", "(I)V", w487, w487},
  {"java/io/RandomAccessFile", "write", "([B)V", w488, w488},
  {"java/io/RandomAccessFile", "write", "([BII)V", w489, w489},
  {"java/io/Reader", "close", "()V", w490, w490},
  {"java/io/Reader", "mark", "(I)V", w491, w491},
  {"java/io/Reader", "markSupported", "()Z", w492, w492},
  {"java/io/Reader", "nullReader", "()Ljava/io/Reader;", w493, w493},
  {"java/io/Reader", "read", "()I", w494, w494},
  {"java/io/Reader", "read", "([C)I", w495, w495},
  {"java/io/Reader", "read", "([CII)I", w496, w496},
  {"java/io/Reader", "ready", "()Z", w497, w497},
  {"java/io/Reader", "reset", "()V", w498, w498},
  {"java/io/Reader", "skip", "(J)J", w499, w499},
  {"java/io/Reader", "transferTo", "(Ljava/io/Writer;)J", w500, w500},
  {"java/io/SequenceInputStream", "<init>", "(Ljava/io/InputStream;Ljava/io/InputStream;)V", w501, w501},
  {"java/io/SequenceInputStream", "<init>", "(Ljava/util/Enumeration;)V", w502, w502},
  {"java/io/StreamTokenizer", "<init>", "(Ljava/io/InputStream;)V", w503, w503},
  {"java/io/StreamTokenizer", "<init>", "(Ljava/io/Reader;)V", w504, w504},
  {"java/io/StreamTokenizer", "commentChar", "(I)V", w505, w505},
  {"java/io/StreamTokenizer", "eolIsSignificant", "(Z)V", w506, w506},
  {"java/io/StreamTokenizer", "lineno", "()I", w507, w507},
  {"java/io/StreamTokenizer", "lowerCaseMode", "(Z)V", w508, w508},
  {"java/io/StreamTokenizer", "nextToken", "()I", w509, w509},
  {"java/io/StreamTokenizer", "ordinaryChar", "(I)V", w510, w510},
  {"java/io/StreamTokenizer", "ordinaryChars", "(II)V", w511, w511},
  {"java/io/StreamTokenizer", "parseNumbers", "()V", w512, w512},
  {"java/io/StreamTokenizer", "pushBack", "()V", w513, w513},
  {"java/io/StreamTokenizer", "quoteChar", "(I)V", w514, w514},
  {"java/io/StreamTokenizer", "resetSyntax", "()V", w515, w515},
  {"java/io/StreamTokenizer", "slashSlashComments", "(Z)V", w516, w516},
  {"java/io/StreamTokenizer", "slashStarComments", "(Z)V", w517, w517},
  {"java/io/StreamTokenizer", "toString", "()Ljava/lang/String;", w518, w518},
  {"java/io/StreamTokenizer", "whitespaceChars", "(II)V", w519, w519},
  {"java/io/StreamTokenizer", "wordChars", "(II)V", w520, w520},
  {"java/io/StringReader", "<init>", "(Ljava/lang/String;)V", w521, w521},
  {"java/io/StringWriter", "<init>", "()V", w522, w522},
  {"java/io/StringWriter", "<init>", "(I)V", w523, w523},
  {"java/io/StringWriter", "append", "(C)Ljava/io/StringWriter;", w524, w524},
  {"java/io/StringWriter", "append", "(Ljava/lang/CharSequence;)Ljava/io/StringWriter;", w525, w525},
  {"java/io/StringWriter", "append", "(Ljava/lang/CharSequence;II)Ljava/io/StringWriter;", w526, w526},
  {"java/io/StringWriter", "getBuffer", "()Ljava/lang/StringBuffer;", w527, w527},
  {"java/io/UncheckedIOException", "<init>", "(Ljava/io/IOException;)V", w528, w528},
  {"java/io/UncheckedIOException", "<init>", "(Ljava/lang/String;Ljava/io/IOException;)V", w529, w529},
  {"java/io/UncheckedIOException", "getCause", "()Ljava/io/IOException;", w530, w530},
  {"java/io/Writer", "append", "(C)Ljava/io/Writer;", w531, w531},
  {"java/io/Writer", "append", "(Ljava/lang/CharSequence;)Ljava/io/Writer;", w532, w532},
  {"java/io/Writer", "append", "(Ljava/lang/CharSequence;II)Ljava/io/Writer;", w533, w533},
  {"java/io/Writer", "close", "()V", w534, w534},
  {"java/io/Writer", "flush", "()V", w535, w535},
  {"java/io/Writer", "toString", "()Ljava/lang/String;", w536, w536},
  {"java/io/Writer", "write", "(C)V", w537, w537},
  {"java/io/Writer", "write", "(I)V", w538, w538},
  {"java/io/Writer", "write", "(Ljava/lang/String;)V", w539, w539},
  {"java/io/Writer", "write", "(Ljava/lang/String;II)V", w540, w540},
  {"java/io/Writer", "write", "([C)V", w541, w541},
  {"java/io/Writer", "write", "([CII)V", w542, w542},
  {"java/lang/AbstractMethodError", "<init>", "()V", w543, w543},
  {"java/lang/AbstractMethodError", "<init>", "(Ljava/lang/String;)V", w544, w544},
  {"java/lang/AssertionError", "<init>", "(Ljava/lang/Object;)V", w545, w545},
  {"java/lang/Boolean", "<init>", "(Z)V", w546, w546},
  {"java/lang/Boolean", "booleanValue", "()Z", w547, w547},
  {"java/lang/Boolean", "equals", "(Ljava/lang/Object;)Z", w548, w548},
  {"java/lang/Boolean", "hashCode", "()I", w549, w549},
  {"java/lang/Boolean", "parseBoolean", "(Ljava/lang/String;)Z", w550, w550},
  {"java/lang/Boolean", "toString", "()Ljava/lang/String;", w551, w551},
  {"java/lang/Boolean", "toString", "(Z)Ljava/lang/String;", w552, w552},
  {"java/lang/Boolean", "valueOf", "(Ljava/lang/String;)Ljava/lang/Boolean;", w553, w553},
  {"java/lang/Boolean", "valueOf", "(Z)Ljava/lang/Boolean;", w554, w554},
  {"java/lang/BootstrapMethodError", "<init>", "()V", w555, w555},
  {"java/lang/BootstrapMethodError", "<init>", "(Ljava/lang/String;)V", w556, w556},
  {"java/lang/Byte", "<init>", "(B)V", w557, w557},
  {"java/lang/Byte", "byteValue", "()B", w558, w558},
  {"java/lang/Byte", "equals", "(Ljava/lang/Object;)Z", w559, w559},
  {"java/lang/Byte", "hashCode", "()I", w560, w560},
  {"java/lang/Byte", "parseByte", "(Ljava/lang/String;)B", w561, w561},
  {"java/lang/Byte", "parseByte", "(Ljava/lang/String;I)B", w562, w562},
  {"java/lang/Byte", "toString", "()Ljava/lang/String;", w563, w563},
  {"java/lang/Byte", "toString", "(B)Ljava/lang/String;", w564, w564},
  {"java/lang/Byte", "valueOf", "(B)Ljava/lang/Byte;", w565, w565},
  {"java/lang/CharSequence", "charAt", "(I)C", w566, w566},
  {"java/lang/CharSequence", "length", "()I", w567, w567},
  {"java/lang/Character", "<init>", "(C)V", w568, w568},
  {"java/lang/Character", "charCount", "(I)I", w569, w569},
  {"java/lang/Character", "charValue", "()C", w570, w570},
  {"java/lang/Character", "codePointAt", "(Ljava/lang/CharSequence;I)I", w571, w571},
  {"java/lang/Character", "codePointAt", "([CI)I", w572, w572},
  {"java/lang/Character", "codePointAt", "([CII)I", w573, w573},
  {"java/lang/Character", "codePointBefore", "(Ljava/lang/CharSequence;I)I", w574, w574},
  {"java/lang/Character", "codePointBefore", "([CI)I", w575, w575},
  {"java/lang/Character", "codePointBefore", "([CII)I", w576, w576},
  {"java/lang/Character", "codePointCount", "(Ljava/lang/CharSequence;II)I", w577, w577},
  {"java/lang/Character", "codePointCount", "([CII)I", w578, w578},
  {"java/lang/Character", "compare", "(CC)I", w579, w579},
  {"java/lang/Character", "digit", "(CI)I", w580, w580},
  {"java/lang/Character", "digit", "(II)I", w581, w581},
  {"java/lang/Character", "equals", "(Ljava/lang/Object;)Z", w582, w582},
  {"java/lang/Character", "forDigit", "(II)C", w583, w583},
  {"java/lang/Character", "getDirectionality", "(C)B", w584, w584},
  {"java/lang/Character", "getDirectionality", "(I)B", w585, w585},
  {"java/lang/Character", "getNumericValue", "(C)I", w586, w586},
  {"java/lang/Character", "getNumericValue", "(I)I", w587, w587},
  {"java/lang/Character", "getType", "(C)I", w588, w588},
  {"java/lang/Character", "getType", "(I)I", w589, w589},
  {"java/lang/Character", "hashCode", "()I", w590, w590},
  {"java/lang/Character", "hashCode", "(C)I", w591, w591},
  {"java/lang/Character", "highSurrogate", "(I)C", w592, w592},
  {"java/lang/Character", "isAlphabetic", "(C)Z", w593, w593},
  {"java/lang/Character", "isAlphabetic", "(I)Z", w594, w594},
  {"java/lang/Character", "isBmpCodePoint", "(I)Z", w595, w595},
  {"java/lang/Character", "isDefined", "(C)Z", w596, w596},
  {"java/lang/Character", "isDefined", "(I)Z", w597, w597},
  {"java/lang/Character", "isDigit", "(C)Z", w598, w598},
  {"java/lang/Character", "isDigit", "(I)Z", w599, w599},
  {"java/lang/Character", "isEmoji", "(C)Z", w600, w600},
  {"java/lang/Character", "isEmoji", "(I)Z", w601, w601},
  {"java/lang/Character", "isEmojiComponent", "(C)Z", w602, w602},
  {"java/lang/Character", "isEmojiComponent", "(I)Z", w603, w603},
  {"java/lang/Character", "isEmojiModifier", "(C)Z", w604, w604},
  {"java/lang/Character", "isEmojiModifier", "(I)Z", w605, w605},
  {"java/lang/Character", "isEmojiModifierBase", "(C)Z", w606, w606},
  {"java/lang/Character", "isEmojiModifierBase", "(I)Z", w607, w607},
  {"java/lang/Character", "isEmojiPresentation", "(C)Z", w608, w608},
  {"java/lang/Character", "isEmojiPresentation", "(I)Z", w609, w609},
  {"java/lang/Character", "isExtendedPictographic", "(C)Z", w610, w610},
  {"java/lang/Character", "isExtendedPictographic", "(I)Z", w611, w611},
  {"java/lang/Character", "isHighSurrogate", "(C)Z", w612, w612},
  {"java/lang/Character", "isISOControl", "(C)Z", w613, w613},
  {"java/lang/Character", "isISOControl", "(I)Z", w614, w614},
  {"java/lang/Character", "isIdentifierIgnorable", "(C)Z", w615, w615},
  {"java/lang/Character", "isIdentifierIgnorable", "(I)Z", w616, w616},
  {"java/lang/Character", "isIdeographic", "(C)Z", w617, w617},
  {"java/lang/Character", "isIdeographic", "(I)Z", w618, w618},
  {"java/lang/Character", "isJavaIdentifierPart", "(C)Z", w619, w619},
  {"java/lang/Character", "isJavaIdentifierPart", "(I)Z", w620, w620},
  {"java/lang/Character", "isJavaIdentifierStart", "(C)Z", w621, w621},
  {"java/lang/Character", "isJavaIdentifierStart", "(I)Z", w622, w622},
  {"java/lang/Character", "isJavaLetter", "(C)Z", w623, w623},
  {"java/lang/Character", "isJavaLetter", "(I)Z", w624, w624},
  {"java/lang/Character", "isJavaLetterOrDigit", "(C)Z", w625, w625},
  {"java/lang/Character", "isJavaLetterOrDigit", "(I)Z", w626, w626},
  {"java/lang/Character", "isLetter", "(C)Z", w627, w627},
  {"java/lang/Character", "isLetter", "(I)Z", w628, w628},
  {"java/lang/Character", "isLetterOrDigit", "(C)Z", w629, w629},
  {"java/lang/Character", "isLetterOrDigit", "(I)Z", w630, w630},
  {"java/lang/Character", "isLowSurrogate", "(C)Z", w631, w631},
  {"java/lang/Character", "isLowerCase", "(C)Z", w632, w632},
  {"java/lang/Character", "isLowerCase", "(I)Z", w633, w633},
  {"java/lang/Character", "isMirrored", "(C)Z", w634, w634},
  {"java/lang/Character", "isMirrored", "(I)Z", w635, w635},
  {"java/lang/Character", "isSpace", "(C)Z", w636, w636},
  {"java/lang/Character", "isSpace", "(I)Z", w637, w637},
  {"java/lang/Character", "isSpaceChar", "(C)Z", w638, w638},
  {"java/lang/Character", "isSpaceChar", "(I)Z", w639, w639},
  {"java/lang/Character", "isSupplementaryCodePoint", "(I)Z", w640, w640},
  {"java/lang/Character", "isSurrogate", "(C)Z", w641, w641},
  {"java/lang/Character", "isSurrogatePair", "(CC)Z", w642, w642},
  {"java/lang/Character", "isTitleCase", "(C)Z", w643, w643},
  {"java/lang/Character", "isTitleCase", "(I)Z", w644, w644},
  {"java/lang/Character", "isUnicodeIdentifierPart", "(C)Z", w645, w645},
  {"java/lang/Character", "isUnicodeIdentifierPart", "(I)Z", w646, w646},
  {"java/lang/Character", "isUnicodeIdentifierStart", "(C)Z", w647, w647},
  {"java/lang/Character", "isUnicodeIdentifierStart", "(I)Z", w648, w648},
  {"java/lang/Character", "isUpperCase", "(C)Z", w649, w649},
  {"java/lang/Character", "isUpperCase", "(I)Z", w650, w650},
  {"java/lang/Character", "isValidCodePoint", "(I)Z", w651, w651},
  {"java/lang/Character", "isWhitespace", "(C)Z", w652, w652},
  {"java/lang/Character", "isWhitespace", "(I)Z", w653, w653},
  {"java/lang/Character", "lowSurrogate", "(I)C", w654, w654},
  {"java/lang/Character", "offsetByCodePoints", "(Ljava/lang/CharSequence;II)I", w655, w655},
  {"java/lang/Character", "offsetByCodePoints", "([CIIII)I", w656, w656},
  {"java/lang/Character", "reverseBytes", "(C)C", w657, w657},
  {"java/lang/Character", "toChars", "(I)[C", w658, w658},
  {"java/lang/Character", "toChars", "(I[CI)I", w659, w659},
  {"java/lang/Character", "toCodePoint", "(CC)I", w660, w660},
  {"java/lang/Character", "toLowerCase", "(C)C", w661, w661},
  {"java/lang/Character", "toLowerCase", "(I)I", w662, w662},
  {"java/lang/Character", "toString", "()Ljava/lang/String;", w663, w663},
  {"java/lang/Character", "toString", "(C)Ljava/lang/String;", w664, w664},
  {"java/lang/Character", "toString", "(I)Ljava/lang/String;", w665, w665},
  {"java/lang/Character", "toTitleCase", "(C)C", w666, w666},
  {"java/lang/Character", "toTitleCase", "(I)I", w667, w667},
  {"java/lang/Character", "toUpperCase", "(C)C", w668, w668},
  {"java/lang/Character", "toUpperCase", "(I)I", w669, w669},
  {"java/lang/Character", "valueOf", "(C)Ljava/lang/Character;", w670, w670},
  {"java/lang/Class", "asSubclass", "(Ljava/lang/Class;)Ljava/lang/Class;", w671, w671},
  {"java/lang/Class", "cast", "(Ljava/lang/Object;)Ljava/lang/Object;", w672, w672},
  {"java/lang/Class", "desiredAssertionStatus", "()Z", w673, w673},
  {"java/lang/Class", "forName", "(Ljava/lang/String;)Ljava/lang/Class;", w674, w674},
  {"java/lang/Class", "forName", "(Ljava/lang/String;ZLjava/lang/ClassLoader;)Ljava/lang/Class;", w675, w675},
  {"java/lang/Class", "getAnnotatedInterfaces", "()[Ljava/lang/reflect/AnnotatedType;", w676, w676},
  {"java/lang/Class", "getAnnotatedSuperclass", "()Ljava/lang/reflect/AnnotatedType;", w677, w677},
  {"java/lang/Class", "getAnnotation", "(Ljava/lang/Class;)Ljava/lang/annotation/Annotation;", w678, w678},
  {"java/lang/Class", "getAnnotations", "()[Ljava/lang/annotation/Annotation;", w679, w679},
  {"java/lang/Class", "getAnnotationsByType", "(Ljava/lang/Class;)[Ljava/lang/annotation/Annotation;", w680, w680},
  {"java/lang/Class", "getCanonicalName", "()Ljava/lang/String;", w681, w681},
  {"java/lang/Class", "getClassLoader", "()Ljava/lang/ClassLoader;", w682, w682},
  {"java/lang/Class", "getClasses", "()[Ljava/lang/Class;", w683, w683},
  {"java/lang/Class", "getComponentType", "()Ljava/lang/Class;", w684, w684},
  {"java/lang/Class", "getConstructor", "([Ljava/lang/Class;)Ljava/lang/reflect/Constructor;", w685, w685},
  {"java/lang/Class", "getConstructors", "()[Ljava/lang/reflect/Constructor;", w686, w686},
  {"java/lang/Class", "getDeclaredAnnotations", "()[Ljava/lang/annotation/Annotation;", w687, w687},
  {"java/lang/Class", "getDeclaredAnnotationsByType", "(Ljava/lang/Class;)[Ljava/lang/annotation/Annotation;", w688, w688},
  {"java/lang/Class", "getDeclaredClasses", "()[Ljava/lang/Class;", w689, w689},
  {"java/lang/Class", "getDeclaredConstructor", "([Ljava/lang/Class;)Ljava/lang/reflect/Constructor;", w690, w690},
  {"java/lang/Class", "getDeclaredConstructors", "()[Ljava/lang/reflect/Constructor;", w691, w691},
  {"java/lang/Class", "getDeclaredField", "(Ljava/lang/String;)Ljava/lang/reflect/Field;", w692, w692},
  {"java/lang/Class", "getDeclaredFields", "()[Ljava/lang/reflect/Field;", w693, w693},
  {"java/lang/Class", "getDeclaredMethod", "(Ljava/lang/String;[Ljava/lang/Class;)Ljava/lang/reflect/Method;", w694, w694},
  {"java/lang/Class", "getDeclaredMethods", "()[Ljava/lang/reflect/Method;", w695, w695},
  {"java/lang/Class", "getDeclaringClass", "()Ljava/lang/Class;", w696, w696},
  {"java/lang/Class", "getEnclosingClass", "()Ljava/lang/Class;", w697, w697},
  {"java/lang/Class", "getEnclosingConstructor", "()Ljava/lang/reflect/Constructor;", w698, w698},
  {"java/lang/Class", "getEnclosingMethod", "()Ljava/lang/reflect/Method;", w699, w699},
  {"java/lang/Class", "getEnumConstants", "()[Ljava/lang/Object;", w700, w700},
  {"java/lang/Class", "getField", "(Ljava/lang/String;)Ljava/lang/reflect/Field;", w701, w701},
  {"java/lang/Class", "getFields", "()[Ljava/lang/reflect/Field;", w702, w702},
  {"java/lang/Class", "getGenericInterfaces", "()[Ljava/lang/reflect/Type;", w703, w703},
  {"java/lang/Class", "getGenericSuperclass", "()Ljava/lang/reflect/Type;", w704, w704},
  {"java/lang/Class", "getInterfaces", "()[Ljava/lang/Class;", w705, w705},
  {"java/lang/Class", "getMethod", "(Ljava/lang/String;[Ljava/lang/Class;)Ljava/lang/reflect/Method;", w706, w706},
  {"java/lang/Class", "getMethods", "()[Ljava/lang/reflect/Method;", w707, w707},
  {"java/lang/Class", "getModifiers", "()I", w708, w708},
  {"java/lang/Class", "getModule", "()Ljava/lang/Module;", w709, w709},
  {"java/lang/Class", "getName", "()Ljava/lang/String;", w710, w710},
  {"java/lang/Class", "getNestHost", "()Ljava/lang/Class;", w711, w711},
  {"java/lang/Class", "getNestMembers", "()[Ljava/lang/Class;", w712, w712},
  {"java/lang/Class", "getPackage", "()Ljava/lang/Package;", w713, w713},
  {"java/lang/Class", "getPackageName", "()Ljava/lang/String;", w714, w714},
  {"java/lang/Class", "getPermittedSubclasses", "()[Ljava/lang/Class;", w715, w715},
  {"java/lang/Class", "getProtectionDomain", "()Ljava/security/ProtectionDomain;", w716, w716},
  {"java/lang/Class", "getRecordComponents", "()[Ljava/lang/reflect/RecordComponent;", w717, w717},
  {"java/lang/Class", "getResource", "(Ljava/lang/String;)Ljava/net/URL;", w718, w718},
  {"java/lang/Class", "getResourceAsStream", "(Ljava/lang/String;)Ljava/io/InputStream;", w719, w719},
  {"java/lang/Class", "getSigners", "()[Ljava/lang/Object;", w720, w720},
  {"java/lang/Class", "getSimpleName", "()Ljava/lang/String;", w721, w721},
  {"java/lang/Class", "getSuperclass", "()Ljava/lang/Class;", w722, w722},
  {"java/lang/Class", "getTypeName", "()Ljava/lang/String;", w723, w723},
  {"java/lang/Class", "getTypeParameters", "()[Ljava/lang/reflect/TypeVariable;", w724, w724},
  {"java/lang/Class", "isAnnotation", "()Z", w725, w725},
  {"java/lang/Class", "isAnnotationPresent", "(Ljava/lang/Class;)Z", w726, w726},
  {"java/lang/Class", "isAnonymousClass", "()Z", w727, w727},
  {"java/lang/Class", "isArray", "()Z", w728, w728},
  {"java/lang/Class", "isAssignableFrom", "(Ljava/lang/Class;)Z", w729, w729},
  {"java/lang/Class", "isEnum", "()Z", w730, w730},
  {"java/lang/Class", "isHidden", "()Z", w2760, w2760},
  {"java/lang/Class", "isInstance", "(Ljava/lang/Object;)Z", w731, w731},
  {"java/lang/Class", "isInterface", "()Z", w732, w732},
  {"java/lang/Class", "isLocalClass", "()Z", w733, w733},
  {"java/lang/Class", "isMemberClass", "()Z", w734, w734},
  {"java/lang/Class", "isNestmateOf", "(Ljava/lang/Class;)Z", w735, w735},
  {"java/lang/Class", "isPrimitive", "()Z", w736, w736},
  {"java/lang/Class", "isRecord", "()Z", w737, w737},
  {"java/lang/Class", "isSealed", "()Z", w738, w738},
  {"java/lang/Class", "isSynthetic", "()Z", w739, w739},
  {"java/lang/Class", "newInstance", "()Ljava/lang/Object;", w740, w740},
  {"java/lang/ClassLoader", "<init>", "()V", w741, w741},
  {"java/lang/ClassLoader", "<init>", "(Ljava/lang/ClassLoader;)V", w742, w742},
  {"java/lang/ClassLoader", "<init>", "(Ljava/lang/String;Ljava/lang/ClassLoader;)V", w743, w743},
  {"java/lang/ClassLoader", "defineClass", "(Ljava/lang/String;[BII)Ljava/lang/Class;", w744, w744},
  {"java/lang/ClassLoader", "defineClass", "(Ljava/lang/String;[BIILjava/security/ProtectionDomain;)Ljava/lang/Class;", w745, w745},
  {"java/lang/ClassLoader", "definePackage", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/net/URL;)Ljava/lang/Package;", w746, w746},
  {"java/lang/ClassLoader", "findClass", "(Ljava/lang/String;)Ljava/lang/Class;", w747, w748},
  {"java/lang/ClassLoader", "findLoadedClass", "(Ljava/lang/String;)Ljava/lang/Class;", w749, w749},
  {"java/lang/ClassLoader", "findResource", "(Ljava/lang/String;)Ljava/net/URL;", w750, w751},
  {"java/lang/ClassLoader", "findResources", "(Ljava/lang/String;)Ljava/util/Enumeration;", w752, w753},
  {"java/lang/ClassLoader", "getDefinedPackage", "(Ljava/lang/String;)Ljava/lang/Package;", w754, w754},
  {"java/lang/ClassLoader", "getDefinedPackages", "()[Ljava/lang/Package;", w755, w755},
  {"java/lang/ClassLoader", "getName", "()Ljava/lang/String;", w2801, w2802},
  {"java/lang/ClassLoader", "getPackage", "(Ljava/lang/String;)Ljava/lang/Package;", w756, w756},
  {"java/lang/ClassLoader", "getPackages", "()[Ljava/lang/Package;", w757, w757},
  {"java/lang/ClassLoader", "getParent", "()Ljava/lang/ClassLoader;", w758, w758},
  {"java/lang/ClassLoader", "getPlatformClassLoader", "()Ljava/lang/ClassLoader;", w759, w759},
  {"java/lang/ClassLoader", "getResource", "(Ljava/lang/String;)Ljava/net/URL;", w760, w761},
  {"java/lang/ClassLoader", "getResourceAsStream", "(Ljava/lang/String;)Ljava/io/InputStream;", w762, w763},
  {"java/lang/ClassLoader", "getResources", "(Ljava/lang/String;)Ljava/util/Enumeration;", w764, w765},
  {"java/lang/ClassLoader", "getSystemClassLoader", "()Ljava/lang/ClassLoader;", w766, w766},
  {"java/lang/ClassLoader", "getSystemResource", "(Ljava/lang/String;)Ljava/net/URL;", w767, w767},
  {"java/lang/ClassLoader", "getSystemResourceAsStream", "(Ljava/lang/String;)Ljava/io/InputStream;", w768, w768},
  {"java/lang/ClassLoader", "getSystemResources", "(Ljava/lang/String;)Ljava/util/Enumeration;", w769, w769},
  {"java/lang/ClassLoader", "getUnnamedModule", "()Ljava/lang/Module;", w770, w770},
  {"java/lang/ClassLoader", "isRegisteredAsParallelCapable", "()Z", w771, w771},
  {"java/lang/ClassLoader", "loadClass", "(Ljava/lang/String;)Ljava/lang/Class;", w772, w773},
  {"java/lang/ClassLoader", "loadClass", "(Ljava/lang/String;Z)Ljava/lang/Class;", w774, w775},
  {"java/lang/ClassLoader", "registerAsParallelCapable", "()Z", w776, w776},
  {"java/lang/ClassLoader", "resolveClass", "(Ljava/lang/Class;)V", w777, w777},
  {"java/lang/ClassLoader", "setSigners", "(Ljava/lang/Class;[Ljava/lang/Object;)V", w778, w778},
  {"java/lang/Double", "<init>", "(D)V", w779, w779},
  {"java/lang/Double", "compare", "(DD)I", w780, w780},
  {"java/lang/Double", "doubleToLongBits", "(D)J", w781, w781},
  {"java/lang/Double", "doubleToRawLongBits", "(D)J", w782, w782},
  {"java/lang/Double", "doubleValue", "()D", w783, w783},
  {"java/lang/Double", "equals", "(Ljava/lang/Object;)Z", w784, w784},
  {"java/lang/Double", "hashCode", "()I", w785, w785},
  {"java/lang/Double", "isFinite", "(D)Z", w786, w786},
  {"java/lang/Double", "isInfinite", "()Z", w787, w787},
  {"java/lang/Double", "isInfinite", "(D)Z", w788, w788},
  {"java/lang/Double", "isNaN", "()Z", w789, w789},
  {"java/lang/Double", "isNaN", "(D)Z", w790, w790},
  {"java/lang/Double", "longBitsToDouble", "(J)D", w791, w791},
  {"java/lang/Double", "parseDouble", "(Ljava/lang/String;)D", w792, w792},
  {"java/lang/Double", "toString", "()Ljava/lang/String;", w793, w793},
  {"java/lang/Double", "toString", "(D)Ljava/lang/String;", w794, w794},
  {"java/lang/Double", "valueOf", "(D)Ljava/lang/Double;", w795, w795},
  {"java/lang/Double", "valueOf", "(Ljava/lang/String;)Ljava/lang/Double;", w796, w796},
  {"java/lang/Enum", "<init>", "(Ljava/lang/String;I)V", w797, w797},
  {"java/lang/Enum", "compareTo", "(Ljava/lang/Enum;)I", w798, w798},
  {"java/lang/Enum", "equals", "(Ljava/lang/Object;)Z", w799, w799},
  {"java/lang/Enum", "name", "()Ljava/lang/String;", w800, w800},
  {"java/lang/Enum", "ordinal", "()I", w801, w801},
  {"java/lang/Enum", "toString", "()Ljava/lang/String;", w802, w802},
  {"java/lang/Enum", "valueOf", "(Ljava/lang/Class;Ljava/lang/String;)Ljava/lang/Enum;", w803, w803},
  {"java/lang/ExceptionInInitializerError", "<init>", "()V", w804, w804},
  {"java/lang/ExceptionInInitializerError", "<init>", "(Ljava/lang/Throwable;)V", w805, w805},
  {"java/lang/ExceptionInInitializerError", "getException", "()Ljava/lang/Throwable;", w806, w806},
  {"java/lang/Float", "<init>", "(F)V", w807, w807},
  {"java/lang/Float", "compare", "(FF)I", w808, w808},
  {"java/lang/Float", "equals", "(Ljava/lang/Object;)Z", w809, w809},
  {"java/lang/Float", "floatToIntBits", "(F)I", w810, w810},
  {"java/lang/Float", "floatToRawIntBits", "(F)I", w811, w811},
  {"java/lang/Float", "floatValue", "()F", w812, w812},
  {"java/lang/Float", "hashCode", "()I", w813, w813},
  {"java/lang/Float", "intBitsToFloat", "(I)F", w814, w814},
  {"java/lang/Float", "isFinite", "(F)Z", w815, w815},
  {"java/lang/Float", "isInfinite", "()Z", w816, w816},
  {"java/lang/Float", "isInfinite", "(F)Z", w817, w817},
  {"java/lang/Float", "isNaN", "()Z", w818, w818},
  {"java/lang/Float", "isNaN", "(F)Z", w819, w819},
  {"java/lang/Float", "parseFloat", "(Ljava/lang/String;)F", w820, w820},
  {"java/lang/Float", "toString", "()Ljava/lang/String;", w821, w821},
  {"java/lang/Float", "toString", "(F)Ljava/lang/String;", w822, w822},
  {"java/lang/Float", "valueOf", "(F)Ljava/lang/Float;", w823, w823},
  {"java/lang/Float", "valueOf", "(Ljava/lang/String;)Ljava/lang/Float;", w824, w824},
  {"java/lang/IllegalAccessError", "<init>", "()V", w825, w825},
  {"java/lang/IllegalAccessError", "<init>", "(Ljava/lang/String;)V", w826, w826},
  {"java/lang/IncompatibleClassChangeError", "<init>", "()V", w827, w827},
  {"java/lang/IncompatibleClassChangeError", "<init>", "(Ljava/lang/String;)V", w828, w828},
  {"java/lang/InstantiationError", "<init>", "()V", w829, w829},
  {"java/lang/InstantiationError", "<init>", "(Ljava/lang/String;)V", w830, w830},
  {"java/lang/Integer", "<init>", "(I)V", w831, w831},
  {"java/lang/Integer", "bitCount", "(I)I", w832, w832},
  {"java/lang/Integer", "compare", "(II)I", w833, w833},
  {"java/lang/Integer", "compareUnsigned", "(II)I", w834, w834},
  {"java/lang/Integer", "decode", "(Ljava/lang/String;)Ljava/lang/Integer;", w835, w835},
  {"java/lang/Integer", "divideUnsigned", "(II)I", w836, w836},
  {"java/lang/Integer", "equals", "(Ljava/lang/Object;)Z", w837, w837},
  {"java/lang/Integer", "hashCode", "()I", w838, w838},
  {"java/lang/Integer", "highestOneBit", "(I)I", w839, w839},
  {"java/lang/Integer", "intValue", "()I", w840, w840},
  {"java/lang/Integer", "lowestOneBit", "(I)I", w841, w841},
  {"java/lang/Integer", "max", "(II)I", w842, w842},
  {"java/lang/Integer", "min", "(II)I", w843, w843},
  {"java/lang/Integer", "numberOfLeadingZeros", "(I)I", w844, w844},
  {"java/lang/Integer", "numberOfTrailingZeros", "(I)I", w845, w845},
  {"java/lang/Integer", "parseInt", "(Ljava/lang/String;)I", w846, w846},
  {"java/lang/Integer", "parseInt", "(Ljava/lang/String;I)I", w847, w847},
  {"java/lang/Integer", "parseUnsignedInt", "(Ljava/lang/String;)I", w848, w848},
  {"java/lang/Integer", "parseUnsignedInt", "(Ljava/lang/String;I)I", w849, w849},
  {"java/lang/Integer", "remainderUnsigned", "(II)I", w850, w850},
  {"java/lang/Integer", "reverse", "(I)I", w851, w851},
  {"java/lang/Integer", "reverseBytes", "(I)I", w852, w852},
  {"java/lang/Integer", "rotateLeft", "(II)I", w853, w853},
  {"java/lang/Integer", "rotateRight", "(II)I", w854, w854},
  {"java/lang/Integer", "signum", "(I)I", w855, w855},
  {"java/lang/Integer", "sum", "(II)I", w856, w856},
  {"java/lang/Integer", "toBinaryString", "(I)Ljava/lang/String;", w857, w857},
  {"java/lang/Integer", "toHexString", "(I)Ljava/lang/String;", w858, w858},
  {"java/lang/Integer", "toOctalString", "(I)Ljava/lang/String;", w859, w859},
  {"java/lang/Integer", "toString", "()Ljava/lang/String;", w860, w860},
  {"java/lang/Integer", "toString", "(I)Ljava/lang/String;", w861, w861},
  {"java/lang/Integer", "toString", "(II)Ljava/lang/String;", w862, w862},
  {"java/lang/Integer", "toUnsignedLong", "(I)J", w863, w863},
  {"java/lang/Integer", "toUnsignedString", "(I)Ljava/lang/String;", w864, w864},
  {"java/lang/Integer", "toUnsignedString", "(II)Ljava/lang/String;", w865, w865},
  {"java/lang/Integer", "valueOf", "(I)Ljava/lang/Integer;", w866, w866},
  {"java/lang/Integer", "valueOf", "(Ljava/lang/String;)Ljava/lang/Integer;", w867, w867},
  {"java/lang/Long", "<init>", "(J)V", w868, w868},
  {"java/lang/Long", "bitCount", "(J)I", w869, w869},
  {"java/lang/Long", "compare", "(JJ)I", w870, w870},
  {"java/lang/Long", "compareUnsigned", "(JJ)I", w871, w871},
  {"java/lang/Long", "decode", "(Ljava/lang/String;)Ljava/lang/Long;", w872, w872},
  {"java/lang/Long", "divideUnsigned", "(JJ)J", w873, w873},
  {"java/lang/Long", "equals", "(Ljava/lang/Object;)Z", w874, w874},
  {"java/lang/Long", "hashCode", "()I", w875, w875},
  {"java/lang/Long", "highestOneBit", "(J)J", w876, w876},
  {"java/lang/Long", "longValue", "()J", w877, w877},
  {"java/lang/Long", "lowestOneBit", "(J)J", w878, w878},
  {"java/lang/Long", "max", "(JJ)J", w879, w879},
  {"java/lang/Long", "min", "(JJ)J", w880, w880},
  {"java/lang/Long", "numberOfLeadingZeros", "(J)I", w881, w881},
  {"java/lang/Long", "numberOfTrailingZeros", "(J)I", w882, w882},
  {"java/lang/Long", "parseLong", "(Ljava/lang/String;)J", w883, w883},
  {"java/lang/Long", "parseLong", "(Ljava/lang/String;I)J", w884, w884},
  {"java/lang/Long", "parseUnsignedLong", "(Ljava/lang/String;)J", w885, w885},
  {"java/lang/Long", "parseUnsignedLong", "(Ljava/lang/String;I)J", w886, w886},
  {"java/lang/Long", "remainderUnsigned", "(JJ)J", w887, w887},
  {"java/lang/Long", "reverse", "(J)J", w888, w888},
  {"java/lang/Long", "reverseBytes", "(J)J", w889, w889},
  {"java/lang/Long", "rotateLeft", "(JI)J", w890, w890},
  {"java/lang/Long", "rotateRight", "(JI)J", w891, w891},
  {"java/lang/Long", "signum", "(J)I", w892, w892},
  {"java/lang/Long", "sum", "(JJ)J", w893, w893},
  {"java/lang/Long", "toHexString", "(J)Ljava/lang/String;", w894, w894},
  {"java/lang/Long", "toString", "()Ljava/lang/String;", w895, w895},
  {"java/lang/Long", "toString", "(J)Ljava/lang/String;", w896, w896},
  {"java/lang/Long", "toString", "(JI)Ljava/lang/String;", w897, w897},
  {"java/lang/Long", "toUnsignedString", "(J)Ljava/lang/String;", w898, w898},
  {"java/lang/Long", "toUnsignedString", "(JI)Ljava/lang/String;", w899, w899},
  {"java/lang/Long", "valueOf", "(J)Ljava/lang/Long;", w900, w900},
  {"java/lang/Long", "valueOf", "(Ljava/lang/String;)Ljava/lang/Long;", w901, w901},
  {"java/lang/Math", "IEEEremainder", "(DD)D", w902, w902},
  {"java/lang/Math", "abs", "(D)D", w903, w903},
  {"java/lang/Math", "abs", "(F)F", w904, w904},
  {"java/lang/Math", "abs", "(I)I", w905, w905},
  {"java/lang/Math", "abs", "(J)J", w906, w906},
  {"java/lang/Math", "acos", "(D)D", w907, w907},
  {"java/lang/Math", "addExact", "(II)I", w908, w908},
  {"java/lang/Math", "asin", "(D)D", w909, w909},
  {"java/lang/Math", "atan", "(D)D", w910, w910},
  {"java/lang/Math", "atan2", "(DD)D", w911, w911},
  {"java/lang/Math", "cbrt", "(D)D", w912, w912},
  {"java/lang/Math", "ceil", "(D)D", w913, w913},
  {"java/lang/Math", "copySign", "(DD)D", w914, w914},
  {"java/lang/Math", "cos", "(D)D", w915, w915},
  {"java/lang/Math", "exp", "(D)D", w916, w916},
  {"java/lang/Math", "expm1", "(D)D", w917, w917},
  {"java/lang/Math", "floor", "(D)D", w918, w918},
  {"java/lang/Math", "floorDiv", "(II)I", w919, w919},
  {"java/lang/Math", "floorMod", "(II)I", w920, w920},
  {"java/lang/Math", "floorMod", "(JJ)J", w921, w921},
  {"java/lang/Math", "hypot", "(DD)D", w922, w922},
  {"java/lang/Math", "log", "(D)D", w923, w923},
  {"java/lang/Math", "log10", "(D)D", w924, w924},
  {"java/lang/Math", "log1p", "(D)D", w925, w925},
  {"java/lang/Math", "max", "(DD)D", w926, w926},
  {"java/lang/Math", "max", "(FF)F", w927, w927},
  {"java/lang/Math", "max", "(II)I", w928, w928},
  {"java/lang/Math", "max", "(JJ)J", w929, w929},
  {"java/lang/Math", "min", "(DD)D", w930, w930},
  {"java/lang/Math", "min", "(FF)F", w931, w931},
  {"java/lang/Math", "min", "(II)I", w932, w932},
  {"java/lang/Math", "min", "(JJ)J", w933, w933},
  {"java/lang/Math", "multiplyExact", "(II)I", w934, w934},
  {"java/lang/Math", "pow", "(DD)D", w935, w935},
  {"java/lang/Math", "random", "()D", w936, w936},
  {"java/lang/Math", "rint", "(D)D", w937, w937},
  {"java/lang/Math", "round", "(D)J", w938, w938},
  {"java/lang/Math", "round", "(F)I", w939, w939},
  {"java/lang/Math", "signum", "(D)D", w940, w940},
  {"java/lang/Math", "sin", "(D)D", w941, w941},
  {"java/lang/Math", "sqrt", "(D)D", w942, w942},
  {"java/lang/Math", "tan", "(D)D", w943, w943},
  {"java/lang/Math", "toDegrees", "(D)D", w944, w944},
  {"java/lang/Math", "toIntExact", "(J)I", w945, w945},
  {"java/lang/Math", "toRadians", "(D)D", w946, w946},
  {"java/lang/Math", "ulp", "(D)D", w947, w947},
  {"java/lang/Module", "addExports", "(Ljava/lang/String;Ljava/lang/Module;)Ljava/lang/Module;", w948, w948},
  {"java/lang/Module", "addOpens", "(Ljava/lang/String;Ljava/lang/Module;)Ljava/lang/Module;", w949, w949},
  {"java/lang/Module", "addReads", "(Ljava/lang/Module;)Ljava/lang/Module;", w950, w950},
  {"java/lang/Module", "canRead", "(Ljava/lang/Module;)Z", w951, w951},
  {"java/lang/Module", "getClassLoader", "()Ljava/lang/ClassLoader;", w952, w952},
  {"java/lang/Module", "getDescriptor", "()Ljava/lang/module/ModuleDescriptor;", w953, w953},
  {"java/lang/Module", "getLayer", "()Ljava/lang/ModuleLayer;", w954, w954},
  {"java/lang/Module", "getName", "()Ljava/lang/String;", w955, w955},
  {"java/lang/Module", "getPackages", "()Ljava/util/Set;", w956, w956},
  {"java/lang/Module", "getResourceAsStream", "(Ljava/lang/String;)Ljava/io/InputStream;", w957, w957},
  {"java/lang/Module", "isExported", "(Ljava/lang/String;)Z", w958, w958},
  {"java/lang/Module", "isExported", "(Ljava/lang/String;Ljava/lang/Module;)Z", w959, w959},
  {"java/lang/Module", "isNamed", "()Z", w960, w960},
  {"java/lang/Module", "isOpen", "(Ljava/lang/String;)Z", w961, w961},
  {"java/lang/Module", "isOpen", "(Ljava/lang/String;Ljava/lang/Module;)Z", w962, w962},
  {"java/lang/Module", "isUnnamed", "()Z", w963, w963},
  {"java/lang/ModuleLayer", "boot", "()Ljava/lang/ModuleLayer;", w964, w964},
  {"java/lang/ModuleLayer", "configuration", "()Ljava/lang/module/Configuration;", w965, w965},
  {"java/lang/ModuleLayer", "defineModulesWithManyLoaders", "(Ljava/lang/module/Configuration;Ljava/lang/ClassLoader;)Ljava/lang/ModuleLayer;", w966, w966},
  {"java/lang/ModuleLayer", "defineModulesWithManyLoaders", "(Ljava/lang/module/Configuration;Ljava/util/List;Ljava/lang/ClassLoader;)Ljava/lang/ModuleLayer$Controller;", w967, w967},
  {"java/lang/ModuleLayer", "defineModulesWithOneLoader", "(Ljava/lang/module/Configuration;Ljava/lang/ClassLoader;)Ljava/lang/ModuleLayer;", w968, w968},
  {"java/lang/ModuleLayer", "defineModulesWithOneLoader", "(Ljava/lang/module/Configuration;Ljava/util/List;Ljava/lang/ClassLoader;)Ljava/lang/ModuleLayer$Controller;", w969, w969},
  {"java/lang/ModuleLayer", "empty", "()Ljava/lang/ModuleLayer;", w970, w970},
  {"java/lang/ModuleLayer", "findLoader", "(Ljava/lang/String;)Ljava/lang/ClassLoader;", w971, w971},
  {"java/lang/ModuleLayer", "findModule", "(Ljava/lang/String;)Ljava/util/Optional;", w972, w972},
  {"java/lang/ModuleLayer", "modules", "()Ljava/util/Set;", w973, w973},
  {"java/lang/ModuleLayer", "parents", "()Ljava/util/List;", w974, w974},
  {"java/lang/ModuleLayer", "toString", "()Ljava/lang/String;", w975, w975},
  {"java/lang/ModuleLayer$Controller", "layer", "()Ljava/lang/ModuleLayer;", w976, w976},
  {"java/lang/NoSuchFieldError", "<init>", "()V", w977, w977},
  {"java/lang/NoSuchFieldError", "<init>", "(Ljava/lang/String;)V", w978, w978},
  {"java/lang/NoSuchMethodError", "<init>", "()V", w979, w979},
  {"java/lang/NoSuchMethodError", "<init>", "(Ljava/lang/String;)V", w980, w980},
  {"java/lang/Number", "byteValue", "()B", w981, w981},
  {"java/lang/Number", "doubleValue", "()D", w982, w982},
  {"java/lang/Number", "floatValue", "()F", w983, w983},
  {"java/lang/Number", "intValue", "()I", w984, w984},
  {"java/lang/Number", "longValue", "()J", w985, w985},
  {"java/lang/Number", "shortValue", "()S", w986, w986},
  {"java/lang/Object", "<init>", "()V", w987, w987},
  {"java/lang/Object", "clone", "()Ljava/lang/Object;", w988, w988},
  {"java/lang/Object", "equals", "(Ljava/lang/Object;)Z", w989, w989},
  {"java/lang/Object", "finalize", "()V", w990, w990},
  {"java/lang/Object", "getClass", "()Ljava/lang/Class;", w991, w991},
  {"java/lang/Object", "hashCode", "()I", w992, w992},
  {"java/lang/Object", "notify", "()V", w993, w993},
  {"java/lang/Object", "notifyAll", "()V", w994, w994},
  {"java/lang/Object", "toString", "()Ljava/lang/String;", w995, w995},
  {"java/lang/Object", "wait", "()V", w996, w996},
  {"java/lang/Object", "wait", "(J)V", w997, w997},
  {"java/lang/Object", "wait", "(JI)V", w998, w998},
  {"java/lang/Package", "equals", "(Ljava/lang/Object;)Z", w999, w999},
  {"java/lang/Package", "getImplementationTitle", "()Ljava/lang/String;", w1000, w1000},
  {"java/lang/Package", "getImplementationVendor", "()Ljava/lang/String;", w1001, w1001},
  {"java/lang/Package", "getImplementationVersion", "()Ljava/lang/String;", w1002, w1002},
  {"java/lang/Package", "getName", "()Ljava/lang/String;", w1003, w1003},
  {"java/lang/Package", "getSpecificationTitle", "()Ljava/lang/String;", w1004, w1004},
  {"java/lang/Package", "getSpecificationVendor", "()Ljava/lang/String;", w1005, w1005},
  {"java/lang/Package", "getSpecificationVersion", "()Ljava/lang/String;", w1006, w1006},
  {"java/lang/Package", "hashCode", "()I", w1007, w1007},
  {"java/lang/Package", "isSealed", "()Z", w1008, w1008},
  {"java/lang/Package", "isSealed", "(Ljava/net/URL;)Z", w1009, w1009},
  {"java/lang/Package", "toString", "()Ljava/lang/String;", w1010, w1010},
  {"java/lang/Record", "<init>", "()V", w1011, w1011},
  {"java/lang/Runtime", "addShutdownHook", "(Ljava/lang/Thread;)V", w1012, w1012},
  {"java/lang/Runtime", "availableProcessors", "()I", w2778, w2778},
  {"java/lang/Runtime", "freeMemory", "()J", w2773, w2773},
  {"java/lang/Runtime", "gc", "()V", w2776, w2776},
  {"java/lang/Runtime", "getRuntime", "()Ljava/lang/Runtime;", w1013, w1013},
  {"java/lang/Runtime", "load", "(Ljava/lang/String;)V", w1014, w1014},
  {"java/lang/Runtime", "loadLibrary", "(Ljava/lang/String;)V", w1015, w1015},
  {"java/lang/Runtime", "maxMemory", "()J", w2775, w2775},
  {"java/lang/Runtime", "removeShutdownHook", "(Ljava/lang/Thread;)Z", w1016, w1016},
  {"java/lang/Runtime", "runFinalization", "()V", w2777, w2777},
  {"java/lang/Runtime", "totalMemory", "()J", w2774, w2774},
  {"java/lang/Short", "<init>", "(S)V", w1017, w1017},
  {"java/lang/Short", "equals", "(Ljava/lang/Object;)Z", w1018, w1018},
  {"java/lang/Short", "hashCode", "()I", w1019, w1019},
  {"java/lang/Short", "parseShort", "(Ljava/lang/String;)S", w1020, w1020},
  {"java/lang/Short", "parseShort", "(Ljava/lang/String;I)S", w1021, w1021},
  {"java/lang/Short", "shortValue", "()S", w1022, w1022},
  {"java/lang/Short", "toString", "()Ljava/lang/String;", w1023, w1023},
  {"java/lang/Short", "toString", "(S)Ljava/lang/String;", w1024, w1024},
  {"java/lang/Short", "valueOf", "(S)Ljava/lang/Short;", w1025, w1025},
  {"java/lang/StackTraceElement", "<init>", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;I)V", w2809, w2809},
  {"java/lang/StackTraceElement", "<init>", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;I)V", w2810, w2810},
  {"java/lang/StackTraceElement", "equals", "(Ljava/lang/Object;)Z", w2815, w2815},
  {"java/lang/StackTraceElement", "getClassLoaderName", "()Ljava/lang/String;", w2811, w2811},
  {"java/lang/StackTraceElement", "getClassName", "()Ljava/lang/String;", w1026, w1026},
  {"java/lang/StackTraceElement", "getFileName", "()Ljava/lang/String;", w1027, w1027},
  {"java/lang/StackTraceElement", "getLineNumber", "()I", w1028, w1028},
  {"java/lang/StackTraceElement", "getMethodName", "()Ljava/lang/String;", w1029, w1029},
  {"java/lang/StackTraceElement", "getModuleName", "()Ljava/lang/String;", w2812, w2812},
  {"java/lang/StackTraceElement", "getModuleVersion", "()Ljava/lang/String;", w2813, w2813},
  {"java/lang/StackTraceElement", "hashCode", "()I", w2816, w2816},
  {"java/lang/StackTraceElement", "isNativeMethod", "()Z", w2814, w2814},
  {"java/lang/StackTraceElement", "toString", "()Ljava/lang/String;", w1030, w1030},
  {"java/lang/StrictMath", "IEEEremainder", "(DD)D", w1031, w1031},
  {"java/lang/StrictMath", "abs", "(D)D", w1032, w1032},
  {"java/lang/StrictMath", "abs", "(F)F", w1033, w1033},
  {"java/lang/StrictMath", "acos", "(D)D", w1034, w1034},
  {"java/lang/StrictMath", "addExact", "(II)I", w1035, w1035},
  {"java/lang/StrictMath", "asin", "(D)D", w1036, w1036},
  {"java/lang/StrictMath", "atan", "(D)D", w1037, w1037},
  {"java/lang/StrictMath", "atan2", "(DD)D", w1038, w1038},
  {"java/lang/StrictMath", "cbrt", "(D)D", w1039, w1039},
  {"java/lang/StrictMath", "ceil", "(D)D", w1040, w1040},
  {"java/lang/StrictMath", "copySign", "(DD)D", w1041, w1041},
  {"java/lang/StrictMath", "cos", "(D)D", w1042, w1042},
  {"java/lang/StrictMath", "exp", "(D)D", w1043, w1043},
  {"java/lang/StrictMath", "expm1", "(D)D", w1044, w1044},
  {"java/lang/StrictMath", "floor", "(D)D", w1045, w1045},
  {"java/lang/StrictMath", "floorDiv", "(II)I", w1046, w1046},
  {"java/lang/StrictMath", "floorMod", "(II)I", w1047, w1047},
  {"java/lang/StrictMath", "floorMod", "(JJ)J", w1048, w1048},
  {"java/lang/StrictMath", "hypot", "(DD)D", w1049, w1049},
  {"java/lang/StrictMath", "log", "(D)D", w1050, w1050},
  {"java/lang/StrictMath", "log10", "(D)D", w1051, w1051},
  {"java/lang/StrictMath", "log1p", "(D)D", w1052, w1052},
  {"java/lang/StrictMath", "max", "(DD)D", w1053, w1053},
  {"java/lang/StrictMath", "max", "(FF)F", w1054, w1054},
  {"java/lang/StrictMath", "min", "(DD)D", w1055, w1055},
  {"java/lang/StrictMath", "min", "(FF)F", w1056, w1056},
  {"java/lang/StrictMath", "multiplyExact", "(II)I", w1057, w1057},
  {"java/lang/StrictMath", "pow", "(DD)D", w1058, w1058},
  {"java/lang/StrictMath", "random", "()D", w1059, w1059},
  {"java/lang/StrictMath", "rint", "(D)D", w1060, w1060},
  {"java/lang/StrictMath", "round", "(D)J", w1061, w1061},
  {"java/lang/StrictMath", "round", "(F)I", w1062, w1062},
  {"java/lang/StrictMath", "signum", "(D)D", w1063, w1063},
  {"java/lang/StrictMath", "sin", "(D)D", w1064, w1064},
  {"java/lang/StrictMath", "sqrt", "(D)D", w1065, w1065},
  {"java/lang/StrictMath", "tan", "(D)D", w1066, w1066},
  {"java/lang/StrictMath", "toDegrees", "(D)D", w1067, w1067},
  {"java/lang/StrictMath", "toIntExact", "(J)I", w1068, w1068},
  {"java/lang/StrictMath", "toRadians", "(D)D", w1069, w1069},
  {"java/lang/StrictMath", "ulp", "(D)D", w1070, w1070},
  {"java/lang/String", "<init>", "()V", w1071, w1071},
  {"java/lang/String", "<init>", "(Ljava/lang/String;)V", w1072, w1072},
  {"java/lang/String", "<init>", "(Ljava/lang/StringBuffer;)V", w1073, w1073},
  {"java/lang/String", "<init>", "(Ljava/lang/StringBuilder;)V", w1074, w1074},
  {"java/lang/String", "<init>", "([B)V", w1075, w1075},
  {"java/lang/String", "<init>", "([BII)V", w1076, w1076},
  {"java/lang/String", "<init>", "([BIILjava/lang/String;)V", w1077, w1077},
  {"java/lang/String", "<init>", "([BIILjava/nio/charset/Charset;)V", w1078, w1078},
  {"java/lang/String", "<init>", "([BLjava/lang/String;)V", w1079, w1079},
  {"java/lang/String", "<init>", "([BLjava/nio/charset/Charset;)V", w1080, w1080},
  {"java/lang/String", "<init>", "([C)V", w1081, w1081},
  {"java/lang/String", "<init>", "([CII)V", w1082, w1082},
  {"java/lang/String", "<init>", "([III)V", w1083, w1083},
  {"java/lang/String", "charAt", "(I)C", w1084, w1084},
  {"java/lang/String", "chars", "()Ljava/util/stream/IntStream;", w1085, w1085},
  {"java/lang/String", "codePointAt", "(I)I", w1086, w1086},
  {"java/lang/String", "codePointBefore", "(I)I", w1087, w1087},
  {"java/lang/String", "codePointCount", "(II)I", w1088, w1088},
  {"java/lang/String", "codePoints", "()Ljava/util/stream/IntStream;", w1089, w1089},
  {"java/lang/String", "compareTo", "(Ljava/lang/String;)I", w1090, w1090},
  {"java/lang/String", "compareToIgnoreCase", "(Ljava/lang/String;)I", w1091, w1091},
  {"java/lang/String", "concat", "(Ljava/lang/String;)Ljava/lang/String;", w1092, w1092},
  {"java/lang/String", "contains", "(Ljava/lang/CharSequence;)Z", w1093, w1093},
  {"java/lang/String", "contentEquals", "(Ljava/lang/CharSequence;)Z", w1094, w1094},
  {"java/lang/String", "contentEquals", "(Ljava/lang/StringBuffer;)Z", w1095, w1095},
  {"java/lang/String", "copyValueOf", "([C)Ljava/lang/String;", w1096, w1096},
  {"java/lang/String", "copyValueOf", "([CII)Ljava/lang/String;", w1097, w1097},
  {"java/lang/String", "endsWith", "(Ljava/lang/String;)Z", w1098, w1098},
  {"java/lang/String", "equals", "(Ljava/lang/Object;)Z", w1099, w1099},
  {"java/lang/String", "equalsIgnoreCase", "(Ljava/lang/String;)Z", w1100, w1100},
  {"java/lang/String", "format", "(Ljava/lang/String;[Ljava/lang/Object;)Ljava/lang/String;", w1101, w1101},
  {"java/lang/String", "format", "(Ljava/util/Locale;Ljava/lang/String;[Ljava/lang/Object;)Ljava/lang/String;", w1102, w1102},
  {"java/lang/String", "getBytes", "()[B", w1103, w1103},
  {"java/lang/String", "getBytes", "(Ljava/lang/String;)[B", w1104, w1104},
  {"java/lang/String", "getBytes", "(Ljava/nio/charset/Charset;)[B", w1105, w1105},
  {"java/lang/String", "getChars", "(II[CI)V", w1106, w1106},
  {"java/lang/String", "hashCode", "()I", w1107, w1107},
  {"java/lang/String", "indexOf", "(I)I", w1108, w1108},
  {"java/lang/String", "indexOf", "(II)I", w1109, w1109},
  {"java/lang/String", "indexOf", "(Ljava/lang/String;)I", w1110, w1110},
  {"java/lang/String", "indexOf", "(Ljava/lang/String;I)I", w1111, w1111},
  {"java/lang/String", "isBlank", "()Z", w1112, w1112},
  {"java/lang/String", "isEmpty", "()Z", w1113, w1113},
  {"java/lang/String", "join", "(Ljava/lang/CharSequence;Ljava/lang/Iterable;)Ljava/lang/String;", w1114, w1114},
  {"java/lang/String", "join", "(Ljava/lang/CharSequence;[Ljava/lang/CharSequence;)Ljava/lang/String;", w1115, w1115},
  {"java/lang/String", "lastIndexOf", "(I)I", w1116, w1116},
  {"java/lang/String", "lastIndexOf", "(II)I", w1117, w1117},
  {"java/lang/String", "lastIndexOf", "(Ljava/lang/String;)I", w1118, w1118},
  {"java/lang/String", "lastIndexOf", "(Ljava/lang/String;I)I", w1119, w1119},
  {"java/lang/String", "length", "()I", w1120, w1120},
  {"java/lang/String", "lines", "()Ljava/util/stream/Stream;", w1121, w1121},
  {"java/lang/String", "matches", "(Ljava/lang/String;)Z", w1122, w1122},
  {"java/lang/String", "offsetByCodePoints", "(II)I", w1123, w1123},
  {"java/lang/String", "regionMatches", "(ILjava/lang/String;II)Z", w1124, w1124},
  {"java/lang/String", "regionMatches", "(ZILjava/lang/String;II)Z", w1125, w1125},
  {"java/lang/String", "repeat", "(I)Ljava/lang/String;", w1126, w1126},
  {"java/lang/String", "replace", "(CC)Ljava/lang/String;", w1127, w1127},
  {"java/lang/String", "replace", "(Ljava/lang/CharSequence;Ljava/lang/CharSequence;)Ljava/lang/String;", w1128, w1128},
  {"java/lang/String", "replaceAll", "(Ljava/lang/String;Ljava/lang/String;)Ljava/lang/String;", w1129, w1129},
  {"java/lang/String", "replaceFirst", "(Ljava/lang/String;Ljava/lang/String;)Ljava/lang/String;", w1130, w1130},
  {"java/lang/String", "split", "(Ljava/lang/String;)[Ljava/lang/String;", w1131, w1131},
  {"java/lang/String", "split", "(Ljava/lang/String;I)[Ljava/lang/String;", w1132, w1132},
  {"java/lang/String", "startsWith", "(Ljava/lang/String;)Z", w1133, w1133},
  {"java/lang/String", "startsWith", "(Ljava/lang/String;I)Z", w1134, w1134},
  {"java/lang/String", "strip", "()Ljava/lang/String;", w1135, w1135},
  {"java/lang/String", "stripLeading", "()Ljava/lang/String;", w1136, w1136},
  {"java/lang/String", "stripTrailing", "()Ljava/lang/String;", w1137, w1137},
  {"java/lang/String", "substring", "(I)Ljava/lang/String;", w1138, w1138},
  {"java/lang/String", "substring", "(II)Ljava/lang/String;", w1139, w1139},
  {"java/lang/String", "toCharArray", "()[C", w1140, w1140},
  {"java/lang/String", "toLowerCase", "()Ljava/lang/String;", w1141, w1141},
  {"java/lang/String", "toLowerCase", "(Ljava/util/Locale;)Ljava/lang/String;", w1142, w1142},
  {"java/lang/String", "toString", "()Ljava/lang/String;", w1143, w1143},
  {"java/lang/String", "toUpperCase", "()Ljava/lang/String;", w1144, w1144},
  {"java/lang/String", "toUpperCase", "(Ljava/util/Locale;)Ljava/lang/String;", w1145, w1145},
  {"java/lang/String", "trim", "()Ljava/lang/String;", w1146, w1146},
  {"java/lang/String", "valueOf", "(C)Ljava/lang/String;", w1147, w1147},
  {"java/lang/String", "valueOf", "(D)Ljava/lang/String;", w1148, w1148},
  {"java/lang/String", "valueOf", "(F)Ljava/lang/String;", w1149, w1149},
  {"java/lang/String", "valueOf", "(I)Ljava/lang/String;", w1150, w1150},
  {"java/lang/String", "valueOf", "(J)Ljava/lang/String;", w1151, w1151},
  {"java/lang/String", "valueOf", "(Ljava/lang/CharSequence;)Ljava/lang/String;", w1152, w1152},
  {"java/lang/String", "valueOf", "(Ljava/lang/Object;)Ljava/lang/String;", w1153, w1153},
  {"java/lang/String", "valueOf", "(Z)Ljava/lang/String;", w1154, w1154},
  {"java/lang/String", "valueOf", "([C)Ljava/lang/String;", w1155, w1155},
  {"java/lang/String", "valueOf", "([CII)Ljava/lang/String;", w1156, w1156},
  {"java/lang/StringBuffer", "<init>", "()V", w1157, w1157},
  {"java/lang/StringBuffer", "<init>", "(I)V", w1158, w1158},
  {"java/lang/StringBuffer", "<init>", "(Ljava/lang/CharSequence;)V", w1159, w1159},
  {"java/lang/StringBuffer", "<init>", "(Ljava/lang/String;)V", w1160, w1160},
  {"java/lang/StringBuffer", "append", "(C)Ljava/lang/StringBuffer;", w1161, w1161},
  {"java/lang/StringBuffer", "append", "(D)Ljava/lang/StringBuffer;", w1162, w1162},
  {"java/lang/StringBuffer", "append", "(F)Ljava/lang/StringBuffer;", w1163, w1163},
  {"java/lang/StringBuffer", "append", "(I)Ljava/lang/StringBuffer;", w1164, w1164},
  {"java/lang/StringBuffer", "append", "(J)Ljava/lang/StringBuffer;", w1165, w1165},
  {"java/lang/StringBuffer", "append", "(Ljava/lang/CharSequence;)Ljava/lang/StringBuffer;", w1166, w1166},
  {"java/lang/StringBuffer", "append", "(Ljava/lang/CharSequence;II)Ljava/lang/StringBuffer;", w1167, w1167},
  {"java/lang/StringBuffer", "append", "(Ljava/lang/Object;)Ljava/lang/StringBuffer;", w1168, w1168},
  {"java/lang/StringBuffer", "append", "(Ljava/lang/String;)Ljava/lang/StringBuffer;", w1169, w1169},
  {"java/lang/StringBuffer", "append", "(Ljava/lang/StringBuffer;)Ljava/lang/StringBuffer;", w1170, w1170},
  {"java/lang/StringBuffer", "append", "(Z)Ljava/lang/StringBuffer;", w1171, w1171},
  {"java/lang/StringBuffer", "append", "([C)Ljava/lang/StringBuffer;", w1172, w1172},
  {"java/lang/StringBuffer", "append", "([CII)Ljava/lang/StringBuffer;", w1173, w1173},
  {"java/lang/StringBuffer", "appendCodePoint", "(I)Ljava/lang/StringBuffer;", w1174, w1174},
  {"java/lang/StringBuffer", "capacity", "()I", w1175, w1175},
  {"java/lang/StringBuffer", "charAt", "(I)C", w1176, w1176},
  {"java/lang/StringBuffer", "chars", "()Ljava/util/stream/IntStream;", w1177, w1177},
  {"java/lang/StringBuffer", "codePointAt", "(I)I", w1178, w1178},
  {"java/lang/StringBuffer", "codePointBefore", "(I)I", w1179, w1179},
  {"java/lang/StringBuffer", "codePointCount", "(II)I", w1180, w1180},
  {"java/lang/StringBuffer", "codePoints", "()Ljava/util/stream/IntStream;", w1181, w1181},
  {"java/lang/StringBuffer", "compareTo", "(Ljava/lang/Object;)I", w1182, w1182},
  {"java/lang/StringBuffer", "compareTo", "(Ljava/lang/StringBuffer;)I", w1183, w1183},
  {"java/lang/StringBuffer", "compareTo", "(Ljava/lang/StringBuilder;)I", w1184, w1184},
  {"java/lang/StringBuffer", "delete", "(II)Ljava/lang/StringBuffer;", w1185, w1185},
  {"java/lang/StringBuffer", "deleteCharAt", "(I)Ljava/lang/StringBuffer;", w1186, w1186},
  {"java/lang/StringBuffer", "ensureCapacity", "(I)V", w1187, w1187},
  {"java/lang/StringBuffer", "getChars", "(II[CI)V", w1188, w1188},
  {"java/lang/StringBuffer", "indexOf", "(I)I", w1189, w1189},
  {"java/lang/StringBuffer", "indexOf", "(II)I", w1190, w1190},
  {"java/lang/StringBuffer", "indexOf", "(Ljava/lang/String;)I", w1191, w1191},
  {"java/lang/StringBuffer", "indexOf", "(Ljava/lang/String;I)I", w1192, w1192},
  {"java/lang/StringBuffer", "insert", "(IC)Ljava/lang/StringBuffer;", w1193, w1193},
  {"java/lang/StringBuffer", "insert", "(ID)Ljava/lang/StringBuffer;", w1194, w1194},
  {"java/lang/StringBuffer", "insert", "(IF)Ljava/lang/StringBuffer;", w1195, w1195},
  {"java/lang/StringBuffer", "insert", "(II)Ljava/lang/StringBuffer;", w1196, w1196},
  {"java/lang/StringBuffer", "insert", "(IJ)Ljava/lang/StringBuffer;", w1197, w1197},
  {"java/lang/StringBuffer", "insert", "(ILjava/lang/CharSequence;)Ljava/lang/StringBuffer;", w1198, w1198},
  {"java/lang/StringBuffer", "insert", "(ILjava/lang/CharSequence;II)Ljava/lang/StringBuffer;", w1199, w1199},
  {"java/lang/StringBuffer", "insert", "(ILjava/lang/Object;)Ljava/lang/StringBuffer;", w1200, w1200},
  {"java/lang/StringBuffer", "insert", "(ILjava/lang/String;)Ljava/lang/StringBuffer;", w1201, w1201},
  {"java/lang/StringBuffer", "insert", "(IZ)Ljava/lang/StringBuffer;", w1202, w1202},
  {"java/lang/StringBuffer", "insert", "(I[C)Ljava/lang/StringBuffer;", w1203, w1203},
  {"java/lang/StringBuffer", "insert", "(I[CII)Ljava/lang/StringBuffer;", w1204, w1204},
  {"java/lang/StringBuffer", "lastIndexOf", "(I)I", w1205, w1205},
  {"java/lang/StringBuffer", "lastIndexOf", "(II)I", w1206, w1206},
  {"java/lang/StringBuffer", "lastIndexOf", "(Ljava/lang/String;)I", w1207, w1207},
  {"java/lang/StringBuffer", "lastIndexOf", "(Ljava/lang/String;I)I", w1208, w1208},
  {"java/lang/StringBuffer", "length", "()I", w1209, w1209},
  {"java/lang/StringBuffer", "offsetByCodePoints", "(II)I", w1210, w1210},
  {"java/lang/StringBuffer", "replace", "(IILjava/lang/String;)Ljava/lang/StringBuffer;", w1211, w1211},
  {"java/lang/StringBuffer", "reverse", "()Ljava/lang/StringBuffer;", w1212, w1212},
  {"java/lang/StringBuffer", "setCharAt", "(IC)V", w1213, w1213},
  {"java/lang/StringBuffer", "setLength", "(I)V", w1214, w1214},
  {"java/lang/StringBuffer", "subSequence", "(II)Ljava/lang/CharSequence;", w1215, w1215},
  {"java/lang/StringBuffer", "substring", "(I)Ljava/lang/String;", w1216, w1216},
  {"java/lang/StringBuffer", "substring", "(II)Ljava/lang/String;", w1217, w1217},
  {"java/lang/StringBuffer", "toString", "()Ljava/lang/String;", w1218, w1218},
  {"java/lang/StringBuffer", "trimToSize", "()V", w1219, w1219},
  {"java/lang/StringBuilder", "<init>", "()V", w1220, w1220},
  {"java/lang/StringBuilder", "<init>", "(I)V", w1221, w1221},
  {"java/lang/StringBuilder", "<init>", "(Ljava/lang/CharSequence;)V", w1222, w1222},
  {"java/lang/StringBuilder", "<init>", "(Ljava/lang/String;)V", w1223, w1223},
  {"java/lang/StringBuilder", "append", "(C)Ljava/lang/StringBuilder;", w1224, w1224},
  {"java/lang/StringBuilder", "append", "(D)Ljava/lang/StringBuilder;", w1225, w1225},
  {"java/lang/StringBuilder", "append", "(F)Ljava/lang/StringBuilder;", w1226, w1226},
  {"java/lang/StringBuilder", "append", "(I)Ljava/lang/StringBuilder;", w1227, w1227},
  {"java/lang/StringBuilder", "append", "(J)Ljava/lang/StringBuilder;", w1228, w1228},
  {"java/lang/StringBuilder", "append", "(Ljava/lang/CharSequence;)Ljava/lang/StringBuilder;", w1229, w1229},
  {"java/lang/StringBuilder", "append", "(Ljava/lang/CharSequence;II)Ljava/lang/StringBuilder;", w1230, w1230},
  {"java/lang/StringBuilder", "append", "(Ljava/lang/Object;)Ljava/lang/StringBuilder;", w1231, w1231},
  {"java/lang/StringBuilder", "append", "(Ljava/lang/String;)Ljava/lang/StringBuilder;", w1232, w1232},
  {"java/lang/StringBuilder", "append", "(Ljava/lang/StringBuffer;)Ljava/lang/StringBuilder;", w1233, w1233},
  {"java/lang/StringBuilder", "append", "(Z)Ljava/lang/StringBuilder;", w1234, w1234},
  {"java/lang/StringBuilder", "append", "([C)Ljava/lang/StringBuilder;", w1235, w1235},
  {"java/lang/StringBuilder", "append", "([CII)Ljava/lang/StringBuilder;", w1236, w1236},
  {"java/lang/StringBuilder", "appendCodePoint", "(I)Ljava/lang/StringBuilder;", w1237, w1237},
  {"java/lang/StringBuilder", "capacity", "()I", w1238, w1238},
  {"java/lang/StringBuilder", "charAt", "(I)C", w1239, w1239},
  {"java/lang/StringBuilder", "chars", "()Ljava/util/stream/IntStream;", w1240, w1240},
  {"java/lang/StringBuilder", "codePointAt", "(I)I", w1241, w1241},
  {"java/lang/StringBuilder", "codePointBefore", "(I)I", w1242, w1242},
  {"java/lang/StringBuilder", "codePointCount", "(II)I", w1243, w1243},
  {"java/lang/StringBuilder", "codePoints", "()Ljava/util/stream/IntStream;", w1244, w1244},
  {"java/lang/StringBuilder", "compareTo", "(Ljava/lang/Object;)I", w1245, w1245},
  {"java/lang/StringBuilder", "compareTo", "(Ljava/lang/StringBuffer;)I", w1246, w1246},
  {"java/lang/StringBuilder", "compareTo", "(Ljava/lang/StringBuilder;)I", w1247, w1247},
  {"java/lang/StringBuilder", "delete", "(II)Ljava/lang/StringBuilder;", w1248, w1248},
  {"java/lang/StringBuilder", "deleteCharAt", "(I)Ljava/lang/StringBuilder;", w1249, w1249},
  {"java/lang/StringBuilder", "ensureCapacity", "(I)V", w1250, w1250},
  {"java/lang/StringBuilder", "getChars", "(II[CI)V", w1251, w1251},
  {"java/lang/StringBuilder", "indexOf", "(I)I", w1252, w1252},
  {"java/lang/StringBuilder", "indexOf", "(II)I", w1253, w1253},
  {"java/lang/StringBuilder", "indexOf", "(Ljava/lang/String;)I", w1254, w1254},
  {"java/lang/StringBuilder", "indexOf", "(Ljava/lang/String;I)I", w1255, w1255},
  {"java/lang/StringBuilder", "insert", "(IC)Ljava/lang/StringBuilder;", w1256, w1256},
  {"java/lang/StringBuilder", "insert", "(ID)Ljava/lang/StringBuilder;", w1257, w1257},
  {"java/lang/StringBuilder", "insert", "(IF)Ljava/lang/StringBuilder;", w1258, w1258},
  {"java/lang/StringBuilder", "insert", "(II)Ljava/lang/StringBuilder;", w1259, w1259},
  {"java/lang/StringBuilder", "insert", "(IJ)Ljava/lang/StringBuilder;", w1260, w1260},
  {"java/lang/StringBuilder", "insert", "(ILjava/lang/CharSequence;)Ljava/lang/StringBuilder;", w1261, w1261},
  {"java/lang/StringBuilder", "insert", "(ILjava/lang/CharSequence;II)Ljava/lang/StringBuilder;", w1262, w1262},
  {"java/lang/StringBuilder", "insert", "(ILjava/lang/Object;)Ljava/lang/StringBuilder;", w1263, w1263},
  {"java/lang/StringBuilder", "insert", "(ILjava/lang/String;)Ljava/lang/StringBuilder;", w1264, w1264},
  {"java/lang/StringBuilder", "insert", "(IZ)Ljava/lang/StringBuilder;", w1265, w1265},
  {"java/lang/StringBuilder", "insert", "(I[C)Ljava/lang/StringBuilder;", w1266, w1266},
  {"java/lang/StringBuilder", "insert", "(I[CII)Ljava/lang/StringBuilder;", w1267, w1267},
  {"java/lang/StringBuilder", "lastIndexOf", "(I)I", w1268, w1268},
  {"java/lang/StringBuilder", "lastIndexOf", "(II)I", w1269, w1269},
  {"java/lang/StringBuilder", "lastIndexOf", "(Ljava/lang/String;)I", w1270, w1270},
  {"java/lang/StringBuilder", "lastIndexOf", "(Ljava/lang/String;I)I", w1271, w1271},
  {"java/lang/StringBuilder", "length", "()I", w1272, w1272},
  {"java/lang/StringBuilder", "offsetByCodePoints", "(II)I", w1273, w1273},
  {"java/lang/StringBuilder", "replace", "(IILjava/lang/String;)Ljava/lang/StringBuilder;", w1274, w1274},
  {"java/lang/StringBuilder", "reverse", "()Ljava/lang/StringBuilder;", w1275, w1275},
  {"java/lang/StringBuilder", "setCharAt", "(IC)V", w1276, w1276},
  {"java/lang/StringBuilder", "setLength", "(I)V", w1277, w1277},
  {"java/lang/StringBuilder", "subSequence", "(II)Ljava/lang/CharSequence;", w1278, w1278},
  {"java/lang/StringBuilder", "substring", "(I)Ljava/lang/String;", w1279, w1279},
  {"java/lang/StringBuilder", "substring", "(II)Ljava/lang/String;", w1280, w1280},
  {"java/lang/StringBuilder", "toString", "()Ljava/lang/String;", w1281, w1281},
  {"java/lang/StringBuilder", "trimToSize", "()V", w1282, w1282},
  {"java/lang/System", "arraycopy", "(Ljava/lang/Object;ILjava/lang/Object;II)V", w1283, w1283},
  {"java/lang/System", "clearProperty", "(Ljava/lang/String;)Ljava/lang/String;", w1284, w1284},
  {"java/lang/System", "console", "()Ljava/io/Console;", w1285, w1285},
  {"java/lang/System", "currentTimeMillis", "()J", w1286, w1286},
  {"java/lang/System", "exit", "(I)V", w1287, w1287},
  {"java/lang/System", "gc", "()V", w1288, w1288},
  {"java/lang/System", "getProperties", "()Ljava/util/Properties;", w1289, w1289},
  {"java/lang/System", "getProperty", "(Ljava/lang/String;)Ljava/lang/String;", w1290, w1290},
  {"java/lang/System", "getProperty", "(Ljava/lang/String;Ljava/lang/String;)Ljava/lang/String;", w1291, w1291},
  {"java/lang/System", "getSecurityManager", "()Ljava/lang/SecurityManager;", w1292, w1292},
  {"java/lang/System", "getenv", "(Ljava/lang/String;)Ljava/lang/String;", w1293, w1293},
  {"java/lang/System", "identityHashCode", "(Ljava/lang/Object;)I", w1294, w1294},
  {"java/lang/System", "lineSeparator", "()Ljava/lang/String;", w1295, w1295},
  {"java/lang/System", "load", "(Ljava/lang/String;)V", w1296, w1296},
  {"java/lang/System", "loadLibrary", "(Ljava/lang/String;)V", w1297, w1297},
  {"java/lang/System", "mapLibraryName", "(Ljava/lang/String;)Ljava/lang/String;", w1298, w1298},
  {"java/lang/System", "nanoTime", "()J", w1299, w1299},
  {"java/lang/System", "runFinalization", "()V", w1300, w1300},
  {"java/lang/System", "setProperty", "(Ljava/lang/String;Ljava/lang/String;)Ljava/lang/String;", w1301, w1301},
  {"java/lang/System", "setSecurityManager", "(Ljava/lang/SecurityManager;)V", w1302, w1302},
  {"java/lang/Thread", "<init>", "()V", w1303, w1303},
  {"java/lang/Thread", "<init>", "(Ljava/lang/Runnable;)V", w1304, w1304},
  {"java/lang/Thread", "<init>", "(Ljava/lang/Runnable;Ljava/lang/String;)V", w1305, w1305},
  {"java/lang/Thread", "<init>", "(Ljava/lang/String;)V", w1306, w1306},
  {"java/lang/Thread", "<init>", "(Ljava/lang/ThreadGroup;Ljava/lang/Runnable;)V", w1307, w1307},
  {"java/lang/Thread", "<init>", "(Ljava/lang/ThreadGroup;Ljava/lang/Runnable;Ljava/lang/String;)V", w1308, w1308},
  {"java/lang/Thread", "<init>", "(Ljava/lang/ThreadGroup;Ljava/lang/Runnable;Ljava/lang/String;J)V", w1309, w1309},
  {"java/lang/Thread", "<init>", "(Ljava/lang/ThreadGroup;Ljava/lang/String;)V", w1310, w1310},
  {"java/lang/Thread", "checkAccess", "()V", w1311, w1311},
  {"java/lang/Thread", "currentThread", "()Ljava/lang/Thread;", w1312, w1312},
  {"java/lang/Thread", "getContextClassLoader", "()Ljava/lang/ClassLoader;", w1313, w1313},
  {"java/lang/Thread", "getDefaultUncaughtExceptionHandler", "()Ljava/lang/Thread$UncaughtExceptionHandler;", w1314, w1314},
  {"java/lang/Thread", "getId", "()J", w1315, w1315},
  {"java/lang/Thread", "getName", "()Ljava/lang/String;", w1316, w1316},
  {"java/lang/Thread", "getPriority", "()I", w1317, w1317},
  {"java/lang/Thread", "getState", "()Ljava/lang/Thread$State;", w1318, w1318},
  {"java/lang/Thread", "getThreadGroup", "()Ljava/lang/ThreadGroup;", w1319, w1319},
  {"java/lang/Thread", "getUncaughtExceptionHandler", "()Ljava/lang/Thread$UncaughtExceptionHandler;", w1320, w1320},
  {"java/lang/Thread", "holdsLock", "(Ljava/lang/Object;)Z", w1321, w1321},
  {"java/lang/Thread", "interrupt", "()V", w1322, w1322},
  {"java/lang/Thread", "interrupted", "()Z", w1323, w1323},
  {"java/lang/Thread", "isAlive", "()Z", w1324, w1324},
  {"java/lang/Thread", "isDaemon", "()Z", w1325, w1325},
  {"java/lang/Thread", "isInterrupted", "()Z", w1326, w1326},
  {"java/lang/Thread", "join", "()V", w1327, w1327},
  {"java/lang/Thread", "join", "(J)V", w1328, w1328},
  {"java/lang/Thread", "join", "(JI)V", w1329, w1329},
  {"java/lang/Thread", "run", "()V", w1330, w1330},
  {"java/lang/Thread", "setContextClassLoader", "(Ljava/lang/ClassLoader;)V", w1331, w1331},
  {"java/lang/Thread", "setDaemon", "(Z)V", w1332, w1332},
  {"java/lang/Thread", "setDefaultUncaughtExceptionHandler", "(Ljava/lang/Thread$UncaughtExceptionHandler;)V", w1333, w1333},
  {"java/lang/Thread", "setName", "(Ljava/lang/String;)V", w1334, w1334},
  {"java/lang/Thread", "setPriority", "(I)V", w1335, w1335},
  {"java/lang/Thread", "setUncaughtExceptionHandler", "(Ljava/lang/Thread$UncaughtExceptionHandler;)V", w1336, w1336},
  {"java/lang/Thread", "sleep", "(J)V", w1337, w1337},
  {"java/lang/Thread", "sleep", "(JI)V", w1338, w1338},
  {"java/lang/Thread", "start", "()V", w1339, w1339},
  {"java/lang/Thread", "threadId", "()J", w1340, w1340},
  {"java/lang/Thread", "toString", "()Ljava/lang/String;", w1341, w1341},
  {"java/lang/Thread", "yield", "()V", w1342, w1342},
  {"java/lang/Thread$State", "valueOf", "(Ljava/lang/String;)Ljava/lang/Thread$State;", w1343, w1343},
  {"java/lang/Thread$State", "values", "()[Ljava/lang/Thread$State;", w1344, w1344},
  {"java/lang/ThreadGroup", "<init>", "(Ljava/lang/String;)V", w1345, w1345},
  {"java/lang/ThreadGroup", "<init>", "(Ljava/lang/ThreadGroup;Ljava/lang/String;)V", w1346, w1346},
  {"java/lang/ThreadGroup", "activeCount", "()I", w1347, w1347},
  {"java/lang/ThreadGroup", "checkAccess", "()V", w1348, w1348},
  {"java/lang/ThreadGroup", "destroy", "()V", w1349, w1349},
  {"java/lang/ThreadGroup", "enumerate", "([Ljava/lang/Thread;)I", w1350, w1350},
  {"java/lang/ThreadGroup", "enumerate", "([Ljava/lang/Thread;Z)I", w1351, w1351},
  {"java/lang/ThreadGroup", "getMaxPriority", "()I", w1352, w1352},
  {"java/lang/ThreadGroup", "getName", "()Ljava/lang/String;", w1353, w1353},
  {"java/lang/ThreadGroup", "getParent", "()Ljava/lang/ThreadGroup;", w1354, w1354},
  {"java/lang/ThreadGroup", "interrupt", "()V", w1355, w1355},
  {"java/lang/ThreadGroup", "isDaemon", "()Z", w1356, w1356},
  {"java/lang/ThreadGroup", "parentOf", "(Ljava/lang/ThreadGroup;)Z", w1357, w1357},
  {"java/lang/ThreadGroup", "setDaemon", "(Z)V", w1358, w1358},
  {"java/lang/ThreadGroup", "setMaxPriority", "(I)V", w1359, w1359},
  {"java/lang/ThreadGroup", "toString", "()Ljava/lang/String;", w1360, w1360},
  {"java/lang/ThreadGroup", "uncaughtException", "(Ljava/lang/Thread;Ljava/lang/Throwable;)V", w1361, w1361},
  {"java/lang/ThreadLocal", "<init>", "()V", w1362, w1362},
  {"java/lang/ThreadLocal", "get", "()Ljava/lang/Object;", w1363, w1363},
  {"java/lang/ThreadLocal", "remove", "()V", w1364, w1364},
  {"java/lang/ThreadLocal", "set", "(Ljava/lang/Object;)V", w1365, w1365},
  {"java/lang/ThreadLocal", "withInitial", "(Ljava/util/function/Supplier;)Ljava/lang/ThreadLocal;", w1366, w1366},
  {"java/lang/Throwable", "<init>", "()V", w1367, w1367},
  {"java/lang/Throwable", "<init>", "(Ljava/lang/String;)V", w1368, w1368},
  {"java/lang/Throwable", "<init>", "(Ljava/lang/String;Ljava/lang/Throwable;)V", w1369, w1369},
  {"java/lang/Throwable", "<init>", "(Ljava/lang/Throwable;)V", w1370, w1370},
  {"java/lang/Throwable", "addSuppressed", "(Ljava/lang/Throwable;)V", w1371, w1371},
  {"java/lang/Throwable", "fillInStackTrace", "()Ljava/lang/Throwable;", w1372, w1372},
  {"java/lang/Throwable", "getCause", "()Ljava/lang/Throwable;", w1373, w1373},
  {"java/lang/Throwable", "getMessage", "()Ljava/lang/String;", w1374, w1374},
  {"java/lang/Throwable", "getStackTrace", "()[Ljava/lang/StackTraceElement;", w1375, w1375},
  {"java/lang/Throwable", "getSuppressed", "()[Ljava/lang/Throwable;", w1376, w1376},
  {"java/lang/Throwable", "initCause", "(Ljava/lang/Throwable;)Ljava/lang/Throwable;", w1377, w1377},
  {"java/lang/Throwable", "printStackTrace", "()V", w1378, w1378},
  {"java/lang/Throwable", "printStackTrace", "(Ljava/io/PrintStream;)V", w1379, w1379},
  {"java/lang/Throwable", "printStackTrace", "(Ljava/io/PrintWriter;)V", w1380, w1380},
  {"java/lang/Throwable", "toString", "()Ljava/lang/String;", w1381, w1381},
  {"java/lang/UnsatisfiedLinkError", "<init>", "()V", w1382, w1382},
  {"java/lang/UnsatisfiedLinkError", "<init>", "(Ljava/lang/String;)V", w1383, w1383},
  {"java/lang/VerifyError", "<init>", "()V", w1384, w1384},
  {"java/lang/VerifyError", "<init>", "(Ljava/lang/String;)V", w1385, w1385},
  {"java/lang/invoke/CallSite", "dynamicInvoker", "()Ljava/lang/invoke/MethodHandle;", w1386, w1386},
  {"java/lang/invoke/CallSite", "getTarget", "()Ljava/lang/invoke/MethodHandle;", w1387, w1387},
  {"java/lang/invoke/CallSite", "setTarget", "(Ljava/lang/invoke/MethodHandle;)V", w1388, w1388},
  {"java/lang/invoke/CallSite", "type", "()Ljava/lang/invoke/MethodType;", w1389, w1389},
  {"java/lang/invoke/ConstantCallSite", "<init>", "(Ljava/lang/invoke/MethodHandle;)V", w1390, w1390},
  {"java/lang/invoke/ConstantCallSite", "<init>", "(Ljava/lang/invoke/MethodType;Ljava/lang/invoke/MethodHandle;)V", w1391, w1391},
  {"java/lang/invoke/LambdaMetafactory", "metafactory", "(Ljava/lang/invoke/MethodHandles$Lookup;Ljava/lang/String;Ljava/lang/invoke/MethodType;Ljava/lang/invoke/MethodType;Ljava/lang/invoke/MethodHandle;Ljava/lang/invoke/MethodType;)Ljava/lang/invoke/CallSite;", w2784, w2784},
  {"java/lang/invoke/MethodHandle", "asCollector", "(ILjava/lang/Class;I)Ljava/lang/invoke/MethodHandle;", w1392, w1392},
  {"java/lang/invoke/MethodHandle", "asCollector", "(Ljava/lang/Class;I)Ljava/lang/invoke/MethodHandle;", w1393, w1393},
  {"java/lang/invoke/MethodHandle", "asFixedArity", "()Ljava/lang/invoke/MethodHandle;", w1394, w1394},
  {"java/lang/invoke/MethodHandle", "asSpreader", "(ILjava/lang/Class;I)Ljava/lang/invoke/MethodHandle;", w1395, w1395},
  {"java/lang/invoke/MethodHandle", "asSpreader", "(Ljava/lang/Class;I)Ljava/lang/invoke/MethodHandle;", w1396, w1396},
  {"java/lang/invoke/MethodHandle", "asType", "(Ljava/lang/invoke/MethodType;)Ljava/lang/invoke/MethodHandle;", w1397, w1397},
  {"java/lang/invoke/MethodHandle", "asVarargsCollector", "(Ljava/lang/Class;)Ljava/lang/invoke/MethodHandle;", w1398, w1398},
  {"java/lang/invoke/MethodHandle", "bindTo", "(Ljava/lang/Object;)Ljava/lang/invoke/MethodHandle;", w1399, w1399},
  {"java/lang/invoke/MethodHandle", "invokeWithArguments", "(Ljava/util/List;)Ljava/lang/Object;", w1400, w1400},
  {"java/lang/invoke/MethodHandle", "invokeWithArguments", "([Ljava/lang/Object;)Ljava/lang/Object;", w1401, w1401},
  {"java/lang/invoke/MethodHandle", "isVarargsCollector", "()Z", w1402, w1402},
  {"java/lang/invoke/MethodHandle", "toString", "()Ljava/lang/String;", w1403, w1403},
  {"java/lang/invoke/MethodHandle", "type", "()Ljava/lang/invoke/MethodType;", w1404, w1404},
  {"java/lang/invoke/MethodHandles", "arrayConstructor", "(Ljava/lang/Class;)Ljava/lang/invoke/MethodHandle;", w1405, w1405},
  {"java/lang/invoke/MethodHandles", "arrayElementGetter", "(Ljava/lang/Class;)Ljava/lang/invoke/MethodHandle;", w1406, w1406},
  {"java/lang/invoke/MethodHandles", "arrayElementSetter", "(Ljava/lang/Class;)Ljava/lang/invoke/MethodHandle;", w1407, w1407},
  {"java/lang/invoke/MethodHandles", "arrayElementVarHandle", "(Ljava/lang/Class;)Ljava/lang/invoke/VarHandle;", w1408, w1408},
  {"java/lang/invoke/MethodHandles", "arrayLength", "(Ljava/lang/Class;)Ljava/lang/invoke/MethodHandle;", w1409, w1409},
  {"java/lang/invoke/MethodHandles", "classData", "(Ljava/lang/invoke/MethodHandles$Lookup;Ljava/lang/String;Ljava/lang/Class;)Ljava/lang/Object;", w2761, w2761},
  {"java/lang/invoke/MethodHandles", "classDataAt", "(Ljava/lang/invoke/MethodHandles$Lookup;Ljava/lang/String;Ljava/lang/Class;I)Ljava/lang/Object;", w2762, w2762},
  {"java/lang/invoke/MethodHandles", "collectArguments", "(Ljava/lang/invoke/MethodHandle;ILjava/lang/invoke/MethodHandle;)Ljava/lang/invoke/MethodHandle;", w1410, w1410},
  {"java/lang/invoke/MethodHandles", "constant", "(Ljava/lang/Class;Ljava/lang/Object;)Ljava/lang/invoke/MethodHandle;", w1411, w1411},
  {"java/lang/invoke/MethodHandles", "dropArguments", "(Ljava/lang/invoke/MethodHandle;ILjava/util/List;)Ljava/lang/invoke/MethodHandle;", w1412, w1412},
  {"java/lang/invoke/MethodHandles", "dropArguments", "(Ljava/lang/invoke/MethodHandle;I[Ljava/lang/Class;)Ljava/lang/invoke/MethodHandle;", w1413, w1413},
  {"java/lang/invoke/MethodHandles", "empty", "(Ljava/lang/invoke/MethodType;)Ljava/lang/invoke/MethodHandle;", w1414, w1414},
  {"java/lang/invoke/MethodHandles", "exactInvoker", "(Ljava/lang/invoke/MethodType;)Ljava/lang/invoke/MethodHandle;", w1415, w1415},
  {"java/lang/invoke/MethodHandles", "explicitCastArguments", "(Ljava/lang/invoke/MethodHandle;Ljava/lang/invoke/MethodType;)Ljava/lang/invoke/MethodHandle;", w1416, w1416},
  {"java/lang/invoke/MethodHandles", "filterArguments", "(Ljava/lang/invoke/MethodHandle;I[Ljava/lang/invoke/MethodHandle;)Ljava/lang/invoke/MethodHandle;", w1417, w1417},
  {"java/lang/invoke/MethodHandles", "filterReturnValue", "(Ljava/lang/invoke/MethodHandle;Ljava/lang/invoke/MethodHandle;)Ljava/lang/invoke/MethodHandle;", w1418, w1418},
  {"java/lang/invoke/MethodHandles", "foldArguments", "(Ljava/lang/invoke/MethodHandle;ILjava/lang/invoke/MethodHandle;)Ljava/lang/invoke/MethodHandle;", w1419, w1419},
  {"java/lang/invoke/MethodHandles", "foldArguments", "(Ljava/lang/invoke/MethodHandle;Ljava/lang/invoke/MethodHandle;)Ljava/lang/invoke/MethodHandle;", w1420, w1420},
  {"java/lang/invoke/MethodHandles", "guardWithTest", "(Ljava/lang/invoke/MethodHandle;Ljava/lang/invoke/MethodHandle;Ljava/lang/invoke/MethodHandle;)Ljava/lang/invoke/MethodHandle;", w1421, w1421},
  {"java/lang/invoke/MethodHandles", "identity", "(Ljava/lang/Class;)Ljava/lang/invoke/MethodHandle;", w1422, w1422},
  {"java/lang/invoke/MethodHandles", "insertArguments", "(Ljava/lang/invoke/MethodHandle;I[Ljava/lang/Object;)Ljava/lang/invoke/MethodHandle;", w1423, w1423},
  {"java/lang/invoke/MethodHandles", "invoker", "(Ljava/lang/invoke/MethodType;)Ljava/lang/invoke/MethodHandle;", w1424, w1424},
  {"java/lang/invoke/MethodHandles", "lookup", "()Ljava/lang/invoke/MethodHandles$Lookup;", w1425, w1425},
  {"java/lang/invoke/MethodHandles", "privateLookupIn", "(Ljava/lang/Class;Ljava/lang/invoke/MethodHandles$Lookup;)Ljava/lang/invoke/MethodHandles$Lookup;", w1426, w1426},
  {"java/lang/invoke/MethodHandles", "publicLookup", "()Ljava/lang/invoke/MethodHandles$Lookup;", w1427, w1427},
  {"java/lang/invoke/MethodHandles", "spreadInvoker", "(Ljava/lang/invoke/MethodType;I)Ljava/lang/invoke/MethodHandle;", w1428, w1428},
  {"java/lang/invoke/MethodHandles", "zero", "(Ljava/lang/Class;)Ljava/lang/invoke/MethodHandle;", w1429, w1429},
  {"java/lang/invoke/MethodHandles$Lookup", "accessClass", "(Ljava/lang/Class;)Ljava/lang/Class;", w1430, w1430},
  {"java/lang/invoke/MethodHandles$Lookup", "bind", "(Ljava/lang/Object;Ljava/lang/String;Ljava/lang/invoke/MethodType;)Ljava/lang/invoke/MethodHandle;", w1431, w1431},
  {"java/lang/invoke/MethodHandles$Lookup", "defineClass", "([B)Ljava/lang/Class;", w1432, w1432},
  {"java/lang/invoke/MethodHandles$Lookup", "defineHiddenClass", "([BZ[Ljava/lang/invoke/MethodHandles$Lookup$ClassOption;)Ljava/lang/invoke/MethodHandles$Lookup;", w2763, w2763},
  {"java/lang/invoke/MethodHandles$Lookup", "defineHiddenClassWithClassData", "([BLjava/lang/Object;Z[Ljava/lang/invoke/MethodHandles$Lookup$ClassOption;)Ljava/lang/invoke/MethodHandles$Lookup;", w2764, w2764},
  {"java/lang/invoke/MethodHandles$Lookup", "dropLookupMode", "(I)Ljava/lang/invoke/MethodHandles$Lookup;", w1433, w1433},
  {"java/lang/invoke/MethodHandles$Lookup", "ensureInitialized", "(Ljava/lang/Class;)Ljava/lang/Class;", w1434, w1434},
  {"java/lang/invoke/MethodHandles$Lookup", "findClass", "(Ljava/lang/String;)Ljava/lang/Class;", w1435, w1435},
  {"java/lang/invoke/MethodHandles$Lookup", "findConstructor", "(Ljava/lang/Class;Ljava/lang/invoke/MethodType;)Ljava/lang/invoke/MethodHandle;", w1436, w1436},
  {"java/lang/invoke/MethodHandles$Lookup", "findGetter", "(Ljava/lang/Class;Ljava/lang/String;Ljava/lang/Class;)Ljava/lang/invoke/MethodHandle;", w1437, w1437},
  {"java/lang/invoke/MethodHandles$Lookup", "findSetter", "(Ljava/lang/Class;Ljava/lang/String;Ljava/lang/Class;)Ljava/lang/invoke/MethodHandle;", w1438, w1438},
  {"java/lang/invoke/MethodHandles$Lookup", "findSpecial", "(Ljava/lang/Class;Ljava/lang/String;Ljava/lang/invoke/MethodType;Ljava/lang/Class;)Ljava/lang/invoke/MethodHandle;", w1439, w1439},
  {"java/lang/invoke/MethodHandles$Lookup", "findStatic", "(Ljava/lang/Class;Ljava/lang/String;Ljava/lang/invoke/MethodType;)Ljava/lang/invoke/MethodHandle;", w1440, w1440},
  {"java/lang/invoke/MethodHandles$Lookup", "findStaticGetter", "(Ljava/lang/Class;Ljava/lang/String;Ljava/lang/Class;)Ljava/lang/invoke/MethodHandle;", w1441, w1441},
  {"java/lang/invoke/MethodHandles$Lookup", "findStaticSetter", "(Ljava/lang/Class;Ljava/lang/String;Ljava/lang/Class;)Ljava/lang/invoke/MethodHandle;", w1442, w1442},
  {"java/lang/invoke/MethodHandles$Lookup", "findStaticVarHandle", "(Ljava/lang/Class;Ljava/lang/String;Ljava/lang/Class;)Ljava/lang/invoke/VarHandle;", w1443, w1443},
  {"java/lang/invoke/MethodHandles$Lookup", "findVarHandle", "(Ljava/lang/Class;Ljava/lang/String;Ljava/lang/Class;)Ljava/lang/invoke/VarHandle;", w1444, w1444},
  {"java/lang/invoke/MethodHandles$Lookup", "findVirtual", "(Ljava/lang/Class;Ljava/lang/String;Ljava/lang/invoke/MethodType;)Ljava/lang/invoke/MethodHandle;", w1445, w1445},
  {"java/lang/invoke/MethodHandles$Lookup", "hasFullPrivilegeAccess", "()Z", w1446, w1446},
  {"java/lang/invoke/MethodHandles$Lookup", "hasPrivateAccess", "()Z", w1447, w1447},
  {"java/lang/invoke/MethodHandles$Lookup", "in", "(Ljava/lang/Class;)Ljava/lang/invoke/MethodHandles$Lookup;", w1448, w1448},
  {"java/lang/invoke/MethodHandles$Lookup", "lookupClass", "()Ljava/lang/Class;", w1449, w1449},
  {"java/lang/invoke/MethodHandles$Lookup", "lookupModes", "()I", w1450, w1450},
  {"java/lang/invoke/MethodHandles$Lookup", "previousLookupClass", "()Ljava/lang/Class;", w1451, w1451},
  {"java/lang/invoke/MethodHandles$Lookup", "toString", "()Ljava/lang/String;", w1452, w1452},
  {"java/lang/invoke/MethodHandles$Lookup$ClassOption", "valueOf", "(Ljava/lang/String;)Ljava/lang/invoke/MethodHandles$Lookup$ClassOption;", w2766, w2766},
  {"java/lang/invoke/MethodHandles$Lookup$ClassOption", "values", "()[Ljava/lang/invoke/MethodHandles$Lookup$ClassOption;", w2765, w2765},
  {"java/lang/invoke/MethodType", "appendParameterTypes", "(Ljava/util/List;)Ljava/lang/invoke/MethodType;", w1453, w1453},
  {"java/lang/invoke/MethodType", "appendParameterTypes", "([Ljava/lang/Class;)Ljava/lang/invoke/MethodType;", w1454, w1454},
  {"java/lang/invoke/MethodType", "changeParameterType", "(ILjava/lang/Class;)Ljava/lang/invoke/MethodType;", w1455, w1455},
  {"java/lang/invoke/MethodType", "changeReturnType", "(Ljava/lang/Class;)Ljava/lang/invoke/MethodType;", w1456, w1456},
  {"java/lang/invoke/MethodType", "descriptorString", "()Ljava/lang/String;", w1457, w1457},
  {"java/lang/invoke/MethodType", "dropParameterTypes", "(II)Ljava/lang/invoke/MethodType;", w1458, w1458},
  {"java/lang/invoke/MethodType", "equals", "(Ljava/lang/Object;)Z", w1459, w1459},
  {"java/lang/invoke/MethodType", "erase", "()Ljava/lang/invoke/MethodType;", w1460, w1460},
  {"java/lang/invoke/MethodType", "fromMethodDescriptorString", "(Ljava/lang/String;Ljava/lang/ClassLoader;)Ljava/lang/invoke/MethodType;", w1461, w1461},
  {"java/lang/invoke/MethodType", "generic", "()Ljava/lang/invoke/MethodType;", w1462, w1462},
  {"java/lang/invoke/MethodType", "hasPrimitives", "()Z", w1463, w1463},
  {"java/lang/invoke/MethodType", "hasWrappers", "()Z", w1464, w1464},
  {"java/lang/invoke/MethodType", "hashCode", "()I", w1465, w1465},
  {"java/lang/invoke/MethodType", "insertParameterTypes", "(ILjava/util/List;)Ljava/lang/invoke/MethodType;", w1466, w1466},
  {"java/lang/invoke/MethodType", "insertParameterTypes", "(I[Ljava/lang/Class;)Ljava/lang/invoke/MethodType;", w1467, w1467},
  {"java/lang/invoke/MethodType", "lastParameterType", "()Ljava/lang/Class;", w1468, w1468},
  {"java/lang/invoke/MethodType", "methodType", "(Ljava/lang/Class;)Ljava/lang/invoke/MethodType;", w1469, w1469},
  {"java/lang/invoke/MethodType", "methodType", "(Ljava/lang/Class;Ljava/lang/Class;)Ljava/lang/invoke/MethodType;", w1470, w1470},
  {"java/lang/invoke/MethodType", "methodType", "(Ljava/lang/Class;Ljava/lang/Class;[Ljava/lang/Class;)Ljava/lang/invoke/MethodType;", w1471, w1471},
  {"java/lang/invoke/MethodType", "methodType", "(Ljava/lang/Class;Ljava/lang/invoke/MethodType;)Ljava/lang/invoke/MethodType;", w1472, w1472},
  {"java/lang/invoke/MethodType", "methodType", "(Ljava/lang/Class;Ljava/util/List;)Ljava/lang/invoke/MethodType;", w1473, w1473},
  {"java/lang/invoke/MethodType", "methodType", "(Ljava/lang/Class;[Ljava/lang/Class;)Ljava/lang/invoke/MethodType;", w1474, w1474},
  {"java/lang/invoke/MethodType", "parameterArray", "()[Ljava/lang/Class;", w1475, w1475},
  {"java/lang/invoke/MethodType", "parameterCount", "()I", w1476, w1476},
  {"java/lang/invoke/MethodType", "parameterList", "()Ljava/util/List;", w1477, w1477},
  {"java/lang/invoke/MethodType", "parameterType", "(I)Ljava/lang/Class;", w1478, w1478},
  {"java/lang/invoke/MethodType", "returnType", "()Ljava/lang/Class;", w1479, w1479},
  {"java/lang/invoke/MethodType", "toMethodDescriptorString", "()Ljava/lang/String;", w1480, w1480},
  {"java/lang/invoke/MethodType", "toString", "()Ljava/lang/String;", w1481, w1481},
  {"java/lang/invoke/MethodType", "unwrap", "()Ljava/lang/invoke/MethodType;", w1482, w1482},
  {"java/lang/invoke/MethodType", "wrap", "()Ljava/lang/invoke/MethodType;", w1483, w1483},
  {"java/lang/invoke/MutableCallSite", "<init>", "(Ljava/lang/invoke/MethodHandle;)V", w1484, w1484},
  {"java/lang/invoke/MutableCallSite", "<init>", "(Ljava/lang/invoke/MethodType;)V", w1485, w1485},
  {"java/lang/invoke/MutableCallSite", "syncAll", "([Ljava/lang/invoke/MethodHandle;)V", w1486, w1486},
  {"java/lang/invoke/VarHandle", "acquireFence", "()V", w1487, w1487},
  {"java/lang/invoke/VarHandle", "fullFence", "()V", w1488, w1488},
  {"java/lang/invoke/VarHandle", "hasInvokeExactBehavior", "()Z", w1489, w1489},
  {"java/lang/invoke/VarHandle", "loadLoadFence", "()V", w1490, w1490},
  {"java/lang/invoke/VarHandle", "releaseFence", "()V", w1491, w1491},
  {"java/lang/invoke/VarHandle", "storeStoreFence", "()V", w1492, w1492},
  {"java/lang/invoke/VarHandle", "withInvokeBehavior", "()Ljava/lang/invoke/VarHandle;", w1493, w1493},
  {"java/lang/invoke/VarHandle", "withInvokeExactBehavior", "()Ljava/lang/invoke/VarHandle;", w1494, w1494},
  {"java/lang/invoke/VolatileCallSite", "<init>", "(Ljava/lang/invoke/MethodHandle;)V", w1495, w1495},
  {"java/lang/invoke/VolatileCallSite", "<init>", "(Ljava/lang/invoke/MethodType;)V", w1496, w1496},
  {"java/lang/management/BufferPoolMXBean", "getObjectName", "()Ljavax/management/ObjectName;", w1497, w1497},
  {"java/lang/management/ClassLoadingMXBean", "getLoadedClassCount", "()I", w1498, w1498},
  {"java/lang/management/ClassLoadingMXBean", "getObjectName", "()Ljavax/management/ObjectName;", w1499, w1499},
  {"java/lang/management/ClassLoadingMXBean", "getTotalLoadedClassCount", "()J", w1500, w1500},
  {"java/lang/management/ClassLoadingMXBean", "getUnloadedClassCount", "()J", w1501, w1501},
  {"java/lang/management/ClassLoadingMXBean", "isVerbose", "()Z", w1502, w1502},
  {"java/lang/management/ClassLoadingMXBean", "setVerbose", "(Z)V", w1503, w1503},
  {"java/lang/management/CompilationMXBean", "getName", "()Ljava/lang/String;", w1504, w1504},
  {"java/lang/management/CompilationMXBean", "getObjectName", "()Ljavax/management/ObjectName;", w1505, w1505},
  {"java/lang/management/CompilationMXBean", "getTotalCompilationTime", "()J", w1506, w1506},
  {"java/lang/management/CompilationMXBean", "isCompilationTimeMonitoringSupported", "()Z", w1507, w1507},
  {"java/lang/management/GarbageCollectorMXBean", "getCollectionCount", "()J", w1508, w1508},
  {"java/lang/management/GarbageCollectorMXBean", "getCollectionTime", "()J", w1509, w1509},
  {"java/lang/management/GarbageCollectorMXBean", "getMemoryPoolNames", "()[Ljava/lang/String;", w1510, w1510},
  {"java/lang/management/GarbageCollectorMXBean", "getName", "()Ljava/lang/String;", w1511, w1511},
  {"java/lang/management/GarbageCollectorMXBean", "getObjectName", "()Ljavax/management/ObjectName;", w1512, w1512},
  {"java/lang/management/GarbageCollectorMXBean", "isValid", "()Z", w1513, w1513},
  {"java/lang/management/LockInfo", "getClassName", "()Ljava/lang/String;", w1514, w1514},
  {"java/lang/management/LockInfo", "getIdentityHashCode", "()I", w1515, w1515},
  {"java/lang/management/LockInfo", "toString", "()Ljava/lang/String;", w1516, w1516},
  {"java/lang/management/ManagementFactory", "getClassLoadingMXBean", "()Ljava/lang/management/ClassLoadingMXBean;", w1517, w1517},
  {"java/lang/management/ManagementFactory", "getCompilationMXBean", "()Ljava/lang/management/CompilationMXBean;", w1518, w1518},
  {"java/lang/management/ManagementFactory", "getGarbageCollectorMXBeans", "()Ljava/util/List;", w1519, w1519},
  {"java/lang/management/ManagementFactory", "getMemoryMXBean", "()Ljava/lang/management/MemoryMXBean;", w1520, w1520},
  {"java/lang/management/ManagementFactory", "getMemoryManagerMXBeans", "()Ljava/util/List;", w1521, w1521},
  {"java/lang/management/ManagementFactory", "getMemoryPoolMXBeans", "()Ljava/util/List;", w1522, w1522},
  {"java/lang/management/ManagementFactory", "getOperatingSystemMXBean", "()Ljava/lang/management/OperatingSystemMXBean;", w1523, w1523},
  {"java/lang/management/ManagementFactory", "getPlatformMBeanServer", "()Ljavax/management/MBeanServer;", w1524, w1524},
  {"java/lang/management/ManagementFactory", "getPlatformMXBean", "(Ljava/lang/Class;)Ljava/lang/management/PlatformManagedObject;", w1525, w1525},
  {"java/lang/management/ManagementFactory", "getPlatformMXBean", "(Ljavax/management/MBeanServerConnection;Ljava/lang/Class;)Ljava/lang/management/PlatformManagedObject;", w1526, w1526},
  {"java/lang/management/ManagementFactory", "getPlatformMXBeans", "(Ljava/lang/Class;)Ljava/util/List;", w1527, w1527},
  {"java/lang/management/ManagementFactory", "getPlatformMXBeans", "(Ljavax/management/MBeanServerConnection;Ljava/lang/Class;)Ljava/util/List;", w1528, w1528},
  {"java/lang/management/ManagementFactory", "getPlatformManagementInterfaces", "()Ljava/util/Set;", w1529, w1529},
  {"java/lang/management/ManagementFactory", "getRuntimeMXBean", "()Ljava/lang/management/RuntimeMXBean;", w1530, w1530},
  {"java/lang/management/ManagementFactory", "getThreadMXBean", "()Ljava/lang/management/ThreadMXBean;", w1531, w1531},
  {"java/lang/management/ManagementFactory", "newPlatformMXBeanProxy", "(Ljavax/management/MBeanServerConnection;Ljava/lang/String;Ljava/lang/Class;)Ljava/lang/Object;", w1532, w1532},
  {"java/lang/management/MemoryMXBean", "gc", "()V", w1533, w1533},
  {"java/lang/management/MemoryMXBean", "getHeapMemoryUsage", "()Ljava/lang/management/MemoryUsage;", w1534, w1534},
  {"java/lang/management/MemoryMXBean", "getNonHeapMemoryUsage", "()Ljava/lang/management/MemoryUsage;", w1535, w1535},
  {"java/lang/management/MemoryMXBean", "getObjectName", "()Ljavax/management/ObjectName;", w1536, w1536},
  {"java/lang/management/MemoryMXBean", "getObjectPendingFinalizationCount", "()I", w1537, w1537},
  {"java/lang/management/MemoryMXBean", "isVerbose", "()Z", w1538, w1538},
  {"java/lang/management/MemoryMXBean", "setVerbose", "(Z)V", w1539, w1539},
  {"java/lang/management/MemoryManagerMXBean", "getMemoryPoolNames", "()[Ljava/lang/String;", w1540, w1540},
  {"java/lang/management/MemoryManagerMXBean", "getName", "()Ljava/lang/String;", w1541, w1541},
  {"java/lang/management/MemoryManagerMXBean", "getObjectName", "()Ljavax/management/ObjectName;", w1542, w1542},
  {"java/lang/management/MemoryManagerMXBean", "isValid", "()Z", w1543, w1543},
  {"java/lang/management/MemoryPoolMXBean", "getCollectionUsage", "()Ljava/lang/management/MemoryUsage;", w1544, w1544},
  {"java/lang/management/MemoryPoolMXBean", "getCollectionUsageThreshold", "()J", w1545, w1545},
  {"java/lang/management/MemoryPoolMXBean", "getCollectionUsageThresholdCount", "()J", w1546, w1546},
  {"java/lang/management/MemoryPoolMXBean", "getMemoryManagerNames", "()[Ljava/lang/String;", w1547, w1547},
  {"java/lang/management/MemoryPoolMXBean", "getName", "()Ljava/lang/String;", w1548, w1548},
  {"java/lang/management/MemoryPoolMXBean", "getObjectName", "()Ljavax/management/ObjectName;", w1549, w1549},
  {"java/lang/management/MemoryPoolMXBean", "getPeakUsage", "()Ljava/lang/management/MemoryUsage;", w1550, w1550},
  {"java/lang/management/MemoryPoolMXBean", "getType", "()Ljava/lang/management/MemoryType;", w1551, w1551},
  {"java/lang/management/MemoryPoolMXBean", "getUsage", "()Ljava/lang/management/MemoryUsage;", w1552, w1552},
  {"java/lang/management/MemoryPoolMXBean", "getUsageThreshold", "()J", w1553, w1553},
  {"java/lang/management/MemoryPoolMXBean", "getUsageThresholdCount", "()J", w1554, w1554},
  {"java/lang/management/MemoryPoolMXBean", "isCollectionUsageThresholdExceeded", "()Z", w1555, w1555},
  {"java/lang/management/MemoryPoolMXBean", "isCollectionUsageThresholdSupported", "()Z", w1556, w1556},
  {"java/lang/management/MemoryPoolMXBean", "isUsageThresholdExceeded", "()Z", w1557, w1557},
  {"java/lang/management/MemoryPoolMXBean", "isUsageThresholdSupported", "()Z", w1558, w1558},
  {"java/lang/management/MemoryPoolMXBean", "isValid", "()Z", w1559, w1559},
  {"java/lang/management/MemoryPoolMXBean", "resetPeakUsage", "()V", w1560, w1560},
  {"java/lang/management/MemoryPoolMXBean", "setCollectionUsageThreshold", "(J)V", w1561, w1561},
  {"java/lang/management/MemoryPoolMXBean", "setUsageThreshold", "(J)V", w1562, w1562},
  {"java/lang/management/MemoryType", "toString", "()Ljava/lang/String;", w1563, w1563},
  {"java/lang/management/MemoryType", "valueOf", "(Ljava/lang/String;)Ljava/lang/management/MemoryType;", w1564, w1564},
  {"java/lang/management/MemoryType", "values", "()[Ljava/lang/management/MemoryType;", w1565, w1565},
  {"java/lang/management/MemoryUsage", "<init>", "(JJJJ)V", w1566, w1566},
  {"java/lang/management/MemoryUsage", "getCommitted", "()J", w1567, w1567},
  {"java/lang/management/MemoryUsage", "getInit", "()J", w1568, w1568},
  {"java/lang/management/MemoryUsage", "getMax", "()J", w1569, w1569},
  {"java/lang/management/MemoryUsage", "getUsed", "()J", w1570, w1570},
  {"java/lang/management/MemoryUsage", "toString", "()Ljava/lang/String;", w1571, w1571},
  {"java/lang/management/MonitorInfo", "getClassName", "()Ljava/lang/String;", w1572, w1572},
  {"java/lang/management/MonitorInfo", "getIdentityHashCode", "()I", w1573, w1573},
  {"java/lang/management/MonitorInfo", "toString", "()Ljava/lang/String;", w1574, w1574},
  {"java/lang/management/OperatingSystemMXBean", "getArch", "()Ljava/lang/String;", w1575, w1575},
  {"java/lang/management/OperatingSystemMXBean", "getAvailableProcessors", "()I", w1576, w1576},
  {"java/lang/management/OperatingSystemMXBean", "getName", "()Ljava/lang/String;", w1577, w1577},
  {"java/lang/management/OperatingSystemMXBean", "getObjectName", "()Ljavax/management/ObjectName;", w1578, w1578},
  {"java/lang/management/OperatingSystemMXBean", "getSystemLoadAverage", "()D", w1579, w1579},
  {"java/lang/management/OperatingSystemMXBean", "getVersion", "()Ljava/lang/String;", w1580, w1580},
  {"java/lang/management/PlatformManagedObject", "getObjectName", "()Ljavax/management/ObjectName;", w1581, w1581},
  {"java/lang/management/RuntimeMXBean", "getBootClassPath", "()Ljava/lang/String;", w1582, w1582},
  {"java/lang/management/RuntimeMXBean", "getClassPath", "()Ljava/lang/String;", w1583, w1583},
  {"java/lang/management/RuntimeMXBean", "getInputArguments", "()Ljava/util/List;", w1584, w1584},
  {"java/lang/management/RuntimeMXBean", "getLibraryPath", "()Ljava/lang/String;", w1585, w1585},
  {"java/lang/management/RuntimeMXBean", "getManagementSpecVersion", "()Ljava/lang/String;", w1586, w1586},
  {"java/lang/management/RuntimeMXBean", "getName", "()Ljava/lang/String;", w1587, w1587},
  {"java/lang/management/RuntimeMXBean", "getObjectName", "()Ljavax/management/ObjectName;", w1588, w1588},
  {"java/lang/management/RuntimeMXBean", "getPid", "()J", w1589, w1589},
  {"java/lang/management/RuntimeMXBean", "getSpecName", "()Ljava/lang/String;", w1590, w1590},
  {"java/lang/management/RuntimeMXBean", "getSpecVendor", "()Ljava/lang/String;", w1591, w1591},
  {"java/lang/management/RuntimeMXBean", "getSpecVersion", "()Ljava/lang/String;", w1592, w1592},
  {"java/lang/management/RuntimeMXBean", "getStartTime", "()J", w1593, w1593},
  {"java/lang/management/RuntimeMXBean", "getSystemProperties", "()Ljava/util/Map;", w1594, w1594},
  {"java/lang/management/RuntimeMXBean", "getUptime", "()J", w1595, w1595},
  {"java/lang/management/RuntimeMXBean", "getVmName", "()Ljava/lang/String;", w1596, w1596},
  {"java/lang/management/RuntimeMXBean", "getVmVendor", "()Ljava/lang/String;", w1597, w1597},
  {"java/lang/management/RuntimeMXBean", "getVmVersion", "()Ljava/lang/String;", w1598, w1598},
  {"java/lang/management/RuntimeMXBean", "isBootClassPathSupported", "()Z", w1599, w1599},
  {"java/lang/management/ThreadInfo", "from", "(Ljavax/management/openmbean/CompositeData;)Ljava/lang/management/ThreadInfo;", w1600, w1600},
  {"java/lang/management/ThreadInfo", "getBlockedCount", "()J", w1601, w1601},
  {"java/lang/management/ThreadInfo", "getBlockedTime", "()J", w1602, w1602},
  {"java/lang/management/ThreadInfo", "getLockInfo", "()Ljava/lang/management/LockInfo;", w1603, w1603},
  {"java/lang/management/ThreadInfo", "getLockName", "()Ljava/lang/String;", w1604, w1604},
  {"java/lang/management/ThreadInfo", "getLockOwnerId", "()J", w1605, w1605},
  {"java/lang/management/ThreadInfo", "getLockOwnerName", "()Ljava/lang/String;", w1606, w1606},
  {"java/lang/management/ThreadInfo", "getLockedMonitors", "()[Ljava/lang/management/MonitorInfo;", w1607, w1607},
  {"java/lang/management/ThreadInfo", "getLockedSynchronizers", "()[Ljava/lang/management/LockInfo;", w1608, w1608},
  {"java/lang/management/ThreadInfo", "getPriority", "()I", w1609, w1609},
  {"java/lang/management/ThreadInfo", "getStackTrace", "()[Ljava/lang/StackTraceElement;", w1610, w1610},
  {"java/lang/management/ThreadInfo", "getThreadId", "()J", w1611, w1611},
  {"java/lang/management/ThreadInfo", "getThreadName", "()Ljava/lang/String;", w1612, w1612},
  {"java/lang/management/ThreadInfo", "getThreadState", "()Ljava/lang/Thread$State;", w1613, w1613},
  {"java/lang/management/ThreadInfo", "getWaitedCount", "()J", w1614, w1614},
  {"java/lang/management/ThreadInfo", "getWaitedTime", "()J", w1615, w1615},
  {"java/lang/management/ThreadInfo", "isDaemon", "()Z", w1616, w1616},
  {"java/lang/management/ThreadInfo", "isInNative", "()Z", w1617, w1617},
  {"java/lang/management/ThreadInfo", "isSuspended", "()Z", w1618, w1618},
  {"java/lang/management/ThreadInfo", "toString", "()Ljava/lang/String;", w1619, w1619},
  {"java/lang/management/ThreadMXBean", "dumpAllThreads", "(ZZ)[Ljava/lang/management/ThreadInfo;", w1620, w1620},
  {"java/lang/management/ThreadMXBean", "dumpAllThreads", "(ZZI)[Ljava/lang/management/ThreadInfo;", w1621, w1621},
  {"java/lang/management/ThreadMXBean", "findDeadlockedThreads", "()[J", w1622, w1622},
  {"java/lang/management/ThreadMXBean", "findMonitorDeadlockedThreads", "()[J", w1623, w1623},
  {"java/lang/management/ThreadMXBean", "getAllThreadIds", "()[J", w1624, w1624},
  {"java/lang/management/ThreadMXBean", "getCurrentThreadCpuTime", "()J", w1625, w1625},
  {"java/lang/management/ThreadMXBean", "getCurrentThreadUserTime", "()J", w1626, w1626},
  {"java/lang/management/ThreadMXBean", "getDaemonThreadCount", "()I", w1627, w1627},
  {"java/lang/management/ThreadMXBean", "getObjectName", "()Ljavax/management/ObjectName;", w1628, w1628},
  {"java/lang/management/ThreadMXBean", "getPeakThreadCount", "()I", w1629, w1629},
  {"java/lang/management/ThreadMXBean", "getThreadCount", "()I", w1630, w1630},
  {"java/lang/management/ThreadMXBean", "getThreadCpuTime", "(J)J", w1631, w1631},
  {"java/lang/management/ThreadMXBean", "getThreadInfo", "(J)Ljava/lang/management/ThreadInfo;", w1632, w1632},
  {"java/lang/management/ThreadMXBean", "getThreadInfo", "(JI)Ljava/lang/management/ThreadInfo;", w1633, w1633},
  {"java/lang/management/ThreadMXBean", "getThreadInfo", "([J)[Ljava/lang/management/ThreadInfo;", w1634, w1634},
  {"java/lang/management/ThreadMXBean", "getThreadInfo", "([JI)[Ljava/lang/management/ThreadInfo;", w1635, w1635},
  {"java/lang/management/ThreadMXBean", "getThreadInfo", "([JZZ)[Ljava/lang/management/ThreadInfo;", w1636, w1636},
  {"java/lang/management/ThreadMXBean", "getThreadInfo", "([JZZI)[Ljava/lang/management/ThreadInfo;", w1637, w1637},
  {"java/lang/management/ThreadMXBean", "getThreadUserTime", "(J)J", w1638, w1638},
  {"java/lang/management/ThreadMXBean", "getTotalStartedThreadCount", "()J", w1639, w1639},
  {"java/lang/management/ThreadMXBean", "isCurrentThreadCpuTimeSupported", "()Z", w1640, w1640},
  {"java/lang/management/ThreadMXBean", "isObjectMonitorUsageSupported", "()Z", w1641, w1641},
  {"java/lang/management/ThreadMXBean", "isSynchronizerUsageSupported", "()Z", w1642, w1642},
  {"java/lang/management/ThreadMXBean", "isThreadContentionMonitoringEnabled", "()Z", w1643, w1643},
  {"java/lang/management/ThreadMXBean", "isThreadContentionMonitoringSupported", "()Z", w1644, w1644},
  {"java/lang/management/ThreadMXBean", "isThreadCpuTimeEnabled", "()Z", w1645, w1645},
  {"java/lang/management/ThreadMXBean", "isThreadCpuTimeSupported", "()Z", w1646, w1646},
  {"java/lang/management/ThreadMXBean", "resetPeakThreadCount", "()V", w1647, w1647},
  {"java/lang/management/ThreadMXBean", "setThreadContentionMonitoringEnabled", "(Z)V", w1648, w1648},
  {"java/lang/management/ThreadMXBean", "setThreadCpuTimeEnabled", "(Z)V", w1649, w1649},
  {"java/lang/module/Configuration", "empty", "()Ljava/lang/module/Configuration;", w1650, w1650},
  {"java/lang/module/Configuration", "findModule", "(Ljava/lang/String;)Ljava/util/Optional;", w1651, w1651},
  {"java/lang/module/Configuration", "modules", "()Ljava/util/Set;", w1652, w1652},
  {"java/lang/module/Configuration", "parents", "()Ljava/util/List;", w1653, w1653},
  {"java/lang/module/Configuration", "resolve", "(Ljava/lang/module/ModuleFinder;Ljava/lang/module/ModuleFinder;Ljava/util/Collection;)Ljava/lang/module/Configuration;", w1654, w1654},
  {"java/lang/module/Configuration", "resolve", "(Ljava/lang/module/ModuleFinder;Ljava/util/List;Ljava/lang/module/ModuleFinder;Ljava/util/Collection;)Ljava/lang/module/Configuration;", w1655, w1655},
  {"java/lang/module/Configuration", "resolveAndBind", "(Ljava/lang/module/ModuleFinder;Ljava/lang/module/ModuleFinder;Ljava/util/Collection;)Ljava/lang/module/Configuration;", w1656, w1656},
  {"java/lang/module/Configuration", "resolveAndBind", "(Ljava/lang/module/ModuleFinder;Ljava/util/List;Ljava/lang/module/ModuleFinder;Ljava/util/Collection;)Ljava/lang/module/Configuration;", w1657, w1657},
  {"java/lang/module/ModuleDescriptor", "equals", "(Ljava/lang/Object;)Z", w1658, w1658},
  {"java/lang/module/ModuleDescriptor", "exports", "()Ljava/util/Set;", w1659, w1659},
  {"java/lang/module/ModuleDescriptor", "hashCode", "()I", w1660, w1660},
  {"java/lang/module/ModuleDescriptor", "isAutomatic", "()Z", w1661, w1661},
  {"java/lang/module/ModuleDescriptor", "isOpen", "()Z", w1662, w1662},
  {"java/lang/module/ModuleDescriptor", "mainClass", "()Ljava/util/Optional;", w1663, w1663},
  {"java/lang/module/ModuleDescriptor", "modifiers", "()Ljava/util/Set;", w1664, w1664},
  {"java/lang/module/ModuleDescriptor", "name", "()Ljava/lang/String;", w1665, w1665},
  {"java/lang/module/ModuleDescriptor", "opens", "()Ljava/util/Set;", w1666, w1666},
  {"java/lang/module/ModuleDescriptor", "packages", "()Ljava/util/Set;", w1667, w1667},
  {"java/lang/module/ModuleDescriptor", "provides", "()Ljava/util/Set;", w1668, w1668},
  {"java/lang/module/ModuleDescriptor", "rawVersion", "()Ljava/util/Optional;", w1669, w1669},
  {"java/lang/module/ModuleDescriptor", "requires", "()Ljava/util/Set;", w1670, w1670},
  {"java/lang/module/ModuleDescriptor", "toNameAndVersion", "()Ljava/lang/String;", w1671, w1671},
  {"java/lang/module/ModuleDescriptor", "toString", "()Ljava/lang/String;", w1672, w1672},
  {"java/lang/module/ModuleDescriptor", "uses", "()Ljava/util/Set;", w1673, w1673},
  {"java/lang/module/ModuleDescriptor", "version", "()Ljava/util/Optional;", w1674, w1674},
  {"java/lang/module/ModuleFinder", "find", "(Ljava/lang/String;)Ljava/util/Optional;", w1675, w1675},
  {"java/lang/module/ModuleFinder", "findAll", "()Ljava/util/Set;", w1676, w1676},
  {"java/lang/module/ModuleFinder", "of", "([Ljava/lang/String;)Ljava/lang/module/ModuleFinder;", w1677, w1677},
  {"java/lang/module/ModuleFinder", "of", "([Ljava/nio/file/Path;)Ljava/lang/module/ModuleFinder;", w1678, w1678},
  {"java/lang/module/ModuleFinder", "ofSystem", "()Ljava/lang/module/ModuleFinder;", w1679, w1679},
  {"java/lang/module/ModuleReference", "descriptor", "()Ljava/lang/module/ModuleDescriptor;", w1680, w1680},
  {"java/lang/module/ModuleReference", "location", "()Ljava/util/Optional;", w1681, w1681},
  {"java/lang/module/ResolvedModule", "equals", "(Ljava/lang/Object;)Z", w1682, w1682},
  {"java/lang/module/ResolvedModule", "hashCode", "()I", w1683, w1683},
  {"java/lang/module/ResolvedModule", "name", "()Ljava/lang/String;", w1684, w1684},
  {"java/lang/module/ResolvedModule", "reference", "()Ljava/lang/module/ModuleReference;", w1685, w1685},
  {"java/lang/module/ResolvedModule", "toString", "()Ljava/lang/String;", w1686, w1686},
  {"java/lang/ref/Cleaner", "create", "()Ljava/lang/ref/Cleaner;", w2767, w2767},
  {"java/lang/ref/Cleaner", "create", "(Ljava/util/concurrent/ThreadFactory;)Ljava/lang/ref/Cleaner;", w2768, w2768},
  {"java/lang/ref/Cleaner", "register", "(Ljava/lang/Object;Ljava/lang/Runnable;)Ljava/lang/ref/Cleaner$Cleanable;", w2769, w2769},
  {"java/lang/ref/Cleaner$Cleanable", "clean", "()V", w2770, w2770},
  {"java/lang/ref/PhantomReference", "<init>", "(Ljava/lang/Object;Ljava/lang/ref/ReferenceQueue;)V", w1687, w1687},
  {"java/lang/ref/Reference", "clear", "()V", w1688, w1688},
  {"java/lang/ref/Reference", "enqueue", "()Z", w1689, w1689},
  {"java/lang/ref/Reference", "get", "()Ljava/lang/Object;", w1690, w1690},
  {"java/lang/ref/Reference", "isEnqueued", "()Z", w1691, w1691},
  {"java/lang/ref/ReferenceQueue", "<init>", "()V", w1692, w1692},
  {"java/lang/ref/ReferenceQueue", "peek", "()Ljava/lang/ref/Reference;", w1693, w1693},
  {"java/lang/ref/ReferenceQueue", "poll", "()Ljava/lang/ref/Reference;", w1694, w1694},
  {"java/lang/ref/ReferenceQueue", "remove", "()Ljava/lang/ref/Reference;", w1695, w1695},
  {"java/lang/ref/ReferenceQueue", "remove", "(J)Ljava/lang/ref/Reference;", w1696, w1696},
  {"java/lang/ref/SoftReference", "<init>", "(Ljava/lang/Object;)V", w1697, w1697},
  {"java/lang/ref/SoftReference", "<init>", "(Ljava/lang/Object;Ljava/lang/ref/ReferenceQueue;)V", w1698, w1698},
  {"java/lang/ref/WeakReference", "<init>", "(Ljava/lang/Object;)V", w1699, w1699},
  {"java/lang/ref/WeakReference", "<init>", "(Ljava/lang/Object;Ljava/lang/ref/ReferenceQueue;)V", w1700, w1700},
  {"java/lang/reflect/AccessibleObject", "isAccessible", "()Z", w1701, w1701},
  {"java/lang/reflect/AccessibleObject", "setAccessible", "(Z)V", w1702, w1702},
  {"java/lang/reflect/AccessibleObject", "setAccessible", "([Ljava/lang/reflect/AccessibleObject;Z)V", w1703, w1703},
  {"java/lang/reflect/AccessibleObject", "trySetAccessible", "()Z", w1704, w1704},
  {"java/lang/reflect/AnnotatedArrayType", "getAnnotatedGenericComponentType", "()Ljava/lang/reflect/AnnotatedType;", w1705, w1705},
  {"java/lang/reflect/AnnotatedArrayType", "getAnnotatedOwnerType", "()Ljava/lang/reflect/AnnotatedType;", w1706, w1706},
  {"java/lang/reflect/AnnotatedArrayType", "getAnnotation", "(Ljava/lang/Class;)Ljava/lang/annotation/Annotation;", w1707, w1707},
  {"java/lang/reflect/AnnotatedArrayType", "getAnnotations", "()[Ljava/lang/annotation/Annotation;", w1708, w1708},
  {"java/lang/reflect/AnnotatedArrayType", "getAnnotationsByType", "(Ljava/lang/Class;)[Ljava/lang/annotation/Annotation;", w1709, w1709},
  {"java/lang/reflect/AnnotatedArrayType", "getDeclaredAnnotations", "()[Ljava/lang/annotation/Annotation;", w1710, w1710},
  {"java/lang/reflect/AnnotatedArrayType", "getDeclaredAnnotationsByType", "(Ljava/lang/Class;)[Ljava/lang/annotation/Annotation;", w1711, w1711},
  {"java/lang/reflect/AnnotatedArrayType", "getType", "()Ljava/lang/reflect/Type;", w1712, w1712},
  {"java/lang/reflect/AnnotatedArrayType", "isAnnotationPresent", "(Ljava/lang/Class;)Z", w1713, w1713},
  {"java/lang/reflect/AnnotatedElement", "getAnnotation", "(Ljava/lang/Class;)Ljava/lang/annotation/Annotation;", w1714, w1714},
  {"java/lang/reflect/AnnotatedElement", "getAnnotations", "()[Ljava/lang/annotation/Annotation;", w1715, w1715},
  {"java/lang/reflect/AnnotatedElement", "getAnnotationsByType", "(Ljava/lang/Class;)[Ljava/lang/annotation/Annotation;", w1716, w1716},
  {"java/lang/reflect/AnnotatedElement", "getDeclaredAnnotations", "()[Ljava/lang/annotation/Annotation;", w1717, w1717},
  {"java/lang/reflect/AnnotatedElement", "getDeclaredAnnotationsByType", "(Ljava/lang/Class;)[Ljava/lang/annotation/Annotation;", w1718, w1718},
  {"java/lang/reflect/AnnotatedElement", "isAnnotationPresent", "(Ljava/lang/Class;)Z", w1719, w1719},
  {"java/lang/reflect/AnnotatedParameterizedType", "getAnnotatedActualTypeArguments", "()[Ljava/lang/reflect/AnnotatedType;", w1720, w1720},
  {"java/lang/reflect/AnnotatedParameterizedType", "getAnnotatedOwnerType", "()Ljava/lang/reflect/AnnotatedType;", w1721, w1721},
  {"java/lang/reflect/AnnotatedParameterizedType", "getAnnotation", "(Ljava/lang/Class;)Ljava/lang/annotation/Annotation;", w1722, w1722},
  {"java/lang/reflect/AnnotatedParameterizedType", "getAnnotations", "()[Ljava/lang/annotation/Annotation;", w1723, w1723},
  {"java/lang/reflect/AnnotatedParameterizedType", "getAnnotationsByType", "(Ljava/lang/Class;)[Ljava/lang/annotation/Annotation;", w1724, w1724},
  {"java/lang/reflect/AnnotatedParameterizedType", "getDeclaredAnnotations", "()[Ljava/lang/annotation/Annotation;", w1725, w1725},
  {"java/lang/reflect/AnnotatedParameterizedType", "getDeclaredAnnotationsByType", "(Ljava/lang/Class;)[Ljava/lang/annotation/Annotation;", w1726, w1726},
  {"java/lang/reflect/AnnotatedParameterizedType", "getType", "()Ljava/lang/reflect/Type;", w1727, w1727},
  {"java/lang/reflect/AnnotatedParameterizedType", "isAnnotationPresent", "(Ljava/lang/Class;)Z", w1728, w1728},
  {"java/lang/reflect/AnnotatedType", "getAnnotatedOwnerType", "()Ljava/lang/reflect/AnnotatedType;", w1729, w1729},
  {"java/lang/reflect/AnnotatedType", "getAnnotation", "(Ljava/lang/Class;)Ljava/lang/annotation/Annotation;", w1730, w1730},
  {"java/lang/reflect/AnnotatedType", "getAnnotations", "()[Ljava/lang/annotation/Annotation;", w1731, w1731},
  {"java/lang/reflect/AnnotatedType", "getAnnotationsByType", "(Ljava/lang/Class;)[Ljava/lang/annotation/Annotation;", w1732, w1732},
  {"java/lang/reflect/AnnotatedType", "getDeclaredAnnotations", "()[Ljava/lang/annotation/Annotation;", w1733, w1733},
  {"java/lang/reflect/AnnotatedType", "getDeclaredAnnotationsByType", "(Ljava/lang/Class;)[Ljava/lang/annotation/Annotation;", w1734, w1734},
  {"java/lang/reflect/AnnotatedType", "getType", "()Ljava/lang/reflect/Type;", w1735, w1735},
  {"java/lang/reflect/AnnotatedType", "isAnnotationPresent", "(Ljava/lang/Class;)Z", w1736, w1736},
  {"java/lang/reflect/AnnotatedTypeVariable", "getAnnotatedBounds", "()[Ljava/lang/reflect/AnnotatedType;", w1737, w1737},
  {"java/lang/reflect/AnnotatedTypeVariable", "getAnnotatedOwnerType", "()Ljava/lang/reflect/AnnotatedType;", w1738, w1738},
  {"java/lang/reflect/AnnotatedTypeVariable", "getAnnotation", "(Ljava/lang/Class;)Ljava/lang/annotation/Annotation;", w1739, w1739},
  {"java/lang/reflect/AnnotatedTypeVariable", "getAnnotations", "()[Ljava/lang/annotation/Annotation;", w1740, w1740},
  {"java/lang/reflect/AnnotatedTypeVariable", "getAnnotationsByType", "(Ljava/lang/Class;)[Ljava/lang/annotation/Annotation;", w1741, w1741},
  {"java/lang/reflect/AnnotatedTypeVariable", "getDeclaredAnnotations", "()[Ljava/lang/annotation/Annotation;", w1742, w1742},
  {"java/lang/reflect/AnnotatedTypeVariable", "getDeclaredAnnotationsByType", "(Ljava/lang/Class;)[Ljava/lang/annotation/Annotation;", w1743, w1743},
  {"java/lang/reflect/AnnotatedTypeVariable", "getType", "()Ljava/lang/reflect/Type;", w1744, w1744},
  {"java/lang/reflect/AnnotatedTypeVariable", "isAnnotationPresent", "(Ljava/lang/Class;)Z", w1745, w1745},
  {"java/lang/reflect/AnnotatedWildcardType", "getAnnotatedLowerBounds", "()[Ljava/lang/reflect/AnnotatedType;", w1746, w1746},
  {"java/lang/reflect/AnnotatedWildcardType", "getAnnotatedOwnerType", "()Ljava/lang/reflect/AnnotatedType;", w1747, w1747},
  {"java/lang/reflect/AnnotatedWildcardType", "getAnnotatedUpperBounds", "()[Ljava/lang/reflect/AnnotatedType;", w1748, w1748},
  {"java/lang/reflect/AnnotatedWildcardType", "getAnnotation", "(Ljava/lang/Class;)Ljava/lang/annotation/Annotation;", w1749, w1749},
  {"java/lang/reflect/AnnotatedWildcardType", "getAnnotations", "()[Ljava/lang/annotation/Annotation;", w1750, w1750},
  {"java/lang/reflect/AnnotatedWildcardType", "getAnnotationsByType", "(Ljava/lang/Class;)[Ljava/lang/annotation/Annotation;", w1751, w1751},
  {"java/lang/reflect/AnnotatedWildcardType", "getDeclaredAnnotations", "()[Ljava/lang/annotation/Annotation;", w1752, w1752},
  {"java/lang/reflect/AnnotatedWildcardType", "getDeclaredAnnotationsByType", "(Ljava/lang/Class;)[Ljava/lang/annotation/Annotation;", w1753, w1753},
  {"java/lang/reflect/AnnotatedWildcardType", "getType", "()Ljava/lang/reflect/Type;", w1754, w1754},
  {"java/lang/reflect/AnnotatedWildcardType", "isAnnotationPresent", "(Ljava/lang/Class;)Z", w1755, w1755},
  {"java/lang/reflect/Array", "get", "(Ljava/lang/Object;I)Ljava/lang/Object;", w1756, w1756},
  {"java/lang/reflect/Array", "getLength", "(Ljava/lang/Object;)I", w1757, w1757},
  {"java/lang/reflect/Array", "newInstance", "(Ljava/lang/Class;I)Ljava/lang/Object;", w1758, w1758},
  {"java/lang/reflect/Array", "set", "(Ljava/lang/Object;ILjava/lang/Object;)V", w1759, w1759},
  {"java/lang/reflect/Constructor", "getAnnotatedExceptionTypes", "()[Ljava/lang/reflect/AnnotatedType;", w1760, w1760},
  {"java/lang/reflect/Constructor", "getAnnotatedParameterTypes", "()[Ljava/lang/reflect/AnnotatedType;", w1761, w1761},
  {"java/lang/reflect/Constructor", "getAnnotatedReceiverType", "()Ljava/lang/reflect/AnnotatedType;", w1762, w1762},
  {"java/lang/reflect/Constructor", "getAnnotatedReturnType", "()Ljava/lang/reflect/AnnotatedType;", w1763, w1763},
  {"java/lang/reflect/Constructor", "getAnnotation", "(Ljava/lang/Class;)Ljava/lang/annotation/Annotation;", w1764, w1764},
  {"java/lang/reflect/Constructor", "getAnnotations", "()[Ljava/lang/annotation/Annotation;", w1765, w1765},
  {"java/lang/reflect/Constructor", "getAnnotationsByType", "(Ljava/lang/Class;)[Ljava/lang/annotation/Annotation;", w1766, w1766},
  {"java/lang/reflect/Constructor", "getDeclaredAnnotations", "()[Ljava/lang/annotation/Annotation;", w1767, w1767},
  {"java/lang/reflect/Constructor", "getDeclaredAnnotationsByType", "(Ljava/lang/Class;)[Ljava/lang/annotation/Annotation;", w1768, w1768},
  {"java/lang/reflect/Constructor", "getDeclaringClass", "()Ljava/lang/Class;", w1769, w1769},
  {"java/lang/reflect/Constructor", "getGenericExceptionTypes", "()[Ljava/lang/reflect/Type;", w1770, w1770},
  {"java/lang/reflect/Constructor", "getGenericParameterTypes", "()[Ljava/lang/reflect/Type;", w1771, w1771},
  {"java/lang/reflect/Constructor", "getModifiers", "()I", w1772, w1772},
  {"java/lang/reflect/Constructor", "getName", "()Ljava/lang/String;", w1773, w1773},
  {"java/lang/reflect/Constructor", "getParameterCount", "()I", w1774, w1774},
  {"java/lang/reflect/Constructor", "getParameterTypes", "()[Ljava/lang/Class;", w1775, w1775},
  {"java/lang/reflect/Constructor", "getTypeParameters", "()[Ljava/lang/reflect/TypeVariable;", w1776, w1776},
  {"java/lang/reflect/Constructor", "isAnnotationPresent", "(Ljava/lang/Class;)Z", w1777, w1777},
  {"java/lang/reflect/Constructor", "isSynthetic", "()Z", w1778, w1778},
  {"java/lang/reflect/Constructor", "isVarArgs", "()Z", w1779, w1779},
  {"java/lang/reflect/Constructor", "newInstance", "([Ljava/lang/Object;)Ljava/lang/Object;", w1780, w1780},
  {"java/lang/reflect/Constructor", "setAccessible", "(Z)V", w1781, w1781},
  {"java/lang/reflect/Executable", "getAnnotatedExceptionTypes", "()[Ljava/lang/reflect/AnnotatedType;", w1782, w1782},
  {"java/lang/reflect/Executable", "getAnnotatedParameterTypes", "()[Ljava/lang/reflect/AnnotatedType;", w1783, w1783},
  {"java/lang/reflect/Executable", "getAnnotatedReceiverType", "()Ljava/lang/reflect/AnnotatedType;", w1784, w1784},
  {"java/lang/reflect/Executable", "getAnnotatedReturnType", "()Ljava/lang/reflect/AnnotatedType;", w1785, w1785},
  {"java/lang/reflect/Executable", "getGenericExceptionTypes", "()[Ljava/lang/reflect/Type;", w1786, w1786},
  {"java/lang/reflect/Executable", "getGenericParameterTypes", "()[Ljava/lang/reflect/Type;", w1787, w1787},
  {"java/lang/reflect/Executable", "getModifiers", "()I", w1788, w1788},
  {"java/lang/reflect/Executable", "getName", "()Ljava/lang/String;", w1789, w1789},
  {"java/lang/reflect/Executable", "getParameterAnnotations", "()[[Ljava/lang/annotation/Annotation;", w1790, w1790},
  {"java/lang/reflect/Executable", "getParameterCount", "()I", w1791, w1791},
  {"java/lang/reflect/Executable", "getParameterTypes", "()[Ljava/lang/Class;", w1792, w1792},
  {"java/lang/reflect/Executable", "getParameters", "()[Ljava/lang/reflect/Parameter;", w1793, w1793},
  {"java/lang/reflect/Executable", "getTypeParameters", "()[Ljava/lang/reflect/TypeVariable;", w1794, w1794},
  {"java/lang/reflect/Executable", "isSynthetic", "()Z", w1795, w1795},
  {"java/lang/reflect/Executable", "isVarArgs", "()Z", w1796, w1796},
  {"java/lang/reflect/Field", "get", "(Ljava/lang/Object;)Ljava/lang/Object;", w1797, w1797},
  {"java/lang/reflect/Field", "getAnnotatedType", "()Ljava/lang/reflect/AnnotatedType;", w1798, w1798},
  {"java/lang/reflect/Field", "getAnnotation", "(Ljava/lang/Class;)Ljava/lang/annotation/Annotation;", w1799, w1799},
  {"java/lang/reflect/Field", "getAnnotations", "()[Ljava/lang/annotation/Annotation;", w1800, w1800},
  {"java/lang/reflect/Field", "getAnnotationsByType", "(Ljava/lang/Class;)[Ljava/lang/annotation/Annotation;", w1801, w1801},
  {"java/lang/reflect/Field", "getBoolean", "(Ljava/lang/Object;)Z", w1802, w1802},
  {"java/lang/reflect/Field", "getDeclaredAnnotations", "()[Ljava/lang/annotation/Annotation;", w1803, w1803},
  {"java/lang/reflect/Field", "getDeclaredAnnotationsByType", "(Ljava/lang/Class;)[Ljava/lang/annotation/Annotation;", w1804, w1804},
  {"java/lang/reflect/Field", "getDeclaringClass", "()Ljava/lang/Class;", w1805, w1805},
  {"java/lang/reflect/Field", "getGenericType", "()Ljava/lang/reflect/Type;", w1806, w1806},
  {"java/lang/reflect/Field", "getInt", "(Ljava/lang/Object;)I", w1807, w1807},
  {"java/lang/reflect/Field", "getLong", "(Ljava/lang/Object;)J", w1808, w1808},
  {"java/lang/reflect/Field", "getModifiers", "()I", w1809, w1809},
  {"java/lang/reflect/Field", "getName", "()Ljava/lang/String;", w1810, w1810},
  {"java/lang/reflect/Field", "getType", "()Ljava/lang/Class;", w1811, w1811},
  {"java/lang/reflect/Field", "isAnnotationPresent", "(Ljava/lang/Class;)Z", w1812, w1812},
  {"java/lang/reflect/Field", "isEnumConstant", "()Z", w1813, w1813},
  {"java/lang/reflect/Field", "isSynthetic", "()Z", w1814, w1814},
  {"java/lang/reflect/Field", "set", "(Ljava/lang/Object;Ljava/lang/Object;)V", w1815, w1815},
  {"java/lang/reflect/Field", "setAccessible", "(Z)V", w1816, w1816},
  {"java/lang/reflect/Field", "setBoolean", "(Ljava/lang/Object;Z)V", w1817, w1817},
  {"java/lang/reflect/Field", "setInt", "(Ljava/lang/Object;I)V", w1818, w1818},
  {"java/lang/reflect/Field", "setLong", "(Ljava/lang/Object;J)V", w1819, w1819},
  {"java/lang/reflect/GenericArrayType", "equals", "(Ljava/lang/Object;)Z", w1820, w1820},
  {"java/lang/reflect/GenericArrayType", "getGenericComponentType", "()Ljava/lang/reflect/Type;", w1821, w1821},
  {"java/lang/reflect/GenericArrayType", "getTypeName", "()Ljava/lang/String;", w1822, w1822},
  {"java/lang/reflect/GenericArrayType", "hashCode", "()I", w1823, w1823},
  {"java/lang/reflect/GenericArrayType", "toString", "()Ljava/lang/String;", w1824, w1824},
  {"java/lang/reflect/GenericDeclaration", "getTypeParameters", "()[Ljava/lang/reflect/TypeVariable;", w1825, w1825},
  {"java/lang/reflect/InvocationTargetException", "<init>", "(Ljava/lang/Throwable;)V", w1826, w1826},
  {"java/lang/reflect/InvocationTargetException", "<init>", "(Ljava/lang/Throwable;Ljava/lang/String;)V", w1827, w1827},
  {"java/lang/reflect/InvocationTargetException", "getCause", "()Ljava/lang/Throwable;", w1828, w1828},
  {"java/lang/reflect/InvocationTargetException", "getTarget", "()Ljava/lang/Throwable;", w1829, w1829},
  {"java/lang/reflect/Method", "getAnnotatedExceptionTypes", "()[Ljava/lang/reflect/AnnotatedType;", w1830, w1830},
  {"java/lang/reflect/Method", "getAnnotatedParameterTypes", "()[Ljava/lang/reflect/AnnotatedType;", w1831, w1831},
  {"java/lang/reflect/Method", "getAnnotatedReceiverType", "()Ljava/lang/reflect/AnnotatedType;", w1832, w1832},
  {"java/lang/reflect/Method", "getAnnotatedReturnType", "()Ljava/lang/reflect/AnnotatedType;", w1833, w1833},
  {"java/lang/reflect/Method", "getAnnotation", "(Ljava/lang/Class;)Ljava/lang/annotation/Annotation;", w1834, w1834},
  {"java/lang/reflect/Method", "getAnnotations", "()[Ljava/lang/annotation/Annotation;", w1835, w1835},
  {"java/lang/reflect/Method", "getAnnotationsByType", "(Ljava/lang/Class;)[Ljava/lang/annotation/Annotation;", w1836, w1836},
  {"java/lang/reflect/Method", "getDeclaredAnnotations", "()[Ljava/lang/annotation/Annotation;", w1837, w1837},
  {"java/lang/reflect/Method", "getDeclaredAnnotationsByType", "(Ljava/lang/Class;)[Ljava/lang/annotation/Annotation;", w1838, w1838},
  {"java/lang/reflect/Method", "getDeclaringClass", "()Ljava/lang/Class;", w1839, w1839},
  {"java/lang/reflect/Method", "getGenericExceptionTypes", "()[Ljava/lang/reflect/Type;", w1840, w1840},
  {"java/lang/reflect/Method", "getGenericParameterTypes", "()[Ljava/lang/reflect/Type;", w1841, w1841},
  {"java/lang/reflect/Method", "getGenericReturnType", "()Ljava/lang/reflect/Type;", w1842, w1842},
  {"java/lang/reflect/Method", "getModifiers", "()I", w1843, w1843},
  {"java/lang/reflect/Method", "getName", "()Ljava/lang/String;", w1844, w1844},
  {"java/lang/reflect/Method", "getParameterCount", "()I", w1845, w1845},
  {"java/lang/reflect/Method", "getParameterTypes", "()[Ljava/lang/Class;", w1846, w1846},
  {"java/lang/reflect/Method", "getReturnType", "()Ljava/lang/Class;", w1847, w1847},
  {"java/lang/reflect/Method", "getTypeParameters", "()[Ljava/lang/reflect/TypeVariable;", w1848, w1848},
  {"java/lang/reflect/Method", "invoke", "(Ljava/lang/Object;[Ljava/lang/Object;)Ljava/lang/Object;", w1849, w1849},
  {"java/lang/reflect/Method", "isAnnotationPresent", "(Ljava/lang/Class;)Z", w1850, w1850},
  {"java/lang/reflect/Method", "isBridge", "()Z", w1851, w1851},
  {"java/lang/reflect/Method", "isDefault", "()Z", w1852, w1852},
  {"java/lang/reflect/Method", "isSynthetic", "()Z", w1853, w1853},
  {"java/lang/reflect/Method", "isVarArgs", "()Z", w1854, w1854},
  {"java/lang/reflect/Method", "setAccessible", "(Z)V", w1855, w1855},
  {"java/lang/reflect/Modifier", "isAbstract", "(I)Z", w1856, w1856},
  {"java/lang/reflect/Modifier", "isFinal", "(I)Z", w1857, w1857},
  {"java/lang/reflect/Modifier", "isInterface", "(I)Z", w1858, w1858},
  {"java/lang/reflect/Modifier", "isNative", "(I)Z", w1859, w1859},
  {"java/lang/reflect/Modifier", "isPrivate", "(I)Z", w1860, w1860},
  {"java/lang/reflect/Modifier", "isProtected", "(I)Z", w1861, w1861},
  {"java/lang/reflect/Modifier", "isPublic", "(I)Z", w1862, w1862},
  {"java/lang/reflect/Modifier", "isStatic", "(I)Z", w1863, w1863},
  {"java/lang/reflect/Modifier", "isSynchronized", "(I)Z", w1864, w1864},
  {"java/lang/reflect/Modifier", "isTransient", "(I)Z", w1865, w1865},
  {"java/lang/reflect/Modifier", "isVolatile", "(I)Z", w1866, w1866},
  {"java/lang/reflect/Modifier", "toString", "(I)Ljava/lang/String;", w2800, w2800},
  {"java/lang/reflect/Parameter", "equals", "(Ljava/lang/Object;)Z", w1867, w1867},
  {"java/lang/reflect/Parameter", "getAnnotatedType", "()Ljava/lang/reflect/AnnotatedType;", w1868, w1868},
  {"java/lang/reflect/Parameter", "getAnnotation", "(Ljava/lang/Class;)Ljava/lang/annotation/Annotation;", w1869, w1869},
  {"java/lang/reflect/Parameter", "getAnnotations", "()[Ljava/lang/annotation/Annotation;", w1870, w1870},
  {"java/lang/reflect/Parameter", "getAnnotationsByType", "(Ljava/lang/Class;)[Ljava/lang/annotation/Annotation;", w1871, w1871},
  {"java/lang/reflect/Parameter", "getDeclaredAnnotations", "()[Ljava/lang/annotation/Annotation;", w1872, w1872},
  {"java/lang/reflect/Parameter", "getDeclaredAnnotationsByType", "(Ljava/lang/Class;)[Ljava/lang/annotation/Annotation;", w1873, w1873},
  {"java/lang/reflect/Parameter", "getDeclaringExecutable", "()Ljava/lang/reflect/Executable;", w1874, w1874},
  {"java/lang/reflect/Parameter", "getModifiers", "()I", w1875, w1875},
  {"java/lang/reflect/Parameter", "getName", "()Ljava/lang/String;", w1876, w1876},
  {"java/lang/reflect/Parameter", "getParameterizedType", "()Ljava/lang/reflect/Type;", w1877, w1877},
  {"java/lang/reflect/Parameter", "getType", "()Ljava/lang/Class;", w1878, w1878},
  {"java/lang/reflect/Parameter", "hashCode", "()I", w1879, w1879},
  {"java/lang/reflect/Parameter", "isAnnotationPresent", "(Ljava/lang/Class;)Z", w1880, w1880},
  {"java/lang/reflect/Parameter", "isImplicit", "()Z", w1881, w1881},
  {"java/lang/reflect/Parameter", "isNamePresent", "()Z", w1882, w1882},
  {"java/lang/reflect/Parameter", "isSynthetic", "()Z", w1883, w1883},
  {"java/lang/reflect/Parameter", "isVarArgs", "()Z", w1884, w1884},
  {"java/lang/reflect/Parameter", "toString", "()Ljava/lang/String;", w1885, w1885},
  {"java/lang/reflect/ParameterizedType", "equals", "(Ljava/lang/Object;)Z", w1886, w1886},
  {"java/lang/reflect/ParameterizedType", "getActualTypeArguments", "()[Ljava/lang/reflect/Type;", w1887, w1887},
  {"java/lang/reflect/ParameterizedType", "getOwnerType", "()Ljava/lang/reflect/Type;", w1888, w1888},
  {"java/lang/reflect/ParameterizedType", "getRawType", "()Ljava/lang/reflect/Type;", w1889, w1889},
  {"java/lang/reflect/ParameterizedType", "getTypeName", "()Ljava/lang/String;", w1890, w1890},
  {"java/lang/reflect/ParameterizedType", "hashCode", "()I", w1891, w1891},
  {"java/lang/reflect/ParameterizedType", "toString", "()Ljava/lang/String;", w1892, w1892},
  {"java/lang/reflect/Proxy", "getInvocationHandler", "(Ljava/lang/Object;)Ljava/lang/reflect/InvocationHandler;", w1893, w1893},
  {"java/lang/reflect/Proxy", "isProxyClass", "(Ljava/lang/Class;)Z", w1894, w1894},
  {"java/lang/reflect/Proxy", "newProxyInstance", "(Ljava/lang/ClassLoader;[Ljava/lang/Class;Ljava/lang/reflect/InvocationHandler;)Ljava/lang/Object;", w1895, w1895},
  {"java/lang/reflect/RecordComponent", "getAccessor", "()Ljava/lang/reflect/Method;", w1896, w1896},
  {"java/lang/reflect/RecordComponent", "getAnnotatedType", "()Ljava/lang/reflect/AnnotatedType;", w1897, w1897},
  {"java/lang/reflect/RecordComponent", "getAnnotation", "(Ljava/lang/Class;)Ljava/lang/annotation/Annotation;", w1898, w1898},
  {"java/lang/reflect/RecordComponent", "getAnnotations", "()[Ljava/lang/annotation/Annotation;", w1899, w1899},
  {"java/lang/reflect/RecordComponent", "getAnnotationsByType", "(Ljava/lang/Class;)[Ljava/lang/annotation/Annotation;", w1900, w1900},
  {"java/lang/reflect/RecordComponent", "getDeclaredAnnotations", "()[Ljava/lang/annotation/Annotation;", w1901, w1901},
  {"java/lang/reflect/RecordComponent", "getDeclaredAnnotationsByType", "(Ljava/lang/Class;)[Ljava/lang/annotation/Annotation;", w1902, w1902},
  {"java/lang/reflect/RecordComponent", "getDeclaringRecord", "()Ljava/lang/Class;", w1903, w1903},
  {"java/lang/reflect/RecordComponent", "getGenericSignature", "()Ljava/lang/String;", w1904, w1904},
  {"java/lang/reflect/RecordComponent", "getGenericType", "()Ljava/lang/reflect/Type;", w1905, w1905},
  {"java/lang/reflect/RecordComponent", "getName", "()Ljava/lang/String;", w1906, w1906},
  {"java/lang/reflect/RecordComponent", "getType", "()Ljava/lang/Class;", w1907, w1907},
  {"java/lang/reflect/RecordComponent", "isAnnotationPresent", "(Ljava/lang/Class;)Z", w1908, w1908},
  {"java/lang/reflect/RecordComponent", "toString", "()Ljava/lang/String;", w1909, w1909},
  {"java/lang/reflect/Type", "equals", "(Ljava/lang/Object;)Z", w1910, w1910},
  {"java/lang/reflect/Type", "getTypeName", "()Ljava/lang/String;", w1911, w1911},
  {"java/lang/reflect/Type", "hashCode", "()I", w1912, w1912},
  {"java/lang/reflect/Type", "toString", "()Ljava/lang/String;", w1913, w1913},
  {"java/lang/reflect/TypeVariable", "equals", "(Ljava/lang/Object;)Z", w1914, w1914},
  {"java/lang/reflect/TypeVariable", "getAnnotatedBounds", "()[Ljava/lang/reflect/AnnotatedType;", w1915, w1915},
  {"java/lang/reflect/TypeVariable", "getBounds", "()[Ljava/lang/reflect/Type;", w1916, w1916},
  {"java/lang/reflect/TypeVariable", "getGenericDeclaration", "()Ljava/lang/reflect/GenericDeclaration;", w1917, w1917},
  {"java/lang/reflect/TypeVariable", "getName", "()Ljava/lang/String;", w1918, w1918},
  {"java/lang/reflect/TypeVariable", "getTypeName", "()Ljava/lang/String;", w1919, w1919},
  {"java/lang/reflect/TypeVariable", "hashCode", "()I", w1920, w1920},
  {"java/lang/reflect/TypeVariable", "toString", "()Ljava/lang/String;", w1921, w1921},
  {"java/lang/reflect/WildcardType", "equals", "(Ljava/lang/Object;)Z", w1922, w1922},
  {"java/lang/reflect/WildcardType", "getLowerBounds", "()[Ljava/lang/reflect/Type;", w1923, w1923},
  {"java/lang/reflect/WildcardType", "getTypeName", "()Ljava/lang/String;", w1924, w1924},
  {"java/lang/reflect/WildcardType", "getUpperBounds", "()[Ljava/lang/reflect/Type;", w1925, w1925},
  {"java/lang/reflect/WildcardType", "hashCode", "()I", w1926, w1926},
  {"java/lang/reflect/WildcardType", "toString", "()Ljava/lang/String;", w1927, w1927},
  {"java/math/BigDecimal", "<init>", "(D)V", w1928, w1928},
  {"java/math/BigDecimal", "<init>", "(I)V", w1929, w1929},
  {"java/math/BigDecimal", "<init>", "(J)V", w1930, w1930},
  {"java/math/BigDecimal", "<init>", "(Ljava/lang/String;)V", w1931, w1931},
  {"java/math/BigDecimal", "<init>", "(Ljava/lang/String;Ljava/math/MathContext;)V", w1932, w1932},
  {"java/math/BigDecimal", "<init>", "(Ljava/math/BigInteger;)V", w1933, w1933},
  {"java/math/BigDecimal", "<init>", "(Ljava/math/BigInteger;I)V", w1934, w1934},
  {"java/math/BigDecimal", "<init>", "(Ljava/math/BigInteger;ILjava/math/MathContext;)V", w1935, w1935},
  {"java/math/BigDecimal", "abs", "()Ljava/math/BigDecimal;", w1936, w1936},
  {"java/math/BigDecimal", "abs", "(Ljava/math/MathContext;)Ljava/math/BigDecimal;", w1937, w1937},
  {"java/math/BigDecimal", "add", "(Ljava/math/BigDecimal;)Ljava/math/BigDecimal;", w1938, w1938},
  {"java/math/BigDecimal", "add", "(Ljava/math/BigDecimal;Ljava/math/MathContext;)Ljava/math/BigDecimal;", w1939, w1939},
  {"java/math/BigDecimal", "byteValue", "()B", w1940, w1940},
  {"java/math/BigDecimal", "byteValueExact", "()B", w1941, w1941},
  {"java/math/BigDecimal", "compareTo", "(Ljava/math/BigDecimal;)I", w1942, w1942},
  {"java/math/BigDecimal", "divide", "(Ljava/math/BigDecimal;)Ljava/math/BigDecimal;", w1943, w1943},
  {"java/math/BigDecimal", "divide", "(Ljava/math/BigDecimal;II)Ljava/math/BigDecimal;", w1944, w1944},
  {"java/math/BigDecimal", "divide", "(Ljava/math/BigDecimal;ILjava/math/RoundingMode;)Ljava/math/BigDecimal;", w1945, w1945},
  {"java/math/BigDecimal", "divide", "(Ljava/math/BigDecimal;Ljava/math/MathContext;)Ljava/math/BigDecimal;", w1946, w1946},
  {"java/math/BigDecimal", "divide", "(Ljava/math/BigDecimal;Ljava/math/RoundingMode;)Ljava/math/BigDecimal;", w1947, w1947},
  {"java/math/BigDecimal", "divideAndRemainder", "(Ljava/math/BigDecimal;)[Ljava/math/BigDecimal;", w1948, w1948},
  {"java/math/BigDecimal", "divideAndRemainder", "(Ljava/math/BigDecimal;Ljava/math/MathContext;)[Ljava/math/BigDecimal;", w1949, w1949},
  {"java/math/BigDecimal", "divideToIntegralValue", "(Ljava/math/BigDecimal;)Ljava/math/BigDecimal;", w1950, w1950},
  {"java/math/BigDecimal", "divideToIntegralValue", "(Ljava/math/BigDecimal;Ljava/math/MathContext;)Ljava/math/BigDecimal;", w1951, w1951},
  {"java/math/BigDecimal", "doubleValue", "()D", w1952, w1952},
  {"java/math/BigDecimal", "equals", "(Ljava/lang/Object;)Z", w1953, w1953},
  {"java/math/BigDecimal", "floatValue", "()F", w1954, w1954},
  {"java/math/BigDecimal", "hashCode", "()I", w1955, w1955},
  {"java/math/BigDecimal", "intValue", "()I", w1956, w1956},
  {"java/math/BigDecimal", "intValueExact", "()I", w1957, w1957},
  {"java/math/BigDecimal", "longValue", "()J", w1958, w1958},
  {"java/math/BigDecimal", "longValueExact", "()J", w1959, w1959},
  {"java/math/BigDecimal", "max", "(Ljava/math/BigDecimal;Ljava/math/BigDecimal;)Ljava/math/BigDecimal;", w1960, w1960},
  {"java/math/BigDecimal", "min", "(Ljava/math/BigDecimal;Ljava/math/BigDecimal;)Ljava/math/BigDecimal;", w1961, w1961},
  {"java/math/BigDecimal", "movePointLeft", "(I)Ljava/math/BigDecimal;", w1962, w1962},
  {"java/math/BigDecimal", "movePointRight", "(I)Ljava/math/BigDecimal;", w1963, w1963},
  {"java/math/BigDecimal", "multiply", "(Ljava/math/BigDecimal;)Ljava/math/BigDecimal;", w1964, w1964},
  {"java/math/BigDecimal", "multiply", "(Ljava/math/BigDecimal;Ljava/math/MathContext;)Ljava/math/BigDecimal;", w1965, w1965},
  {"java/math/BigDecimal", "negate", "()Ljava/math/BigDecimal;", w1966, w1966},
  {"java/math/BigDecimal", "negate", "(Ljava/math/MathContext;)Ljava/math/BigDecimal;", w1967, w1967},
  {"java/math/BigDecimal", "plus", "()Ljava/math/BigDecimal;", w1968, w1968},
  {"java/math/BigDecimal", "plus", "(Ljava/math/MathContext;)Ljava/math/BigDecimal;", w1969, w1969},
  {"java/math/BigDecimal", "pow", "(I)Ljava/math/BigDecimal;", w1970, w1970},
  {"java/math/BigDecimal", "pow", "(ILjava/math/MathContext;)Ljava/math/BigDecimal;", w1971, w1971},
  {"java/math/BigDecimal", "precision", "()I", w1972, w1972},
  {"java/math/BigDecimal", "remainder", "(Ljava/math/BigDecimal;)Ljava/math/BigDecimal;", w1973, w1973},
  {"java/math/BigDecimal", "remainder", "(Ljava/math/BigDecimal;Ljava/math/MathContext;)Ljava/math/BigDecimal;", w1974, w1974},
  {"java/math/BigDecimal", "round", "(Ljava/math/MathContext;)Ljava/math/BigDecimal;", w1975, w1975},
  {"java/math/BigDecimal", "scale", "()I", w1976, w1976},
  {"java/math/BigDecimal", "scaleByPowerOfTen", "(I)Ljava/math/BigDecimal;", w1977, w1977},
  {"java/math/BigDecimal", "setScale", "(I)Ljava/math/BigDecimal;", w1978, w1978},
  {"java/math/BigDecimal", "setScale", "(II)Ljava/math/BigDecimal;", w1979, w1979},
  {"java/math/BigDecimal", "setScale", "(ILjava/math/RoundingMode;)Ljava/math/BigDecimal;", w1980, w1980},
  {"java/math/BigDecimal", "shortValue", "()S", w1981, w1981},
  {"java/math/BigDecimal", "shortValueExact", "()S", w1982, w1982},
  {"java/math/BigDecimal", "signum", "()I", w1983, w1983},
  {"java/math/BigDecimal", "sqrt", "(Ljava/math/MathContext;)Ljava/math/BigDecimal;", w1984, w1984},
  {"java/math/BigDecimal", "stripTrailingZeros", "()Ljava/math/BigDecimal;", w1985, w1985},
  {"java/math/BigDecimal", "subtract", "(Ljava/math/BigDecimal;)Ljava/math/BigDecimal;", w1986, w1986},
  {"java/math/BigDecimal", "subtract", "(Ljava/math/BigDecimal;Ljava/math/MathContext;)Ljava/math/BigDecimal;", w1987, w1987},
  {"java/math/BigDecimal", "toBigInteger", "()Ljava/math/BigInteger;", w1988, w1988},
  {"java/math/BigDecimal", "toBigIntegerExact", "()Ljava/math/BigInteger;", w1989, w1989},
  {"java/math/BigDecimal", "toEngineeringString", "()Ljava/lang/String;", w1990, w1990},
  {"java/math/BigDecimal", "toPlainString", "()Ljava/lang/String;", w1991, w1991},
  {"java/math/BigDecimal", "toString", "()Ljava/lang/String;", w1992, w1992},
  {"java/math/BigDecimal", "ulp", "()Ljava/math/BigDecimal;", w1993, w1993},
  {"java/math/BigDecimal", "unscaledValue", "()Ljava/math/BigInteger;", w1994, w1994},
  {"java/math/BigDecimal", "valueOf", "(D)Ljava/math/BigDecimal;", w1995, w1995},
  {"java/math/BigDecimal", "valueOf", "(J)Ljava/math/BigDecimal;", w1996, w1996},
  {"java/math/BigDecimal", "valueOf", "(JI)Ljava/math/BigDecimal;", w1997, w1997},
  {"java/math/BigInteger", "<init>", "(I[B)V", w1998, w1998},
  {"java/math/BigInteger", "<init>", "(Ljava/lang/String;)V", w1999, w1999},
  {"java/math/BigInteger", "<init>", "(Ljava/lang/String;I)V", w2000, w2000},
  {"java/math/BigInteger", "<init>", "([B)V", w2001, w2001},
  {"java/math/BigInteger", "abs", "()Ljava/math/BigInteger;", w2002, w2002},
  {"java/math/BigInteger", "add", "(Ljava/math/BigInteger;)Ljava/math/BigInteger;", w2003, w2003},
  {"java/math/BigInteger", "and", "(Ljava/math/BigInteger;)Ljava/math/BigInteger;", w2004, w2004},
  {"java/math/BigInteger", "andNot", "(Ljava/math/BigInteger;)Ljava/math/BigInteger;", w2005, w2005},
  {"java/math/BigInteger", "bitCount", "()I", w2006, w2006},
  {"java/math/BigInteger", "bitLength", "()I", w2007, w2007},
  {"java/math/BigInteger", "byteValue", "()B", w2008, w2008},
  {"java/math/BigInteger", "byteValueExact", "()B", w2009, w2009},
  {"java/math/BigInteger", "clearBit", "(I)Ljava/math/BigInteger;", w2010, w2010},
  {"java/math/BigInteger", "compareTo", "(Ljava/math/BigInteger;)I", w2011, w2011},
  {"java/math/BigInteger", "divide", "(Ljava/math/BigInteger;)Ljava/math/BigInteger;", w2012, w2012},
  {"java/math/BigInteger", "divideAndRemainder", "(Ljava/math/BigInteger;)[Ljava/math/BigInteger;", w2013, w2013},
  {"java/math/BigInteger", "doubleValue", "()D", w2014, w2014},
  {"java/math/BigInteger", "equals", "(Ljava/lang/Object;)Z", w2015, w2015},
  {"java/math/BigInteger", "flipBit", "(I)Ljava/math/BigInteger;", w2016, w2016},
  {"java/math/BigInteger", "floatValue", "()F", w2017, w2017},
  {"java/math/BigInteger", "gcd", "(Ljava/math/BigInteger;)Ljava/math/BigInteger;", w2018, w2018},
  {"java/math/BigInteger", "getLowestSetBit", "()I", w2019, w2019},
  {"java/math/BigInteger", "hashCode", "()I", w2020, w2020},
  {"java/math/BigInteger", "intValue", "()I", w2021, w2021},
  {"java/math/BigInteger", "intValueExact", "()I", w2022, w2022},
  {"java/math/BigInteger", "longValue", "()J", w2023, w2023},
  {"java/math/BigInteger", "longValueExact", "()J", w2024, w2024},
  {"java/math/BigInteger", "max", "(Ljava/math/BigInteger;Ljava/math/BigInteger;)Ljava/math/BigInteger;", w2025, w2025},
  {"java/math/BigInteger", "min", "(Ljava/math/BigInteger;Ljava/math/BigInteger;)Ljava/math/BigInteger;", w2026, w2026},
  {"java/math/BigInteger", "mod", "(Ljava/math/BigInteger;)Ljava/math/BigInteger;", w2027, w2027},
  {"java/math/BigInteger", "modInverse", "(Ljava/math/BigInteger;)Ljava/math/BigInteger;", w2028, w2028},
  {"java/math/BigInteger", "modPow", "(Ljava/math/BigInteger;Ljava/math/BigInteger;)Ljava/math/BigInteger;", w2029, w2029},
  {"java/math/BigInteger", "multiply", "(Ljava/math/BigInteger;)Ljava/math/BigInteger;", w2030, w2030},
  {"java/math/BigInteger", "negate", "()Ljava/math/BigInteger;", w2031, w2031},
  {"java/math/BigInteger", "not", "()Ljava/math/BigInteger;", w2032, w2032},
  {"java/math/BigInteger", "or", "(Ljava/math/BigInteger;)Ljava/math/BigInteger;", w2033, w2033},
  {"java/math/BigInteger", "pow", "(I)Ljava/math/BigInteger;", w2034, w2034},
  {"java/math/BigInteger", "remainder", "(Ljava/math/BigInteger;)Ljava/math/BigInteger;", w2035, w2035},
  {"java/math/BigInteger", "setBit", "(I)Ljava/math/BigInteger;", w2036, w2036},
  {"java/math/BigInteger", "shiftLeft", "(I)Ljava/math/BigInteger;", w2037, w2037},
  {"java/math/BigInteger", "shiftRight", "(I)Ljava/math/BigInteger;", w2038, w2038},
  {"java/math/BigInteger", "shortValue", "()S", w2039, w2039},
  {"java/math/BigInteger", "shortValueExact", "()S", w2040, w2040},
  {"java/math/BigInteger", "signum", "()I", w2041, w2041},
  {"java/math/BigInteger", "subtract", "(Ljava/math/BigInteger;)Ljava/math/BigInteger;", w2042, w2042},
  {"java/math/BigInteger", "testBit", "(I)Z", w2043, w2043},
  {"java/math/BigInteger", "toByteArray", "()[B", w2044, w2044},
  {"java/math/BigInteger", "toString", "()Ljava/lang/String;", w2045, w2045},
  {"java/math/BigInteger", "toString", "(I)Ljava/lang/String;", w2046, w2046},
  {"java/math/BigInteger", "valueOf", "(J)Ljava/math/BigInteger;", w2047, w2047},
  {"java/math/BigInteger", "xor", "(Ljava/math/BigInteger;)Ljava/math/BigInteger;", w2048, w2048},
  {"java/math/MathContext", "<init>", "(I)V", w2049, w2049},
  {"java/math/MathContext", "<init>", "(ILjava/math/RoundingMode;)V", w2050, w2050},
  {"java/math/MathContext", "<init>", "(Ljava/lang/String;)V", w2051, w2051},
  {"java/math/MathContext", "equals", "(Ljava/lang/Object;)Z", w2052, w2052},
  {"java/math/MathContext", "getPrecision", "()I", w2053, w2053},
  {"java/math/MathContext", "getRoundingMode", "()Ljava/math/RoundingMode;", w2054, w2054},
  {"java/math/MathContext", "hashCode", "()I", w2055, w2055},
  {"java/math/MathContext", "toString", "()Ljava/lang/String;", w2056, w2056},
  {"java/math/RoundingMode", "name", "()Ljava/lang/String;", w2057, w2057},
  {"java/math/RoundingMode", "ordinal", "()I", w2058, w2058},
  {"java/math/RoundingMode", "toString", "()Ljava/lang/String;", w2059, w2059},
  {"java/math/RoundingMode", "valueOf", "(Ljava/lang/String;)Ljava/math/RoundingMode;", w2060, w2060},
  {"java/math/RoundingMode", "values", "()[Ljava/math/RoundingMode;", w2061, w2061},
  {"java/util/ArrayList", "<init>", "()V", w2062, w2062},
  {"java/util/ArrayList", "<init>", "(I)V", w2063, w2063},
  {"java/util/ArrayList", "<init>", "(Ljava/util/Collection;)V", w2064, w2064},
  {"java/util/ArrayList", "add", "(ILjava/lang/Object;)V", w2065, w2065},
  {"java/util/ArrayList", "add", "(Ljava/lang/Object;)Z", w2066, w2066},
  {"java/util/ArrayList", "addAll", "(Ljava/util/Collection;)Z", w2067, w2067},
  {"java/util/ArrayList", "clear", "()V", w2068, w2068},
  {"java/util/ArrayList", "contains", "(Ljava/lang/Object;)Z", w2069, w2069},
  {"java/util/ArrayList", "containsAll", "(Ljava/util/Collection;)Z", w2070, w2070},
  {"java/util/ArrayList", "ensureCapacity", "(I)V", w2071, w2071},
  {"java/util/ArrayList", "equals", "(Ljava/lang/Object;)Z", w2072, w2072},
  {"java/util/ArrayList", "get", "(I)Ljava/lang/Object;", w2073, w2073},
  {"java/util/ArrayList", "hashCode", "()I", w2074, w2074},
  {"java/util/ArrayList", "indexOf", "(Ljava/lang/Object;)I", w2075, w2075},
  {"java/util/ArrayList", "isEmpty", "()Z", w2076, w2076},
  {"java/util/ArrayList", "iterator", "()Ljava/util/Iterator;", w2077, w2077},
  {"java/util/ArrayList", "lastIndexOf", "(Ljava/lang/Object;)I", w2078, w2078},
  {"java/util/ArrayList", "parallelStream", "()Ljava/util/stream/Stream;", w2079, w2079},
  {"java/util/ArrayList", "remove", "(I)Ljava/lang/Object;", w2080, w2080},
  {"java/util/ArrayList", "remove", "(Ljava/lang/Object;)Z", w2081, w2081},
  {"java/util/ArrayList", "removeAll", "(Ljava/util/Collection;)Z", w2082, w2082},
  {"java/util/ArrayList", "retainAll", "(Ljava/util/Collection;)Z", w2083, w2083},
  {"java/util/ArrayList", "set", "(ILjava/lang/Object;)Ljava/lang/Object;", w2084, w2084},
  {"java/util/ArrayList", "size", "()I", w2085, w2085},
  {"java/util/ArrayList", "stream", "()Ljava/util/stream/Stream;", w2086, w2086},
  {"java/util/ArrayList", "toArray", "()[Ljava/lang/Object;", w2087, w2087},
  {"java/util/ArrayList", "toArray", "([Ljava/lang/Object;)[Ljava/lang/Object;", w2088, w2088},
  {"java/util/ArrayList", "toString", "()Ljava/lang/String;", w2089, w2089},
  {"java/util/Arrays", "asList", "([Ljava/lang/Object;)Ljava/util/List;", w2090, w2090},
  {"java/util/Arrays", "binarySearch", "([BB)I", w2091, w2091},
  {"java/util/Arrays", "binarySearch", "([BIIB)I", w2092, w2092},
  {"java/util/Arrays", "binarySearch", "([CC)I", w2093, w2093},
  {"java/util/Arrays", "binarySearch", "([CIIC)I", w2094, w2094},
  {"java/util/Arrays", "binarySearch", "([DD)I", w2095, w2095},
  {"java/util/Arrays", "binarySearch", "([DIID)I", w2096, w2096},
  {"java/util/Arrays", "binarySearch", "([FF)I", w2097, w2097},
  {"java/util/Arrays", "binarySearch", "([FIIF)I", w2098, w2098},
  {"java/util/Arrays", "binarySearch", "([II)I", w2099, w2099},
  {"java/util/Arrays", "binarySearch", "([IIII)I", w2100, w2100},
  {"java/util/Arrays", "binarySearch", "([JIIJ)I", w2101, w2101},
  {"java/util/Arrays", "binarySearch", "([JJ)I", w2102, w2102},
  {"java/util/Arrays", "binarySearch", "([Ljava/lang/Object;IILjava/lang/Object;)I", w2103, w2103},
  {"java/util/Arrays", "binarySearch", "([Ljava/lang/Object;IILjava/lang/Object;Ljava/util/Comparator;)I", w2104, w2104},
  {"java/util/Arrays", "binarySearch", "([Ljava/lang/Object;Ljava/lang/Object;)I", w2105, w2105},
  {"java/util/Arrays", "binarySearch", "([Ljava/lang/Object;Ljava/lang/Object;Ljava/util/Comparator;)I", w2106, w2106},
  {"java/util/Arrays", "binarySearch", "([SIIS)I", w2107, w2107},
  {"java/util/Arrays", "binarySearch", "([SS)I", w2108, w2108},
  {"java/util/Arrays", "copyOf", "([BI)[B", w2109, w2109},
  {"java/util/Arrays", "copyOf", "([CI)[C", w2110, w2110},
  {"java/util/Arrays", "copyOf", "([DI)[D", w2111, w2111},
  {"java/util/Arrays", "copyOf", "([FI)[F", w2112, w2112},
  {"java/util/Arrays", "copyOf", "([II)[I", w2113, w2113},
  {"java/util/Arrays", "copyOf", "([JI)[J", w2114, w2114},
  {"java/util/Arrays", "copyOf", "([Ljava/lang/Object;I)[Ljava/lang/Object;", w2115, w2115},
  {"java/util/Arrays", "copyOf", "([SI)[S", w2116, w2116},
  {"java/util/Arrays", "copyOf", "([ZI)[Z", w2117, w2117},
  {"java/util/Arrays", "copyOfRange", "([BII)[B", w2118, w2118},
  {"java/util/Arrays", "copyOfRange", "([CII)[C", w2119, w2119},
  {"java/util/Arrays", "copyOfRange", "([DII)[D", w2120, w2120},
  {"java/util/Arrays", "copyOfRange", "([FII)[F", w2121, w2121},
  {"java/util/Arrays", "copyOfRange", "([III)[I", w2122, w2122},
  {"java/util/Arrays", "copyOfRange", "([JII)[J", w2123, w2123},
  {"java/util/Arrays", "copyOfRange", "([Ljava/lang/Object;II)[Ljava/lang/Object;", w2124, w2124},
  {"java/util/Arrays", "copyOfRange", "([SII)[S", w2125, w2125},
  {"java/util/Arrays", "copyOfRange", "([ZII)[Z", w2126, w2126},
  {"java/util/Arrays", "deepEquals", "([Ljava/lang/Object;[Ljava/lang/Object;)Z", w2127, w2127},
  {"java/util/Arrays", "deepToString", "([Ljava/lang/Object;)Ljava/lang/String;", w2128, w2128},
  {"java/util/Arrays", "equals", "([B[B)Z", w2129, w2129},
  {"java/util/Arrays", "equals", "([C[C)Z", w2130, w2130},
  {"java/util/Arrays", "equals", "([D[D)Z", w2131, w2131},
  {"java/util/Arrays", "equals", "([F[F)Z", w2132, w2132},
  {"java/util/Arrays", "equals", "([I[I)Z", w2133, w2133},
  {"java/util/Arrays", "equals", "([J[J)Z", w2134, w2134},
  {"java/util/Arrays", "equals", "([Ljava/lang/Object;[Ljava/lang/Object;)Z", w2135, w2135},
  {"java/util/Arrays", "equals", "([S[S)Z", w2136, w2136},
  {"java/util/Arrays", "equals", "([Z[Z)Z", w2137, w2137},
  {"java/util/Arrays", "fill", "([BB)V", w2138, w2138},
  {"java/util/Arrays", "fill", "([BIIB)V", w2139, w2139},
  {"java/util/Arrays", "fill", "([CC)V", w2140, w2140},
  {"java/util/Arrays", "fill", "([CIIC)V", w2141, w2141},
  {"java/util/Arrays", "fill", "([DD)V", w2142, w2142},
  {"java/util/Arrays", "fill", "([DIID)V", w2143, w2143},
  {"java/util/Arrays", "fill", "([FF)V", w2144, w2144},
  {"java/util/Arrays", "fill", "([FIIF)V", w2145, w2145},
  {"java/util/Arrays", "fill", "([II)V", w2146, w2146},
  {"java/util/Arrays", "fill", "([IIII)V", w2147, w2147},
  {"java/util/Arrays", "fill", "([JIIJ)V", w2148, w2148},
  {"java/util/Arrays", "fill", "([JJ)V", w2149, w2149},
  {"java/util/Arrays", "fill", "([Ljava/lang/Object;IILjava/lang/Object;)V", w2150, w2150},
  {"java/util/Arrays", "fill", "([Ljava/lang/Object;Ljava/lang/Object;)V", w2151, w2151},
  {"java/util/Arrays", "fill", "([SIIS)V", w2152, w2152},
  {"java/util/Arrays", "fill", "([SS)V", w2153, w2153},
  {"java/util/Arrays", "fill", "([ZIIZ)V", w2154, w2154},
  {"java/util/Arrays", "fill", "([ZZ)V", w2155, w2155},
  {"java/util/Arrays", "hashCode", "([B)I", w2156, w2156},
  {"java/util/Arrays", "hashCode", "([C)I", w2157, w2157},
  {"java/util/Arrays", "hashCode", "([D)I", w2158, w2158},
  {"java/util/Arrays", "hashCode", "([F)I", w2159, w2159},
  {"java/util/Arrays", "hashCode", "([I)I", w2160, w2160},
  {"java/util/Arrays", "hashCode", "([J)I", w2161, w2161},
  {"java/util/Arrays", "hashCode", "([Ljava/lang/Object;)I", w2162, w2162},
  {"java/util/Arrays", "hashCode", "([S)I", w2163, w2163},
  {"java/util/Arrays", "hashCode", "([Z)I", w2164, w2164},
  {"java/util/Arrays", "sort", "([B)V", w2165, w2165},
  {"java/util/Arrays", "sort", "([BII)V", w2166, w2166},
  {"java/util/Arrays", "sort", "([C)V", w2167, w2167},
  {"java/util/Arrays", "sort", "([CII)V", w2168, w2168},
  {"java/util/Arrays", "sort", "([D)V", w2169, w2169},
  {"java/util/Arrays", "sort", "([DII)V", w2170, w2170},
  {"java/util/Arrays", "sort", "([F)V", w2171, w2171},
  {"java/util/Arrays", "sort", "([FII)V", w2172, w2172},
  {"java/util/Arrays", "sort", "([I)V", w2173, w2173},
  {"java/util/Arrays", "sort", "([III)V", w2174, w2174},
  {"java/util/Arrays", "sort", "([J)V", w2175, w2175},
  {"java/util/Arrays", "sort", "([JII)V", w2176, w2176},
  {"java/util/Arrays", "sort", "([Ljava/lang/Object;)V", w2177, w2177},
  {"java/util/Arrays", "sort", "([Ljava/lang/Object;II)V", w2178, w2178},
  {"java/util/Arrays", "sort", "([Ljava/lang/Object;IILjava/util/Comparator;)V", w2179, w2179},
  {"java/util/Arrays", "sort", "([Ljava/lang/Object;Ljava/util/Comparator;)V", w2180, w2180},
  {"java/util/Arrays", "sort", "([S)V", w2181, w2181},
  {"java/util/Arrays", "sort", "([SII)V", w2182, w2182},
  {"java/util/Arrays", "stream", "([I)Ljava/util/stream/IntStream;", w2183, w2183},
  {"java/util/Arrays", "stream", "([Ljava/lang/Object;)Ljava/util/stream/Stream;", w2184, w2184},
  {"java/util/Arrays", "toString", "([B)Ljava/lang/String;", w2185, w2185},
  {"java/util/Arrays", "toString", "([C)Ljava/lang/String;", w2186, w2186},
  {"java/util/Arrays", "toString", "([D)Ljava/lang/String;", w2187, w2187},
  {"java/util/Arrays", "toString", "([F)Ljava/lang/String;", w2188, w2188},
  {"java/util/Arrays", "toString", "([I)Ljava/lang/String;", w2189, w2189},
  {"java/util/Arrays", "toString", "([J)Ljava/lang/String;", w2190, w2190},
  {"java/util/Arrays", "toString", "([Ljava/lang/Object;)Ljava/lang/String;", w2191, w2191},
  {"java/util/Arrays", "toString", "([S)Ljava/lang/String;", w2192, w2192},
  {"java/util/Arrays", "toString", "([Z)Ljava/lang/String;", w2193, w2193},
  {"java/util/Base64", "getDecoder", "()Ljava/util/Base64$Decoder;", w2194, w2194},
  {"java/util/Base64", "getEncoder", "()Ljava/util/Base64$Encoder;", w2195, w2195},
  {"java/util/Base64", "getUrlDecoder", "()Ljava/util/Base64$Decoder;", w2196, w2196},
  {"java/util/Base64", "getUrlEncoder", "()Ljava/util/Base64$Encoder;", w2197, w2197},
  {"java/util/Collection", "add", "(Ljava/lang/Object;)Z", w2198, w2198},
  {"java/util/Collection", "addAll", "(Ljava/util/Collection;)Z", w2199, w2199},
  {"java/util/Collection", "clear", "()V", w2200, w2200},
  {"java/util/Collection", "contains", "(Ljava/lang/Object;)Z", w2201, w2201},
  {"java/util/Collection", "containsAll", "(Ljava/util/Collection;)Z", w2202, w2202},
  {"java/util/Collection", "equals", "(Ljava/lang/Object;)Z", w2203, w2203},
  {"java/util/Collection", "hashCode", "()I", w2204, w2204},
  {"java/util/Collection", "isEmpty", "()Z", w2205, w2205},
  {"java/util/Collection", "iterator", "()Ljava/util/Iterator;", w2206, w2206},
  {"java/util/Collection", "offer", "(Ljava/lang/Object;)Z", w2207, w2207},
  {"java/util/Collection", "parallelStream", "()Ljava/util/stream/Stream;", w2208, w2208},
  {"java/util/Collection", "remove", "(Ljava/lang/Object;)Z", w2209, w2209},
  {"java/util/Collection", "removeAll", "(Ljava/util/Collection;)Z", w2210, w2210},
  {"java/util/Collection", "retainAll", "(Ljava/util/Collection;)Z", w2211, w2211},
  {"java/util/Collection", "size", "()I", w2212, w2212},
  {"java/util/Collection", "stream", "()Ljava/util/stream/Stream;", w2213, w2213},
  {"java/util/Collection", "toArray", "()[Ljava/lang/Object;", w2214, w2214},
  {"java/util/Collection", "toArray", "([Ljava/lang/Object;)[Ljava/lang/Object;", w2215, w2215},
  {"java/util/Collection", "toString", "()Ljava/lang/String;", w2216, w2216},
  {"java/util/Collections", "addAll", "(Ljava/util/Collection;[Ljava/lang/Object;)Z", w2217, w2217},
  {"java/util/Collections", "copy", "(Ljava/util/List;Ljava/util/List;)V", w2218, w2218},
  {"java/util/Collections", "emptyIterator", "()Ljava/util/Iterator;", w2219, w2219},
  {"java/util/Collections", "emptyList", "()Ljava/util/List;", w2220, w2220},
  {"java/util/Collections", "emptyMap", "()Ljava/util/Map;", w2221, w2221},
  {"java/util/Collections", "emptySet", "()Ljava/util/Set;", w2222, w2222},
  {"java/util/Collections", "enumeration", "(Ljava/util/Collection;)Ljava/util/Enumeration;", w2779, w2779},
  {"java/util/Collections", "fill", "(Ljava/util/List;Ljava/lang/Object;)V", w2223, w2223},
  {"java/util/Collections", "frequency", "(Ljava/util/Collection;Ljava/lang/Object;)I", w2224, w2224},
  {"java/util/Collections", "list", "(Ljava/util/Enumeration;)Ljava/util/ArrayList;", w2225, w2225},
  {"java/util/Collections", "max", "(Ljava/util/Collection;)Ljava/lang/Object;", w2226, w2226},
  {"java/util/Collections", "max", "(Ljava/util/Collection;Ljava/util/Comparator;)Ljava/lang/Object;", w2227, w2227},
  {"java/util/Collections", "min", "(Ljava/util/Collection;)Ljava/lang/Object;", w2228, w2228},
  {"java/util/Collections", "min", "(Ljava/util/Collection;Ljava/util/Comparator;)Ljava/lang/Object;", w2229, w2229},
  {"java/util/Collections", "nCopies", "(ILjava/lang/Object;)Ljava/util/List;", w2230, w2230},
  {"java/util/Collections", "newSetFromMap", "(Ljava/util/Map;)Ljava/util/Set;", w2231, w2231},
  {"java/util/Collections", "reverse", "(Ljava/util/List;)V", w2232, w2232},
  {"java/util/Collections", "reverseOrder", "()Ljava/util/Comparator;", w2261, w2261},
  {"java/util/Collections", "reverseOrder", "(Ljava/util/Comparator;)Ljava/util/Comparator;", w2783, w2783},
  {"java/util/Collections", "singleton", "(Ljava/lang/Object;)Ljava/util/Set;", w2233, w2233},
  {"java/util/Collections", "singletonList", "(Ljava/lang/Object;)Ljava/util/List;", w2234, w2234},
  {"java/util/Collections", "singletonMap", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/util/Map;", w2235, w2235},
  {"java/util/Collections", "sort", "(Ljava/util/List;)V", w2236, w2236},
  {"java/util/Collections", "sort", "(Ljava/util/List;Ljava/util/Comparator;)V", w2237, w2237},
  {"java/util/Collections", "swap", "(Ljava/util/List;II)V", w2238, w2238},
  {"java/util/Collections", "synchronizedCollection", "(Ljava/util/Collection;)Ljava/util/Collection;", w2239, w2239},
  {"java/util/Collections", "synchronizedList", "(Ljava/util/List;)Ljava/util/List;", w2240, w2240},
  {"java/util/Collections", "synchronizedMap", "(Ljava/util/Map;)Ljava/util/Map;", w2241, w2241},
  {"java/util/Collections", "synchronizedNavigableMap", "(Ljava/util/NavigableMap;)Ljava/util/NavigableMap;", w2242, w2242},
  {"java/util/Collections", "synchronizedNavigableSet", "(Ljava/util/NavigableSet;)Ljava/util/NavigableSet;", w2243, w2243},
  {"java/util/Collections", "synchronizedSet", "(Ljava/util/Set;)Ljava/util/Set;", w2244, w2244},
  {"java/util/Collections", "synchronizedSortedMap", "(Ljava/util/SortedMap;)Ljava/util/SortedMap;", w2245, w2245},
  {"java/util/Collections", "synchronizedSortedSet", "(Ljava/util/SortedSet;)Ljava/util/SortedSet;", w2246, w2246},
  {"java/util/Collections", "unmodifiableCollection", "(Ljava/util/Collection;)Ljava/util/Collection;", w2247, w2247},
  {"java/util/Collections", "unmodifiableList", "(Ljava/util/List;)Ljava/util/List;", w2248, w2248},
  {"java/util/Collections", "unmodifiableMap", "(Ljava/util/Map;)Ljava/util/Map;", w2249, w2249},
  {"java/util/Collections", "unmodifiableNavigableMap", "(Ljava/util/NavigableMap;)Ljava/util/NavigableMap;", w2250, w2250},
  {"java/util/Collections", "unmodifiableNavigableSet", "(Ljava/util/NavigableSet;)Ljava/util/NavigableSet;", w2251, w2251},
  {"java/util/Collections", "unmodifiableSet", "(Ljava/util/Set;)Ljava/util/Set;", w2252, w2252},
  {"java/util/Collections", "unmodifiableSortedMap", "(Ljava/util/SortedMap;)Ljava/util/SortedMap;", w2253, w2253},
  {"java/util/Collections", "unmodifiableSortedSet", "(Ljava/util/SortedSet;)Ljava/util/SortedSet;", w2254, w2254},
  {"java/util/Comparator", "comparing", "(Ljava/util/function/Function;)Ljava/util/Comparator;", w2255, w2255},
  {"java/util/Comparator", "comparing", "(Ljava/util/function/Function;Ljava/util/Comparator;)Ljava/util/Comparator;", w2256, w2256},
  {"java/util/Comparator", "comparingInt", "(Ljava/util/function/ToIntFunction;)Ljava/util/Comparator;", w2257, w2257},
  {"java/util/Comparator", "naturalOrder", "()Ljava/util/Comparator;", w2258, w2258},
  {"java/util/Comparator", "nullsFirst", "(Ljava/util/Comparator;)Ljava/util/Comparator;", w2259, w2259},
  {"java/util/Comparator", "nullsLast", "(Ljava/util/Comparator;)Ljava/util/Comparator;", w2260, w2260},
  {"java/util/Comparator", "reverseOrder", "()Ljava/util/Comparator;", w2261, w2261},
  {"java/util/Comparator", "reversed", "()Ljava/util/Comparator;", w2262, w2262},
  {"java/util/Comparator", "thenComparing", "(Ljava/util/Comparator;)Ljava/util/Comparator;", w2263, w2263},
  {"java/util/Comparator", "thenComparing", "(Ljava/util/function/Function;)Ljava/util/Comparator;", w2264, w2264},
  {"java/util/Comparator", "thenComparing", "(Ljava/util/function/Function;Ljava/util/Comparator;)Ljava/util/Comparator;", w2265, w2265},
  {"java/util/Comparator", "thenComparingInt", "(Ljava/util/function/ToIntFunction;)Ljava/util/Comparator;", w2266, w2266},
  {"java/util/Date", "<init>", "()V", w2267, w2267},
  {"java/util/Date", "<init>", "(J)V", w2268, w2268},
  {"java/util/Date", "after", "(Ljava/util/Date;)Z", w2269, w2269},
  {"java/util/Date", "before", "(Ljava/util/Date;)Z", w2270, w2270},
  {"java/util/Date", "compareTo", "(Ljava/util/Date;)I", w2271, w2271},
  {"java/util/Date", "equals", "(Ljava/lang/Object;)Z", w2272, w2272},
  {"java/util/Date", "getTime", "()J", w2273, w2273},
  {"java/util/Date", "hashCode", "()I", w2274, w2274},
  {"java/util/Date", "setTime", "(J)V", w2275, w2275},
  {"java/util/Date", "toString", "()Ljava/lang/String;", w2276, w2276},
  {"java/util/HashMap", "<init>", "()V", w2277, w2277},
  {"java/util/HashMap", "<init>", "(I)V", w2278, w2278},
  {"java/util/HashMap", "<init>", "(IF)V", w2279, w2279},
  {"java/util/HashMap", "<init>", "(Ljava/util/Map;)V", w2280, w2280},
  {"java/util/HashMap", "clear", "()V", w2281, w2281},
  {"java/util/HashMap", "clone", "()Ljava/lang/Object;", w2282, w2282},
  {"java/util/HashMap", "compute", "(Ljava/lang/Object;Ljava/util/function/BiFunction;)Ljava/lang/Object;", w2283, w2283},
  {"java/util/HashMap", "computeIfAbsent", "(Ljava/lang/Object;Ljava/util/function/Function;)Ljava/lang/Object;", w2284, w2284},
  {"java/util/HashMap", "computeIfPresent", "(Ljava/lang/Object;Ljava/util/function/BiFunction;)Ljava/lang/Object;", w2285, w2285},
  {"java/util/HashMap", "containsKey", "(Ljava/lang/Object;)Z", w2286, w2286},
  {"java/util/HashMap", "containsValue", "(Ljava/lang/Object;)Z", w2287, w2287},
  {"java/util/HashMap", "entrySet", "()Ljava/util/Set;", w2288, w2288},
  {"java/util/HashMap", "equals", "(Ljava/lang/Object;)Z", w2289, w2289},
  {"java/util/HashMap", "forEach", "(Ljava/util/function/BiConsumer;)V", w2290, w2290},
  {"java/util/HashMap", "get", "(Ljava/lang/Object;)Ljava/lang/Object;", w2291, w2291},
  {"java/util/HashMap", "getOrDefault", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;", w2292, w2292},
  {"java/util/HashMap", "hashCode", "()I", w2293, w2293},
  {"java/util/HashMap", "isEmpty", "()Z", w2294, w2294},
  {"java/util/HashMap", "keySet", "()Ljava/util/Set;", w2295, w2295},
  {"java/util/HashMap", "merge", "(Ljava/lang/Object;Ljava/lang/Object;Ljava/util/function/BiFunction;)Ljava/lang/Object;", w2296, w2296},
  {"java/util/HashMap", "put", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;", w2297, w2297},
  {"java/util/HashMap", "putAll", "(Ljava/util/Map;)V", w2298, w2298},
  {"java/util/HashMap", "putIfAbsent", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;", w2299, w2299},
  {"java/util/HashMap", "remove", "(Ljava/lang/Object;)Ljava/lang/Object;", w2300, w2300},
  {"java/util/HashMap", "remove", "(Ljava/lang/Object;Ljava/lang/Object;)Z", w2301, w2301},
  {"java/util/HashMap", "replace", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;", w2302, w2302},
  {"java/util/HashMap", "replace", "(Ljava/lang/Object;Ljava/lang/Object;Ljava/lang/Object;)Z", w2303, w2303},
  {"java/util/HashMap", "replaceAll", "(Ljava/util/function/BiFunction;)V", w2304, w2304},
  {"java/util/HashMap", "search", "(Ljava/util/function/BiFunction;)Ljava/lang/Object;", w2305, w2305},
  {"java/util/HashMap", "size", "()I", w2306, w2306},
  {"java/util/HashMap", "toString", "()Ljava/lang/String;", w2307, w2307},
  {"java/util/HashMap", "values", "()Ljava/util/Collection;", w2308, w2308},
  {"java/util/HashSet", "<init>", "()V", w2309, w2309},
  {"java/util/HashSet", "<init>", "(I)V", w2310, w2310},
  {"java/util/HashSet", "<init>", "(Ljava/util/Collection;)V", w2311, w2311},
  {"java/util/HashSet", "add", "(Ljava/lang/Object;)Z", w2312, w2312},
  {"java/util/HashSet", "addAll", "(Ljava/util/Collection;)Z", w2313, w2313},
  {"java/util/HashSet", "clear", "()V", w2314, w2314},
  {"java/util/HashSet", "contains", "(Ljava/lang/Object;)Z", w2315, w2315},
  {"java/util/HashSet", "containsAll", "(Ljava/util/Collection;)Z", w2316, w2316},
  {"java/util/HashSet", "equals", "(Ljava/lang/Object;)Z", w2317, w2317},
  {"java/util/HashSet", "hashCode", "()I", w2318, w2318},
  {"java/util/HashSet", "isEmpty", "()Z", w2319, w2319},
  {"java/util/HashSet", "iterator", "()Ljava/util/Iterator;", w2320, w2320},
  {"java/util/HashSet", "remove", "(Ljava/lang/Object;)Z", w2321, w2321},
  {"java/util/HashSet", "removeAll", "(Ljava/util/Collection;)Z", w2322, w2322},
  {"java/util/HashSet", "retainAll", "(Ljava/util/Collection;)Z", w2323, w2323},
  {"java/util/HashSet", "size", "()I", w2324, w2324},
  {"java/util/HashSet", "toString", "()Ljava/lang/String;", w2325, w2325},
  {"java/util/Iterator", "hasNext", "()Z", w2326, w2326},
  {"java/util/Iterator", "next", "()Ljava/lang/Object;", w2327, w2327},
  {"java/util/Iterator", "remove", "()V", w2328, w2328},
  {"java/util/LinkedHashMap", "<init>", "()V", w2329, w2329},
  {"java/util/LinkedHashMap", "<init>", "(I)V", w2330, w2330},
  {"java/util/LinkedHashMap", "<init>", "(IF)V", w2331, w2331},
  {"java/util/LinkedHashMap", "<init>", "(IFZ)V", w2332, w2332},
  {"java/util/LinkedHashMap", "<init>", "(Ljava/util/Map;)V", w2333, w2333},
  {"java/util/LinkedHashMap", "clear", "()V", w2334, w2334},
  {"java/util/LinkedHashMap", "clone", "()Ljava/lang/Object;", w2335, w2335},
  {"java/util/LinkedHashMap", "compute", "(Ljava/lang/Object;Ljava/util/function/BiFunction;)Ljava/lang/Object;", w2336, w2336},
  {"java/util/LinkedHashMap", "computeIfAbsent", "(Ljava/lang/Object;Ljava/util/function/Function;)Ljava/lang/Object;", w2337, w2337},
  {"java/util/LinkedHashMap", "computeIfPresent", "(Ljava/lang/Object;Ljava/util/function/BiFunction;)Ljava/lang/Object;", w2338, w2338},
  {"java/util/LinkedHashMap", "containsKey", "(Ljava/lang/Object;)Z", w2339, w2339},
  {"java/util/LinkedHashMap", "containsValue", "(Ljava/lang/Object;)Z", w2340, w2340},
  {"java/util/LinkedHashMap", "entrySet", "()Ljava/util/Set;", w2341, w2341},
  {"java/util/LinkedHashMap", "equals", "(Ljava/lang/Object;)Z", w2342, w2342},
  {"java/util/LinkedHashMap", "forEach", "(Ljava/util/function/BiConsumer;)V", w2343, w2343},
  {"java/util/LinkedHashMap", "get", "(Ljava/lang/Object;)Ljava/lang/Object;", w2344, w2344},
  {"java/util/LinkedHashMap", "getOrDefault", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;", w2345, w2345},
  {"java/util/LinkedHashMap", "hashCode", "()I", w2346, w2346},
  {"java/util/LinkedHashMap", "isEmpty", "()Z", w2347, w2347},
  {"java/util/LinkedHashMap", "keySet", "()Ljava/util/Set;", w2348, w2348},
  {"java/util/LinkedHashMap", "merge", "(Ljava/lang/Object;Ljava/lang/Object;Ljava/util/function/BiFunction;)Ljava/lang/Object;", w2349, w2349},
  {"java/util/LinkedHashMap", "put", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;", w2350, w2350},
  {"java/util/LinkedHashMap", "putAll", "(Ljava/util/Map;)V", w2351, w2351},
  {"java/util/LinkedHashMap", "putIfAbsent", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;", w2352, w2352},
  {"java/util/LinkedHashMap", "remove", "(Ljava/lang/Object;)Ljava/lang/Object;", w2353, w2353},
  {"java/util/LinkedHashMap", "remove", "(Ljava/lang/Object;Ljava/lang/Object;)Z", w2354, w2354},
  {"java/util/LinkedHashMap", "replace", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;", w2355, w2355},
  {"java/util/LinkedHashMap", "replace", "(Ljava/lang/Object;Ljava/lang/Object;Ljava/lang/Object;)Z", w2356, w2356},
  {"java/util/LinkedHashMap", "replaceAll", "(Ljava/util/function/BiFunction;)V", w2357, w2357},
  {"java/util/LinkedHashMap", "search", "(Ljava/util/function/BiFunction;)Ljava/lang/Object;", w2358, w2358},
  {"java/util/LinkedHashMap", "size", "()I", w2359, w2359},
  {"java/util/LinkedHashMap", "toString", "()Ljava/lang/String;", w2360, w2360},
  {"java/util/LinkedHashMap", "values", "()Ljava/util/Collection;", w2361, w2361},
  {"java/util/LinkedList", "<init>", "()V", w2362, w2362},
  {"java/util/LinkedList", "<init>", "(I)V", w2363, w2363},
  {"java/util/LinkedList", "<init>", "(Ljava/util/Collection;)V", w2364, w2364},
  {"java/util/LinkedList", "add", "(ILjava/lang/Object;)V", w2365, w2365},
  {"java/util/LinkedList", "add", "(Ljava/lang/Object;)Z", w2366, w2366},
  {"java/util/LinkedList", "addAll", "(Ljava/util/Collection;)Z", w2367, w2367},
  {"java/util/LinkedList", "addFirst", "(Ljava/lang/Object;)V", w2368, w2368},
  {"java/util/LinkedList", "addLast", "(Ljava/lang/Object;)V", w2369, w2369},
  {"java/util/LinkedList", "clear", "()V", w2370, w2370},
  {"java/util/LinkedList", "contains", "(Ljava/lang/Object;)Z", w2371, w2371},
  {"java/util/LinkedList", "containsAll", "(Ljava/util/Collection;)Z", w2372, w2372},
  {"java/util/LinkedList", "descendingIterator", "()Ljava/util/Iterator;", w2373, w2373},
  {"java/util/LinkedList", "element", "()Ljava/lang/Object;", w2374, w2374},
  {"java/util/LinkedList", "equals", "(Ljava/lang/Object;)Z", w2375, w2375},
  {"java/util/LinkedList", "get", "(I)Ljava/lang/Object;", w2376, w2376},
  {"java/util/LinkedList", "getFirst", "()Ljava/lang/Object;", w2377, w2377},
  {"java/util/LinkedList", "getLast", "()Ljava/lang/Object;", w2378, w2378},
  {"java/util/LinkedList", "hashCode", "()I", w2379, w2379},
  {"java/util/LinkedList", "indexOf", "(Ljava/lang/Object;)I", w2380, w2380},
  {"java/util/LinkedList", "isEmpty", "()Z", w2381, w2381},
  {"java/util/LinkedList", "iterator", "()Ljava/util/Iterator;", w2382, w2382},
  {"java/util/LinkedList", "offer", "(Ljava/lang/Object;)Z", w2383, w2383},
  {"java/util/LinkedList", "offerFirst", "(Ljava/lang/Object;)Z", w2384, w2384},
  {"java/util/LinkedList", "offerLast", "(Ljava/lang/Object;)Z", w2385, w2385},
  {"java/util/LinkedList", "parallelStream", "()Ljava/util/stream/Stream;", w2386, w2386},
  {"java/util/LinkedList", "peek", "()Ljava/lang/Object;", w2387, w2387},
  {"java/util/LinkedList", "peekFirst", "()Ljava/lang/Object;", w2388, w2388},
  {"java/util/LinkedList", "peekLast", "()Ljava/lang/Object;", w2389, w2389},
  {"java/util/LinkedList", "poll", "()Ljava/lang/Object;", w2390, w2390},
  {"java/util/LinkedList", "pollFirst", "()Ljava/lang/Object;", w2391, w2391},
  {"java/util/LinkedList", "pollLast", "()Ljava/lang/Object;", w2392, w2392},
  {"java/util/LinkedList", "pop", "()Ljava/lang/Object;", w2393, w2393},
  {"java/util/LinkedList", "push", "(Ljava/lang/Object;)V", w2394, w2394},
  {"java/util/LinkedList", "remove", "()Ljava/lang/Object;", w2395, w2395},
  {"java/util/LinkedList", "remove", "(I)Ljava/lang/Object;", w2396, w2396},
  {"java/util/LinkedList", "remove", "(Ljava/lang/Object;)Z", w2397, w2397},
  {"java/util/LinkedList", "removeAll", "(Ljava/util/Collection;)Z", w2398, w2398},
  {"java/util/LinkedList", "removeFirst", "()Ljava/lang/Object;", w2399, w2399},
  {"java/util/LinkedList", "removeFirstOccurrence", "(Ljava/lang/Object;)Z", w2400, w2400},
  {"java/util/LinkedList", "removeLast", "()Ljava/lang/Object;", w2401, w2401},
  {"java/util/LinkedList", "removeLastOccurrence", "(Ljava/lang/Object;)Z", w2402, w2402},
  {"java/util/LinkedList", "retainAll", "(Ljava/util/Collection;)Z", w2403, w2403},
  {"java/util/LinkedList", "set", "(ILjava/lang/Object;)Ljava/lang/Object;", w2404, w2404},
  {"java/util/LinkedList", "size", "()I", w2405, w2405},
  {"java/util/LinkedList", "stream", "()Ljava/util/stream/Stream;", w2406, w2406},
  {"java/util/LinkedList", "toArray", "()[Ljava/lang/Object;", w2407, w2407},
  {"java/util/LinkedList", "toArray", "([Ljava/lang/Object;)[Ljava/lang/Object;", w2408, w2408},
  {"java/util/LinkedList", "toString", "()Ljava/lang/String;", w2409, w2409},
  {"java/util/List", "add", "(ILjava/lang/Object;)V", w2410, w2410},
  {"java/util/List", "add", "(Ljava/lang/Object;)Z", w2411, w2411},
  {"java/util/List", "addAll", "(Ljava/util/Collection;)Z", w2412, w2412},
  {"java/util/List", "clear", "()V", w2413, w2413},
  {"java/util/List", "contains", "(Ljava/lang/Object;)Z", w2414, w2414},
  {"java/util/List", "containsAll", "(Ljava/util/Collection;)Z", w2415, w2415},
  {"java/util/List", "equals", "(Ljava/lang/Object;)Z", w2416, w2416},
  {"java/util/List", "hashCode", "()I", w2417, w2417},
  {"java/util/List", "indexOf", "(Ljava/lang/Object;)I", w2418, w2418},
  {"java/util/List", "isEmpty", "()Z", w2419, w2419},
  {"java/util/List", "lastIndexOf", "(Ljava/lang/Object;)I", w2420, w2420},
  {"java/util/List", "parallelStream", "()Ljava/util/stream/Stream;", w2421, w2421},
  {"java/util/List", "remove", "(I)Ljava/lang/Object;", w2422, w2422},
  {"java/util/List", "remove", "(Ljava/lang/Object;)Z", w2423, w2423},
  {"java/util/List", "removeAll", "(Ljava/util/Collection;)Z", w2424, w2424},
  {"java/util/List", "retainAll", "(Ljava/util/Collection;)Z", w2425, w2425},
  {"java/util/List", "set", "(ILjava/lang/Object;)Ljava/lang/Object;", w2426, w2426},
  {"java/util/List", "size", "()I", w2427, w2427},
  {"java/util/List", "stream", "()Ljava/util/stream/Stream;", w2428, w2428},
  {"java/util/List", "toArray", "()[Ljava/lang/Object;", w2429, w2429},
  {"java/util/List", "toArray", "([Ljava/lang/Object;)[Ljava/lang/Object;", w2430, w2430},
  {"java/util/List", "toString", "()Ljava/lang/String;", w2431, w2431},
  {"java/util/Locale", "<init>", "()V", w2432, w2432},
  {"java/util/Locale", "<init>", "(Ljava/lang/String;)V", w2433, w2433},
  {"java/util/Locale", "<init>", "(Ljava/lang/String;Ljava/lang/String;)V", w2434, w2434},
  {"java/util/Locale", "<init>", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)V", w2435, w2435},
  {"java/util/Locale", "clone", "()Ljava/lang/Object;", w2436, w2436},
  {"java/util/Locale", "equals", "(Ljava/lang/Object;)Z", w2437, w2437},
  {"java/util/Locale", "forLanguageTag", "(Ljava/lang/String;)Ljava/util/Locale;", w2438, w2438},
  {"java/util/Locale", "getAvailableLocales", "()[Ljava/util/Locale;", w2439, w2439},
  {"java/util/Locale", "getCountry", "()Ljava/lang/String;", w2440, w2440},
  {"java/util/Locale", "getDefault", "()Ljava/util/Locale;", w2441, w2441},
  {"java/util/Locale", "getDefault", "(Ljava/util/Locale$Category;)Ljava/util/Locale;", w2442, w2442},
  {"java/util/Locale", "getDisplayCountry", "()Ljava/lang/String;", w2443, w2443},
  {"java/util/Locale", "getDisplayCountry", "(Ljava/util/Locale;)Ljava/lang/String;", w2444, w2444},
  {"java/util/Locale", "getDisplayLanguage", "()Ljava/lang/String;", w2445, w2445},
  {"java/util/Locale", "getDisplayLanguage", "(Ljava/util/Locale;)Ljava/lang/String;", w2446, w2446},
  {"java/util/Locale", "getDisplayName", "()Ljava/lang/String;", w2447, w2447},
  {"java/util/Locale", "getDisplayName", "(Ljava/util/Locale;)Ljava/lang/String;", w2448, w2448},
  {"java/util/Locale", "getDisplayScript", "()Ljava/lang/String;", w2449, w2449},
  {"java/util/Locale", "getDisplayScript", "(Ljava/util/Locale;)Ljava/lang/String;", w2450, w2450},
  {"java/util/Locale", "getDisplayVariant", "()Ljava/lang/String;", w2451, w2451},
  {"java/util/Locale", "getDisplayVariant", "(Ljava/util/Locale;)Ljava/lang/String;", w2452, w2452},
  {"java/util/Locale", "getISO3Country", "()Ljava/lang/String;", w2453, w2453},
  {"java/util/Locale", "getISO3Language", "()Ljava/lang/String;", w2454, w2454},
  {"java/util/Locale", "getISOCountries", "()[Ljava/lang/String;", w2455, w2455},
  {"java/util/Locale", "getISOLanguages", "()[Ljava/lang/String;", w2456, w2456},
  {"java/util/Locale", "getLanguage", "()Ljava/lang/String;", w2457, w2457},
  {"java/util/Locale", "getScript", "()Ljava/lang/String;", w2458, w2458},
  {"java/util/Locale", "getVariant", "()Ljava/lang/String;", w2459, w2459},
  {"java/util/Locale", "hashCode", "()I", w2460, w2460},
  {"java/util/Locale", "setDefault", "(Ljava/util/Locale$Category;Ljava/util/Locale;)V", w2461, w2461},
  {"java/util/Locale", "setDefault", "(Ljava/util/Locale;)V", w2462, w2462},
  {"java/util/Locale", "toLanguageTag", "()Ljava/lang/String;", w2463, w2463},
  {"java/util/Locale", "toString", "()Ljava/lang/String;", w2464, w2464},
  {"java/util/Map", "clear", "()V", w2465, w2465},
  {"java/util/Map", "compute", "(Ljava/lang/Object;Ljava/util/function/BiFunction;)Ljava/lang/Object;", w2466, w2466},
  {"java/util/Map", "computeIfAbsent", "(Ljava/lang/Object;Ljava/util/function/Function;)Ljava/lang/Object;", w2467, w2467},
  {"java/util/Map", "computeIfPresent", "(Ljava/lang/Object;Ljava/util/function/BiFunction;)Ljava/lang/Object;", w2468, w2468},
  {"java/util/Map", "containsKey", "(Ljava/lang/Object;)Z", w2469, w2469},
  {"java/util/Map", "containsValue", "(Ljava/lang/Object;)Z", w2470, w2470},
  {"java/util/Map", "entrySet", "()Ljava/util/Set;", w2471, w2471},
  {"java/util/Map", "equals", "(Ljava/lang/Object;)Z", w2472, w2472},
  {"java/util/Map", "forEach", "(Ljava/util/function/BiConsumer;)V", w2473, w2473},
  {"java/util/Map", "get", "(Ljava/lang/Object;)Ljava/lang/Object;", w2474, w2474},
  {"java/util/Map", "getOrDefault", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;", w2475, w2475},
  {"java/util/Map", "hashCode", "()I", w2476, w2476},
  {"java/util/Map", "isEmpty", "()Z", w2477, w2477},
  {"java/util/Map", "keySet", "()Ljava/util/Set;", w2478, w2478},
  {"java/util/Map", "merge", "(Ljava/lang/Object;Ljava/lang/Object;Ljava/util/function/BiFunction;)Ljava/lang/Object;", w2479, w2479},
  {"java/util/Map", "put", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;", w2480, w2480},
  {"java/util/Map", "putAll", "(Ljava/util/Map;)V", w2481, w2481},
  {"java/util/Map", "putIfAbsent", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;", w2482, w2482},
  {"java/util/Map", "remove", "(Ljava/lang/Object;)Ljava/lang/Object;", w2483, w2483},
  {"java/util/Map", "remove", "(Ljava/lang/Object;Ljava/lang/Object;)Z", w2484, w2484},
  {"java/util/Map", "replace", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;", w2485, w2485},
  {"java/util/Map", "replace", "(Ljava/lang/Object;Ljava/lang/Object;Ljava/lang/Object;)Z", w2486, w2486},
  {"java/util/Map", "replaceAll", "(Ljava/util/function/BiFunction;)V", w2487, w2487},
  {"java/util/Map", "search", "(Ljava/util/function/BiFunction;)Ljava/lang/Object;", w2488, w2488},
  {"java/util/Map", "size", "()I", w2489, w2489},
  {"java/util/Map", "toString", "()Ljava/lang/String;", w2490, w2490},
  {"java/util/Map", "values", "()Ljava/util/Collection;", w2491, w2491},
  {"java/util/NavigableMap", "comparator", "()Ljava/util/Comparator;", w2782, w2782},
  {"java/util/Objects", "checkFromIndexSize", "(III)I", w2492, w2492},
  {"java/util/Objects", "checkFromToIndex", "(III)I", w2493, w2493},
  {"java/util/Objects", "checkIndex", "(II)I", w2494, w2494},
  {"java/util/Objects", "equals", "(Ljava/lang/Object;Ljava/lang/Object;)Z", w2495, w2495},
  {"java/util/Objects", "hash", "([Ljava/lang/Object;)I", w2496, w2496},
  {"java/util/Objects", "hashCode", "(Ljava/lang/Object;)I", w2497, w2497},
  {"java/util/Objects", "isNull", "(Ljava/lang/Object;)Z", w2498, w2498},
  {"java/util/Objects", "nonNull", "(Ljava/lang/Object;)Z", w2499, w2499},
  {"java/util/Objects", "requireNonNull", "(Ljava/lang/Object;)Ljava/lang/Object;", w2500, w2500},
  {"java/util/Objects", "requireNonNull", "(Ljava/lang/Object;Ljava/lang/String;)Ljava/lang/Object;", w2501, w2501},
  {"java/util/Objects", "requireNonNull", "(Ljava/lang/Object;Ljava/util/function/Supplier;)Ljava/lang/Object;", w2502, w2502},
  {"java/util/Objects", "toString", "(Ljava/lang/Object;)Ljava/lang/String;", w2503, w2503},
  {"java/util/Objects", "toString", "(Ljava/lang/Object;Ljava/lang/String;)Ljava/lang/String;", w2504, w2504},
  {"java/util/Optional", "empty", "()Ljava/util/Optional;", w2505, w2505},
  {"java/util/Optional", "filter", "(Ljava/util/function/Predicate;)Ljava/util/Optional;", w2506, w2506},
  {"java/util/Optional", "flatMap", "(Ljava/util/function/Function;)Ljava/util/Optional;", w2507, w2507},
  {"java/util/Optional", "get", "()Ljava/lang/Object;", w2508, w2508},
  {"java/util/Optional", "ifPresent", "(Ljava/util/function/Consumer;)V", w2509, w2509},
  {"java/util/Optional", "ifPresentOrElse", "(Ljava/util/function/Consumer;Ljava/lang/Runnable;)V", w2510, w2510},
  {"java/util/Optional", "isEmpty", "()Z", w2511, w2511},
  {"java/util/Optional", "isPresent", "()Z", w2512, w2512},
  {"java/util/Optional", "map", "(Ljava/util/function/Function;)Ljava/util/Optional;", w2513, w2513},
  {"java/util/Optional", "of", "(Ljava/lang/Object;)Ljava/util/Optional;", w2514, w2514},
  {"java/util/Optional", "ofNullable", "(Ljava/lang/Object;)Ljava/util/Optional;", w2515, w2515},
  {"java/util/Optional", "or", "(Ljava/util/function/Supplier;)Ljava/util/Optional;", w2516, w2516},
  {"java/util/Optional", "orElse", "(Ljava/lang/Object;)Ljava/lang/Object;", w2517, w2517},
  {"java/util/Optional", "orElseGet", "(Ljava/util/function/Supplier;)Ljava/lang/Object;", w2518, w2518},
  {"java/util/Optional", "toString", "()Ljava/lang/String;", w2519, w2519},
  {"java/util/Properties", "<init>", "()V", w2520, w2520},
  {"java/util/Properties", "<init>", "(Ljava/util/Properties;)V", w2521, w2521},
  {"java/util/Properties", "clear", "()V", w2522, w2522},
  {"java/util/Properties", "containsKey", "(Ljava/lang/Object;)Z", w2523, w2523},
  {"java/util/Properties", "get", "(Ljava/lang/Object;)Ljava/lang/Object;", w2524, w2524},
  {"java/util/Properties", "getProperty", "(Ljava/lang/String;)Ljava/lang/String;", w2525, w2525},
  {"java/util/Properties", "getProperty", "(Ljava/lang/String;Ljava/lang/String;)Ljava/lang/String;", w2526, w2526},
  {"java/util/Properties", "isEmpty", "()Z", w2527, w2527},
  {"java/util/Properties", "load", "(Ljava/io/InputStream;)V", w2528, w2528},
  {"java/util/Properties", "put", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;", w2529, w2529},
  {"java/util/Properties", "setProperty", "(Ljava/lang/String;Ljava/lang/String;)Ljava/lang/Object;", w2530, w2530},
  {"java/util/Properties", "size", "()I", w2531, w2531},
  {"java/util/Properties", "store", "(Ljava/io/OutputStream;Ljava/lang/String;)V", w2532, w2532},
  {"java/util/Properties", "stringPropertyNames", "()Ljava/util/Set;", w2533, w2533},
  {"java/util/Properties", "toString", "()Ljava/lang/String;", w2534, w2534},
  {"java/util/Random", "<init>", "()V", w2535, w2535},
  {"java/util/Random", "<init>", "(J)V", w2536, w2536},
  {"java/util/Random", "nextBoolean", "()Z", w2537, w2537},
  {"java/util/Random", "nextDouble", "()D", w2538, w2538},
  {"java/util/Random", "nextFloat", "()F", w2539, w2539},
  {"java/util/Random", "nextInt", "()I", w2540, w2540},
  {"java/util/Random", "nextInt", "(I)I", w2541, w2541},
  {"java/util/Random", "nextLong", "()J", w2542, w2542},
  {"java/util/Random", "setSeed", "(J)V", w2543, w2543},
  {"java/util/Set", "add", "(Ljava/lang/Object;)Z", w2544, w2544},
  {"java/util/Set", "addAll", "(Ljava/util/Collection;)Z", w2545, w2545},
  {"java/util/Set", "clear", "()V", w2546, w2546},
  {"java/util/Set", "contains", "(Ljava/lang/Object;)Z", w2547, w2547},
  {"java/util/Set", "containsAll", "(Ljava/util/Collection;)Z", w2548, w2548},
  {"java/util/Set", "equals", "(Ljava/lang/Object;)Z", w2549, w2549},
  {"java/util/Set", "hashCode", "()I", w2550, w2550},
  {"java/util/Set", "isEmpty", "()Z", w2551, w2551},
  {"java/util/Set", "iterator", "()Ljava/util/Iterator;", w2552, w2552},
  {"java/util/Set", "offer", "(Ljava/lang/Object;)Z", w2553, w2553},
  {"java/util/Set", "parallelStream", "()Ljava/util/stream/Stream;", w2554, w2554},
  {"java/util/Set", "remove", "(Ljava/lang/Object;)Z", w2555, w2555},
  {"java/util/Set", "removeAll", "(Ljava/util/Collection;)Z", w2556, w2556},
  {"java/util/Set", "retainAll", "(Ljava/util/Collection;)Z", w2557, w2557},
  {"java/util/Set", "size", "()I", w2558, w2558},
  {"java/util/Set", "stream", "()Ljava/util/stream/Stream;", w2559, w2559},
  {"java/util/Set", "toArray", "()[Ljava/lang/Object;", w2560, w2560},
  {"java/util/Set", "toArray", "([Ljava/lang/Object;)[Ljava/lang/Object;", w2561, w2561},
  {"java/util/Set", "toString", "()Ljava/lang/String;", w2562, w2562},
  {"java/util/SortedMap", "comparator", "()Ljava/util/Comparator;", w2782, w2782},
  {"java/util/StringJoiner", "<init>", "(Ljava/lang/CharSequence;)V", w2563, w2563},
  {"java/util/StringJoiner", "<init>", "(Ljava/lang/CharSequence;Ljava/lang/CharSequence;Ljava/lang/CharSequence;)V", w2564, w2564},
  {"java/util/StringJoiner", "add", "(Ljava/lang/CharSequence;)Ljava/util/StringJoiner;", w2565, w2565},
  {"java/util/StringJoiner", "length", "()I", w2566, w2566},
  {"java/util/StringJoiner", "merge", "(Ljava/util/StringJoiner;)Ljava/util/StringJoiner;", w2567, w2567},
  {"java/util/StringJoiner", "setEmptyValue", "(Ljava/lang/CharSequence;)Ljava/util/StringJoiner;", w2568, w2568},
  {"java/util/StringJoiner", "toString", "()Ljava/lang/String;", w2569, w2569},
  {"java/util/TreeMap", "<init>", "()V", w2570, w2570},
  {"java/util/TreeMap", "<init>", "(Ljava/util/Comparator;)V", w2571, w2571},
  {"java/util/TreeMap", "<init>", "(Ljava/util/Map;)V", w2780, w2780},
  {"java/util/TreeMap", "<init>", "(Ljava/util/SortedMap;)V", w2781, w2781},
  {"java/util/TreeMap", "clear", "()V", w2572, w2572},
  {"java/util/TreeMap", "comparator", "()Ljava/util/Comparator;", w2782, w2782},
  {"java/util/TreeMap", "compute", "(Ljava/lang/Object;Ljava/util/function/BiFunction;)Ljava/lang/Object;", w2573, w2573},
  {"java/util/TreeMap", "computeIfAbsent", "(Ljava/lang/Object;Ljava/util/function/Function;)Ljava/lang/Object;", w2574, w2574},
  {"java/util/TreeMap", "computeIfPresent", "(Ljava/lang/Object;Ljava/util/function/BiFunction;)Ljava/lang/Object;", w2575, w2575},
  {"java/util/TreeMap", "containsKey", "(Ljava/lang/Object;)Z", w2576, w2576},
  {"java/util/TreeMap", "containsValue", "(Ljava/lang/Object;)Z", w2577, w2577},
  {"java/util/TreeMap", "descendingMap", "()Ljava/util/NavigableMap;", w2578, w2578},
  {"java/util/TreeMap", "entrySet", "()Ljava/util/Set;", w2579, w2579},
  {"java/util/TreeMap", "firstKey", "()Ljava/lang/Object;", w2580, w2580},
  {"java/util/TreeMap", "forEach", "(Ljava/util/function/BiConsumer;)V", w2581, w2581},
  {"java/util/TreeMap", "get", "(Ljava/lang/Object;)Ljava/lang/Object;", w2582, w2582},
  {"java/util/TreeMap", "getOrDefault", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;", w2583, w2583},
  {"java/util/TreeMap", "headMap", "(Ljava/lang/Object;)Ljava/util/SortedMap;", w2584, w2584},
  {"java/util/TreeMap", "headMap", "(Ljava/lang/Object;Z)Ljava/util/NavigableMap;", w2585, w2585},
  {"java/util/TreeMap", "isEmpty", "()Z", w2586, w2586},
  {"java/util/TreeMap", "keySet", "()Ljava/util/Set;", w2587, w2587},
  {"java/util/TreeMap", "lastKey", "()Ljava/lang/Object;", w2588, w2588},
  {"java/util/TreeMap", "merge", "(Ljava/lang/Object;Ljava/lang/Object;Ljava/util/function/BiFunction;)Ljava/lang/Object;", w2589, w2589},
  {"java/util/TreeMap", "put", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;", w2590, w2590},
  {"java/util/TreeMap", "putAll", "(Ljava/util/Map;)V", w2591, w2591},
  {"java/util/TreeMap", "putIfAbsent", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;", w2592, w2592},
  {"java/util/TreeMap", "remove", "(Ljava/lang/Object;)Ljava/lang/Object;", w2593, w2593},
  {"java/util/TreeMap", "remove", "(Ljava/lang/Object;Ljava/lang/Object;)Z", w2594, w2594},
  {"java/util/TreeMap", "replace", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;", w2595, w2595},
  {"java/util/TreeMap", "replace", "(Ljava/lang/Object;Ljava/lang/Object;Ljava/lang/Object;)Z", w2596, w2596},
  {"java/util/TreeMap", "replaceAll", "(Ljava/util/function/BiFunction;)V", w2597, w2597},
  {"java/util/TreeMap", "size", "()I", w2598, w2598},
  {"java/util/TreeMap", "subMap", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/util/SortedMap;", w2599, w2599},
  {"java/util/TreeMap", "subMap", "(Ljava/lang/Object;ZLjava/lang/Object;Z)Ljava/util/NavigableMap;", w2600, w2600},
  {"java/util/TreeMap", "tailMap", "(Ljava/lang/Object;)Ljava/util/SortedMap;", w2601, w2601},
  {"java/util/TreeMap", "tailMap", "(Ljava/lang/Object;Z)Ljava/util/NavigableMap;", w2602, w2602},
  {"java/util/TreeMap", "toString", "()Ljava/lang/String;", w2603, w2603},
  {"java/util/TreeMap", "values", "()Ljava/util/Collection;", w2604, w2604},
  {"java/util/TreeSet", "<init>", "()V", w2605, w2605},
  {"java/util/TreeSet", "<init>", "(Ljava/util/Collection;)V", w2606, w2606},
  {"java/util/TreeSet", "<init>", "(Ljava/util/Comparator;)V", w2607, w2607},
  {"java/util/TreeSet", "<init>", "(Ljava/util/SortedSet;)V", w2608, w2608},
  {"java/util/TreeSet", "add", "(Ljava/lang/Object;)Z", w2609, w2609},
  {"java/util/TreeSet", "addAll", "(Ljava/util/Collection;)Z", w2610, w2610},
  {"java/util/TreeSet", "clear", "()V", w2611, w2611},
  {"java/util/TreeSet", "comparator", "()Ljava/util/Comparator;", w2612, w2612},
  {"java/util/TreeSet", "contains", "(Ljava/lang/Object;)Z", w2613, w2613},
  {"java/util/TreeSet", "containsAll", "(Ljava/util/Collection;)Z", w2614, w2614},
  {"java/util/TreeSet", "equals", "(Ljava/lang/Object;)Z", w2615, w2615},
  {"java/util/TreeSet", "first", "()Ljava/lang/Object;", w2616, w2616},
  {"java/util/TreeSet", "hashCode", "()I", w2617, w2617},
  {"java/util/TreeSet", "isEmpty", "()Z", w2618, w2618},
  {"java/util/TreeSet", "iterator", "()Ljava/util/Iterator;", w2619, w2619},
  {"java/util/TreeSet", "last", "()Ljava/lang/Object;", w2620, w2620},
  {"java/util/TreeSet", "parallelStream", "()Ljava/util/stream/Stream;", w2621, w2621},
  {"java/util/TreeSet", "remove", "(Ljava/lang/Object;)Z", w2622, w2622},
  {"java/util/TreeSet", "removeAll", "(Ljava/util/Collection;)Z", w2623, w2623},
  {"java/util/TreeSet", "retainAll", "(Ljava/util/Collection;)Z", w2624, w2624},
  {"java/util/TreeSet", "size", "()I", w2625, w2625},
  {"java/util/TreeSet", "stream", "()Ljava/util/stream/Stream;", w2626, w2626},
  {"java/util/TreeSet", "toString", "()Ljava/lang/String;", w2627, w2627},
  {"java/util/UUID", "<init>", "(JJ)V", w2628, w2628},
  {"java/util/UUID", "compareTo", "(Ljava/util/UUID;)I", w2629, w2629},
  {"java/util/UUID", "equals", "(Ljava/lang/Object;)Z", w2630, w2630},
  {"java/util/UUID", "fromString", "(Ljava/lang/String;)Ljava/util/UUID;", w2631, w2631},
  {"java/util/UUID", "getLeastSignificantBits", "()J", w2632, w2632},
  {"java/util/UUID", "getMostSignificantBits", "()J", w2633, w2633},
  {"java/util/UUID", "hashCode", "()I", w2634, w2634},
  {"java/util/UUID", "randomUUID", "()Ljava/util/UUID;", w2635, w2635},
  {"java/util/UUID", "toString", "()Ljava/lang/String;", w2636, w2636},
  {"java/util/UUID", "variant", "()I", w2637, w2637},
  {"java/util/UUID", "version", "()I", w2638, w2638},
  {"java/util/concurrent/atomic/AtomicBoolean", "<init>", "()V", w2639, w2639},
  {"java/util/concurrent/atomic/AtomicBoolean", "<init>", "(Ljava/lang/Object;)V", w2640, w2640},
  {"java/util/concurrent/atomic/AtomicBoolean", "<init>", "(Z)V", w2641, w2641},
  {"java/util/concurrent/atomic/AtomicBoolean", "compareAndSet", "(Ljava/lang/Object;Ljava/lang/Object;)Z", w2642, w2642},
  {"java/util/concurrent/atomic/AtomicBoolean", "compareAndSet", "(ZZ)Z", w2643, w2643},
  {"java/util/concurrent/atomic/AtomicBoolean", "get", "()Ljava/lang/Object;", w2644, w2644},
  {"java/util/concurrent/atomic/AtomicBoolean", "get", "()Z", w2645, w2645},
  {"java/util/concurrent/atomic/AtomicBoolean", "getAndSet", "(Ljava/lang/Object;)Ljava/lang/Object;", w2646, w2646},
  {"java/util/concurrent/atomic/AtomicBoolean", "getAndSet", "(Z)Z", w2647, w2647},
  {"java/util/concurrent/atomic/AtomicBoolean", "lazySet", "(Ljava/lang/Object;)V", w2648, w2648},
  {"java/util/concurrent/atomic/AtomicBoolean", "set", "(Ljava/lang/Object;)V", w2649, w2649},
  {"java/util/concurrent/atomic/AtomicBoolean", "set", "(Z)V", w2650, w2650},
  {"java/util/concurrent/atomic/AtomicInteger", "<init>", "()V", w2651, w2651},
  {"java/util/concurrent/atomic/AtomicInteger", "<init>", "(I)V", w2652, w2652},
  {"java/util/concurrent/atomic/AtomicInteger", "<init>", "(J)V", w2653, w2653},
  {"java/util/concurrent/atomic/AtomicInteger", "addAndGet", "(I)I", w2654, w2654},
  {"java/util/concurrent/atomic/AtomicInteger", "addAndGet", "(J)J", w2655, w2655},
  {"java/util/concurrent/atomic/AtomicInteger", "compareAndSet", "(II)Z", w2656, w2656},
  {"java/util/concurrent/atomic/AtomicInteger", "compareAndSet", "(JJ)Z", w2657, w2657},
  {"java/util/concurrent/atomic/AtomicInteger", "decrementAndGet", "()I", w2658, w2658},
  {"java/util/concurrent/atomic/AtomicInteger", "decrementAndGet", "()J", w2659, w2659},
  {"java/util/concurrent/atomic/AtomicInteger", "get", "()I", w2660, w2660},
  {"java/util/concurrent/atomic/AtomicInteger", "get", "()J", w2661, w2661},
  {"java/util/concurrent/atomic/AtomicInteger", "getAndAdd", "(I)I", w2662, w2662},
  {"java/util/concurrent/atomic/AtomicInteger", "getAndAdd", "(J)J", w2663, w2663},
  {"java/util/concurrent/atomic/AtomicInteger", "getAndIncrement", "()I", w2664, w2664},
  {"java/util/concurrent/atomic/AtomicInteger", "getAndIncrement", "()J", w2665, w2665},
  {"java/util/concurrent/atomic/AtomicInteger", "getAndSet", "(I)I", w2666, w2666},
  {"java/util/concurrent/atomic/AtomicInteger", "getAndSet", "(J)J", w2667, w2667},
  {"java/util/concurrent/atomic/AtomicInteger", "incrementAndGet", "()I", w2668, w2668},
  {"java/util/concurrent/atomic/AtomicInteger", "incrementAndGet", "()J", w2669, w2669},
  {"java/util/concurrent/atomic/AtomicInteger", "intValue", "()I", w2670, w2670},
  {"java/util/concurrent/atomic/AtomicInteger", "lazySet", "(J)V", w2671, w2671},
  {"java/util/concurrent/atomic/AtomicInteger", "longValue", "()J", w2672, w2672},
  {"java/util/concurrent/atomic/AtomicInteger", "set", "(I)V", w2673, w2673},
  {"java/util/concurrent/atomic/AtomicInteger", "set", "(J)V", w2674, w2674},
  {"java/util/concurrent/atomic/AtomicLong", "<init>", "()V", w2675, w2675},
  {"java/util/concurrent/atomic/AtomicLong", "<init>", "(J)V", w2676, w2676},
  {"java/util/concurrent/atomic/AtomicLong", "addAndGet", "(J)J", w2677, w2677},
  {"java/util/concurrent/atomic/AtomicLong", "compareAndSet", "(JJ)Z", w2678, w2678},
  {"java/util/concurrent/atomic/AtomicLong", "decrementAndGet", "()J", w2679, w2679},
  {"java/util/concurrent/atomic/AtomicLong", "get", "()J", w2680, w2680},
  {"java/util/concurrent/atomic/AtomicLong", "getAndAdd", "(J)J", w2681, w2681},
  {"java/util/concurrent/atomic/AtomicLong", "getAndIncrement", "()J", w2682, w2682},
  {"java/util/concurrent/atomic/AtomicLong", "getAndSet", "(J)J", w2683, w2683},
  {"java/util/concurrent/atomic/AtomicLong", "incrementAndGet", "()J", w2684, w2684},
  {"java/util/concurrent/atomic/AtomicLong", "intValue", "()I", w2685, w2685},
  {"java/util/concurrent/atomic/AtomicLong", "lazySet", "(J)V", w2686, w2686},
  {"java/util/concurrent/atomic/AtomicLong", "longValue", "()J", w2687, w2687},
  {"java/util/concurrent/atomic/AtomicLong", "set", "(J)V", w2688, w2688},
  {"java/util/concurrent/atomic/AtomicReference", "<init>", "()V", w2689, w2689},
  {"java/util/concurrent/atomic/AtomicReference", "<init>", "(Ljava/lang/Object;)V", w2690, w2690},
  {"java/util/concurrent/atomic/AtomicReference", "<init>", "(Z)V", w2691, w2691},
  {"java/util/concurrent/atomic/AtomicReference", "compareAndSet", "(Ljava/lang/Object;Ljava/lang/Object;)Z", w2692, w2692},
  {"java/util/concurrent/atomic/AtomicReference", "compareAndSet", "(ZZ)Z", w2693, w2693},
  {"java/util/concurrent/atomic/AtomicReference", "get", "()Ljava/lang/Object;", w2694, w2694},
  {"java/util/concurrent/atomic/AtomicReference", "get", "()Z", w2695, w2695},
  {"java/util/concurrent/atomic/AtomicReference", "getAndSet", "(Ljava/lang/Object;)Ljava/lang/Object;", w2696, w2696},
  {"java/util/concurrent/atomic/AtomicReference", "getAndSet", "(Z)Z", w2697, w2697},
  {"java/util/concurrent/atomic/AtomicReference", "lazySet", "(Ljava/lang/Object;)V", w2698, w2698},
  {"java/util/concurrent/atomic/AtomicReference", "set", "(Ljava/lang/Object;)V", w2699, w2699},
  {"java/util/concurrent/atomic/AtomicReference", "set", "(Z)V", w2700, w2700},
  {"java/util/function/Function", "identity", "()Ljava/util/function/Function;", w2701, w2701},
  {"java/util/stream/Collectors", "counting", "()Ljava/util/stream/Collector;", w2702, w2702},
  {"java/util/stream/Collectors", "joining", "()Ljava/util/stream/Collector;", w2703, w2703},
  {"java/util/stream/Collectors", "joining", "(Ljava/lang/CharSequence;)Ljava/util/stream/Collector;", w2704, w2704},
  {"java/util/stream/Collectors", "joining", "(Ljava/lang/CharSequence;Ljava/lang/CharSequence;Ljava/lang/CharSequence;)Ljava/util/stream/Collector;", w2705, w2705},
  {"java/util/stream/Collectors", "toList", "()Ljava/util/stream/Collector;", w2706, w2706},
  {"java/util/stream/Collectors", "toSet", "()Ljava/util/stream/Collector;", w2707, w2707},
  {"java/util/stream/Collectors", "toUnmodifiableList", "()Ljava/util/stream/Collector;", w2708, w2708},
  {"java/util/stream/IntStream", "boxed", "()Ljava/util/stream/Stream;", w2709, w2709},
  {"java/util/stream/IntStream", "count", "()J", w2710, w2710},
  {"java/util/stream/IntStream", "distinct", "()Ljava/util/stream/IntStream;", w2711, w2711},
  {"java/util/stream/IntStream", "filter", "(Ljava/util/function/IntPredicate;)Ljava/util/stream/IntStream;", w2712, w2712},
  {"java/util/stream/IntStream", "forEach", "(Ljava/util/function/IntConsumer;)V", w2713, w2713},
  {"java/util/stream/IntStream", "isParallel", "()Z", w2714, w2714},
  {"java/util/stream/IntStream", "limit", "(J)Ljava/util/stream/IntStream;", w2715, w2715},
  {"java/util/stream/IntStream", "map", "(Ljava/util/function/IntUnaryOperator;)Ljava/util/stream/IntStream;", w2716, w2716},
  {"java/util/stream/IntStream", "max", "()Ljava/util/OptionalInt;", w2717, w2717},
  {"java/util/stream/IntStream", "min", "()Ljava/util/OptionalInt;", w2718, w2718},
  {"java/util/stream/IntStream", "of", "([I)Ljava/util/stream/IntStream;", w2719, w2719},
  {"java/util/stream/IntStream", "parallel", "()Ljava/util/stream/BaseStream;", w2720, w2720},
  {"java/util/stream/IntStream", "parallel", "()Ljava/util/stream/IntStream;", w2721, w2721},
  {"java/util/stream/IntStream", "parallel", "()Ljava/util/stream/Stream;", w2722, w2722},
  {"java/util/stream/IntStream", "range", "(II)Ljava/util/stream/IntStream;", w2723, w2723},
  {"java/util/stream/IntStream", "rangeClosed", "(II)Ljava/util/stream/IntStream;", w2724, w2724},
  {"java/util/stream/IntStream", "sequential", "()Ljava/util/stream/BaseStream;", w2725, w2725},
  {"java/util/stream/IntStream", "sequential", "()Ljava/util/stream/IntStream;", w2726, w2726},
  {"java/util/stream/IntStream", "sequential", "()Ljava/util/stream/Stream;", w2727, w2727},
  {"java/util/stream/IntStream", "skip", "(J)Ljava/util/stream/IntStream;", w2728, w2728},
  {"java/util/stream/IntStream", "sorted", "()Ljava/util/stream/IntStream;", w2729, w2729},
  {"java/util/stream/IntStream", "sum", "()I", w2730, w2730},
  {"java/util/stream/IntStream", "toArray", "()[I", w2731, w2731},
  {"java/util/stream/IntStream", "unordered", "()Ljava/util/stream/Stream;", w2732, w2732},
  {"java/util/stream/Stream", "allMatch", "(Ljava/util/function/Predicate;)Z", w2733, w2733},
  {"java/util/stream/Stream", "anyMatch", "(Ljava/util/function/Predicate;)Z", w2734, w2734},
  {"java/util/stream/Stream", "collect", "(Ljava/util/stream/Collector;)Ljava/lang/Object;", w2735, w2735},
  {"java/util/stream/Stream", "count", "()J", w2736, w2736},
  {"java/util/stream/Stream", "distinct", "()Ljava/util/stream/Stream;", w2737, w2737},
  {"java/util/stream/Stream", "filter", "(Ljava/util/function/Predicate;)Ljava/util/stream/Stream;", w2738, w2738},
  {"java/util/stream/Stream", "findFirst", "()Ljava/util/Optional;", w2739, w2739},
  {"java/util/stream/Stream", "forEach", "(Ljava/util/function/Consumer;)V", w2740, w2740},
  {"java/util/stream/Stream", "isParallel", "()Z", w2741, w2741},
  {"java/util/stream/Stream", "limit", "(J)Ljava/util/stream/Stream;", w2742, w2742},
  {"java/util/stream/Stream", "map", "(Ljava/util/function/Function;)Ljava/util/stream/Stream;", w2743, w2743},
  {"java/util/stream/Stream", "mapToInt", "(Ljava/util/function/ToIntFunction;)Ljava/util/stream/IntStream;", w2744, w2744},
  {"java/util/stream/Stream", "mapToObj", "(Ljava/util/function/Function;)Ljava/util/stream/Stream;", w2745, w2745},
  {"java/util/stream/Stream", "noneMatch", "(Ljava/util/function/Predicate;)Z", w2746, w2746},
  {"java/util/stream/Stream", "of", "([Ljava/lang/Object;)Ljava/util/stream/Stream;", w2747, w2747},
  {"java/util/stream/Stream", "parallel", "()Ljava/util/stream/BaseStream;", w2748, w2748},
  {"java/util/stream/Stream", "parallel", "()Ljava/util/stream/Stream;", w2749, w2749},
  {"java/util/stream/Stream", "reduce", "(Ljava/lang/Object;Ljava/util/function/BinaryOperator;)Ljava/lang/Object;", w2750, w2750},
  {"java/util/stream/Stream", "reduce", "(Ljava/util/function/BinaryOperator;)Ljava/util/Optional;", w2751, w2751},
  {"java/util/stream/Stream", "sequential", "()Ljava/util/stream/BaseStream;", w2752, w2752},
  {"java/util/stream/Stream", "sequential", "()Ljava/util/stream/Stream;", w2753, w2753},
  {"java/util/stream/Stream", "skip", "(J)Ljava/util/stream/Stream;", w2754, w2754},
  {"java/util/stream/Stream", "sorted", "()Ljava/util/stream/Stream;", w2755, w2755},
  {"java/util/stream/Stream", "sorted", "(Ljava/util/Comparator;)Ljava/util/stream/Stream;", w2756, w2756},
  {"java/util/stream/Stream", "toArray", "()[Ljava/lang/Object;", w2757, w2757},
  {"java/util/stream/Stream", "toArray", "([Ljava/lang/Object;)[Ljava/lang/Object;", w2758, w2758},
  {"java/util/stream/Stream", "unordered", "()Ljava/util/stream/Stream;", w2759, w2759},
};

int32_t jc_dyn_builtin_invoke(const char *owner, const char *name, const char *desc, int32_t mode, JcDynBuiltinCall *c, int64_t *out) {
  int lo = 0, hi = (int)(sizeof(jc_dyn_builtins) / sizeof(jc_dyn_builtins[0])) - 1;
  while (lo <= hi) {
    int mid = (lo + hi) / 2;
    const JcDynBuiltinEntry *e = &jc_dyn_builtins[mid];
    int cmp = strcmp(owner, e->owner);
    if (cmp == 0) cmp = strcmp(name, e->name);
    if (cmp == 0) cmp = strcmp(desc, e->desc);
    if (cmp == 0) {
      int64_t (*fn)(JcDynBuiltinCall *) = mode ? e->virtual_fn : e->normal;
      if (!fn) fn = e->normal;
      if (!fn) return 0;
      if (out) *out = fn(c);
      return 1;
    }
    if (cmp < 0) hi = mid - 1; else lo = mid + 1;
  }
  return 0;
}

#ifndef JC_SECURITY_INTERNAL_H
#define JC_SECURITY_INTERNAL_H

#include "jc.h"
#include "jc_crypto_internal.h"

int64_t jc_sec_new_obj(const char *name);
void *jc_sec_method(int64_t obj, const char *iface, const char *name, const char *desc);
int64_t jc_sec_exception(const char *cls, const char *msg, int64_t cause);
void jc_sec_throw_new(const char *cls, const char *msg);
int jc_sec_invoke_callback(int64_t handler, int64_t *cbs, int n, int64_t *excOut);
int64_t jc_sec_codesource_new(int64_t url, int64_t certs, int64_t signers);
int64_t jc_sec_string_array(const char *const *vals, int n);
int64_t jc_sec_array_from_list(int64_t list, const char *array_class);
int32_t jc_sec_obj_equals(int64_t a, int64_t b);
int32_t jc_sec_perm_implies(int64_t p, int64_t other);


int64_t jc_krb_principal_getName(int64_t o);
void jc_krb_principal_init(int64_t o, int64_t nameStr, int32_t type);
int32_t jc_krb_ticket_isInitial(int64_t o);
void jc_subject_init(int64_t o);
void jc_subject_init_args(int64_t o, int32_t read_only, int64_t principals, int64_t pub, int64_t priv);
int64_t jc_sasl_authorizecb_getAuthorizedID(int64_t o);
int32_t jc_sasl_authorizecb_isAuthorized(int64_t o);
void jc_sasl_authorizecb_init(int64_t o, int64_t authn, int64_t authz);
void jc_gss_exc_init(int64_t o, int32_t major, int32_t minor, int64_t msg);
void jc_callback_name_init(int64_t o, int64_t prompt, int64_t default_name);
int64_t jc_callback_name_getName(int64_t o);
void jc_callback_password_init(int64_t o, int64_t prompt, int32_t echo);
int64_t jc_callback_password_get(int64_t o);
void jc_callback_textinput_init(int64_t o, int64_t prompt, int64_t default_text);
void jc_callback_textoutput_init(int64_t o, int32_t type, int64_t message);
void jc_callback_choice_init(int64_t o, int64_t prompt, int64_t choices, int32_t default_idx, int32_t multi);
void jc_callback_choice_setSelectedIndex(int64_t o, int32_t idx);
void jc_callback_choice_setSelected(int64_t o, int64_t arr);
void jc_callback_confirmation_init_num(int64_t o, int32_t msg_type, int32_t opt_type, int32_t default_opt);
void jc_callback_confirmation_init_prompt_num(int64_t o, int64_t prompt, int32_t msg_type, int32_t opt_type, int32_t default_opt);
void jc_callback_confirmation_init_arr(int64_t o, int64_t prompt, int32_t msg_type, int32_t opt_type, int64_t options, int32_t default_opt);
int64_t jc_callback_textinput_getPrompt(int64_t o);
int64_t jc_callback_textinput_getDefault(int64_t o);
int64_t jc_callback_name_getPrompt(int64_t o);
int64_t jc_callback_password_getPrompt(int64_t o);
int32_t jc_callback_password_isEchoOn(int64_t o);

#endif

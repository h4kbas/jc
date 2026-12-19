/* Legacy Java security runtime: SecurityManager, AccessController, Policy,
 * permissions, protection domains/code sources, JAAS subjects/callbacks and
 * LoginContext. SASL/Kerberos/GSS live in jc_sasl.c. */
#include "jc_security_internal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

/* --------------------------------------------------------------- helpers */

int64_t jc_sec_new_obj(const char *name) {
  jc_class *k = jc_class_for_name(name);
  if (k == NULL) return 0;
  return (int64_t)(intptr_t)jc_alloc(k);
}

int64_t jc_sec_exception(const char *cls, const char *msg, int64_t cause) {
  jc_class *k = jc_class_for_name(cls);
  if (k == NULL) k = jc_class_for_name("java/lang/RuntimeException");
  jc_object *o = (jc_object *)jc_alloc(k);
  if (cause != 0) jc_throwable_init_cause_only((int64_t)(intptr_t)o, cause);
  else jc_throwable_init((int64_t)(intptr_t)o, msg != NULL ? jc_cstr(msg) : 0);
  return (int64_t)(intptr_t)o;
}

void jc_sec_throw_new(const char *cls, const char *msg) {
  jc_throw(jc_sec_exception(cls, msg, 0));
}

void *jc_sec_method(int64_t obj, const char *iface, const char *name, const char *desc) {
  if (obj == 0) return NULL;
  jc_class *k = jc_class_of(obj);
  if (k == NULL) return NULL;
  void *fn = NULL;
  if (iface != NULL) {
    jc_class *ik = jc_class_for_name(iface);
    if (ik != NULL) fn = jc_itab_lookup_opt(k, ik, name, desc);
  }
  if (fn == NULL) fn = jc_reflect_method_fn(k, name, desc);
  return fn;
}

int32_t jc_sec_obj_equals(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (a == 0 || b == 0) return 0;
  void *fn = jc_sec_method(a, NULL, "equals", "(Ljava/lang/Object;)Z");
  if (fn != NULL) {
    int64_t args[2] = {a, b}, res = 0, exc = 0;
    if (jc_java_call_caught(fn, 2, args, 1, &res, &exc) == 0) return res != 0;
    if (exc != 0) jc_throw(exc);
  }
  return a == b;
}

int64_t jc_sec_array_from_list(int64_t list, const char *array_class) {
  jc_class *ak = jc_class_for_name(array_class);
  if (ak == NULL) return 0;
  int32_t n = list != 0 ? jc_list_size(list) : 0;
  jc_array *a = (jc_array *)jc_newarray(ak, n, 8);
  for (int32_t i = 0; i < n; i++) {
    *(int64_t *)(a->data + (size_t)i * 8) = jc_list_get(list, i);
  }
  return (int64_t)(intptr_t)a;
}

int64_t jc_sec_string_array(const char *const *vals, int n) {
  jc_class *ak = jc_class_for_name("[Ljava/lang/String;");
  if (ak == NULL) return 0;
  jc_array *a = (jc_array *)jc_newarray(ak, n, 8);
  for (int i = 0; i < n; i++) *(int64_t *)(a->data + (size_t)i * 8) = jc_cstr(vals[i]);
  return (int64_t)(intptr_t)a;
}

void jc_permcoll_init(int64_t o);
void jc_accesscontrolexception_init(int64_t o, int64_t msg, int64_t perm);

/* ------------------------------------------------------------ permissions */

typedef struct perm_state {
  int64_t name;
  int64_t actions;
  int32_t all;
  int32_t file;
} perm_state;

static perm_state *perm_of(int64_t o) {
  if (o == 0) jc_throw_null();
  perm_state *p = *(perm_state **)((char *)(intptr_t)o + 8);
  if (p == NULL) {
    p = (perm_state *)GC_MALLOC(sizeof(perm_state));
    p->name = jc_cstr("");
    p->actions = jc_cstr("");
    *(perm_state **)((char *)(intptr_t)o + 8) = p;
  }
  return p;
}

void jc_security_permission_init(int64_t o, int64_t name, int64_t actions) {
  if (o == 0) jc_throw_null();
  if (name == 0) jc_throw_class(jc_class_for_name("java/lang/NullPointerException"), "name can't be null");
  perm_state *p = (perm_state *)GC_MALLOC(sizeof(perm_state));
  p->name = name;
  p->actions = actions != 0 ? actions : jc_cstr("");
  *(perm_state **)((char *)(intptr_t)o + 8) = p;
}

void jc_security_basicpermission_init(int64_t o, int64_t name, int64_t actions) {
  jc_security_permission_init(o, name, actions);
}

void jc_security_filepermission_init(int64_t o, int64_t name, int64_t actions) {
  jc_security_permission_init(o, name, actions);
  perm_of(o)->file = 1;
}

void jc_security_allpermission_init(int64_t o) {
  if (o == 0) jc_throw_null();
  perm_state *p = (perm_state *)GC_MALLOC(sizeof(perm_state));
  p->name = jc_cstr("<all permissions>");
  p->actions = jc_cstr("<all actions>");
  p->all = 1;
  *(perm_state **)((char *)(intptr_t)o + 8) = p;
}

int64_t jc_security_allpermission_name(int64_t o) { (void)o; return jc_cstr("<all permissions>"); }
int64_t jc_security_allpermission_actions(int64_t o) { (void)o; return jc_cstr("<all actions>"); }
int32_t jc_security_allpermission_implies(int64_t o, int64_t other) { (void)o; return other != 0 ? 1 : 0; }

static int class_extends_name(jc_class *k, const char *name) {
  for (jc_class *c = k; c != NULL; c = c->super) {
    if (c->name != NULL && strcmp(c->name, name) == 0) return 1;
  }
  return 0;
}

static int action_subset(const char *have, const char *need) {
  /* both comma/space separated action lists; empty have implies empty need */
  if (need == NULL || need[0] == '\0') return 1;
  if (have == NULL || have[0] == '\0') return 0;
  const char *p = need;
  while (*p) {
    while (*p == ',' || *p == ' ' || *p == '\t') p++;
    if (!*p) break;
    const char *s = p;
    while (*p && *p != ',' && *p != ' ' && *p != '\t') p++;
    size_t n = (size_t)(p - s);
    int found = 0;
    const char *q = have;
    while (*q) {
      while (*q == ',' || *q == ' ' || *q == '\t') q++;
      if (!*q) break;
      const char *r = q;
      while (*q && *q != ',' && *q != ' ' && *q != '\t') q++;
      if ((size_t)(q - r) == n && strncasecmp(r, s, n) == 0) { found = 1; break; }
    }
    if (!found) return 0;
  }
  return 1;
}

static int32_t perm_implies_base(int64_t o, int64_t other) {
  if (o == 0 || other == 0) return 0;
  perm_state *p = perm_of(o);
  if (p->all) return 1;
  perm_state *q = perm_of(other);
  jc_class *pk = jc_class_of(o), *qk = jc_class_of(other);
  if (pk == NULL || qk == NULL) return 0;
  int is_basic = class_extends_name(pk, "java/security/BasicPermission");
  if (is_basic) {
    if (!class_extends_name(qk, "java/security/BasicPermission")) return 0;
    if (strcmp(pk->name, qk->name) != 0) return 0;
  } else {
    if (strcmp(pk->name, qk->name) != 0) return 0;
  }
  if (p->file || class_extends_name(pk, "java/io/FilePermission")) {
    /* file permission actions are checked below */
  }
  if (p->name == q->name) return action_subset(jc_utf8(p->actions), jc_utf8(q->actions));
  if (!p->file && !is_basic) return 0;
  const char *pn = jc_utf8(p->name), *qn = jc_utf8(q->name);
  if (pn == NULL || qn == NULL) return 0;
  if (strcmp(pn, "*") == 0) return 1;
  size_t pl = strlen(pn), ql = strlen(qn);
  size_t star = pl;
  if (star > 0 && pn[star - 1] == '*') star--;
  if (star < pl) {
    if (ql < pl - 1) return 0;
    if (strncmp(pn, qn, star) != 0) return 0;
    if (!action_subset(jc_utf8(p->actions), jc_utf8(q->actions))) return 0;
    return 1;
  }
  if (p->file && action_subset(jc_utf8(p->actions), jc_utf8(q->actions))) {
    /* crude recursive directory match: /dir/- implies /dir/sub/file */
    if (pl > 0 && pn[pl - 1] == '-' && ql >= pl && strncmp(pn, qn, pl - 1) == 0) return 1;
    if (pl > 0 && pn[pl - 1] == '/' && ql >= pl && strncmp(pn, qn, pl) == 0) return 1;
  }
  return 0;
}

static int32_t perm_dispatch_override(int64_t o, const char *name, const char *desc, int nargs, const int64_t *args, int *ok, int64_t *out) {
  if (o == 0) return 0;
  jc_class *k = jc_class_of(o);
  if (k == NULL || k->name == NULL) return 0;
  void *fn = jc_reflect_method_fn(k, name, desc);
  if (fn == NULL) return 0;
  int64_t exc = 0, res = 0;
  if (jc_java_call_caught(fn, nargs, args, 1, &res, &exc) != 0) {
    if (exc != 0) jc_throw(exc);
    return 0;
  }
  *ok = 1;
  if (out != NULL) *out = res;
  return 1;
}

int64_t jc_permission_getName(int64_t o) { return perm_of(o)->name; }
int64_t jc_permission_getActions(int64_t o) { return perm_of(o)->actions; }

int32_t jc_permission_implies_base(int64_t o, int64_t other) { return perm_implies_base(o, other); }

int32_t jc_permission_implies(int64_t o, int64_t other) {
  int ok = 0; int64_t out = 0;
  int64_t args[2] = {o, other};
  if (perm_dispatch_override(o, "implies", "(Ljava/security/Permission;)Z", 2, args, &ok, &out)) return out != 0;
  return perm_implies_base(o, other);
}

int32_t jc_sec_perm_implies(int64_t p, int64_t other) { return jc_permission_implies(p, other); }

int32_t jc_permission_equals_base(int64_t o, int64_t other) {
  if (o == other) return 1;
  if (o == 0 || other == 0) return 0;
  jc_class *pk = jc_class_of(o), *qk = jc_class_of(other);
  if (pk == NULL || qk == NULL || strcmp(pk->name, qk->name) != 0) return 0;
  perm_state *p = perm_of(o), *q = perm_of(other);
  if (!jc_str_equals(p->name, q->name)) return 0;
  if (class_extends_name(pk, "java/security/BasicPermission") || p->all) return 1;
  return jc_str_equals(p->actions, q->actions);
}

int32_t jc_permission_equals(int64_t o, int64_t other) {
  int ok = 0; int64_t out = 0;
  int64_t args[2] = {o, other};
  if (perm_dispatch_override(o, "equals", "(Ljava/lang/Object;)Z", 2, args, &ok, &out)) return out != 0;
  return jc_permission_equals_base(o, other);
}

int32_t jc_permission_hashCode_base(int64_t o) {
  if (o == 0) jc_throw_null();
  return jc_str_hashCode(perm_of(o)->name);
}

int32_t jc_permission_hashCode(int64_t o) {
  int ok = 0; int64_t out = 0;
  int64_t args[1] = {o};
  if (perm_dispatch_override(o, "hashCode", "()I", 1, args, &ok, &out)) return (int32_t)out;
  return jc_permission_hashCode_base(o);
}

int64_t jc_permission_toString_base(int64_t o) {
  if (o == 0) jc_throw_null();
  perm_state *p = perm_of(o);
  int64_t sb = jc_sb_new();
  jc_sb_append_char(sb, '(');
  jc_class *k = jc_class_of(o);
  const char *cls = k && k->name ? k->name : "?";
  const char *dot = strrchr(cls, '/');
  if (dot) cls = dot + 1;
  jc_sb_append_char(sb, '"');
  jc_sb_append_str(sb, jc_cstr(cls));
  jc_sb_append_char(sb, '"');
  jc_sb_append_char(sb, ' ');
  jc_sb_append_char(sb, '"');
  jc_sb_append_str(sb, p->name);
  jc_sb_append_char(sb, '"');
  if (p->actions != 0 && jc_str_length(p->actions) > 0) {
    jc_sb_append_char(sb, ' ');
    jc_sb_append_char(sb, '"');
    jc_sb_append_str(sb, p->actions);
    jc_sb_append_char(sb, '"');
  }
  jc_sb_append_char(sb, ')');
  return jc_sb_to_string(sb);
}

int64_t jc_permission_toString(int64_t o) {
  int ok = 0; int64_t out = 0;
  int64_t args[1] = {o};
  if (perm_dispatch_override(o, "toString", "()Ljava/lang/String;", 1, args, &ok, &out)) return out;
  return jc_permission_toString_base(o);
}

int64_t jc_permission_newCollection(int64_t o) {
  (void)o;
  int64_t pc = jc_sec_new_obj("java/security/Permissions");
  jc_permcoll_init(pc);
  return pc;
}

void jc_permission_checkGuard(int64_t o, int64_t guard) {
  if (guard == 0) return;
  void *fn = jc_sec_method(guard, "java/security/Guard", "checkGuard", "(Ljava/lang/Object;)V");
  if (fn == NULL) return;
  int64_t args[2] = {guard, o}, exc = 0, dummy = 0;
  if (jc_java_call_caught(fn, 2, args, 0, &dummy, &exc) != 0 && exc != 0) jc_throw(exc);
}

/* --------------------------------------------------- permission collection */

typedef struct permcoll_state {
  int64_t list;
  int32_t read_only;
  int32_t kind;
} permcoll_state;

static permcoll_state *permcoll_of(int64_t o) {
  if (o == 0) jc_throw_null();
  permcoll_state *s = *(permcoll_state **)((char *)(intptr_t)o + 8);
  if (s == NULL) {
    s = (permcoll_state *)GC_MALLOC(sizeof(permcoll_state));
    *(permcoll_state **)((char *)(intptr_t)o + 8) = s;
  }
  if (s->list == 0) {
    s->list = jc_sec_new_obj("java/util/ArrayList");
    jc_list_init(s->list);
  }
  return s;
}

void jc_permcoll_init(int64_t o) {
  if (o == 0) jc_throw_null();
  permcoll_state *s = (permcoll_state *)GC_MALLOC(sizeof(permcoll_state));
  *(permcoll_state **)((char *)(intptr_t)o + 8) = s;
  s->list = jc_sec_new_obj("java/util/ArrayList");
  jc_list_init(s->list);
}

void jc_permissions_init(int64_t o) { jc_permcoll_init(o); permcoll_of(o)->kind = 1; }

static void permcoll_add_base_raw(int64_t o, int64_t perm) {
  if (o == 0 || perm == 0) jc_throw_null();
  permcoll_state *s = permcoll_of(o);
  if (s->read_only) jc_sec_throw_new("java/lang/SecurityException", "attempt to add a Permission to a readonly PermissionCollection");
  jc_list_add(s->list, perm);
}

void jc_permcoll_add_base(int64_t o, int64_t perm) { permcoll_add_base_raw(o, perm); }

void jc_permcoll_add(int64_t o, int64_t perm) {
  int ok = 0; int64_t out = 0;
  int64_t args[2] = {o, perm};
  if (perm_dispatch_override(o, "add", "(Ljava/security/Permission;)V", 2, args, &ok, &out)) return;
  permcoll_add_base_raw(o, perm);
}

int32_t jc_permissions_add(int64_t o, int64_t perm) {
  int ok = 0; int64_t out = 0;
  int64_t args[2] = {o, perm};
  jc_class *k = jc_class_of(o);
  if (k != NULL && jc_reflect_method_fn(k, "add", "(Ljava/security/Permission;)Z") != NULL) {
    if (perm_dispatch_override(o, "add", "(Ljava/security/Permission;)Z", 2, args, &ok, &out)) return out != 0;
  }
  permcoll_add_base_raw(o, perm);
  return 1;
}

static int32_t permcoll_implies_raw(int64_t o, int64_t perm) {
  if (o == 0 || perm == 0) return 0;
  permcoll_state *s = permcoll_of(o);
  int32_t n = jc_list_size(s->list);
  for (int32_t i = 0; i < n; i++) {
    int64_t item = jc_list_get(s->list, i);
    if (jc_permission_implies(item, perm)) return 1;
  }
  return 0;
}

int32_t jc_permcoll_implies_base(int64_t o, int64_t perm) { return permcoll_implies_raw(o, perm); }

int32_t jc_permcoll_implies(int64_t o, int64_t perm) {
  int ok = 0; int64_t out = 0;
  int64_t args[2] = {o, perm};
  if (perm_dispatch_override(o, "implies", "(Ljava/security/Permission;)Z", 2, args, &ok, &out)) return out != 0;
  return permcoll_implies_raw(o, perm);
}

int32_t jc_permissions_implies(int64_t o, int64_t perm) {
  int ok = 0; int64_t out = 0;
  int64_t args[2] = {o, perm};
  jc_class *k = jc_class_of(o);
  if (k != NULL && jc_reflect_method_fn(k, "implies", "(Ljava/security/Permission;)Z") != NULL) {
    if (perm_dispatch_override(o, "implies", "(Ljava/security/Permission;)Z", 2, args, &ok, &out)) return out != 0;
  }
  return permcoll_implies_raw(o, perm);
}

int32_t jc_sec_permcoll_implies(int64_t o, int64_t perm) {
  if (o == 0) return 0;
  jc_class *k = jc_class_of(o);
  if (k != NULL && k->name != NULL && strcmp(k->name, "java/security/Permissions") == 0)
    return jc_permissions_implies(o, perm);
  return jc_permcoll_implies(o, perm);
}

static int64_t permcoll_elements_raw(int64_t o) {
  permcoll_state *s = permcoll_of(o);
  int64_t copy = jc_sec_new_obj("java/util/ArrayList");
  jc_list_init(copy);
  int32_t n = jc_list_size(s->list);
  for (int32_t i = 0; i < n; i++) jc_list_add(copy, jc_list_get(s->list, i));
  int64_t en = jc_sec_new_obj("jc/EntryEnum");
  if (en != 0) {
    *(int64_t *)((char *)(intptr_t)en + 8) = copy;
    *(int32_t *)((char *)(intptr_t)en + 16) = 0;
    return en;
  }
  return copy;
}

int64_t jc_permcoll_elements_base(int64_t o) { return permcoll_elements_raw(o); }

int64_t jc_permcoll_elements(int64_t o) {
  int ok = 0; int64_t out = 0;
  int64_t args[1] = {o};
  if (perm_dispatch_override(o, "elements", "()Ljava/util/Enumeration;", 1, args, &ok, &out)) return out;
  return permcoll_elements_raw(o);
}

int64_t jc_permissions_elements(int64_t o) {
  int ok = 0; int64_t out = 0;
  int64_t args[1] = {o};
  jc_class *k = jc_class_of(o);
  if (k != NULL && jc_reflect_method_fn(k, "elements", "()Ljava/util/Enumeration;") != NULL) {
    if (perm_dispatch_override(o, "elements", "()Ljava/util/Enumeration;", 1, args, &ok, &out)) return out;
  }
  return permcoll_elements_raw(o);
}

void jc_permcoll_setReadOnly_base(int64_t o) { permcoll_of(o)->read_only = 1; }
void jc_permcoll_setReadOnly(int64_t o) {
  int ok = 0; int64_t out = 0; int64_t args[1] = {o};
  if (perm_dispatch_override(o, "setReadOnly", "()V", 1, args, &ok, &out)) return;
  jc_permcoll_setReadOnly_base(o);
}
void jc_permissions_setReadOnly(int64_t o) { jc_permcoll_setReadOnly_base(o); }
int32_t jc_permcoll_isReadOnly_base(int64_t o) { return permcoll_of(o)->read_only != 0; }
int32_t jc_permcoll_isReadOnly(int64_t o) {
  int ok = 0; int64_t out = 0; int64_t args[1] = {o};
  if (perm_dispatch_override(o, "isReadOnly", "()Z", 1, args, &ok, &out)) return out != 0;
  return jc_permcoll_isReadOnly_base(o);
}
int32_t jc_permissions_isReadOnly(int64_t o) { return jc_permcoll_isReadOnly_base(o); }

void jc_permcoll_checkGuard(int64_t o, int64_t guard) {
  if (guard == 0) return;
  void *fn = jc_sec_method(guard, "java/security/Guard", "checkGuard", "(Ljava/lang/Object;)V");
  if (fn == NULL) return;
  int64_t args[2] = {guard, o}, exc = 0, dummy = 0;
  if (jc_java_call_caught(fn, 2, args, 0, &dummy, &exc) != 0 && exc != 0) jc_throw(exc);
}

/* ----------------------------------------------------- CodeSource / domain */

typedef struct cs_state {
  int64_t location;
  int64_t certs;
  int64_t signers;
} cs_state;

typedef struct pd_state {
  int64_t code_source;
  int64_t permissions;
  int64_t loader;
  int64_t principals;
  int32_t static_permissions;
  int32_t explicit_domain;
} pd_state;

typedef struct signer_state {
  int64_t cert_path;
  int64_t timestamp;
} signer_state;

static cs_state *cs_of(int64_t o) {
  if (o == 0) jc_throw_null();
  cs_state *s = *(cs_state **)((char *)(intptr_t)o + 8);
  if (s == NULL) {
    s = (cs_state *)GC_MALLOC(sizeof(cs_state));
    *(cs_state **)((char *)(intptr_t)o + 8) = s;
  }
  return s;
}

static pd_state *domain_of(int64_t o) {
  if (o == 0) jc_throw_null();
  pd_state *s = *(pd_state **)((char *)(intptr_t)o + 8);
  if (s == NULL) {
    s = (pd_state *)GC_MALLOC(sizeof(pd_state));
    *(pd_state **)((char *)(intptr_t)o + 8) = s;
  }
  return s;
}

int64_t jc_sec_codesource_new(int64_t url, int64_t certs, int64_t signers) {
  int64_t o = jc_sec_new_obj("java/security/CodeSource");
  cs_state *s = cs_of(o);
  s->location = url;
  s->certs = certs;
  s->signers = signers;
  return o;
}

void jc_codesource_init_url_certs(int64_t o, int64_t url, int64_t certs) {
  cs_state *s = (cs_state *)GC_MALLOC(sizeof(cs_state));
  s->location = url; s->certs = certs; s->signers = 0;
  *(cs_state **)((char *)(intptr_t)o + 8) = s;
}
void jc_codesource_init_url_signers(int64_t o, int64_t url, int64_t signers) {
  cs_state *s = (cs_state *)GC_MALLOC(sizeof(cs_state));
  s->location = url; s->signers = signers; s->certs = 0;
  *(cs_state **)((char *)(intptr_t)o + 8) = s;
}
void jc_codesource_init_url_certs_signers(int64_t o, int64_t url, int64_t certs, int64_t signers) {
  cs_state *s = (cs_state *)GC_MALLOC(sizeof(cs_state));
  s->location = url; s->certs = certs; s->signers = signers;
  *(cs_state **)((char *)(intptr_t)o + 8) = s;
}
int64_t jc_codesource_getLocation(int64_t o) { return cs_of(o)->location; }

static int64_t clone_ref_array(int64_t arr, const char *arr_class) {
  if (arr == 0) return 0;
  jc_array *src = (jc_array *)(intptr_t)arr;
  jc_class *ak = jc_class_for_name(arr_class);
  if (ak == NULL) return 0;
  jc_array *a = (jc_array *)jc_newarray(ak, src->length, 8);
  if (src->length > 0) memcpy(a->data, src->data, (size_t)src->length * 8);
  return (int64_t)(intptr_t)a;
}

int64_t jc_codesource_getCertificates(int64_t o) {
  return clone_ref_array(cs_of(o)->certs, "[Ljava/security/cert/Certificate;");
}
int64_t jc_codesource_getCodeSigners(int64_t o) {
  return clone_ref_array(cs_of(o)->signers, "[Ljava/security/CodeSigner;");
}

static int arrays_equal(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (a == 0 || b == 0) return 0;
  jc_array *x = (jc_array *)(intptr_t)a, *y = (jc_array *)(intptr_t)b;
  if (x->length != y->length) return 0;
  for (int32_t i = 0; i < x->length; i++) {
    int64_t xv = *(int64_t *)(x->data + (size_t)i * 8);
    int64_t yv = *(int64_t *)(y->data + (size_t)i * 8);
    if (xv == yv) continue;
    if (xv == 0 || yv == 0) return 0;
    if (!jc_sec_obj_equals(xv, yv)) return 0;
  }
  return 1;
}

int32_t jc_codesource_equals(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (a == 0 || b == 0) return 0;
  jc_class *ak = jc_class_of(a), *bk = jc_class_of(b);
  if (ak == NULL || bk == NULL || strcmp(ak->name, bk->name) != 0) return 0;
  cs_state *x = cs_of(a), *y = cs_of(b);
  if ((x->location == 0) != (y->location == 0)) return 0;
  if (x->location != 0 && !jc_str_equals(jc_url_toString(x->location), jc_url_toString(y->location))) return 0;
  return arrays_equal(x->certs, y->certs) && arrays_equal(x->signers, y->signers);
}

int32_t jc_codesource_hashCode(int64_t o) {
  cs_state *s = cs_of(o);
  int32_t h = 0;
  if (s->location != 0) h = jc_str_hashCode(jc_url_toString(s->location));
  if (s->certs != 0) h ^= ((jc_array *)(intptr_t)s->certs)->length * 31;
  return h;
}

int64_t jc_codesource_toString(int64_t o) {
  cs_state *s = cs_of(o);
  int64_t sb = jc_sb_new();
  jc_sb_append_char(sb, '(');
  if (s->location != 0) {
    jc_sb_append_char(sb, ' ');
    jc_sb_append_str(sb, jc_url_toString(s->location));
    jc_sb_append_char(sb, ' ');
  }
  jc_sb_append_char(sb, ')');
  return jc_sb_to_string(sb);
}

int32_t jc_codesource_implies(int64_t o, int64_t perm) {
  (void)o;
  if (perm == 0) jc_throw_null();
  return 0;
}
int32_t jc_codesource_implies_cs(int64_t o, int64_t other) {
  if (other == 0) jc_throw_null();
  return jc_codesource_equals(o, other);
}

void jc_codesigner_init(int64_t o, int64_t cert_path, int64_t timestamp) {
  signer_state *s = (signer_state *)GC_MALLOC(sizeof(signer_state));
  s->cert_path = cert_path; s->timestamp = timestamp;
  *(signer_state **)((char *)(intptr_t)o + 8) = s;
}
static signer_state *signer_of(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(signer_state **)((char *)(intptr_t)o + 8);
}
int64_t jc_codesigner_getCertPath(int64_t o) { return signer_of(o)->cert_path; }
int64_t jc_codesigner_getTimestamp(int64_t o) { return signer_of(o)->timestamp; }
int32_t jc_codesigner_equals(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (a == 0 || b == 0) return 0;
  signer_state *x = signer_of(a), *y = signer_of(b);
  return x->cert_path == y->cert_path && x->timestamp == y->timestamp;
}
int32_t jc_codesigner_hashCode(int64_t o) {
  signer_state *s = signer_of(o);
  return (int32_t)((uintptr_t)s->cert_path ^ ((uintptr_t)s->timestamp >> 4));
}
int64_t jc_codesigner_toString(int64_t o) {
  (void)o;
  return jc_cstr("CodeSigner[CertificatePath: , Timestamp: null]");
}

/* Tool classes are only used as state holders for SecurityManager/Policy. */
typedef struct sm_state { int32_t deprecated; } sm_state;
typedef struct policy_state { int64_t type; int64_t params; int32_t builtin_default; } policy_state;

void jc_securitymanager_init(int64_t o) {
  if (o == 0) jc_throw_null();
  sm_state *s = (sm_state *)GC_MALLOC(sizeof(sm_state));
  s->deprecated = 1;
  *(sm_state **)((char *)(intptr_t)o + 8) = s;
}

static int64_t g_security_manager = 0;
static int64_t g_policy = 0;
static int64_t g_default_policy = 0;
static int32_t g_policy_explicit = 0;
static JC_THREAD_LOCAL int64_t g_current_acc = 0;
static JC_THREAD_LOCAL int64_t g_current_subject = 0;

/* Forward declarations for policy checks used by SM/AC. */
static int32_t sec_policy_implies_domain(int64_t policy, int64_t domain, int64_t perm);
static void sec_check_policy_for_perm(int64_t perm, int64_t acc);

int64_t jc_system_getSecurityManager(void) { return g_security_manager; }

static void sec_sm_dispatch_check(int64_t sm, int64_t perm);

void jc_system_setSecurityManager(int64_t sm) {
  if (g_security_manager != 0 && g_security_manager != sm) {
    int64_t p = jc_sec_new_obj("java/lang/RuntimePermission");
    jc_security_basicpermission_init(p, jc_cstr("setSecurityManager"), 0);
    sec_sm_dispatch_check(g_security_manager, p);
  }
  g_security_manager = sm;
}

/* ------------------------------------------------------------ Policy */

void jc_policy_init(int64_t o) {
  if (o == 0) jc_throw_null();
  policy_state *s = (policy_state *)GC_MALLOC(sizeof(policy_state));
  s->type = jc_cstr("JavaPolicy");
  *(policy_state **)((char *)(intptr_t)o + 8) = s;
}
void jc_policy_init_params(int64_t o, int64_t params) {
  jc_policy_init(o);
  policy_state *s = *(policy_state **)((char *)(intptr_t)o + 8);
  s->params = params;
}
static policy_state *policy_state_of(int64_t o) {
  if (o == 0) jc_throw_null();
  policy_state *s = *(policy_state **)((char *)(intptr_t)o + 8);
  if (s == NULL) {
    s = (policy_state *)GC_MALLOC(sizeof(policy_state));
    s->type = jc_cstr("JavaPolicy");
    *(policy_state **)((char *)(intptr_t)o + 8) = s;
  }
  return s;
}
int64_t jc_policy_getPolicy(void) {
  if (g_policy == 0) {
    if (g_default_policy == 0) {
      g_default_policy = jc_sec_new_obj("java/security/Policy");
      jc_policy_init(g_default_policy);
      policy_state_of(g_default_policy)->builtin_default = 1;
    }
    return g_default_policy;
  }
  return g_policy;
}
void jc_policy_setPolicy(int64_t p) {
  if (p == 0) { g_policy = 0; g_policy_explicit = 0; return; }
  g_policy = p;
  g_policy_explicit = 1;
  policy_state_of(p);
}
int64_t jc_policy_getInstance(int64_t type, int64_t params) {
  (void)type; (void)params;
  int64_t p = jc_sec_new_obj("java/security/Policy");
  jc_policy_init_params(p, params);
  return p;
}
int64_t jc_policy_getType(int64_t o) { return policy_state_of(o)->type; }
int64_t jc_policy_getParameters(int64_t o) { return policy_state_of(o)->params; }
int64_t jc_policy_getProvider(int64_t o) { (void)o; return jc_provider_named("SUN"); }
void jc_policy_refresh_base(int64_t o) { (void)o; }
void jc_policy_refresh(int64_t o) {
  int ok = 0; int64_t out = 0; int64_t args[1] = {o};
  if (perm_dispatch_override(o, "refresh", "()V", 1, args, &ok, &out)) return;
  jc_policy_refresh_base(o);
}

static int32_t policy_get_permcoll_implies(int64_t coll, int64_t perm) {
  if (coll == 0) return 0;
  return jc_sec_permcoll_implies(coll, perm);
}

int64_t jc_policy_getPermissions_cs_base(int64_t o, int64_t cs) {
  (void)cs;
  if (policy_state_of(o)->builtin_default) {
    int64_t ps = jc_sec_new_obj("java/security/Permissions");
    jc_permissions_init(ps);
    int64_t all = jc_sec_new_obj("java/security/AllPermission");
    jc_security_allpermission_init(all);
    jc_permissions_add(ps, all);
    return ps;
  }
  int64_t ps = jc_sec_new_obj("java/security/Permissions");
  jc_permissions_init(ps);
  return ps;
}

int64_t jc_policy_getPermissions_cs(int64_t o, int64_t cs) {
  int ok = 0; int64_t out = 0;
  int64_t args[2] = {o, cs};
  jc_class *k = jc_class_of(o);
  if (k != NULL && jc_reflect_method_fn(k, "getPermissions", "(Ljava/security/CodeSource;)Ljava/security/PermissionCollection;") != NULL) {
    if (perm_dispatch_override(o, "getPermissions", "(Ljava/security/CodeSource;)Ljava/security/PermissionCollection;", 2, args, &ok, &out)) return out;
  }
  return jc_policy_getPermissions_cs_base(o, cs);
}

int64_t jc_policy_getPermissions_pd_base(int64_t o, int64_t domain) {
  int64_t cs = domain != 0 ? domain_of(domain)->code_source : 0;
  return jc_policy_getPermissions_cs(o, cs);
}

int64_t jc_policy_getPermissions_pd(int64_t o, int64_t domain) {
  int ok = 0; int64_t out = 0;
  int64_t args[2] = {o, domain};
  jc_class *k = jc_class_of(o);
  if (k != NULL && jc_reflect_method_fn(k, "getPermissions", "(Ljava/security/ProtectionDomain;)Ljava/security/PermissionCollection;") != NULL) {
    if (perm_dispatch_override(o, "getPermissions", "(Ljava/security/ProtectionDomain;)Ljava/security/PermissionCollection;", 2, args, &ok, &out)) return out;
  }
  return jc_policy_getPermissions_pd_base(o, domain);
}

int32_t jc_policy_implies_base(int64_t o, int64_t domain, int64_t perm) {
  if (perm == 0) jc_throw_null();
  if (policy_state_of(o)->builtin_default) return 1;
  int64_t coll = jc_policy_getPermissions_pd(o, domain);
  return policy_get_permcoll_implies(coll, perm);
}

int32_t jc_policy_implies(int64_t o, int64_t domain, int64_t perm) {
  int ok = 0; int64_t out = 0;
  int64_t args[3] = {o, domain, perm};
  jc_class *k = jc_class_of(o);
  if (k != NULL && jc_reflect_method_fn(k, "implies", "(Ljava/security/ProtectionDomain;Ljava/security/Permission;)Z") != NULL) {
    if (perm_dispatch_override(o, "implies", "(Ljava/security/ProtectionDomain;Ljava/security/Permission;)Z", 3, args, &ok, &out)) return out != 0;
  }
  return jc_policy_implies_base(o, domain, perm);
}

static int32_t sec_policy_implies_domain(int64_t policy, int64_t domain, int64_t perm) {
  if (policy == 0) return 1;
  return jc_policy_implies(policy, domain, perm);
}

/* Default class-free system ProtectionDomain used for AccessController checks. */
static int64_t sec_default_domain_obj = 0;
static int64_t sec_default_domain(void) {
  if (sec_default_domain_obj == 0) {
    sec_default_domain_obj = jc_sec_new_obj("java/security/ProtectionDomain");
    pd_state *s = domain_of(sec_default_domain_obj);
    s->explicit_domain = 0;
  }
  return sec_default_domain_obj;
}

/* ProtectionDomain implementation */
void jc_domain_init(int64_t o, int64_t cs, int64_t perms) {
  pd_state *s = (pd_state *)GC_MALLOC(sizeof(pd_state));
  s->code_source = cs;
  s->permissions = perms;
  s->static_permissions = 0;
  s->explicit_domain = 1;
  *(pd_state **)((char *)(intptr_t)o + 8) = s;
}
void jc_domain_init_full(int64_t o, int64_t cs, int64_t perms, int64_t loader, int64_t principals, int32_t static_perms) {
  pd_state *s = (pd_state *)GC_MALLOC(sizeof(pd_state));
  s->code_source = cs;
  s->permissions = perms;
  s->loader = loader;
  s->principals = principals;
  s->static_permissions = static_perms;
  s->explicit_domain = 1;
  *(pd_state **)((char *)(intptr_t)o + 8) = s;
}
int64_t jc_domain_getCodeSource(int64_t o) { return domain_of(o)->code_source; }
int64_t jc_domain_getClassLoader(int64_t o) { return domain_of(o)->loader; }
int64_t jc_domain_getPermissions(int64_t o) { return domain_of(o)->permissions; }
int64_t jc_domain_getPrincipals(int64_t o) {
  pd_state *s = domain_of(o);
  if (s->principals != 0) return s->principals;
  jc_class *ak = jc_class_for_name("[Ljava/security/Principal;");
  if (ak == NULL) return 0;
  return (int64_t)(intptr_t)jc_newarray(ak, 0, 8);
}
int32_t jc_domain_implies(int64_t o, int64_t perm) {
  if (perm == 0) jc_throw_null();
  pd_state *s = domain_of(o);
  if (s->explicit_domain) {
    if (s->permissions == 0) return 0;
    return jc_sec_permcoll_implies(s->permissions, perm);
  }
  if (g_policy != 0 && g_policy_explicit) return jc_policy_implies(g_policy, o, perm);
  return 1;
}
int32_t jc_domain_staticPermissionsOnly(int64_t o) { return domain_of(o)->static_permissions != 0; }
int64_t jc_domain_toString(int64_t o) {
  pd_state *s = domain_of(o);
  int64_t sb = jc_sb_new();
  jc_sb_append_str(sb, jc_cstr("ProtectionDomain ("));
  if (s->code_source != 0) jc_sb_append_str(sb, jc_codesource_toString(s->code_source));
  jc_sb_append_char(sb, ')');
  return jc_sb_to_string(sb);
}

typedef struct class_pd_entry { jc_class *cls; int64_t domain; struct class_pd_entry *next; } class_pd_entry;
static class_pd_entry *g_class_domains = NULL;

static int64_t sec_class_domain(jc_class *cls) {
  for (class_pd_entry *e = g_class_domains; e != NULL; e = e->next)
    if (e->cls == cls) return e->domain;
  int64_t cs = jc_sign_class_code_source(cls);
  int64_t d = jc_sec_new_obj("java/security/ProtectionDomain");
  pd_state *s = domain_of(d);
  s->code_source = cs;
  s->explicit_domain = 0;
  class_pd_entry *e = (class_pd_entry *)GC_MALLOC(sizeof(class_pd_entry));
  e->cls = cls; e->domain = d; e->next = g_class_domains; g_class_domains = e;
  return d;
}

int64_t jc_class_getProtectionDomain(int64_t cls) {
  if (cls == 0) jc_throw_null();
  return sec_class_domain((jc_class *)(intptr_t)cls);
}
int64_t jc_domain_getProtectionDomain_static(int64_t cls) {
  if (cls == 0) jc_throw_null();
  return sec_class_domain((jc_class *)(intptr_t)cls);
}

/* ------------------------------------------------- AccessControlContext */

typedef struct acc_state { int64_t domains; int32_t count; int32_t has_domains; } acc_state;
static acc_state *acc_of(int64_t o) {
  if (o == 0) jc_throw_null();
  acc_state *s = *(acc_state **)((char *)(intptr_t)o + 8);
  if (s == NULL) {
    s = (acc_state *)GC_MALLOC(sizeof(acc_state));
    *(acc_state **)((char *)(intptr_t)o + 8) = s;
  }
  return s;
}
void jc_acc_init(int64_t o) {
  acc_state *s = (acc_state *)GC_MALLOC(sizeof(acc_state));
  *(acc_state **)((char *)(intptr_t)o + 8) = s;
}
static void acc_set_domains(int64_t o, int64_t arr) {
  acc_state *s = acc_of(o);
  s->domains = arr;
  s->has_domains = 1;
  s->count = arr != 0 ? ((jc_array *)(intptr_t)arr)->length : 0;
}
void jc_acc_init_domains(int64_t o, int64_t arr) { jc_acc_init(o); acc_set_domains(o, arr); }
void jc_acc_init_domains_parent(int64_t o, int64_t arr, int64_t parent) {
  jc_acc_init(o);
  if (arr != 0) acc_set_domains(o, arr);
  else if (parent != 0) {
    acc_state *p = acc_of(parent);
    acc_of(o)->domains = p->domains;
    acc_of(o)->count = p->count;
    acc_of(o)->has_domains = p->has_domains;
  }
}
int64_t jc_access_getContext(void) {
  if (g_current_acc != 0) return g_current_acc;
  int64_t o = jc_sec_new_obj("java/security/AccessControlContext");
  jc_acc_init(o);
  return o;
}

static void sec_check_domains(int64_t domains, int32_t count, int64_t perm) {
  if (g_policy == 0 || !g_policy_explicit) return;
  int32_t checked = 0;
  if (domains != 0 && count > 0) {
    jc_array *a = (jc_array *)(intptr_t)domains;
    for (int32_t i = 0; i < a->length; i++) {
      int64_t d = *(int64_t *)(a->data + (size_t)i * 8);
      if (d == 0) continue;
      checked++;
      if (!sec_policy_implies_domain(g_policy, d, perm)) {
        int64_t ex = jc_sec_new_obj("java/security/AccessControlException");
        jc_accesscontrolexception_init(ex, jc_cstr("access denied"), perm);
        jc_throw(ex);
      }
    }
  }
  if (checked == 0) {
    if (!sec_policy_implies_domain(g_policy, sec_default_domain(), perm)) {
      int64_t ex = jc_sec_new_obj("java/security/AccessControlException");
      jc_accesscontrolexception_init(ex, jc_cstr("access denied"), perm);
      jc_throw(ex);
    }
  }
}

static void sec_check_policy_for_perm(int64_t perm, int64_t acc) {
  if (perm == 0) jc_throw_null();
  if (g_policy == 0 || !g_policy_explicit) return;
  int64_t domains = 0; int32_t count = 0;
  if (acc != 0) {
    acc_state *s = acc_of(acc);
    domains = s->domains; count = s->count;
  } else if (g_current_acc != 0) {
    acc_state *s = acc_of(g_current_acc);
    domains = s->domains; count = s->count;
  }
  sec_check_domains(domains, count, perm);
}

void jc_access_checkPermission(int64_t perm) { sec_check_policy_for_perm(perm, 0); }
void jc_access_checkPermission_ctx(int64_t perm, int64_t acc) { sec_check_policy_for_perm(perm, acc); }
void jc_acc_checkPermission(int64_t o, int64_t perm) { sec_check_policy_for_perm(perm, o); }

void jc_accesscontrolexception_init(int64_t o, int64_t msg, int64_t perm) {
  jc_throwable_init(o, msg);
  *(int64_t *)((char *)(intptr_t)o + 40) = perm;
}
int64_t jc_accesscontrolexception_getPermission(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(int64_t *)((char *)(intptr_t)o + 40);
}

/* -------------------------------------------------------- SecurityManager */

static int is_exception_action(int64_t action) {
  jc_class *ek = jc_class_for_name("java/security/PrivilegedExceptionAction");
  if (ek == NULL || action == 0) return 0;
  return jc_instanceof(action, ek) != 0;
}

static int64_t action_run_fn(int64_t action) {
  void *fn = jc_sec_method(action, "java/security/PrivilegedAction", "run", "()Ljava/lang/Object;");
  if (fn == NULL) fn = jc_sec_method(action, "java/security/PrivilegedExceptionAction", "run", "()Ljava/lang/Object;");
  return (int64_t)(intptr_t)fn;
}

static int64_t wrap_privileged_exception(int64_t exc) {
  jc_class *rt = jc_class_for_name("java/lang/RuntimeException");
  jc_class *err = jc_class_for_name("java/lang/Error");
  if ((rt != NULL && jc_instanceof(exc, rt)) || (err != NULL && jc_instanceof(exc, err))) return exc;
  int64_t pae = jc_sec_new_obj("java/security/PrivilegedActionException");
  jc_throwable_init_cause_only(pae, exc);
  return pae;
}

int64_t jc_access_doPrivileged3(int64_t action, int64_t ctx, int64_t perms) {
  (void)perms;
  return jc_access_doPrivileged2(action, ctx);
}
int64_t jc_access_doPrivileged(int64_t action) { return jc_access_doPrivileged2(action, 0); }
int64_t jc_access_doPrivileged2(int64_t action, int64_t ctx) {
  if (action == 0) jc_throw_null();
  int64_t fn = action_run_fn(action);
  if (fn == 0) jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"), "not a privileged action");
  int64_t prev = g_current_acc;
  if (ctx != 0) g_current_acc = ctx;
  int64_t args[1] = {action}, res = 0, exc = 0;
  int rc = jc_java_call_caught((void *)(intptr_t)fn, 1, args, 1, &res, &exc);
  g_current_acc = prev;
  if (rc != 0) {
    if (exc == 0) return 0;
    if (is_exception_action(action)) exc = wrap_privileged_exception(exc);
    jc_throw(exc);
  }
  return res;
}

/* SecurityManager base methods and virtual dispatch. */
static void sec_sm_base_check_perm(int64_t perm) { sec_check_policy_for_perm(perm, 0); }

static void sec_sm_dispatch_check(int64_t sm, int64_t perm) {
  if (sm == 0) { sec_sm_base_check_perm(perm); return; }
  void *fn = jc_sec_method(sm, NULL, "checkPermission", "(Ljava/security/Permission;)V");
  if (fn != NULL) {
    int64_t args[2] = {sm, perm}, exc = 0, dummy = 0;
    if (jc_java_call_caught(fn, 2, args, 0, &dummy, &exc) != 0 && exc != 0) jc_throw(exc);
    return;
  }
  sec_sm_base_check_perm(perm);
}

static int64_t new_perm_obj(const char *cls, const char *name, const char *actions, int file) {
  int64_t p = jc_sec_new_obj(cls);
  if (file) jc_security_filepermission_init(p, jc_cstr(name), jc_cstr(actions));
  else if (strcmp(cls, "java/lang/RuntimePermission") == 0 || strcmp(cls, "java/security/SecurityPermission") == 0 ||
           strcmp(cls, "java/security/NetPermission") == 0 || strcmp(cls, "java/net/SocketPermission") == 0 ||
           strcmp(cls, "java/util/PropertyPermission") == 0 || strcmp(cls, "java/security/AuthPermission") == 0 ||
           strcmp(cls, "java/security/ReflectPermission") == 0 || strcmp(cls, "java/io/SerializablePermission") == 0)
    jc_security_basicpermission_init(p, jc_cstr(name), actions != NULL ? jc_cstr(actions) : 0);
  else
    jc_security_permission_init(p, jc_cstr(name), actions != NULL ? jc_cstr(actions) : 0);
  return p;
}

static void sm_check_runtime(int64_t sm, const char *name) {
  int64_t p = new_perm_obj("java/lang/RuntimePermission", name, 0, 0);
  sec_sm_dispatch_check(sm, p);
}
static void sm_check_security(int64_t sm, const char *name) {
  int64_t p = new_perm_obj("java/security/SecurityPermission", name, 0, 0);
  sec_sm_dispatch_check(sm, p);
}

static int dispatch_sm_method(int64_t sm, const char *name, const char *desc, int nargs, const int64_t *args) {
  if (sm == 0) return 0;
  jc_class *k = jc_class_of(sm);
  if (k == NULL) return 0;
  void *fn = jc_reflect_method_fn(k, name, desc);
  if (fn == NULL) return 0;
  int64_t exc = 0, res = 0;
  int64_t buf[8] = {0};
  buf[0] = sm;
  for (int i = 1; i < nargs && i < 8; i++) buf[i] = args[i];
  if (jc_java_call_caught(fn, nargs, buf, 1, &res, &exc) != 0) {
    if (exc != 0) jc_throw(exc);
  }
  return 1;
}

void jc_sm_checkPermission_base(int64_t sm, int64_t perm) { (void)sm; sec_sm_base_check_perm(perm); }
void jc_sm_checkPermission(int64_t sm, int64_t perm) {
  if (dispatch_sm_method(sm, "checkPermission", "(Ljava/security/Permission;)V", 2, (int64_t[]){sm, perm})) return;
  sec_sm_base_check_perm(perm);
}
void jc_sm_checkPermission_ctx_base(int64_t sm, int64_t perm, int64_t ctx) { (void)sm; (void)ctx; sec_sm_base_check_perm(perm); }
void jc_sm_checkPermission_ctx(int64_t sm, int64_t perm, int64_t ctx) {
  if (dispatch_sm_method(sm, "checkPermission", "(Ljava/security/Permission;Ljava/lang/Object;)V", 3, (int64_t[]){sm, perm, ctx})) return;
  sec_sm_base_check_perm(perm);
}
void jc_sm_checkExit_base(int64_t sm, int32_t status) {
  char name[64]; snprintf(name, sizeof name, "exitVM.%d", status);
  sm_check_runtime(sm, name);
}
void jc_sm_checkExit(int64_t sm, int32_t status) {
  if (dispatch_sm_method(sm, "checkExit", "(I)V", 2, (int64_t[]){sm, status})) return;
  jc_sm_checkExit_base(sm, status);
}
void jc_sm_checkAccess_thread_base(int64_t sm, int64_t t) { (void)t; sm_check_runtime(sm, "modifyThread"); }
void jc_sm_checkAccess_thread(int64_t sm, int64_t t) {
  if (dispatch_sm_method(sm, "checkAccess", "(Ljava/lang/Thread;)V", 2, (int64_t[]){sm, t})) return;
  jc_sm_checkAccess_thread_base(sm, t);
}
void jc_sm_checkAccess_threadgroup_base(int64_t sm, int64_t g) { (void)g; sm_check_runtime(sm, "modifyThreadGroup"); }
void jc_sm_checkAccess_threadgroup(int64_t sm, int64_t g) {
  if (dispatch_sm_method(sm, "checkAccess", "(Ljava/lang/ThreadGroup;)V", 2, (int64_t[]){sm, g})) return;
  jc_sm_checkAccess_threadgroup_base(sm, g);
}
static void sm_check_file(int64_t sm, const char *clsm, int64_t nameObj, int32_t kind, const char *method, const char *action) {
  const char *path = nameObj != 0 ? jc_utf8(nameObj) : "";
  int64_t p = new_perm_obj(clsm, path, action, 1);
  (void)kind; (void)method;
  sec_sm_dispatch_check(sm, p);
}
void jc_sm_checkRead_string_base(int64_t sm, int64_t f) { sm_check_file(sm, "java/io/FilePermission", f, 0, "checkRead", "read"); }
void jc_sm_checkRead_string(int64_t sm, int64_t f) {
  if (dispatch_sm_method(sm, "checkRead", "(Ljava/lang/String;)V", 2, (int64_t[]){sm, f})) return;
  jc_sm_checkRead_string_base(sm, f);
}
void jc_sm_checkRead_fd_base(int64_t sm, int64_t fd) { (void)fd; sm_check_runtime(sm, "readFileDescriptor"); }
void jc_sm_checkRead_fd(int64_t sm, int64_t fd) {
  if (dispatch_sm_method(sm, "checkRead", "(Ljava/io/FileDescriptor;)V", 2, (int64_t[]){sm, fd})) return;
  jc_sm_checkRead_fd_base(sm, fd);
}
void jc_sm_checkRead_context_base(int64_t sm, int64_t f, int64_t ctx) { (void)ctx; jc_sm_checkRead_string_base(sm, f); }
void jc_sm_checkRead_context(int64_t sm, int64_t f, int64_t ctx) {
  if (dispatch_sm_method(sm, "checkRead", "(Ljava/lang/String;Ljava/lang/Object;)V", 3, (int64_t[]){sm, f, ctx})) return;
  jc_sm_checkRead_context_base(sm, f, ctx);
}
void jc_sm_checkWrite_string_base(int64_t sm, int64_t f) { sm_check_file(sm, "java/io/FilePermission", f, 0, "checkWrite", "write"); }
void jc_sm_checkWrite_string(int64_t sm, int64_t f) {
  if (dispatch_sm_method(sm, "checkWrite", "(Ljava/lang/String;)V", 2, (int64_t[]){sm, f})) return;
  jc_sm_checkWrite_string_base(sm, f);
}
void jc_sm_checkWrite_fd_base(int64_t sm, int64_t fd) { (void)fd; sm_check_runtime(sm, "writeFileDescriptor"); }
void jc_sm_checkWrite_fd(int64_t sm, int64_t fd) {
  if (dispatch_sm_method(sm, "checkWrite", "(Ljava/io/FileDescriptor;)V", 2, (int64_t[]){sm, fd})) return;
  jc_sm_checkWrite_fd_base(sm, fd);
}
void jc_sm_checkDelete_base(int64_t sm, int64_t f) { sm_check_file(sm, "java/io/FilePermission", f, 0, "checkDelete", "delete"); }
void jc_sm_checkDelete(int64_t sm, int64_t f) {
  if (dispatch_sm_method(sm, "checkDelete", "(Ljava/lang/String;)V", 2, (int64_t[]){sm, f})) return;
  jc_sm_checkDelete_base(sm, f);
}
void jc_sm_checkExec_base(int64_t sm, int64_t f) { sm_check_file(sm, "java/io/FilePermission", f, 0, "checkExec", "execute"); }
void jc_sm_checkExec(int64_t sm, int64_t f) {
  if (dispatch_sm_method(sm, "checkExec", "(Ljava/lang/String;)V", 2, (int64_t[]){sm, f})) return;
  jc_sm_checkExec_base(sm, f);
}
void jc_sm_checkLink_base(int64_t sm, int64_t lib) {
  const char *l = lib != 0 ? jc_utf8(lib) : "";
  char buf[512]; snprintf(buf, sizeof buf, "loadLibrary.%s", l);
  sm_check_runtime(sm, buf);
}
void jc_sm_checkLink(int64_t sm, int64_t lib) {
  if (dispatch_sm_method(sm, "checkLink", "(Ljava/lang/String;)V", 2, (int64_t[]){sm, lib})) return;
  jc_sm_checkLink_base(sm, lib);
}
static int64_t socket_perm(int64_t sm, int64_t hostObj, int32_t port, const char *actions) {
  const char *h = hostObj != 0 ? jc_utf8(hostObj) : "";
  char buf[512]; snprintf(buf, sizeof buf, "%s:%d", h, port);
  int64_t p = new_perm_obj("java/net/SocketPermission", buf, actions, 0);
  return p;
}
void jc_sm_checkConnect_base(int64_t sm, int64_t host, int32_t port) {
  int64_t p = socket_perm(sm, host, port, "connect");
  sec_sm_dispatch_check(sm, p);
}
void jc_sm_checkConnect(int64_t sm, int64_t host, int32_t port) {
  if (dispatch_sm_method(sm, "checkConnect", "(Ljava/lang/String;I)V", 3, (int64_t[]){sm, host, port})) return;
  jc_sm_checkConnect_base(sm, host, port);
}
void jc_sm_checkConnect_context_base(int64_t sm, int64_t host, int32_t port, int64_t ctx) { (void)ctx; jc_sm_checkConnect_base(sm, host, port); }
void jc_sm_checkConnect_context(int64_t sm, int64_t host, int32_t port, int64_t ctx) {
  if (dispatch_sm_method(sm, "checkConnect", "(Ljava/lang/String;ILjava/lang/Object;)V", 4, (int64_t[]){sm, host, port, ctx})) return;
  jc_sm_checkConnect_context_base(sm, host, port, ctx);
}
void jc_sm_checkListen_base(int64_t sm, int32_t port) {
  int64_t p = socket_perm(sm, jc_cstr("localhost"), port, "listen");
  sec_sm_dispatch_check(sm, p);
}
void jc_sm_checkListen(int64_t sm, int32_t port) {
  if (dispatch_sm_method(sm, "checkListen", "(I)V", 2, (int64_t[]){sm, port})) return;
  jc_sm_checkListen_base(sm, port);
}
void jc_sm_checkAccept_base(int64_t sm, int64_t host, int32_t port) {
  int64_t p = socket_perm(sm, host, port, "accept");
  sec_sm_dispatch_check(sm, p);
}
void jc_sm_checkAccept(int64_t sm, int64_t host, int32_t port) {
  if (dispatch_sm_method(sm, "checkAccept", "(Ljava/lang/String;I)V", 3, (int64_t[]){sm, host, port})) return;
  jc_sm_checkAccept_base(sm, host, port);
}
void jc_sm_checkMulticast_base(int64_t sm, int64_t addr) {
  (void)addr;
  int64_t p = new_perm_obj("java/net/SocketPermission", "*", "multicast", 0);
  sec_sm_dispatch_check(sm, p);
}
void jc_sm_checkMulticast(int64_t sm, int64_t addr) {
  if (dispatch_sm_method(sm, "checkMulticast", "(Ljava/net/InetAddress;)V", 2, (int64_t[]){sm, addr})) return;
  jc_sm_checkMulticast_base(sm, addr);
}
void jc_sm_checkMulticast_ttl_base(int64_t sm, int64_t addr, int32_t ttl) { (void)ttl; jc_sm_checkMulticast_base(sm, addr); }
void jc_sm_checkMulticast_ttl(int64_t sm, int64_t addr, int32_t ttl) {
  if (dispatch_sm_method(sm, "checkMulticast", "(Ljava/net/InetAddress;B)V", 3, (int64_t[]){sm, addr, ttl})) return;
  jc_sm_checkMulticast_ttl_base(sm, addr, ttl);
}
void jc_sm_checkSetFactory_base(int64_t sm) { sm_check_runtime(sm, "setFactory"); }
void jc_sm_checkSetFactory(int64_t sm) {
  if (dispatch_sm_method(sm, "checkSetFactory", "()V", 1, (int64_t[]){sm})) return;
  jc_sm_checkSetFactory_base(sm);
}
void jc_sm_checkPrintJobAccess_base(int64_t sm) { sm_check_runtime(sm, "queuePrintJob"); }
void jc_sm_checkPrintJobAccess(int64_t sm) {
  if (dispatch_sm_method(sm, "checkPrintJobAccess", "()V", 1, (int64_t[]){sm})) return;
  jc_sm_checkPrintJobAccess_base(sm);
}
void jc_sm_checkCreateClassLoader_base(int64_t sm) { sm_check_runtime(sm, "createClassLoader"); }
void jc_sm_checkCreateClassLoader(int64_t sm) {
  if (dispatch_sm_method(sm, "checkCreateClassLoader", "()V", 1, (int64_t[]){sm})) return;
  jc_sm_checkCreateClassLoader_base(sm);
}
void jc_sm_checkPackageAccess_base(int64_t sm, int64_t pkg) {
  const char *p = pkg != 0 ? jc_utf8(pkg) : "";
  char buf[512]; snprintf(buf, sizeof buf, "accessClassInPackage.%s", p);
  sm_check_runtime(sm, buf);
}
void jc_sm_checkPackageAccess(int64_t sm, int64_t pkg) {
  if (dispatch_sm_method(sm, "checkPackageAccess", "(Ljava/lang/String;)V", 2, (int64_t[]){sm, pkg})) return;
  jc_sm_checkPackageAccess_base(sm, pkg);
}
void jc_sm_checkPackageDefinition_base(int64_t sm, int64_t pkg) {
  const char *p = pkg != 0 ? jc_utf8(pkg) : "";
  char buf[512]; snprintf(buf, sizeof buf, "defineClassInPackage.%s", p);
  sm_check_runtime(sm, buf);
}
void jc_sm_checkPackageDefinition(int64_t sm, int64_t pkg) {
  if (dispatch_sm_method(sm, "checkPackageDefinition", "(Ljava/lang/String;)V", 2, (int64_t[]){sm, pkg})) return;
  jc_sm_checkPackageDefinition_base(sm, pkg);
}
void jc_sm_checkPropertiesAccess_base(int64_t sm) {
  int64_t p = new_perm_obj("java/util/PropertyPermission", "*", "read,write", 0);
  sec_sm_dispatch_check(sm, p);
}
void jc_sm_checkPropertiesAccess(int64_t sm) {
  if (dispatch_sm_method(sm, "checkPropertiesAccess", "()V", 1, (int64_t[]){sm})) return;
  jc_sm_checkPropertiesAccess_base(sm);
}
void jc_sm_checkPropertyAccess_base(int64_t sm, int64_t key) {
  const char *k = key != 0 ? jc_utf8(key) : "";
  int64_t p = new_perm_obj("java/util/PropertyPermission", k, "read", 0);
  sec_sm_dispatch_check(sm, p);
}
void jc_sm_checkPropertyAccess(int64_t sm, int64_t key) {
  if (dispatch_sm_method(sm, "checkPropertyAccess", "(Ljava/lang/String;)V", 2, (int64_t[]){sm, key})) return;
  jc_sm_checkPropertyAccess_base(sm, key);
}
void jc_sm_checkSecurityAccess_base(int64_t sm, int64_t action) {
  const char *a = action != 0 ? jc_utf8(action) : "";
  int64_t p = new_perm_obj("java/security/SecurityPermission", a, 0, 0);
  sec_sm_dispatch_check(sm, p);
}
void jc_sm_checkSecurityAccess(int64_t sm, int64_t action) {
  if (dispatch_sm_method(sm, "checkSecurityAccess", "(Ljava/lang/String;)V", 2, (int64_t[]){sm, action})) return;
  jc_sm_checkSecurityAccess_base(sm, action);
}
int64_t jc_sm_getClassContext(int64_t sm) {
  (void)sm;
  jc_class *ak = jc_class_for_name("[Ljava/lang/Class;");
  if (ak == NULL) return 0;
  return (int64_t)(intptr_t)jc_newarray(ak, 0, 8);
}
int64_t jc_sm_getThreadGroup(int64_t sm) {
  (void)sm;
  return jc_sec_new_obj("java/lang/ThreadGroup");
}

/* --------------------------------------- runtime sandbox check helpers */

void jc_security_check_read(int64_t path) {
  int64_t sm = jc_system_getSecurityManager();
  if (sm != 0 && path != 0) jc_sm_checkRead_string(sm, path);
}

void jc_security_check_write(int64_t path) {
  int64_t sm = jc_system_getSecurityManager();
  if (sm != 0 && path != 0) jc_sm_checkWrite_string(sm, path);
}

void jc_security_check_delete(int64_t path) {
  int64_t sm = jc_system_getSecurityManager();
  if (sm != 0 && path != 0) jc_sm_checkDelete(sm, path);
}

void jc_security_check_exec(const char *cmd) {
  int64_t sm = jc_system_getSecurityManager();
  if (sm != 0) jc_sm_checkExec(sm, jc_cstr(cmd != NULL ? cmd : ""));
}

void jc_security_check_connect(const char *host, int32_t port) {
  int64_t sm = jc_system_getSecurityManager();
  if (sm != 0) jc_sm_checkConnect(sm, jc_cstr(host != NULL ? host : ""), port);
}

void jc_security_check_listen(int32_t port) {
  int64_t sm = jc_system_getSecurityManager();
  if (sm != 0) jc_sm_checkListen(sm, port);
}

void jc_security_check_accept(const char *host, int32_t port) {
  int64_t sm = jc_system_getSecurityManager();
  if (sm != 0) jc_sm_checkAccept(sm, jc_cstr(host != NULL ? host : ""), port);
}

void jc_security_check_property_read(int64_t key) {
  int64_t sm = jc_system_getSecurityManager();
  if (sm != 0 && key != 0) jc_sm_checkPropertyAccess(sm, key);
}

void jc_security_check_property_write(int64_t key) {
  int64_t sm = jc_system_getSecurityManager();
  if (sm == 0 || key == 0) return;
  const char *k = jc_utf8(key);
  int64_t p = new_perm_obj("java/util/PropertyPermission", k != NULL ? k : "", "write", 0);
  sec_sm_dispatch_check(sm, p);
}

void jc_security_check_properties(void) {
  int64_t sm = jc_system_getSecurityManager();
  if (sm != 0) jc_sm_checkPropertiesAccess(sm);
}

void jc_security_check_exit_status(int32_t status) {
  int64_t sm = jc_system_getSecurityManager();
  if (sm != 0) jc_sm_checkExit(sm, status);
}

void jc_security_check_link(const char *lib) {
  int64_t sm = jc_system_getSecurityManager();
  if (sm != 0) jc_sm_checkLink(sm, jc_cstr(lib != NULL ? lib : ""));
}

void jc_security_check_create_classloader(void) {
  int64_t sm = jc_system_getSecurityManager();
  if (sm != 0) jc_sm_checkCreateClassLoader(sm);
}

/* ------------------------------------------------------------- JAAS */

int jc_sec_invoke_callback(int64_t handler, int64_t *cbs, int n, int64_t *excOut) {
  if (excOut != NULL) *excOut = 0;
  if (handler == 0) return 1;
  void *fn = jc_sec_method(handler, "javax/security/auth/callback/CallbackHandler", "handle",
                           "([Ljavax/security/auth/callback/Callback;)V");
  if (fn == NULL) return -1;
  jc_class *ak = jc_class_for_name("[Ljavax/security/auth/callback/Callback;");
  if (ak == NULL) ak = jc_class_for_name("[Ljava/lang/Object;");
  if (ak == NULL) return -1;
  jc_array *arr = (jc_array *)jc_newarray(ak, n, 8);
  for (int i = 0; i < n; i++) *(int64_t *)(arr->data + (size_t)i * 8) = cbs[i];
  int64_t args[2] = {handler, (int64_t)(intptr_t)arr};
  int64_t exc = 0, res = 0;
  if (jc_java_call_caught(fn, 2, args, 0, &res, &exc) != 0) {
    if (excOut != NULL) *excOut = exc;
    return 0;
  }
  return 1;
}

/* Subject */
typedef struct subject_state {
  int64_t principals;
  int64_t pub_creds;
  int64_t priv_creds;
  int32_t read_only;
} subject_state;

static int64_t sec_new_hashset(void) {
  int64_t s = jc_sec_new_obj("java/util/HashSet");
  if (s != 0) jc_hashset_init(s);
  return s;
}

static subject_state *subject_of(int64_t o) {
  if (o == 0) jc_throw_null();
  subject_state *s = *(subject_state **)((char *)(intptr_t)o + 8);
  if (s == NULL) {
    s = (subject_state *)GC_MALLOC(sizeof(subject_state));
    s->principals = sec_new_hashset();
    s->pub_creds = sec_new_hashset();
    s->priv_creds = sec_new_hashset();
    *(subject_state **)((char *)(intptr_t)o + 8) = s;
  }
  return s;
}

void jc_subject_init(int64_t o) {
  if (o == 0) jc_throw_null();
  subject_state *s = (subject_state *)GC_MALLOC(sizeof(subject_state));
  s->principals = sec_new_hashset();
  s->pub_creds = sec_new_hashset();
  s->priv_creds = sec_new_hashset();
  *(subject_state **)((char *)(intptr_t)o + 8) = s;
}

static int64_t copy_set(int64_t src) {
  int64_t dst = sec_new_hashset();
  if (src != 0) jc_hashset_init_coll(dst, src);
  return dst;
}

void jc_subject_init_args(int64_t o, int32_t read_only, int64_t principals, int64_t pub, int64_t priv) {
  if (o == 0) jc_throw_null();
  subject_state *s = (subject_state *)GC_MALLOC(sizeof(subject_state));
  s->principals = copy_set(principals);
  s->pub_creds = copy_set(pub);
  s->priv_creds = copy_set(priv);
  s->read_only = read_only != 0;
  *(subject_state **)((char *)(intptr_t)o + 8) = s;
}

static int64_t subject_set_result(int64_t set, int32_t read_only) {
  if (set == 0) return 0;
  if (read_only) return jc_collections_unmodifiable_set(set);
  return set;
}

int64_t jc_subject_getPrincipals(int64_t o) {
  subject_state *s = subject_of(o);
  return subject_set_result(s->principals, s->read_only);
}
int64_t jc_subject_getPublicCredentials(int64_t o) {
  subject_state *s = subject_of(o);
  return subject_set_result(s->pub_creds, s->read_only);
}
int64_t jc_subject_getPrivateCredentials(int64_t o) {
  subject_state *s = subject_of(o);
  return subject_set_result(s->priv_creds, s->read_only);
}

static int64_t filtered_set(int64_t set, int64_t cls, int32_t read_only) {
  if (cls == 0) jc_throw_null();
  int64_t out = sec_new_hashset();
  if (set != 0) {
    int32_t n = jc_set_size(set);
    int64_t it = jc_set_iterator(set);
    for (int32_t i = 0; i < n; i++) {
      int64_t item = jc_iter_next(it);
      if (item != 0 && jc_instanceof(item, (jc_class *)(intptr_t)cls)) jc_set_add(out, item);
    }
  }
  return subject_set_result(out, read_only);
}

int64_t jc_subject_getPrincipals_class(int64_t o, int64_t cls) {
  subject_state *s = subject_of(o);
  return filtered_set(s->principals, cls, s->read_only);
}
int64_t jc_subject_getPublicCredentials_class(int64_t o, int64_t cls) {
  subject_state *s = subject_of(o);
  return filtered_set(s->pub_creds, cls, s->read_only);
}
int64_t jc_subject_getPrivateCredentials_class(int64_t o, int64_t cls) {
  subject_state *s = subject_of(o);
  return filtered_set(s->priv_creds, cls, s->read_only);
}
int32_t jc_subject_isReadOnly(int64_t o) { return subject_of(o)->read_only != 0; }
void jc_subject_setReadOnly(int64_t o) { subject_of(o)->read_only = 1; }

static int64_t sec_run_action_with_subject(int64_t subject, int64_t action, int64_t ctx, int set_subject, int set_acc, int wrap_completion) {
  if (action == 0) jc_throw_null();
  int64_t fn = action_run_fn(action);
  if (fn == 0) {
    fn = (int64_t)(intptr_t)jc_sec_method(action, "java/util/concurrent/Callable", "call", "()Ljava/lang/Object;");
  }
  if (fn == 0) {
    fn = (int64_t)(intptr_t)jc_sec_method(action, "java/lang/Runnable", "run", "()V");
  }
  if (fn == 0) jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"), "not a privileged action");
  int64_t prev_subject = g_current_subject;
  int64_t prev_acc = g_current_acc;
  if (set_subject) g_current_subject = subject;
  if (set_acc) g_current_acc = ctx;
  int64_t args[1] = {action}, res = 0, exc = 0;
  int rc = jc_java_call_caught((void *)(intptr_t)fn, 1, args, 1, &res, &exc);
  g_current_subject = prev_subject;
  g_current_acc = prev_acc;
  if (rc != 0) {
    if (exc == 0) return 0;
    if (wrap_completion) {
      jc_class *ce = jc_class_for_name("java/util/concurrent/CompletionException");
      jc_class *lt = jc_class_for_name("java/util/concurrent/CompletionException");
      (void)lt;
      if (ce != NULL && jc_instanceof(exc, ce)) jc_throw(exc);
      int64_t wrapped = jc_sec_exception("java/util/concurrent/CompletionException", 0, exc);
      jc_throw(wrapped);
    }
    if (is_exception_action(action)) exc = wrap_privileged_exception(exc);
    jc_throw(exc);
  }
  return res;
}

int64_t jc_subject_doAs(int64_t subject, int64_t action) {
  return sec_run_action_with_subject(subject, action, 0, 1, 0, 0);
}
int64_t jc_subject_doAsPrivileged(int64_t subject, int64_t action, int64_t ctx) {
  return sec_run_action_with_subject(subject, action, ctx, 1, 1, 0);
}
int64_t jc_subject_callAs(int64_t subject, int64_t action) {
  return sec_run_action_with_subject(subject, action, 0, 1, 0, 1);
}
void jc_subject_runAs(int64_t subject, int64_t action) {
  (void)sec_run_action_with_subject(subject, action, 0, 1, 0, 0);
}
int64_t jc_subject_getSubject(int64_t acc) {
  (void)acc;
  return g_current_subject;
}
int64_t jc_subject_current(void) { return g_current_subject; }

int32_t jc_subject_equals(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (a == 0 || b == 0) return 0;
  jc_class *ak = jc_class_of(a), *bk = jc_class_of(b);
  if (ak == NULL || bk == NULL || strcmp(ak->name, bk->name) != 0) return 0;
  subject_state *x = subject_of(a), *y = subject_of(b);
  return jc_set_equals(x->principals, y->principals) &&
         jc_set_equals(x->pub_creds, y->pub_creds) &&
         jc_set_equals(x->priv_creds, y->priv_creds);
}
int32_t jc_subject_hashCode(int64_t o) {
  subject_state *s = subject_of(o);
  return jc_set_hashCode(s->principals) ^ jc_set_hashCode(s->pub_creds) ^ jc_set_hashCode(s->priv_creds);
}
int64_t jc_subject_toString(int64_t o) {
  subject_state *s = subject_of(o);
  int64_t sb = jc_sb_new();
  jc_sb_append_str(sb, jc_cstr("Subject:\n\tPrincipals: "));
  jc_sb_append_str(sb, jc_set_to_string(s->principals));
  jc_sb_append_str(sb, jc_cstr("\n\tPublic Credentials: "));
  jc_sb_append_str(sb, jc_set_to_string(s->pub_creds));
  jc_sb_append_str(sb, jc_cstr("\n\tPrivate Credentials: "));
  jc_sb_append_str(sb, jc_set_to_string(s->priv_creds));
  return jc_sb_to_string(sb);
}

/* Callbacks */
typedef struct name_cb_state { int64_t prompt, default_name, name; } name_cb_state;
typedef struct pass_cb_state { int64_t prompt, password; int32_t echo; } pass_cb_state;
typedef struct textinput_cb_state { int64_t prompt, default_text, text; } textinput_cb_state;
typedef struct textoutput_cb_state { int64_t message; int32_t type; } textoutput_cb_state;
typedef struct choice_cb_state { int64_t prompt, choices, selected; int32_t default_idx, multi; } choice_cb_state;
typedef struct confirmation_cb_state { int64_t prompt, options; int32_t message_type, option_type, default_option, selected; } confirmation_cb_state;

static name_cb_state *name_cb_of(int64_t o) { if (!o) jc_throw_null(); return *(name_cb_state **)((char *)(intptr_t)o + 8); }
static pass_cb_state *pass_cb_of(int64_t o) { if (!o) jc_throw_null(); return *(pass_cb_state **)((char *)(intptr_t)o + 8); }
static textinput_cb_state *textinput_cb_of(int64_t o) { if (!o) jc_throw_null(); return *(textinput_cb_state **)((char *)(intptr_t)o + 8); }
static textoutput_cb_state *textoutput_cb_of(int64_t o) { if (!o) jc_throw_null(); return *(textoutput_cb_state **)((char *)(intptr_t)o + 8); }
static choice_cb_state *choice_cb_of(int64_t o) { if (!o) jc_throw_null(); return *(choice_cb_state **)((char *)(intptr_t)o + 8); }
static confirmation_cb_state *confirm_cb_of(int64_t o) { if (!o) jc_throw_null(); return *(confirmation_cb_state **)((char *)(intptr_t)o + 8); }

void jc_callback_name_init(int64_t o, int64_t prompt, int64_t default_name) {
  name_cb_state *s = (name_cb_state *)GC_MALLOC(sizeof(name_cb_state));
  s->prompt = prompt; s->default_name = default_name; s->name = 0;
  *(name_cb_state **)((char *)(intptr_t)o + 8) = s;
}
int64_t jc_callback_name_getName(int64_t o) { return name_cb_of(o)->name; }
void jc_callback_name_setName(int64_t o, int64_t v) { name_cb_of(o)->name = v; }
int64_t jc_callback_name_getDefault(int64_t o) { return name_cb_of(o)->default_name; }
void jc_callback_name_setDefault(int64_t o, int64_t v) { name_cb_of(o)->default_name = v; }
int64_t jc_callback_name_getPrompt(int64_t o) { return name_cb_of(o)->prompt; }
void jc_callback_name_setPrompt(int64_t o, int64_t v) { name_cb_of(o)->prompt = v; }

void jc_callback_password_init(int64_t o, int64_t prompt, int32_t echo) {
  pass_cb_state *s = (pass_cb_state *)GC_MALLOC(sizeof(pass_cb_state));
  s->prompt = prompt; s->echo = echo != 0;
  *(pass_cb_state **)((char *)(intptr_t)o + 8) = s;
}
int64_t jc_callback_password_get(int64_t o) { return pass_cb_of(o)->password; }
void jc_callback_password_set(int64_t o, int64_t v) { pass_cb_of(o)->password = v; }
int64_t jc_callback_password_getPrompt(int64_t o) { return pass_cb_of(o)->prompt; }
void jc_callback_password_setPrompt(int64_t o, int64_t v) { pass_cb_of(o)->prompt = v; }
int32_t jc_callback_password_isEchoOn(int64_t o) { return pass_cb_of(o)->echo != 0; }

void jc_callback_textinput_init(int64_t o, int64_t prompt, int64_t default_text) {
  textinput_cb_state *s = (textinput_cb_state *)GC_MALLOC(sizeof(textinput_cb_state));
  s->prompt = prompt; s->default_text = default_text; s->text = 0;
  *(textinput_cb_state **)((char *)(intptr_t)o + 8) = s;
}
int64_t jc_callback_textinput_getText(int64_t o) { return textinput_cb_of(o)->text; }
void jc_callback_textinput_setText(int64_t o, int64_t v) { textinput_cb_of(o)->text = v; }
int64_t jc_callback_textinput_getDefault(int64_t o) { return textinput_cb_of(o)->default_text; }
void jc_callback_textinput_setDefault(int64_t o, int64_t v) { textinput_cb_of(o)->default_text = v; }
int64_t jc_callback_textinput_getPrompt(int64_t o) { return textinput_cb_of(o)->prompt; }
void jc_callback_textinput_setPrompt(int64_t o, int64_t v) { textinput_cb_of(o)->prompt = v; }

void jc_callback_textoutput_init(int64_t o, int32_t type, int64_t msg) {
  textoutput_cb_state *s = (textoutput_cb_state *)GC_MALLOC(sizeof(textoutput_cb_state));
  s->type = type; s->message = msg;
  *(textoutput_cb_state **)((char *)(intptr_t)o + 8) = s;
}
int64_t jc_callback_textoutput_getMessage(int64_t o) { return textoutput_cb_of(o)->message; }
int32_t jc_callback_textoutput_getType(int64_t o) { return textoutput_cb_of(o)->type; }

void jc_callback_choice_init(int64_t o, int64_t prompt, int64_t choices, int32_t default_idx, int32_t multi) {
  choice_cb_state *s = (choice_cb_state *)GC_MALLOC(sizeof(choice_cb_state));
  s->prompt = prompt; s->choices = choices; s->default_idx = default_idx; s->multi = multi != 0;
  s->selected = 0;
  *(choice_cb_state **)((char *)(intptr_t)o + 8) = s;
}
int64_t jc_callback_choice_getPrompt(int64_t o) { return choice_cb_of(o)->prompt; }
int64_t jc_callback_choice_getChoices(int64_t o) { return choice_cb_of(o)->choices; }
int32_t jc_callback_choice_getDefault(int64_t o) { return choice_cb_of(o)->default_idx; }
int32_t jc_callback_choice_allowMultiple(int64_t o) { return choice_cb_of(o)->multi; }
int64_t jc_callback_choice_getSelected(int64_t o) {
  choice_cb_state *s = choice_cb_of(o);
  if (s->selected != 0) return s->selected;
  jc_class *ik = jc_class_for_name("[I");
  jc_array *a = (jc_array *)jc_newarray(ik, 1, 4);
  if (s->default_idx >= 0) *(int32_t *)a->data = s->default_idx;
  return (int64_t)(intptr_t)a;
}
void jc_callback_choice_setSelected(int64_t o, int64_t arr) { choice_cb_of(o)->selected = arr; }
void jc_callback_choice_setSelectedIndex(int64_t o, int32_t idx) {
  choice_cb_state *s = choice_cb_of(o);
  jc_class *ik = jc_class_for_name("[I");
  jc_array *a = (jc_array *)jc_newarray(ik, 1, 4);
  *(int32_t *)a->data = idx;
  s->selected = (int64_t)(intptr_t)a;
}

void jc_callback_confirmation_init_num(int64_t o, int32_t msg_type, int32_t opt_type, int32_t default_opt) {
  confirmation_cb_state *s = (confirmation_cb_state *)GC_MALLOC(sizeof(confirmation_cb_state));
  s->message_type = msg_type; s->option_type = opt_type; s->default_option = default_opt; s->selected = 0;
  *(confirmation_cb_state **)((char *)(intptr_t)o + 8) = s;
}
void jc_callback_confirmation_init_prompt_num(int64_t o, int64_t prompt, int32_t msg_type, int32_t opt_type, int32_t default_opt) {
  jc_callback_confirmation_init_num(o, msg_type, opt_type, default_opt);
  confirm_cb_of(o)->prompt = prompt;
}
void jc_callback_confirmation_init_arr(int64_t o, int64_t prompt, int32_t msg_type, int32_t opt_type, int64_t options, int32_t default_opt) {
  confirmation_cb_state *s = (confirmation_cb_state *)GC_MALLOC(sizeof(confirmation_cb_state));
  s->prompt = prompt; s->message_type = msg_type; s->option_type = opt_type; s->options = options;
  s->default_option = default_opt; s->selected = default_opt;
  *(confirmation_cb_state **)((char *)(intptr_t)o + 8) = s;
}
int64_t jc_callback_confirmation_getPrompt(int64_t o) { return confirm_cb_of(o)->prompt; }
int32_t jc_callback_confirmation_getMessageType(int64_t o) { return confirm_cb_of(o)->message_type; }
int32_t jc_callback_confirmation_getOptionType(int64_t o) { return confirm_cb_of(o)->option_type; }
int64_t jc_callback_confirmation_getOptions(int64_t o) { return confirm_cb_of(o)->options; }
int32_t jc_callback_confirmation_getDefaultOption(int64_t o) { return confirm_cb_of(o)->default_option; }
int32_t jc_callback_confirmation_getSelectedIndex(int64_t o) { return confirm_cb_of(o)->selected; }
void jc_callback_confirmation_setSelectedIndex(int64_t o, int32_t idx) { confirm_cb_of(o)->selected = idx; }

/* AppConfigurationEntry and control flag enum */
typedef struct ace_state { int64_t name; int64_t flag; int64_t options; } ace_state;
static ace_state *ace_of(int64_t o) {
  if (!o) jc_throw_null();
  ace_state *s = *(ace_state **)((char *)(intptr_t)o + 8);
  if (!s) jc_throw_null();
  return s;
}
void jc_ace_init(int64_t o, int64_t name, int64_t flag, int64_t options) {
  ace_state *s = (ace_state *)GC_MALLOC(sizeof(ace_state));
  s->name = name; s->flag = flag; s->options = options;
  *(ace_state **)((char *)(intptr_t)o + 8) = s;
}
int64_t jc_ace_getLoginModuleName(int64_t o) { return ace_of(o)->name; }
int64_t jc_ace_getControlFlag(int64_t o) { return ace_of(o)->flag; }
int64_t jc_ace_getOptions(int64_t o) { return ace_of(o)->options; }
int64_t jc_ace_toString(int64_t o) {
  ace_state *s = ace_of(o);
  int64_t sb = jc_sb_new();
  jc_sb_append_str(sb, s->name != 0 ? s->name : jc_cstr("null"));
  jc_sb_append_char(sb, ' ');
  jc_sb_append_str(sb, s->flag != 0 ? jc_security_loginflag_str(s->flag) : jc_cstr(""));
  jc_sb_append_char(sb, ' ');
  jc_sb_append_str(sb, s->options != 0 ? jc_obj_toString(s->options) : jc_cstr("null"));
  return jc_sb_to_string(sb);
}

static int64_t g_login_flags[4] = {0, 0, 0, 0};
static const char *LOGIN_FLAG_NAMES[4] = {"REQUIRED", "REQUISITE", "SUFFICIENT", "OPTIONAL"};
static const char *LOGIN_FLAG_STR[4] = {"required", "requisite", "sufficient", "optional"};

int64_t jc_security_enum_const(int32_t id) {
  if (id < 0 || id >= 4) return 0;
  if (g_login_flags[id] != 0) return g_login_flags[id];
  jc_class *k = jc_class_for_name("javax/security/auth/login/AppConfigurationEntry$LoginModuleControlFlag");
  if (k == NULL) return 0;
  jc_object *o = (jc_object *)jc_alloc(k);
  jc_enum_init((int64_t)(intptr_t)o, jc_cstr(LOGIN_FLAG_NAMES[id]), id);
  g_login_flags[id] = (int64_t)(intptr_t)o;
  return g_login_flags[id];
}
int64_t jc_security_str_const(int32_t id) {
  static const char *vals[] = {
    "auth", "strength", "serverAuth", "boundServerName", "max_buffer",
    "rawSendSize", "reuse", "noPlainText", "noActive", "noDictionary",
    "noAnonymous", "forwardSecrecy", "passCredentials", "credentials"
  };
  if (id < 0 || id >= (int32_t)(sizeof vals / sizeof vals[0])) return jc_cstr("");
  return jc_cstr(vals[id]);
}
int64_t jc_security_loginflag_str(int64_t o) {
  if (o == 0) jc_throw_null();
  int32_t ord = jc_enum_ordinal(o);
  if (ord >= 0 && ord < 4) {
    char buf[64];
    snprintf(buf, sizeof buf, "LoginModuleControlFlag: %s", LOGIN_FLAG_STR[ord]);
    return jc_cstr(buf);
  }
  return jc_obj_toString(o);
}
int64_t jc_security_enum_values(int32_t group) {
  (void)group;
  jc_class *ak = jc_class_for_name("[Ljavax/security/auth/login/AppConfigurationEntry$LoginModuleControlFlag;");
  if (ak == NULL) return 0;
  jc_array *a = (jc_array *)jc_newarray(ak, 4, 8);
  for (int i = 0; i < 4; i++) *(int64_t *)(a->data + (size_t)i * 8) = jc_security_enum_const(i);
  return (int64_t)(intptr_t)a;
}
int64_t jc_security_enum_valueOf(int64_t str, int32_t group) {
  (void)group;
  if (str == 0) jc_throw_null();
  for (int i = 0; i < 4; i++) {
    int64_t e = jc_security_enum_const(i);
    if (jc_str_equals(jc_enum_name(e), str)) return e;
  }
  jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"), "No enum constant");
  return 0;
}

/* Configuration */
typedef struct cfg_state { int64_t params; int32_t builtin; } cfg_state;
static int64_t g_configuration = 0;
static int64_t g_default_configuration = 0;

void jc_jaas_configuration_init(int64_t o) {
  cfg_state *s = (cfg_state *)GC_MALLOC(sizeof(cfg_state));
  *(cfg_state **)((char *)(intptr_t)o + 8) = s;
}
void jc_jaas_configuration_init_params(int64_t o, int64_t params) {
  jc_jaas_configuration_init(o);
  ((cfg_state *)*(cfg_state **)((char *)(intptr_t)o + 8))->params = params;
}
static cfg_state *cfg_of(int64_t o) {
  if (!o) jc_throw_null();
  cfg_state *s = *(cfg_state **)((char *)(intptr_t)o + 8);
  if (!s) {
    s = (cfg_state *)GC_MALLOC(sizeof(cfg_state));
    *(cfg_state **)((char *)(intptr_t)o + 8) = s;
  }
  return s;
}
static int64_t default_configuration(void) {
  if (g_default_configuration == 0) {
    g_default_configuration = jc_sec_new_obj("javax/security/auth/login/Configuration");
    jc_jaas_configuration_init(g_default_configuration);
    cfg_of(g_default_configuration)->builtin = 1;
  }
  return g_default_configuration;
}
int64_t jc_jaas_configuration_get(void) {
  if (g_configuration == 0) return default_configuration();
  return g_configuration;
}
int64_t jc_jaas_configuration_get_params(int64_t params) {
  (void)params;
  return jc_jaas_configuration_get();
}
void jc_jaas_configuration_set(int64_t cfg) {
  g_configuration = cfg != 0 ? cfg : 0;
}
int64_t jc_jaas_configuration_getParameters(int64_t o) { return cfg_of(o)->params; }
int64_t jc_jaas_configuration_get_entry_base(int64_t o, int64_t name) {
  (void)o; (void)name;
  jc_class *ak = jc_class_for_name("[Ljavax/security/auth/login/AppConfigurationEntry;");
  if (ak == NULL) return 0;
  return (int64_t)(intptr_t)jc_newarray(ak, 0, 8);
}
int64_t jc_jaas_configuration_get_entry(int64_t o, int64_t name) {
  int ok = 0; int64_t out = 0;
  int64_t args[2] = {o, name};
  jc_class *k = jc_class_of(o);
  if (k != NULL && jc_reflect_method_fn(k, "getAppConfigurationEntry", "(Ljava/lang/String;)[Ljavax/security/auth/login/AppConfigurationEntry;") != NULL) {
    if (perm_dispatch_override(o, "getAppConfigurationEntry", "(Ljava/lang/String;)[Ljavax/security/auth/login/AppConfigurationEntry;", 2, args, &ok, &out)) return out;
  }
  return jc_jaas_configuration_get_entry_base(o, name);
}
void jc_jaas_configuration_refresh_base(int64_t o) { (void)o; }
void jc_jaas_configuration_refresh(int64_t o) {
  int ok = 0; int64_t out = 0; int64_t args[1] = {o};
  if (perm_dispatch_override(o, "refresh", "()V", 1, args, &ok, &out)) return;
  jc_jaas_configuration_refresh_base(o);
}

/* LoginContext */
typedef struct login_mod { int64_t obj; int32_t control; int32_t login_ok; } login_mod;
typedef struct login_state {
  int64_t name, subject, handler, config, acc;
  int32_t logged_in;
  login_mod *mods;
  int32_t mod_count;
} login_state;

static login_state *login_of(int64_t o) {
  if (!o) jc_throw_null();
  login_state *s = *(login_state **)((char *)(intptr_t)o + 8);
  if (!s) jc_throw_null();
  return s;
}
static void login_init_common(int64_t o, int64_t name, int64_t subject, int64_t handler, int64_t config, int64_t acc) {
  if (name == 0) jc_throw_null();
  login_state *s = (login_state *)GC_MALLOC(sizeof(login_state));
  s->name = name; s->subject = subject; s->handler = handler; s->config = config; s->acc = acc;
  if (s->subject == 0) {
    s->subject = jc_sec_new_obj("javax/security/auth/Subject");
    jc_subject_init(s->subject);
  }
  if (s->config == 0) s->config = jc_jaas_configuration_get();
  *(login_state **)((char *)(intptr_t)o + 8) = s;
}
void jc_login_init_name(int64_t o, int64_t name) { login_init_common(o, name, 0, 0, 0, 0); }
void jc_login_init_subject(int64_t o, int64_t name, int64_t subject) { login_init_common(o, name, subject, 0, 0, 0); }
void jc_login_init_handler(int64_t o, int64_t name, int64_t handler) { login_init_common(o, name, 0, handler, 0, 0); }
void jc_login_init_subject_handler(int64_t o, int64_t name, int64_t subject, int64_t handler) { login_init_common(o, name, subject, handler, 0, 0); }
void jc_login_init_subject_handler_config(int64_t o, int64_t name, int64_t subject, int64_t handler, int64_t config) { login_init_common(o, name, subject, handler, config, 0); }
void jc_login_init_full(int64_t o, int64_t name, int64_t subject, int64_t handler, int64_t config, int64_t acc) { login_init_common(o, name, subject, handler, config, acc); }

static int64_t login_call_module(int64_t mod, const char *name, const char *desc, int nargs, const int64_t *args, int has_ret, int *threw, int64_t *out) {
  if (threw) *threw = 0;
  void *fn = jc_sec_method(mod, "javax/security/auth/spi/LoginModule", name, desc);
  if (fn == NULL) return 0;
  int64_t exc = 0, res = 0;
  int64_t a[8] = {0};
  for (int i = 0; i < nargs && i < 8; i++) a[i] = args[i];
  if (jc_java_call_caught(fn, nargs, a, has_ret, &res, &exc) != 0) {
    if (threw) *threw = 1;
    if (out) *out = exc;
    return 0;
  }
  if (out) *out = res;
  return 1;
}

static int64_t login_wrap_exception(int64_t exc) {
  if (exc == 0) return 0;
  jc_class *le = jc_class_for_name("javax/security/auth/login/LoginException");
  if (le != NULL && jc_instanceof(exc, le)) return exc;
  int64_t wrapped = jc_sec_exception("javax/security/auth/login/LoginException", 0, exc);
  return wrapped;
}

static void login_abort_modules(login_state *st) {
  for (int32_t i = 0; i < st->mod_count; i++) {
    if (st->mods[i].obj == 0) continue;
    int threw = 0; int64_t out = 0;
    int64_t args[1] = {st->mods[i].obj};
    login_call_module(st->mods[i].obj, "abort", "()Z", 1, args, 1, &threw, &out);
  }
}

void jc_login_login(int64_t o) {
  login_state *st = login_of(o);
  int64_t entries = jc_jaas_configuration_get_entry(st->config, st->name);
  int32_t count = entries != 0 ? ((jc_array *)(intptr_t)entries)->length : 0;
  if (count == 0) {
    jc_throw(jc_sec_exception("javax/security/auth/login/LoginException", "No LoginModules configured", 0));
  }
  login_mod *mods = (login_mod *)GC_MALLOC(sizeof(login_mod) * (size_t)count);
  memset(mods, 0, sizeof(login_mod) * (size_t)count);
  int32_t mod_count = 0;
  st->mods = mods;
  st->mod_count = 0;
  int32_t required_failed = 0;
  for (int32_t i = 0; i < count; i++) {
    int64_t entry = *(int64_t *)(((jc_array *)(intptr_t)entries)->data + (size_t)i * 8);
    if (entry == 0) continue;
    int64_t modName = jc_ace_getLoginModuleName(entry);
    int64_t flag = jc_ace_getControlFlag(entry);
    int64_t options = jc_ace_getOptions(entry);
    int control = flag != 0 ? jc_enum_ordinal(flag) : 0;
    const char *cls = jc_utf8(modName);
    char internal[512];
    snprintf(internal, sizeof internal, "%s", cls ? cls : "");
    for (char *p = internal; *p; p++) if (*p == '.') *p = '/';
    jc_class *mk = jc_class_for_name(internal);
    int64_t mod = 0;
    if (mk == NULL || !jc_reflect_new_instance_noarg(mk, &mod)) {
      login_abort_modules(st);
      jc_throw(jc_sec_exception("javax/security/auth/login/LoginException", "Unable to instantiate LoginModule", 0));
    }
    int64_t shared = jc_sec_new_obj("java/util/HashMap");
    if (shared != 0) jc_map_init(shared);
    if (options == 0) {
      options = jc_sec_new_obj("java/util/HashMap");
      if (options != 0) jc_map_init(options);
    }
    int threw = 0; int64_t out = 0;
    int64_t init_args[6] = {mod, st->subject, st->handler, shared, options};
    if (!login_call_module(mod, "initialize", "(Ljavax/security/auth/Subject;Ljavax/security/auth/callback/CallbackHandler;Ljava/util/Map;Ljava/util/Map;)V", 5, init_args, 0, &threw, &out)) {
      if (threw) { st->mods = mods; st->mod_count = mod_count; login_abort_modules(st); jc_throw(login_wrap_exception(out)); }
    }
    mods[mod_count].obj = mod;
    mods[mod_count].control = control;
    mods[mod_count].login_ok = 0;
    mod_count++;
    st->mod_count = mod_count;
    int64_t login_args[1] = {mod};
    int ok = 0;
    if (!login_call_module(mod, "login", "()Z", 1, login_args, 1, &threw, &out)) {
      if (threw) { login_abort_modules(st); jc_throw(login_wrap_exception(out)); }
      ok = 0;
    } else ok = out != 0;
    mods[mod_count - 1].login_ok = ok ? 1 : 0;
    if (!ok && (control == 0 || control == 1)) required_failed = 1;
  }
  if (required_failed) {
    login_abort_modules(st);
    st->logged_in = 0;
    jc_throw(jc_sec_exception("javax/security/auth/login/LoginException", "Unable to authenticate", 0));
  }
  for (int32_t i = 0; i < mod_count; i++) {
    if (!mods[i].login_ok) continue;
    int threw = 0; int64_t out = 0;
    int64_t args[1] = {mods[i].obj};
    int ok = login_call_module(mods[i].obj, "commit", "()Z", 1, args, 1, &threw, &out);
    if (threw) { login_abort_modules(st); st->logged_in = 0; jc_throw(login_wrap_exception(out)); }
    if (!ok && (mods[i].control == 0 || mods[i].control == 1)) {
      login_abort_modules(st);
      st->logged_in = 0;
      jc_throw(jc_sec_exception("javax/security/auth/login/LoginException", "Unable to commit", 0));
    }
  }
  st->logged_in = 1;
}

void jc_login_logout(int64_t o) {
  login_state *st = login_of(o);
  for (int32_t i = 0; i < st->mod_count; i++) {
    if (st->mods[i].obj == 0) continue;
    int threw = 0; int64_t out = 0;
    int64_t args[1] = {st->mods[i].obj};
    login_call_module(st->mods[i].obj, "logout", "()Z", 1, args, 1, &threw, &out);
    if (threw) jc_throw(login_wrap_exception(out));
  }
  st->mod_count = 0;
  st->mods = NULL;
  st->logged_in = 0;
}
int64_t jc_login_getSubject(int64_t o) { return login_of(o)->subject; }
int64_t jc_login_getPrincipals(int64_t o) { return jc_subject_getPrincipals(login_of(o)->subject); }
int64_t jc_login_invoke(int64_t o, int64_t action) {
  login_state *st = login_of(o);
  return sec_run_action_with_subject(st->subject, action, st->acc, 1, st->acc != 0, 0);
}

/* Throwable no-op helper used by stub callbacks. */
void jc_throwable_noop(int64_t o) { (void)o; }

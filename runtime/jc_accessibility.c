/* javax.accessibility: bundle/role/state/relation sets and AccessibleContext. */
#include "jc.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int64_t str_new(const char *b, int32_t n) { return jc_string_from_utf8(b, n); }
static int64_t str_cstr(const char *b) { return b ? str_new(b, (int32_t)strlen(b)) : 0; }
static char *dup_c(const char *s) {
  if (!s) return NULL;
  size_t n = strlen(s);
  char *p = (char *)GC_MALLOC(n + 1);
  memcpy(p, s, n + 1);
  return p;
}
static char *to_utf8(int64_t s) {
  if (s == 0) return NULL;
  jc_string *str = (jc_string *)(intptr_t)s;
  char *out = (char *)GC_MALLOC((size_t)str->length * 3 + 1);
  size_t n = 0;
  for (int32_t i = 0; i < str->length; i++) {
    uint32_t c = str->chars[i];
    if (c < 0x80) out[n++] = (char)c;
    else if (c < 0x800) {
      out[n++] = (char)(0xC0 | (c >> 6));
      out[n++] = (char)(0x80 | (c & 0x3F));
    } else {
      out[n++] = (char)(0xE0 | (c >> 12));
      out[n++] = (char)(0x80 | ((c >> 6) & 0x3F));
      out[n++] = (char)(0x80 | (c & 0x3F));
    }
  }
  out[n] = 0;
  return out;
}
static int str_eq(int64_t s, const char *c) {
  if (s == 0 || !c) return 0;
  char *u = to_utf8(s);
  return strcmp(u, c) == 0;
}
static int str_eq_obj(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (a == 0 || b == 0) return 0;
  return jc_str_equals(a, b);
}
int32_t jc_acc_rels_add(int64_t o, int64_t rel);
void jc_acc_states_addAll(int64_t o, int64_t arr);

static void throw_exc(const char *cls, const char *msg) {
  jc_class *k = jc_class_for_name(cls);
  if (!k) k = jc_class_for_name("java/lang/RuntimeException");
  jc_throw_class(k, msg ? msg : "");
}
static int64_t new_obj(const char *name) {
  jc_class *k = jc_class_for_name(name);
  if (!k) return 0;
  return (int64_t)(intptr_t)jc_alloc(k);
}
static void *state_of(int64_t o) {
  if (!o) jc_throw_null();
  return *(void **)((char *)(intptr_t)o + 8);
}
static void *ensure_state(int64_t o, size_t size) {
  if (!o) jc_throw_null();
  void *p = *(void **)((char *)(intptr_t)o + 8);
  if (!p) {
    p = GC_MALLOC(size);
    memset(p, 0, size);
    *(void **)((char *)(intptr_t)o + 8) = p;
  }
  return p;
}
static int64_t new_ref_array(const char *cls, int32_t n) {
  jc_class *k = jc_class_for_name(cls);
  if (!k) return 0;
  return (int64_t)(intptr_t)jc_newarray(k, n, 8);
}
static int32_t array_len(int64_t a) { return a ? ((jc_array *)(intptr_t)a)->length : 0; }
static int64_t array_get(int64_t a, int32_t i) {
  if (!a) return 0;
  jc_array *arr = (jc_array *)(intptr_t)a;
  if (i < 0 || i >= arr->length) return 0;
  return *(int64_t *)(arr->data + (size_t)i * (size_t)arr->elem_size);
}
static void array_set(int64_t a, int32_t i, int64_t v) {
  if (!a) return;
  jc_array *arr = (jc_array *)(intptr_t)a;
  if (i < 0 || i >= arr->length) return;
  *(int64_t *)(arr->data + (size_t)i * (size_t)arr->elem_size) = v;
}

/* --------------------------------------------------------- constants tables */

static const char *role_display[] = {
    "alert", "column header", "canvas", "combo box", "desktop icon", "HTML container",
    "internal frame", "desktop pane", "option pane", "window", "frame", "dialog",
    "color chooser", "directory pane", "file chooser", "filler", "hyperlink", "icon",
    "label", "root pane", "glass pane", "layered pane", "list", "list item", "menu bar",
    "popup menu", "menu", "menu item", "separator", "page tab list", "page tab", "panel",
    "progress bar", "password text", "push button", "toggle button", "check box",
    "radio button", "row header", "scroll pane", "scroll bar", "viewport", "slider",
    "split pane", "table", "text", "tree", "tool bar", "tool tip", "AWT component",
    "swing component", "unknown", "statusbar", "dateeditor", "spinbox", "fontchooser",
    "groupbox", "header", "footer", "paragraph", "ruler", "editbar", "progress monitor",
};
static const char *state_display[] = {
    "active", "pressed", "armed", "busy", "checked", "editable", "expandable",
    "collapsed", "expanded", "enabled", "focusable", "focused", "iconified", "modal",
    "opaque", "resizable", "multiselectable", "selectable", "selected", "showing",
    "visible", "vertical", "horizontal", "single line", "multiple line", "transient",
    "manages descendants", "indeterminate", "truncated",
};
static const char *rel_keys[] = {
    "labelFor", "labeledBy", "memberOf", "controllerFor", "controlledBy",
    "flowsTo", "flowsFrom", "subwindowOf", "parentWindowOf", "embeds",
    "embeddedBy", "childNodeOf", "labelForProperty", "labeledByProperty",
    "memberOfProperty", "controllerForProperty", "controlledByProperty",
    "flowsToProperty", "flowsFromProperty", "subwindowOfProperty",
    "parentWindowOfProperty", "embedsProperty", "embeddedByProperty",
    "childNodeOfProperty",
};
static const char *rel_display[] = {
    "label for", "labeled by", "member of", "controller for", "controlled by",
    "flows to", "flows from", "subwindow of", "parent window of", "embeds",
    "embedded by", "child node of", "label for", "labeled by", "member of",
    "controller for", "controlled by", "flows to", "flows from", "subwindow of",
    "parent window of", "embeds", "embedded by", "child node of",
};
static const char *ctx_consts[] = {
    "AccessibleName", "AccessibleDescription", "AccessibleState", "AccessibleValue",
    "AccessibleSelection", "AccessibleCaret", "AccessibleVisibleData", "AccessibleChild",
    "AccessibleActiveDescendant", "accessibleTableCaptionChanged", "accessibleTableSummaryChanged",
    "accessibleTableModelChanged", "accessibleTableRowHeaderChanged",
    "accessibleTableRowDescriptionChanged", "accessibleTableColumnHeaderChanged",
    "accessibleTableColumnDescriptionChanged", "accessibleActionProperty",
    "AccessibleHypertextOffset", "AccessibleText", "accessibleInvalidateChildren",
    "accessibleTextAttributesChanged", "accessibleComponentBoundsChanged",
};
static const char *action_consts[] = {"toggle expand", "increment", "decrement", "click", "toggle popup"};

int64_t jc_acc_relstr(int32_t idx) {
  if (idx < 0 || idx >= (int32_t)(sizeof(rel_keys) / sizeof(rel_keys[0]))) return 0;
  return str_cstr(rel_keys[idx]);
}
int64_t jc_acc_ctxstr(int32_t idx) {
  if (idx < 0 || idx >= (int32_t)(sizeof(ctx_consts) / sizeof(ctx_consts[0]))) return 0;
  return str_cstr(ctx_consts[idx]);
}
int64_t jc_acc_actstr(int32_t idx) {
  if (idx < 0 || idx >= (int32_t)(sizeof(action_consts) / sizeof(action_consts[0]))) return 0;
  return str_cstr(action_consts[idx]);
}

/* --------------------------------------------------------- AccessibleBundle */

typedef struct acc_bundle {
  int64_t key;
  int32_t kind; /* 0 generic, 1 role, 2 state */
  int32_t id;
} acc_bundle;

static acc_bundle *bundle_of(int64_t o) {
  return (acc_bundle *)state_of(o);
}
static acc_bundle *bundle_ensure(int64_t o) {
  return (acc_bundle *)ensure_state(o, sizeof(acc_bundle));
}

static const char *bundle_display_c(acc_bundle *b) {
  if (!b) return "";
  if (b->kind == 1 && b->id >= 0 &&
      b->id < (int32_t)(sizeof(role_display) / sizeof(role_display[0])))
    return role_display[b->id];
  if (b->kind == 2 && b->id >= 0 &&
      b->id < (int32_t)(sizeof(state_display) / sizeof(state_display[0])))
    return state_display[b->id];
  if (b->key) {
    char *u = to_utf8(b->key);
    for (size_t i = 0; i < sizeof(rel_keys) / sizeof(rel_keys[0]); i++) {
      if (strcmp(u, rel_keys[i]) == 0) return rel_display[i];
    }
    /* Try matching role/state field keys by looking through display names. */
    return u;
  }
  return "";
}

void jc_acc_bundle_init(int64_t o) { (void)bundle_ensure(o); }
void jc_acc_bundle_init_key(int64_t o, int64_t key) {
  acc_bundle *b = bundle_ensure(o);
  b->key = key;
}
int64_t jc_acc_bundle_toDisplayString_locale(int64_t o, int64_t locale) {
  (void)locale;
  acc_bundle *b = bundle_of(o);
  return str_cstr(bundle_display_c(b));
}
int64_t jc_acc_bundle_toDisplayString(int64_t o) {
  acc_bundle *b = bundle_of(o);
  return str_cstr(bundle_display_c(b));
}
int64_t jc_acc_bundle_toString(int64_t o) { return jc_acc_bundle_toDisplayString(o); }

static int64_t g_roles[64];
static int32_t g_roles_init;
static int64_t g_states[32];
static int32_t g_states_init;

static void ensure_roles(void) {
  if (g_roles_init) return;
  g_roles_init = 1;
  int32_t n = (int32_t)(sizeof(role_display) / sizeof(role_display[0]));
  for (int32_t i = 0; i < n && i < 64; i++) {
    int64_t o = new_obj("javax/accessibility/AccessibleRole");
    acc_bundle *b = bundle_ensure(o);
    b->kind = 1;
    b->id = i;
    b->key = str_cstr(role_display[i]);
    g_roles[i] = o;
  }
}
static void ensure_states(void) {
  if (g_states_init) return;
  g_states_init = 1;
  int32_t n = (int32_t)(sizeof(state_display) / sizeof(state_display[0]));
  for (int32_t i = 0; i < n && i < 32; i++) {
    int64_t o = new_obj("javax/accessibility/AccessibleState");
    acc_bundle *b = bundle_ensure(o);
    b->kind = 2;
    b->id = i;
    b->key = str_cstr(state_display[i]);
    g_states[i] = o;
  }
}
int64_t jc_acc_role_of(int32_t idx) {
  ensure_roles();
  int32_t n = (int32_t)(sizeof(role_display) / sizeof(role_display[0]));
  if (idx < 0 || idx >= n) idx = n - 1;
  return g_roles[idx];
}
int64_t jc_acc_state_of(int32_t idx) {
  ensure_states();
  int32_t n = (int32_t)(sizeof(state_display) / sizeof(state_display[0]));
  if (idx < 0 || idx >= n) idx = n - 1;
  return g_states[idx];
}

/* ------------------------------------------------------- AccessibleRelation */

typedef struct acc_relation {
  int64_t key;
  int64_t target;
  int32_t kind;
  int32_t _pad;
} acc_relation;

static acc_relation *relation_of(int64_t o) {
  acc_relation *r = (acc_relation *)state_of(o);
  if (!r) jc_throw_null();
  return r;
}
static acc_relation *relation_ensure(int64_t o) {
  return (acc_relation *)ensure_state(o, sizeof(acc_relation));
}
static int64_t copy_obj_array(int64_t src) {
  int32_t n = array_len(src);
  int64_t out = new_ref_array("[Ljava/lang/Object;", n);
  for (int32_t i = 0; i < n; i++) array_set(out, i, array_get(src, i));
  return out;
}
void jc_acc_relation_init_key(int64_t o, int64_t key) {
  acc_relation *r = relation_ensure(o);
  r->key = key;
  r->target = new_ref_array("[Ljava/lang/Object;", 0);
}
void jc_acc_relation_init_obj(int64_t o, int64_t key, int64_t target) {
  acc_relation *r = relation_ensure(o);
  r->key = key;
  if (target != 0) {
    r->target = new_ref_array("[Ljava/lang/Object;", 1);
    array_set(r->target, 0, target);
  } else {
    r->target = new_ref_array("[Ljava/lang/Object;", 0);
  }
}
void jc_acc_relation_init_arr(int64_t o, int64_t key, int64_t target) {
  acc_relation *r = relation_ensure(o);
  r->key = key;
  r->target = target ? copy_obj_array(target) : new_ref_array("[Ljava/lang/Object;", 0);
}
int64_t jc_acc_relation_getKey(int64_t o) { return relation_of(o)->key; }
int64_t jc_acc_relation_getTarget(int64_t o) { return copy_obj_array(relation_of(o)->target); }
void jc_acc_relation_setTarget_obj(int64_t o, int64_t target) {
  acc_relation *r = relation_of(o);
  if (target != 0) {
    r->target = new_ref_array("[Ljava/lang/Object;", 1);
    array_set(r->target, 0, target);
  } else {
    r->target = new_ref_array("[Ljava/lang/Object;", 0);
  }
}
void jc_acc_relation_setTarget_arr(int64_t o, int64_t target) {
  acc_relation *r = relation_of(o);
  r->target = target ? copy_obj_array(target) : new_ref_array("[Ljava/lang/Object;", 0);
}

/* ---------------------------------------------------- AccessibleRelationSet */

typedef struct acc_relset {
  int64_t *items;
  int32_t n, cap;
} acc_relset;

static acc_relset *relset_ensure(int64_t o) {
  return (acc_relset *)ensure_state(o, sizeof(acc_relset));
}
static acc_relset *relset_of(int64_t o) {
  acc_relset *s = (acc_relset *)state_of(o);
  if (!s) jc_throw_null();
  return s;
}
static int relset_find_key(acc_relset *s, int64_t key) {
  for (int32_t i = 0; i < s->n; i++) {
    acc_relation *r = relation_of(s->items[i]);
    if (str_eq_obj(r->key, key)) return i;
  }
  return -1;
}
void jc_acc_rels_init(int64_t o) { (void)relset_ensure(o); }
void jc_acc_rels_init_arr(int64_t o, int64_t arr) {
  acc_relset *s = relset_ensure(o);
  int32_t n = array_len(arr);
  for (int32_t i = 0; i < n; i++) jc_acc_rels_add(o, array_get(arr, i));
}
int32_t jc_acc_rels_add(int64_t o, int64_t rel) {
  acc_relset *s = relset_ensure(o);
  if (!rel) return 0;
  acc_relation *r = relation_of(rel);
  int idx = relset_find_key(s, r->key);
  if (idx >= 0) {
    s->items[idx] = rel;
    return 0;
  }
  if (s->n == s->cap) {
    int32_t nc = s->cap ? s->cap * 2 : 4;
    int64_t *ni = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)nc);
    if (s->n > 0) memcpy(ni, s->items, sizeof(int64_t) * (size_t)s->n);
    s->items = ni;
    s->cap = nc;
  }
  s->items[s->n++] = rel;
  return 1;
}
void jc_acc_rels_addAll(int64_t o, int64_t arr) {
  int32_t n = array_len(arr);
  for (int32_t i = 0; i < n; i++) jc_acc_rels_add(o, array_get(arr, i));
}
int32_t jc_acc_rels_remove(int64_t o, int64_t rel) {
  acc_relset *s = relset_ensure(o);
  if (!rel) return 0;
  int idx = relset_find_key(s, relation_of(rel)->key);
  if (idx < 0) return 0;
  for (int32_t i = idx + 1; i < s->n; i++) s->items[i - 1] = s->items[i];
  s->n--;
  return 1;
}
void jc_acc_rels_clear(int64_t o) { relset_ensure(o)->n = 0; }
int32_t jc_acc_rels_size(int64_t o) { return relset_of(o)->n; }
int32_t jc_acc_rels_contains(int64_t o, int64_t key) {
  return relset_find_key(relset_of(o), key) >= 0;
}
int64_t jc_acc_rels_get(int64_t o, int64_t key) {
  acc_relset *s = relset_of(o);
  int idx = relset_find_key(s, key);
  return idx >= 0 ? s->items[idx] : 0;
}
int64_t jc_acc_rels_toArray(int64_t o) {
  acc_relset *s = relset_of(o);
  int64_t arr = new_ref_array("[Ljavax/accessibility/AccessibleRelation;", s->n);
  for (int32_t i = 0; i < s->n; i++) array_set(arr, i, s->items[i]);
  return arr;
}
int64_t jc_acc_rels_toString(int64_t o) {
  acc_relset *s = relset_of(o);
  int64_t sb = jc_sb_new();
  for (int32_t i = 0; i < s->n; i++) {
    if (i) jc_sb_append_char(sb, ',');
    jc_sb_append_str(sb, jc_acc_bundle_toString(s->items[i]));
  }
  return jc_sb_to_string(sb);
}

/* ------------------------------------------------------ AccessibleStateSet */

typedef struct acc_stateset {
  int64_t *items;
  int32_t n, cap;
} acc_stateset;

static acc_stateset *stateset_ensure(int64_t o) {
  return (acc_stateset *)ensure_state(o, sizeof(acc_stateset));
}
static acc_stateset *stateset_of(int64_t o) {
  acc_stateset *s = (acc_stateset *)state_of(o);
  if (!s) jc_throw_null();
  return s;
}
static int stateset_find(acc_stateset *s, int64_t st) {
  if (!st) return -1;
  for (int32_t i = 0; i < s->n; i++) {
    if (s->items[i] == st) return i;
    if (str_eq_obj(s->items[i], st)) return i;
  }
  return -1;
}
void jc_acc_states_init(int64_t o) { (void)stateset_ensure(o); }
void jc_acc_states_init_arr(int64_t o, int64_t arr) {
  (void)stateset_ensure(o);
  jc_acc_states_addAll(o, arr);
}
int32_t jc_acc_states_add(int64_t o, int64_t st) {
  acc_stateset *s = stateset_ensure(o);
  if (!st) return 0;
  if (stateset_find(s, st) >= 0) return 0;
  if (s->n == s->cap) {
    int32_t nc = s->cap ? s->cap * 2 : 4;
    int64_t *ni = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)nc);
    if (s->n > 0) memcpy(ni, s->items, sizeof(int64_t) * (size_t)s->n);
    s->items = ni;
    s->cap = nc;
  }
  s->items[s->n++] = st;
  return 1;
}
void jc_acc_states_addAll(int64_t o, int64_t arr) {
  int32_t n = array_len(arr);
  for (int32_t i = 0; i < n; i++) jc_acc_states_add(o, array_get(arr, i));
}
int32_t jc_acc_states_remove(int64_t o, int64_t st) {
  acc_stateset *s = stateset_ensure(o);
  int idx = stateset_find(s, st);
  if (idx < 0) return 0;
  for (int32_t i = idx + 1; i < s->n; i++) s->items[i - 1] = s->items[i];
  s->n--;
  return 1;
}
void jc_acc_states_clear(int64_t o) { stateset_ensure(o)->n = 0; }
int32_t jc_acc_states_contains(int64_t o, int64_t st) {
  return stateset_find(stateset_of(o), st) >= 0;
}
int64_t jc_acc_states_toArray(int64_t o) {
  acc_stateset *s = stateset_of(o);
  int64_t arr = new_ref_array("[Ljavax/accessibility/AccessibleState;", s->n);
  for (int32_t i = 0; i < s->n; i++) array_set(arr, i, s->items[i]);
  return arr;
}
int64_t jc_acc_states_toString(int64_t o) {
  acc_stateset *s = stateset_of(o);
  if (s->n == 0) return str_cstr("null");
  int64_t sb = jc_sb_new();
  for (int32_t i = 0; i < s->n; i++) {
    if (i) jc_sb_append_char(sb, ',');
    jc_sb_append_str(sb, jc_acc_bundle_toString(s->items[i]));
  }
  return jc_sb_to_string(sb);
}

/* ------------------------------------------------------ AccessibleContext */

typedef struct acc_pc_support {
  int64_t source;
  int32_t nglob, capglob;
  int64_t *glob;
} acc_pc_support;

typedef struct acc_context {
  int64_t name;
  int64_t desc;
  int64_t parent;
  acc_pc_support listeners;
} acc_context;

static acc_context *ctx_of(int64_t o) {
  acc_context *c = (acc_context *)state_of(o);
  if (!c) {
    c = (acc_context *)ensure_state(o, sizeof(acc_context));
  }
  if (c->listeners.source == 0) c->listeners.source = o;
  return c;
}
void jc_acc_ctx_init(int64_t o) { (void)ctx_of(o); }
int64_t jc_acc_ctx_getName(int64_t o) { return ctx_of(o)->name; }
void jc_acc_ctx_setName(int64_t o, int64_t v) { ctx_of(o)->name = v; }
int64_t jc_acc_ctx_getDescription(int64_t o) { return ctx_of(o)->desc; }
void jc_acc_ctx_setDescription(int64_t o, int64_t v) { ctx_of(o)->desc = v; }
int64_t jc_acc_ctx_getParent(int64_t o) { return ctx_of(o)->parent; }
void jc_acc_ctx_setParent(int64_t o, int64_t p) { ctx_of(o)->parent = p; }
int64_t jc_acc_ctx_getRole_base(int64_t o) { (void)o; return 0; }
int64_t jc_acc_ctx_getStateSet_base(int64_t o) { (void)o; return 0; }
int32_t jc_acc_ctx_getIndexInParent_base(int64_t o) { (void)o; return -1; }
int32_t jc_acc_ctx_getChildrenCount_base(int64_t o) { (void)o; return 0; }
int64_t jc_acc_ctx_getChild_base(int64_t o, int32_t i) { (void)o; (void)i; return 0; }
int64_t jc_acc_ctx_getLocale_base(int64_t o) { (void)o; return 0; }
int64_t jc_acc_ctx_getAction(int64_t o) { (void)o; return 0; }
int64_t jc_acc_ctx_getComponent(int64_t o) { (void)o; return 0; }
int64_t jc_acc_ctx_getSelection(int64_t o) { (void)o; return 0; }
int64_t jc_acc_ctx_getText(int64_t o) { (void)o; return 0; }
int64_t jc_acc_ctx_getEditableText(int64_t o) { (void)o; return 0; }
int64_t jc_acc_ctx_getValue(int64_t o) { (void)o; return 0; }
int64_t jc_acc_ctx_getIcon(int64_t o) { (void)o; return 0; }
int64_t jc_acc_ctx_getRelationSet(int64_t o) { (void)o; return 0; }
int64_t jc_acc_ctx_getTable(int64_t o) { (void)o; return 0; }

/* dispatch helpers: try a compiled override before the base result */
int64_t jc_acc_ctx_dispatch_getRole(int64_t o) {
  int64_t out = 0;
  if (jc_reflect_try_invoke(o, "getAccessibleRole", 0, NULL, &out)) return out;
  return 0;
}
int64_t jc_acc_ctx_dispatch_getStateSet(int64_t o) {
  int64_t out = 0;
  if (jc_reflect_try_invoke(o, "getAccessibleStateSet", 0, NULL, &out)) return out;
  return 0;
}
int32_t jc_acc_ctx_dispatch_getIndexInParent(int64_t o) {
  int64_t out = 0;
  if (jc_reflect_try_invoke(o, "getAccessibleIndexInParent", 0, NULL, &out)) return (int32_t)out;
  return -1;
}
int32_t jc_acc_ctx_dispatch_getChildrenCount(int64_t o) {
  int64_t out = 0;
  if (jc_reflect_try_invoke(o, "getAccessibleChildrenCount", 0, NULL, &out)) return (int32_t)out;
  return 0;
}
int64_t jc_acc_ctx_dispatch_getChild(int64_t o, int32_t i) {
  int64_t arg = (int64_t)i;
  int64_t out = 0;
  if (jc_reflect_try_invoke(o, "getAccessibleChild", 1, &arg, &out)) return out;
  return 0;
}
int64_t jc_acc_ctx_dispatch_getLocale(int64_t o) {
  int64_t out = 0;
  if (jc_reflect_try_invoke(o, "getLocale", 0, NULL, &out)) return out;
  return 0;
}

static void acc_add_listener(acc_pc_support *s, int64_t l) {
  if (!l) return;
  for (int32_t i = 0; i < s->nglob; i++) if (s->glob[i] == l) return;
  if (s->nglob == s->capglob) {
    int32_t nc = s->capglob ? s->capglob * 2 : 4;
    int64_t *ni = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)nc);
    if (s->nglob > 0) memcpy(ni, s->glob, sizeof(int64_t) * (size_t)s->nglob);
    s->glob = ni;
    s->capglob = nc;
  }
  s->glob[s->nglob++] = l;
}
static void acc_remove_listener(acc_pc_support *s, int64_t l) {
  for (int32_t i = 0; i < s->nglob;) {
    if (s->glob[i] == l) {
      for (int32_t j = i + 1; j < s->nglob; j++) s->glob[j - 1] = s->glob[j];
      s->nglob--;
    } else i++;
  }
}
void jc_acc_ctx_addListener(int64_t o, int64_t l) { acc_add_listener(&ctx_of(o)->listeners, l); }
void jc_acc_ctx_removeListener(int64_t o, int64_t l) { acc_remove_listener(&ctx_of(o)->listeners, l); }

static int32_t acc_obj_equals(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (!a || !b) return 0;
  jc_class *k = jc_class_of(a);
  if (k == jc_class_for_name("java/lang/String")) return jc_str_equals(a, b);
  if (k == jc_class_for_name("java/lang/Integer") || k == jc_class_for_name("java/lang/Boolean") ||
      k == jc_class_for_name("java/lang/Long") || k == jc_class_for_name("java/lang/Short") ||
      k == jc_class_for_name("java/lang/Byte") || k == jc_class_for_name("java/lang/Character") ||
      k == jc_class_for_name("java/lang/Float") || k == jc_class_for_name("java/lang/Double"))
    return jc_obj_equals(a, b);
  return jc_obj_equals(a, b);
}

static int64_t make_pc_event(int64_t source, int64_t name, int64_t oldv, int64_t newv) {
  int64_t e = new_obj("java/beans/PropertyChangeEvent");
  int64_t *st = (int64_t *)GC_MALLOC(sizeof(int64_t) * 6);
  st[0] = source;
  st[1] = name;
  st[2] = oldv;
  st[3] = newv;
  st[4] = 0;
  st[5] = 0;
  *(int64_t **)((char *)(intptr_t)e + 16) = st;
  *(int64_t *)((char *)(intptr_t)e + 8) = source;
  return e;
}

void jc_acc_ctx_firePropertyChange(int64_t o, int64_t name, int64_t oldv, int64_t newv) {
  acc_context *c = ctx_of(o);
  if (oldv != 0 && newv != 0 && acc_obj_equals(oldv, newv)) return;
  int64_t evt = make_pc_event(o, name, oldv, newv);
  jc_class *iface = jc_class_for_name("java/beans/PropertyChangeListener");
  for (int32_t i = 0; i < c->listeners.nglob; i++) {
    int64_t l = c->listeners.glob[i];
    void *fn = jc_itab_lookup_opt(jc_class_of(l), iface, "propertyChange",
                                  "(Ljava/beans/PropertyChangeEvent;)V");
    if (fn) ((void (*)(int64_t, int64_t))fn)(l, evt);
  }
}

/* --------------------------------------------------------- AccessibleHyperlink */

static int64_t hyperlink_call0(int64_t o, const char *name, int32_t *ok) {
  int64_t out = 0;
  *ok = jc_reflect_try_invoke(o, name, 0, NULL, &out);
  return out;
}
static int64_t hyperlink_call1(int64_t o, const char *name, int32_t arg, int32_t *ok) {
  int64_t a = (int64_t)arg;
  int64_t out = 0;
  *ok = jc_reflect_try_invoke(o, name, 1, &a, &out);
  return out;
}
void jc_acc_hyperlink_init(int64_t o) { (void)o; }
void jc_acc_hyperlink_dispatch_init(int64_t o) { (void)o; }
int32_t jc_acc_hyperlink_isValid_base(int64_t o) { (void)o; return 0; }
int32_t jc_acc_hyperlink_dispatch_isValid(int64_t o) {
  int32_t ok = 0;
  int64_t r = hyperlink_call0(o, "isValid", &ok);
  return ok ? (r != 0) : 0;
}
int32_t jc_acc_hyperlink_count_base(int64_t o) { (void)o; return 0; }
int32_t jc_acc_hyperlink_dispatch_count(int64_t o) {
  int32_t ok = 0;
  int64_t r = hyperlink_call0(o, "getAccessibleActionCount", &ok);
  return ok ? r : 0;
}
int32_t jc_acc_hyperlink_do_base(int64_t o, int32_t i) { (void)o; (void)i; return 0; }
int32_t jc_acc_hyperlink_dispatch_do(int64_t o, int32_t i) {
  int32_t ok = 0;
  int64_t r = hyperlink_call1(o, "doAccessibleAction", i, &ok);
  return ok ? (r != 0) : 0;
}
int64_t jc_acc_hyperlink_desc_base(int64_t o, int32_t i) { (void)o; (void)i; return 0; }
int64_t jc_acc_hyperlink_dispatch_desc(int64_t o, int32_t i) {
  int32_t ok = 0;
  int64_t r = hyperlink_call1(o, "getAccessibleActionDescription", i, &ok);
  return ok ? r : 0;
}
int64_t jc_acc_hyperlink_obj_base(int64_t o, int32_t i) { (void)o; (void)i; return 0; }
int64_t jc_acc_hyperlink_dispatch_obj(int64_t o, int32_t i) {
  int32_t ok = 0;
  int64_t r = hyperlink_call1(o, "getAccessibleActionObject", i, &ok);
  return ok ? r : 0;
}
int64_t jc_acc_hyperlink_anchor_base(int64_t o, int32_t i) { (void)o; (void)i; return 0; }
int64_t jc_acc_hyperlink_dispatch_anchor(int64_t o, int32_t i) {
  int32_t ok = 0;
  int64_t r = hyperlink_call1(o, "getAccessibleActionAnchor", i, &ok);
  return ok ? r : 0;
}
int32_t jc_acc_hyperlink_start_base(int64_t o) { (void)o; return -1; }
int32_t jc_acc_hyperlink_dispatch_start(int64_t o) {
  int32_t ok = 0;
  int64_t r = hyperlink_call0(o, "getStartIndex", &ok);
  return ok ? r : -1;
}
int32_t jc_acc_hyperlink_end_base(int64_t o) { (void)o; return -1; }
int32_t jc_acc_hyperlink_dispatch_end(int64_t o) {
  int32_t ok = 0;
  int64_t r = hyperlink_call0(o, "getEndIndex", &ok);
  return ok ? r : -1;
}

/* text/attribute sequences: fields are 8-byte slots on this runtime. */
void jc_acc_textseq_init(int64_t o, int32_t start, int32_t end, int64_t text) {
  *(int64_t *)((char *)(intptr_t)o + 8) = start;
  *(int64_t *)((char *)(intptr_t)o + 16) = end;
  *(int64_t *)((char *)(intptr_t)o + 24) = text;
}
void jc_acc_attrseq_init(int64_t o, int32_t start, int32_t end, int64_t attrs) {
  *(int64_t *)((char *)(intptr_t)o + 8) = start;
  *(int64_t *)((char *)(intptr_t)o + 16) = end;
  *(int64_t *)((char *)(intptr_t)o + 24) = attrs;
}

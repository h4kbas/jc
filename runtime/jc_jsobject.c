/* netscape.javascript.JSObject bridge runtime for jc. Java-side subclasses
 * and runtime-created bridge objects share this dispatch. */
#include "jc.h"

#include <stdint.h>
#include <string.h>

#ifndef JC_NO_GC
#include <gc.h>
#endif

typedef struct {
  int64_t members;
  int64_t slots;
} DlJsState;

static int64_t js_obj(const char *cls) {
  jc_class *k = jc_class_for_name(cls);
  if (k == NULL) return 0;
  return (int64_t)(intptr_t)jc_alloc(k);
}

static int64_t js_map_new(void) {
  int64_t o = js_obj("java/util/LinkedHashMap");
  if (o) jc_map_init(o);
  return o;
}

static int64_t js_array(const char *cls, int32_t n) {
  jc_class *k = jc_class_for_name(cls);
  if (k == NULL) k = jc_class_for_name("[Ljava/lang/Object;");
  if (k == NULL) return 0;
  return (int64_t)(intptr_t)jc_newarray(k, n, 8);
}

static int32_t js_alen(int64_t a) { return a ? ((jc_array *)(intptr_t)a)->length : 0; }
static int64_t js_aget(int64_t a, int32_t i) {
  if (!a) return 0;
  jc_array *arr = (jc_array *)(intptr_t)a;
  if (i < 0 || i >= arr->length) return 0;
  return ((int64_t *)((char *)arr + sizeof(jc_array)))[i];
}
static void js_aset(int64_t a, int32_t i, int64_t v) {
  if (!a) return;
  jc_array *arr = (jc_array *)(intptr_t)a;
  if (i < 0 || i >= arr->length) return;
  ((int64_t *)((char *)arr + sizeof(jc_array)))[i] = v;
}

static int64_t js_box_int(int32_t v) {
  return jc_box(jc_class_for_name("java/lang/Integer"), (int64_t)v);
}

static DlJsState *js_state(int64_t o) {
  if (o == 0) jc_throw_null();
  DlJsState *st = *(DlJsState **)((char *)(intptr_t)o + 8);
  if (st == NULL) {
    st = (DlJsState *)GC_MALLOC(sizeof(DlJsState));
    memset(st, 0, sizeof *st);
    st->members = js_map_new();
    st->slots = js_map_new();
    *(DlJsState **)((char *)(intptr_t)o + 8) = st;
  }
  if (st->members == 0) st->members = js_map_new();
  if (st->slots == 0) st->slots = js_map_new();
  return st;
}

static int64_t js_invoke_member(int64_t member, int64_t recv, int32_t argc, int64_t *args) {
  int64_t arr = js_array("[Ljava/lang/Object;", argc);
  for (int32_t i = 0; i < argc; i++) js_aset(arr, i, args[i]);
  return jc_reflect_method_invoke(member, recv, arr);
}

/* Call a concrete Java subclass override when present. */
static int32_t js_call_concrete(int64_t obj, const char *name, const char *desc,
                                int32_t argc, int64_t *args, int64_t *out) {
  if (obj == 0) return 0;
  jc_class *k = jc_class_of(obj);
  if (k == NULL || k->name == NULL) return 0;
  if (strcmp(k->name, "netscape/javascript/JSObject") == 0) return 0;
  int64_t m = jc_reflect_method_member(k, name, desc);
  if (m == 0) return 0;
  *out = js_invoke_member(m, obj, argc, args);
  return 1;
}

void jc_jsobject_noop(int64_t o) { (void)o; }

int64_t jc_jsobject_call(int64_t o, int64_t name, int64_t args) {
  int64_t out = 0;
  if (js_call_concrete(o, "call", "(Ljava/lang/String;[Ljava/lang/Object;)Ljava/lang/Object;", 2, (int64_t[]){name, args}, &out)) return out;
  if (name == 0) jc_throw_class(jc_class_for_name("java/lang/NullPointerException"), "methodName");
  DlJsState *st = js_state(o);
  int64_t fn = jc_map_get(st->members, name);
  (void)fn;
  return 0;
}

int64_t jc_jsobject_eval(int64_t o, int64_t script) {
  int64_t out = 0;
  if (js_call_concrete(o, "eval", "(Ljava/lang/String;)Ljava/lang/Object;", 1, &script, &out)) return out;
  if (script == 0) jc_throw_class(jc_class_for_name("java/lang/NullPointerException"), "s");
  /* A minimal literal evaluator: return the script text itself when no
   * JavaScript engine is present, matching bridge fallback behavior. */
  return script;
}

int64_t jc_jsobject_getMember(int64_t o, int64_t name) {
  int64_t out = 0;
  if (js_call_concrete(o, "getMember", "(Ljava/lang/String;)Ljava/lang/Object;", 1, &name, &out)) return out;
  if (name == 0) jc_throw_class(jc_class_for_name("java/lang/NullPointerException"), "name");
  DlJsState *st = js_state(o);
  return jc_map_get(st->members, name);
}

void jc_jsobject_setMember(int64_t o, int64_t name, int64_t value) {
  int64_t out = 0;
  if (js_call_concrete(o, "setMember", "(Ljava/lang/String;Ljava/lang/Object;)V", 2, (int64_t[]){name, value}, &out)) return;
  if (name == 0) jc_throw_class(jc_class_for_name("java/lang/NullPointerException"), "name");
  DlJsState *st = js_state(o);
  jc_map_put(st->members, name, value);
}

void jc_jsobject_removeMember(int64_t o, int64_t name) {
  int64_t out = 0;
  if (js_call_concrete(o, "removeMember", "(Ljava/lang/String;)V", 1, &name, &out)) return;
  if (name == 0) jc_throw_class(jc_class_for_name("java/lang/NullPointerException"), "name");
  DlJsState *st = js_state(o);
  jc_map_remove(st->members, name);
}

int64_t jc_jsobject_getSlot(int64_t o, int32_t index) {
  int64_t out = 0;
  int64_t boxed = js_box_int(index);
  if (js_call_concrete(o, "getSlot", "(I)Ljava/lang/Object;", 1, &boxed, &out)) return out;
  DlJsState *st = js_state(o);
  return jc_map_get(st->slots, boxed);
}

void jc_jsobject_setSlot(int64_t o, int32_t index, int64_t value) {
  int64_t out = 0;
  int64_t boxed = js_box_int(index);
  if (js_call_concrete(o, "setSlot", "(ILjava/lang/Object;)V", 2, (int64_t[]){boxed, value}, &out)) return;
  DlJsState *st = js_state(o);
  jc_map_put(st->slots, boxed, value);
}

void jc_jsobject_exc_init0(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_throwable_init(o, 0);
}
void jc_jsobject_exc_init(int64_t o, int64_t msg) {
  if (o == 0) jc_throw_null();
  jc_throwable_init(o, msg);
}
void jc_jsobject_exc_init_cause(int64_t o, int64_t cause) {
  if (o == 0) jc_throw_null();
  jc_throwable_init_cause_only(o, cause);
}

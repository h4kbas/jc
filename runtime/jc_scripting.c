/* javax.script runtime: ScriptEngineManager, script engine surface,
 * contexts, bindings and exceptions. */
#include "jc.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef JC_NO_GC
#include <gc.h>
#endif

static int64_t sc_str(const char *s) {
  if (s == NULL) s = "";
  return jc_string_from_utf8(s, (int32_t)strlen(s));
}

static char *sc_utf8(int64_t s) {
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
  out[n] = '\0';
  return out;
}

static void sc_throw(const char *cls, const char *msg) {
  jc_class *k = jc_class_for_name(cls);
  if (k == NULL) k = jc_class_for_name("java/lang/RuntimeException");
  jc_throw_class(k, msg);
}

static int64_t sc_obj(const char *cls) {
  jc_class *k = jc_class_for_name(cls);
  if (k == NULL) return 0;
  return (int64_t)(intptr_t)jc_alloc(k);
}

static int64_t sc_list_new(void) {
  int64_t o = sc_obj("java/util/ArrayList");
  if (o) jc_list_init(o);
  return o;
}

static int64_t sc_map_new(void) {
  int64_t o = sc_obj("java/util/LinkedHashMap");
  if (o) jc_map_init(o);
  return o;
}

static int64_t sc_set_new(void) {
  int64_t o = sc_obj("java/util/LinkedHashSet");
  if (o) jc_hashset_init(o);
  return o;
}

static int64_t sc_array(const char *cls, int32_t n) {
  jc_class *k = jc_class_for_name(cls);
  if (k == NULL) k = jc_class_for_name("[Ljava/lang/Object;");
  if (k == NULL) return 0;
  return (int64_t)(intptr_t)jc_newarray(k, n, 8);
}

static int32_t sc_alen(int64_t a) { return a ? ((jc_array *)(intptr_t)a)->length : 0; }
static int64_t sc_aget(int64_t a, int32_t i) {
  if (!a) return 0;
  jc_array *arr = (jc_array *)(intptr_t)a;
  if (i < 0 || i >= arr->length) return 0;
  int64_t *slots = (int64_t *)((char *)arr + sizeof(jc_array));
  return slots[i];
}
static void sc_aset(int64_t a, int32_t i, int64_t v) {
  if (!a) return;
  jc_array *arr = (jc_array *)(intptr_t)a;
  if (i < 0 || i >= arr->length) return;
  int64_t *slots = (int64_t *)((char *)arr + sizeof(jc_array));
  slots[i] = v;
}

static int64_t sc_box_int(int32_t v) {
  return jc_box(jc_class_for_name("java/lang/Integer"), (int64_t)v);
}

static int64_t sc_unbox(int64_t o) {
  if (o == 0) return 0;
  return jc_unbox(o);
}

static int64_t sc_invoke_member(int64_t member, int64_t recv, int32_t argc, int64_t *args) {
  int64_t arr = sc_array("[Ljava/lang/Object;", argc);
  for (int32_t i = 0; i < argc; i++) sc_aset(arr, i, args[i]);
  return jc_reflect_method_invoke(member, recv, arr);
}

/* Invoke a compiled Java implementation if the concrete receiver has one. */
static int32_t sc_call_concrete(int64_t obj, const char *name, const char *desc,
                                int32_t argc, int64_t *args, int64_t *out) {
  if (obj == 0) return 0;
  jc_class *k = jc_class_of(obj);
  if (k == NULL) return 0;
  int64_t m = jc_reflect_method_member(k, name, desc);
  if (m == 0) return 0;
  *out = sc_invoke_member(m, obj, argc, args);
  return 1;
}

static int32_t sc_call_concrete1(int64_t obj, const char *name, const char *desc,
                                 int64_t a0, int64_t *out) {
  int64_t args[1] = {a0};
  return sc_call_concrete(obj, name, desc, 1, args, out);
}

static int32_t sc_call_concrete2(int64_t obj, const char *name, const char *desc,
                                 int64_t a0, int64_t a1, int64_t *out) {
  int64_t args[2] = {a0, a1};
  return sc_call_concrete(obj, name, desc, 2, args, out);
}

static int32_t sc_call_concrete0(int64_t obj, const char *name, const char *desc,
                                 int64_t *out) {
  return sc_call_concrete(obj, name, desc, 0, NULL, out);
}

static int64_t sc_invoke_direct(int64_t obj, const char *name, const char *desc,
                                int32_t argc, int64_t *args) {
  int64_t out = 0;
  if (sc_call_concrete(obj, name, desc, argc, args, &out)) return out;
  jc_class *k = jc_class_of(obj);
  if (k == NULL) return 0;
  int64_t m = jc_reflect_method_member(k, name, desc);
  if (m != 0) return sc_invoke_member(m, obj, argc, args);
  return 0;
}

/* ------------------------------------------------------------ script strings */

static const char *sc_const_strings[7] = {
  "javax.script.argv", "javax.script.filename", "javax.script.engine",
  "javax.script.engine_version", "javax.script.name", "javax.script.language",
  "javax.script.language_version",
};

int64_t jc_script_const_string(int32_t idx) {
  if (idx < 0 || idx >= 7) return sc_str("");
  return sc_str(sc_const_strings[idx]);
}

/* ----------------------------------------------------------- SimpleBindings */

static int64_t sc_bindings_map_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_class *k = jc_class_of(o);
  if (k != NULL && k->name != NULL && strcmp(k->name, "javax/script/SimpleBindings") == 0) {
    int64_t m = *(int64_t *)((char *)(intptr_t)o + 8);
    if (m == 0) {
      m = sc_map_new();
      *(int64_t *)((char *)(intptr_t)o + 8) = m;
    }
    return m;
  }
  return o;
}

int64_t jc_script_bindings_map(int64_t o) { return sc_bindings_map_of(o); }

void jc_script_sb_init(int64_t o) {
  if (o == 0) jc_throw_null();
  *(int64_t *)((char *)(intptr_t)o + 8) = sc_map_new();
}

void jc_script_sb_init_map(int64_t o, int64_t src) {
  if (o == 0) jc_throw_null();
  int64_t m = sc_map_new();
  *(int64_t *)((char *)(intptr_t)o + 8) = m;
  if (src == 0) jc_throw_class(jc_class_for_name("java/lang/NullPointerException"), "map");
  int64_t k = (int64_t)(intptr_t)jc_class_of(src) == 0 ? 0 : 0;
  (void)k;
  if (jc_class_of(src) == jc_class_for_name("javax/script/SimpleBindings")) {
    jc_map_put_all(m, sc_bindings_map_of(src));
  } else {
    /* Iterate the source map through its own entrySet/keySet interface. */
    int64_t keys = jc_reflect_method_member(jc_class_of(src), "keySet", "()Ljava/util/Set;");
    if (keys != 0) {
      int64_t ks = sc_invoke_member(keys, src, 0, NULL);
      int64_t it = jc_coll_iterator(ks);
      while (jc_iter_hasNext(it)) {
        int64_t key = jc_iter_next(it);
        int64_t gm = jc_reflect_method_member(jc_class_of(src), "get", "(Ljava/lang/Object;)Ljava/lang/Object;");
        if (gm != 0) {
          int64_t av[1] = {key};
          int64_t val = sc_invoke_member(gm, src, 1, av);
          jc_map_put(m, key, val);
        }
      }
    } else {
      jc_map_put_all(m, src);
    }
  }
}

/* Bindings dispatch: custom compiled implementations override SimpleBindings. */
static int32_t sc_bind_override(int64_t o, const char *name, const char *desc,
                                int32_t argc, int64_t *args, int64_t *out) {
  jc_class *k = jc_class_of(o);
  if (k == NULL || k->name == NULL) return 0;
  if (strcmp(k->name, "javax/script/SimpleBindings") == 0) return 0;
  return sc_call_concrete(o, name, desc, argc, args, out);
}

int64_t jc_script_bindings_put(int64_t o, int64_t key, int64_t val) {
  if (o == 0) jc_throw_null();
  if (key == 0) jc_throw_class(jc_class_for_name("java/lang/NullPointerException"), "key");
  int64_t out = 0;
  if (sc_bind_override(o, "put", "(Ljava/lang/String;Ljava/lang/Object;)Ljava/lang/Object;", 2, (int64_t[]){key, val}, &out)) return out;
  if (sc_bind_override(o, "put", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;", 2, (int64_t[]){key, val}, &out)) return out;
  return jc_map_put(sc_bindings_map_of(o), key, val);
}

int64_t jc_script_bindings_put_obj(int64_t o, int64_t key, int64_t val) {
  if (o == 0) jc_throw_null();
  jc_class *kc = key ? jc_class_of(key) : NULL;
  if (key == 0 || (kc != NULL && kc != jc_class_for_name("java/lang/String"))) {
    sc_throw("java/lang/ClassCastException", "key is not a String");
  }
  return jc_script_bindings_put(o, key, val);
}

void jc_script_bindings_putAll(int64_t o, int64_t other) {
  if (o == 0 || other == 0) jc_throw_null();
  int64_t out = 0;
  if (sc_bind_override(o, "putAll", "(Ljava/util/Map;)V", 1, &other, &out)) return;
  int64_t keys = jc_map_keySet(other);
  int64_t it = jc_coll_iterator(keys);
  while (jc_iter_hasNext(it)) {
    int64_t k = jc_iter_next(it);
    jc_script_bindings_put(o, k, jc_map_get(other, k));
  }
}

void jc_script_bindings_clear(int64_t o) {
  if (o == 0) jc_throw_null();
  int64_t out = 0;
  if (sc_bind_override(o, "clear", "()V", 0, NULL, &out)) return;
  int64_t m = sc_bindings_map_of(o);
  if (m != 0 && jc_class_of(m) == jc_class_for_name("java/lang/Object")) return;
  /* Clear through key removal to support all map implementations. */
  int64_t keys = jc_map_keySet(m);
  int64_t it = jc_coll_iterator(keys);
  while (jc_iter_hasNext(it)) {
    int64_t k = jc_iter_next(it);
    jc_map_remove(m, k);
  }
}

int32_t jc_script_bindings_containsKey(int64_t o, int64_t key) {
  if (o == 0) jc_throw_null();
  jc_class *kc = key ? jc_class_of(key) : NULL;
  if (key != 0 && kc != NULL && kc != jc_class_for_name("java/lang/String"))
    sc_throw("java/lang/ClassCastException", "key is not a String");
  int64_t out = 0;
  if (sc_bind_override(o, "containsKey", "(Ljava/lang/Object;)Z", 1, &key, &out)) return (int32_t)sc_unbox(out);
  return key != 0 && jc_map_contains(sc_bindings_map_of(o), key);
}

int32_t jc_script_bindings_containsValue(int64_t o, int64_t val) {
  if (o == 0) jc_throw_null();
  int64_t out = 0;
  if (sc_bind_override(o, "containsValue", "(Ljava/lang/Object;)Z", 1, &val, &out)) return (int32_t)sc_unbox(out);
  return jc_map_contains_value(sc_bindings_map_of(o), val);
}

int64_t jc_script_bindings_entrySet(int64_t o) {
  if (o == 0) jc_throw_null();
  int64_t out = 0;
  if (sc_bind_override(o, "entrySet", "()Ljava/util/Set;", 0, NULL, &out)) return out;
  return jc_map_entrySet(sc_bindings_map_of(o));
}

int64_t jc_script_bindings_get(int64_t o, int64_t key) {
  if (o == 0) jc_throw_null();
  jc_class *kc = key ? jc_class_of(key) : NULL;
  if (key != 0 && kc != NULL && kc != jc_class_for_name("java/lang/String"))
    sc_throw("java/lang/ClassCastException", "key is not a String");
  int64_t out = 0;
  if (sc_bind_override(o, "get", "(Ljava/lang/Object;)Ljava/lang/Object;", 1, &key, &out)) return out;
  return key == 0 ? 0 : jc_map_get(sc_bindings_map_of(o), key);
}

int32_t jc_script_bindings_isEmpty(int64_t o) {
  if (o == 0) jc_throw_null();
  int64_t out = 0;
  if (sc_bind_override(o, "isEmpty", "()Z", 0, NULL, &out)) return (int32_t)sc_unbox(out);
  return jc_map_isEmpty(sc_bindings_map_of(o));
}

int64_t jc_script_bindings_keySet(int64_t o) {
  if (o == 0) jc_throw_null();
  int64_t out = 0;
  if (sc_bind_override(o, "keySet", "()Ljava/util/Set;", 0, NULL, &out)) return out;
  return jc_map_keySet(sc_bindings_map_of(o));
}

int64_t jc_script_bindings_remove(int64_t o, int64_t key) {
  if (o == 0) jc_throw_null();
  jc_class *kc = key ? jc_class_of(key) : NULL;
  if (key != 0 && kc != NULL && kc != jc_class_for_name("java/lang/String"))
    sc_throw("java/lang/ClassCastException", "key is not a String");
  int64_t out = 0;
  if (sc_bind_override(o, "remove", "(Ljava/lang/Object;)Ljava/lang/Object;", 1, &key, &out)) return out;
  return key == 0 ? 0 : jc_map_remove(sc_bindings_map_of(o), key);
}

int32_t jc_script_bindings_size(int64_t o) {
  if (o == 0) jc_throw_null();
  int64_t out = 0;
  if (sc_bind_override(o, "size", "()I", 0, NULL, &out)) return (int32_t)sc_unbox(out);
  return jc_map_size(sc_bindings_map_of(o));
}

int64_t jc_script_bindings_values(int64_t o) {
  if (o == 0) jc_throw_null();
  int64_t out = 0;
  if (sc_bind_override(o, "values", "()Ljava/util/Collection;", 0, NULL, &out)) return out;
  return jc_map_values(sc_bindings_map_of(o));
}

/* ------------------------------------------------------- SimpleScriptContext */

static int64_t sc_ctx_check(int64_t o) {
  if (o == 0) jc_throw_null();
  return o;
}

static int64_t sc_ctx_reader(int64_t o) { return *(int64_t *)((char *)(intptr_t)o + 24); }
static int64_t sc_ctx_writer(int64_t o) { return *(int64_t *)((char *)(intptr_t)o + 8); }
static int64_t sc_ctx_errwriter(int64_t o) { return *(int64_t *)((char *)(intptr_t)o + 16); }

static int64_t sc_new_printwriter(int64_t stream) {
  int64_t o = sc_obj("java/io/PrintWriter");
  jc_writer_stream_init(o, stream);
  return o;
}

static int64_t sc_new_reader_stream(int64_t in) {
  int64_t o = sc_obj("java/io/InputStreamReader");
  jc_reader_wrap_stream(o, in);
  return o;
}

void jc_script_ssc_init(int64_t o) {
  if (o == 0) jc_throw_null();
  *(int64_t *)((char *)(intptr_t)o + 8) = sc_new_printwriter(jc_system_out());
  *(int64_t *)((char *)(intptr_t)o + 16) = sc_new_printwriter(jc_system_err());
  *(int64_t *)((char *)(intptr_t)o + 24) = sc_new_reader_stream(jc_system_in());
  *(int64_t *)((char *)(intptr_t)o + 32) = 0;
  int64_t bs = sc_obj("javax/script/SimpleBindings");
  jc_script_sb_init(bs);
  *(int64_t *)((char *)(intptr_t)o + 32) = bs;
  *(int64_t *)((char *)(intptr_t)o + 40) = 0;
}

static int32_t sc_is_ssc(int64_t o) {
  jc_class *k = jc_class_of(o);
  return k != NULL && k->name != NULL && strcmp(k->name, "javax/script/SimpleScriptContext") == 0;
}

static int32_t sc_ctx_override(int64_t o, const char *name, const char *desc,
                               int32_t argc, int64_t *args, int64_t *out) {
  if (sc_is_ssc(o)) return 0;
  return sc_call_concrete(o, name, desc, argc, args, out);
}

static int64_t sc_ctx_slot_bindings(int64_t o, int32_t scope) {
  if (scope == 100) return *(int64_t *)((char *)(intptr_t)o + 32);
  if (scope == 200) return *(int64_t *)((char *)(intptr_t)o + 40);
  sc_throw("java/lang/IllegalArgumentException", "Illegal scope value.");
  return 0;
}

void jc_script_ctx_setBindings(int64_t o, int64_t bindings, int32_t scope) {
  sc_ctx_check(o);
  int64_t out = 0;
  if (sc_ctx_override(o, "setBindings", "(Ljavax/script/Bindings;I)V", 2, (int64_t[]){bindings, sc_box_int(scope)}, &out)) return;
  if (scope == 100) *(int64_t *)((char *)(intptr_t)o + 32) = bindings;
  else if (scope == 200) *(int64_t *)((char *)(intptr_t)o + 40) = bindings;
  else sc_throw("java/lang/IllegalArgumentException", "Illegal scope value.");
}

int64_t jc_script_ctx_getBindings(int64_t o, int32_t scope) {
  sc_ctx_check(o);
  int64_t out = 0;
  if (sc_ctx_override(o, "getBindings", "(I)Ljavax/script/Bindings;", 1, (int64_t[]){sc_box_int(scope)}, &out)) return out;
  if (scope == 100) return *(int64_t *)((char *)(intptr_t)o + 32);
  if (scope == 200) return *(int64_t *)((char *)(intptr_t)o + 40);
  sc_throw("java/lang/IllegalArgumentException", "Illegal scope value.");
  return 0;
}

void jc_script_ctx_setAttribute(int64_t o, int64_t name, int64_t value, int32_t scope) {
  sc_ctx_check(o);
  int64_t out = 0;
  if (sc_ctx_override(o, "setAttribute", "(Ljava/lang/String;Ljava/lang/Object;I)V", 3, (int64_t[]){name, value, sc_box_int(scope)}, &out)) return;
  if (name == 0) jc_throw_class(jc_class_for_name("java/lang/NullPointerException"), "key");
  if (value == 0) jc_throw_class(jc_class_for_name("java/lang/NullPointerException"), "value");
  int64_t b = sc_ctx_slot_bindings(o, scope);
  if (b == 0) jc_throw_class(jc_class_for_name("java/lang/NullPointerException"), "bindings");
  jc_script_bindings_put(b, name, value);
}

int64_t jc_script_ctx_getAttribute_scope(int64_t o, int64_t name, int32_t scope) {
  sc_ctx_check(o);
  int64_t out = 0;
  if (sc_ctx_override(o, "getAttribute", "(Ljava/lang/String;I)Ljava/lang/Object;", 2, (int64_t[]){name, sc_box_int(scope)}, &out)) return out;
  if (name == 0) jc_throw_class(jc_class_for_name("java/lang/NullPointerException"), "key");
  int64_t b = sc_ctx_slot_bindings(o, scope);
  if (b == 0) return 0;
  return jc_script_bindings_get(b, name);
}

int64_t jc_script_ctx_removeAttribute(int64_t o, int64_t name, int32_t scope) {
  sc_ctx_check(o);
  int64_t out = 0;
  if (sc_ctx_override(o, "removeAttribute", "(Ljava/lang/String;I)Ljava/lang/Object;", 2, (int64_t[]){name, sc_box_int(scope)}, &out)) return out;
  if (name == 0) jc_throw_class(jc_class_for_name("java/lang/NullPointerException"), "key");
  int64_t b = sc_ctx_slot_bindings(o, scope);
  if (b == 0) return 0;
  return jc_script_bindings_remove(b, name);
}

int64_t jc_script_ctx_getAttribute(int64_t o, int64_t name) {
  sc_ctx_check(o);
  int64_t out = 0;
  if (sc_ctx_override(o, "getAttribute", "(Ljava/lang/String;)Ljava/lang/Object;", 1, &name, &out)) return out;
  if (name == 0) jc_throw_class(jc_class_for_name("java/lang/NullPointerException"), "key");
  int64_t v = jc_script_ctx_getAttribute_scope(o, name, 100);
  if (v != 0) return v;
  return jc_script_ctx_getAttribute_scope(o, name, 200);
}

int32_t jc_script_ctx_getAttributesScope(int64_t o, int64_t name) {
  sc_ctx_check(o);
  int64_t out = 0;
  if (sc_ctx_override(o, "getAttributesScope", "(Ljava/lang/String;)I", 1, &name, &out)) return (int32_t)sc_unbox(out);
  if (name == 0) jc_throw_class(jc_class_for_name("java/lang/NullPointerException"), "key");
  int64_t eb = *(int64_t *)((char *)(intptr_t)o + 32);
  if (eb != 0 && jc_script_bindings_containsKey(eb, name)) return 100;
  int64_t gb = *(int64_t *)((char *)(intptr_t)o + 40);
  if (gb != 0 && jc_script_bindings_containsKey(gb, name)) return 200;
  return -1;
}

int64_t jc_script_ctx_getWriter(int64_t o) {
  sc_ctx_check(o);
  int64_t out = 0;
  if (sc_ctx_override(o, "getWriter", "()Ljava/io/Writer;", 0, NULL, &out)) return out;
  return *(int64_t *)((char *)(intptr_t)o + 8);
}
int64_t jc_script_ctx_getErrorWriter(int64_t o) {
  sc_ctx_check(o);
  int64_t out = 0;
  if (sc_ctx_override(o, "getErrorWriter", "()Ljava/io/Writer;", 0, NULL, &out)) return out;
  return *(int64_t *)((char *)(intptr_t)o + 16);
}
void jc_script_ctx_setWriter(int64_t o, int64_t w) {
  sc_ctx_check(o);
  int64_t out = 0;
  if (sc_ctx_override(o, "setWriter", "(Ljava/io/Writer;)V", 1, &w, &out)) return;
  *(int64_t *)((char *)(intptr_t)o + 8) = w;
}
void jc_script_ctx_setErrorWriter(int64_t o, int64_t w) {
  sc_ctx_check(o);
  int64_t out = 0;
  if (sc_ctx_override(o, "setErrorWriter", "(Ljava/io/Writer;)V", 1, &w, &out)) return;
  *(int64_t *)((char *)(intptr_t)o + 16) = w;
}
int64_t jc_script_ctx_getReader(int64_t o) {
  sc_ctx_check(o);
  int64_t out = 0;
  if (sc_ctx_override(o, "getReader", "()Ljava/io/Reader;", 0, NULL, &out)) return out;
  return *(int64_t *)((char *)(intptr_t)o + 24);
}
void jc_script_ctx_setReader(int64_t o, int64_t r) {
  sc_ctx_check(o);
  int64_t out = 0;
  if (sc_ctx_override(o, "setReader", "(Ljava/io/Reader;)V", 1, &r, &out)) return;
  *(int64_t *)((char *)(intptr_t)o + 24) = r;
}
int64_t jc_script_ctx_getScopes(int64_t o) {
  sc_ctx_check(o);
  int64_t out = 0;
  if (sc_ctx_override(o, "getScopes", "()Ljava/util/List;", 0, NULL, &out)) return out;
  int64_t l = sc_list_new();
  jc_list_add(l, sc_box_int(100));
  jc_list_add(l, sc_box_int(200));
  return l;
}

/* ---------------------------------------------------------- ScriptException */

static int64_t sc_exc_base_msg(int64_t o) {
  jc_throwable *t = (jc_throwable *)(intptr_t)o;
  if (t->message == NULL) return 0;
  return (int64_t)(intptr_t)t->message;
}

static void sc_exc_reset_state(int64_t o) {
  *(int64_t *)((char *)(intptr_t)o + 40) = 0;
  *(int32_t *)((char *)(intptr_t)o + 48) = -1;
  *(int32_t *)((char *)(intptr_t)o + 52) = -1;
}

void jc_script_exc_init(int64_t o, int64_t msg) {
  if (o == 0) jc_throw_null();
  jc_throwable_init(o, msg);
  sc_exc_reset_state(o);
}

void jc_script_exc_init_cause(int64_t o, int64_t cause) {
  if (o == 0) jc_throw_null();
  jc_throwable_init_cause_only(o, cause);
  sc_exc_reset_state(o);
}

void jc_script_exc_init_loc(int64_t o, int64_t msg, int64_t file, int32_t line) {
  if (o == 0) jc_throw_null();
  jc_throwable_init(o, msg);
  sc_exc_reset_state(o);
  *(int64_t *)((char *)(intptr_t)o + 40) = file;
  *(int32_t *)((char *)(intptr_t)o + 48) = line;
}

void jc_script_exc_init_loc_col(int64_t o, int64_t msg, int64_t file, int32_t line, int32_t col) {
  if (o == 0) jc_throw_null();
  jc_throwable_init(o, msg);
  sc_exc_reset_state(o);
  *(int64_t *)((char *)(intptr_t)o + 40) = file;
  *(int32_t *)((char *)(intptr_t)o + 48) = line;
  *(int32_t *)((char *)(intptr_t)o + 52) = col;
}

int64_t jc_script_exc_getMessage(int64_t o) {
  if (o == 0) jc_throw_null();
  int64_t base = sc_exc_base_msg(o);
  int64_t file = *(int64_t *)((char *)(intptr_t)o + 40);
  int32_t line = *(int32_t *)((char *)(intptr_t)o + 48);
  int32_t col = *(int32_t *)((char *)(intptr_t)o + 52);
  char *m = base ? sc_utf8(base) : NULL;
  char *f = file ? sc_utf8(file) : NULL;
  size_t cap = (m ? strlen(m) : 0) + (f ? strlen(f) : 0) + 96;
  char *out = (char *)GC_MALLOC(cap);
  size_t n = 0;
  if (m) { size_t l = strlen(m); memcpy(out + n, m, l); n += l; }
  if (f) {
    n += (size_t)snprintf(out + n, cap - n, " in %s", f);
    if (line != -1) n += (size_t)snprintf(out + n, cap - n, " at line number %d", line);
    if (col != -1) n += (size_t)snprintf(out + n, cap - n, " at column number %d", col);
  }
  return jc_string_from_utf8(out, (int32_t)n);
}

int32_t jc_script_exc_getLineNumber(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(int32_t *)((char *)(intptr_t)o + 48);
}
int32_t jc_script_exc_getColumnNumber(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(int32_t *)((char *)(intptr_t)o + 52);
}
int64_t jc_script_exc_getFileName(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(int64_t *)((char *)(intptr_t)o + 40);
}

/* ------------------------------------------------------------- ScriptEngine */

static int64_t sc_engine_context(int64_t o) {
  if (o == 0) jc_throw_null();
  int64_t out = 0;
  if (sc_call_concrete0(o, "getContext", "()Ljavax/script/ScriptContext;", &out)) return out;
  return *(int64_t *)((char *)(intptr_t)o + 8);
}

static void sc_engine_set_context(int64_t o, int64_t ctx) {
  if (o == 0) jc_throw_null();
  int64_t out = 0;
  if (sc_call_concrete1(o, "setContext", "(Ljavax/script/ScriptContext;)V", ctx, &out)) return;
  *(int64_t *)((char *)(intptr_t)o + 8) = ctx;
}

static int64_t sc_engine_get_bindings(int64_t o, int32_t scope) {
  if (o == 0) jc_throw_null();
  int64_t out = 0;
  if (sc_call_concrete1(o, "getBindings", "(I)Ljavax/script/Bindings;", sc_box_int(scope), &out)) return out;
  int64_t ctx = sc_engine_context(o);
  if (ctx == 0) return 0;
  return jc_script_ctx_getBindings(ctx, scope);
}

static void sc_engine_set_bindings(int64_t o, int64_t b, int32_t scope) {
  if (o == 0) jc_throw_null();
  int64_t out = 0;
  if (sc_call_concrete2(o, "setBindings", "(Ljavax/script/Bindings;I)V", b, sc_box_int(scope), &out)) return;
  int64_t ctx = sc_engine_context(o);
  if (ctx == 0) jc_throw_null();
  jc_script_ctx_setBindings(ctx, b, scope);
}

static int64_t sc_engine_create_bindings(int64_t o) {
  if (o == 0) jc_throw_null();
  int64_t out = 0;
  if (sc_call_concrete0(o, "createBindings", "()Ljavax/script/Bindings;", &out)) return out;
  int64_t b = sc_obj("javax/script/SimpleBindings");
  jc_script_sb_init(b);
  return b;
}

static int64_t sc_engine_eval_str_ctx(int64_t o, int64_t src, int64_t ctx) {
  if (o == 0) jc_throw_null();
  int64_t out = 0;
  if (sc_call_concrete2(o, "eval", "(Ljava/lang/String;Ljavax/script/ScriptContext;)Ljava/lang/Object;", src, ctx, &out)) return out;
  sc_throw("java/lang/UnsupportedOperationException", "eval");
  return 0;
}

static int64_t sc_engine_eval_reader_ctx(int64_t o, int64_t reader, int64_t ctx) {
  if (o == 0) jc_throw_null();
  int64_t out = 0;
  if (sc_call_concrete2(o, "eval", "(Ljava/io/Reader;Ljavax/script/ScriptContext;)Ljava/lang/Object;", reader, ctx, &out)) return out;
  sc_throw("java/lang/UnsupportedOperationException", "eval");
  return 0;
}

static int64_t sc_new_temp_context(int64_t base, int64_t bindings) {
  int64_t ctx = sc_obj("javax/script/SimpleScriptContext");
  jc_script_ssc_init(ctx);
  if (base != 0) {
    jc_script_ctx_setReader(ctx, jc_script_ctx_getReader(base));
    jc_script_ctx_setWriter(ctx, jc_script_ctx_getWriter(base));
    jc_script_ctx_setErrorWriter(ctx, jc_script_ctx_getErrorWriter(base));
    jc_script_ctx_setBindings(ctx, jc_script_ctx_getBindings(base, 200), 200);
  }
  if (bindings != 0) jc_script_ctx_setBindings(ctx, bindings, 100);
  return ctx;
}

static int64_t sc_engine_eval_str(int64_t o, int64_t src) {
  if (o == 0) jc_throw_null();
  int64_t out = 0;
  if (sc_call_concrete1(o, "eval", "(Ljava/lang/String;)Ljava/lang/Object;", src, &out)) return out;
  return sc_engine_eval_str_ctx(o, src, sc_engine_context(o));
}

static int64_t sc_engine_eval_reader(int64_t o, int64_t reader) {
  if (o == 0) jc_throw_null();
  int64_t out = 0;
  if (sc_call_concrete1(o, "eval", "(Ljava/io/Reader;)Ljava/lang/Object;", reader, &out)) return out;
  return sc_engine_eval_reader_ctx(o, reader, sc_engine_context(o));
}

static int64_t sc_engine_eval_str_bindings(int64_t o, int64_t src, int64_t b) {
  if (o == 0) jc_throw_null();
  int64_t out = 0;
  if (sc_call_concrete2(o, "eval", "(Ljava/lang/String;Ljavax/script/Bindings;)Ljava/lang/Object;", src, b, &out)) return out;
  int64_t ctx = sc_new_temp_context(sc_engine_context(o), b);
  return sc_engine_eval_str_ctx(o, src, ctx);
}

static int64_t sc_engine_eval_reader_bindings(int64_t o, int64_t reader, int64_t b) {
  if (o == 0) jc_throw_null();
  int64_t out = 0;
  if (sc_call_concrete2(o, "eval", "(Ljava/io/Reader;Ljavax/script/Bindings;)Ljava/lang/Object;", reader, b, &out)) return out;
  int64_t ctx = sc_new_temp_context(sc_engine_context(o), b);
  return sc_engine_eval_reader_ctx(o, reader, ctx);
}

static int32_t sc_reader_to_string(int64_t r, int64_t *out) {
  if (r == 0) jc_throw_null();
  int64_t m = jc_reflect_method_member(jc_class_of(r), "read", "([C)I");
  int32_t total = 0;
  int64_t cap = 64;
  char *buf = (char *)GC_MALLOC((size_t)cap + 1);
  if (m == 0) return 0;
  for (;;) {
    jc_class *ck = jc_class_for_name("[C");
    int64_t ca = (int64_t)(intptr_t)jc_newarray(ck, 512, 2);
    int64_t args[1] = {ca};
    int64_t n = sc_invoke_member(m, r, 1, args);
    int32_t got = (int32_t)n;
    if (got <= 0) break;
    jc_array *arr = (jc_array *)(intptr_t)ca;
    uint16_t *chars = (uint16_t *)((char *)arr + sizeof(jc_array));
    for (int32_t i = 0; i < got; i++) {
      uint32_t c = chars[i];
      if (c < 0x80) {
        if (total + 4 > cap) { cap *= 2; char *nb = (char *)GC_MALLOC((size_t)cap + 1); memcpy(nb, buf, (size_t)total); buf = nb; }
        buf[total++] = (char)c;
      } else if (c < 0x800) {
        if (total + 4 > cap) { cap *= 2; char *nb = (char *)GC_MALLOC((size_t)cap + 1); memcpy(nb, buf, (size_t)total); buf = nb; }
        buf[total++] = (char)(0xC0 | (c >> 6));
        buf[total++] = (char)(0x80 | (c & 0x3F));
      } else {
        if (total + 4 > cap) { cap *= 2; char *nb = (char *)GC_MALLOC((size_t)cap + 1); memcpy(nb, buf, (size_t)total); buf = nb; }
        buf[total++] = (char)(0xE0 | (c >> 12));
        buf[total++] = (char)(0x80 | ((c >> 6) & 0x3F));
        buf[total++] = (char)(0x80 | (c & 0x3F));
      }
    }
  }
  buf[total] = 0;
  *out = jc_string_from_utf8(buf, total);
  return 1;
}

int64_t jc_script_engine_eval_str_ctx(int64_t o, int64_t src, int64_t ctx) { return sc_engine_eval_str_ctx(o, src, ctx); }
int64_t jc_script_engine_eval_reader_ctx(int64_t o, int64_t reader, int64_t ctx) { return sc_engine_eval_reader_ctx(o, reader, ctx); }
int64_t jc_script_engine_eval_str(int64_t o, int64_t src) { return sc_engine_eval_str(o, src); }
int64_t jc_script_engine_eval_reader(int64_t o, int64_t reader) { return sc_engine_eval_reader(o, reader); }
int64_t jc_script_engine_eval_str_bindings(int64_t o, int64_t src, int64_t b) { return sc_engine_eval_str_bindings(o, src, b); }
int64_t jc_script_engine_eval_reader_bindings(int64_t o, int64_t reader, int64_t b) { return sc_engine_eval_reader_bindings(o, reader, b); }

void jc_script_engine_put(int64_t o, int64_t key, int64_t val) {
  if (o == 0) jc_throw_null();
  int64_t out = 0;
  if (sc_call_concrete2(o, "put", "(Ljava/lang/String;Ljava/lang/Object;)V", key, val, &out)) return;
  int64_t ctx = sc_engine_context(o);
  jc_script_ctx_setAttribute(ctx, key, val, 100);
}

int64_t jc_script_engine_get(int64_t o, int64_t key) {
  if (o == 0) jc_throw_null();
  int64_t out = 0;
  if (sc_call_concrete1(o, "get", "(Ljava/lang/String;)Ljava/lang/Object;", key, &out)) return out;
  int64_t ctx = sc_engine_context(o);
  return jc_script_ctx_getAttribute_scope(ctx, key, 100);
}

int64_t jc_script_engine_getBindings(int64_t o, int32_t scope) { return sc_engine_get_bindings(o, scope); }
void jc_script_engine_setBindings(int64_t o, int64_t b, int32_t scope) { sc_engine_set_bindings(o, b, scope); }
int64_t jc_script_engine_createBindings(int64_t o) { return sc_engine_create_bindings(o); }
int64_t jc_script_engine_getContext(int64_t o) { return sc_engine_context(o); }
void jc_script_engine_setContext(int64_t o, int64_t ctx) { sc_engine_set_context(o, ctx); }
int64_t jc_script_engine_getFactory(int64_t o) {
  if (o == 0) jc_throw_null();
  int64_t out = 0;
  if (sc_call_concrete0(o, "getFactory", "()Ljavax/script/ScriptEngineFactory;", &out)) return out;
  return 0;
}

/* AbstractScriptEngine */
void jc_script_ase_init(int64_t o) {
  if (o == 0) jc_throw_null();
  int64_t ctx = sc_obj("javax/script/SimpleScriptContext");
  jc_script_ssc_init(ctx);
  *(int64_t *)((char *)(intptr_t)o + 8) = ctx;
}

void jc_script_ase_init_b(int64_t o, int64_t bindings) {
  jc_script_ase_init(o);
  if (bindings != 0) jc_script_ctx_setBindings(*(int64_t *)((char *)(intptr_t)o + 8), bindings, 100);
}

int64_t jc_script_ase_getScriptContext(int64_t o, int64_t bindings) {
  int64_t base = o ? *(int64_t *)((char *)(intptr_t)o + 8) : 0;
  if (bindings == 0) return base;
  return sc_new_temp_context(base, bindings);
}

/* CompiledScript defaults */
int64_t jc_script_compiled_eval_ctx(int64_t o, int64_t ctx) {
  if (o == 0) jc_throw_null();
  int64_t out = 0;
  if (sc_call_concrete1(o, "eval", "(Ljavax/script/ScriptContext;)Ljava/lang/Object;", ctx, &out)) return out;
  sc_throw("java/lang/UnsupportedOperationException", "CompiledScript.eval");
  return 0;
}

int64_t jc_script_compiled_eval(int64_t o) {
  if (o == 0) jc_throw_null();
  int64_t out = 0;
  int64_t engine = 0;
  if (sc_call_concrete0(o, "getEngine", "()Ljavax/script/ScriptEngine;", &engine)) {
    int64_t ctx = sc_engine_context(engine);
    return jc_script_compiled_eval_ctx(o, ctx);
  }
  sc_throw("java/lang/UnsupportedOperationException", "CompiledScript.eval");
  return 0;
}

int64_t jc_script_compiled_eval_bindings(int64_t o, int64_t b) {
  if (o == 0) jc_throw_null();
  int64_t engine = 0;
  if (!sc_call_concrete0(o, "getEngine", "()Ljavax/script/ScriptEngine;", &engine)) {
    sc_throw("java/lang/UnsupportedOperationException", "CompiledScript.eval");
    return 0;
  }
  int64_t ctx = b == 0 ? sc_engine_context(engine) : sc_new_temp_context(sc_engine_context(engine), b);
  return jc_script_compiled_eval_ctx(o, ctx);
}

int64_t jc_script_compiled_getEngine(int64_t o) {
  if (o == 0) jc_throw_null();
  int64_t out = 0;
  if (sc_call_concrete0(o, "getEngine", "()Ljavax/script/ScriptEngine;", &out)) return out;
  sc_throw("java/lang/UnsupportedOperationException", "CompiledScript.getEngine");
  return 0;
}

void jc_script_noop(int64_t o) { (void)o; }

/* ------------------------------------------------------- ScriptEngineManager */

typedef struct {
  int64_t globalScope;
  int64_t loader;
  int64_t factories;
  int64_t names;
  int64_t extensions;
  int64_t mimeTypes;
} sc_manager;

static sc_manager *sc_mgr_of(int64_t o) {
  if (o == 0) jc_throw_null();
  sc_manager *m = *(sc_manager **)((char *)(intptr_t)o + 8);
  if (m == NULL) {
    m = (sc_manager *)GC_MALLOC(sizeof(sc_manager));
    memset(m, 0, sizeof *m);
    *(sc_manager **)((char *)(intptr_t)o + 8) = m;
  }
  return m;
}

static int64_t sc_factory_method_1(int64_t factory, const char *name, const char *desc, int64_t arg) {
  if (factory == 0) return 0;
  jc_class *k = jc_class_of(factory);
  int64_t i = *name ? (int64_t)0 : 0;
  (void)i;
  int64_t mem = jc_reflect_method_member(k, name, desc);
  if (mem == 0) return 0;
  int64_t args[1] = {arg};
  return sc_invoke_member(mem, factory, 1, args);
}

static int64_t sc_factory_method_0(int64_t factory, const char *name, const char *desc) {
  if (factory == 0) return 0;
  int64_t mem = jc_reflect_method_member(jc_class_of(factory), name, desc);
  if (mem == 0) return 0;
  return sc_invoke_member(mem, factory, 0, NULL);
}

int64_t jc_script_manager_factory_method(int64_t factory, int64_t name, int32_t which) {
  (void)which;
  if (factory == 0 || name == 0) return 0;
  const char *method = "getNames";
  const char *desc = "()Ljava/util/List;";
  (void)name;
  return sc_factory_method_0(factory, method, desc);
}

static void sc_manager_set_engines_from_loader(sc_manager *m) {
  jc_class *iface = jc_class_for_name("javax/script/ScriptEngineFactory");
  if (iface == NULL) return;
  int64_t sl = 0;
  if (m->loader != 0) sl = jc_service_load_loader((int64_t)(intptr_t)iface, m->loader);
  else sl = jc_service_load((int64_t)(intptr_t)iface);
  if (sl == 0) return;
  int64_t it = jc_service_iterator(sl);
  while (jc_iter_hasNext(it)) {
    int64_t factory = jc_iter_next(it);
    if (factory != 0) jc_list_add(m->factories, factory);
  }
}

void jc_script_manager_init0(int64_t o) {
  if (o == 0) jc_throw_null();
  sc_manager *m = sc_mgr_of(o);
  memset(m, 0, sizeof *m);
  int64_t bs = sc_obj("javax/script/SimpleBindings");
  jc_script_sb_init(bs);
  m->globalScope = bs;
  m->factories = sc_list_new();
  m->names = sc_map_new();
  m->extensions = sc_map_new();
  m->mimeTypes = sc_map_new();
  sc_manager_set_engines_from_loader(m);
}

void jc_script_manager_init(int64_t o, int64_t loader) {
  if (o == 0) jc_throw_null();
  sc_manager *m = sc_mgr_of(o);
  memset(m, 0, sizeof *m);
  m->loader = loader;
  int64_t bs = sc_obj("javax/script/SimpleBindings");
  jc_script_sb_init(bs);
  m->globalScope = bs;
  m->factories = sc_list_new();
  m->names = sc_map_new();
  m->extensions = sc_map_new();
  m->mimeTypes = sc_map_new();
  sc_manager_set_engines_from_loader(m);
}

void jc_script_manager_setBindings(int64_t o, int64_t b) {
  sc_mgr_of(o)->globalScope = b;
}
int64_t jc_script_manager_getBindings(int64_t o) { return sc_mgr_of(o)->globalScope; }
void jc_script_manager_put(int64_t o, int64_t k, int64_t v) {
  sc_manager *m = sc_mgr_of(o);
  if (m->globalScope == 0) return;
  jc_script_bindings_put(m->globalScope, k, v);
}
int64_t jc_script_manager_get(int64_t o, int64_t k) {
  sc_manager *m = sc_mgr_of(o);
  if (m->globalScope == 0) return 0;
  return jc_script_bindings_get(m->globalScope, k);
}
int64_t jc_script_manager_getEngineFactories(int64_t o) {
  sc_manager *m = sc_mgr_of(o);
  int64_t copy = sc_list_new();
  for (int32_t i = 0; i < jc_list_size(m->factories); i++)
    jc_list_add(copy, jc_list_get(m->factories, i));
  return copy;
}

static void sc_register(sc_manager *m, int64_t map, int64_t key, int64_t factory) {
  if (key == 0) jc_throw_class(jc_class_for_name("java/lang/NullPointerException"), "key");
  if (factory == 0) jc_throw_class(jc_class_for_name("java/lang/NullPointerException"), "factory");
  jc_map_put(map, key, factory);
}
void jc_script_manager_registerEngineName(int64_t o, int64_t key, int64_t f) {
  sc_manager *m = sc_mgr_of(o); sc_register(m, m->names, key, f);
}
void jc_script_manager_registerEngineMimeType(int64_t o, int64_t key, int64_t f) {
  sc_manager *m = sc_mgr_of(o); sc_register(m, m->mimeTypes, key, f);
}
void jc_script_manager_registerEngineExtension(int64_t o, int64_t key, int64_t f) {
  sc_manager *m = sc_mgr_of(o); sc_register(m, m->extensions, key, f);
}

static int32_t sc_list_contains_string(int64_t list, int64_t want) {
  if (list == 0 || want == 0) return 0;
  int32_t n = jc_list_size(list);
  for (int32_t i = 0; i < n; i++) {
    int64_t v = jc_list_get(list, i);
    if (v != 0 && jc_class_of(v) == jc_class_for_name("java/lang/String") && jc_str_equals(v, want))
      return 1;
  }
  return 0;
}

static int64_t sc_factory_matches(int64_t factory, const char *method, int64_t key) {
  int64_t list = sc_factory_method_0(factory, method, "()Ljava/util/List;");
  return sc_list_contains_string(list, key);
}

static int64_t sc_manager_engine_for_factory(sc_manager *m, int64_t factory) {
  (void)m;
  int64_t engine = sc_factory_method_0(factory, "getScriptEngine", "()Ljavax/script/ScriptEngine;");
  if (engine == 0) return 0;
  sc_manager *mg = m;
  if (mg->globalScope != 0) {
    int64_t out = 0;
    int64_t mem = jc_reflect_method_member(jc_class_of(engine), "setBindings", "(Ljavax/script/Bindings;I)V");
    if (mem != 0) {
      int64_t args[2] = {mg->globalScope, sc_box_int(200)};
      sc_invoke_member(mem, engine, 2, args);
    } else {
      sc_engine_set_bindings(engine, mg->globalScope, 200);
    }
  }
  return engine;
}

static int64_t sc_manager_get_by(int64_t o, int64_t key, const char *explicitMapName,
                                 const char *factoryMethod) {
  sc_manager *m = sc_mgr_of(o);
  if (key == 0) jc_throw_class(jc_class_for_name("java/lang/NullPointerException"), "key");
  int64_t map = 0;
  if (strcmp(explicitMapName, "names") == 0) map = m->names;
  else if (strcmp(explicitMapName, "extensions") == 0) map = m->extensions;
  else map = m->mimeTypes;
  int64_t factory = jc_map_get(map, key);
  if (factory == 0) {
    int32_t n = jc_list_size(m->factories);
    for (int32_t i = 0; i < n; i++) {
      int64_t f = jc_list_get(m->factories, i);
      if (f != 0 && sc_factory_matches(f, factoryMethod, key)) { factory = f; break; }
    }
  }
  if (factory == 0) return 0;
  return sc_manager_engine_for_factory(m, factory);
}

int64_t jc_script_manager_getEngineByName(int64_t o, int64_t key) {
  return sc_manager_get_by(o, key, "names", "getNames");
}
int64_t jc_script_manager_getEngineByExtension(int64_t o, int64_t key) {
  return sc_manager_get_by(o, key, "extensions", "getExtensions");
}
int64_t jc_script_manager_getEngineByMimeType(int64_t o, int64_t key) {
  return sc_manager_get_by(o, key, "mimeTypes", "getMimeTypes");
}

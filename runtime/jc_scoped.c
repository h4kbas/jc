/* java.lang.ScopedValue (Java 21 preview) bindings. */
#include "jc.h"

#include <stdlib.h>
#include <string.h>

typedef struct jc_sv_meta {
  int32_t id;
} jc_sv_meta;

typedef struct jc_sv_binding {
  int64_t key;
  int64_t value;
  struct jc_sv_binding *next;
} jc_sv_binding;

typedef struct jc_sv_carrier_node {
  int64_t key;
  int64_t value;
  struct jc_sv_carrier_node *prev;
} jc_sv_carrier_node;

static int32_t g_sv_next_id = 1;

static void sv_throw_npe(void) {
  jc_class *k = jc_class_for_name("java/lang/NullPointerException");
  if (k == NULL) k = jc_class_for_name("java/lang/RuntimeException");
  jc_throw_class(k, NULL);
}

static void sv_throw_unbound(void) {
  jc_class *k = jc_class_for_name("java/util/NoSuchElementException");
  if (k == NULL) k = jc_class_for_name("java/lang/RuntimeException");
  jc_throw_class(k, NULL);
}

static jc_sv_meta *sv_of(int64_t o) {
  if (o == 0) {
    sv_throw_npe();
    return NULL;
  }
  jc_sv_meta **slot = (jc_sv_meta **)((char *)(intptr_t)o + 8);
  if (*slot == NULL) {
    *slot = (jc_sv_meta *)GC_MALLOC(sizeof(jc_sv_meta));
    (*slot)->id = __sync_fetch_and_add(&g_sv_next_id, 1);
  }
  return *slot;
}

static jc_sv_carrier_node *carrier_of(int64_t o) {
  if (o == 0) {
    sv_throw_npe();
    return NULL;
  }
  return *(jc_sv_carrier_node **)((char *)(intptr_t)o + 8);
}

static jc_sv_binding *sv_find(jc_sv_binding *b, int64_t key) {
  for (; b != NULL; b = b->next) {
    if (b->key == key) return b;
  }
  return NULL;
}

static jc_sv_binding *sv_apply(jc_sv_carrier_node *c, void *snap) {
  if (c == NULL) return (jc_sv_binding *)snap;
  jc_sv_binding *b = sv_apply(c->prev, snap);
  jc_sv_binding *node = (jc_sv_binding *)GC_MALLOC(sizeof(jc_sv_binding));
  node->key = c->key;
  node->value = c->value;
  node->next = b;
  return node;
}

int64_t jc_sv_newInstance(void) {
  jc_class *k = jc_class_for_name("java/lang/ScopedValue");
  if (k == NULL) {
    sv_throw_npe();
    return 0;
  }
  jc_object *o = (jc_object *)jc_alloc(k);
  int64_t obj = (int64_t)(intptr_t)o;
  sv_of(obj);
  return obj;
}

int32_t jc_sv_isBound(int64_t key) {
  if (key == 0) { sv_throw_npe(); return 0; }
  jc_sv_binding *snap = (jc_sv_binding *)jc_thread_scoped_snapshot();
  return sv_find(snap, key) != NULL ? 1 : 0;
}

int64_t jc_sv_get(int64_t key) {
  if (key == 0) { sv_throw_npe(); return 0; }
  jc_sv_binding *snap = (jc_sv_binding *)jc_thread_scoped_snapshot();
  jc_sv_binding *b = sv_find(snap, key);
  if (b == NULL) { sv_throw_unbound(); return 0; }
  return b->value;
}

int64_t jc_sv_orElse(int64_t key, int64_t other) {
  if (key == 0) { sv_throw_npe(); return 0; }
  jc_sv_binding *snap = (jc_sv_binding *)jc_thread_scoped_snapshot();
  jc_sv_binding *b = sv_find(snap, key);
  return b != NULL ? b->value : other;
}

int64_t jc_sv_orElseThrow(int64_t key, int64_t supplier) {
  if (key == 0) { sv_throw_npe(); return 0; }
  if (supplier == 0) { sv_throw_npe(); return 0; }
  jc_sv_binding *snap = (jc_sv_binding *)jc_thread_scoped_snapshot();
  jc_sv_binding *b = sv_find(snap, key);
  if (b != NULL) return b->value;
  jc_class *iface = jc_class_for_name("java/util/function/Supplier");
  void *fn = jc_itab_lookup(jc_class_of(supplier), iface, "get", "()Ljava/lang/Object;");
  if (fn == NULL) { sv_throw_npe(); return 0; }
  int64_t ex = ((int64_t (*)(int64_t))fn)(supplier);
  if (ex == 0) sv_throw_npe();
  else jc_throw(ex);
  return 0;
}

int32_t jc_sv_hashCode(int64_t key) {
  jc_sv_meta *m = sv_of(key);
  if (m == NULL) return 0;
  return (int32_t)(m->id * 0x9e3779b1u);
}

int64_t jc_sv_where(int64_t key, int64_t value) {
  if (key == 0) { sv_throw_npe(); return 0; }
  jc_class *k = jc_class_for_name("java/lang/ScopedValue$Carrier");
  if (k == NULL) { sv_throw_npe(); return 0; }
  jc_object *o = (jc_object *)jc_alloc(k);
  jc_sv_carrier_node *node = (jc_sv_carrier_node *)GC_MALLOC(sizeof(jc_sv_carrier_node));
  node->key = key;
  node->value = value;
  node->prev = NULL;
  *(jc_sv_carrier_node **)((char *)o + 8) = node;
  return (int64_t)(intptr_t)o;
}

int64_t jc_sv_carrier_where(int64_t carrier, int64_t key, int64_t value) {
  if (carrier == 0 || key == 0) { sv_throw_npe(); return 0; }
  jc_sv_carrier_node *prev = carrier_of(carrier);
  jc_class *k = jc_class_for_name("java/lang/ScopedValue$Carrier");
  if (k == NULL) { sv_throw_npe(); return 0; }
  jc_object *o = (jc_object *)jc_alloc(k);
  jc_sv_carrier_node *node = (jc_sv_carrier_node *)GC_MALLOC(sizeof(jc_sv_carrier_node));
  node->key = key;
  node->value = value;
  node->prev = prev;
  *(jc_sv_carrier_node **)((char *)o + 8) = node;
  return (int64_t)(intptr_t)o;
}

int64_t jc_sv_carrier_get(int64_t carrier, int64_t key) {
  if (carrier == 0 || key == 0) { sv_throw_npe(); return 0; }
  for (jc_sv_carrier_node *c = carrier_of(carrier); c != NULL; c = c->prev) {
    if (c->key == key) return c->value;
  }
  sv_throw_unbound();
  return 0;
}

/* Invoke a Java callback with a carrier's bindings pushed on the current
 * thread.  The previous binding snapshot is restored even when the callback
 * throws. */
enum { SV_KIND_RUN = 0, SV_KIND_CALL = 1, SV_KIND_GET = 2 };

static int64_t sv_invoke_bound(jc_sv_carrier_node *c, int64_t callback, int32_t kind) {
  if (callback == 0) { sv_throw_npe(); return 0; }
  void *old = jc_thread_scoped_snapshot();
  void *next = sv_apply(c, old);
  jc_thread_scoped_restore(next);
  jc_frame *frame = (jc_frame *)jc_frame_push();
  jc_frame_arm();
  int64_t result = 0;
  int64_t err = 0;
  if (setjmp(frame->env) == 0) {
    if (kind == SV_KIND_RUN) {
      jc_class *iface = jc_class_for_name("java/lang/Runnable");
      void *fn = jc_itab_lookup(jc_class_of(callback), iface, "run", "()V");
      if (fn != NULL) ((void (*)(int64_t))fn)(callback);
      jc_frame_pop();
    } else if (kind == SV_KIND_CALL) {
      jc_class *iface = jc_class_for_name("java/util/concurrent/Callable");
      void *fn = jc_itab_lookup(jc_class_of(callback), iface, "call", "()Ljava/lang/Object;");
      if (fn != NULL) result = ((int64_t (*)(int64_t))fn)(callback);
      jc_frame_pop();
    } else {
      jc_class *iface = jc_class_for_name("java/util/function/Supplier");
      void *fn = jc_itab_lookup(jc_class_of(callback), iface, "get", "()Ljava/lang/Object;");
      if (fn != NULL) result = ((int64_t (*)(int64_t))fn)(callback);
      jc_frame_pop();
    }
  } else {
    err = jc_take_pending();
    free(frame);
  }
  jc_thread_scoped_restore(old);
  if (err != 0) jc_throw(err);
  return result;
}

void jc_sv_carrier_run(int64_t carrier, int64_t runnable) {
  if (carrier == 0) { sv_throw_npe(); return; }
  (void)sv_invoke_bound(carrier_of(carrier), runnable, SV_KIND_RUN);
}

int64_t jc_sv_carrier_call(int64_t carrier, int64_t callable) {
  if (carrier == 0) { sv_throw_npe(); return 0; }
  return sv_invoke_bound(carrier_of(carrier), callable, SV_KIND_CALL);
}

int64_t jc_sv_carrier_getSupplier(int64_t carrier, int64_t supplier) {
  if (carrier == 0) { sv_throw_npe(); return 0; }
  return sv_invoke_bound(carrier_of(carrier), supplier, SV_KIND_GET);
}

int64_t jc_sv_callWhere(int64_t key, int64_t value, int64_t callable) {
  if (key == 0 || callable == 0) { sv_throw_npe(); return 0; }
  jc_sv_carrier_node node;
  node.key = key;
  node.value = value;
  node.prev = NULL;
  return sv_invoke_bound(&node, callable, SV_KIND_CALL);
}

int64_t jc_sv_getWhere(int64_t key, int64_t value, int64_t supplier) {
  if (key == 0 || supplier == 0) { sv_throw_npe(); return 0; }
  jc_sv_carrier_node node;
  node.key = key;
  node.value = value;
  node.prev = NULL;
  return sv_invoke_bound(&node, supplier, SV_KIND_GET);
}

void jc_sv_runWhere(int64_t key, int64_t value, int64_t runnable) {
  if (key == 0 || runnable == 0) { sv_throw_npe(); return; }
  jc_sv_carrier_node node;
  node.key = key;
  node.value = value;
  node.prev = NULL;
  (void)sv_invoke_bound(&node, runnable, SV_KIND_RUN);
}

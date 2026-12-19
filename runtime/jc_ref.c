/* java.lang.ref reference types, ReferenceQueue and finalization. */
#include "jc.h"

#include <errno.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

enum {
  JC_REF_WEAK = 0,
  JC_REF_SOFT = 1,
  JC_REF_PHANTOM = 2
};

enum {
  JC_REF_ACTIVE = 0,
  JC_REF_CLEARED = 1,
  JC_REF_ENQUEUED = 2,
  JC_REF_DEQUEUED = 3
};

typedef struct jc_ref jc_ref;
typedef struct jc_ref_node {
  jc_ref *ref;
  struct jc_ref_node *next;
} jc_ref_node;

struct jc_ref {
  int64_t jobj;       /* Java Reference object (keeps this mapping alive) */
  int64_t queue_obj;  /* Java ReferenceQueue object, or 0 */
  int64_t qnext;      /* next Java Reference in a queue */
  void *cell;         /* atomic cell holding the disguised referent */
  void *soft_keep;    /* GC-scanned strong keep for soft references */
  jc_ref_node *node;  /* node in the pending-reference registry */
  int32_t kind;
  int32_t state;
};

/* Cleaner.Cleanable implementation state.  Unlike a plain Reference, the
   Cleaner retains the cleanable until its cleaning action has run. */
enum {
  JC_CLEAN_ACTIVE = 0,
  JC_CLEAN_RUNNING = 1,
  JC_CLEAN_DONE = 2
};

typedef struct jc_cleanable {
  int64_t jobj;       /* Java Cleaner$Cleanable object */
  int64_t action;     /* Runnable cleaning action */
  void *cell;         /* disappearing/long link cell for the referent */
  int32_t state;
  int32_t _pad;
  struct jc_cleanable *next;
} jc_cleanable;

typedef struct jc_queue {
  int64_t head;       /* Java Reference object at the queue head */
  int64_t tail;       /* Java Reference object at the queue tail */
  pthread_mutex_t mu;
  pthread_cond_t cv;
} jc_queue;

/* Registry is in C heap so the collector does not treat it as roots. */
static pthread_mutex_t g_ref_lock = PTHREAD_MUTEX_INITIALIZER;
static jc_ref_node *g_ref_nodes;
static int32_t g_soft_count;
static pthread_mutex_t g_clean_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t g_clean_start_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t g_clean_wait_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t g_clean_wait_cv = PTHREAD_COND_INITIALIZER;
static jc_cleanable *g_cleanables;
static int32_t g_cleaner_thread_started;
static void cleaner_wake(void);

static jc_ref *ref_of(int64_t jobj) {
  if (jobj == 0) return NULL;
  return *(jc_ref **)((char *)(intptr_t)jobj + 8);
}

static int64_t jobj_of(jc_ref *r) { return r ? r->jobj : 0; }

static void unlink_node_locked(jc_ref *r) {
  if (r == NULL || r->node == NULL) return;
  jc_ref_node **pp = &g_ref_nodes;
  while (*pp != NULL) {
    if (*pp == r->node) {
      *pp = r->node->next;
      free(r->node);
      r->node = NULL;
      return;
    }
    pp = &(*pp)->next;
  }
  r->node = NULL;
}

static void add_node(jc_ref *r) {
  jc_ref_node *n = (jc_ref_node *)malloc(sizeof(jc_ref_node));
  if (n == NULL) return;
  n->ref = r;
  pthread_mutex_lock(&g_ref_lock);
  n->next = g_ref_nodes;
  g_ref_nodes = n;
  r->node = n;
  pthread_mutex_unlock(&g_ref_lock);
}

static void clear_cell(jc_ref *r) {
  if (r == NULL || r->cell == NULL) return;
  if (r->kind == JC_REF_SOFT && r->soft_keep != NULL) {
    r->soft_keep = NULL;
    __atomic_sub_fetch(&g_soft_count, 1, __ATOMIC_RELAXED);
  }
#ifndef JC_NO_GC
  if (r->kind == JC_REF_PHANTOM) {
    GC_unregister_long_link(r->cell);
  } else {
    GC_unregister_disappearing_link(r->cell);
  }
#endif
  *(void *volatile *)r->cell = NULL;
}

static void register_link(jc_ref *r, int64_t referent) {
  r->cell = GC_MALLOC_ATOMIC(sizeof(void *));
  *(void **)r->cell = (void *)(intptr_t)referent;
  if (r->kind == JC_REF_SOFT) {
    /* Keep soft referents alive while the SoftReference itself is reachable;
       jc_ref_soft_pressure_check drops this keep only while testing strong
       reachability under heap pressure. */
    r->soft_keep = (void *)(intptr_t)referent;
    __atomic_add_fetch(&g_soft_count, 1, __ATOMIC_RELAXED);
  }
#ifndef JC_NO_GC
  void **link = (void **)r->cell;
  if (r->kind == JC_REF_PHANTOM) {
    GC_register_long_link(link, (const void *)(intptr_t)referent);
  } else {
    GC_general_register_disappearing_link(link, (const void *)(intptr_t)referent);
  }
#endif
}

#ifndef JC_NO_GC
static void GC_CALLBACK ref_cleanup_cb(void *obj, void *cd) {
  (void)cd;
  jc_ref *r = (jc_ref *)obj;
  if (r == NULL) return;
  /* Remove the Boehm link before the cell can be reclaimed. */
  clear_cell(r);
  pthread_mutex_lock(&g_ref_lock);
  unlink_node_locked(r);
  pthread_mutex_unlock(&g_ref_lock);
}

/* Phantom references become enqueueable once the referent has been
   finalized.  Boehm's long link only clears after the object is reclaimed,
   which conservative stack scanning can delay indefinitely on some targets. */
static void notify_phantoms_finalized(void *obj) {
  if (obj == NULL) return;
  pthread_mutex_lock(&g_ref_lock);
  for (jc_ref_node *n = g_ref_nodes; n != NULL; n = n->next) {
    jc_ref *r = n->ref;
    if (r == NULL || r->kind != JC_REF_PHANTOM ||
        r->state != JC_REF_ACTIVE || r->cell == NULL) {
      continue;
    }
    if (*(void *volatile *)r->cell == obj) clear_cell(r);
  }
  pthread_mutex_unlock(&g_ref_lock);
}

static void GC_CALLBACK java_finalize_cb(void *obj, void *cd) {
  if (obj == NULL || cd == NULL) return;
  void (*fn)(int64_t) = (void (*)(int64_t))cd;
  /* Finalizers run on the collector's invocation path, not a Java call stack.
     Catch and discard exceptions thrown by finalize(), as the JVM does, so
     they cannot unwind into an unrelated Java caller. */
  (void)jc_catch_call1((void *)fn, (int64_t)(intptr_t)obj);
  notify_phantoms_finalized(obj);
}
#endif

void jc_ref_init(void) {
#ifndef JC_NO_GC
  /* Java-style finalization: run finalizers for unreachable objects and
     allow objects reachable from finalizable ones to stay alive for the
     finalizer pass. */
  GC_set_java_finalization(1);
  GC_set_finalize_on_demand(0);
#endif
}

void jc_finalizer_register(void *obj, void *fn) {
#ifndef JC_NO_GC
  if (obj == NULL || fn == NULL) return;
  GC_register_finalizer_no_order(obj, java_finalize_cb, fn, NULL, NULL);
#else
  (void)obj;
  (void)fn;
#endif
}

static void ref_init_kind(int64_t self, int64_t referent, int64_t queue, int32_t kind) {
  if (self == 0) jc_throw_null();
  jc_ref *r = (jc_ref *)GC_MALLOC(sizeof(jc_ref));
  memset(r, 0, sizeof *r);
  r->jobj = self;
  r->queue_obj = queue;
  r->kind = kind;
  r->state = referent == 0 ? JC_REF_CLEARED : JC_REF_ACTIVE;
  *(jc_ref **)((char *)(intptr_t)self + 8) = r;
  if (referent != 0) {
    register_link(r, referent);
#ifndef JC_NO_GC
    add_node(r);
    GC_register_finalizer_no_order(r, ref_cleanup_cb, NULL, NULL, NULL);
#endif
  }
}

void jc_ref_init_weak(int64_t self, int64_t referent, int64_t queue) {
  ref_init_kind(self, referent, queue, JC_REF_WEAK);
}

void jc_ref_init_soft(int64_t self, int64_t referent, int64_t queue) {
  ref_init_kind(self, referent, queue, JC_REF_SOFT);
}

void jc_ref_init_phantom(int64_t self, int64_t referent, int64_t queue) {
  ref_init_kind(self, referent, queue, JC_REF_PHANTOM);
}

int64_t jc_ref_get(int64_t self) {
  if (self == 0) jc_throw_null();
  jc_ref *r = ref_of(self);
  if (r == NULL || r->kind == JC_REF_PHANTOM) return 0;
  if (r->state != JC_REF_ACTIVE || r->cell == NULL) return 0;
  void *p = *(void *volatile *)r->cell;
  return (int64_t)(intptr_t)p;
}

void jc_ref_clear(int64_t self) {
  if (self == 0) jc_throw_null();
  jc_ref *r = ref_of(self);
  if (r == NULL) return;
  pthread_mutex_lock(&g_ref_lock);
  if (r->state == JC_REF_ACTIVE) {
    r->state = JC_REF_CLEARED;
    clear_cell(r);
    unlink_node_locked(r);
  } else if (r->cell != NULL) {
    *(void *volatile *)r->cell = NULL;
  }
  pthread_mutex_unlock(&g_ref_lock);
}

static jc_queue *queue_of(int64_t qobj) {
  if (qobj == 0) return NULL;
  return *(jc_queue **)((char *)(intptr_t)qobj + 8);
}

static void enqueue_locked(jc_ref *r) {
  if (r == NULL || r->queue_obj == 0) return;
  jc_queue *q = queue_of(r->queue_obj);
  if (q == NULL) return;
  pthread_mutex_lock(&q->mu);
  r->qnext = 0;
  if (q->tail != 0) {
    jc_ref *tailr = ref_of(q->tail);
    if (tailr != NULL) tailr->qnext = jobj_of(r);
  } else {
    q->head = jobj_of(r);
  }
  q->tail = jobj_of(r);
  pthread_cond_broadcast(&q->cv);
  pthread_mutex_unlock(&q->mu);
}

int32_t jc_ref_enqueue(int64_t self) {
  if (self == 0) jc_throw_null();
  jc_ref *r = ref_of(self);
  if (r == NULL) return 0;
  pthread_mutex_lock(&g_ref_lock);
  if (r->state == JC_REF_ENQUEUED || r->state == JC_REF_DEQUEUED ||
      r->queue_obj == 0) {
    pthread_mutex_unlock(&g_ref_lock);
    return 0;
  }
  if (r->state == JC_REF_ACTIVE) {
    clear_cell(r);
    unlink_node_locked(r);
  }
  r->state = JC_REF_ENQUEUED;
  enqueue_locked(r);
  pthread_mutex_unlock(&g_ref_lock);
  return 1;
}

int32_t jc_ref_isEnqueued(int64_t self) {
  if (self == 0) jc_throw_null();
  jc_ref_process();
  jc_ref *r = ref_of(self);
  return r != NULL && r->state == JC_REF_ENQUEUED ? 1 : 0;
}

/* Caller holds q->mu. Remove and mark the head reference as dequeued. */
static int64_t dequeue_locked(jc_queue *q) {
  int64_t jobj = q->head;
  if (jobj == 0) return 0;
  jc_ref *r = ref_of(jobj);
  q->head = r != NULL ? r->qnext : 0;
  if (r != NULL) {
    r->qnext = 0;
    if (r->state == JC_REF_ENQUEUED) r->state = JC_REF_DEQUEUED;
  }
  if (q->head == 0) q->tail = 0;
  return jobj;
}

/* Move references whose weak/long links were cleared by the collector onto
   their queues (or mark them cleared when they have no queue). */
void jc_ref_process(void) {
  pthread_mutex_lock(&g_ref_lock);
  jc_ref_node **pp = &g_ref_nodes;
  while (*pp != NULL) {
    jc_ref_node *n = *pp;
    jc_ref *r = n->ref;
    if (r == NULL) {
      *pp = n->next;
      free(n);
      continue;
    }
    int cleared = (r->state == JC_REF_ACTIVE && r->cell != NULL &&
                   *(void *volatile *)r->cell == NULL);
    if (!cleared) {
      pp = &n->next;
      continue;
    }
    r->state = r->queue_obj != 0 ? JC_REF_ENQUEUED : JC_REF_CLEARED;
    *pp = n->next;
    r->node = NULL;
    free(n);
    if (r->state == JC_REF_ENQUEUED) enqueue_locked(r);
  }
  pthread_mutex_unlock(&g_ref_lock);
}

/* -------------------------------------------------------------- queues */

void jc_refqueue_init(int64_t self) {
  if (self == 0) jc_throw_null();
  jc_queue *q = (jc_queue *)GC_MALLOC(sizeof(jc_queue));
  memset(q, 0, sizeof *q);
  pthread_mutex_init(&q->mu, NULL);
  pthread_cond_init(&q->cv, NULL);
  *(jc_queue **)((char *)(intptr_t)self + 8) = q;
}

int64_t jc_refqueue_poll(int64_t self) {
  if (self == 0) jc_throw_null();
  jc_ref_process();
  jc_queue *q = queue_of(self);
  if (q == NULL) return 0;
  pthread_mutex_lock(&q->mu);
  int64_t jobj = dequeue_locked(q);
  pthread_mutex_unlock(&q->mu);
  return jobj;
}

int64_t jc_refqueue_peek(int64_t self) {
  if (self == 0) jc_throw_null();
  jc_ref_process();
  jc_queue *q = queue_of(self);
  if (q == NULL) return 0;
  pthread_mutex_lock(&q->mu);
  int64_t jobj = q->head;
  pthread_mutex_unlock(&q->mu);
  return jobj;
}

int64_t jc_refqueue_remove(int64_t self) {
  if (self == 0) jc_throw_null();
  jc_queue *q = queue_of(self);
  if (q == NULL) return 0;
  for (;;) {
    jc_ref_process();
    pthread_mutex_lock(&q->mu);
    if (q->head != 0) {
      int64_t jobj = dequeue_locked(q);
      pthread_mutex_unlock(&q->mu);
      return jobj;
    }
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    ts.tv_nsec += 10000000L; /* 10ms poll interval */
    if (ts.tv_nsec >= 1000000000L) {
      ts.tv_sec++;
      ts.tv_nsec -= 1000000000L;
    }
    pthread_cond_timedwait(&q->cv, &q->mu, &ts);
    pthread_mutex_unlock(&q->mu);
  }
}

int64_t jc_refqueue_remove_timeout(int64_t self, int64_t millis) {
  if (self == 0) jc_throw_null();
  if (millis <= 0) return jc_refqueue_remove(self);
  jc_queue *q = queue_of(self);
  if (q == NULL) return 0;
  struct timespec start;
  clock_gettime(CLOCK_REALTIME, &start);
  int64_t endMs = (int64_t)start.tv_sec * 1000 + start.tv_nsec / 1000000 + millis;
  for (;;) {
    jc_ref_process();
    pthread_mutex_lock(&q->mu);
    if (q->head != 0) {
      int64_t jobj = dequeue_locked(q);
      pthread_mutex_unlock(&q->mu);
      return jobj;
    }
    struct timespec now;
    clock_gettime(CLOCK_REALTIME, &now);
    int64_t nowMs = (int64_t)now.tv_sec * 1000 + now.tv_nsec / 1000000;
    if (nowMs >= endMs) {
      pthread_mutex_unlock(&q->mu);
      return 0;
    }
    int64_t remain = endMs - nowMs;
    if (remain > 10) remain = 10;
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    ts.tv_nsec += (long)(remain * 1000000);
    if (ts.tv_nsec >= 1000000000L) {
      ts.tv_sec++;
      ts.tv_nsec -= 1000000000L;
    }
    pthread_cond_timedwait(&q->cv, &q->mu, &ts);
    pthread_mutex_unlock(&q->mu);
  }
}

/* --------------------------------------------------------- soft pressure */

static int32_t g_soft_pressure_active;

void jc_ref_soft_pressure_check(void) {
#ifndef JC_NO_GC
  if (__atomic_load_n(&g_soft_count, __ATOMIC_RELAXED) <= 0) return;
  size_t heap = GC_get_heap_size();
  if (heap <= 16u * 1024u * 1024u) return;
  size_t freeb = GC_get_free_bytes();
  /* Pressure sweep once more than half of the current heap is occupied.
     Boehm may grow the heap ahead of live data (especially on macOS), so
     waiting for a quarter-free heap can miss the sweep entirely when short
     lived allocations are reclaimed. */
  if (freeb >= heap / 2u) return;
  if (__atomic_exchange_n(&g_soft_pressure_active, 1, __ATOMIC_ACQ_REL)) return;
  if (__atomic_load_n(&g_soft_count, __ATOMIC_RELAXED) <= 0) {
    __atomic_store_n(&g_soft_pressure_active, 0, __ATOMIC_RELEASE);
    return;
  }
  /* Temporarily drop every soft strong keep, then collect.  Only referents
     that are not reachable from any strong root will have their disappearing
     link cleared; restore the soft keep for the rest. */
  pthread_mutex_lock(&g_ref_lock);
  for (jc_ref_node *n = g_ref_nodes; n != NULL; n = n->next) {
    jc_ref *r = n->ref;
    if (r == NULL || r->kind != JC_REF_SOFT ||
        r->state != JC_REF_ACTIVE || r->cell == NULL || r->soft_keep == NULL) {
      continue;
    }
    r->soft_keep = NULL;
    __atomic_sub_fetch(&g_soft_count, 1, __ATOMIC_RELAXED);
  }
  pthread_mutex_unlock(&g_ref_lock);
  GC_gcollect();
  pthread_mutex_lock(&g_ref_lock);
  for (jc_ref_node *n = g_ref_nodes; n != NULL; n = n->next) {
    jc_ref *r = n->ref;
    if (r == NULL || r->kind != JC_REF_SOFT ||
        r->state != JC_REF_ACTIVE || r->cell == NULL || r->soft_keep != NULL) {
      continue;
    }
    void *p = *(void *volatile *)r->cell;
    if (p != NULL) {
      r->soft_keep = p;
      __atomic_add_fetch(&g_soft_count, 1, __ATOMIC_RELAXED);
    }
  }
  pthread_mutex_unlock(&g_ref_lock);
  __atomic_store_n(&g_soft_pressure_active, 0, __ATOMIC_RELEASE);
  jc_ref_process();
  cleaner_wake();
#endif
}

/* --------------------------------------------------------- Cleaner */

static void cleaner_loop(void) {
  for (;;) {
    jc_ref_process();
    jc_cleaner_process();
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    ts.tv_nsec += 10000000L;
    if (ts.tv_nsec >= 1000000000L) {
      ts.tv_sec++;
      ts.tv_nsec -= 1000000000L;
    }
    pthread_mutex_lock(&g_clean_wait_lock);
    pthread_cond_timedwait(&g_clean_wait_cv, &g_clean_wait_lock, &ts);
    pthread_mutex_unlock(&g_clean_wait_lock);
  }
}

static void cleaner_task_run(int64_t arg) {
  (void)arg;
  cleaner_loop();
}

static void *cleaner_thread_main(void *arg) {
  (void)arg;
  jc_stack_init_current();
  jc_safepoint_register_current();
  jc_thread_register_worker("Cleaner");
  cleaner_loop();
  return NULL;
}

static void cleaner_wake(void) {
  pthread_mutex_lock(&g_clean_wait_lock);
  pthread_cond_broadcast(&g_clean_wait_cv);
  pthread_mutex_unlock(&g_clean_wait_lock);
}

static void cleaner_thread_start(void) {
  pthread_mutex_lock(&g_clean_start_lock);
  if (!g_cleaner_thread_started) {
    pthread_t tid;
#ifndef JC_NO_GC
    int rc = GC_pthread_create(&tid, NULL, cleaner_thread_main, NULL);
#else
    int rc = pthread_create(&tid, NULL, cleaner_thread_main, NULL);
#endif
    if (rc == 0) {
      pthread_detach(tid);
      g_cleaner_thread_started = 1;
    }
  }
  pthread_mutex_unlock(&g_clean_start_lock);
}

static void cleanable_clear_cell(jc_cleanable *c) {
  if (c == NULL || c->cell == NULL) return;
#ifndef JC_NO_GC
  GC_unregister_long_link(c->cell);
#endif
  *(void *volatile *)c->cell = NULL;
}

static void cleanable_remove_locked(jc_cleanable *c) {
  jc_cleanable **pp = &g_cleanables;
  while (*pp != NULL) {
    if (*pp == c) {
      *pp = c->next;
      c->next = NULL;
      return;
    }
    pp = &(*pp)->next;
  }
  c->next = NULL;
}

static void invoke_cleanable_action(jc_cleanable *c, int64_t action) {
  if (action == 0) return;
  jc_class *iface = jc_class_for_name("java/lang/Runnable");
  if (iface == NULL) return;
  void *fn = jc_itab_lookup_opt(jc_class_of(action), iface, "run", "()V");
  if (fn != NULL) (void)jc_catch_call1(fn, action);
}

void jc_cleaner_process(void) {
  for (;;) {
    jc_cleanable *due = NULL;
    int64_t action = 0;
    pthread_mutex_lock(&g_clean_lock);
    jc_cleanable **pp = &g_cleanables;
    while (*pp != NULL) {
      jc_cleanable *c = *pp;
      if (c->state == JC_CLEAN_ACTIVE && c->cell != NULL &&
          *(void *volatile *)c->cell == NULL) {
        *pp = c->next;
        c->next = NULL;
        c->state = JC_CLEAN_RUNNING;
        action = c->action;
        c->action = 0;
        cleanable_clear_cell(c);
        due = c;
        break;
      }
      pp = &c->next;
    }
    pthread_mutex_unlock(&g_clean_lock);
    if (due == NULL) return;
    invoke_cleanable_action(due, action);
    pthread_mutex_lock(&g_clean_lock);
    due->state = JC_CLEAN_DONE;
    pthread_mutex_unlock(&g_clean_lock);
  }
}

int64_t jc_cleaner_create(void) {
  jc_class *k = jc_class_for_name("java/lang/ref/Cleaner");
  if (k == NULL) jc_throw_null();
  jc_object *o = (jc_object *)jc_alloc(k);
  cleaner_thread_start();
  return (int64_t)(intptr_t)o;
}

int64_t jc_cleaner_create_factory(int64_t factory) {
  if (factory == 0) jc_throw_null();
  jc_class *k = jc_class_for_name("java/lang/ref/Cleaner");
  if (k == NULL) jc_throw_null();
  jc_object *o = (jc_object *)jc_alloc(k);
  int64_t task = jc_task_new_run(cleaner_task_run, 0);
  int64_t thread = jc_threadfactory_newThread(factory, task);
  if (thread == 0) jc_throw_null();
  jc_thread_start(thread);
  pthread_mutex_lock(&g_clean_start_lock);
  g_cleaner_thread_started = 1;
  pthread_mutex_unlock(&g_clean_start_lock);
  return (int64_t)(intptr_t)o;
}

int64_t jc_cleaner_register(int64_t self, int64_t obj, int64_t action) {
  if (self == 0 || obj == 0 || action == 0) jc_throw_null();
  jc_class *ck = jc_class_for_name("java/lang/ref/Cleaner$Cleanable");
  if (ck == NULL) jc_throw_null();
  jc_object *co = (jc_object *)jc_alloc(ck);
  jc_cleanable *c = (jc_cleanable *)GC_MALLOC(sizeof *c);
  if (c == NULL) {
    jc_class *oom = jc_class_for_name("java/lang/OutOfMemoryError");
    jc_throw_class(oom, "Java heap space");
    return 0;
  }
  memset(c, 0, sizeof *c);
  c->jobj = (int64_t)(intptr_t)co;
  c->action = action;
  c->state = JC_CLEAN_ACTIVE;
  c->cell = GC_MALLOC_ATOMIC(sizeof(void *));
  *(void **)c->cell = (void *)(intptr_t)obj;
#ifndef JC_NO_GC
  GC_register_long_link((void **)c->cell, (const void *)(intptr_t)obj);
#endif
  *(jc_cleanable **)((char *)co + 8) = c;
  pthread_mutex_lock(&g_clean_lock);
  c->next = g_cleanables;
  g_cleanables = c;
  pthread_mutex_unlock(&g_clean_lock);
  cleaner_thread_start();
  return (int64_t)(intptr_t)co;
}

void jc_cleanable_clean(int64_t self) {
  if (self == 0) jc_throw_null();
  jc_cleanable *c = *(jc_cleanable **)((char *)(intptr_t)self + 8);
  if (c == NULL) return;
  int64_t action = 0;
  pthread_mutex_lock(&g_clean_lock);
  if (c->state != JC_CLEAN_ACTIVE) {
    pthread_mutex_unlock(&g_clean_lock);
    return;
  }
  cleanable_remove_locked(c);
  c->state = JC_CLEAN_RUNNING;
  action = c->action;
  c->action = 0;
  cleanable_clear_cell(c);
  pthread_mutex_unlock(&g_clean_lock);
  invoke_cleanable_action(c, action);
  pthread_mutex_lock(&g_clean_lock);
  c->state = JC_CLEAN_DONE;
  pthread_mutex_unlock(&g_clean_lock);
}

/* ------------------------------------------------------------- system gc */

void jc_system_gc(void) {
  int32_t held = jc_gc_hold_begin();
  if (held) {
#ifndef JC_NO_GC
    /* Boehm GC performs its own stop-the-world pass.  Do not wrap it in an
       asynchronous safepoint stop: a thread interrupted while holding the
       collector or runtime locks would park here and deadlock collection.
       JNI critical sections defer collection through the GC gate. */
    /* First pass finds unreachable objects and clears weak links.
       Finalizers run afterwards; a second pass lets phantom/cleaner long
       links clear once finalization is complete. */
    GC_gcollect();
    GC_invoke_finalizers();
    GC_gcollect();
    GC_invoke_finalizers();
#endif
    jc_gc_hold_end();
  }
  jc_ref_process();
  cleaner_wake();
  jc_mgmt_on_gc();
}

void jc_system_runFinalization(void) {
  int32_t held = jc_gc_hold_begin();
  if (held) {
#ifndef JC_NO_GC
    GC_invoke_finalizers();
#endif
    jc_gc_hold_end();
  }
  jc_ref_process();
  cleaner_wake();
}

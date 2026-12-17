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
  jc_ref_node *node;  /* node in the pending-reference registry */
  int32_t kind;
  int32_t state;
};

typedef struct jc_queue {
  int64_t head;       /* Java Reference object at the queue head */
  int64_t tail;       /* Java Reference object at the queue tail */
  pthread_mutex_t mu;
  pthread_cond_t cv;
} jc_queue;

/* Registry is in C heap so the collector does not treat it as roots. */
static pthread_mutex_t g_ref_lock = PTHREAD_MUTEX_INITIALIZER;
static jc_ref_node *g_ref_nodes;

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

/* ------------------------------------------------------------- system gc */

void jc_system_gc(void) {
#ifndef JC_NO_GC
  /* Boehm GC performs its own stop-the-world pass.  Do not wrap it in an
     asynchronous safepoint stop: a thread interrupted while holding the
     collector or runtime locks would park here and deadlock the collection. */
  /* First pass finds unreachable objects and clears weak/soft links.
     Finalizers run afterwards; a second pass lets phantom long links clear
     once finalization is complete. */
  GC_gcollect();
  GC_invoke_finalizers();
  GC_gcollect();
  GC_invoke_finalizers();
#endif
  jc_ref_process();
  jc_mgmt_on_gc();
}

void jc_system_runFinalization(void) {
#ifndef JC_NO_GC
  GC_invoke_finalizers();
#endif
  jc_ref_process();
}

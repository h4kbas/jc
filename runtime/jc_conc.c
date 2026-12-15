/* java.util.concurrent subset: executors, futures and CountDownLatch. */
#include "jc.h"

#include <pthread.h>
#include <sched.h>
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef JC_NO_GC
#include <gc.h>
#endif

typedef struct jc_future {
  int32_t done;
  int32_t cancelled;
  int32_t failed;
  int64_t result;
  int64_t error;
  pthread_mutex_t mu;
  pthread_cond_t cv;
} jc_future;

typedef struct jc_task {
  int32_t kind; /* 0 Runnable, 1 Callable, 2 Runnable with a Future */
  int64_t obj;
  jc_future *future;
} jc_task;

typedef struct jc_executor {
  int32_t nthreads;
  int32_t shutdown;
  int32_t started;
  int32_t size;
  int32_t cap;
  jc_task *tasks;
  pthread_mutex_t mu;
  pthread_cond_t cv;
} jc_executor;

typedef struct jc_latch {
  int64_t count;
  pthread_mutex_t mu;
  pthread_cond_t cv;
} jc_latch;

static jc_future *future_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_future *f = *(jc_future **)((char *)(intptr_t)o + 8);
  if (f == NULL) jc_throw_null();
  return f;
}

static jc_executor *exec_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_executor *e = *(jc_executor **)((char *)(intptr_t)o + 8);
  if (e == NULL) jc_throw_null();
  return e;
}

static jc_latch *latch_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_latch *l = *(jc_latch **)((char *)(intptr_t)o + 8);
  if (l == NULL) jc_throw_null();
  return l;
}

static int64_t new_future(void) {
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/util/concurrent/FutureTask"));
  jc_future *f = (jc_future *)GC_MALLOC(sizeof(jc_future));
  memset(f, 0, sizeof *f);
  pthread_mutex_init(&f->mu, NULL);
  pthread_cond_init(&f->cv, NULL);
  *(jc_future **)((char *)o + 8) = f;
  return (int64_t)(intptr_t)o;
}

static int spawn(pthread_t *t, void *(*fn)(void *), void *arg) {
#ifndef JC_NO_GC
  return GC_pthread_create(t, NULL, fn, arg);
#else
  return pthread_create(t, NULL, fn, arg);
#endif
}

static void detach(pthread_t t) {
#ifndef JC_NO_GC
  GC_pthread_detach(t);
#else
  pthread_detach(t);
#endif
}

static void complete_future(jc_future *f, int64_t result) {
  if (f == NULL) return;
  pthread_mutex_lock(&f->mu);
  f->result = result;
  f->failed = 0;
  f->done = 1;
  pthread_cond_broadcast(&f->cv);
  pthread_mutex_unlock(&f->mu);
}

static void complete_future_err(jc_future *f, int64_t error) {
  if (f == NULL) return;
  pthread_mutex_lock(&f->mu);
  f->error = error;
  f->failed = 1;
  f->done = 1;
  pthread_cond_broadcast(&f->cv);
  pthread_mutex_unlock(&f->mu);
}

/* Throw CompletionException/ExecutionException wrapping a failure. */
/* Wrap a captured cause the way CompletableFuture reports it: message is the
   cause's toString, the cause object is attached. */
static int64_t cf_wrap(int64_t err, const char *class_name) {
  jc_class *k = jc_class_for_name(class_name);
  if (k == NULL) k = jc_class_for_name("java/lang/RuntimeException");
  jc_throwable *t = (jc_throwable *)jc_alloc(k);
  int64_t msg = jc_string_from_utf8("", 0);
  if (err) {
    jc_throwable *c = (jc_throwable *)(intptr_t)err;
    const char *n = c->klass ? c->klass->name : "?";
    char buf[512];
    int32_t i = 0;
    for (; *n && i < 500; n++) buf[i++] = (char)(*n == '/' ? '.' : *n);
    int64_t sb = jc_sb_new();
    jc_sb_append_str(sb, jc_string_from_utf8(buf, i));
    if (c->message) {
      jc_sb_append_str(sb, jc_string_from_utf8(": ", 2));
      jc_sb_append_str(sb, (int64_t)(intptr_t)c->message);
    }
    msg = jc_sb_to_string(sb);
  }
  jc_throwable_init_cause((int64_t)(intptr_t)t, msg, err);
  return (int64_t)(intptr_t)t;
}

static void cf_throw_wrapped(const char *class_name, int64_t err) {
  int64_t t = cf_wrap(err, class_name);
  jc_throw(t);
}

static int64_t future_result(jc_future *f, const char *wrap_class) {
  int64_t err = 0;
  int32_t failed = 0;
  pthread_mutex_lock(&f->mu);
  while (!f->done && !f->cancelled) pthread_cond_wait(&f->cv, &f->mu);
  int64_t result = f->result;
  failed = f->failed;
  err = f->error;
  pthread_mutex_unlock(&f->mu);
  if (failed) cf_throw_wrapped(wrap_class, err);
  return result;
}

static void run_task(jc_task *task) {
  if (task->kind == 0 || task->kind == 2) {
    void *fn = jc_itab_lookup(jc_class_of(task->obj), jc_class_for_name("java/lang/Runnable"),
                              "run", "()V");
    ((void (*)(int64_t))fn)(task->obj);
    if (task->kind == 2) complete_future(task->future, 0);
    return;
  }
  void *fn = jc_itab_lookup(jc_class_of(task->obj), jc_class_for_name("java/util/concurrent/Callable"),
                            "call", "()Ljava/lang/Object;");
  int64_t result = ((int64_t (*)(int64_t))fn)(task->obj);
  complete_future(task->future, result);
}

static void *worker_main(void *arg) {
  jc_executor *e = (jc_executor *)arg;
  for (;;) {
    pthread_mutex_lock(&e->mu);
    while (e->size == 0 && !e->shutdown) pthread_cond_wait(&e->cv, &e->mu);
    if (e->shutdown && e->size == 0) {
      pthread_mutex_unlock(&e->mu);
      return NULL;
    }
    jc_task task = e->tasks[0];
    if (e->size > 1) memmove(e->tasks, e->tasks + 1, sizeof(jc_task) * (size_t)(e->size - 1));
    e->size--;
    pthread_mutex_unlock(&e->mu);
    run_task(&task);
  }
}

static int64_t new_executor(int32_t nthreads) {
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/util/concurrent/ThreadPoolExecutor"));
  jc_executor *e = (jc_executor *)GC_MALLOC(sizeof(jc_executor));
  memset(e, 0, sizeof *e);
  e->nthreads = nthreads > 0 ? nthreads : 1;
  pthread_mutex_init(&e->mu, NULL);
  pthread_cond_init(&e->cv, NULL);
  *(jc_executor **)((char *)o + 8) = e;
  return (int64_t)(intptr_t)o;
}

int64_t jc_exec_new_fixed(int32_t n) { return new_executor(n); }
int64_t jc_exec_new_single(void) { return new_executor(1); }
int64_t jc_exec_new_cached(void) { return new_executor(4); }
int64_t jc_exec_new_work_stealing(void) { return new_executor(4); }

static void ensure_workers(jc_executor *e) {
  if (e->started) return;
  e->started = 1;
  for (int32_t i = 0; i < e->nthreads; i++) {
    pthread_t t;
    if (spawn(&t, worker_main, e) == 0) detach(t);
  }
}

static void enqueue(jc_executor *e, jc_task task) {
  pthread_mutex_lock(&e->mu);
  if (e->size == e->cap) {
    int32_t cap = e->cap ? e->cap * 2 : 16;
    jc_task *grown = (jc_task *)GC_MALLOC(sizeof(jc_task) * (size_t)cap);
    if (e->size) memcpy(grown, e->tasks, sizeof(jc_task) * (size_t)e->size);
    e->tasks = grown;
    e->cap = cap;
  }
  e->tasks[e->size++] = task;
  pthread_cond_signal(&e->cv);
  pthread_mutex_unlock(&e->mu);
}

void jc_exec_execute(int64_t o, int64_t runnable) {
  if (o == 0 || runnable == 0) jc_throw_null();
  jc_executor *e = exec_of(o);
  ensure_workers(e);
  enqueue(e, (jc_task){0, runnable, NULL});
}

int64_t jc_exec_submit(int64_t o, int64_t callable) {
  if (o == 0 || callable == 0) jc_throw_null();
  jc_executor *e = exec_of(o);
  ensure_workers(e);
  int64_t fut = new_future();
  enqueue(e, (jc_task){1, callable, future_of(fut)});
  return fut;
}

int64_t jc_exec_submit_runnable(int64_t o, int64_t runnable) {
  if (o == 0 || runnable == 0) jc_throw_null();
  /* Wrap the Runnable as a Callable returning null. */
  jc_executor *e = exec_of(o);
  ensure_workers(e);
  int64_t fut = new_future();
  enqueue(e, (jc_task){2, runnable, future_of(fut)});
  return fut;
}

void jc_exec_shutdown(int64_t o) {
  jc_executor *e = exec_of(o);
  pthread_mutex_lock(&e->mu);
  e->shutdown = 1;
  pthread_cond_broadcast(&e->cv);
  pthread_mutex_unlock(&e->mu);
}

void jc_exec_shutdown_now(int64_t o) {
  jc_executor *e = exec_of(o);
  pthread_mutex_lock(&e->mu);
  e->shutdown = 1;
  e->size = 0;
  pthread_cond_broadcast(&e->cv);
  pthread_mutex_unlock(&e->mu);
}

int64_t jc_exec_shutdown_now_list(int64_t o) {
  jc_exec_shutdown_now(o);
  int64_t list = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/util/ArrayList"));
  jc_list_init(list);
  return list;
}

int32_t jc_exec_isShutdown(int64_t o) { return exec_of(o)->shutdown; }

int64_t jc_future_get(int64_t o) {
  return future_result(future_of(o), "java/util/concurrent/ExecutionException");
}

int64_t jc_future_get_timeout(int64_t o, int64_t millis) {
  jc_future *f = future_of(o);
  struct timespec ts;
  clock_gettime(CLOCK_REALTIME, &ts);
  ts.tv_sec += (time_t)(millis / 1000);
  ts.tv_nsec += (long)((millis % 1000) * 1000000L);
  if (ts.tv_nsec >= 1000000000L) {
    ts.tv_sec++;
    ts.tv_nsec -= 1000000000L;
  }
  pthread_mutex_lock(&f->mu);
  while (!f->done && !f->cancelled) {
    if (pthread_cond_timedwait(&f->cv, &f->mu, &ts) != 0) break;
  }
  int32_t failed = f->failed;
  int64_t err = f->error;
  int64_t result = f->result;
  pthread_mutex_unlock(&f->mu);
  if (failed) cf_throw_wrapped("java/util/concurrent/ExecutionException", err);
  return result;
}

int32_t jc_future_isDone(int64_t o) {
  jc_future *f = future_of(o);
  pthread_mutex_lock(&f->mu);
  int32_t done = f->done || f->cancelled;
  pthread_mutex_unlock(&f->mu);
  return done;
}

int32_t jc_future_completedExceptionally(int64_t o) {
  jc_future *f = future_of(o);
  pthread_mutex_lock(&f->mu);
  int32_t failed = f->failed;
  pthread_mutex_unlock(&f->mu);
  return failed;
}

int32_t jc_future_cancel(int64_t o, int32_t interrupt) {
  (void)interrupt;
  jc_future *f = future_of(o);
  pthread_mutex_lock(&f->mu);
  int32_t was = f->done;
  f->cancelled = 1;
  pthread_cond_broadcast(&f->cv);
  pthread_mutex_unlock(&f->mu);
  return was ? 0 : 1;
}

/* ------------------------------------------------------- CountDownLatch */

void jc_latch_new(int64_t o, int32_t count) {
  if (o == 0) jc_throw_null();
  jc_latch *l = (jc_latch *)GC_MALLOC(sizeof(jc_latch));
  l->count = count;
  pthread_mutex_init(&l->mu, NULL);
  pthread_cond_init(&l->cv, NULL);
  *(jc_latch **)((char *)(intptr_t)o + 8) = l;
}

void jc_latch_countDown(int64_t o) {
  jc_latch *l = latch_of(o);
  pthread_mutex_lock(&l->mu);
  if (l->count > 0) l->count--;
  if (l->count == 0) pthread_cond_broadcast(&l->cv);
  pthread_mutex_unlock(&l->mu);
}

void jc_latch_await(int64_t o) {
  jc_latch *l = latch_of(o);
  pthread_mutex_lock(&l->mu);
  while (l->count > 0) pthread_cond_wait(&l->cv, &l->mu);
  pthread_mutex_unlock(&l->mu);
}

int32_t jc_latch_await_timeout(int64_t o, int64_t millis) {
  jc_latch *l = latch_of(o);
  struct timespec ts;
  clock_gettime(CLOCK_REALTIME, &ts);
  ts.tv_sec += (time_t)(millis / 1000);
  ts.tv_nsec += (long)((millis % 1000) * 1000000L);
  if (ts.tv_nsec >= 1000000000L) {
    ts.tv_sec++;
    ts.tv_nsec -= 1000000000L;
  }
  pthread_mutex_lock(&l->mu);
  while (l->count > 0) {
    if (pthread_cond_timedwait(&l->cv, &l->mu, &ts) != 0) break;
  }
  int32_t done = l->count == 0;
  pthread_mutex_unlock(&l->mu);
  return done;
}

int64_t jc_latch_getCount(int64_t o) {
  jc_latch *l = latch_of(o);
  pthread_mutex_lock(&l->mu);
  int64_t count = l->count;
  pthread_mutex_unlock(&l->mu);
  return count;
}

/* ------------------------------------------ atomics, locks, ThreadLocal */

int64_t jc_atomic_get(int64_t o) {
  if (o == 0) jc_throw_null();
  return __atomic_load_n((int64_t *)((char *)(intptr_t)o + 8), __ATOMIC_SEQ_CST);
}

void jc_atomic_set(int64_t o, int64_t v) {
  if (o == 0) jc_throw_null();
  __atomic_store_n((int64_t *)((char *)(intptr_t)o + 8), v, __ATOMIC_SEQ_CST);
}

int64_t jc_atomic_getAndSet(int64_t o, int64_t v) {
  if (o == 0) jc_throw_null();
  return __atomic_exchange_n((int64_t *)((char *)(intptr_t)o + 8), v, __ATOMIC_SEQ_CST);
}

int32_t jc_atomic_compareAndSet(int64_t o, int64_t expect, int64_t update) {
  if (o == 0) jc_throw_null();
  int64_t *slot = (int64_t *)((char *)(intptr_t)o + 8);
  int64_t cur = __atomic_load_n(slot, __ATOMIC_SEQ_CST);
  while (cur == expect) {
    if (__atomic_compare_exchange_n(slot, &cur, update, 0, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST)) {
      return 1;
    }
  }
  return 0;
}

int64_t jc_atomic_addAndGet(int64_t o, int64_t delta) {
  if (o == 0) jc_throw_null();
  return __atomic_add_fetch((int64_t *)((char *)(intptr_t)o + 8), delta, __ATOMIC_SEQ_CST);
}

int64_t jc_atomic_getAndAdd(int64_t o, int64_t delta) {
  if (o == 0) jc_throw_null();
  return __atomic_fetch_add((int64_t *)((char *)(intptr_t)o + 8), delta, __ATOMIC_SEQ_CST);
}

int64_t jc_atomic_incrementAndGet(int64_t o) { return jc_atomic_addAndGet(o, 1); }
int64_t jc_atomic_getAndIncrement(int64_t o) { return jc_atomic_getAndAdd(o, 1); }
int64_t jc_atomic_decrementAndGet(int64_t o) { return jc_atomic_addAndGet(o, -1); }

/* ------------------------------------------------------------ locks */

void jc_lock_init(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_monitor_enter(o);
  jc_monitor_exit(o);
}
int32_t jc_lock_isHeldByCurrent(int64_t o) { return jc_monitor_owned_by_current(o); }

/* ------------------------------------------------------- ThreadLocal */

typedef struct jc_tls {
  pthread_key_t key;
  int32_t keyReady;
  int64_t supplier;
} jc_tls;

static jc_tls *tls_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_tls *t = *(jc_tls **)((char *)(intptr_t)o + 8);
  if (t == NULL) {
    t = (jc_tls *)GC_MALLOC(sizeof(jc_tls));
    memset(t, 0, sizeof *t);
    *(jc_tls **)((char *)(intptr_t)o + 8) = t;
  }
  return t;
}

static void tls_ensure_key(jc_tls *t) {
  if (t->keyReady) return;
  pthread_key_create(&t->key, NULL);
  t->keyReady = 1;
}

void jc_tls_init(int64_t o) { tls_of(o); }

int64_t jc_tls_with(int64_t supplier) {
  if (supplier == 0) jc_throw_null();
  int64_t o = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/lang/ThreadLocal"));
  jc_tls *t = tls_of(o);
  t->supplier = supplier;
  return o;
}

void jc_tls_init_supplier(int64_t o, int64_t supplier) {
  jc_tls *t = tls_of(o);
  t->supplier = supplier;
}

int64_t jc_tls_get(int64_t o) {
  jc_tls *t = tls_of(o);
  tls_ensure_key(t);
  int64_t v = (int64_t)(intptr_t)pthread_getspecific(t->key);
  if (v == 0 && t->supplier != 0) {
    void *fn = jc_itab_lookup(jc_class_of(t->supplier), jc_class_for_name("java/util/function/Supplier"),
                              "get", "()Ljava/lang/Object;");
    v = ((int64_t (*)(int64_t))fn)(t->supplier);
    pthread_setspecific(t->key, (void *)(intptr_t)v);
  }
  return v;
}

void jc_tls_set(int64_t o, int64_t v) {
  jc_tls *t = tls_of(o);
  tls_ensure_key(t);
  pthread_setspecific(t->key, (void *)(intptr_t)v);
}

void jc_tls_remove(int64_t o) {
  jc_tls *t = tls_of(o);
  tls_ensure_key(t);
  pthread_setspecific(t->key, NULL);
}

/* ------------------------------------------------------- TimeUnit */

int64_t jc_timeunit_of(int32_t ordinal) {
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/util/concurrent/TimeUnit"));
  *(int32_t *)((char *)o + 8) = ordinal;
  return (int64_t)(intptr_t)o;
}

int64_t jc_timeunit_toMillis(int64_t unit, int64_t value) {
  if (unit == 0) jc_throw_null();
  int32_t ord = *(int32_t *)((char *)(intptr_t)unit + 8);
  switch (ord) {
    case 0: return value / 1000000;            /* NANOSECONDS */
    case 1: return value / 1000;               /* MICROSECONDS */
    case 2: return value;                      /* MILLISECONDS */
    case 3: return value * 1000;               /* SECONDS */
    case 4: return value * 60000;              /* MINUTES */
    case 5: return value * 3600000;            /* HOURS */
    default: return value * 86400000;          /* DAYS */
  }
}

int64_t jc_future_get_unit(int64_t future, int64_t value, int64_t unit) {
  return jc_future_get_timeout(future, jc_timeunit_toMillis(unit, value));
}

int32_t jc_latch_await_unit(int64_t latch, int64_t value, int64_t unit) {
  return jc_latch_await_timeout(latch, jc_timeunit_toMillis(unit, value));
}

/* --------------------------------------------- ConcurrentHashMap locking */

static pthread_mutex_t g_chm_lock = PTHREAD_MUTEX_INITIALIZER;

int64_t jc_chm_put(int64_t m, int64_t k, int64_t v) {
  pthread_mutex_lock(&g_chm_lock);
  int64_t old = jc_map_put(m, k, v);
  pthread_mutex_unlock(&g_chm_lock);
  return old;
}

int64_t jc_chm_get(int64_t m, int64_t k) {
  pthread_mutex_lock(&g_chm_lock);
  int64_t v = jc_map_get(m, k);
  pthread_mutex_unlock(&g_chm_lock);
  return v;
}

int32_t jc_chm_putIfAbsent(int64_t m, int64_t k, int64_t v) {
  pthread_mutex_lock(&g_chm_lock);
  int64_t old = jc_map_get(m, k);
  if (old == 0) jc_map_put(m, k, v);
  pthread_mutex_unlock(&g_chm_lock);
  return old;
}

int64_t jc_chm_remove(int64_t m, int64_t k) {
  pthread_mutex_lock(&g_chm_lock);
  int64_t old = jc_map_remove(m, k);
  pthread_mutex_unlock(&g_chm_lock);
  return old;
}

int32_t jc_chm_contains(int64_t m, int64_t k) {
  pthread_mutex_lock(&g_chm_lock);
  int32_t has = jc_map_contains(m, k);
  pthread_mutex_unlock(&g_chm_lock);
  return has;
}

int32_t jc_chm_size(int64_t m) {
  pthread_mutex_lock(&g_chm_lock);
  int32_t n = jc_map_size(m);
  pthread_mutex_unlock(&g_chm_lock);
  return n;
}

int32_t jc_chm_isEmpty(int64_t m) {
  pthread_mutex_lock(&g_chm_lock);
  int32_t empty = jc_map_isEmpty(m);
  pthread_mutex_unlock(&g_chm_lock);
  return empty;
}

void jc_chm_clear(int64_t m) {
  pthread_mutex_lock(&g_chm_lock);
  jc_map_clear(m);
  pthread_mutex_unlock(&g_chm_lock);
}

int64_t jc_chm_getOrDefault(int64_t m, int64_t k, int64_t d) {
  pthread_mutex_lock(&g_chm_lock);
  int64_t v = jc_map_get(m, k);
  pthread_mutex_unlock(&g_chm_lock);
  return v != 0 ? v : d;
}

int64_t jc_chm_replace_kv(int64_t m, int64_t k, int64_t v) {
  pthread_mutex_lock(&g_chm_lock);
  int64_t old = jc_map_get(m, k);
  if (old != 0) jc_map_put(m, k, v);
  pthread_mutex_unlock(&g_chm_lock);
  return old != 0 ? old : (int64_t)0;
}

int32_t jc_chm_replace_kvv(int64_t m, int64_t k, int64_t expect, int64_t v) {
  pthread_mutex_lock(&g_chm_lock);
  int64_t old = jc_map_get(m, k);
  int32_t ok = 0;
  if (old == expect) {
    if (expect == 0) {
      ok = 0;
    } else {
      jc_map_put(m, k, v);
      ok = 1;
    }
  }
  pthread_mutex_unlock(&g_chm_lock);
  return ok;
}

int32_t jc_chm_remove_kv(int64_t m, int64_t k, int64_t v) {
  pthread_mutex_lock(&g_chm_lock);
  int64_t old = jc_map_get(m, k);
  int32_t ok = 0;
  if (old != 0 && old == v) {
    jc_map_remove(m, k);
    ok = 1;
  }
  pthread_mutex_unlock(&g_chm_lock);
  return ok;
}

static int64_t call_function1(int64_t fn, int64_t arg) {
  void *fp = jc_itab_lookup(jc_class_of(fn), jc_class_for_name("java/util/function/Function"),
                            "apply", "(Ljava/lang/Object;)Ljava/lang/Object;");
  return ((int64_t (*)(int64_t, int64_t))fp)(fn, arg);
}

static int64_t call_bifunction(int64_t fn, int64_t a, int64_t b) {
  void *fp = jc_itab_lookup(jc_class_of(fn), jc_class_for_name("java/util/function/BiFunction"),
                            "apply", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;");
  return ((int64_t (*)(int64_t, int64_t, int64_t))fp)(fn, a, b);
}

int64_t jc_chm_computeIfAbsent(int64_t m, int64_t k, int64_t fn) {
  pthread_mutex_lock(&g_chm_lock);
  int64_t old = jc_map_get(m, k);
  pthread_mutex_unlock(&g_chm_lock);
  if (old != 0) return old;
  int64_t v = call_function1(fn, k);
  if (v == 0) return 0;
  pthread_mutex_lock(&g_chm_lock);
  old = jc_map_get(m, k);
  if (old == 0) jc_map_put(m, k, v);
  pthread_mutex_unlock(&g_chm_lock);
  return old != 0 ? old : v;
}

int64_t jc_chm_computeIfPresent(int64_t m, int64_t k, int64_t fn) {
  pthread_mutex_lock(&g_chm_lock);
  int64_t old = jc_map_get(m, k);
  pthread_mutex_unlock(&g_chm_lock);
  if (old == 0) return 0;
  int64_t v = call_bifunction(fn, k, old);
  pthread_mutex_lock(&g_chm_lock);
  if (v == 0) {
    jc_map_remove(m, k);
  } else {
    jc_map_put(m, k, v);
  }
  pthread_mutex_unlock(&g_chm_lock);
  return v;
}

int64_t jc_chm_compute(int64_t m, int64_t k, int64_t fn) {
  pthread_mutex_lock(&g_chm_lock);
  int64_t old = jc_map_get(m, k);
  pthread_mutex_unlock(&g_chm_lock);
  int64_t v = call_bifunction(fn, k, old);
  pthread_mutex_lock(&g_chm_lock);
  if (v == 0) {
    jc_map_remove(m, k);
  } else {
    jc_map_put(m, k, v);
  }
  pthread_mutex_unlock(&g_chm_lock);
  return v;
}

int64_t jc_chm_merge(int64_t m, int64_t k, int64_t v, int64_t fn) {
  pthread_mutex_lock(&g_chm_lock);
  int64_t old = jc_map_get(m, k);
  pthread_mutex_unlock(&g_chm_lock);
  if (old == 0) {
    if (v != 0) {
      pthread_mutex_lock(&g_chm_lock);
      old = jc_map_get(m, k);
      if (old == 0) jc_map_put(m, k, v);
      pthread_mutex_unlock(&g_chm_lock);
      return old != 0 ? old : v;
    }
    return 0;
  }
  int64_t nv = call_bifunction(fn, old, v);
  pthread_mutex_lock(&g_chm_lock);
  if (nv == 0) {
    jc_map_remove(m, k);
  } else {
    jc_map_put(m, k, nv);
  }
  pthread_mutex_unlock(&g_chm_lock);
  return nv;
}

int64_t jc_chm_keySet(int64_t m) { return jc_map_keySet(m); }
int64_t jc_chm_entrySet(int64_t m) { return jc_map_entrySet(m); }
int64_t jc_chm_values(int64_t m) { return jc_map_values(m); }

/* --------------------------------------------- CompletableFuture support */

typedef struct cf_link {
  int32_t kind; /* 0 supplier, 1 apply, 2 accept, 3 run, 4 exceptionally, 5 handle, 6 whenComplete */
  int64_t src;
  int64_t target;
  int64_t fn;
} cf_link;

/* Layout mirror of the runtime's jc_frame: env first, then prev/pc. */
typedef struct cf_jframe {
  jmp_buf env;
  void *prev;
  int32_t pc;
} cf_jframe;

static void *cf_thread(void *arg) {
  cf_link *l = (cf_link *)arg;
  jc_future *target = future_of(l->target);
  cf_jframe *fr = (cf_jframe *)jc_frame_push();
  jc_frame_arm();
  if (setjmp(fr->env) != 0) {
    complete_future_err(target, jc_take_pending());
    return NULL;
  }
  if (l->kind == 0) {
    void *fn = jc_itab_lookup(jc_class_of(l->fn), jc_class_for_name("java/util/function/Supplier"),
                              "get", "()Ljava/lang/Object;");
    complete_future(target, ((int64_t (*)(int64_t))fn)(l->fn));
    return NULL;
  }
  jc_future *src = future_of(l->src);
  pthread_mutex_lock(&src->mu);
  while (!src->done && !src->cancelled) pthread_cond_wait(&src->cv, &src->mu);
  int32_t failed = src->failed;
  int64_t err = src->error;
  int64_t input = src->result;
  pthread_mutex_unlock(&src->mu);
  switch (l->kind) {
    case 1: {
      if (failed) {
        complete_future_err(target, err);
        break;
      }
      void *fn = jc_itab_lookup(jc_class_of(l->fn), jc_class_for_name("java/util/function/Function"),
                                "apply", "(Ljava/lang/Object;)Ljava/lang/Object;");
      complete_future(target, ((int64_t (*)(int64_t, int64_t))fn)(l->fn, input));
      break;
    }
    case 2: {
      if (failed) {
        complete_future_err(target, err);
        break;
      }
      void *fn = jc_itab_lookup(jc_class_of(l->fn), jc_class_for_name("java/util/function/Consumer"),
                                "accept", "(Ljava/lang/Object;)V");
      ((void (*)(int64_t, int64_t))fn)(l->fn, input);
      complete_future(target, 0);
      break;
    }
    case 3: {
      if (failed) {
        complete_future_err(target, err);
        break;
      }
      void *fn = jc_itab_lookup(jc_class_of(l->fn), jc_class_for_name("java/lang/Runnable"),
                                "run", "()V");
      ((void (*)(int64_t))fn)(l->fn);
      complete_future(target, 0);
      break;
    }
    case 4: {
      if (failed) {
        complete_future(target, call_function1(l->fn,
          cf_wrap(err, "java/util/concurrent/CompletionException")));
      } else {
        complete_future(target, input);
      }
      break;
    }
    case 5: {
      int64_t r = failed
        ? call_bifunction(l->fn, 0, cf_wrap(err, "java/util/concurrent/CompletionException"))
        : call_bifunction(l->fn, input, 0);
      complete_future(target, r);
      break;
    }
    case 6: {
      void *fn = jc_itab_lookup(jc_class_of(l->fn), jc_class_for_name("java/util/function/BiConsumer"),
                                "accept", "(Ljava/lang/Object;Ljava/lang/Object;)V");
      ((void (*)(int64_t, int64_t, int64_t))fn)(l->fn, input,
        failed ? cf_wrap(err, "java/util/concurrent/CompletionException") : 0);
      if (failed) {
        complete_future_err(target, err);
      } else {
        complete_future(target, input);
      }
      break;
    }
  }
  return NULL;
}

void jc_cf_init(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_future *f = (jc_future *)GC_MALLOC(sizeof(jc_future));
  memset(f, 0, sizeof *f);
  pthread_mutex_init(&f->mu, NULL);
  pthread_cond_init(&f->cv, NULL);
  *(jc_future **)((char *)(intptr_t)o + 8) = f;
}

static int64_t new_cf(void) {
  int64_t o = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/util/concurrent/CompletableFuture"));
  jc_cf_init(o);
  return o;
}

static void cf_spawn(cf_link *l) {
  pthread_t t;
  if (spawn(&t, cf_thread, l) == 0) detach(t);
}

int64_t jc_cf_supply_async(int64_t supplier, int64_t executor) {
  (void)executor;
  if (supplier == 0) jc_throw_null();
  int64_t target = new_cf();
  cf_link *l = (cf_link *)GC_MALLOC(sizeof(cf_link));
  l->kind = 0;
  l->src = 0;
  l->target = target;
  l->fn = supplier;
  cf_spawn(l);
  return target;
}

int64_t jc_cf_run_async(int64_t runnable, int64_t executor) {
  (void)executor;
  if (runnable == 0) jc_throw_null();
  int64_t target = new_cf();
  cf_link *l = (cf_link *)GC_MALLOC(sizeof(cf_link));
  l->kind = 3;
  l->src = target;
  l->target = target;
  l->fn = runnable;
  cf_spawn(l);
  return target;
}

int64_t jc_cf_completed(int64_t value) {
  int64_t o = new_cf();
  complete_future(future_of(o), value);
  return o;
}

int32_t jc_cf_complete(int64_t o, int64_t value) {
  jc_future *f = future_of(o);
  pthread_mutex_lock(&f->mu);
  int32_t was = f->done;
  if (!f->done) {
    f->result = value;
    f->failed = 0;
    f->done = 1;
    pthread_cond_broadcast(&f->cv);
  }
  pthread_mutex_unlock(&f->mu);
  return was ? 0 : 1;
}

int32_t jc_cf_completeExceptionally(int64_t o, int64_t err) {
  jc_future *f = future_of(o);
  pthread_mutex_lock(&f->mu);
  int32_t was = f->done;
  int32_t failed = 1;
  pthread_mutex_unlock(&f->mu);
  if (!was) complete_future_err(f, err);
  (void)failed;
  return was ? 0 : 1;
}

int64_t jc_cf_join(int64_t o) {
  return future_result(future_of(o), "java/util/concurrent/CompletionException");
}
int32_t jc_cf_isDone(int64_t o) { return jc_future_isDone(o); }
int32_t jc_cf_completedExceptionally(int64_t o) { return jc_future_completedExceptionally(o); }

static int64_t cf_chain(int64_t src, int64_t fn, int32_t kind) {
  if (fn == 0) jc_throw_null();
  int64_t target = new_cf();
  cf_link *l = (cf_link *)GC_MALLOC(sizeof(cf_link));
  l->kind = kind;
  l->src = src;
  l->target = target;
  l->fn = fn;
  cf_spawn(l);
  return target;
}

int64_t jc_cf_thenApply(int64_t src, int64_t fn) { return cf_chain(src, fn, 1); }
int64_t jc_cf_thenAccept(int64_t src, int64_t cons) { return cf_chain(src, cons, 2); }
int64_t jc_cf_thenRun(int64_t src, int64_t runnable) { return cf_chain(src, runnable, 3); }
int64_t jc_cf_thenCompose(int64_t src, int64_t fn) { return cf_chain(src, fn, 1); }
int64_t jc_cf_exceptionally(int64_t src, int64_t fn) { return cf_chain(src, fn, 4); }
int64_t jc_cf_handle(int64_t src, int64_t fn) { return cf_chain(src, fn, 5); }
int64_t jc_cf_whenComplete(int64_t src, int64_t fn) { return cf_chain(src, fn, 6); }

/* ------------------------------------------- read/write locks */

typedef struct jc_rw {
  pthread_rwlock_t rw;
  int32_t kind;
} jc_rw;

typedef struct jc_lock_ref {
  jc_rw *rw;
  int32_t kind; /* 0 read, 1 write */
} jc_lock_ref;

void jc_rwlock_init(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_rw *rw = (jc_rw *)GC_MALLOC(sizeof(jc_rw));
  pthread_rwlock_init(&rw->rw, NULL);
  rw->kind = 2;
  *(jc_rw **)((char *)(intptr_t)o + 8) = rw;
}

static int64_t rw_lock_obj(int64_t parent, int32_t kind) {
  jc_rw *rw = *(jc_rw **)((char *)(intptr_t)parent + 8);
  jc_lock_ref *ref = (jc_lock_ref *)GC_MALLOC(sizeof(jc_lock_ref));
  ref->rw = rw;
  ref->kind = kind;
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name(
      kind == 0 ? "java/util/concurrent/locks/ReentrantReadWriteLock$ReadLock"
                : "java/util/concurrent/locks/ReentrantReadWriteLock$WriteLock"));
  *(jc_lock_ref **)((char *)o + 8) = ref;
  return (int64_t)(intptr_t)o;
}

int64_t jc_rwlock_readLock(int64_t o) { return rw_lock_obj(o, 0); }
int64_t jc_rwlock_writeLock(int64_t o) { return rw_lock_obj(o, 1); }

static const char *lock_class_name(int64_t o) {
  if (o == 0) return "";
  jc_class *k = jc_class_of(o);
  return k != NULL ? k->name : "";
}

static int32_t is_rw_lock(int64_t o) {
  const char *n = lock_class_name(o);
  return strstr(n, "ReentrantReadWriteLock$ReadLock") != NULL ||
         strstr(n, "ReentrantReadWriteLock$WriteLock") != NULL;
}

void jc_lock_lock(int64_t o) {
  if (is_rw_lock(o)) {
    jc_lock_ref *ref = *(jc_lock_ref **)((char *)(intptr_t)o + 8);
    if (ref->kind == 0) pthread_rwlock_rdlock(&ref->rw->rw);
    else pthread_rwlock_wrlock(&ref->rw->rw);
    return;
  }
  jc_monitor_enter(o);
}

void jc_lock_unlock(int64_t o) {
  if (is_rw_lock(o)) {
    jc_lock_ref *ref = *(jc_lock_ref **)((char *)(intptr_t)o + 8);
    pthread_rwlock_unlock(&ref->rw->rw);
    return;
  }
  jc_monitor_exit(o);
}

int32_t jc_lock_tryLock(int64_t o) {
  if (is_rw_lock(o)) {
    jc_lock_ref *ref = *(jc_lock_ref **)((char *)(intptr_t)o + 8);
    if (ref->kind == 0) return pthread_rwlock_tryrdlock(&ref->rw->rw) == 0;
    return pthread_rwlock_trywrlock(&ref->rw->rw) == 0;
  }
  return jc_monitor_tryenter(o);
}

/* ---------------------------------------- ConcurrentLinkedQueue */

static pthread_mutex_t g_clq_lock = PTHREAD_MUTEX_INITIALIZER;

int32_t jc_clq_add(int64_t q, int64_t v) {
  pthread_mutex_lock(&g_clq_lock);
  int32_t r = jc_list_add(q, v);
  pthread_mutex_unlock(&g_clq_lock);
  return r;
}

int64_t jc_clq_poll(int64_t q) {
  pthread_mutex_lock(&g_clq_lock);
  int64_t v = jc_list_poll(q);
  pthread_mutex_unlock(&g_clq_lock);
  return v;
}

int64_t jc_clq_peek(int64_t q) {
  pthread_mutex_lock(&g_clq_lock);
  int64_t v = jc_list_peek_first(q);
  pthread_mutex_unlock(&g_clq_lock);
  return v;
}

int32_t jc_clq_size(int64_t q) {
  pthread_mutex_lock(&g_clq_lock);
  int32_t n = jc_list_size(q);
  pthread_mutex_unlock(&g_clq_lock);
  return n;
}

int32_t jc_clq_contains(int64_t q, int64_t v) {
  pthread_mutex_lock(&g_clq_lock);
  int32_t r = jc_list_contains(q, v);
  pthread_mutex_unlock(&g_clq_lock);
  return r;
}

int32_t jc_clq_remove_obj(int64_t q, int64_t v) {
  pthread_mutex_lock(&g_clq_lock);
  int32_t r = jc_list_remove_obj(q, v);
  pthread_mutex_unlock(&g_clq_lock);
  return r;
}

void jc_clq_clear(int64_t q) {
  pthread_mutex_lock(&g_clq_lock);
  jc_list_clear(q);
  pthread_mutex_unlock(&g_clq_lock);
}

int32_t jc_clq_isEmpty(int64_t q) {
  pthread_mutex_lock(&g_clq_lock);
  int32_t empty = jc_list_size(q) == 0;
  pthread_mutex_unlock(&g_clq_lock);
  return empty;
}

int64_t jc_clq_iterator(int64_t q) { return jc_list_iterator(q); }
int64_t jc_clq_to_string(int64_t q) { return jc_list_to_string(q); }

/* ------------------------------------------- Semaphore, CyclicBarrier, Condition */

typedef struct jc_sem {
  int32_t permits;
  pthread_mutex_t mu;
  pthread_cond_t cv;
} jc_sem;

typedef struct jc_barrier {
  int32_t parties;
  int32_t waiting;
  int32_t generation;
  int64_t action;
  pthread_mutex_t mu;
  pthread_cond_t cv;
} jc_barrier;

void jc_sem_init(int64_t o, int32_t permits) {
  if (o == 0) jc_throw_null();
  jc_sem *s = (jc_sem *)GC_MALLOC(sizeof(jc_sem));
  s->permits = permits;
  pthread_mutex_init(&s->mu, NULL);
  pthread_cond_init(&s->cv, NULL);
  *(jc_sem **)((char *)(intptr_t)o + 8) = s;
}

static jc_sem *sem_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_sem *s = *(jc_sem **)((char *)(intptr_t)o + 8);
  if (s == NULL) jc_throw_null();
  return s;
}

void jc_sem_acquire(int64_t o) {
  jc_sem *s = sem_of(o);
  pthread_mutex_lock(&s->mu);
  while (s->permits <= 0) pthread_cond_wait(&s->cv, &s->mu);
  s->permits--;
  pthread_mutex_unlock(&s->mu);
}

void jc_sem_acquire_n(int64_t o, int32_t n) {
  jc_sem *s = sem_of(o);
  pthread_mutex_lock(&s->mu);
  while (s->permits < n) pthread_cond_wait(&s->cv, &s->mu);
  s->permits -= n;
  pthread_mutex_unlock(&s->mu);
}

int32_t jc_sem_tryAcquire(int64_t o) {
  jc_sem *s = sem_of(o);
  pthread_mutex_lock(&s->mu);
  int32_t ok = 0;
  if (s->permits > 0) {
    s->permits--;
    ok = 1;
  }
  pthread_mutex_unlock(&s->mu);
  return ok;
}

int32_t jc_sem_tryAcquire_timeout(int64_t o, int64_t millis) {
  jc_sem *s = sem_of(o);
  struct timespec ts;
  clock_gettime(CLOCK_REALTIME, &ts);
  ts.tv_sec += (time_t)(millis / 1000);
  ts.tv_nsec += (long)((millis % 1000) * 1000000L);
  if (ts.tv_nsec >= 1000000000L) {
    ts.tv_sec++;
    ts.tv_nsec -= 1000000000L;
  }
  pthread_mutex_lock(&s->mu);
  while (s->permits <= 0) {
    if (pthread_cond_timedwait(&s->cv, &s->mu, &ts) != 0) break;
  }
  int32_t ok = 0;
  if (s->permits > 0) {
    s->permits--;
    ok = 1;
  }
  pthread_mutex_unlock(&s->mu);
  return ok;
}

void jc_sem_release(int64_t o) {
  jc_sem *s = sem_of(o);
  pthread_mutex_lock(&s->mu);
  s->permits++;
  pthread_cond_signal(&s->cv);
  pthread_mutex_unlock(&s->mu);
}

void jc_sem_release_n(int64_t o, int32_t n) {
  jc_sem *s = sem_of(o);
  pthread_mutex_lock(&s->mu);
  s->permits += n;
  pthread_cond_broadcast(&s->cv);
  pthread_mutex_unlock(&s->mu);
}

int32_t jc_sem_available(int64_t o) { return sem_of(o)->permits; }

int32_t jc_sem_drain(int64_t o) {
  jc_sem *s = sem_of(o);
  pthread_mutex_lock(&s->mu);
  int32_t n = s->permits;
  s->permits = 0;
  pthread_mutex_unlock(&s->mu);
  return n;
}

/* CyclicBarrier */

static void barrier_init(int64_t o, int32_t parties, int64_t action) {
  if (o == 0) jc_throw_null();
  jc_barrier *b = (jc_barrier *)GC_MALLOC(sizeof(jc_barrier));
  b->parties = parties > 0 ? parties : 1;
  b->waiting = 0;
  b->generation = 0;
  b->action = action;
  pthread_mutex_init(&b->mu, NULL);
  pthread_cond_init(&b->cv, NULL);
  *(jc_barrier **)((char *)(intptr_t)o + 8) = b;
}

void jc_barrier_init(int64_t o, int32_t parties) { barrier_init(o, parties, 0); }

void jc_barrier_init_action(int64_t o, int32_t parties, int64_t action) {
  barrier_init(o, parties, action);
}

static jc_barrier *barrier_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_barrier *b = *(jc_barrier **)((char *)(intptr_t)o + 8);
  if (b == NULL) jc_throw_null();
  return b;
}

int32_t jc_barrier_await(int64_t o) {
  jc_barrier *b = barrier_of(o);
  pthread_mutex_lock(&b->mu);
  int32_t gen = b->generation;
  b->waiting++;
  if (b->waiting == b->parties) {
    b->waiting = 0;
    b->generation++;
    int64_t action = b->action;
    pthread_cond_broadcast(&b->cv);
    pthread_mutex_unlock(&b->mu);
    if (action != 0) {
      void *fn = jc_itab_lookup(jc_class_of(action), jc_class_for_name("java/lang/Runnable"),
                                "run", "()V");
      ((void (*)(int64_t))fn)(action);
    }
    return b->parties;
  }
  while (gen == b->generation) pthread_cond_wait(&b->cv, &b->mu);
  int32_t index = b->waiting + 1;
  pthread_mutex_unlock(&b->mu);
  return index;
}

int32_t jc_barrier_parties(int64_t o) { return barrier_of(o)->parties; }
int32_t jc_barrier_waiting(int64_t o) { return barrier_of(o)->waiting; }

void jc_barrier_reset(int64_t o) {
  jc_barrier *b = barrier_of(o);
  pthread_mutex_lock(&b->mu);
  b->waiting = 0;
  b->generation++;
  pthread_cond_broadcast(&b->cv);
  pthread_mutex_unlock(&b->mu);
}

/* Condition: a lock-scoped await/signal built on the monitor table. */

typedef struct jc_cond {
  int64_t lock; /* the owning lock object */
} jc_cond;

int64_t jc_condition_new(int64_t lock) {
  if (lock == 0) jc_throw_null();
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/util/concurrent/locks/ReentrantLock$Cond"));
  jc_cond *c = (jc_cond *)GC_MALLOC(sizeof(jc_cond));
  c->lock = lock;
  *(jc_cond **)((char *)o + 8) = c;
  return (int64_t)(intptr_t)o;
}

static jc_cond *cond_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_cond *c = *(jc_cond **)((char *)(intptr_t)o + 8);
  if (c == NULL) jc_throw_null();
  return c;
}

void jc_condition_await(int64_t o) { jc_monitor_wait(cond_of(o)->lock, -1); }

int32_t jc_condition_await_timeout(int64_t o, int64_t millis) {
  jc_monitor_wait(cond_of(o)->lock, millis);
  return 0;
}

void jc_condition_signal(int64_t o) { jc_monitor_notify(cond_of(o)->lock, 0); }
void jc_condition_signalAll(int64_t o) { jc_monitor_notify(cond_of(o)->lock, 1); }

/* ------------------------------------------- Blocking queues */

typedef struct jc_bq {
  int32_t cap;      /* 0 = unbounded */
  int32_t len;
  int32_t head;
  int64_t *slots;
  pthread_mutex_t mu;
  pthread_cond_t notEmpty;
  pthread_cond_t notFull;
} jc_bq;

static void bq_grow(jc_bq *q) {
  /* Only unbounded queues grow: double the physical capacity. */
  int32_t ncap = q->cap < 8 ? 8 : q->cap * 2;
  int64_t *ns = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)ncap);
  for (int32_t i = 0; i < q->len; i++) ns[i] = q->slots[(q->head + i) % q->cap];
  q->slots = ns;
  q->head = 0;
  q->cap = ncap;
}

void jc_bq_init(int64_t o, int32_t cap) {
  if (o == 0) jc_throw_null();
  jc_bq *q = (jc_bq *)GC_MALLOC(sizeof(jc_bq));
  q->cap = cap > 0 ? cap : 8;
  q->len = 0;
  q->head = 0;
  q->slots = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)q->cap);
  pthread_mutex_init(&q->mu, NULL);
  pthread_cond_init(&q->notEmpty, NULL);
  pthread_cond_init(&q->notFull, NULL);
  *(jc_bq **)((char *)(intptr_t)o + 8) = q;
  /* remember the declared capacity: 0 means unbounded */
  *(int32_t *)((char *)(intptr_t)o + 16) = cap;
}

static jc_bq *bq_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_bq *q = *(jc_bq **)((char *)(intptr_t)o + 8);
  if (q == NULL) jc_throw_null();
  return q;
}

static int32_t bq_bounded(int64_t o, jc_bq *q) {
  return *(int32_t *)((char *)(intptr_t)o + 16) > 0;
}

void jc_bq_put(int64_t o, int64_t v) {
  jc_bq *q = bq_of(o);
  pthread_mutex_lock(&q->mu);
  if (bq_bounded(o, q)) {
    while (q->len == q->cap) pthread_cond_wait(&q->notFull, &q->mu);
  }
  if (q->len == q->cap) bq_grow(q);
  q->slots[(q->head + q->len) % q->cap] = v;
  q->len++;
  pthread_cond_signal(&q->notEmpty);
  pthread_mutex_unlock(&q->mu);
}

int32_t jc_bq_offer(int64_t o, int64_t v) {
  jc_bq *q = bq_of(o);
  pthread_mutex_lock(&q->mu);
  int32_t ok = 1;
  if (bq_bounded(o, q) && q->len == q->cap) {
    ok = 0;
  } else {
    if (q->len == q->cap) bq_grow(q);
    q->slots[(q->head + q->len) % q->cap] = v;
    q->len++;
    pthread_cond_signal(&q->notEmpty);
  }
  pthread_mutex_unlock(&q->mu);
  return ok;
}

int32_t jc_bq_offer_timeout(int64_t o, int64_t v, int64_t millis) {
  jc_bq *q = bq_of(o);
  struct timespec ts;
  clock_gettime(CLOCK_REALTIME, &ts);
  ts.tv_sec += (time_t)(millis / 1000);
  ts.tv_nsec += (long)((millis % 1000) * 1000000L);
  if (ts.tv_nsec >= 1000000000L) {
    ts.tv_sec++;
    ts.tv_nsec -= 1000000000L;
  }
  pthread_mutex_lock(&q->mu);
  int32_t ok = 0;
  while (bq_bounded(o, q) && q->len == q->cap) {
    if (pthread_cond_timedwait(&q->notFull, &q->mu, &ts) != 0) break;
  }
  if (!bq_bounded(o, q) || q->len < q->cap) {
    if (q->len == q->cap) bq_grow(q);
    q->slots[(q->head + q->len) % q->cap] = v;
    q->len++;
    pthread_cond_signal(&q->notEmpty);
    ok = 1;
  }
  pthread_mutex_unlock(&q->mu);
  return ok;
}

int64_t jc_bq_take(int64_t o) {
  jc_bq *q = bq_of(o);
  pthread_mutex_lock(&q->mu);
  while (q->len == 0) pthread_cond_wait(&q->notEmpty, &q->mu);
  int64_t v = q->slots[q->head];
  q->head = (q->head + 1) % q->cap;
  q->len--;
  pthread_cond_signal(&q->notFull);
  pthread_mutex_unlock(&q->mu);
  return v;
}

int64_t jc_bq_poll_timeout(int64_t o, int64_t millis) {
  jc_bq *q = bq_of(o);
  struct timespec ts;
  clock_gettime(CLOCK_REALTIME, &ts);
  ts.tv_sec += (time_t)(millis / 1000);
  ts.tv_nsec += (long)((millis % 1000) * 1000000L);
  if (ts.tv_nsec >= 1000000000L) {
    ts.tv_sec++;
    ts.tv_nsec -= 1000000000L;
  }
  pthread_mutex_lock(&q->mu);
  while (q->len == 0) {
    if (pthread_cond_timedwait(&q->notEmpty, &q->mu, &ts) != 0) break;
  }
  int64_t v = 0;
  if (q->len > 0) {
    v = q->slots[q->head];
    q->head = (q->head + 1) % q->cap;
    q->len--;
    pthread_cond_signal(&q->notFull);
  }
  pthread_mutex_unlock(&q->mu);
  return v;
}

int64_t jc_bq_poll(int64_t o) {
  jc_bq *q = bq_of(o);
  pthread_mutex_lock(&q->mu);
  int64_t v = 0;
  if (q->len > 0) {
    v = q->slots[q->head];
    q->head = (q->head + 1) % q->cap;
    q->len--;
    pthread_cond_signal(&q->notFull);
  }
  pthread_mutex_unlock(&q->mu);
  return v;
}

int64_t jc_bq_peek(int64_t o) {
  jc_bq *q = bq_of(o);
  pthread_mutex_lock(&q->mu);
  int64_t v = q->len > 0 ? q->slots[q->head] : 0;
  pthread_mutex_unlock(&q->mu);
  return v;
}

int32_t jc_bq_size(int64_t o) { jc_bq *q = bq_of(o); return q->len; }

int32_t jc_bq_remaining(int64_t o) {
  jc_bq *q = bq_of(o);
  if (!bq_bounded(o, q)) return 0x7fffffff;
  return q->cap - q->len;
}

int32_t jc_bq_isEmpty(int64_t o) { jc_bq *q = bq_of(o); return q->len == 0; }

void jc_bq_clear(int64_t o) {
  jc_bq *q = bq_of(o);
  pthread_mutex_lock(&q->mu);
  q->len = 0;
  q->head = 0;
  pthread_cond_broadcast(&q->notFull);
  pthread_mutex_unlock(&q->mu);
}

int32_t jc_bq_contains(int64_t o, int64_t v) {
  jc_bq *q = bq_of(o);
  pthread_mutex_lock(&q->mu);
  int32_t found = 0;
  for (int32_t i = 0; i < q->len && !found; i++) {
    if (q->slots[(q->head + i) % q->cap] == v) found = 1;
  }
  pthread_mutex_unlock(&q->mu);
  return found;
}

int32_t jc_bq_remove(int64_t o, int64_t v) {
  jc_bq *q = bq_of(o);
  pthread_mutex_lock(&q->mu);
  int32_t found = 0;
  for (int32_t i = 0; i < q->len; i++) {
    if (q->slots[(q->head + i) % q->cap] == v) {
      for (int32_t j = i; j < q->len - 1; j++) {
        q->slots[(q->head + j) % q->cap] = q->slots[(q->head + j + 1) % q->cap];
      }
      q->len--;
      found = 1;
      pthread_cond_signal(&q->notFull);
      break;
    }
  }
  pthread_mutex_unlock(&q->mu);
  return found;
}

/* ------------------------------------------- LinkedBlockingDeque */

typedef struct jc_dq {
  int32_t bound; /* 0 = unbounded */
  int32_t cap;
  int32_t len;
  int32_t head;
  int64_t *slots;
  pthread_mutex_t mu;
  pthread_cond_t notEmpty;
  pthread_cond_t notFull;
} jc_dq;

static void dq_grow(jc_dq *q) {
  int32_t ncap = q->bound > 0 ? q->bound : (q->len < 8 ? 8 : q->len * 2);
  int64_t *ns = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)ncap);
  for (int32_t i = 0; i < q->len; i++) ns[i] = q->slots[(q->head + i) % q->cap];
  q->slots = ns;
  q->head = 0;
  q->cap = ncap;
}

void jc_dq_init(int64_t o, int32_t bound) {
  if (o == 0) jc_throw_null();
  jc_dq *q = (jc_dq *)GC_MALLOC(sizeof(jc_dq));
  q->bound = bound > 0 ? bound : 0;
  q->cap = bound > 0 ? bound : 8;
  q->len = 0;
  q->head = 0;
  q->slots = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)q->cap);
  pthread_mutex_init(&q->mu, NULL);
  pthread_cond_init(&q->notEmpty, NULL);
  pthread_cond_init(&q->notFull, NULL);
  *(jc_dq **)((char *)(intptr_t)o + 8) = q;
}

static jc_dq *dq_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_dq *q = *(jc_dq **)((char *)(intptr_t)o + 8);
  if (q == NULL) jc_throw_null();
  return q;
}

/* first: push/pop at the head; otherwise at the tail. */
static void dq_put(int64_t o, int64_t v, int32_t first) {
  jc_dq *q = dq_of(o);
  pthread_mutex_lock(&q->mu);
  while (q->bound > 0 && q->len == q->cap) pthread_cond_wait(&q->notFull, &q->mu);
  if (q->len == q->cap) dq_grow(q);
  if (first) {
    q->head = (q->head + q->cap - 1) % q->cap;
    q->slots[q->head] = v;
  } else {
    q->slots[(q->head + q->len) % q->cap] = v;
  }
  q->len++;
  pthread_cond_signal(&q->notEmpty);
  pthread_mutex_unlock(&q->mu);
}

static int32_t dq_offer(int64_t o, int64_t v, int32_t first) {
  jc_dq *q = dq_of(o);
  pthread_mutex_lock(&q->mu);
  int32_t ok = 1;
  if (q->bound > 0 && q->len == q->cap) {
    ok = 0;
  } else {
    if (q->len == q->cap) dq_grow(q);
    if (first) {
      q->head = (q->head + q->cap - 1) % q->cap;
      q->slots[q->head] = v;
    } else {
      q->slots[(q->head + q->len) % q->cap] = v;
    }
    q->len++;
    pthread_cond_signal(&q->notEmpty);
  }
  pthread_mutex_unlock(&q->mu);
  return ok;
}

static int64_t dq_take(int64_t o, int32_t first) {
  jc_dq *q = dq_of(o);
  pthread_mutex_lock(&q->mu);
  while (q->len == 0) pthread_cond_wait(&q->notEmpty, &q->mu);
  int64_t v;
  if (first) {
    v = q->slots[q->head];
    q->head = (q->head + 1) % q->cap;
  } else {
    v = q->slots[(q->head + q->len - 1) % q->cap];
  }
  q->len--;
  pthread_cond_signal(&q->notFull);
  pthread_mutex_unlock(&q->mu);
  return v;
}

static int64_t dq_poll(int64_t o, int32_t first) {
  jc_dq *q = dq_of(o);
  pthread_mutex_lock(&q->mu);
  int64_t v = 0;
  if (q->len > 0) {
    if (first) {
      v = q->slots[q->head];
      q->head = (q->head + 1) % q->cap;
    } else {
      v = q->slots[(q->head + q->len - 1) % q->cap];
    }
    q->len--;
    pthread_cond_signal(&q->notFull);
  }
  pthread_mutex_unlock(&q->mu);
  return v;
}

static int64_t dq_peek(int64_t o, int32_t first) {
  jc_dq *q = dq_of(o);
  pthread_mutex_lock(&q->mu);
  int64_t v = 0;
  if (q->len > 0) {
    v = first ? q->slots[q->head] : q->slots[(q->head + q->len - 1) % q->cap];
  }
  pthread_mutex_unlock(&q->mu);
  return v;
}

void jc_dq_putFirst(int64_t o, int64_t v) { dq_put(o, v, 1); }
void jc_dq_putLast(int64_t o, int64_t v) { dq_put(o, v, 0); }
int32_t jc_dq_offerFirst(int64_t o, int64_t v) { return dq_offer(o, v, 1); }
int32_t jc_dq_offerLast(int64_t o, int64_t v) { return dq_offer(o, v, 0); }
int64_t jc_dq_takeFirst(int64_t o) { return dq_take(o, 1); }
int64_t jc_dq_takeLast(int64_t o) { return dq_take(o, 0); }
int64_t jc_dq_pollFirst(int64_t o) { return dq_poll(o, 1); }
int64_t jc_dq_pollLast(int64_t o) { return dq_poll(o, 0); }
int64_t jc_dq_peekFirst(int64_t o) { return dq_peek(o, 1); }
int64_t jc_dq_peekLast(int64_t o) { return dq_peek(o, 0); }

int32_t jc_dq_size(int64_t o) { return dq_of(o)->len; }
int32_t jc_dq_isEmpty(int64_t o) { return dq_of(o)->len == 0; }
int32_t jc_dq_remaining(int64_t o) {
  jc_dq *q = dq_of(o);
  return q->bound > 0 ? q->cap - q->len : 0x7fffffff;
}

void jc_dq_clear(int64_t o) {
  jc_dq *q = dq_of(o);
  pthread_mutex_lock(&q->mu);
  q->len = 0;
  q->head = 0;
  pthread_cond_broadcast(&q->notFull);
  pthread_mutex_unlock(&q->mu);
}

int32_t jc_dq_contains(int64_t o, int64_t v) {
  jc_dq *q = dq_of(o);
  pthread_mutex_lock(&q->mu);
  int32_t found = 0;
  for (int32_t i = 0; i < q->len && !found; i++) {
    if (q->slots[(q->head + i) % q->cap] == v) found = 1;
  }
  pthread_mutex_unlock(&q->mu);
  return found;
}

/* ------------------------------------------- PriorityBlockingQueue, SynchronousQueue */

typedef struct jc_pbq {
  int32_t size;
  int32_t cap;
  int64_t *elems;
  int64_t cmp; /* Comparator or 0 for natural order */
  pthread_mutex_t mu;
  pthread_cond_t notEmpty;
} jc_pbq;

static int32_t pbq_cmp(jc_pbq *q, int64_t a, int64_t b) {
  if (q->cmp != 0) {
    void *fn = jc_itab_lookup(jc_class_of(q->cmp), jc_class_for_name("java/util/Comparator"),
                              "compare", "(Ljava/lang/Object;Ljava/lang/Object;)I");
    return ((int32_t (*)(int64_t, int64_t, int64_t))fn)(q->cmp, a, b);
  }
  return jc_natural_compare(a, b);
}

static void pbq_init_common(int64_t o, int64_t cmp) {
  if (o == 0) jc_throw_null();
  jc_pbq *q = (jc_pbq *)GC_MALLOC(sizeof(jc_pbq));
  q->size = 0;
  q->cap = 8;
  q->elems = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)q->cap);
  q->cmp = cmp;
  pthread_mutex_init(&q->mu, NULL);
  pthread_cond_init(&q->notEmpty, NULL);
  *(jc_pbq **)((char *)(intptr_t)o + 8) = q;
}

void jc_pbq_init(int64_t o) { pbq_init_common(o, 0); }

void jc_pbq_init_cap(int64_t o, int32_t cap) {
  (void)cap;
  pbq_init_common(o, 0);
}

void jc_pbq_init_cap_cmp(int64_t o, int32_t cap, int64_t cmp) {
  (void)cap;
  if (cmp == 0) jc_throw_null();
  pbq_init_common(o, cmp);
}

void jc_pbq_init_cmp(int64_t o, int64_t cmp) {
  if (cmp == 0) jc_throw_null();
  pbq_init_common(o, cmp);
}

static jc_pbq *pbq_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_pbq *q = *(jc_pbq **)((char *)(intptr_t)o + 8);
  if (q == NULL) jc_throw_null();
  return q;
}

/* sift helpers assume the caller holds the mutex */
static void pbq_up(jc_pbq *q, int32_t i) {
  while (i > 0) {
    int32_t parent = (i - 1) / 2;
    if (pbq_cmp(q, q->elems[i], q->elems[parent]) >= 0) break;
    int64_t t = q->elems[i];
    q->elems[i] = q->elems[parent];
    q->elems[parent] = t;
    i = parent;
  }
}

static void pbq_down(jc_pbq *q, int32_t i) {
  for (;;) {
    int32_t l = 2 * i + 1, r = l + 1, small = i;
    if (l < q->size && pbq_cmp(q, q->elems[l], q->elems[small]) < 0) small = l;
    if (r < q->size && pbq_cmp(q, q->elems[r], q->elems[small]) < 0) small = r;
    if (small == i) return;
    int64_t t = q->elems[i];
    q->elems[i] = q->elems[small];
    q->elems[small] = t;
    i = small;
  }
}

void jc_pbq_add(int64_t o, int64_t v) {
  jc_pbq *q = pbq_of(o);
  pthread_mutex_lock(&q->mu);
  if (q->size == q->cap) {
    int32_t ncap = q->cap * 2;
    int64_t *ns = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)ncap);
    for (int32_t i = 0; i < q->size; i++) ns[i] = q->elems[i];
    q->elems = ns;
    q->cap = ncap;
  }
  q->elems[q->size++] = v;
  pbq_up(q, q->size - 1);
  pthread_cond_signal(&q->notEmpty);
  pthread_mutex_unlock(&q->mu);
}

int64_t jc_pbq_take(int64_t o) {
  jc_pbq *q = pbq_of(o);
  pthread_mutex_lock(&q->mu);
  while (q->size == 0) pthread_cond_wait(&q->notEmpty, &q->mu);
  int64_t v = q->elems[0];
  q->size--;
  if (q->size > 0) {
    q->elems[0] = q->elems[q->size];
    pbq_down(q, 0);
  }
  pthread_mutex_unlock(&q->mu);
  return v;
}

int64_t jc_pbq_poll(int64_t o) {
  jc_pbq *q = pbq_of(o);
  pthread_mutex_lock(&q->mu);
  int64_t v = 0;
  if (q->size > 0) {
    v = q->elems[0];
    q->size--;
    if (q->size > 0) {
      q->elems[0] = q->elems[q->size];
      pbq_down(q, 0);
    }
  }
  pthread_mutex_unlock(&q->mu);
  return v;
}

int64_t jc_pbq_peek(int64_t o) {
  jc_pbq *q = pbq_of(o);
  pthread_mutex_lock(&q->mu);
  int64_t v = q->size > 0 ? q->elems[0] : 0;
  pthread_mutex_unlock(&q->mu);
  return v;
}

int32_t jc_pbq_size(int64_t o) { return pbq_of(o)->size; }
int32_t jc_pbq_isEmpty(int64_t o) { return pbq_of(o)->size == 0; }
int64_t jc_pbq_comparator(int64_t o) { return pbq_of(o)->cmp; }

void jc_pbq_clear(int64_t o) {
  jc_pbq *q = pbq_of(o);
  pthread_mutex_lock(&q->mu);
  q->size = 0;
  pthread_mutex_unlock(&q->mu);
}

int32_t jc_pbq_contains(int64_t o, int64_t v) {
  jc_pbq *q = pbq_of(o);
  pthread_mutex_lock(&q->mu);
  int32_t found = 0;
  for (int32_t i = 0; i < q->size && !found; i++) found = q->elems[i] == v;
  pthread_mutex_unlock(&q->mu);
  return found;
}

int32_t jc_pbq_remove(int64_t o, int64_t v) {
  jc_pbq *q = pbq_of(o);
  pthread_mutex_lock(&q->mu);
  int32_t idx = -1;
  for (int32_t i = 0; i < q->size; i++) {
    if (q->elems[i] == v) {
      idx = i;
      break;
    }
  }
  if (idx >= 0) {
    q->size--;
    if (idx != q->size) {
      q->elems[idx] = q->elems[q->size];
      pbq_down(q, idx);
      pbq_up(q, idx);
    }
  }
  pthread_mutex_unlock(&q->mu);
  return idx >= 0;
}

/* SynchronousQueue: each put handshakes with exactly one take. */
typedef struct jc_sq {
  int32_t full;
  int32_t waiters;
  int64_t value;
  pthread_mutex_t mu;
  pthread_cond_t cv;
} jc_sq;

void jc_sq_init(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_sq *q = (jc_sq *)GC_MALLOC(sizeof(jc_sq));
  q->full = 0;
  q->waiters = 0;
  q->value = 0;
  pthread_mutex_init(&q->mu, NULL);
  pthread_cond_init(&q->cv, NULL);
  *(jc_sq **)((char *)(intptr_t)o + 8) = q;
}

static jc_sq *sq_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_sq *q = *(jc_sq **)((char *)(intptr_t)o + 8);
  if (q == NULL) jc_throw_null();
  return q;
}

void jc_sq_put(int64_t o, int64_t v) {
  jc_sq *q = sq_of(o);
  pthread_mutex_lock(&q->mu);
  while (q->full) pthread_cond_wait(&q->cv, &q->mu);
  q->value = v;
  q->full = 1;
  pthread_cond_broadcast(&q->cv);
  while (q->full) pthread_cond_wait(&q->cv, &q->mu);
  pthread_mutex_unlock(&q->mu);
}

int64_t jc_sq_take(int64_t o) {
  jc_sq *q = sq_of(o);
  pthread_mutex_lock(&q->mu);
  q->waiters++;
  while (!q->full) pthread_cond_wait(&q->cv, &q->mu);
  int64_t v = q->value;
  q->full = 0;
  q->waiters--;
  pthread_cond_broadcast(&q->cv);
  pthread_mutex_unlock(&q->mu);
  return v;
}

int32_t jc_sq_offer(int64_t o, int64_t v) {
  jc_sq *q = sq_of(o);
  pthread_mutex_lock(&q->mu);
  int32_t ok = 0;
  if (!q->full && q->waiters > 0) {
    q->value = v;
    q->full = 1;
    ok = 1;
    pthread_cond_broadcast(&q->cv);
  }
  pthread_mutex_unlock(&q->mu);
  return ok;
}

int64_t jc_sq_poll(int64_t o) {
  jc_sq *q = sq_of(o);
  pthread_mutex_lock(&q->mu);
  int64_t v = 0;
  if (q->full) {
    v = q->value;
    q->full = 0;
    pthread_cond_broadcast(&q->cv);
  }
  pthread_mutex_unlock(&q->mu);
  return v;
}

int64_t jc_sq_peek(int64_t o) {
  jc_sq *q = sq_of(o);
  pthread_mutex_lock(&q->mu);
  int64_t v = q->full ? q->value : 0;
  pthread_mutex_unlock(&q->mu);
  return v;
}

int32_t jc_sq_size(int64_t o) { return sq_of(o)->full ? 1 : 0; }
int32_t jc_sq_isEmpty(int64_t o) { return sq_of(o)->full ? 0 : 1; }
void jc_sq_clear(int64_t o) { (void)o; }

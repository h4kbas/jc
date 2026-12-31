/* java.util.concurrent subset: executors, futures and CountDownLatch. */
#include "jc.h"

#include <errno.h>
#include <pthread.h>
#include <sched.h>
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifndef _WIN32
#include <unistd.h>
#endif

#ifndef JC_NO_GC
#include <gc.h>
#endif

typedef struct cf_link cf_link;
typedef struct cf_wait {
  cf_link *link;
  struct cf_wait *next;
} cf_wait;

typedef struct jc_future {
  int32_t done;
  int32_t cancelled;
  int32_t failed;
  int32_t scheduled;
  int64_t result;
  int64_t error;
  int64_t due_ms;
  cf_wait *waiters;
  pthread_mutex_t mu;
  pthread_cond_t cv;
} jc_future;

typedef struct jc_task {
  int32_t kind; /* 0 Runnable, 1 Callable, 2 Runnable with a Future, 3 Runnable with result */
  int32_t _pad;
  int64_t obj;
  jc_future *future;
  int64_t result;
} jc_task;

typedef struct jc_executor {
  int32_t nthreads;
  int32_t shutdown;
  int32_t started;
  int32_t size;
  int32_t cap;
  int32_t active;
  int32_t _pad2;
  jc_task *tasks;
  pthread_mutex_t mu;
  pthread_cond_t cv;
  int32_t per_task;
  int32_t per_task_virtual;
  int64_t per_task_factory;
  int64_t queue;
} jc_executor;

typedef struct jc_latch {
  int64_t count;
  pthread_mutex_t mu;
  pthread_cond_t cv;
} jc_latch;

typedef struct jc_fj_task {
  jc_future fut;
  int32_t status; /* 0 created, 1 queued, 2 running, 3 finished */
  int32_t kind;   /* 0 compute, 1 callable, 2 runnable, 3 runnable with result */
  int64_t pool;
  int64_t fn;
  int64_t value;
} jc_fj_task;

typedef struct jc_fj_pool {
  jc_executor exec; /* first so ExecutorService helpers work on ForkJoinPool */
  int32_t steal_count;
  int32_t _pad;
} jc_fj_pool;

static JC_THREAD_LOCAL int64_t g_fj_current_pool;

typedef struct jc_cb_task {
  void (*run)(int64_t);
  int64_t (*call)(int64_t);
  int64_t arg;
} jc_cb_task;

static int64_t task_new_raw(void) {
  jc_class *k = jc_class_for_name("jc/Task");
  if (k == NULL) jc_throw_null();
  jc_object *o = (jc_object *)jc_alloc(k);
  jc_cb_task *cb = (jc_cb_task *)GC_MALLOC(sizeof(jc_cb_task));
  memset(cb, 0, sizeof *cb);
  *(jc_cb_task **)((char *)o + 8) = cb;
  return (int64_t)(intptr_t)o;
}

static int64_t task_new_run(void (*run)(int64_t), int64_t arg) {
  int64_t o = task_new_raw();
  jc_cb_task *cb = *(jc_cb_task **)((char *)(intptr_t)o + 8);
  cb->run = run;
  cb->arg = arg;
  return o;
}

int64_t jc_task_new_run(void (*run)(int64_t), int64_t arg) {
  return task_new_run(run, arg);
}

static int64_t task_new_call(int64_t (*call)(int64_t), int64_t arg) {
  int64_t o = task_new_raw();
  jc_cb_task *cb = *(jc_cb_task **)((char *)(intptr_t)o + 8);
  cb->call = call;
  cb->arg = arg;
  return o;
}

void jc_task_run(int64_t o) {
  if (o == 0) return;
  jc_cb_task *cb = *(jc_cb_task **)((char *)(intptr_t)o + 8);
  if (cb != NULL && cb->run != NULL) cb->run(cb->arg);
}

int64_t jc_task_call(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_cb_task *cb = *(jc_cb_task **)((char *)(intptr_t)o + 8);
  if (cb != NULL && cb->call != NULL) return cb->call(cb->arg);
  if (cb != NULL && cb->run != NULL) { cb->run(cb->arg); return 0; }
  return 0;
}

typedef struct jc_per_task_arg {
  jc_executor *exec;
  jc_task task;
} jc_per_task_arg;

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

static int is_sched_obj(int64_t o);
static int is_delayed_obj(int64_t o);
static int is_internal_exec_obj(int64_t o);
static void delayed_execute_o(int64_t o, int64_t runnable);
static int64_t new_fj_pool(int32_t parallelism);
static void fj_execute_obj(int64_t task_obj);
static void sched_execute_o(int64_t o, int64_t runnable);
static int64_t sched_submit_callable_o(int64_t o, int64_t callable);
static int64_t sched_submit_runnable_o(int64_t o, int64_t runnable);
static int64_t sched_submit_runnable_result_o(int64_t o, int64_t runnable, int64_t result);
static void sched_shutdown_o(int64_t o);
static void sched_shutdown_now_o(int64_t o);
static int64_t sched_shutdown_now_list_o(int64_t o);
static int32_t sched_await_termination_o(int64_t o, int64_t timeout_ms);
static int32_t sched_is_terminated_o(int64_t o);
static int32_t sched_is_shutdown_o(int64_t o);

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

static int32_t cf_class_is(int64_t err, const char *name) {
  if (err == 0) return 0;
  for (jc_class *k = jc_class_of(err); k != NULL; k = k->super) {
    if (strcmp(k->name, name) == 0) return 1;
  }
  return 0;
}

static int32_t cf_is_cancel_error(int64_t err) {
  return cf_class_is(err, "java/util/concurrent/CancellationException");
}

static int64_t cf_new_exception(const char *class_name, int64_t cause) {
  jc_class *k = jc_class_for_name(class_name);
  if (k == NULL) k = jc_class_for_name("java/lang/RuntimeException");
  if (k == NULL) jc_throw_null();
  jc_throwable *t = (jc_throwable *)jc_alloc(k);
  int64_t msg = 0;
  if (cause != 0) msg = jc_throwable_to_string(cause);
  jc_throwable_init_cause((int64_t)(intptr_t)t, msg, cause);
  return (int64_t)(intptr_t)t;
}

static void cf_trigger_waiters(cf_wait *ws);

static int finish_future(jc_future *f, int32_t failed, int64_t result,
                         int64_t error) {
  if (f == NULL) return 0;
  cf_wait *ws;
  pthread_mutex_lock(&f->mu);
  if (f->done || f->cancelled) {
    pthread_mutex_unlock(&f->mu);
    return 0;
  }
  f->result = result;
  f->error = error;
  f->failed = failed ? 1 : 0;
  f->cancelled = failed && cf_is_cancel_error(error) ? 1 : 0;
  f->done = 1;
  ws = f->waiters;
  f->waiters = NULL;
  jc_cond_broadcast(&f->cv);
  pthread_mutex_unlock(&f->mu);
  cf_trigger_waiters(ws);
  return 1;
}

static void complete_future(jc_future *f, int64_t result) {
  finish_future(f, 0, result, 0);
}

static void complete_future_err(jc_future *f, int64_t error) {
  finish_future(f, 1, 0, error);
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

static int64_t cf_encode_throwable(int64_t err) {
  if (err == 0) return err;
  if (cf_class_is(err, "java/util/concurrent/CompletionException")) return err;
  return cf_wrap(err, "java/util/concurrent/CompletionException");
}

static int64_t future_result(jc_future *f, const char *wrap_class) {
  int64_t err = 0;
  int32_t failed = 0;
  int32_t cancelled = 0;
  pthread_mutex_lock(&f->mu);
  while (!f->done && !f->cancelled) jc_cond_wait(&f->cv, &f->mu);
  int64_t result = f->result;
  failed = f->failed;
  cancelled = f->cancelled;
  err = f->error;
  pthread_mutex_unlock(&f->mu);
  if (failed || cancelled) {
    if (cancelled && err == 0)
      err = cf_new_exception("java/util/concurrent/CancellationException", 0);
    if (cancelled || cf_is_cancel_error(err)) jc_throw(err);
    if (strcmp(wrap_class, "java/util/concurrent/CompletionException") == 0 &&
        cf_class_is(err, "java/util/concurrent/CompletionException")) {
      jc_throw(err);
    }
    if (strcmp(wrap_class, "java/util/concurrent/ExecutionException") == 0 &&
        cf_class_is(err, "java/util/concurrent/CompletionException")) {
      jc_throwable *c = (jc_throwable *)(intptr_t)err;
      if (c->cause != NULL) err = (int64_t)(intptr_t)c->cause;
    }
    cf_throw_wrapped(wrap_class, err);
  }
  return result;
}

static void cf_complete_source_failure(jc_future *target, int64_t err) {
  if (cf_is_cancel_error(err))
    err = cf_wrap(err, "java/util/concurrent/CompletionException");
  complete_future_err(target, err);
}

static void run_task(jc_task *task) {
  if (task->kind == 4) {
    fj_execute_obj(task->obj);
    return;
  }
  if (task->kind == 0 || task->kind == 2 || task->kind == 3) {
    void *fn = jc_itab_lookup(jc_class_of(task->obj), jc_class_for_name("java/lang/Runnable"),
                              "run", "()V");
    ((void (*)(int64_t))fn)(task->obj);
    if (task->kind == 2) complete_future(task->future, 0);
    else if (task->kind == 3) complete_future(task->future, task->result);
    return;
  }
  void *fn = jc_itab_lookup(jc_class_of(task->obj), jc_class_for_name("java/util/concurrent/Callable"),
                            "call", "()Ljava/lang/Object;");
  int64_t result = ((int64_t (*)(int64_t))fn)(task->obj);
  complete_future(task->future, result);
}

static void per_task_run_cb(int64_t argp) {
  jc_per_task_arg *arg = (jc_per_task_arg *)(intptr_t)argp;
  jc_executor *e = arg->exec;
  int32_t caught = 0;
  int64_t err = 0;
  jmp_buf *env = (jmp_buf *)jc_frame_push();
  jc_frame_arm();
  if (setjmp(*env) == 0) {
    run_task(&arg->task);
    jc_frame_pop();
  } else {
    err = jc_take_pending();
    free(env);
    caught = 1;
  }
  if (caught) {
    if (arg->task.future != NULL) {
      complete_future_err(arg->task.future, err);
    } else {
      int64_t cur = jc_thread_current();
      jc_thread_dispatch_uncaught(cur, err);
    }
  }
  pthread_mutex_lock(&e->mu);
  if (e->active > 0) e->active--;
  jc_cond_broadcast(&e->cv);
  pthread_mutex_unlock(&e->mu);
}

static void *per_task_thread_main(void *arg) {
  jc_per_task_arg *a = (jc_per_task_arg *)arg;
  per_task_run_cb((int64_t)(intptr_t)a);
  return NULL;
}

static void per_task_enqueue(jc_executor *e, jc_task task) {
  pthread_mutex_lock(&e->mu);
  if (e->shutdown) {
    pthread_mutex_unlock(&e->mu);
    jc_throw_class(jc_class_for_name("java/util/concurrent/RejectedExecutionException"),
                   "executor has been shut down");
    return;
  }
  e->active++;
  pthread_mutex_unlock(&e->mu);
  jc_per_task_arg *arg = (jc_per_task_arg *)GC_MALLOC(sizeof(jc_per_task_arg));
  arg->exec = e;
  arg->task = task;
  int64_t run_obj = task_new_run(per_task_run_cb, (int64_t)(intptr_t)arg);
  int64_t thread_obj = 0;
  if (e->per_task_virtual) {
    thread_obj = jc_thread_new_virtual(run_obj);
  } else if (e->per_task_factory != 0) {
    thread_obj = jc_threadfactory_newThread(e->per_task_factory, run_obj);
  } else {
    /* Fall back to a plain platform thread using the default platform builder. */
    int64_t b = jc_thread_ofPlatform();
    thread_obj = jc_builder_unstarted(b, run_obj);
  }
  jc_thread_start(thread_obj);
}

static void *worker_main(void *arg) {
  jc_executor *e = (jc_executor *)arg;
  jc_stack_init_current();
  jc_safepoint_register_current();
  for (;;) {
    pthread_mutex_lock(&e->mu);
    while (e->size == 0 && !e->shutdown) jc_cond_wait(&e->cv, &e->mu);
    if (e->shutdown && e->size == 0) {
      pthread_mutex_unlock(&e->mu);
      jc_safepoint_unregister_current();
      return NULL;
    }
    jc_task task = e->tasks[0];
    if (e->size > 1) memmove(e->tasks, e->tasks + 1, sizeof(jc_task) * (size_t)(e->size - 1));
    e->size--;
    e->active++;
    pthread_mutex_unlock(&e->mu);
    run_task(&task);
    pthread_mutex_lock(&e->mu);
    e->active--;
    jc_cond_broadcast(&e->cv);
    pthread_mutex_unlock(&e->mu);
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

static int64_t new_per_task_executor(int32_t virtual_threads, int64_t factory) {
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/util/concurrent/ThreadPoolExecutor"));
  jc_executor *e = (jc_executor *)GC_MALLOC(sizeof(jc_executor));
  memset(e, 0, sizeof *e);
  e->nthreads = 0;
  e->per_task = 1;
  e->per_task_virtual = virtual_threads;
  e->per_task_factory = factory;
  pthread_mutex_init(&e->mu, NULL);
  pthread_cond_init(&e->cv, NULL);
  *(jc_executor **)((char *)o + 8) = e;
  return (int64_t)(intptr_t)o;
}

int64_t jc_exec_new_virtual(void) { return new_per_task_executor(1, 0); }
int64_t jc_exec_new_thread_per_task(int64_t factory) {
  if (factory == 0) jc_throw_null();
  return new_per_task_executor(0, factory);
}

void jc_doc_tpe_init(int64_t o, int32_t core, int32_t max, int64_t keep, int64_t unit, int64_t q, int64_t tf) {
  (void)keep; (void)unit; (void)tf;
  if (o == 0) jc_throw_null();
  jc_executor *e = (jc_executor *)GC_MALLOC(sizeof(jc_executor));
  memset(e, 0, sizeof *e);
  int32_t n = max > 0 ? max : (core > 0 ? core : 1);
  e->nthreads = n > 64 ? 64 : n;
  e->queue = q;
  pthread_mutex_init(&e->mu, NULL);
  pthread_cond_init(&e->cv, NULL);
  *(jc_executor **)((char *)(intptr_t)o + 8) = e;
}
int64_t jc_doc_tpe_getQueue(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_executor *e = exec_of(o);
  return e->queue;
}

int64_t jc_exec_new_fixed(int32_t n) { return new_executor(n); }
int64_t jc_exec_new_single(void) { return new_executor(1); }
int64_t jc_exec_new_cached(void) { return new_executor(4); }
int64_t jc_exec_new_work_stealing(void) { return new_fj_pool(0); }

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
  jc_cond_signal(&e->cv);
  pthread_mutex_unlock(&e->mu);
}

void jc_exec_execute(int64_t o, int64_t runnable) {
  if (o == 0 || runnable == 0) jc_throw_null();
  if (is_delayed_obj(o)) { delayed_execute_o(o, runnable); return; }
  if (is_sched_obj(o)) { sched_execute_o(o, runnable); return; }
  if (!is_internal_exec_obj(o)) {
    void *fn = jc_itab_lookup(jc_class_of(o),
                              jc_class_for_name("java/util/concurrent/Executor"),
                              "execute", "(Ljava/lang/Runnable;)V");
    ((void (*)(int64_t, int64_t))fn)(o, runnable);
    return;
  }
  jc_executor *e = exec_of(o);
  jc_task task = {0, 0, runnable, NULL, 0};
  if (e->per_task) { per_task_enqueue(e, task); return; }
  ensure_workers(e);
  enqueue(e, task);
}

int64_t jc_exec_submit(int64_t o, int64_t callable) {
  if (o == 0 || callable == 0) jc_throw_null();
  if (is_sched_obj(o)) return sched_submit_callable_o(o, callable);
  jc_executor *e = exec_of(o);
  int64_t fut = new_future();
  jc_task task = {1, 0, callable, future_of(fut), 0};
  if (e->per_task) { per_task_enqueue(e, task); return fut; }
  ensure_workers(e);
  enqueue(e, task);
  return fut;
}

int64_t jc_exec_submit_runnable(int64_t o, int64_t runnable) {
  if (o == 0 || runnable == 0) jc_throw_null();
  if (is_sched_obj(o)) return sched_submit_runnable_o(o, runnable);
  /* Wrap the Runnable as a Callable returning null. */
  jc_executor *e = exec_of(o);
  int64_t fut = new_future();
  jc_task task = {2, 0, runnable, future_of(fut), 0};
  if (e->per_task) { per_task_enqueue(e, task); return fut; }
  ensure_workers(e);
  enqueue(e, task);
  return fut;
}

int64_t jc_exec_submit_runnable_result(int64_t o, int64_t runnable, int64_t result) {
  if (o == 0 || runnable == 0) jc_throw_null();
  if (is_sched_obj(o)) return sched_submit_runnable_result_o(o, runnable, result);
  jc_executor *e = exec_of(o);
  int64_t fut = new_future();
  jc_task task = {3, 0, runnable, future_of(fut), result};
  if (e->per_task) { per_task_enqueue(e, task); return fut; }
  ensure_workers(e);
  enqueue(e, task);
  return fut;
}

int32_t jc_exec_awaitTermination(int64_t o, int64_t timeout, int64_t unit) {
  if (o == 0) jc_throw_null();
  int64_t millis = jc_timeunit_toMillis(unit, timeout);
  if (is_sched_obj(o)) return sched_await_termination_o(o, millis);
  jc_executor *e = exec_of(o);
  struct timespec ts;
  clock_gettime(CLOCK_REALTIME, &ts);
  ts.tv_sec += (time_t)(millis / 1000);
  ts.tv_nsec += (long)((millis % 1000) * 1000000L);
  if (ts.tv_nsec >= 1000000000L) { ts.tv_sec++; ts.tv_nsec -= 1000000000L; }
  pthread_mutex_lock(&e->mu);
  int32_t done = 0;
  while (!(e->shutdown && e->size == 0 && e->active == 0)) {
    if (millis >= 0) {
      if (jc_cond_timedwait(&e->cv, &e->mu, &ts) != 0) break;
    } else {
      jc_cond_wait(&e->cv, &e->mu);
    }
  }
  done = e->shutdown && e->size == 0 && e->active == 0;
  pthread_mutex_unlock(&e->mu);
  return done;
}

int32_t jc_exec_isTerminated(int64_t o) {
  if (o == 0) jc_throw_null();
  if (is_sched_obj(o)) return sched_is_terminated_o(o);
  jc_executor *e = exec_of(o);
  pthread_mutex_lock(&e->mu);
  int32_t done = e->shutdown && e->size == 0 && e->active == 0;
  pthread_mutex_unlock(&e->mu);
  return done;
}


void jc_exec_shutdown(int64_t o) {
  if (is_sched_obj(o)) { sched_shutdown_o(o); return; }
  jc_executor *e = exec_of(o);
  pthread_mutex_lock(&e->mu);
  e->shutdown = 1;
  jc_cond_broadcast(&e->cv);
  pthread_mutex_unlock(&e->mu);
}

void jc_exec_shutdown_now(int64_t o) {
  if (is_sched_obj(o)) { sched_shutdown_now_o(o); return; }
  jc_executor *e = exec_of(o);
  pthread_mutex_lock(&e->mu);
  e->shutdown = 1;
  e->size = 0;
  jc_cond_broadcast(&e->cv);
  pthread_mutex_unlock(&e->mu);
}

int64_t jc_exec_shutdown_now_list(int64_t o) {
  if (is_sched_obj(o)) return sched_shutdown_now_list_o(o);
  jc_exec_shutdown_now(o);
  int64_t list = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/util/ArrayList"));
  jc_list_init(list);
  return list;
}

int32_t jc_exec_isShutdown(int64_t o) {
  if (is_sched_obj(o)) return sched_is_shutdown_o(o);
  return exec_of(o)->shutdown;
}

void jc_exec_close(int64_t o) {
  if (o == 0) jc_throw_null();
  if (is_sched_obj(o)) {
    sched_shutdown_o(o);
    sched_await_termination_o(o, -1);
    return;
  }
  jc_executor *e = exec_of(o);
  pthread_mutex_lock(&e->mu);
  e->shutdown = 1;
  jc_cond_broadcast(&e->cv);
  while (e->size > 0 || e->active > 0) jc_cond_wait(&e->cv, &e->mu);
  pthread_mutex_unlock(&e->mu);
}

/* ---------------------------------------------- ForkJoinPool / ForkJoinTask */

static int32_t fj_default_parallelism(void) {
#ifndef _WIN32
  long n = sysconf(_SC_NPROCESSORS_ONLN);
  if (n > 0) return (int32_t)n;
#endif
  return 4;
}

static jc_fj_pool *fj_pool_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_fj_pool *p = *(jc_fj_pool **)((char *)(intptr_t)o + 8);
  if (p == NULL) jc_throw_null();
  return p;
}

static void fj_pool_attach(int64_t o, int32_t parallelism) {
  if (o == 0) jc_throw_null();
  if (parallelism <= 0) parallelism = fj_default_parallelism();
  jc_fj_pool *p = (jc_fj_pool *)GC_MALLOC(sizeof(jc_fj_pool));
  memset(p, 0, sizeof *p);
  p->exec.nthreads = parallelism;
  pthread_mutex_init(&p->exec.mu, NULL);
  pthread_cond_init(&p->exec.cv, NULL);
  *(jc_fj_pool **)((char *)(intptr_t)o + 8) = p;
}

static int64_t new_fj_pool(int32_t parallelism) {
  jc_class *k = jc_class_for_name("java/util/concurrent/ForkJoinPool");
  jc_object *o = (jc_object *)jc_alloc(k);
  fj_pool_attach((int64_t)(intptr_t)o, parallelism);
  return (int64_t)(intptr_t)o;
}

void jc_fj_pool_init(int64_t o, int32_t parallelism) { fj_pool_attach(o, parallelism); }

void jc_fj_pool_init_full(int64_t o, int32_t parallelism, int64_t factory,
                          int64_t handler, int32_t async_mode) {
  (void)factory;
  (void)handler;
  (void)async_mode;
  fj_pool_attach(o, parallelism);
}

void jc_fj_pool_init_full9(int64_t o, int32_t parallelism, int64_t factory,
                           int64_t handler, int32_t async_mode, int32_t min_runnable,
                           int64_t spare_factory, int32_t max_spares, int64_t keep_alive,
                           int64_t unit) {
  (void)factory;
  (void)handler;
  (void)async_mode;
  (void)min_runnable;
  (void)spare_factory;
  (void)max_spares;
  (void)keep_alive;
  (void)unit;
  fj_pool_attach(o, parallelism);
}

static pthread_mutex_t g_fj_common_lock = PTHREAD_MUTEX_INITIALIZER;
static int64_t g_fj_common_obj;

int64_t jc_fj_commonPool(void) {
  pthread_mutex_lock(&g_fj_common_lock);
  if (g_fj_common_obj == 0) g_fj_common_obj = new_fj_pool(0);
  int64_t o = g_fj_common_obj;
  pthread_mutex_unlock(&g_fj_common_lock);
  return o;
}

static jc_fj_task *fj_task_alloc(int64_t o) {
  jc_fj_task *t = (jc_fj_task *)GC_MALLOC(sizeof(jc_fj_task));
  memset(t, 0, sizeof *t);
  pthread_mutex_init(&t->fut.mu, NULL);
  pthread_cond_init(&t->fut.cv, NULL);
  *(jc_fj_task **)((char *)(intptr_t)o + 8) = t;
  return t;
}

static jc_fj_task *fj_task_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_fj_task **slot = (jc_fj_task **)((char *)(intptr_t)o + 8);
  if (*slot == NULL) return fj_task_alloc(o);
  return *slot;
}

typedef struct fj_exec_ctx {
  int64_t task;
  int32_t kind;
  int64_t fn;
  int64_t value;
  int64_t result;
} fj_exec_ctx;

static void fj_exec_thunk(int64_t raw) {
  fj_exec_ctx *c = (fj_exec_ctx *)(intptr_t)raw;
  if (c->kind == 0) {
    jc_class *k = jc_class_of(c->task);
    if (jc_reflect_call_obj0(k, c->task, "compute", "()Ljava/lang/Object;", &c->result)) return;
    if (jc_reflect_call_void0(k, c->task, "compute", "()V")) { c->result = 0; return; }
    if (jc_reflect_try_invoke(c->task, "compute", 0, NULL, &c->result)) return;
    jc_throw_class(jc_class_for_name("java/lang/RuntimeException"),
                   "ForkJoinTask has no compute method");
    return;
  }
  if (c->kind == 1) {
    void *fp = jc_itab_lookup(jc_class_of(c->fn),
                              jc_class_for_name("java/util/concurrent/Callable"),
                              "call", "()Ljava/lang/Object;");
    c->result = ((int64_t (*)(int64_t))fp)(c->fn);
    return;
  }
  void *fp = jc_itab_lookup(jc_class_of(c->fn), jc_class_for_name("java/lang/Runnable"),
                            "run", "()V");
  ((void (*)(int64_t))fp)(c->fn);
  c->result = c->kind == 3 ? c->value : 0;
}

static void fj_execute_obj(int64_t o) {
  if (o == 0) return;
  jc_fj_task *t = fj_task_of(o);
  pthread_mutex_lock(&t->fut.mu);
  if (t->fut.cancelled || t->fut.done || t->status == 2) {
    if (t->fut.cancelled && !t->fut.done) t->status = 3;
    pthread_mutex_unlock(&t->fut.mu);
    return;
  }
  t->status = 2;
  int64_t pool = t->pool;
  int32_t kind = t->kind;
  int64_t fn = t->fn;
  int64_t value = t->value;
  pthread_mutex_unlock(&t->fut.mu);

  int64_t prev = g_fj_current_pool;
  if (pool != 0) g_fj_current_pool = pool;
  fj_exec_ctx c = {o, kind, fn, value, 0};
  int64_t err = jc_catch_call1(fj_exec_thunk, (int64_t)(intptr_t)&c);
  g_fj_current_pool = prev;
  if (err != 0) complete_future_err(&t->fut, err);
  else complete_future(&t->fut, c.result);
  pthread_mutex_lock(&t->fut.mu);
  t->status = 3;
  pthread_mutex_unlock(&t->fut.mu);
}

static void fj_enqueue_task(int64_t pool_obj, int64_t task_obj) {
  jc_fj_pool *p = fj_pool_of(pool_obj);
  ensure_workers(&p->exec);
  jc_task task = {4, 0, task_obj, NULL, 0};
  enqueue(&p->exec, task);
}

static int32_t fj_help_once(int64_t pool_obj) {
  jc_fj_pool *p = fj_pool_of(pool_obj);
  jc_executor *e = &p->exec;
  pthread_mutex_lock(&e->mu);
  if (e->size == 0) {
    pthread_mutex_unlock(&e->mu);
    return 0;
  }
  jc_task task = e->tasks[0];
  if (e->size > 1) memmove(e->tasks, e->tasks + 1, sizeof(jc_task) * (size_t)(e->size - 1));
  e->size--;
  e->active++;
  pthread_mutex_unlock(&e->mu);
  run_task(&task);
  pthread_mutex_lock(&e->mu);
  e->active--;
  jc_cond_broadcast(&e->cv);
  pthread_mutex_unlock(&e->mu);
  return 1;
}

static void fj_ensure_state(int64_t task_obj, int64_t pool_obj) {
  jc_fj_task *t = fj_task_of(task_obj);
  pthread_mutex_lock(&t->fut.mu);
  if (t->pool == 0) t->pool = pool_obj;
  pthread_mutex_unlock(&t->fut.mu);
}

static void fj_wait_task(int64_t task_obj) {
  jc_fj_task *t = fj_task_of(task_obj);
  for (;;) {
    pthread_mutex_lock(&t->fut.mu);
    int32_t finished = t->fut.done || t->fut.cancelled;
    int32_t status = t->status;
    int64_t pool = t->pool;
    pthread_mutex_unlock(&t->fut.mu);
    if (finished) return;
    if (status == 0) {
      int64_t prev = g_fj_current_pool;
      if (pool != 0) g_fj_current_pool = pool;
      fj_execute_obj(task_obj);
      g_fj_current_pool = prev;
      continue;
    }
    if ((status == 1 || status == 2) && pool != 0 && fj_help_once(pool)) continue;
    pthread_mutex_lock(&t->fut.mu);
    while (!t->fut.done && !t->fut.cancelled) jc_cond_wait(&t->fut.cv, &t->fut.mu);
    int32_t done = t->fut.done || t->fut.cancelled;
    pthread_mutex_unlock(&t->fut.mu);
    if (done) return;
  }
}

static int64_t fj_task_result(int64_t task_obj) {
  fj_wait_task(task_obj);
  jc_fj_task *t = fj_task_of(task_obj);
  pthread_mutex_lock(&t->fut.mu);
  int32_t cancelled = t->fut.cancelled;
  int32_t failed = t->fut.failed;
  int64_t error = t->fut.error;
  int64_t result = t->fut.result;
  pthread_mutex_unlock(&t->fut.mu);
  if (cancelled) {
    jc_class *k = jc_class_for_name("java/util/concurrent/CancellationException");
    if (k == NULL) k = jc_class_for_name("java/lang/IllegalStateException");
    jc_throw_class(k, NULL);
  }
  if (failed) jc_throw(error);
  return result;
}

int64_t jc_fj_fork(int64_t task_obj) {
  if (task_obj == 0) jc_throw_null();
  int64_t pool = g_fj_current_pool != 0 ? g_fj_current_pool : jc_fj_commonPool();
  jc_fj_task *t = fj_task_of(task_obj);
  int32_t do_enqueue = 0;
  pthread_mutex_lock(&t->fut.mu);
  if (t->pool == 0) t->pool = pool;
  pool = t->pool;
  if (t->status == 0 && !t->fut.cancelled && !t->fut.done) {
    t->status = 1;
    do_enqueue = 1;
  }
  pthread_mutex_unlock(&t->fut.mu);
  if (do_enqueue) fj_enqueue_task(pool, task_obj);
  return task_obj;
}

int64_t jc_fj_join(int64_t task_obj) {
  if (task_obj == 0) jc_throw_null();
  return fj_task_result(task_obj);
}

void jc_fj_quietlyJoin(int64_t task_obj) {
  if (task_obj == 0) jc_throw_null();
  fj_wait_task(task_obj);
}

int64_t jc_fj_invoke(int64_t task_obj) {
  if (task_obj == 0) jc_throw_null();
  int64_t pool = g_fj_current_pool != 0 ? g_fj_current_pool : jc_fj_commonPool();
  jc_fj_task *t = fj_task_of(task_obj);
  pthread_mutex_lock(&t->fut.mu);
  if (t->pool == 0) t->pool = pool;
  pool = t->pool;
  int32_t status = t->status;
  pthread_mutex_unlock(&t->fut.mu);
  if (status == 0) {
    int64_t prev = g_fj_current_pool;
    g_fj_current_pool = pool;
    fj_execute_obj(task_obj);
    g_fj_current_pool = prev;
  }
  return fj_task_result(task_obj);
}

int64_t jc_fj_pool_invoke(int64_t pool_obj, int64_t task_obj) {
  if (pool_obj == 0 || task_obj == 0) jc_throw_null();
  fj_pool_of(pool_obj);
  fj_task_of(task_obj);
  fj_ensure_state(task_obj, pool_obj);
  jc_fj_task *t = fj_task_of(task_obj);
  pthread_mutex_lock(&t->fut.mu);
  int32_t status = t->status;
  pthread_mutex_unlock(&t->fut.mu);
  if (status == 0) {
    int64_t prev = g_fj_current_pool;
    g_fj_current_pool = pool_obj;
    fj_execute_obj(task_obj);
    g_fj_current_pool = prev;
  }
  return fj_task_result(task_obj);
}

int64_t jc_fj_pool_submit(int64_t pool_obj, int64_t task_obj) {
  if (pool_obj == 0 || task_obj == 0) jc_throw_null();
  fj_pool_of(pool_obj);
  jc_fj_task *t = fj_task_of(task_obj);
  int32_t do_enqueue = 0;
  pthread_mutex_lock(&t->fut.mu);
  if (t->pool == 0) t->pool = pool_obj;
  int64_t pool = t->pool;
  if (t->status == 0 && !t->fut.cancelled && !t->fut.done) {
    t->status = 1;
    do_enqueue = 1;
  }
  pthread_mutex_unlock(&t->fut.mu);
  if (do_enqueue) fj_enqueue_task(pool, task_obj);
  return task_obj;
}

void jc_fj_pool_execute(int64_t pool_obj, int64_t task_obj) {
  (void)jc_fj_pool_submit(pool_obj, task_obj);
}

static int64_t fj_new_adapted(int64_t pool_obj, int32_t kind, int64_t fn, int64_t value) {
  if (fn == 0) jc_throw_null();
  jc_class *k = jc_class_for_name("java/util/concurrent/ForkJoinTask");
  jc_object *o = (jc_object *)jc_alloc(k);
  int64_t obj = (int64_t)(intptr_t)o;
  jc_fj_task *t = fj_task_alloc(obj);
  t->kind = kind;
  t->fn = fn;
  t->value = value;
  t->pool = pool_obj;
  t->status = 1;
  fj_enqueue_task(pool_obj, obj);
  return obj;
}

int64_t jc_fj_pool_submit_callable(int64_t pool_obj, int64_t callable) {
  if (pool_obj == 0) jc_throw_null();
  fj_pool_of(pool_obj);
  return fj_new_adapted(pool_obj, 1, callable, 0);
}

int64_t jc_fj_pool_submit_runnable(int64_t pool_obj, int64_t runnable) {
  if (pool_obj == 0) jc_throw_null();
  fj_pool_of(pool_obj);
  return fj_new_adapted(pool_obj, 2, runnable, 0);
}

int64_t jc_fj_pool_submit_runnable_result(int64_t pool_obj, int64_t runnable, int64_t result) {
  if (pool_obj == 0) jc_throw_null();
  fj_pool_of(pool_obj);
  return fj_new_adapted(pool_obj, 3, runnable, result);
}

void jc_fj_invokeAll_arr(int64_t arr) {
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  int64_t *elems = (int64_t *)a->data;
  for (int32_t i = 0; i < a->length; i++) {
    if (elems[i] == 0) jc_throw_null();
    jc_fj_fork(elems[i]);
  }
  for (int32_t i = 0; i < a->length; i++) fj_task_result(elems[i]);
}

static void fj_join_thunk(int64_t task_obj) { (void)fj_task_result(task_obj); }

void jc_fj_invokeAll_2(int64_t t1, int64_t t2) {
  if (t1 == 0 || t2 == 0) jc_throw_null();
  jc_fj_fork(t1);
  jc_fj_fork(t2);
  int64_t r2 = jc_catch_call1(fj_join_thunk, t2);
  int64_t r1 = jc_catch_call1(fj_join_thunk, t1);
  if (r2 != 0) jc_throw(r2);
  if (r1 != 0) jc_throw(r1);
}

int32_t jc_fj_isCompletedNormally(int64_t task_obj) {
  jc_fj_task *t = fj_task_of(task_obj);
  pthread_mutex_lock(&t->fut.mu);
  int32_t ok = t->fut.done && !t->fut.failed && !t->fut.cancelled;
  pthread_mutex_unlock(&t->fut.mu);
  return ok;
}

int32_t jc_fj_isCompletedAbnormally(int64_t task_obj) {
  jc_fj_task *t = fj_task_of(task_obj);
  pthread_mutex_lock(&t->fut.mu);
  int32_t bad = t->fut.cancelled || (t->fut.done && t->fut.failed);
  pthread_mutex_unlock(&t->fut.mu);
  return bad;
}

int64_t jc_fj_getException(int64_t task_obj) {
  jc_fj_task *t = fj_task_of(task_obj);
  pthread_mutex_lock(&t->fut.mu);
  int64_t err = t->fut.failed ? t->fut.error : 0;
  pthread_mutex_unlock(&t->fut.mu);
  return err;
}

void jc_fj_complete(int64_t task_obj, int64_t value) {
  if (task_obj == 0) jc_throw_null();
  jc_fj_task *t = fj_task_of(task_obj);
  complete_future(&t->fut, value);
  pthread_mutex_lock(&t->fut.mu);
  t->status = 3;
  pthread_mutex_unlock(&t->fut.mu);
}

void jc_fj_quietlyComplete(int64_t task_obj) { jc_fj_complete(task_obj, 0); }

int32_t jc_fj_pool_parallelism(int64_t o) { return fj_pool_of(o)->exec.nthreads; }

int32_t jc_fj_pool_size(int64_t o) {
  jc_fj_pool *p = fj_pool_of(o);
  return p->exec.started ? p->exec.nthreads : 0;
}

int32_t jc_fj_pool_active(int64_t o) { return fj_pool_of(o)->exec.active; }

int64_t jc_fj_pool_queued(int64_t o) { return fj_pool_of(o)->exec.size; }

int64_t jc_fj_pool_steal(int64_t o) { return fj_pool_of(o)->steal_count; }

int32_t jc_fj_pool_quiescent(int64_t o) {
  jc_fj_pool *p = fj_pool_of(o);
  pthread_mutex_lock(&p->exec.mu);
  int32_t q = p->exec.size == 0 && p->exec.active == 0;
  pthread_mutex_unlock(&p->exec.mu);
  return q;
}

int32_t jc_fj_pool_awaitQuiescence(int64_t o, int64_t timeout, int64_t unit) {
  jc_fj_pool *p = fj_pool_of(o);
  jc_executor *e = &p->exec;
  int64_t millis = jc_timeunit_toMillis(unit, timeout);
  struct timespec ts;
  clock_gettime(CLOCK_REALTIME, &ts);
  if (millis > 0) {
    ts.tv_sec += (time_t)(millis / 1000);
    ts.tv_nsec += (long)((millis % 1000) * 1000000L);
    if (ts.tv_nsec >= 1000000000L) { ts.tv_sec++; ts.tv_nsec -= 1000000000L; }
  }
  pthread_mutex_lock(&e->mu);
  int32_t q = 0;
  for (;;) {
    if (e->size == 0 && e->active == 0) { q = 1; break; }
    if (millis <= 0) break;
    if (jc_cond_timedwait(&e->cv, &e->mu, &ts) != 0) break;
  }
  pthread_mutex_unlock(&e->mu);
  return q;
}

int64_t jc_fj_pool_toString(int64_t o) {
  jc_fj_pool *p = fj_pool_of(o);
  int64_t sb = jc_sb_new();
  jc_sb_append_str(sb, jc_string_from_utf8("ForkJoinPool[", 13));
  jc_sb_append_str(sb, jc_string_from_utf8("parallelism=", 12));
  jc_sb_append_int(sb, p->exec.nthreads);
  jc_sb_append_str(sb, jc_string_from_utf8(",size=", 6));
  jc_sb_append_int(sb, p->exec.started ? p->exec.nthreads : 0);
  jc_sb_append_str(sb, jc_string_from_utf8(",active=", 8));
  jc_sb_append_int(sb, p->exec.active);
  jc_sb_append_str(sb, jc_string_from_utf8(",queued=", 8));
  jc_sb_append_int(sb, p->exec.size);
  jc_sb_append_char(sb, ']');
  return jc_sb_to_string(sb);
}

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
  int32_t timed_out = 0;
  while (!f->done && !f->cancelled) {
    int rc = jc_cond_timedwait(&f->cv, &f->mu, &ts);
    if (rc == ETIMEDOUT) { timed_out = 1; break; }
  }
  int32_t failed = f->failed;
  int32_t cancelled = f->cancelled;
  int64_t err = f->error;
  int64_t result = f->result;
  pthread_mutex_unlock(&f->mu);
  if (timed_out && !failed && !cancelled) {
    jc_throw(cf_new_exception("java/util/concurrent/TimeoutException", 0));
  }
  if (failed || cancelled) {
    if (cancelled && err == 0)
      err = cf_new_exception("java/util/concurrent/CancellationException", 0);
    if (cancelled || cf_is_cancel_error(err)) jc_throw(err);
    cf_throw_wrapped("java/util/concurrent/ExecutionException", err);
  }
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
  int64_t ex = cf_new_exception("java/util/concurrent/CancellationException", 0);
  return finish_future(f, 1, 0, ex);
}

int32_t jc_future_isCancelled(int64_t o) {
  jc_future *f = future_of(o);
  pthread_mutex_lock(&f->mu);
  int32_t c = f->cancelled;
  pthread_mutex_unlock(&f->mu);
  return c;
}

static int64_t realtime_ms(void) {
  struct timespec ts;
  clock_gettime(CLOCK_REALTIME, &ts);
  return (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

int64_t jc_future_getDelay(int64_t o, int64_t unit) {
  jc_future *f = future_of(o);
  pthread_mutex_lock(&f->mu);
  int64_t due = f->due_ms;
  int32_t done = f->done || f->cancelled;
  int32_t sched = f->scheduled;
  pthread_mutex_unlock(&f->mu);
  if (!sched) return 0;
  if (done) return -1;
  int64_t rem_ms = due - realtime_ms();
  if (unit == 0) return 0;
  int32_t ord = jc_enum_ordinal(unit);
  static const int64_t scale[] = {1LL, 1000LL, 1000000LL, 1000000000LL,
                                  60000000000LL, 3600000000000LL, 86400000000000LL};
  if (ord < 0 || ord > 6) ord = 2;
  __int128 nanos = (__int128)rem_ms * 1000000LL;
  return (int64_t)(nanos / scale[ord]);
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
  if (l->count == 0) jc_cond_broadcast(&l->cv);
  pthread_mutex_unlock(&l->mu);
}

void jc_latch_await(int64_t o) {
  jc_latch *l = latch_of(o);
  pthread_mutex_lock(&l->mu);
  while (l->count > 0) jc_cond_wait(&l->cv, &l->mu);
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
    if (jc_cond_timedwait(&l->cv, &l->mu, &ts) != 0) break;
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

static int64_t *atomic_slot(int64_t o) {
  if (o == 0) jc_throw_null();
  return (int64_t *)((char *)(intptr_t)o + 8);
}

static int64_t atomic_norm_int(int64_t v) {
  return (int64_t)(uint32_t)v;
}

static int64_t conc_float_bits(float f) {
  uint32_t u;
  memcpy(&u, &f, 4);
  return (int64_t)u;
}

static int64_t conc_double_bits(double d) {
  uint64_t u;
  memcpy(&u, &d, 8);
  return (int64_t)u;
}

int64_t jc_atomic_get(int64_t o) {
  return __atomic_load_n(atomic_slot(o), __ATOMIC_SEQ_CST);
}

int64_t jc_atomic_get_plain(int64_t o) {
  return __atomic_load_n(atomic_slot(o), __ATOMIC_RELAXED);
}

int64_t jc_atomic_get_acquire(int64_t o) {
  return __atomic_load_n(atomic_slot(o), __ATOMIC_ACQUIRE);
}

void jc_atomic_set(int64_t o, int64_t v) {
  __atomic_store_n(atomic_slot(o), v, __ATOMIC_SEQ_CST);
}

void jc_atomic_set_plain(int64_t o, int64_t v) {
  __atomic_store_n(atomic_slot(o), v, __ATOMIC_RELAXED);
}

void jc_atomic_set_release(int64_t o, int64_t v) {
  __atomic_store_n(atomic_slot(o), v, __ATOMIC_RELEASE);
}

int64_t jc_atomic_getAndSet(int64_t o, int64_t v) {
  return __atomic_exchange_n(atomic_slot(o), v, __ATOMIC_SEQ_CST);
}

int32_t jc_atomic_compareAndSet(int64_t o, int64_t expect, int64_t update) {
  int64_t *slot = atomic_slot(o);
  int64_t e = expect;
  return __atomic_compare_exchange_n(slot, &e, update, 0,
                                     __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST) ? 1 : 0;
}

int64_t jc_atomic_compareAndExchange(int64_t o, int64_t expect, int64_t update) {
  int64_t *slot = atomic_slot(o);
  int64_t e = expect;
  __atomic_compare_exchange_n(slot, &e, update, 0,
                              __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
  return e;
}

int64_t jc_atomic_addAndGet(int64_t o, int64_t delta) {
  return __atomic_add_fetch(atomic_slot(o), delta, __ATOMIC_SEQ_CST);
}

int64_t jc_atomic_getAndAdd(int64_t o, int64_t delta) {
  return __atomic_fetch_add(atomic_slot(o), delta, __ATOMIC_SEQ_CST);
}

int64_t jc_atomic_incrementAndGet(int64_t o) { return jc_atomic_addAndGet(o, 1); }
int64_t jc_atomic_getAndIncrement(int64_t o) { return jc_atomic_getAndAdd(o, 1); }
int64_t jc_atomic_decrementAndGet(int64_t o) { return jc_atomic_addAndGet(o, -1); }

/* AtomicInteger stores its int value zero-extended in the 64-bit atomic slot
 * so a single slot layout works for both AtomicInteger and AtomicLong. */
int64_t jc_atomic_int_get(int64_t o) {
  return atomic_norm_int(__atomic_load_n(atomic_slot(o), __ATOMIC_SEQ_CST));
}

int64_t jc_atomic_int_get_plain(int64_t o) {
  return atomic_norm_int(__atomic_load_n(atomic_slot(o), __ATOMIC_RELAXED));
}

int64_t jc_atomic_int_get_acquire(int64_t o) {
  return atomic_norm_int(__atomic_load_n(atomic_slot(o), __ATOMIC_ACQUIRE));
}

void jc_atomic_int_set(int64_t o, int64_t v) {
  __atomic_store_n(atomic_slot(o), atomic_norm_int(v), __ATOMIC_SEQ_CST);
}

void jc_atomic_int_set_plain(int64_t o, int64_t v) {
  __atomic_store_n(atomic_slot(o), atomic_norm_int(v), __ATOMIC_RELAXED);
}

void jc_atomic_int_set_release(int64_t o, int64_t v) {
  __atomic_store_n(atomic_slot(o), atomic_norm_int(v), __ATOMIC_RELEASE);
}

int64_t jc_atomic_int_getAndSet(int64_t o, int64_t v) {
  return atomic_norm_int(__atomic_exchange_n(atomic_slot(o), atomic_norm_int(v),
                                             __ATOMIC_SEQ_CST));
}

int32_t jc_atomic_int_compareAndSet(int64_t o, int64_t expect, int64_t update) {
  int64_t *slot = atomic_slot(o);
  int64_t e = atomic_norm_int(expect);
  return __atomic_compare_exchange_n(slot, &e, atomic_norm_int(update), 0,
                                     __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST) ? 1 : 0;
}

int64_t jc_atomic_int_compareAndExchange(int64_t o, int64_t expect, int64_t update) {
  int64_t *slot = atomic_slot(o);
  int64_t e = atomic_norm_int(expect);
  __atomic_compare_exchange_n(slot, &e, atomic_norm_int(update), 0,
                              __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
  return atomic_norm_int(e);
}

int64_t jc_atomic_int_add(int64_t o, int64_t delta, int32_t return_new) {
  int64_t *slot = atomic_slot(o);
  int64_t d = (int64_t)(int32_t)delta;
  for (;;) {
    int64_t raw = __atomic_load_n(slot, __ATOMIC_SEQ_CST);
    int64_t old = (int64_t)(int32_t)raw;
    int64_t next = (int64_t)(int32_t)(old + d);
    int64_t e = atomic_norm_int(old);
    int64_t u = atomic_norm_int(next);
    if (__atomic_compare_exchange_n(slot, &e, u, 0,
                                    __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST))
      return return_new ? u : e;
  }
}

int64_t jc_atomic_int_longValue(int64_t o) {
  return (int64_t)(int32_t)jc_atomic_int_get(o);
}

int64_t jc_atomic_int_floatValue(int64_t o) {
  return conc_float_bits((float)(int32_t)jc_atomic_int_get(o));
}

int64_t jc_atomic_int_doubleValue(int64_t o) {
  return conc_double_bits((double)(int32_t)jc_atomic_int_get(o));
}

int64_t jc_atomic_int_toString(int64_t o) {
  return jc_int_to_string((int32_t)jc_atomic_int_get(o));
}

int64_t jc_atomic_long_floatValue(int64_t o) {
  return conc_float_bits((float)jc_atomic_get(o));
}

int64_t jc_atomic_long_doubleValue(int64_t o) {
  return conc_double_bits((double)jc_atomic_get(o));
}

int64_t jc_atomic_long_toString(int64_t o) {
  return jc_long_to_string(jc_atomic_get(o));
}

/* kind: 0 = AtomicInteger, 1 = AtomicLong. */
int64_t jc_atomic_update(int64_t o, int64_t fn, int32_t kind, int32_t return_new) {
  if (fn == 0) jc_throw_null();
  int64_t *slot = atomic_slot(o);
  const char *iface = kind == 0 ? "java/util/function/IntUnaryOperator"
                                : "java/util/function/LongUnaryOperator";
  const char *mname = kind == 0 ? "applyAsInt" : "applyAsLong";
  const char *mdesc = kind == 0 ? "(I)I" : "(J)J";
  void *fp = jc_itab_lookup(jc_class_of(fn), jc_class_for_name(iface), mname, mdesc);
  if (fp == NULL)
    jc_throw_class(jc_class_for_name("java/lang/UnsupportedOperationException"), mname);
  for (;;) {
    int64_t raw = __atomic_load_n(slot, __ATOMIC_SEQ_CST);
    int64_t old = kind == 0 ? (int64_t)(int32_t)raw : raw;
    int64_t next = ((int64_t (*)(int64_t, int64_t))fp)(fn, old);
    if (kind == 0) next = (int64_t)(int32_t)next;
    int64_t e = kind == 0 ? atomic_norm_int(old) : old;
    int64_t u = kind == 0 ? atomic_norm_int(next) : next;
    if (__atomic_compare_exchange_n(slot, &e, u, 0,
                                    __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST))
      return return_new ? u : e;
  }
}

int64_t jc_atomic_accumulate(int64_t o, int64_t x, int64_t fn,
                             int32_t kind, int32_t return_new) {
  if (fn == 0) jc_throw_null();
  int64_t *slot = atomic_slot(o);
  const char *iface = kind == 0 ? "java/util/function/IntBinaryOperator"
                                : "java/util/function/LongBinaryOperator";
  const char *mname = kind == 0 ? "applyAsInt" : "applyAsLong";
  const char *mdesc = kind == 0 ? "(II)I" : "(JJ)J";
  void *fp = jc_itab_lookup(jc_class_of(fn), jc_class_for_name(iface), mname, mdesc);
  if (fp == NULL)
    jc_throw_class(jc_class_for_name("java/lang/UnsupportedOperationException"), mname);
  if (kind == 0) x = (int64_t)(int32_t)x;
  for (;;) {
    int64_t raw = __atomic_load_n(slot, __ATOMIC_SEQ_CST);
    int64_t old = kind == 0 ? (int64_t)(int32_t)raw : raw;
    int64_t next = ((int64_t (*)(int64_t, int64_t, int64_t))fp)(fn, old, x);
    if (kind == 0) next = (int64_t)(int32_t)next;
    int64_t e = kind == 0 ? atomic_norm_int(old) : old;
    int64_t u = kind == 0 ? atomic_norm_int(next) : next;
    if (__atomic_compare_exchange_n(slot, &e, u, 0,
                                    __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST))
      return return_new ? u : e;
  }
}

/* ------------------------------------------------------------ locks */

void jc_lock_init(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_monitor_enter(o);
  jc_monitor_exit(o);
}
int32_t jc_lock_isHeldByCurrent(int64_t o) { return jc_monitor_owned_by_current(o); }

/* ------------------------------------------------------- ThreadLocal */

typedef struct jc_tls {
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
  int64_t v = 0;
  if (jc_thread_tls_lookup(o, &v)) return v;
  if (t->supplier != 0) {
    void *fn = jc_itab_lookup(jc_class_of(t->supplier), jc_class_for_name("java/util/function/Supplier"),
                              "get", "()Ljava/lang/Object;");
    v = ((int64_t (*)(int64_t))fn)(t->supplier);
    jc_thread_tls_store(o, v);
  }
  return v;
}

void jc_tls_set(int64_t o, int64_t v) {
  tls_of(o);
  jc_thread_tls_store(o, v);
}

void jc_tls_remove(int64_t o) {
  tls_of(o);
  jc_thread_tls_delete(o);
}

int64_t jc_tls_childValue(int64_t o, int64_t v) {
  (void)o;
  return v;
}

/* ------------------------------------------------------- TimeUnit */


static int64_t tu_convert_ord(int64_t value, int32_t from, int32_t to) {
  static const int64_t scale[] = {1LL, 1000LL, 1000000LL, 1000000000LL,
                                  60000000000LL, 3600000000000LL, 86400000000000LL};
  if (from < 0 || from > 6) from = 2;
  if (to < 0 || to > 6) to = 2;
  __int128 nanos = (__int128)value * scale[from];
  return (int64_t)(nanos / scale[to]);
}

static const char *const jc_tu_names[] = {
  "NANOSECONDS", "MICROSECONDS", "MILLISECONDS", "SECONDS", "MINUTES", "HOURS", "DAYS"
};

int64_t jc_timeunit_of(int32_t ordinal) {
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/util/concurrent/TimeUnit"));
  int32_t ord = ordinal < 0 || ordinal > 6 ? 0 : ordinal;
  const char *name = jc_tu_names[ord];
  jc_enum_init((int64_t)(intptr_t)o, jc_string_from_utf8(name, (int32_t)strlen(name)), ord);
  return (int64_t)(intptr_t)o;
}

int64_t jc_timeunit_name(int64_t unit) {
  if (unit == 0) jc_throw_null();
  int32_t ord = jc_enum_ordinal(unit);
  if (ord < 0 || ord > 6) ord = 0;
  const char *n = jc_tu_names[ord];
  return jc_string_from_utf8(n, (int32_t)strlen(n));
}

int64_t jc_timeunit_toString(int64_t unit) { return jc_timeunit_name(unit); }
int32_t jc_timeunit_ordinal(int64_t unit) {
  if (unit == 0) jc_throw_null();
  return jc_enum_ordinal(unit);
}

int64_t jc_timeunit_convert(int64_t unit, int64_t value, int64_t source) {
  if (unit == 0 || source == 0) jc_throw_null();
  int32_t to = jc_enum_ordinal(unit);
  int32_t from = jc_enum_ordinal(source);
  return tu_convert_ord(value, from, to);
}

int64_t jc_timeunit_toMillis(int64_t unit, int64_t value) {
  if (unit == 0) jc_throw_null();
  int32_t ord = jc_enum_ordinal(unit);
  return tu_convert_ord(value, ord, 2);
}

int64_t jc_timeunit_toNanos(int64_t unit, int64_t value) {
  if (unit == 0) jc_throw_null();
  return tu_convert_ord(value, jc_enum_ordinal(unit), 0);
}

int64_t jc_timeunit_toMicros(int64_t unit, int64_t value) {
  if (unit == 0) jc_throw_null();
  return tu_convert_ord(value, jc_enum_ordinal(unit), 1);
}

int64_t jc_timeunit_toSeconds(int64_t unit, int64_t value) {
  if (unit == 0) jc_throw_null();
  return tu_convert_ord(value, jc_enum_ordinal(unit), 3);
}

int64_t jc_timeunit_toMinutes(int64_t unit, int64_t value) {
  if (unit == 0) jc_throw_null();
  return tu_convert_ord(value, jc_enum_ordinal(unit), 4);
}

int64_t jc_timeunit_toHours(int64_t unit, int64_t value) {
  if (unit == 0) jc_throw_null();
  return tu_convert_ord(value, jc_enum_ordinal(unit), 5);
}

int64_t jc_timeunit_toDays(int64_t unit, int64_t value) {
  if (unit == 0) jc_throw_null();
  return tu_convert_ord(value, jc_enum_ordinal(unit), 6);
}

void jc_timeunit_sleep(int64_t unit, int64_t timeout) {
  if (unit == 0) jc_throw_null();
  int64_t nanos = tu_convert_ord(timeout, jc_enum_ordinal(unit), 0);
  if (nanos <= 0) { sched_yield(); return; }
  struct timespec req;
  req.tv_sec = (time_t)(nanos / 1000000000LL);
  req.tv_nsec = (long)(nanos % 1000000000LL);
  while (nanosleep(&req, &req) != 0) {}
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

int64_t jc_chm_putIfAbsent(int64_t m, int64_t k, int64_t v) {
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
int64_t jc_chm_newKeySet(void) {
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/util/concurrent/ConcurrentHashMap"));
  jc_map_init((int64_t)(intptr_t)o);
  return jc_map_keySet((int64_t)(intptr_t)o);
}
int64_t jc_chm_entrySet(int64_t m) { return jc_map_entrySet(m); }
int64_t jc_chm_values(int64_t m) { return jc_map_values(m); }

/* ConcurrentHashMap bulk operations. A snapshot is taken under the CHM lock
   and callbacks run without holding it, matching CHM's weakly consistent
   traversal while avoiding re-entrant deadlocks. */

static int32_t chm_snapshot(int64_t m, int64_t **keys_out, int64_t **vals_out) {
  if (m == 0) jc_throw_null();
  pthread_mutex_lock(&g_chm_lock);
  jc_map *mp = (jc_map *)(intptr_t)m;
  int32_t n = mp->size;
  int64_t *ks = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)(n > 0 ? n : 1));
  int64_t *vs = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)(n > 0 ? n : 1));
  if (n > 0) {
    memcpy(ks, mp->keys, sizeof(int64_t) * (size_t)n);
    memcpy(vs, mp->vals, sizeof(int64_t) * (size_t)n);
  }
  pthread_mutex_unlock(&g_chm_lock);
  *keys_out = ks;
  *vals_out = vs;
  return n;
}

static void call_consumer(int64_t fn, int64_t a) {
  if (fn == 0) jc_throw_null();
  void *fp = jc_itab_lookup(jc_class_of(fn), jc_class_for_name("java/util/function/Consumer"),
                            "accept", "(Ljava/lang/Object;)V");
  ((void (*)(int64_t, int64_t))fp)(fn, a);
}

static void call_biconsumer(int64_t fn, int64_t a, int64_t b) {
  if (fn == 0) jc_throw_null();
  void *fp = jc_itab_lookup(jc_class_of(fn), jc_class_for_name("java/util/function/BiConsumer"),
                            "accept", "(Ljava/lang/Object;Ljava/lang/Object;)V");
  ((void (*)(int64_t, int64_t, int64_t))fp)(fn, a, b);
}

static int32_t call_toint_fn(int64_t fn, int64_t a) {
  if (fn == 0) jc_throw_null();
  void *fp = jc_itab_lookup(jc_class_of(fn), jc_class_for_name("java/util/function/ToIntFunction"),
                            "applyAsInt", "(Ljava/lang/Object;)I");
  return (int32_t)((int64_t (*)(int64_t, int64_t))fp)(fn, a);
}

static int32_t call_toint_bifn(int64_t fn, int64_t a, int64_t b) {
  if (fn == 0) jc_throw_null();
  void *fp = jc_itab_lookup(jc_class_of(fn), jc_class_for_name("java/util/function/ToIntBiFunction"),
                            "applyAsInt", "(Ljava/lang/Object;Ljava/lang/Object;)I");
  return (int32_t)((int64_t (*)(int64_t, int64_t, int64_t))fp)(fn, a, b);
}

static int64_t call_tolong_fn(int64_t fn, int64_t a) {
  if (fn == 0) jc_throw_null();
  void *fp = jc_itab_lookup(jc_class_of(fn), jc_class_for_name("java/util/function/ToLongFunction"),
                            "applyAsLong", "(Ljava/lang/Object;)J");
  return ((int64_t (*)(int64_t, int64_t))fp)(fn, a);
}

static int64_t call_tolong_bifn(int64_t fn, int64_t a, int64_t b) {
  if (fn == 0) jc_throw_null();
  void *fp = jc_itab_lookup(jc_class_of(fn), jc_class_for_name("java/util/function/ToLongBiFunction"),
                            "applyAsLong", "(Ljava/lang/Object;Ljava/lang/Object;)J");
  return ((int64_t (*)(int64_t, int64_t, int64_t))fp)(fn, a, b);
}

static int64_t call_todouble_fn(int64_t fn, int64_t a) {
  if (fn == 0) jc_throw_null();
  void *fp = jc_itab_lookup(jc_class_of(fn), jc_class_for_name("java/util/function/ToDoubleFunction"),
                            "applyAsDouble", "(Ljava/lang/Object;)D");
  return ((int64_t (*)(int64_t, int64_t))fp)(fn, a);
}

static int64_t call_todouble_bifn(int64_t fn, int64_t a, int64_t b) {
  if (fn == 0) jc_throw_null();
  void *fp = jc_itab_lookup(jc_class_of(fn), jc_class_for_name("java/util/function/ToDoubleBiFunction"),
                            "applyAsDouble", "(Ljava/lang/Object;Ljava/lang/Object;)D");
  return ((int64_t (*)(int64_t, int64_t, int64_t))fp)(fn, a, b);
}

static int32_t call_intbinary(int64_t fn, int32_t a, int32_t b) {
  if (fn == 0) jc_throw_null();
  void *fp = jc_itab_lookup(jc_class_of(fn), jc_class_for_name("java/util/function/IntBinaryOperator"),
                            "applyAsInt", "(II)I");
  return (int32_t)((int64_t (*)(int64_t, int64_t, int64_t))fp)(fn, a, b);
}

static int64_t call_longbinary(int64_t fn, int64_t a, int64_t b) {
  if (fn == 0) jc_throw_null();
  void *fp = jc_itab_lookup(jc_class_of(fn), jc_class_for_name("java/util/function/LongBinaryOperator"),
                            "applyAsLong", "(JJ)J");
  return ((int64_t (*)(int64_t, int64_t, int64_t))fp)(fn, a, b);
}

static int64_t call_doublebinary(int64_t fn, int64_t a, int64_t b) {
  if (fn == 0) jc_throw_null();
  void *fp = jc_itab_lookup(jc_class_of(fn), jc_class_for_name("java/util/function/DoubleBinaryOperator"),
                            "applyAsDouble", "(DD)D");
  return ((int64_t (*)(int64_t, int64_t, int64_t))fp)(fn, a, b);
}

void jc_chm_forEach(int64_t m, int64_t threshold, int64_t fn) {
  (void)threshold;
  if (fn == 0) jc_throw_null();
  int64_t *ks, *vs;
  int32_t n = chm_snapshot(m, &ks, &vs);
  for (int32_t i = 0; i < n; i++) call_biconsumer(fn, ks[i], vs[i]);
}

void jc_chm_forEachTransform(int64_t m, int64_t threshold, int64_t transformer, int64_t action) {
  (void)threshold;
  if (transformer == 0 || action == 0) jc_throw_null();
  int64_t *ks, *vs;
  int32_t n = chm_snapshot(m, &ks, &vs);
  for (int32_t i = 0; i < n; i++) {
    int64_t x = call_bifunction(transformer, ks[i], vs[i]);
    call_consumer(action, x);
  }
}

void jc_chm_forEachKey(int64_t m, int64_t threshold, int64_t fn) {
  (void)threshold;
  if (fn == 0) jc_throw_null();
  int64_t *ks, *vs;
  int32_t n = chm_snapshot(m, &ks, &vs);
  for (int32_t i = 0; i < n; i++) call_consumer(fn, ks[i]);
}

void jc_chm_forEachKeyTransform(int64_t m, int64_t threshold, int64_t transformer, int64_t action) {
  (void)threshold;
  if (transformer == 0 || action == 0) jc_throw_null();
  int64_t *ks, *vs;
  int32_t n = chm_snapshot(m, &ks, &vs);
  for (int32_t i = 0; i < n; i++) call_consumer(action, call_function1(transformer, ks[i]));
}

void jc_chm_forEachValue(int64_t m, int64_t threshold, int64_t fn) {
  (void)threshold;
  if (fn == 0) jc_throw_null();
  int64_t *ks, *vs;
  int32_t n = chm_snapshot(m, &ks, &vs);
  for (int32_t i = 0; i < n; i++) call_consumer(fn, vs[i]);
}

void jc_chm_forEachValueTransform(int64_t m, int64_t threshold, int64_t transformer, int64_t action) {
  (void)threshold;
  if (transformer == 0 || action == 0) jc_throw_null();
  int64_t *ks, *vs;
  int32_t n = chm_snapshot(m, &ks, &vs);
  for (int32_t i = 0; i < n; i++) call_consumer(action, call_function1(transformer, vs[i]));
}

void jc_chm_forEachEntry(int64_t m, int64_t threshold, int64_t fn) {
  (void)threshold;
  if (fn == 0) jc_throw_null();
  int64_t *ks, *vs;
  int32_t n = chm_snapshot(m, &ks, &vs);
  for (int32_t i = 0; i < n; i++) call_consumer(fn, jc_map_entry_new(m, ks[i], vs[i]));
}

void jc_chm_forEachEntryTransform(int64_t m, int64_t threshold, int64_t transformer, int64_t action) {
  (void)threshold;
  if (transformer == 0 || action == 0) jc_throw_null();
  int64_t *ks, *vs;
  int32_t n = chm_snapshot(m, &ks, &vs);
  for (int32_t i = 0; i < n; i++) {
    int64_t e = jc_map_entry_new(m, ks[i], vs[i]);
    call_consumer(action, call_function1(transformer, e));
  }
}

static int64_t chm_search_common(int64_t m, int64_t fn, int32_t mode) {
  if (fn == 0) jc_throw_null();
  int64_t *ks, *vs;
  int32_t n = chm_snapshot(m, &ks, &vs);
  for (int32_t i = 0; i < n; i++) {
    int64_t r;
    if (mode == 0) r = call_bifunction(fn, ks[i], vs[i]);
    else if (mode == 1) r = call_function1(fn, ks[i]);
    else if (mode == 2) r = call_function1(fn, vs[i]);
    else r = call_function1(fn, jc_map_entry_new(m, ks[i], vs[i]));
    if (r != 0) return r;
  }
  return 0;
}

int64_t jc_chm_search(int64_t m, int64_t threshold, int64_t fn) {
  (void)threshold;
  return chm_search_common(m, fn, 0);
}
int64_t jc_chm_searchKeys(int64_t m, int64_t threshold, int64_t fn) {
  (void)threshold;
  return chm_search_common(m, fn, 1);
}
int64_t jc_chm_searchValues(int64_t m, int64_t threshold, int64_t fn) {
  (void)threshold;
  return chm_search_common(m, fn, 2);
}
int64_t jc_chm_searchEntries(int64_t m, int64_t threshold, int64_t fn) {
  (void)threshold;
  return chm_search_common(m, fn, 3);
}

static int64_t chm_reduce_common(int64_t m, int64_t transformer, int64_t reducer, int32_t mode) {
  if (transformer == 0 || reducer == 0) jc_throw_null();
  int64_t *ks, *vs;
  int32_t n = chm_snapshot(m, &ks, &vs);
  int32_t have = 0;
  int64_t acc = 0;
  for (int32_t i = 0; i < n; i++) {
    int64_t x;
    if (mode == 0) x = call_bifunction(transformer, ks[i], vs[i]);
    else if (mode == 1) x = call_function1(transformer, ks[i]);
    else if (mode == 2) x = call_function1(transformer, vs[i]);
    else x = call_function1(transformer, jc_map_entry_new(m, ks[i], vs[i]));
    if (x == 0) continue;
    if (!have) { acc = x; have = 1; }
    else acc = call_bifunction(reducer, acc, x);
  }
  return have ? acc : 0;
}

int64_t jc_chm_reduce(int64_t m, int64_t threshold, int64_t transformer, int64_t reducer) {
  (void)threshold;
  return chm_reduce_common(m, transformer, reducer, 0);
}
int64_t jc_chm_reduceKeys(int64_t m, int64_t threshold, int64_t transformer, int64_t reducer) {
  (void)threshold;
  return chm_reduce_common(m, transformer, reducer, 1);
}
int64_t jc_chm_reduceValues(int64_t m, int64_t threshold, int64_t transformer, int64_t reducer) {
  (void)threshold;
  return chm_reduce_common(m, transformer, reducer, 2);
}
int64_t jc_chm_reduceEntries(int64_t m, int64_t threshold, int64_t transformer, int64_t reducer) {
  (void)threshold;
  return chm_reduce_common(m, transformer, reducer, 3);
}

static int64_t chm_reduce_direct(int64_t m, int64_t reducer, int32_t mode) {
  if (reducer == 0) jc_throw_null();
  int64_t *ks, *vs;
  int32_t n = chm_snapshot(m, &ks, &vs);
  if (n == 0) return 0;
  int64_t acc = mode == 0 ? ks[0] : (mode == 1 ? vs[0] : jc_map_entry_new(m, ks[0], vs[0]));
  for (int32_t i = 1; i < n; i++) {
    int64_t x = mode == 0 ? ks[i] : (mode == 1 ? vs[i] : jc_map_entry_new(m, ks[i], vs[i]));
    acc = call_bifunction(reducer, acc, x);
  }
  return acc;
}

int64_t jc_chm_reduceKeysDirect(int64_t m, int64_t threshold, int64_t reducer) {
  (void)threshold;
  return chm_reduce_direct(m, reducer, 0);
}
int64_t jc_chm_reduceValuesDirect(int64_t m, int64_t threshold, int64_t reducer) {
  (void)threshold;
  return chm_reduce_direct(m, reducer, 1);
}
int64_t jc_chm_reduceEntriesDirect(int64_t m, int64_t threshold, int64_t reducer) {
  (void)threshold;
  return chm_reduce_direct(m, reducer, 2);
}

static int32_t chm_reduce_to_int(int64_t m, int64_t fn, int32_t basis, int64_t reducer, int32_t mode) {
  if (fn == 0 || reducer == 0) jc_throw_null();
  int64_t *ks, *vs;
  int32_t n = chm_snapshot(m, &ks, &vs);
  int32_t r = basis;
  for (int32_t i = 0; i < n; i++) {
    int32_t x;
    if (mode == 0) x = call_toint_bifn(fn, ks[i], vs[i]);
    else if (mode == 1) x = call_toint_fn(fn, ks[i]);
    else if (mode == 2) x = call_toint_fn(fn, vs[i]);
    else x = call_toint_fn(fn, jc_map_entry_new(m, ks[i], vs[i]));
    r = call_intbinary(reducer, r, x);
  }
  return r;
}

int32_t jc_chm_reduceToIntPairs(int64_t m, int64_t threshold, int64_t fn, int32_t basis, int64_t reducer) {
  (void)threshold;
  return chm_reduce_to_int(m, fn, basis, reducer, 0);
}
int32_t jc_chm_reduceToIntKeys(int64_t m, int64_t threshold, int64_t fn, int32_t basis, int64_t reducer) {
  (void)threshold;
  return chm_reduce_to_int(m, fn, basis, reducer, 1);
}
int32_t jc_chm_reduceToIntValues(int64_t m, int64_t threshold, int64_t fn, int32_t basis, int64_t reducer) {
  (void)threshold;
  return chm_reduce_to_int(m, fn, basis, reducer, 2);
}
int32_t jc_chm_reduceToIntEntries(int64_t m, int64_t threshold, int64_t fn, int32_t basis, int64_t reducer) {
  (void)threshold;
  return chm_reduce_to_int(m, fn, basis, reducer, 3);
}

static int64_t chm_reduce_to_long(int64_t m, int64_t fn, int64_t basis, int64_t reducer, int32_t mode) {
  if (fn == 0 || reducer == 0) jc_throw_null();
  int64_t *ks, *vs;
  int32_t n = chm_snapshot(m, &ks, &vs);
  int64_t r = basis;
  for (int32_t i = 0; i < n; i++) {
    int64_t x;
    if (mode == 0) x = call_tolong_bifn(fn, ks[i], vs[i]);
    else if (mode == 1) x = call_tolong_fn(fn, ks[i]);
    else if (mode == 2) x = call_tolong_fn(fn, vs[i]);
    else x = call_tolong_fn(fn, jc_map_entry_new(m, ks[i], vs[i]));
    r = call_longbinary(reducer, r, x);
  }
  return r;
}

int64_t jc_chm_reduceToLongPairs(int64_t m, int64_t threshold, int64_t fn, int64_t basis, int64_t reducer) {
  (void)threshold;
  return chm_reduce_to_long(m, fn, basis, reducer, 0);
}
int64_t jc_chm_reduceToLongKeys(int64_t m, int64_t threshold, int64_t fn, int64_t basis, int64_t reducer) {
  (void)threshold;
  return chm_reduce_to_long(m, fn, basis, reducer, 1);
}
int64_t jc_chm_reduceToLongValues(int64_t m, int64_t threshold, int64_t fn, int64_t basis, int64_t reducer) {
  (void)threshold;
  return chm_reduce_to_long(m, fn, basis, reducer, 2);
}
int64_t jc_chm_reduceToLongEntries(int64_t m, int64_t threshold, int64_t fn, int64_t basis, int64_t reducer) {
  (void)threshold;
  return chm_reduce_to_long(m, fn, basis, reducer, 3);
}

static int64_t chm_reduce_to_double(int64_t m, int64_t fn, int64_t basis, int64_t reducer, int32_t mode) {
  if (fn == 0 || reducer == 0) jc_throw_null();
  int64_t *ks, *vs;
  int32_t n = chm_snapshot(m, &ks, &vs);
  int64_t r = basis;
  for (int32_t i = 0; i < n; i++) {
    int64_t x;
    if (mode == 0) x = call_todouble_bifn(fn, ks[i], vs[i]);
    else if (mode == 1) x = call_todouble_fn(fn, ks[i]);
    else if (mode == 2) x = call_todouble_fn(fn, vs[i]);
    else x = call_todouble_fn(fn, jc_map_entry_new(m, ks[i], vs[i]));
    r = call_doublebinary(reducer, r, x);
  }
  return r;
}

int64_t jc_chm_reduceToDoublePairs(int64_t m, int64_t threshold, int64_t fn, int64_t basis, int64_t reducer) {
  (void)threshold;
  return chm_reduce_to_double(m, fn, basis, reducer, 0);
}
int64_t jc_chm_reduceToDoubleKeys(int64_t m, int64_t threshold, int64_t fn, int64_t basis, int64_t reducer) {
  (void)threshold;
  return chm_reduce_to_double(m, fn, basis, reducer, 1);
}
int64_t jc_chm_reduceToDoubleValues(int64_t m, int64_t threshold, int64_t fn, int64_t basis, int64_t reducer) {
  (void)threshold;
  return chm_reduce_to_double(m, fn, basis, reducer, 2);
}
int64_t jc_chm_reduceToDoubleEntries(int64_t m, int64_t threshold, int64_t fn, int64_t basis, int64_t reducer) {
  (void)threshold;
  return chm_reduce_to_double(m, fn, basis, reducer, 3);
}

/* --------------------------------------------- CompletableFuture support */

typedef struct cf_race {
  pthread_mutex_t mu;
  int32_t claimed;
} cf_race;
typedef struct cf_task {
  cf_link *link;
} cf_task;
typedef struct jc_delayed_exec {
  int64_t delay_ms;
  int64_t base;
} jc_delayed_exec;
typedef struct delayed_arg {
  int64_t delay_ms;
  int64_t base;
  int64_t runnable;
} delayed_arg;

/* Kinds of deferred CompletableFuture actions. */
enum {
  CF_SUPPLY = 0,
  CF_APPLY = 1,
  CF_ACCEPT = 2,
  CF_RUN = 3,
  CF_EXCEPTIONALLY = 4,
  CF_HANDLE = 5,
  CF_WHEN_COMPLETE = 6,
  CF_RUN_ASYNC = 7,
  CF_COMPOSE = 8,
  CF_COMBINE = 9,
  CF_ACCEPT_BOTH = 10,
  CF_RUN_BOTH = 11,
  CF_APPLY_EITHER = 12,
  CF_ACCEPT_EITHER = 13,
  CF_RUN_EITHER = 14,
  CF_ALL_OF = 15,
  CF_ANY_OF = 16,
  CF_TIMEOUT_VALUE = 17,
  CF_TIMEOUT_EXCEPTION = 18,
  CF_COMPLETE_ASYNC = 19,
  CF_RELAY = 21
};

struct cf_link {
  int32_t kind;
  int32_t async;
  int32_t pending;
  int32_t _pad;
  int64_t src;
  int64_t src2;
  int64_t target;
  int64_t fn;
  int64_t executor;
  int64_t value;
  int64_t timeout_ms;
  cf_race *race;
};

/* Layout mirror of the runtime's jc_frame: env first, then prev/pc. */
typedef struct cf_jframe {
  jmp_buf env;
  void *prev;
  int32_t pc;
} cf_jframe;

static int is_delayed_obj(int64_t o) {
  if (o == 0) return 0;
  jc_class *k = jc_class_of(o);
  return k != NULL &&
         strcmp(k->name, "java/util/concurrent/CompletableFuture$DelayedExecutor") == 0;
}

static jc_delayed_exec *delayed_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_delayed_exec *d = *(jc_delayed_exec **)((char *)(intptr_t)o + 8);
  if (d == NULL) jc_throw_null();
  return d;
}

static int is_internal_exec_obj(int64_t o) {
  if (o == 0) return 0;
  for (jc_class *k = jc_class_of(o); k != NULL; k = k->super) {
    if (strcmp(k->name, "java/util/concurrent/ThreadPoolExecutor") == 0 ||
        strcmp(k->name, "java/util/concurrent/ScheduledThreadPoolExecutor") == 0) {
      return 1;
    }
  }
  return 0;
}

static void cf_sleep_ms(int64_t ms) {
  if (ms <= 0) { sched_yield(); return; }
  struct timespec req;
  req.tv_sec = (time_t)(ms / 1000);
  req.tv_nsec = (long)((ms % 1000) * 1000000L);
  while (nanosleep(&req, &req) != 0) {}
}

static void *delayed_runner(void *arg) {
  delayed_arg *a = (delayed_arg *)arg;
  cf_jframe *fr = (cf_jframe *)jc_frame_push();
  jc_frame_arm();
  if (setjmp(fr->env) != 0) {
    (void)jc_take_pending();
    free(fr);
    return NULL;
  }
  cf_sleep_ms(a->delay_ms);
  if (a->base != 0) {
    jc_exec_execute(a->base, a->runnable);
  } else {
    void *fn = jc_itab_lookup(jc_class_of(a->runnable),
                              jc_class_for_name("java/lang/Runnable"),
                              "run", "()V");
    ((void (*)(int64_t))fn)(a->runnable);
  }
  jc_frame_pop();
  return NULL;
}

static void delayed_execute_o(int64_t o, int64_t runnable) {
  if (runnable == 0) jc_throw_null();
  jc_delayed_exec *d = delayed_of(o);
  delayed_arg *a = (delayed_arg *)GC_MALLOC(sizeof(delayed_arg));
  a->delay_ms = d->delay_ms;
  a->base = d->base;
  a->runnable = runnable;
  pthread_t t;
  if (spawn(&t, delayed_runner, a) == 0) detach(t);
}

static cf_link *cf_link_new(int32_t kind, int64_t target, int32_t pending) {
  cf_link *l = (cf_link *)GC_MALLOC(sizeof(cf_link));
  memset(l, 0, sizeof *l);
  l->kind = kind;
  l->target = target;
  l->pending = pending;
  return l;
}

static cf_race *cf_new_race(void) {
  cf_race *r = (cf_race *)GC_MALLOC(sizeof(cf_race));
  memset(r, 0, sizeof *r);
  pthread_mutex_init(&r->mu, NULL);
  return r;
}

static int32_t cf_race_claim(cf_race *r) {
  if (r == NULL) return 1;
  pthread_mutex_lock(&r->mu);
  int32_t ok = !r->claimed;
  r->claimed = 1;
  pthread_mutex_unlock(&r->mu);
  return ok;
}

static int32_t cf_future_terminal(jc_future *f) {
  pthread_mutex_lock(&f->mu);
  int32_t t = f->done || f->cancelled;
  pthread_mutex_unlock(&f->mu);
  return t;
}

static int32_t cf_target_terminal(int64_t o) {
  return cf_future_terminal(future_of(o));
}

static void cf_wait_future(jc_future *f, int64_t *result, int32_t *failed,
                           int64_t *error) {
  pthread_mutex_lock(&f->mu);
  while (!f->done && !f->cancelled) jc_cond_wait(&f->cv, &f->mu);
  int64_t res = f->result;
  int32_t fail = f->failed;
  int32_t cancel = f->cancelled;
  int64_t err = f->error;
  pthread_mutex_unlock(&f->mu);
  if (cancel && err == 0)
    err = cf_new_exception("java/util/concurrent/CancellationException", 0);
  if (cancel) fail = 1;
  *result = res;
  *failed = fail;
  *error = err;
}

static int64_t cf_supplier_get(int64_t fn) {
  void *f = jc_itab_lookup(jc_class_of(fn),
                           jc_class_for_name("java/util/function/Supplier"),
                           "get", "()Ljava/lang/Object;");
  return ((int64_t (*)(int64_t))f)(fn);
}

static void cf_consumer_accept(int64_t fn, int64_t v) {
  void *f = jc_itab_lookup(jc_class_of(fn),
                           jc_class_for_name("java/util/function/Consumer"),
                           "accept", "(Ljava/lang/Object;)V");
  ((void (*)(int64_t, int64_t))f)(fn, v);
}

static void cf_biconsumer_accept(int64_t fn, int64_t a, int64_t b) {
  void *f = jc_itab_lookup(jc_class_of(fn),
                           jc_class_for_name("java/util/function/BiConsumer"),
                           "accept", "(Ljava/lang/Object;Ljava/lang/Object;)V");
  ((void (*)(int64_t, int64_t, int64_t))f)(fn, a, b);
}

static void cf_runnable_run(int64_t fn) {
  void *f = jc_itab_lookup(jc_class_of(fn),
                           jc_class_for_name("java/lang/Runnable"),
                           "run", "()V");
  ((void (*)(int64_t))f)(fn);
}

static int64_t cf_new_task(cf_link *l) {
  jc_class *k = jc_class_for_name("jc/CfTask");
  if (k == NULL) k = jc_class_for_name("java/util/concurrent/CompletableFuture");
  jc_object *o = (jc_object *)jc_alloc(k);
  cf_task *t = (cf_task *)GC_MALLOC(sizeof(cf_task));
  t->link = l;
  *(cf_task **)((char *)o + 8) = t;
  return (int64_t)(intptr_t)o;
}

static void cf_run_link(cf_link *l);
static void cf_execute_link(cf_link *l);
static void cf_trigger_link(cf_link *l);
static void cf_add_source(cf_link *l, int64_t src);

static int cf_direct_async_kind(int32_t kind) {
  return kind == CF_SUPPLY || kind == CF_RUN_ASYNC || kind == CF_COMPLETE_ASYNC;
}

static void cf_dispatch_executor(int64_t executor, cf_link *l) {
  if (executor == 0) jc_throw_null();
  cf_jframe *fr = (cf_jframe *)jc_frame_push();
  jc_frame_arm();
  if (setjmp(fr->env) != 0) {
    int64_t err = jc_take_pending();
    free(fr);
    if (cf_direct_async_kind(l->kind)) jc_throw(err);
    complete_future_err(future_of(l->target), cf_encode_throwable(err));
    return;
  }
  jc_exec_execute(executor, cf_new_task(l));
  jc_frame_pop();
}

static void cf_execute_link(cf_link *l) {
  if (cf_target_terminal(l->target)) return;
  jc_future *target = future_of(l->target);
  cf_jframe *fr = (cf_jframe *)jc_frame_push();
  jc_frame_arm();
  if (setjmp(fr->env) != 0) {
    int64_t err = cf_encode_throwable(jc_take_pending());
    free(fr);
    complete_future_err(target, err);
    return;
  }
  cf_run_link(l);
  jc_frame_pop();
}

void jc_cf_task_run(int64_t obj) {
  if (obj == 0) return;
  cf_task *t = *(cf_task **)((char *)(intptr_t)obj + 8);
  if (t == NULL || t->link == NULL) return;
  cf_link *l = t->link;
  t->link = NULL;
  cf_execute_link(l);
}

static void *cf_async_thread(void *arg) {
  cf_execute_link((cf_link *)arg);
  return NULL;
}

static void cf_trigger_link(cf_link *l) {
  if (l->race != NULL && !cf_race_claim(l->race)) return;
  if (cf_target_terminal(l->target)) return;
  if (l->async && l->executor != 0) {
    cf_dispatch_executor(l->executor, l);
    return;
  }
  if (l->async) {
    pthread_t t;
    if (spawn(&t, cf_async_thread, l) == 0) detach(t);
    return;
  }
  cf_execute_link(l);
}

static void cf_source_ready(cf_link *l) {
  if (l == NULL) return;
  int32_t left = __atomic_sub_fetch(&l->pending, 1, __ATOMIC_ACQ_REL);
  if (left == 0) cf_trigger_link(l);
}

static void cf_trigger_waiters(cf_wait *ws) {
  while (ws != NULL) {
    cf_wait *next = ws->next;
    cf_link *l = ws->link;
    cf_source_ready(l);
    ws = next;
  }
}

static void cf_add_source(cf_link *l, int64_t src) {
  jc_future *f = future_of(src);
  pthread_mutex_lock(&f->mu);
  if (!f->done && !f->cancelled) {
    cf_wait *w = (cf_wait *)GC_MALLOC(sizeof(cf_wait));
    w->link = l;
    w->next = f->waiters;
    f->waiters = w;
    pthread_mutex_unlock(&f->mu);
    return;
  }
  pthread_mutex_unlock(&f->mu);
  cf_source_ready(l);
}

static void cf_run_link(cf_link *l) {
  if (cf_target_terminal(l->target)) return;
  jc_future *target = future_of(l->target);
  int64_t res = 0;
  int32_t failed = 0;
  int64_t err = 0;
  switch (l->kind) {
    case CF_SUPPLY:
      complete_future(target, cf_supplier_get(l->fn));
      return;
    case CF_RUN_ASYNC:
      cf_runnable_run(l->fn);
      complete_future(target, 0);
      return;
    case CF_COMPLETE_ASYNC:
      complete_future(target, cf_supplier_get(l->fn));
      return;
    case CF_APPLY: {
      cf_wait_future(future_of(l->src), &res, &failed, &err);
      if (failed) { cf_complete_source_failure(target, err); return; }
      complete_future(target, call_function1(l->fn, res));
      return;
    }
    case CF_ACCEPT: {
      cf_wait_future(future_of(l->src), &res, &failed, &err);
      if (failed) { cf_complete_source_failure(target, err); return; }
      cf_consumer_accept(l->fn, res);
      complete_future(target, 0);
      return;
    }
    case CF_RUN: {
      cf_wait_future(future_of(l->src), &res, &failed, &err);
      if (failed) { cf_complete_source_failure(target, err); return; }
      cf_runnable_run(l->fn);
      complete_future(target, 0);
      return;
    }
    case CF_EXCEPTIONALLY: {
      cf_wait_future(future_of(l->src), &res, &failed, &err);
      if (failed) {
        complete_future(target, call_function1(l->fn, err));
      } else {
        complete_future(target, res);
      }
      return;
    }
    case CF_HANDLE: {
      cf_wait_future(future_of(l->src), &res, &failed, &err);
      int64_t r = failed
        ? call_bifunction(l->fn, 0, err)
        : call_bifunction(l->fn, res, 0);
      complete_future(target, r);
      return;
    }
    case CF_WHEN_COMPLETE: {
      cf_wait_future(future_of(l->src), &res, &failed, &err);
      cf_biconsumer_accept(l->fn, failed ? 0 : res,
        failed ? err : 0);
      if (failed) cf_complete_source_failure(target, err);
      else complete_future(target, res);
      return;
    }
    case CF_COMPOSE: {
      cf_wait_future(future_of(l->src), &res, &failed, &err);
      if (failed) { cf_complete_source_failure(target, err); return; }
      int64_t inner = call_function1(l->fn, res);
      if (inner == 0) jc_throw_null();
      cf_link *relay = cf_link_new(CF_RELAY, l->target, 1);
      relay->src = inner;
      cf_add_source(relay, inner);
      return;
    }
    case CF_COMBINE: {
      int64_t res2 = 0; int32_t failed2 = 0; int64_t err2 = 0;
      cf_wait_future(future_of(l->src), &res, &failed, &err);
      cf_wait_future(future_of(l->src2), &res2, &failed2, &err2);
      if (failed || failed2) {
        cf_complete_source_failure(target, failed ? err : err2);
        return;
      }
      complete_future(target, call_bifunction(l->fn, res, res2));
      return;
    }
    case CF_ACCEPT_BOTH: {
      int64_t res2 = 0; int32_t failed2 = 0; int64_t err2 = 0;
      cf_wait_future(future_of(l->src), &res, &failed, &err);
      cf_wait_future(future_of(l->src2), &res2, &failed2, &err2);
      if (failed || failed2) {
        cf_complete_source_failure(target, failed ? err : err2);
        return;
      }
      cf_biconsumer_accept(l->fn, res, res2);
      complete_future(target, 0);
      return;
    }
    case CF_RUN_BOTH: {
      int64_t res2 = 0; int32_t failed2 = 0; int64_t err2 = 0;
      cf_wait_future(future_of(l->src), &res, &failed, &err);
      cf_wait_future(future_of(l->src2), &res2, &failed2, &err2);
      if (failed || failed2) {
        cf_complete_source_failure(target, failed ? err : err2);
        return;
      }
      cf_runnable_run(l->fn);
      complete_future(target, 0);
      return;
    }
    case CF_APPLY_EITHER: {
      cf_wait_future(future_of(l->src), &res, &failed, &err);
      if (failed) { cf_complete_source_failure(target, err); return; }
      complete_future(target, call_function1(l->fn, res));
      return;
    }
    case CF_ACCEPT_EITHER: {
      cf_wait_future(future_of(l->src), &res, &failed, &err);
      if (failed) { cf_complete_source_failure(target, err); return; }
      cf_consumer_accept(l->fn, res);
      complete_future(target, 0);
      return;
    }
    case CF_RUN_EITHER: {
      cf_wait_future(future_of(l->src), &res, &failed, &err);
      if (failed) { cf_complete_source_failure(target, err); return; }
      cf_runnable_run(l->fn);
      complete_future(target, 0);
      return;
    }
    case CF_ALL_OF: {
      jc_array *a = (jc_array *)(intptr_t)l->src;
      int32_t any_failed = 0;
      int64_t first_err = 0;
      for (int32_t i = 0; i < a->length; i++) {
        int64_t obj = *(int64_t *)(a->data + (size_t)i * (size_t)a->elem_size);
        int64_t r = 0; int32_t f = 0; int64_t e = 0;
        cf_wait_future(future_of(obj), &r, &f, &e);
        if (f && !any_failed) { any_failed = 1; first_err = e; }
      }
      if (any_failed) cf_complete_source_failure(target, first_err);
      else complete_future(target, 0);
      return;
    }
    case CF_ANY_OF: {
      cf_wait_future(future_of(l->src), &res, &failed, &err);
      if (failed) cf_complete_source_failure(target, err);
      else complete_future(target, res);
      return;
    }
    case CF_RELAY: {
      cf_wait_future(future_of(l->src), &res, &failed, &err);
      if (failed) cf_complete_source_failure(target, err);
      else complete_future(target, res);
      return;
    }
    default:
      return;
  }
}

static void *cf_thread(void *arg) {
  cf_link *l = (cf_link *)arg;
  jc_future *target = future_of(l->target);
  cf_jframe *fr = (cf_jframe *)jc_frame_push();
  jc_frame_arm();
  if (setjmp(fr->env) != 0) {
    int64_t err = jc_take_pending();
    free(fr);
    complete_future_err(target, err);
    return NULL;
  }
  if (cf_future_terminal(target)) {
    jc_frame_pop();
    return NULL;
  }
  cf_sleep_ms(l->timeout_ms);
  if (cf_future_terminal(target)) {
    jc_frame_pop();
    return NULL;
  }
  if (l->kind == CF_TIMEOUT_VALUE) {
    complete_future(target, l->value);
  } else {
    complete_future_err(target, cf_new_exception("java/util/concurrent/TimeoutException", 0));
  }
  jc_frame_pop();
  return NULL;
}

static void cf_spawn_timeout(cf_link *l) {
  pthread_t t;
  if (spawn(&t, cf_thread, l) == 0) detach(t);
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

static void cf_require_executor(int64_t executor, int32_t explicit_exec) {
  if (explicit_exec && executor == 0) jc_throw_null();
}

int64_t jc_cf_supply_async(int64_t supplier, int64_t executor, int32_t explicit_exec) {
  if (supplier == 0) jc_throw_null();
  cf_require_executor(executor, explicit_exec);
  int64_t target = new_cf();
  cf_link *l = cf_link_new(CF_SUPPLY, target, 0);
  l->fn = supplier;
  l->async = 1;
  l->executor = executor;
  cf_trigger_link(l);
  return target;
}

int64_t jc_cf_run_async(int64_t runnable, int64_t executor, int32_t explicit_exec) {
  if (runnable == 0) jc_throw_null();
  cf_require_executor(executor, explicit_exec);
  int64_t target = new_cf();
  cf_link *l = cf_link_new(CF_RUN_ASYNC, target, 0);
  l->fn = runnable;
  l->async = 1;
  l->executor = executor;
  cf_trigger_link(l);
  return target;
}

int64_t jc_cf_completed(int64_t value) {
  int64_t o = new_cf();
  complete_future(future_of(o), value);
  return o;
}

int64_t jc_cf_failed(int64_t err) {
  if (err == 0) jc_throw_null();
  int64_t o = new_cf();
  complete_future_err(future_of(o), err);
  return o;
}

int32_t jc_cf_complete(int64_t o, int64_t value) {
  return finish_future(future_of(o), 0, value, 0);
}

int32_t jc_cf_completeExceptionally(int64_t o, int64_t err) {
  if (err == 0) jc_throw_null();
  return finish_future(future_of(o), 1, 0, err);
}

int64_t jc_cf_complete_async(int64_t o, int64_t supplier, int64_t executor,
                             int32_t explicit_exec) {
  if (supplier == 0) jc_throw_null();
  cf_require_executor(executor, explicit_exec);
  if (cf_target_terminal(o)) return o;
  cf_link *l = cf_link_new(CF_COMPLETE_ASYNC, o, 0);
  l->fn = supplier;
  l->async = 1;
  l->executor = executor;
  cf_trigger_link(l);
  return o;
}

int64_t jc_cf_join(int64_t o) {
  return future_result(future_of(o), "java/util/concurrent/CompletionException");
}

int64_t jc_cf_get(int64_t o) {
  return future_result(future_of(o), "java/util/concurrent/ExecutionException");
}

int64_t jc_cf_getNow(int64_t o, int64_t absent) {
  jc_future *f = future_of(o);
  if (!cf_future_terminal(f)) return absent;
  return future_result(f, "java/util/concurrent/CompletionException");
}

int32_t jc_cf_isDone(int64_t o) { return jc_future_isDone(o); }
int32_t jc_cf_completedExceptionally(int64_t o) { return jc_future_completedExceptionally(o); }
int32_t jc_cf_isCancelled(int64_t o) { return jc_future_isCancelled(o); }
int32_t jc_cf_cancel(int64_t o, int32_t interrupt) {
  (void)interrupt;
  jc_future *f = future_of(o);
  pthread_mutex_lock(&f->mu);
  if (f->cancelled) { pthread_mutex_unlock(&f->mu); return 1; }
  if (f->done) { pthread_mutex_unlock(&f->mu); return 0; }
  pthread_mutex_unlock(&f->mu);
  int64_t ex = cf_new_exception("java/util/concurrent/CancellationException", 0);
  return finish_future(f, 1, 0, ex);
}

static void cf_force_future(jc_future *f, int32_t failed, int32_t cancelled,
                            int64_t result, int64_t error) {
  cf_wait *ws;
  pthread_mutex_lock(&f->mu);
  f->result = result;
  f->error = error;
  f->failed = failed ? 1 : 0;
  f->cancelled = cancelled ? 1 : 0;
  f->done = 1;
  ws = f->waiters;
  f->waiters = NULL;
  jc_cond_broadcast(&f->cv);
  pthread_mutex_unlock(&f->mu);
  cf_trigger_waiters(ws);
}

void jc_cf_obtrudeValue(int64_t o, int64_t value) {
  cf_force_future(future_of(o), 0, 0, value, 0);
}

void jc_cf_obtrudeException(int64_t o, int64_t err) {
  if (err == 0) jc_throw_null();
  cf_force_future(future_of(o), 1, cf_is_cancel_error(err), 0, err);
}

int64_t jc_cf_copy(int64_t o) {
  if (o == 0) jc_throw_null();
  int64_t target = new_cf();
  cf_link *l = cf_link_new(CF_RELAY, target, 1);
  l->src = o;
  cf_add_source(l, o);
  return target;
}

int64_t jc_cf_completeOnTimeout(int64_t o, int64_t value, int64_t timeout,
                                int64_t unit) {
  if (o == 0 || unit == 0) jc_throw_null();
  if (cf_target_terminal(o)) return o;
  int64_t ms = jc_timeunit_toMillis(unit, timeout);
  if (ms < 0) ms = 0;
  cf_link *l = cf_link_new(CF_TIMEOUT_VALUE, o, 0);
  l->value = value;
  l->timeout_ms = ms;
  cf_spawn_timeout(l);
  return o;
}

int64_t jc_cf_orTimeout(int64_t o, int64_t timeout, int64_t unit) {
  if (o == 0 || unit == 0) jc_throw_null();
  if (cf_target_terminal(o)) return o;
  int64_t ms = jc_timeunit_toMillis(unit, timeout);
  if (ms < 0) ms = 0;
  cf_link *l = cf_link_new(CF_TIMEOUT_EXCEPTION, o, 0);
  l->timeout_ms = ms;
  cf_spawn_timeout(l);
  return o;
}

int64_t jc_cf_delayed_executor(int64_t delay, int64_t unit, int64_t base) {
  if (unit == 0) jc_throw_null();
  int64_t ms = jc_timeunit_toMillis(unit, delay);
  if (ms < 0) ms = 0;
  if (delay > 0 && ms == 0) ms = 1;
  jc_class *k = jc_class_for_name("java/util/concurrent/CompletableFuture$DelayedExecutor");
  if (k == NULL) k = jc_class_for_name("java/util/concurrent/CompletableFuture");
  jc_object *o = (jc_object *)jc_alloc(k);
  jc_delayed_exec *d = (jc_delayed_exec *)GC_MALLOC(sizeof(jc_delayed_exec));
  d->delay_ms = ms;
  d->base = base;
  *(jc_delayed_exec **)((char *)o + 8) = d;
  return (int64_t)(intptr_t)o;
}

static int64_t cf_unary(int64_t src, int64_t fn, int32_t kind, int32_t async,
                        int64_t executor, int32_t explicit_exec) {
  if (src == 0 || fn == 0) jc_throw_null();
  cf_require_executor(executor, explicit_exec);
  int64_t target = new_cf();
  cf_link *l = cf_link_new(kind, target, 1);
  l->src = src;
  l->fn = fn;
  l->async = async;
  l->executor = executor;
  cf_add_source(l, src);
  return target;
}

static int64_t cf_binary(int64_t src, int64_t other, int64_t fn, int32_t kind,
                         int32_t async, int64_t executor, int32_t explicit_exec) {
  if (src == 0 || other == 0 || fn == 0) jc_throw_null();
  cf_require_executor(executor, explicit_exec);
  int64_t target = new_cf();
  cf_link *l = cf_link_new(kind, target, 2);
  l->src = src;
  l->src2 = other;
  l->fn = fn;
  l->async = async;
  l->executor = executor;
  cf_add_source(l, src);
  cf_add_source(l, other);
  return target;
}

static int64_t cf_either(int64_t src, int64_t other, int64_t fn, int32_t kind,
                         int32_t async, int64_t executor, int32_t explicit_exec) {
  if (src == 0 || other == 0 || fn == 0) jc_throw_null();
  cf_require_executor(executor, explicit_exec);
  int64_t target = new_cf();
  cf_race *race = cf_new_race();
  cf_link *l1 = cf_link_new(kind, target, 1);
  l1->src = src;
  l1->fn = fn;
  l1->async = async;
  l1->executor = executor;
  l1->race = race;
  cf_link *l2 = cf_link_new(kind, target, 1);
  l2->src = other;
  l2->fn = fn;
  l2->async = async;
  l2->executor = executor;
  l2->race = race;
  cf_add_source(l1, src);
  cf_add_source(l2, other);
  return target;
}

int64_t jc_cf_thenApply(int64_t src, int64_t fn) {
  return cf_unary(src, fn, CF_APPLY, 0, 0, 0);
}
int64_t jc_cf_thenApply_async(int64_t src, int64_t fn, int64_t executor,
                              int32_t explicit_exec) {
  return cf_unary(src, fn, CF_APPLY, 1, executor, explicit_exec);
}
int64_t jc_cf_thenAccept(int64_t src, int64_t cons) {
  return cf_unary(src, cons, CF_ACCEPT, 0, 0, 0);
}
int64_t jc_cf_thenAccept_async(int64_t src, int64_t cons, int64_t executor,
                               int32_t explicit_exec) {
  return cf_unary(src, cons, CF_ACCEPT, 1, executor, explicit_exec);
}
int64_t jc_cf_thenRun(int64_t src, int64_t runnable) {
  return cf_unary(src, runnable, CF_RUN, 0, 0, 0);
}
int64_t jc_cf_thenRun_async(int64_t src, int64_t runnable, int64_t executor,
                            int32_t explicit_exec) {
  return cf_unary(src, runnable, CF_RUN, 1, executor, explicit_exec);
}
int64_t jc_cf_thenCompose(int64_t src, int64_t fn) {
  return cf_unary(src, fn, CF_COMPOSE, 0, 0, 0);
}
int64_t jc_cf_thenCompose_async(int64_t src, int64_t fn, int64_t executor,
                                int32_t explicit_exec) {
  return cf_unary(src, fn, CF_COMPOSE, 1, executor, explicit_exec);
}
int64_t jc_cf_exceptionally(int64_t src, int64_t fn) {
  return cf_unary(src, fn, CF_EXCEPTIONALLY, 0, 0, 0);
}
int64_t jc_cf_exceptionally_async(int64_t src, int64_t fn, int64_t executor,
                                  int32_t explicit_exec) {
  return cf_unary(src, fn, CF_EXCEPTIONALLY, 1, executor, explicit_exec);
}
int64_t jc_cf_handle(int64_t src, int64_t fn) {
  return cf_unary(src, fn, CF_HANDLE, 0, 0, 0);
}
int64_t jc_cf_handle_async(int64_t src, int64_t fn, int64_t executor,
                           int32_t explicit_exec) {
  return cf_unary(src, fn, CF_HANDLE, 1, executor, explicit_exec);
}
int64_t jc_cf_whenComplete(int64_t src, int64_t fn) {
  return cf_unary(src, fn, CF_WHEN_COMPLETE, 0, 0, 0);
}
int64_t jc_cf_whenComplete_async(int64_t src, int64_t fn, int64_t executor,
                                 int32_t explicit_exec) {
  return cf_unary(src, fn, CF_WHEN_COMPLETE, 1, executor, explicit_exec);
}

int64_t jc_cf_thenCombine(int64_t src, int64_t other, int64_t fn) {
  return cf_binary(src, other, fn, CF_COMBINE, 0, 0, 0);
}
int64_t jc_cf_thenCombine_async(int64_t src, int64_t other, int64_t fn,
                                int64_t executor, int32_t explicit_exec) {
  return cf_binary(src, other, fn, CF_COMBINE, 1, executor, explicit_exec);
}
int64_t jc_cf_thenAcceptBoth(int64_t src, int64_t other, int64_t fn) {
  return cf_binary(src, other, fn, CF_ACCEPT_BOTH, 0, 0, 0);
}
int64_t jc_cf_thenAcceptBoth_async(int64_t src, int64_t other, int64_t fn,
                                   int64_t executor, int32_t explicit_exec) {
  return cf_binary(src, other, fn, CF_ACCEPT_BOTH, 1, executor, explicit_exec);
}
int64_t jc_cf_runAfterBoth(int64_t src, int64_t other, int64_t runnable) {
  return cf_binary(src, other, runnable, CF_RUN_BOTH, 0, 0, 0);
}
int64_t jc_cf_runAfterBoth_async(int64_t src, int64_t other, int64_t runnable,
                                 int64_t executor, int32_t explicit_exec) {
  return cf_binary(src, other, runnable, CF_RUN_BOTH, 1, executor, explicit_exec);
}
int64_t jc_cf_applyToEither(int64_t src, int64_t other, int64_t fn) {
  return cf_either(src, other, fn, CF_APPLY_EITHER, 0, 0, 0);
}
int64_t jc_cf_applyToEither_async(int64_t src, int64_t other, int64_t fn,
                                  int64_t executor, int32_t explicit_exec) {
  return cf_either(src, other, fn, CF_APPLY_EITHER, 1, executor, explicit_exec);
}
int64_t jc_cf_acceptEither(int64_t src, int64_t other, int64_t fn) {
  return cf_either(src, other, fn, CF_ACCEPT_EITHER, 0, 0, 0);
}
int64_t jc_cf_acceptEither_async(int64_t src, int64_t other, int64_t fn,
                                 int64_t executor, int32_t explicit_exec) {
  return cf_either(src, other, fn, CF_ACCEPT_EITHER, 1, executor, explicit_exec);
}
int64_t jc_cf_runAfterEither(int64_t src, int64_t other, int64_t runnable) {
  return cf_either(src, other, runnable, CF_RUN_EITHER, 0, 0, 0);
}
int64_t jc_cf_runAfterEither_async(int64_t src, int64_t other, int64_t runnable,
                                   int64_t executor, int32_t explicit_exec) {
  return cf_either(src, other, runnable, CF_RUN_EITHER, 1, executor, explicit_exec);
}

int64_t jc_cf_allOf(int64_t arr) {
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  for (int32_t i = 0; i < a->length; i++) {
    int64_t obj = *(int64_t *)(a->data + (size_t)i * (size_t)a->elem_size);
    if (obj == 0) jc_throw_null();
    (void)future_of(obj);
  }
  int64_t target = new_cf();
  if (a->length == 0) {
    complete_future(future_of(target), 0);
    return target;
  }
  cf_link *l = cf_link_new(CF_ALL_OF, target, a->length);
  l->src = arr;
  for (int32_t i = 0; i < a->length; i++) {
    int64_t obj = *(int64_t *)(a->data + (size_t)i * (size_t)a->elem_size);
    cf_add_source(l, obj);
  }
  return target;
}

int64_t jc_cf_anyOf(int64_t arr) {
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  for (int32_t i = 0; i < a->length; i++) {
    int64_t obj = *(int64_t *)(a->data + (size_t)i * (size_t)a->elem_size);
    if (obj == 0) jc_throw_null();
    (void)future_of(obj);
  }
  int64_t target = new_cf();
  if (a->length == 0) return target;
  cf_race *race = cf_new_race();
  for (int32_t i = 0; i < a->length; i++) {
    int64_t obj = *(int64_t *)(a->data + (size_t)i * (size_t)a->elem_size);
    cf_link *l = cf_link_new(CF_ANY_OF, target, 1);
    l->src = obj;
    l->race = race;
    cf_add_source(l, obj);
  }
  return target;
}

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

static const char *lock_class_name(int64_t o) {
  if (o == 0) return "";
  jc_class *k = jc_class_of(o);
  return k != NULL ? k->name : "";
}

int64_t jc_rwlock_readLock(int64_t o) {
  if (strcmp(lock_class_name(o), "jc/StampedLockReadWriteLock") == 0)
    return jc_stampedlock_asReadLock(*(int64_t *)((char *)(intptr_t)o + 8));
  return rw_lock_obj(o, 0);
}
int64_t jc_rwlock_writeLock(int64_t o) {
  if (strcmp(lock_class_name(o), "jc/StampedLockReadWriteLock") == 0)
    return jc_stampedlock_asWriteLock(*(int64_t *)((char *)(intptr_t)o + 8));
  return rw_lock_obj(o, 1);
}

static int32_t is_rw_lock(int64_t o) {
  const char *n = lock_class_name(o);
  return strstr(n, "ReentrantReadWriteLock$ReadLock") != NULL ||
         strstr(n, "ReentrantReadWriteLock$WriteLock") != NULL;
}

static int32_t is_stamped_lock_view(int64_t o) {
  return jc_stampedlock_view_kind(o) >= 0;
}

void jc_lock_lock(int64_t o) {
  if (is_stamped_lock_view(o)) { jc_stampedlock_view_lock(o); return; }
  if (is_rw_lock(o)) {
    jc_lock_ref *ref = *(jc_lock_ref **)((char *)(intptr_t)o + 8);
    if (ref->kind == 0) pthread_rwlock_rdlock(&ref->rw->rw);
    else pthread_rwlock_wrlock(&ref->rw->rw);
    return;
  }
  jc_monitor_enter(o);
}

void jc_lock_unlock(int64_t o) {
  if (is_stamped_lock_view(o)) { jc_stampedlock_view_unlock(o); return; }
  if (is_rw_lock(o)) {
    jc_lock_ref *ref = *(jc_lock_ref **)((char *)(intptr_t)o + 8);
    pthread_rwlock_unlock(&ref->rw->rw);
    return;
  }
  jc_monitor_exit(o);
}

int32_t jc_lock_tryLock(int64_t o) {
  if (is_stamped_lock_view(o)) return jc_stampedlock_view_tryLock(o);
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
  while (s->permits <= 0) jc_cond_wait(&s->cv, &s->mu);
  s->permits--;
  pthread_mutex_unlock(&s->mu);
}

void jc_sem_acquire_n(int64_t o, int32_t n) {
  jc_sem *s = sem_of(o);
  pthread_mutex_lock(&s->mu);
  while (s->permits < n) jc_cond_wait(&s->cv, &s->mu);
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
    if (jc_cond_timedwait(&s->cv, &s->mu, &ts) != 0) break;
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
  jc_cond_signal(&s->cv);
  pthread_mutex_unlock(&s->mu);
}

void jc_sem_release_n(int64_t o, int32_t n) {
  jc_sem *s = sem_of(o);
  pthread_mutex_lock(&s->mu);
  s->permits += n;
  jc_cond_broadcast(&s->cv);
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
    jc_cond_broadcast(&b->cv);
    pthread_mutex_unlock(&b->mu);
    if (action != 0) {
      void *fn = jc_itab_lookup(jc_class_of(action), jc_class_for_name("java/lang/Runnable"),
                                "run", "()V");
      ((void (*)(int64_t))fn)(action);
    }
    return b->parties;
  }
  while (gen == b->generation) jc_cond_wait(&b->cv, &b->mu);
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
  jc_cond_broadcast(&b->cv);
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

static int32_t queue_is_ltq(int64_t o) {
  if (o == 0) return 0;
  const char *n = jc_class_of(o)->name;
  return strcmp(n, "java/util/concurrent/LinkedTransferQueue") == 0;
}
static int32_t queue_is_delay(int64_t o) {
  if (o == 0) return 0;
  const char *n = jc_class_of(o)->name;
  return strcmp(n, "java/util/concurrent/DelayQueue") == 0;
}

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
  if (queue_is_ltq(o)) { jc_ltq_put(o, v); return; }
  if (queue_is_delay(o)) { jc_delay_put(o, v); return; }
  jc_bq *q = bq_of(o);
  pthread_mutex_lock(&q->mu);
  if (bq_bounded(o, q)) {
    while (q->len == q->cap) jc_cond_wait(&q->notFull, &q->mu);
  }
  if (q->len == q->cap) bq_grow(q);
  q->slots[(q->head + q->len) % q->cap] = v;
  q->len++;
  jc_cond_signal(&q->notEmpty);
  pthread_mutex_unlock(&q->mu);
}

int32_t jc_bq_offer(int64_t o, int64_t v) {
  if (queue_is_ltq(o)) return jc_ltq_offer(o, v);
  if (queue_is_delay(o)) return jc_delay_offer(o, v);
  jc_bq *q = bq_of(o);
  pthread_mutex_lock(&q->mu);
  int32_t ok = 1;
  if (bq_bounded(o, q) && q->len == q->cap) {
    ok = 0;
  } else {
    if (q->len == q->cap) bq_grow(q);
    q->slots[(q->head + q->len) % q->cap] = v;
    q->len++;
    jc_cond_signal(&q->notEmpty);
  }
  pthread_mutex_unlock(&q->mu);
  return ok;
}

int32_t jc_bq_offer_timeout(int64_t o, int64_t v, int64_t timeout, int64_t unit) {
  if (queue_is_ltq(o)) return jc_ltq_offer_timeout(o, v, timeout, unit);
  if (queue_is_delay(o)) return jc_delay_offer_timeout(o, v, timeout, unit);
  int64_t millis = jc_timeunit_toMillis(unit, timeout);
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
    if (jc_cond_timedwait(&q->notFull, &q->mu, &ts) != 0) break;
  }
  if (!bq_bounded(o, q) || q->len < q->cap) {
    if (q->len == q->cap) bq_grow(q);
    q->slots[(q->head + q->len) % q->cap] = v;
    q->len++;
    jc_cond_signal(&q->notEmpty);
    ok = 1;
  }
  pthread_mutex_unlock(&q->mu);
  return ok;
}

int64_t jc_bq_take(int64_t o) {
  if (queue_is_ltq(o)) return jc_ltq_take(o);
  if (queue_is_delay(o)) return jc_delay_take(o);
  jc_bq *q = bq_of(o);
  pthread_mutex_lock(&q->mu);
  while (q->len == 0) jc_cond_wait(&q->notEmpty, &q->mu);
  int64_t v = q->slots[q->head];
  q->head = (q->head + 1) % q->cap;
  q->len--;
  jc_cond_signal(&q->notFull);
  pthread_mutex_unlock(&q->mu);
  return v;
}

int64_t jc_bq_poll_timeout(int64_t o, int64_t timeout, int64_t unit) {
  if (queue_is_ltq(o)) return jc_ltq_poll_timeout(o, timeout, unit);
  if (queue_is_delay(o)) return jc_delay_poll_timeout(o, timeout, unit);
  int64_t millis = jc_timeunit_toMillis(unit, timeout);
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
    if (jc_cond_timedwait(&q->notEmpty, &q->mu, &ts) != 0) break;
  }
  int64_t v = 0;
  if (q->len > 0) {
    v = q->slots[q->head];
    q->head = (q->head + 1) % q->cap;
    q->len--;
    jc_cond_signal(&q->notFull);
  }
  pthread_mutex_unlock(&q->mu);
  return v;
}

int64_t jc_bq_poll(int64_t o) {
  if (queue_is_ltq(o)) return jc_ltq_poll(o);
  if (queue_is_delay(o)) return jc_delay_poll(o);
  jc_bq *q = bq_of(o);
  pthread_mutex_lock(&q->mu);
  int64_t v = 0;
  if (q->len > 0) {
    v = q->slots[q->head];
    q->head = (q->head + 1) % q->cap;
    q->len--;
    jc_cond_signal(&q->notFull);
  }
  pthread_mutex_unlock(&q->mu);
  return v;
}

int64_t jc_bq_peek(int64_t o) {
  if (queue_is_ltq(o)) return jc_ltq_peek(o);
  if (queue_is_delay(o)) return jc_delay_peek(o);
  jc_bq *q = bq_of(o);
  pthread_mutex_lock(&q->mu);
  int64_t v = q->len > 0 ? q->slots[q->head] : 0;
  pthread_mutex_unlock(&q->mu);
  return v;
}

int32_t jc_bq_size(int64_t o) {
  if (queue_is_ltq(o)) return jc_ltq_size(o);
  if (queue_is_delay(o)) return jc_delay_size(o);
  jc_bq *q = bq_of(o); return q->len;
}

int32_t jc_bq_remaining(int64_t o) {
  if (queue_is_ltq(o)) return jc_ltq_remaining(o);
  if (queue_is_delay(o)) return jc_delay_remaining(o);
  jc_bq *q = bq_of(o);
  if (!bq_bounded(o, q)) return 0x7fffffff;
  return q->cap - q->len;
}

int32_t jc_bq_isEmpty(int64_t o) {
  if (queue_is_ltq(o)) return jc_ltq_isEmpty(o);
  if (queue_is_delay(o)) return jc_delay_isEmpty(o);
  jc_bq *q = bq_of(o); return q->len == 0;
}

void jc_bq_clear(int64_t o) {
  if (queue_is_ltq(o)) { jc_ltq_clear(o); return; }
  if (queue_is_delay(o)) { jc_delay_clear(o); return; }
  jc_bq *q = bq_of(o);
  pthread_mutex_lock(&q->mu);
  q->len = 0;
  q->head = 0;
  jc_cond_broadcast(&q->notFull);
  pthread_mutex_unlock(&q->mu);
}

int32_t jc_bq_contains(int64_t o, int64_t v) {
  if (queue_is_ltq(o)) return jc_ltq_contains(o, v);
  if (queue_is_delay(o)) return jc_delay_contains(o, v);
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
  if (queue_is_ltq(o)) return jc_ltq_remove(o, v);
  if (queue_is_delay(o)) return jc_delay_remove(o, v);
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
      jc_cond_signal(&q->notFull);
      break;
    }
  }
  pthread_mutex_unlock(&q->mu);
  return found;
}

int32_t jc_bq_drainTo(int64_t o, int64_t coll, int32_t max) {
  if (coll == 0) jc_throw_null();
  if (max <= 0) return 0;
  int32_t moved = 0;
  while (moved < max) {
    int64_t v = jc_bq_poll(o);
    if (v == 0) break;
    jc_coll_add(coll, v);
    moved++;
  }
  return moved;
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
  while (q->bound > 0 && q->len == q->cap) jc_cond_wait(&q->notFull, &q->mu);
  if (q->len == q->cap) dq_grow(q);
  if (first) {
    q->head = (q->head + q->cap - 1) % q->cap;
    q->slots[q->head] = v;
  } else {
    q->slots[(q->head + q->len) % q->cap] = v;
  }
  q->len++;
  jc_cond_signal(&q->notEmpty);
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
    jc_cond_signal(&q->notEmpty);
  }
  pthread_mutex_unlock(&q->mu);
  return ok;
}

static int64_t dq_take(int64_t o, int32_t first) {
  jc_dq *q = dq_of(o);
  pthread_mutex_lock(&q->mu);
  while (q->len == 0) jc_cond_wait(&q->notEmpty, &q->mu);
  int64_t v;
  if (first) {
    v = q->slots[q->head];
    q->head = (q->head + 1) % q->cap;
  } else {
    v = q->slots[(q->head + q->len - 1) % q->cap];
  }
  q->len--;
  jc_cond_signal(&q->notFull);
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
    jc_cond_signal(&q->notFull);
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
  jc_cond_broadcast(&q->notFull);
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
  jc_cond_signal(&q->notEmpty);
  pthread_mutex_unlock(&q->mu);
}

int64_t jc_pbq_take(int64_t o) {
  jc_pbq *q = pbq_of(o);
  pthread_mutex_lock(&q->mu);
  while (q->size == 0) jc_cond_wait(&q->notEmpty, &q->mu);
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
  while (q->full) jc_cond_wait(&q->cv, &q->mu);
  q->value = v;
  q->full = 1;
  jc_cond_broadcast(&q->cv);
  while (q->full) jc_cond_wait(&q->cv, &q->mu);
  pthread_mutex_unlock(&q->mu);
}

int64_t jc_sq_take(int64_t o) {
  jc_sq *q = sq_of(o);
  pthread_mutex_lock(&q->mu);
  q->waiters++;
  while (!q->full) jc_cond_wait(&q->cv, &q->mu);
  int64_t v = q->value;
  q->full = 0;
  q->waiters--;
  jc_cond_broadcast(&q->cv);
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
    jc_cond_broadcast(&q->cv);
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
    jc_cond_broadcast(&q->cv);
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

/* ======================================================== W2 concurrency */

/* ------------------------------------------------------------ Phaser */

typedef struct jc_phaser {
  int32_t parties;
  int32_t arrived;
  int32_t phase;
  int32_t terminated;
  int64_t parent;
  pthread_mutex_t mu;
  pthread_cond_t cv;
} jc_phaser;

static jc_phaser *phaser_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_phaser *p = *(jc_phaser **)((char *)(intptr_t)o + 8);
  if (p == NULL) jc_throw_null();
  return p;
}

void jc_phaser_init_parent(int64_t o, int64_t parent, int32_t parties) {
  if (o == 0) jc_throw_null();
  if (parties < 0) {
    jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"), "negative parties");
  }
  jc_phaser *p = (jc_phaser *)GC_MALLOC(sizeof(jc_phaser));
  memset(p, 0, sizeof *p);
  p->parties = parties;
  p->parent = parent;
  pthread_mutex_init(&p->mu, NULL);
  pthread_cond_init(&p->cv, NULL);
  *(jc_phaser **)((char *)(intptr_t)o + 8) = p;
  if (parent != 0 && parties != 0) jc_phaser_register(parent);
}

void jc_phaser_init(int64_t o, int32_t parties) { jc_phaser_init_parent(o, 0, parties); }

static int32_t phaser_arrive_locked(jc_phaser *p) {
  int32_t old = p->phase;
  if (p->terminated) return -1;
  p->arrived++;
  if (p->arrived >= p->parties) {
    if (p->parties == 0) {
      p->terminated = 1;
      p->phase++;
    } else {
      p->phase++;
      p->arrived = 0;
    }
    jc_cond_broadcast(&p->cv);
  }
  return old;
}

int32_t jc_phaser_register(int64_t o) {
  jc_phaser *p = phaser_of(o);
  pthread_mutex_lock(&p->mu);
  int32_t parentReg = 0;
  if (!p->terminated) {
    if (p->parties == 0) parentReg = 1;
    p->parties++;
  }
  int32_t phase = p->phase;
  int64_t parent = p->parent;
  pthread_mutex_unlock(&p->mu);
  if (parentReg && parent != 0) jc_phaser_register(parent);
  return phase;
}

int32_t jc_phaser_bulkRegister(int64_t o, int32_t parties) {
  if (parties < 0) {
    jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"), "negative parties");
  }
  jc_phaser *p = phaser_of(o);
  pthread_mutex_lock(&p->mu);
  int32_t parentReg = 0;
  if (!p->terminated && parties > 0) {
    if (p->parties == 0) parentReg = 1;
    p->parties += parties;
  }
  int32_t phase = p->phase;
  int64_t parent = p->parent;
  pthread_mutex_unlock(&p->mu);
  if (parentReg && parent != 0) jc_phaser_register(parent);
  return phase;
}

int32_t jc_phaser_arrive(int64_t o) {
  jc_phaser *p = phaser_of(o);
  pthread_mutex_lock(&p->mu);
  int32_t before = p->phase;
  int32_t r = phaser_arrive_locked(p);
  int32_t advanced = p->phase != before;
  int64_t parent = p->parent;
  pthread_mutex_unlock(&p->mu);
  if (advanced && parent != 0) jc_phaser_arrive(parent);
  return r;
}

int32_t jc_phaser_arriveAndDeregister(int64_t o) {
  jc_phaser *p = phaser_of(o);
  pthread_mutex_lock(&p->mu);
  int32_t old = p->phase;
  int32_t advanced = 0;
  int32_t parentDereg = 0;
  if (!p->terminated) {
    if (p->parties > 0) p->parties--;
    if (p->parties == 0) {
      p->arrived = 0;
      if (p->parent == 0) {
        p->terminated = 1;
        p->phase++;
        advanced = 1;
      } else {
        parentDereg = 1;
      }
      jc_cond_broadcast(&p->cv);
    } else if (p->arrived >= p->parties) {
      p->phase++;
      p->arrived = 0;
      advanced = 1;
      jc_cond_broadcast(&p->cv);
    }
  } else {
    old = -1;
  }
  int64_t parent = p->parent;
  pthread_mutex_unlock(&p->mu);
  if (parent != 0) {
    if (advanced) jc_phaser_arrive(parent);
    if (parentDereg) jc_phaser_arriveAndDeregister(parent);
  }
  return old;
}

int32_t jc_phaser_awaitAdvance(int64_t o, int32_t phase) {
  jc_phaser *p = phaser_of(o);
  pthread_mutex_lock(&p->mu);
  while (!p->terminated && p->phase == phase) jc_cond_wait(&p->cv, &p->mu);
  int32_t r = p->terminated ? -1 : p->phase;
  pthread_mutex_unlock(&p->mu);
  return r;
}

int32_t jc_phaser_awaitAdvanceInterruptibly(int64_t o, int32_t phase) {
  return jc_phaser_awaitAdvance(o, phase);
}

int32_t jc_phaser_awaitAdvanceInterruptibly_timeout(int64_t o, int32_t phase,
                                                     int64_t timeout, int64_t unit) {
  jc_phaser *p = phaser_of(o);
  int64_t millis = jc_timeunit_toMillis(unit, timeout);
  struct timespec ts;
  clock_gettime(CLOCK_REALTIME, &ts);
  ts.tv_sec += (time_t)(millis / 1000);
  ts.tv_nsec += (long)((millis % 1000) * 1000000L);
  if (ts.tv_nsec >= 1000000000L) { ts.tv_sec++; ts.tv_nsec -= 1000000000L; }
  pthread_mutex_lock(&p->mu);
  int32_t timedout = 0;
  while (!p->terminated && p->phase == phase) {
    if (jc_cond_timedwait(&p->cv, &p->mu, &ts) != 0) { timedout = 1; break; }
  }
  int32_t still_waiting = timedout && !p->terminated && p->phase == phase;
  int32_t r = p->terminated ? -1 : p->phase;
  pthread_mutex_unlock(&p->mu);
  if (still_waiting) {
    jc_class *k = jc_class_for_name("java/util/concurrent/TimeoutException");
    if (k == NULL) k = jc_class_for_name("java/lang/RuntimeException");
    jc_throw_class(k, "awaitAdvance timed out");
  }
  return r;
}

int32_t jc_phaser_arriveAndAwaitAdvance(int64_t o) {
  jc_phaser *p = phaser_of(o);
  pthread_mutex_lock(&p->mu);
  int32_t old = p->phase;
  if (p->terminated) {
    pthread_mutex_unlock(&p->mu);
    return -1;
  }
  phaser_arrive_locked(p);
  int32_t advanced = p->phase != old;
  int64_t parent = p->parent;
  pthread_mutex_unlock(&p->mu);
  if (advanced && parent != 0) jc_phaser_arrive(parent);
  return jc_phaser_awaitAdvance(o, old);
}

int32_t jc_phaser_getPhase(int64_t o) { return phaser_of(o)->phase; }
int32_t jc_phaser_getRegisteredParties(int64_t o) { return phaser_of(o)->parties; }
int32_t jc_phaser_getArrivedParties(int64_t o) { return phaser_of(o)->arrived; }
int32_t jc_phaser_getUnarrivedParties(int64_t o) {
  jc_phaser *p = phaser_of(o);
  int32_t n = p->parties - p->arrived;
  return n < 0 ? 0 : n;
}

void jc_phaser_forceTermination(int64_t o) {
  jc_phaser *p = phaser_of(o);
  pthread_mutex_lock(&p->mu);
  p->terminated = 1;
  jc_cond_broadcast(&p->cv);
  pthread_mutex_unlock(&p->mu);
}

int32_t jc_phaser_isTerminated(int64_t o) { return phaser_of(o)->terminated; }
int64_t jc_phaser_getParent(int64_t o) { return phaser_of(o)->parent; }

int64_t jc_phaser_toString(int64_t o) {
  jc_phaser *p = phaser_of(o);
  char buf[160];
  snprintf(buf, sizeof buf, "Phaser[phase=%d parties=%d arrived=%d terminated=%s]",
           p->phase, p->parties, p->arrived, p->terminated ? "true" : "false");
  return jc_string_from_utf8(buf, (int32_t)strlen(buf));
}

/* ---------------------------------------------------------- Exchanger */

typedef struct jc_exch_slot {
  int64_t value;
  int64_t matched;
  int32_t ready;
  int32_t timedout;
  struct jc_exch_slot *next;
} jc_exch_slot;

typedef struct jc_exchanger {
  pthread_mutex_t mu;
  pthread_cond_t cv;
  jc_exch_slot *waiters;
} jc_exchanger;

static jc_exchanger *exchanger_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_exchanger *e = *(jc_exchanger **)((char *)(intptr_t)o + 8);
  if (e == NULL) jc_throw_null();
  return e;
}

void jc_exchanger_init(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_exchanger *e = (jc_exchanger *)GC_MALLOC(sizeof(jc_exchanger));
  memset(e, 0, sizeof *e);
  pthread_mutex_init(&e->mu, NULL);
  pthread_cond_init(&e->cv, NULL);
  *(jc_exchanger **)((char *)(intptr_t)o + 8) = e;
}

static int64_t exchanger_exchange_impl(int64_t o, int64_t value, int64_t timeout_ms) {
  jc_exchanger *e = exchanger_of(o);
  jc_exch_slot self;
  memset(&self, 0, sizeof self);
  self.value = value;
  pthread_mutex_lock(&e->mu);
  jc_exch_slot *first = e->waiters;
  if (first != NULL) {
    e->waiters = first->next;
    first->matched = value;
    first->ready = 1;
    int64_t other = first->value;
    jc_cond_broadcast(&e->cv);
    pthread_mutex_unlock(&e->mu);
    return other;
  }
  self.next = e->waiters;
  e->waiters = &self;
  if (timeout_ms < 0) {
    while (!self.ready) jc_cond_wait(&e->cv, &e->mu);
  } else {
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    ts.tv_sec += (time_t)(timeout_ms / 1000);
    ts.tv_nsec += (long)((timeout_ms % 1000) * 1000000L);
    if (ts.tv_nsec >= 1000000000L) { ts.tv_sec++; ts.tv_nsec -= 1000000000L; }
    while (!self.ready && !self.timedout) {
      if (jc_cond_timedwait(&e->cv, &e->mu, &ts) != 0) {
        self.timedout = 1;
        break;
      }
    }
  }
  int64_t result = self.matched;
  int32_t timedout = self.timedout && !self.ready;
  if (!self.ready) {
    jc_exch_slot **pp = &e->waiters;
    while (*pp) {
      if (*pp == &self) { *pp = self.next; break; }
      pp = &(*pp)->next;
    }
  }
  pthread_mutex_unlock(&e->mu);
  if (timedout) {
    jc_class *k = jc_class_for_name("java/util/concurrent/TimeoutException");
    if (k == NULL) k = jc_class_for_name("java/lang/RuntimeException");
    jc_throw_class(k, "exchange timed out");
  }
  return result;
}

int64_t jc_exchanger_exchange(int64_t o, int64_t value) {
  return exchanger_exchange_impl(o, value, -1);
}

int64_t jc_exchanger_exchange_timeout(int64_t o, int64_t value, int64_t timeout, int64_t unit) {
  return exchanger_exchange_impl(o, value, jc_timeunit_toMillis(unit, timeout));
}

/* ---------------------------------------------------- LinkedTransferQueue */

typedef struct jc_ltq_node {
  int64_t value;
  struct jc_ltq_node *next;
  int32_t taken;
  int32_t _pad;
} jc_ltq_node;

typedef struct jc_ltq {
  jc_ltq_node *head;
  jc_ltq_node *tail;
  int32_t size;
  int32_t waiters_take;
  pthread_mutex_t mu;
  pthread_cond_t cv;
} jc_ltq;

static jc_ltq *ltq_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_ltq *q = *(jc_ltq **)((char *)(intptr_t)o + 8);
  if (q == NULL) jc_throw_null();
  return q;
}

static void ltq_append_locked(jc_ltq *q, jc_ltq_node *n) {
  n->next = NULL;
  if (q->tail) q->tail->next = n; else q->head = n;
  q->tail = n;
  q->size++;
  jc_cond_broadcast(&q->cv);
}

static jc_ltq_node *ltq_pop_locked(jc_ltq *q) {
  jc_ltq_node *n = q->head;
  if (!n) return NULL;
  q->head = n->next;
  if (!q->head) q->tail = NULL;
  n->next = NULL;
  n->taken = 1;
  q->size--;
  jc_cond_broadcast(&q->cv);
  return n;
}

void jc_ltq_init(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_ltq *q = (jc_ltq *)GC_MALLOC(sizeof(jc_ltq));
  memset(q, 0, sizeof *q);
  pthread_mutex_init(&q->mu, NULL);
  pthread_cond_init(&q->cv, NULL);
  *(jc_ltq **)((char *)(intptr_t)o + 8) = q;
}

void jc_ltq_init_coll(int64_t o, int64_t coll) {
  jc_ltq_init(o);
  int64_t arr = jc_coll_to_array(coll, 0);
  if (arr != 0) {
    jc_array *a = (jc_array *)(intptr_t)arr;
    for (int32_t i = 0; i < a->length; i++) jc_ltq_add(o, ((int64_t *)a->data)[i]);
  }
}

int32_t jc_ltq_add(int64_t o, int64_t v) {
  jc_ltq *q = ltq_of(o);
  jc_ltq_node *n = (jc_ltq_node *)GC_MALLOC(sizeof(jc_ltq_node));
  n->value = v;
  pthread_mutex_lock(&q->mu);
  ltq_append_locked(q, n);
  pthread_mutex_unlock(&q->mu);
  return 1;
}

int32_t jc_ltq_offer(int64_t o, int64_t v) { return jc_ltq_add(o, v); }

int32_t jc_ltq_offer_timeout(int64_t o, int64_t v, int64_t timeout, int64_t unit) {
  (void)timeout; (void)unit;
  return jc_ltq_add(o, v);
}

void jc_ltq_put(int64_t o, int64_t v) { jc_ltq_add(o, v); }

void jc_ltq_transfer(int64_t o, int64_t v) {
  jc_ltq *q = ltq_of(o);
  jc_ltq_node *n = (jc_ltq_node *)GC_MALLOC(sizeof(jc_ltq_node));
  n->value = v;
  pthread_mutex_lock(&q->mu);
  ltq_append_locked(q, n);
  while (!n->taken) jc_cond_wait(&q->cv, &q->mu);
  pthread_mutex_unlock(&q->mu);
}

int32_t jc_ltq_tryTransfer(int64_t o, int64_t v) {
  jc_ltq *q = ltq_of(o);
  pthread_mutex_lock(&q->mu);
  if (q->waiters_take > 0) {
    jc_ltq_node *n = (jc_ltq_node *)GC_MALLOC(sizeof(jc_ltq_node));
    n->value = v;
    ltq_append_locked(q, n);
    pthread_mutex_unlock(&q->mu);
    return 1;
  }
  pthread_mutex_unlock(&q->mu);
  return 0;
}

int32_t jc_ltq_tryTransfer_timeout(int64_t o, int64_t v, int64_t timeout, int64_t unit) {
  jc_ltq *q = ltq_of(o);
  int64_t millis = jc_timeunit_toMillis(unit, timeout);
  pthread_mutex_lock(&q->mu);
  if (q->waiters_take > 0) {
    jc_ltq_node *n = (jc_ltq_node *)GC_MALLOC(sizeof(jc_ltq_node));
    n->value = v;
    ltq_append_locked(q, n);
    pthread_mutex_unlock(&q->mu);
    return 1;
  }
  if (millis <= 0) {
    pthread_mutex_unlock(&q->mu);
    return 0;
  }
  jc_ltq_node *n = (jc_ltq_node *)GC_MALLOC(sizeof(jc_ltq_node));
  n->value = v;
  ltq_append_locked(q, n);
  struct timespec ts;
  clock_gettime(CLOCK_REALTIME, &ts);
  ts.tv_sec += (time_t)(millis / 1000);
  ts.tv_nsec += (long)((millis % 1000) * 1000000L);
  if (ts.tv_nsec >= 1000000000L) { ts.tv_sec++; ts.tv_nsec -= 1000000000L; }
  while (!n->taken) {
    if (jc_cond_timedwait(&q->cv, &q->mu, &ts) != 0) break;
  }
  int32_t ok = n->taken;
  if (!ok) {
    jc_ltq_node **pp = &q->head;
    jc_ltq_node *prev = NULL;
    while (*pp) {
      if (*pp == n) {
        *pp = n->next;
        if (q->tail == n) q->tail = prev;
        q->size--;
        n->taken = 1;
        break;
      }
      prev = *pp;
      pp = &(*pp)->next;
    }
  }
  pthread_mutex_unlock(&q->mu);
  return ok;
}

int64_t jc_ltq_take(int64_t o) {
  jc_ltq *q = ltq_of(o);
  pthread_mutex_lock(&q->mu);
  q->waiters_take++;
  while (q->size == 0) jc_cond_wait(&q->cv, &q->mu);
  jc_ltq_node *n = ltq_pop_locked(q);
  q->waiters_take--;
  int64_t v = n ? n->value : 0;
  jc_cond_broadcast(&q->cv);
  pthread_mutex_unlock(&q->mu);
  return v;
}

int64_t jc_ltq_poll(int64_t o) {
  jc_ltq *q = ltq_of(o);
  pthread_mutex_lock(&q->mu);
  jc_ltq_node *n = ltq_pop_locked(q);
  pthread_mutex_unlock(&q->mu);
  return n ? n->value : 0;
}

int64_t jc_ltq_poll_timeout(int64_t o, int64_t timeout, int64_t unit) {
  jc_ltq *q = ltq_of(o);
  int64_t millis = jc_timeunit_toMillis(unit, timeout);
  struct timespec ts;
  clock_gettime(CLOCK_REALTIME, &ts);
  ts.tv_sec += (time_t)(millis / 1000);
  ts.tv_nsec += (long)((millis % 1000) * 1000000L);
  if (ts.tv_nsec >= 1000000000L) { ts.tv_sec++; ts.tv_nsec -= 1000000000L; }
  pthread_mutex_lock(&q->mu);
  q->waiters_take++;
  while (q->size == 0) {
    if (jc_cond_timedwait(&q->cv, &q->mu, &ts) != 0) break;
  }
  jc_ltq_node *n = ltq_pop_locked(q);
  q->waiters_take--;
  pthread_mutex_unlock(&q->mu);
  return n ? n->value : 0;
}

int64_t jc_ltq_peek(int64_t o) {
  jc_ltq *q = ltq_of(o);
  pthread_mutex_lock(&q->mu);
  int64_t v = q->head ? q->head->value : 0;
  pthread_mutex_unlock(&q->mu);
  return v;
}

int32_t jc_ltq_size(int64_t o) {
  jc_ltq *q = ltq_of(o);
  pthread_mutex_lock(&q->mu);
  int32_t n = q->size;
  pthread_mutex_unlock(&q->mu);
  return n;
}

int32_t jc_ltq_isEmpty(int64_t o) { return jc_ltq_size(o) == 0; }
int32_t jc_ltq_remaining(int64_t o) { (void)o; return 0x7fffffff; }

int32_t jc_ltq_hasWaitingConsumer(int64_t o) {
  jc_ltq *q = ltq_of(o);
  pthread_mutex_lock(&q->mu);
  int32_t yes = q->waiters_take > 0;
  pthread_mutex_unlock(&q->mu);
  return yes;
}

int32_t jc_ltq_waitingConsumerCount(int64_t o) {
  jc_ltq *q = ltq_of(o);
  pthread_mutex_lock(&q->mu);
  int32_t n = q->waiters_take;
  pthread_mutex_unlock(&q->mu);
  return n;
}

int32_t jc_ltq_contains(int64_t o, int64_t v) {
  jc_ltq *q = ltq_of(o);
  pthread_mutex_lock(&q->mu);
  int32_t found = 0;
  for (jc_ltq_node *n = q->head; n; n = n->next) {
    if (n->value == v || jc_obj_equals(n->value, v)) { found = 1; break; }
  }
  pthread_mutex_unlock(&q->mu);
  return found;
}

int32_t jc_ltq_remove(int64_t o, int64_t v) {
  jc_ltq *q = ltq_of(o);
  pthread_mutex_lock(&q->mu);
  int32_t found = 0;
  jc_ltq_node *prev = NULL;
  jc_ltq_node *n = q->head;
  while (n) {
    if (n->value == v || jc_obj_equals(n->value, v)) {
      if (prev) prev->next = n->next; else q->head = n->next;
      if (q->tail == n) q->tail = prev;
      n->taken = 1;
      q->size--;
      found = 1;
      jc_cond_broadcast(&q->cv);
      break;
    }
    prev = n;
    n = n->next;
  }
  pthread_mutex_unlock(&q->mu);
  return found;
}

void jc_ltq_clear(int64_t o) {
  jc_ltq *q = ltq_of(o);
  pthread_mutex_lock(&q->mu);
  jc_ltq_node *n = q->head;
  while (n) {
    jc_ltq_node *next = n->next;
    n->taken = 1;
    n = next;
  }
  q->head = q->tail = NULL;
  q->size = 0;
  jc_cond_broadcast(&q->cv);
  pthread_mutex_unlock(&q->mu);
}

static int64_t list_snapshot_from_arrays(const int64_t *vals, int32_t n) {
  int64_t list = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/util/ArrayList"));
  jc_list_init(list);
  for (int32_t i = 0; i < n; i++) jc_list_add(list, vals[i]);
  return list;
}

int64_t jc_ltq_iterator(int64_t o) {
  jc_ltq *q = ltq_of(o);
  pthread_mutex_lock(&q->mu);
  int32_t n = q->size;
  int64_t *vals = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)(n > 0 ? n : 1));
  int32_t i = 0;
  for (jc_ltq_node *node = q->head; node && i < n; node = node->next) vals[i++] = node->value;
  pthread_mutex_unlock(&q->mu);
  int64_t list = list_snapshot_from_arrays(vals, i);
  return jc_list_iterator(list);
}

int64_t jc_ltq_to_string(int64_t o) {
  jc_ltq *q = ltq_of(o);
  pthread_mutex_lock(&q->mu);
  int32_t n = q->size;
  int64_t *vals = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)(n > 0 ? n : 1));
  int32_t i = 0;
  for (jc_ltq_node *node = q->head; node && i < n; node = node->next) vals[i++] = node->value;
  pthread_mutex_unlock(&q->mu);
  int64_t sb = jc_sb_new();
  jc_sb_append_char(sb, '[');
  for (int32_t k = 0; k < i; k++) {
    if (k > 0) jc_sb_append_str(sb, jc_string_from_utf8(", ", 2));
    jc_sb_append_obj(sb, vals[k]);
  }
  jc_sb_append_char(sb, ']');
  return jc_sb_to_string(sb);
}

int64_t jc_ltq_drainTo(int64_t o, int64_t coll, int32_t max) {
  if (coll == 0) jc_throw_null();
  if (max <= 0) return 0;
  jc_ltq *q = ltq_of(o);
  int32_t moved = 0;
  for (;;) {
    if (moved >= max) break;
    pthread_mutex_lock(&q->mu);
    jc_ltq_node *n = ltq_pop_locked(q);
    pthread_mutex_unlock(&q->mu);
    if (!n) break;
    jc_coll_add(coll, n->value);
    moved++;
  }
  return moved;
}

/* ----------------------------------------------------------- DelayQueue */

typedef struct jc_delayq {
  int32_t size;
  int32_t cap;
  int64_t *elems;
  pthread_mutex_t mu;
  pthread_cond_t cv;
} jc_delayq;

static jc_delayq *delayq_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_delayq *q = *(jc_delayq **)((char *)(intptr_t)o + 8);
  if (q == NULL) jc_throw_null();
  return q;
}

static int64_t delayed_remaining_ms(int64_t obj) {
  if (obj == 0) return 0;
  jc_class *iface = jc_class_for_name("java/util/concurrent/Delayed");
  if (iface != NULL) {
    void *fn = jc_itab_lookup_opt(jc_class_of(obj), iface, "getDelay",
                                  "(Ljava/util/concurrent/TimeUnit;)J");
    if (fn) return ((int64_t (*)(int64_t, int64_t))fn)(obj, jc_timeunit_of(2));
  }
  return 0;
}

static int32_t delayed_cmp(int64_t a, int64_t b) {
  if (a == b) return 0;
  if (a == 0) return -1;
  if (b == 0) return 1;
  return jc_natural_compare(a, b);
}

static void delayq_insert_locked(jc_delayq *q, int64_t v) {
  if (q->size == q->cap) {
    int32_t ncap = q->cap ? q->cap * 2 : 8;
    int64_t *ne = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)ncap);
    if (q->size) memcpy(ne, q->elems, sizeof(int64_t) * (size_t)q->size);
    q->elems = ne;
    q->cap = ncap;
  }
  int32_t at = q->size;
  while (at > 0 && delayed_cmp(v, q->elems[at - 1]) < 0) {
    q->elems[at] = q->elems[at - 1];
    at--;
  }
  q->elems[at] = v;
  q->size++;
  jc_cond_broadcast(&q->cv);
}

void jc_delay_init(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_delayq *q = (jc_delayq *)GC_MALLOC(sizeof(jc_delayq));
  memset(q, 0, sizeof *q);
  pthread_mutex_init(&q->mu, NULL);
  pthread_cond_init(&q->cv, NULL);
  *(jc_delayq **)((char *)(intptr_t)o + 8) = q;
}

void jc_delay_init_coll(int64_t o, int64_t coll) {
  jc_delay_init(o);
  int64_t arr = jc_coll_to_array(coll, 0);
  if (arr != 0) {
    jc_array *a = (jc_array *)(intptr_t)arr;
    for (int32_t i = 0; i < a->length; i++) jc_delay_add(o, ((int64_t *)a->data)[i]);
  }
}

int32_t jc_delay_add(int64_t o, int64_t v) {
  if (v == 0) jc_throw_null();
  jc_delayq *q = delayq_of(o);
  pthread_mutex_lock(&q->mu);
  delayq_insert_locked(q, v);
  pthread_mutex_unlock(&q->mu);
  return 1;
}
int32_t jc_delay_offer(int64_t o, int64_t v) { return jc_delay_add(o, v); }
int32_t jc_delay_offer_timeout(int64_t o, int64_t v, int64_t timeout, int64_t unit) {
  (void)timeout; (void)unit;
  return jc_delay_add(o, v);
}
void jc_delay_put(int64_t o, int64_t v) { jc_delay_add(o, v); }

static int64_t delayq_take_impl(int64_t o, int64_t timeout_ms) {
  jc_delayq *q = delayq_of(o);
  struct timespec deadline;
  int32_t timed = timeout_ms >= 0;
  if (timed) {
    clock_gettime(CLOCK_REALTIME, &deadline);
    deadline.tv_sec += (time_t)(timeout_ms / 1000);
    deadline.tv_nsec += (long)((timeout_ms % 1000) * 1000000L);
    if (deadline.tv_nsec >= 1000000000L) {
      deadline.tv_sec++;
      deadline.tv_nsec -= 1000000000L;
    }
  }
  pthread_mutex_lock(&q->mu);
  for (;;) {
    if (q->size > 0) {
      int64_t rem = delayed_remaining_ms(q->elems[0]);
      if (rem <= 0) break;
      if (timed) {
        struct timespec ts;
        clock_gettime(CLOCK_REALTIME, &ts);
        ts.tv_sec += (time_t)(rem / 1000);
        ts.tv_nsec += (long)((rem % 1000) * 1000000L);
        if (ts.tv_nsec >= 1000000000L) { ts.tv_sec++; ts.tv_nsec -= 1000000000L; }
        if (ts.tv_sec > deadline.tv_sec ||
            (ts.tv_sec == deadline.tv_sec && ts.tv_nsec > deadline.tv_nsec)) ts = deadline;
        if (jc_cond_timedwait(&q->cv, &q->mu, &ts) != 0) {
          struct timespec now;
          clock_gettime(CLOCK_REALTIME, &now);
          if (now.tv_sec > deadline.tv_sec ||
              (now.tv_sec == deadline.tv_sec && now.tv_nsec >= deadline.tv_nsec)) break;
        }
      } else {
        struct timespec ts;
        clock_gettime(CLOCK_REALTIME, &ts);
        ts.tv_sec += (time_t)(rem / 1000);
        ts.tv_nsec += (long)((rem % 1000) * 1000000L);
        if (ts.tv_nsec >= 1000000000L) { ts.tv_sec++; ts.tv_nsec -= 1000000000L; }
        jc_cond_timedwait(&q->cv, &q->mu, &ts);
      }
    } else {
      if (timed) {
        if (jc_cond_timedwait(&q->cv, &q->mu, &deadline) != 0) break;
      } else {
        jc_cond_wait(&q->cv, &q->mu);
      }
    }
  }
  int64_t v = 0;
  if (q->size > 0 && delayed_remaining_ms(q->elems[0]) <= 0) {
    v = q->elems[0];
    if (q->size > 1) memmove(q->elems, q->elems + 1, sizeof(int64_t) * (size_t)(q->size - 1));
    q->size--;
    jc_cond_broadcast(&q->cv);
  }
  pthread_mutex_unlock(&q->mu);
  return v;
}

int64_t jc_delay_take(int64_t o) { return delayq_take_impl(o, -1); }

int64_t jc_delay_poll(int64_t o) {
  jc_delayq *q = delayq_of(o);
  pthread_mutex_lock(&q->mu);
  int64_t v = 0;
  if (q->size > 0 && delayed_remaining_ms(q->elems[0]) <= 0) {
    v = q->elems[0];
    if (q->size > 1) memmove(q->elems, q->elems + 1, sizeof(int64_t) * (size_t)(q->size - 1));
    q->size--;
  }
  pthread_mutex_unlock(&q->mu);
  return v;
}

int64_t jc_delay_poll_timeout(int64_t o, int64_t timeout, int64_t unit) {
  return delayq_take_impl(o, jc_timeunit_toMillis(unit, timeout));
}

int64_t jc_delay_peek(int64_t o) {
  jc_delayq *q = delayq_of(o);
  pthread_mutex_lock(&q->mu);
  int64_t v = q->size > 0 ? q->elems[0] : 0;
  pthread_mutex_unlock(&q->mu);
  return v;
}

int32_t jc_delay_size(int64_t o) {
  jc_delayq *q = delayq_of(o);
  pthread_mutex_lock(&q->mu);
  int32_t n = q->size;
  pthread_mutex_unlock(&q->mu);
  return n;
}
int32_t jc_delay_isEmpty(int64_t o) { return jc_delay_size(o) == 0; }
int32_t jc_delay_remaining(int64_t o) { (void)o; return 0x7fffffff; }

int32_t jc_delay_contains(int64_t o, int64_t v) {
  jc_delayq *q = delayq_of(o);
  pthread_mutex_lock(&q->mu);
  int32_t found = 0;
  for (int32_t i = 0; i < q->size; i++) {
    if (q->elems[i] == v || jc_obj_equals(q->elems[i], v)) { found = 1; break; }
  }
  pthread_mutex_unlock(&q->mu);
  return found;
}

int32_t jc_delay_remove(int64_t o, int64_t v) {
  jc_delayq *q = delayq_of(o);
  pthread_mutex_lock(&q->mu);
  int32_t found = 0;
  for (int32_t i = 0; i < q->size; i++) {
    if (q->elems[i] == v || jc_obj_equals(q->elems[i], v)) {
      if (i + 1 < q->size) {
        memmove(q->elems + i, q->elems + i + 1, sizeof(int64_t) * (size_t)(q->size - i - 1));
      }
      q->size--;
      found = 1;
      jc_cond_broadcast(&q->cv);
      break;
    }
  }
  pthread_mutex_unlock(&q->mu);
  return found;
}

void jc_delay_clear(int64_t o) {
  jc_delayq *q = delayq_of(o);
  pthread_mutex_lock(&q->mu);
  q->size = 0;
  jc_cond_broadcast(&q->cv);
  pthread_mutex_unlock(&q->mu);
}

int64_t jc_delay_iterator(int64_t o) {
  jc_delayq *q = delayq_of(o);
  pthread_mutex_lock(&q->mu);
  int32_t n = q->size;
  int64_t *vals = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)(n > 0 ? n : 1));
  if (n > 0) memcpy(vals, q->elems, sizeof(int64_t) * (size_t)n);
  pthread_mutex_unlock(&q->mu);
  return jc_list_iterator(list_snapshot_from_arrays(vals, n));
}

int64_t jc_delay_to_string(int64_t o) {
  jc_delayq *q = delayq_of(o);
  pthread_mutex_lock(&q->mu);
  int32_t n = q->size;
  int64_t *vals = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)(n > 0 ? n : 1));
  if (n > 0) memcpy(vals, q->elems, sizeof(int64_t) * (size_t)n);
  pthread_mutex_unlock(&q->mu);
  int64_t sb = jc_sb_new();
  jc_sb_append_char(sb, '[');
  for (int32_t i = 0; i < n; i++) {
    if (i > 0) jc_sb_append_str(sb, jc_string_from_utf8(", ", 2));
    jc_sb_append_obj(sb, vals[i]);
  }
  jc_sb_append_char(sb, ']');
  return jc_sb_to_string(sb);
}

int64_t jc_delay_drainTo(int64_t o, int64_t coll, int32_t max) {
  if (coll == 0) jc_throw_null();
  if (max <= 0) return 0;
  int32_t moved = 0;
  for (;;) {
    if (moved >= max) break;
    int64_t v = jc_delay_poll(o);
    if (v == 0) break;
    jc_coll_add(coll, v);
    moved++;
  }
  return moved;
}

/* ------------------------------------------------- ScheduledExecutorService */

typedef struct jc_sched_task {
  int64_t obj;
  jc_future *future;
  int64_t due_ms;
  int64_t period_ms;
  int64_t result;
  int32_t kind;       /* 0 runnable, 1 callable, 2 runnable+result */
  int32_t fixed_rate; /* periodic mode */
} jc_sched_task;

typedef struct jc_sched {
  int32_t nthreads;
  int32_t shutdown;
  int32_t shutdown_now;
  int32_t started;
  int32_t size;
  int32_t cap;
  int32_t active;
  int32_t _pad;
  jc_sched_task **tasks;
  pthread_mutex_t mu;
  pthread_cond_t cv;
} jc_sched;

static int64_t sched_delay_ms(int64_t delay, int64_t unit) {
  if (delay <= 0) return 0;
  int64_t ms = jc_timeunit_toMillis(unit, delay);
  if (ms == 0) ms = 1;
  return ms;
}

static jc_sched *sched_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_sched *s = *(jc_sched **)((char *)(intptr_t)o + 8);
  if (s == NULL) jc_throw_null();
  return s;
}

static int32_t is_sched_obj(int64_t o) {
  if (o == 0) return 0;
  jc_class *k = jc_class_of(o);
  return k != NULL && strcmp(k->name, "java/util/concurrent/ScheduledThreadPoolExecutor") == 0;
}

static void sched_add_locked(jc_sched *s, jc_sched_task *t) {
  if (s->size == s->cap) {
    int32_t ncap = s->cap ? s->cap * 2 : 8;
    jc_sched_task **nt = (jc_sched_task **)GC_MALLOC(sizeof(jc_sched_task *) * (size_t)ncap);
    if (s->size) memcpy(nt, s->tasks, sizeof(jc_sched_task *) * (size_t)s->size);
    s->tasks = nt;
    s->cap = ncap;
  }
  s->tasks[s->size++] = t;
  jc_cond_broadcast(&s->cv);
}

static void sched_remove_at_locked(jc_sched *s, int32_t idx) {
  if (idx + 1 < s->size) {
    memmove(s->tasks + idx, s->tasks + idx + 1,
            sizeof(jc_sched_task *) * (size_t)(s->size - idx - 1));
  }
  s->size--;
}

static void sched_future_set_due(jc_future *f, int64_t due) {
  if (!f) return;
  pthread_mutex_lock(&f->mu);
  f->due_ms = due;
  pthread_mutex_unlock(&f->mu);
}

static int32_t sched_future_stopped(jc_future *f) {
  if (!f) return 0;
  pthread_mutex_lock(&f->mu);
  int32_t stopped = f->done || f->cancelled;
  pthread_mutex_unlock(&f->mu);
  return stopped;
}

static void sched_future_cancel_only(jc_future *f) {
  if (!f) return;
  pthread_mutex_lock(&f->mu);
  if (!f->done) f->cancelled = 1;
  jc_cond_broadcast(&f->cv);
  pthread_mutex_unlock(&f->mu);
}

static int64_t sched_new_future(int64_t due) {
  int64_t o = new_future();
  jc_future *f = future_of(o);
  f->scheduled = 1;
  f->due_ms = due;
  return o;
}

static void sched_run_task(jc_sched_task *t) {
  jc_future *f = t->future;
  jc_class *iface = jc_class_for_name(
      t->kind == 1 ? "java/util/concurrent/Callable" : "java/lang/Runnable");
  const char *mname = t->kind == 1 ? "call" : "run";
  const char *mdesc = t->kind == 1 ? "()Ljava/lang/Object;" : "()V";
  cf_jframe *fr = (cf_jframe *)jc_frame_push();
  jc_frame_arm();
  if (setjmp(fr->env) != 0) {
    int64_t err = jc_take_pending();
    complete_future_err(f, err);
    return;
  }
  void *fn = jc_itab_lookup(jc_class_of(t->obj), iface, mname, mdesc);
  if (t->kind == 1) {
    int64_t result = ((int64_t (*)(int64_t))fn)(t->obj);
    complete_future(f, result);
  } else {
    ((void (*)(int64_t))fn)(t->obj);
    if (t->period_ms <= 0) complete_future(f, t->kind == 2 ? t->result : 0);
  }
}

static void *sched_worker_main(void *arg) {
  jc_sched *s = (jc_sched *)arg;
  for (;;) {
    pthread_mutex_lock(&s->mu);
    /* Drop cancelled tasks. */
    for (int32_t i = 0; i < s->size;) {
      if (sched_future_stopped(s->tasks[i]->future)) {
        sched_remove_at_locked(s, i);
      } else {
        i++;
      }
    }
    if (s->size == 0) {
      if (s->shutdown) {
        jc_cond_broadcast(&s->cv);
        pthread_mutex_unlock(&s->mu);
        return NULL;
      }
      jc_cond_wait(&s->cv, &s->mu);
      pthread_mutex_unlock(&s->mu);
      continue;
    }
    int32_t best = 0;
    for (int32_t i = 1; i < s->size; i++) {
      if (s->tasks[i]->due_ms < s->tasks[best]->due_ms) best = i;
    }
    int64_t now = realtime_ms();
    if (s->tasks[best]->due_ms > now) {
      struct timespec ts;
      clock_gettime(CLOCK_REALTIME, &ts);
      int64_t wait = s->tasks[best]->due_ms - now;
      ts.tv_sec += (time_t)(wait / 1000);
      ts.tv_nsec += (long)((wait % 1000) * 1000000L);
      if (ts.tv_nsec >= 1000000000L) { ts.tv_sec++; ts.tv_nsec -= 1000000000L; }
      jc_cond_timedwait(&s->cv, &s->mu, &ts);
      pthread_mutex_unlock(&s->mu);
      continue;
    }
    jc_sched_task *t = s->tasks[best];
    sched_remove_at_locked(s, best);
    s->active++;
    pthread_mutex_unlock(&s->mu);

    sched_run_task(t);

    pthread_mutex_lock(&s->mu);
    s->active--;
    if (t->period_ms > 0 && !s->shutdown && !sched_future_stopped(t->future)) {
      int64_t next;
      if (t->fixed_rate) {
        next = t->due_ms + t->period_ms;
        int64_t now2 = realtime_ms();
        if (next < now2) next = now2;
      } else {
        next = realtime_ms() + t->period_ms;
      }
      t->due_ms = next;
      sched_future_set_due(t->future, next);
      sched_add_locked(s, t);
    } else if (t->period_ms > 0 && (s->shutdown || sched_future_stopped(t->future))) {
      sched_future_cancel_only(t->future);
    }
    if (s->shutdown && s->size == 0 && s->active == 0) jc_cond_broadcast(&s->cv);
    pthread_mutex_unlock(&s->mu);
  }
}

static void sched_ensure_workers(jc_sched *s) {
  if (s->started) return;
  s->started = 1;
  for (int32_t i = 0; i < s->nthreads; i++) {
    pthread_t t;
    if (spawn(&t, sched_worker_main, s) == 0) detach(t);
  }
}

void jc_sched_init_tf(int64_t o, int32_t nthreads, int64_t tf) {
  (void)tf;
  if (o == 0) jc_throw_null();
  jc_sched *s = (jc_sched *)GC_MALLOC(sizeof(jc_sched));
  memset(s, 0, sizeof *s);
  s->nthreads = nthreads > 0 ? nthreads : 1;
  pthread_mutex_init(&s->mu, NULL);
  pthread_cond_init(&s->cv, NULL);
  *(jc_sched **)((char *)(intptr_t)o + 8) = s;
}

void jc_sched_init(int64_t o, int32_t nthreads) { jc_sched_init_tf(o, nthreads, 0); }

static int64_t sched_new(int32_t nthreads) {
  jc_object *o = (jc_object *)jc_alloc(
      jc_class_for_name("java/util/concurrent/ScheduledThreadPoolExecutor"));
  jc_sched_init((int64_t)(intptr_t)o, nthreads);
  return (int64_t)(intptr_t)o;
}

int64_t jc_sched_new_fixed(int32_t n) { return sched_new(n); }
int64_t jc_sched_new_fixed_tf(int32_t n, int64_t tf) { (void)tf; return sched_new(n); }
int64_t jc_sched_new_single(void) { return sched_new(1); }
int64_t jc_sched_new_single_tf(int64_t tf) { (void)tf; return sched_new(1); }

static int64_t sched_add_one(int64_t o, int64_t obj, int32_t kind, int64_t delay_ms,
                             int64_t period_ms, int32_t fixed_rate) {
  jc_sched *s = sched_of(o);
  if (s->shutdown) {
    jc_throw_class(jc_class_for_name("java/util/concurrent/RejectedExecutionException"),
                   "executor has been shutdown");
  }
  int64_t due = realtime_ms() + delay_ms;
  int64_t fut_obj = sched_new_future(due);
  jc_sched_task *t = (jc_sched_task *)GC_MALLOC(sizeof(jc_sched_task));
  t->obj = obj;
  t->future = future_of(fut_obj);
  t->due_ms = due;
  t->period_ms = period_ms;
  t->kind = kind;
  t->fixed_rate = fixed_rate;
  pthread_mutex_lock(&s->mu);
  sched_add_locked(s, t);
  sched_ensure_workers(s);
  pthread_mutex_unlock(&s->mu);
  return fut_obj;
}

int64_t jc_sched_schedule_runnable(int64_t o, int64_t runnable, int64_t delay, int64_t unit) {
  if (o == 0 || runnable == 0) jc_throw_null();
  return sched_add_one(o, runnable, 0, sched_delay_ms(delay, unit), 0, 0);
}

int64_t jc_sched_schedule_callable(int64_t o, int64_t callable, int64_t delay, int64_t unit) {
  if (o == 0 || callable == 0) jc_throw_null();
  return sched_add_one(o, callable, 1, sched_delay_ms(delay, unit), 0, 0);
}

int64_t jc_sched_schedule_at_fixed_rate(int64_t o, int64_t runnable, int64_t initial,
                                        int64_t period, int64_t unit) {
  if (o == 0 || runnable == 0) jc_throw_null();
  if (period <= 0) {
    jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"), "period must be positive");
  }
  return sched_add_one(o, runnable, 0, sched_delay_ms(initial, unit),
                       sched_delay_ms(period, unit), 1);
}

int64_t jc_sched_schedule_with_fixed_delay(int64_t o, int64_t runnable, int64_t initial,
                                           int64_t period, int64_t unit) {
  if (o == 0 || runnable == 0) jc_throw_null();
  if (period <= 0) {
    jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"), "delay must be positive");
  }
  return sched_add_one(o, runnable, 0, sched_delay_ms(initial, unit),
                       sched_delay_ms(period, unit), 0);
}

static void sched_execute_o(int64_t o, int64_t runnable) {
  sched_add_one(o, runnable, 0, 0, 0, 0);
}
static int64_t sched_submit_callable_o(int64_t o, int64_t callable) {
  return sched_add_one(o, callable, 1, 0, 0, 0);
}
static int64_t sched_submit_runnable_o(int64_t o, int64_t runnable) {
  return sched_add_one(o, runnable, 0, 0, 0, 0);
}
static int64_t sched_submit_runnable_result_o(int64_t o, int64_t runnable, int64_t result) {
  jc_sched *s = sched_of(o);
  if (s->shutdown) {
    jc_throw_class(jc_class_for_name("java/util/concurrent/RejectedExecutionException"),
                   "executor has been shutdown");
  }
  int64_t due = realtime_ms();
  int64_t fut_obj = sched_new_future(due);
  jc_sched_task *t = (jc_sched_task *)GC_MALLOC(sizeof(jc_sched_task));
  t->obj = runnable;
  t->future = future_of(fut_obj);
  t->due_ms = due;
  t->period_ms = 0;
  t->result = result;
  t->kind = 2;
  t->fixed_rate = 0;
  pthread_mutex_lock(&s->mu);
  sched_add_locked(s, t);
  sched_ensure_workers(s);
  pthread_mutex_unlock(&s->mu);
  return fut_obj;
}

static void sched_shutdown_o(int64_t o) {
  jc_sched *s = sched_of(o);
  pthread_mutex_lock(&s->mu);
  s->shutdown = 1;
  for (int32_t i = 0; i < s->size;) {
    if (s->tasks[i]->period_ms > 0) {
      sched_future_cancel_only(s->tasks[i]->future);
      sched_remove_at_locked(s, i);
    } else {
      i++;
    }
  }
  jc_cond_broadcast(&s->cv);
  pthread_mutex_unlock(&s->mu);
}

static void sched_shutdown_now_o(int64_t o) {
  jc_sched *s = sched_of(o);
  pthread_mutex_lock(&s->mu);
  s->shutdown = 1;
  s->shutdown_now = 1;
  for (int32_t i = 0; i < s->size; i++) {
    sched_future_cancel_only(s->tasks[i]->future);
  }
  s->size = 0;
  jc_cond_broadcast(&s->cv);
  pthread_mutex_unlock(&s->mu);
}

static int64_t sched_shutdown_now_list_o(int64_t o) {
  int64_t list = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/util/ArrayList"));
  jc_list_init(list);
  jc_sched *s = sched_of(o);
  pthread_mutex_lock(&s->mu);
  s->shutdown = 1;
  s->shutdown_now = 1;
  for (int32_t i = 0; i < s->size; i++) {
    sched_future_cancel_only(s->tasks[i]->future);
    if (s->tasks[i]->kind == 0) jc_list_add(list, s->tasks[i]->obj);
  }
  s->size = 0;
  jc_cond_broadcast(&s->cv);
  pthread_mutex_unlock(&s->mu);
  return list;
}

static int32_t sched_await_termination_o(int64_t o, int64_t timeout_ms) {
  jc_sched *s = sched_of(o);
  struct timespec ts;
  clock_gettime(CLOCK_REALTIME, &ts);
  ts.tv_sec += (time_t)(timeout_ms / 1000);
  ts.tv_nsec += (long)((timeout_ms % 1000) * 1000000L);
  if (ts.tv_nsec >= 1000000000L) { ts.tv_sec++; ts.tv_nsec -= 1000000000L; }
  pthread_mutex_lock(&s->mu);
  int32_t done = 0;
  while (!(s->shutdown && s->size == 0 && s->active == 0)) {
    if (timeout_ms >= 0) {
      if (jc_cond_timedwait(&s->cv, &s->mu, &ts) != 0) break;
    } else {
      jc_cond_wait(&s->cv, &s->mu);
    }
  }
  done = s->shutdown && s->size == 0 && s->active == 0;
  pthread_mutex_unlock(&s->mu);
  return done;
}

static int32_t sched_is_terminated_o(int64_t o) {
  jc_sched *s = sched_of(o);
  pthread_mutex_lock(&s->mu);
  int32_t done = s->shutdown && s->size == 0 && s->active == 0;
  pthread_mutex_unlock(&s->mu);
  return done;
}

static int32_t sched_is_shutdown_o(int64_t o) {
  jc_sched *s = sched_of(o);
  pthread_mutex_lock(&s->mu);
  int32_t v = s->shutdown;
  pthread_mutex_unlock(&s->mu);
  return v;
}

/* --------------------------------------------- ExecutorCompletionService */

typedef struct jc_ecs {
  int64_t executor;
  int64_t queue;
} jc_ecs;

typedef struct ecs_wait_arg {
  int64_t future;
  int64_t queue;
} ecs_wait_arg;

static jc_ecs *ecs_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_ecs *e = *(jc_ecs **)((char *)(intptr_t)o + 8);
  if (e == NULL) jc_throw_null();
  return e;
}

static void ecs_default_queue(int64_t o) {
  int64_t q = (int64_t)(intptr_t)jc_alloc(
      jc_class_for_name("java/util/concurrent/LinkedBlockingQueue"));
  jc_bq_init(q, 0);
  ecs_of(o)->queue = q;
}

void jc_ecs_init(int64_t o, int64_t executor) {
  if (o == 0 || executor == 0) jc_throw_null();
  jc_ecs *e = (jc_ecs *)GC_MALLOC(sizeof(jc_ecs));
  e->executor = executor;
  e->queue = 0;
  *(jc_ecs **)((char *)(intptr_t)o + 8) = e;
  ecs_default_queue(o);
}

void jc_ecs_init_queue(int64_t o, int64_t executor, int64_t queue) {
  if (o == 0 || executor == 0 || queue == 0) jc_throw_null();
  jc_ecs *e = (jc_ecs *)GC_MALLOC(sizeof(jc_ecs));
  e->executor = executor;
  e->queue = queue;
  *(jc_ecs **)((char *)(intptr_t)o + 8) = e;
}

static void *ecs_wait_main(void *arg) {
  ecs_wait_arg *a = (ecs_wait_arg *)arg;
  jc_future *f = future_of(a->future);
  pthread_mutex_lock(&f->mu);
  while (!f->done && !f->cancelled) jc_cond_wait(&f->cv, &f->mu);
  pthread_mutex_unlock(&f->mu);
  jc_bq_offer(a->queue, a->future);
  return NULL;
}

static void ecs_launch_waiter(int64_t future, int64_t queue) {
  ecs_wait_arg *a = (ecs_wait_arg *)GC_MALLOC(sizeof(ecs_wait_arg));
  a->future = future;
  a->queue = queue;
  pthread_t t;
  if (spawn(&t, ecs_wait_main, a) == 0) detach(t);
}

int64_t jc_ecs_submit_callable(int64_t o, int64_t callable) {
  if (callable == 0) jc_throw_null();
  jc_ecs *e = ecs_of(o);
  int64_t fut = jc_exec_submit(e->executor, callable);
  ecs_launch_waiter(fut, e->queue);
  return fut;
}

int64_t jc_ecs_submit_runnable_result(int64_t o, int64_t runnable, int64_t result) {
  if (runnable == 0) jc_throw_null();
  jc_ecs *e = ecs_of(o);
  int64_t fut = jc_exec_submit_runnable_result(e->executor, runnable, result);
  ecs_launch_waiter(fut, e->queue);
  return fut;
}

int64_t jc_ecs_take(int64_t o) {
  jc_ecs *e = ecs_of(o);
  return jc_bq_take(e->queue);
}

int64_t jc_ecs_poll(int64_t o) {
  jc_ecs *e = ecs_of(o);
  return jc_bq_poll(e->queue);
}

int64_t jc_ecs_poll_timeout(int64_t o, int64_t timeout, int64_t unit) {
  jc_ecs *e = ecs_of(o);
  return jc_bq_poll_timeout(e->queue, timeout, unit);
}


/* ------------------------------------- StructuredTaskScope (Java 21 Loom) */

typedef struct jc_scope jc_scope;
typedef struct jc_subtask_node jc_subtask_node;

struct jc_subtask_node {
  int64_t obj;
  int64_t scope_obj;
  int64_t callable;
  int64_t thread_obj;
  int32_t state; /* 0 UNAVAILABLE, 1 SUCCESS, 2 FAILED */
  int32_t done;
  int32_t finished;
  int32_t _pad;
  int64_t result;
  int64_t error;
  struct jc_subtask_node *next;
};

typedef struct jc_scope {
  pthread_mutex_t mu;
  pthread_cond_t cv;
  uintptr_t owner;
  int32_t owner_valid;
  int32_t kind; /* 0 base, 1 ShutdownOnFailure, 2 ShutdownOnSuccess */
  int32_t state; /* 0 OPEN, 1 SHUTDOWN */
  int32_t joined;
  int32_t forked;
  int32_t finished_count;
  int32_t result_set;
  int32_t completed_any;
  int64_t scope_obj;
  int64_t name;
  int64_t factory;
  int64_t first_result;
  int64_t first_exception;
  jc_subtask_node *subtasks;
} jc_scope;

static jc_scope *scope_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_scope *s = *(jc_scope **)((char *)(intptr_t)o + 8);
  if (s == NULL) jc_throw_null();
  return s;
}

static jc_subtask_node *subtask_state_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_subtask_node *st = *(jc_subtask_node **)((char *)(intptr_t)o + 8);
  if (st == NULL) jc_throw_null();
  return st;
}

static void scope_throw_state(const char *msg) {
  jc_throw_class(jc_class_for_name("java/lang/IllegalStateException"), msg);
}

static void scope_throw_interrupted(void) {
  jc_class *k = jc_class_for_name("java/lang/InterruptedException");
  if (k == NULL) k = jc_class_for_name("java/lang/Exception");
  jc_throw_class(k, NULL);
}

static int32_t scope_owner_ok(jc_scope *s) {
  return !s->owner_valid || s->owner == jc_thread_current_token();
}

static void scope_require_owner(jc_scope *s) {
  if (!scope_owner_ok(s)) scope_throw_state("Wrong thread");
}

static void scope_require_joined(jc_scope *s) {
  scope_require_owner(s);
  if (!s->joined) scope_throw_state("Owner did not join after forking subtasks");
}

void jc_scope_init(int64_t o, int64_t name, int64_t factory) {
  if (o == 0) jc_throw_null();
  jc_scope *s = (jc_scope *)GC_MALLOC(sizeof(jc_scope));
  memset(s, 0, sizeof *s);
  jc_class *k = jc_class_of(o);
  const char *kn = k != NULL && k->name != NULL ? k->name : "";
  if (strstr(kn, "ShutdownOnFailure") != NULL) s->kind = 1;
  else if (strstr(kn, "ShutdownOnSuccess") != NULL) s->kind = 2;
  s->scope_obj = o;
  s->name = name;
  s->factory = factory;
  s->owner = jc_thread_current_token();
  s->owner_valid = 1;
  pthread_mutex_init(&s->mu, NULL);
  pthread_cond_init(&s->cv, NULL);
  *(jc_scope **)((char *)(intptr_t)o + 8) = s;
}

static void scope_interrupt_unfinished_locked(jc_scope *s) {
  for (jc_subtask_node *st = s->subtasks; st != NULL; st = st->next) {
    if (!st->finished && st->thread_obj != 0) jc_thread_interrupt(st->thread_obj);
  }
}

static void scope_subtask_run_cb(int64_t argp) {
  jc_subtask_node *st = (jc_subtask_node *)(intptr_t)argp;
  jc_scope *sc = scope_of(st->scope_obj);
  int64_t result = 0;
  int64_t err = 0;
  int32_t failed = 0;
  jmp_buf *env = (jmp_buf *)jc_frame_push();
  jc_frame_arm();
  if (setjmp(*env) == 0) {
    jc_class *iface = jc_class_for_name("java/util/concurrent/Callable");
    void *fn = jc_itab_lookup(jc_class_of(st->callable), iface, "call", "()Ljava/lang/Object;");
    result = ((int64_t (*)(int64_t))fn)(st->callable);
    jc_frame_pop();
  } else {
    err = jc_take_pending();
    free(env);
    failed = 1;
  }
  pthread_mutex_lock(&sc->mu);
  int32_t ignore = sc->state != 0 && sc->completed_any;
  int32_t trigger_shutdown = 0;
  if (!ignore) {
    if (!failed) {
      st->state = 1;
      st->result = result;
      sc->completed_any = 1;
      if (sc->kind == 2 && !sc->result_set) {
        sc->result_set = 1;
        sc->first_result = result;
        trigger_shutdown = 1;
      }
    } else {
      st->state = 2;
      st->error = err;
      sc->completed_any = 1;
      if (sc->kind == 1 && sc->first_exception == 0) {
        sc->first_exception = err;
        trigger_shutdown = 1;
      } else if (sc->kind == 2 && !sc->result_set && sc->first_exception == 0) {
        sc->first_exception = err;
      }
    }
    st->done = 1;
  }
  if (trigger_shutdown && sc->state == 0) {
    sc->state = 1;
    scope_interrupt_unfinished_locked(sc);
  }
  int32_t call_handler = !ignore;
  pthread_mutex_unlock(&sc->mu);
  if (call_handler) {
    jc_class *sk = jc_class_of(st->scope_obj);
    if (sk != NULL && sk->vtable_len > 1 && sk->vtable != NULL &&
        sk->vtable[1] != NULL) {
      jmp_buf *henv = (jmp_buf *)jc_frame_push();
      jc_frame_arm();
      if (setjmp(*henv) == 0) {
        ((void (*)(int64_t, int64_t))sk->vtable[1])(st->scope_obj, st->obj);
        jc_frame_pop();
      } else {
        (void)jc_take_pending();
        free(henv);
      }
    }
  }
  pthread_mutex_lock(&sc->mu);
  st->finished = 1;
  sc->finished_count++;
  jc_cond_broadcast(&sc->cv);
  pthread_mutex_unlock(&sc->mu);
}

int64_t jc_scope_fork(int64_t scope_obj, int64_t callable) {
  if (scope_obj == 0 || callable == 0) jc_throw_null();
  jc_scope *s = scope_of(scope_obj);
  pthread_mutex_lock(&s->mu);
  if (!scope_owner_ok(s)) {
    pthread_mutex_unlock(&s->mu);
    scope_throw_state("Wrong thread");
    return 0;
  }
  if (s->state != 0) {
    pthread_mutex_unlock(&s->mu);
    scope_throw_state("Invalid fork after join");
    return 0;
  }
  jc_subtask_node *st = (jc_subtask_node *)GC_MALLOC(sizeof(jc_subtask_node));
  memset(st, 0, sizeof *st);
  jc_object *so = (jc_object *)jc_alloc(jc_class_for_name("jc/Subtask"));
  st->obj = (int64_t)(intptr_t)so;
  st->scope_obj = scope_obj;
  st->callable = callable;
  *(jc_subtask_node **)((char *)so + 8) = st;
  st->next = s->subtasks;
  s->subtasks = st;
  s->forked++;
  int64_t run_obj = task_new_run(scope_subtask_run_cb, (int64_t)(intptr_t)st);
  int64_t thread_obj = 0;
  void *scoped_snap = jc_thread_scoped_snapshot();
  if (s->factory != 0) {
    thread_obj = jc_threadfactory_newThread(s->factory, run_obj);
  } else {
    thread_obj = jc_thread_new_virtual(run_obj);
  }
  jc_thread_scoped_set_for(thread_obj, scoped_snap);
  st->thread_obj = thread_obj;
  jc_thread_start(thread_obj);
  int64_t out = st->obj;
  pthread_mutex_unlock(&s->mu);
  return out;
}

static int64_t scope_join_impl(int64_t scope_obj, int32_t timed, int64_t deadline_sec, int64_t deadline_nsec) {
  if (scope_obj == 0) jc_throw_null();
  jc_scope *s = scope_of(scope_obj);
  scope_require_owner(s);
  struct timespec ts;
  ts.tv_sec = (time_t)deadline_sec;
  ts.tv_nsec = (long)deadline_nsec;
  pthread_mutex_lock(&s->mu);
  while (s->finished_count < s->forked) {
    if (jc_thread_isInterrupted(jc_thread_current())) {
      pthread_mutex_unlock(&s->mu);
      jc_thread_interrupted_clear();
      scope_throw_interrupted();
      return scope_obj;
    }
    if (timed) {
      int rc = jc_cond_timedwait(&s->cv, &s->mu, &ts);
      if (rc == ETIMEDOUT) {
        pthread_mutex_unlock(&s->mu);
        jc_class *k = jc_class_for_name("java/util/concurrent/TimeoutException");
        if (k == NULL) k = jc_class_for_name("java/lang/RuntimeException");
        jc_throw_class(k, "Timed out waiting for subtasks");
        return scope_obj;
      }
    } else {
      struct timespec poll;
      clock_gettime(CLOCK_REALTIME, &poll);
      poll.tv_nsec += 50000000L;
      if (poll.tv_nsec >= 1000000000L) {
        poll.tv_sec++;
        poll.tv_nsec -= 1000000000L;
      }
      jc_cond_timedwait(&s->cv, &s->mu, &poll);
    }
  }
  s->joined = 1;
  jc_cond_broadcast(&s->cv);
  pthread_mutex_unlock(&s->mu);
  return scope_obj;
}

int64_t jc_scope_join(int64_t scope_obj) {
  return scope_join_impl(scope_obj, 0, 0, 0);
}

int64_t jc_scope_joinUntil(int64_t scope_obj, int64_t instant) {
  if (instant == 0) jc_throw_null();
  int64_t sec = jc_instant_getEpochSecond(instant);
  int32_t nano = jc_instant_getNano(instant);
  return scope_join_impl(scope_obj, 1, sec, nano);
}

void jc_scope_shutdown(int64_t scope_obj) {
  if (scope_obj == 0) jc_throw_null();
  jc_scope *s = scope_of(scope_obj);
  pthread_mutex_lock(&s->mu);
  if (s->state == 0) s->state = 1;
  scope_interrupt_unfinished_locked(s);
  jc_cond_broadcast(&s->cv);
  pthread_mutex_unlock(&s->mu);
}

int32_t jc_scope_isShutdown(int64_t scope_obj) {
  if (scope_obj == 0) jc_throw_null();
  jc_scope *s = scope_of(scope_obj);
  pthread_mutex_lock(&s->mu);
  int32_t v = s->state != 0;
  pthread_mutex_unlock(&s->mu);
  return v;
}

void jc_scope_close(int64_t scope_obj) {
  if (scope_obj == 0) jc_throw_null();
  jc_scope *s = scope_of(scope_obj);
  scope_require_owner(s);
  pthread_mutex_lock(&s->mu);
  if (s->state == 0) s->state = 1;
  scope_interrupt_unfinished_locked(s);
  jc_cond_broadcast(&s->cv);
  while (s->finished_count < s->forked) jc_cond_wait(&s->cv, &s->mu);
  pthread_mutex_unlock(&s->mu);
}

void jc_scope_ensureOwnerAndJoined(int64_t scope_obj) {
  if (scope_obj == 0) jc_throw_null();
  jc_scope *s = scope_of(scope_obj);
  pthread_mutex_lock(&s->mu);
  int32_t ok = scope_owner_ok(s) && (s->forked == 0 || s->joined);
  pthread_mutex_unlock(&s->mu);
  if (!scope_owner_ok(s)) scope_throw_state("Wrong thread");
  if (!ok) scope_throw_state("Owner did not join after forking subtasks");
}

int64_t jc_scope_exception(int64_t scope_obj) {
  if (scope_obj == 0) jc_throw_null();
  jc_scope *s = scope_of(scope_obj);
  pthread_mutex_lock(&s->mu);
  int64_t err = s->first_exception;
  pthread_mutex_unlock(&s->mu);
  return jc_optional_of_nullable(err);
}

void jc_scope_throwIfFailed(int64_t scope_obj) {
  jc_scope_ensureOwnerAndJoined(scope_obj);
  jc_scope *s = scope_of(scope_obj);
  pthread_mutex_lock(&s->mu);
  int64_t err = s->first_exception;
  pthread_mutex_unlock(&s->mu);
  if (err != 0) jc_throw(cf_wrap(err, "java/util/concurrent/ExecutionException"));
}

void jc_scope_throwIfFailedFn(int64_t scope_obj, int64_t fn) {
  jc_scope_ensureOwnerAndJoined(scope_obj);
  if (fn == 0) jc_throw_null();
  jc_scope *s = scope_of(scope_obj);
  pthread_mutex_lock(&s->mu);
  int64_t err = s->first_exception;
  pthread_mutex_unlock(&s->mu);
  if (err == 0) return;
  jc_class *iface = jc_class_for_name("java/util/function/Function");
  void *f = jc_itab_lookup(jc_class_of(fn), iface, "apply",
                           "(Ljava/lang/Object;)Ljava/lang/Object;");
  int64_t mapped = ((int64_t (*)(int64_t, int64_t))f)(fn, err);
  if (mapped != 0) jc_throw(mapped);
}

int64_t jc_scope_result(int64_t scope_obj) {
  jc_scope_ensureOwnerAndJoined(scope_obj);
  jc_scope *s = scope_of(scope_obj);
  pthread_mutex_lock(&s->mu);
  int32_t have = s->result_set;
  int64_t res = s->first_result;
  int64_t err = s->first_exception;
  pthread_mutex_unlock(&s->mu);
  if (have) return res;
  if (err != 0) jc_throw(cf_wrap(err, "java/util/concurrent/ExecutionException"));
  jc_throw_class(jc_class_for_name("java/util/NoSuchElementException"), "No result");
  return 0;
}

int64_t jc_scope_resultFn(int64_t scope_obj, int64_t fn) {
  jc_scope_ensureOwnerAndJoined(scope_obj);
  if (fn == 0) jc_throw_null();
  jc_scope *s = scope_of(scope_obj);
  pthread_mutex_lock(&s->mu);
  int32_t have = s->result_set;
  int64_t res = s->first_result;
  int64_t err = s->first_exception;
  pthread_mutex_unlock(&s->mu);
  if (have) return res;
  if (err != 0) {
    jc_class *iface = jc_class_for_name("java/util/function/Function");
    void *f = jc_itab_lookup(jc_class_of(fn), iface, "apply",
                             "(Ljava/lang/Object;)Ljava/lang/Object;");
    int64_t mapped = ((int64_t (*)(int64_t, int64_t))f)(fn, err);
    if (mapped != 0) jc_throw(mapped);
  }
  jc_throw_class(jc_class_for_name("java/util/NoSuchElementException"), "No result");
  return 0;
}

int64_t jc_scope_toString(int64_t scope_obj) {
  if (scope_obj == 0) jc_throw_null();
  jc_scope *s = scope_of(scope_obj);
  if (s->name != 0) return s->name;
  jc_class *k = jc_class_of(scope_obj);
  const char *kn = k != NULL && k->name != NULL ? k->name : "java.util.concurrent.StructuredTaskScope";
  char buf[256];
  size_t n = 0;
  for (size_t i = 0; kn[i] != '\0' && n + 1 < sizeof buf; i++)
    buf[n++] = kn[i] == '/' ? '.' : kn[i];
  char tail[32];
  snprintf(tail, sizeof tail, "@%x", (unsigned)((uintptr_t)scope_obj >> 4));
  for (size_t i = 0; tail[i] != '\0' && n + 1 < sizeof buf; i++) buf[n++] = tail[i];
  return jc_string_from_utf8(buf, (int32_t)n);
}

/* Subtask */

static const char *const jc_subtask_state_names[3] = {"UNAVAILABLE", "SUCCESS", "FAILED"};
static int64_t jc_subtask_state_cache[3];

int64_t jc_subtask_state_of(int32_t ordinal) {
  if (ordinal < 0 || ordinal > 2) return 0;
  if (jc_subtask_state_cache[ordinal] != 0) return jc_subtask_state_cache[ordinal];
  jc_class *k = jc_class_for_name("java/util/concurrent/StructuredTaskScope$Subtask$State");
  jc_object *o = (jc_object *)jc_alloc(k);
  const char *n = jc_subtask_state_names[ordinal];
  jc_enum_init((int64_t)(intptr_t)o, jc_string_from_utf8(n, (int32_t)strlen(n)), ordinal);
  jc_subtask_state_cache[ordinal] = (int64_t)(intptr_t)o;
  return jc_subtask_state_cache[ordinal];
}

int64_t jc_subtask_state_values(void) {
  jc_class *k = jc_class_for_name("[Ljava/util/concurrent/StructuredTaskScope$Subtask$State;");
  jc_array *a = (jc_array *)jc_newarray(k, 3, 8);
  for (int i = 0; i < 3; i++)
    *(int64_t *)(a->data + (size_t)i * 8) = jc_subtask_state_of(i);
  return (int64_t)(intptr_t)a;
}

int64_t jc_subtask_state_valueOf(int64_t str) {
  if (str == 0) jc_throw_null();
  for (int i = 0; i < 3; i++) {
    int64_t st = jc_subtask_state_of(i);
    if (jc_str_equals(jc_enum_name(st), str)) return st;
  }
  jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"), "No enum constant");
  return 0;
}

int64_t jc_subtask_task(int64_t o) { return subtask_state_of(o)->callable; }

int64_t jc_subtask_state(int64_t o) {
  jc_subtask_node *st = subtask_state_of(o);
  jc_scope *s = scope_of(st->scope_obj);
  pthread_mutex_lock(&s->mu);
  int32_t state = st->done ? st->state : 0;
  pthread_mutex_unlock(&s->mu);
  return jc_subtask_state_of(state);
}

int64_t jc_subtask_get(int64_t o) {
  jc_subtask_node *st = subtask_state_of(o);
  jc_scope *s = scope_of(st->scope_obj);
  pthread_mutex_lock(&s->mu);
  int32_t state = st->done ? st->state : 0;
  int64_t res = st->result;
  pthread_mutex_unlock(&s->mu);
  if (state != 1) scope_throw_state("Subtask did not complete with a result");
  return res;
}

int64_t jc_subtask_exception(int64_t o) {
  jc_subtask_node *st = subtask_state_of(o);
  jc_scope *s = scope_of(st->scope_obj);
  pthread_mutex_lock(&s->mu);
  int32_t state = st->done ? st->state : 0;
  int64_t err = st->error;
  pthread_mutex_unlock(&s->mu);
  if (state != 2) scope_throw_state("Subtask did not complete with an exception");
  return err;
}

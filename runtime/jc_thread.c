/* Threads, monitors and object wait/notify for jc compiled programs. */
#include "jc.h"

#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <sched.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifndef JC_NO_GC
#include <gc.h>
#endif

/* ---------------------------------------------------------------- monitors */

typedef struct jc_mon {
  void *obj;
  pthread_mutex_t mu;
  pthread_cond_t cv;
  pthread_t owner;
  int32_t count;
  struct jc_mon *next;
} jc_mon;

static pthread_mutex_t g_mon_table = PTHREAD_MUTEX_INITIALIZER;
static jc_mon *g_mons;

static jc_mon *mon_get(void *obj) {
  pthread_mutex_lock(&g_mon_table);
  jc_mon *m = g_mons;
  while (m != NULL && m->obj != obj) m = m->next;
  if (m == NULL) {
    m = (jc_mon *)GC_MALLOC(sizeof(jc_mon));
    memset(m, 0, sizeof *m);
    m->obj = obj;
    pthread_mutexattr_t attr;
    pthread_mutexattr_init(&attr);
    pthread_mutexattr_settype(&attr, PTHREAD_MUTEX_RECURSIVE);
    pthread_mutex_init(&m->mu, &attr);
    pthread_mutexattr_destroy(&attr);
    pthread_cond_init(&m->cv, NULL);
    m->next = g_mons;
    g_mons = m;
  }
  pthread_mutex_unlock(&g_mon_table);
  return m;
}

static void throw_state(const char *msg) {
  jc_class *k = jc_class_for_name("java/lang/IllegalMonitorStateException");
  if (k == NULL) k = jc_class_for_name("java/lang/RuntimeException");
  jc_throw_class(k, msg);
}

void jc_monitor_enter(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_mon *m = mon_get((void *)(intptr_t)o);
  if (pthread_mutex_trylock(&m->mu) == 0) {
    if (m->owner == pthread_self()) {
      m->count++;
    } else {
      m->owner = pthread_self();
      m->count = 1;
    }
    return;
  }
  pthread_mutex_lock(&m->mu);
  if (m->owner == pthread_self()) {
    m->count++;
  } else {
    m->owner = pthread_self();
    m->count = 1;
  }
}

void jc_monitor_exit(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_mon *m = mon_get((void *)(intptr_t)o);
  if (m->owner != pthread_self()) {
    throw_state("current thread is not owner");
    return;
  }
  if (--m->count <= 0) {
    m->count = 0;
    m->owner = 0;
  }
  pthread_mutex_unlock(&m->mu);
}

void jc_monitor_wait(int64_t o, int64_t millis) {
  if (o == 0) jc_throw_null();
  jc_mon *m = mon_get((void *)(intptr_t)o);
  if (m->owner != pthread_self()) {
    throw_state("current thread is not owner");
    return;
  }
  int32_t saved = m->count > 0 ? m->count : 1;
  m->owner = 0;
  m->count = 0;
  for (int32_t i = 1; i < saved; i++) pthread_mutex_unlock(&m->mu);
  if (millis < 0) {
    pthread_cond_wait(&m->cv, &m->mu);
  } else {
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    ts.tv_sec += (time_t)(millis / 1000);
    ts.tv_nsec += (long)((millis % 1000) * 1000000L);
    if (ts.tv_nsec >= 1000000000L) {
      ts.tv_sec++;
      ts.tv_nsec -= 1000000000L;
    }
    pthread_cond_timedwait(&m->cv, &m->mu, &ts);
  }
  for (int32_t i = 1; i < saved; i++) pthread_mutex_lock(&m->mu);
  m->owner = pthread_self();
  m->count = saved;
}

void jc_monitor_wait2(int64_t o, int64_t millis, int32_t nanos) {
  (void)nanos;
  jc_monitor_wait(o, millis);
}

void jc_monitor_notify(int64_t o, int32_t all) {
  if (o == 0) jc_throw_null();
  jc_mon *m = mon_get((void *)(intptr_t)o);
  if (m->owner != pthread_self()) {
    throw_state("current thread is not owner");
    return;
  }
  if (all) {
    pthread_cond_broadcast(&m->cv);
  } else {
    pthread_cond_signal(&m->cv);
  }
}

/* ----------------------------------------------------------------- threads */

typedef struct jc_thread {
  pthread_t tid;
  int64_t target;
  int64_t runnable;
  int64_t name;
  int64_t id;
  int64_t uncaught_handler;
  int32_t started;
  int32_t alive;
  int32_t interrupted;
  int32_t daemon;
  int32_t ever_started;
  int32_t name_seq;
  int32_t _pad;
  struct jc_thread *next;
} jc_thread;

static _Thread_local int64_t g_current;
static pthread_mutex_t g_threads_lock = PTHREAD_MUTEX_INITIALIZER;
static int64_t g_next_id;
static int32_t g_next_name;
static int64_t g_default_uncaught_handler;
static pthread_mutex_t g_handler_lock = PTHREAD_MUTEX_INITIALIZER;

static jc_run_entry *g_runs;
static int32_t g_run_count;

void jc_register_run_entries(jc_run_entry *entries, int32_t count) {
  g_runs = entries;
  g_run_count = count;
}

static int64_t str_new(const char *bytes) {
  return jc_string_from_utf8(bytes, (int32_t)strlen(bytes));
}

static jc_thread *thread_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_thread **slot = (jc_thread **)((char *)(intptr_t)o + 8);
  if (*slot == NULL) {
    jc_thread *t = (jc_thread *)GC_MALLOC(sizeof(jc_thread));
    memset(t, 0, sizeof *t);
    t->target = o;
    t->id = __sync_add_and_fetch(&g_next_id, 1);
    t->name_seq = -1;
    *slot = t;
  }
  return *slot;
}

static void thread_init(int64_t o, int64_t runnable, int64_t name) {
  if (o == 0) jc_throw_null();
  jc_thread *t = thread_of(o);
  t->target = o;
  t->runnable = runnable;
  if (name != 0) t->name = name;
  if (t->name_seq < 0) t->name_seq = __sync_fetch_and_add(&g_next_name, 1);
}

void jc_thread_init(int64_t o) { thread_init(o, 0, 0); }
void jc_thread_init_r(int64_t o, int64_t runnable) { thread_init(o, runnable, 0); }
void jc_thread_init_name(int64_t o, int64_t name) { thread_init(o, 0, name); }
void jc_thread_init_rn(int64_t o, int64_t runnable, int64_t name) { thread_init(o, runnable, name); }

static void call_run(void *fn, int64_t target) { ((void (*)(int64_t))fn)(target); }

static void dispatch_run(int64_t t) {
  jc_class *k = jc_class_of(t);
  for (jc_class *c = k; c != NULL; c = c->super) {
    for (int32_t i = 0; i < g_run_count; i++) {
      if (g_runs[i].klass == c) {
        call_run(g_runs[i].fn, t);
        return;
      }
    }
  }
  int64_t r = thread_of(t)->runnable;
  if (r != 0) {
    jc_class *rk = jc_class_of(r);
    void *fn = jc_itab_lookup(rk, jc_class_for_name("java/lang/Runnable"), "run", "()V");
    if (fn != NULL) call_run(fn, r);
  }
}

static void *thread_main(void *arg) {
  jc_thread *t = (jc_thread *)arg;
  g_current = t->target;
  jc_run_caught(dispatch_run, t->target);
  t->alive = 0;
  return NULL;
}

/* Creating threads through the collector registers their stacks, so the
 * conservative GC can scan every live thread. */
static int thread_create(pthread_t *tid, jc_thread *t) {
#ifndef JC_NO_GC
  return GC_pthread_create(tid, NULL, thread_main, t);
#else
  return pthread_create(tid, NULL, thread_main, t);
#endif
}

static int thread_join_tid(pthread_t tid) {
#ifndef JC_NO_GC
  return GC_pthread_join(tid, NULL);
#else
  return pthread_join(tid, NULL);
#endif
}

void jc_thread_start(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_thread *t = thread_of(o);
  if (t->started) {
    jc_class *k = jc_class_for_name("java/lang/IllegalThreadStateException");
    if (k == NULL) k = jc_class_for_name("java/lang/RuntimeException");
    jc_throw_class(k, "Thread already started");
    return;
  }
  t->started = 1;
  t->ever_started = 1;
  t->alive = 1;
  if (thread_create(&t->tid, t) != 0) {
    t->alive = 0;
    return;
  }
}

static void thread_join(jc_thread *t, int32_t timed, int64_t millis) {
  if (!t->started || pthread_equal(t->tid, pthread_self())) return;
  if (!timed) {
    thread_join_tid(t->tid);
    t->alive = 0;
    t->started = 0;
    return;
  }
  struct timespec ts;
  ts.tv_sec = (time_t)(millis / 1000);
  ts.tv_nsec = (long)((millis % 1000) * 1000000L);
  while (t->alive) {
    if (ts.tv_sec == 0 && ts.tv_nsec <= 0) return;
    struct timespec req;
    req.tv_sec = 0;
    req.tv_nsec = 1000000L;
    nanosleep(&req, NULL);
    if (ts.tv_nsec >= 1000000L) {
      ts.tv_nsec -= 1000000L;
    } else if (ts.tv_sec > 0) {
      ts.tv_sec--;
      ts.tv_nsec += 1000000000L - 1000000L;
    } else {
      return;
    }
  }
  thread_join_tid(t->tid);
  t->started = 0;
}

void jc_thread_join(int64_t o) { thread_join(thread_of(o), 0, 0); }
void jc_thread_join_ms(int64_t o, int64_t millis) {
  if (millis <= 0) {
    thread_join(thread_of(o), 0, 0);
    return;
  }
  thread_join(thread_of(o), 1, millis);
}

void jc_thread_sleep(int64_t millis) {
  if (millis <= 0) {
    sched_yield();
    return;
  }
  struct timespec req;
  req.tv_sec = (time_t)(millis / 1000);
  req.tv_nsec = (long)((millis % 1000) * 1000000L);
  while (nanosleep(&req, &req) != 0 && errno == EINTR) {
  }
}

void jc_thread_sleep2(int64_t millis, int32_t nanos) {
  (void)nanos;
  jc_thread_sleep(millis);
}

int64_t jc_thread_current(void) {
  if (g_current != 0) return g_current;
  jc_class *k = jc_class_for_name("java/lang/Thread");
  if (k == NULL) return 0;
  int64_t o = (int64_t)(intptr_t)jc_alloc(k);
  jc_thread *t = thread_of(o);
  t->alive = 1;
  t->started = 1;
  t->id = 1;
  t->name = str_new("main");
  t->tid = pthread_self();
  g_current = o;
  return o;
}

int64_t jc_thread_getName(int64_t o) {
  jc_thread *t = thread_of(o);
  if (t->name != 0) return t->name;
  char buf[64];
  long long n = t->name_seq >= 0 ? (long long)t->name_seq : (long long)(t->id > 0 ? t->id - 1 : 0);
  snprintf(buf, sizeof buf, "Thread-%lld", n);
  t->name = str_new(buf);
  return t->name;
}

void jc_thread_setName(int64_t o, int64_t name) {
  if (name == 0) jc_throw_null();
  thread_of(o)->name = name;
}

int32_t jc_thread_isAlive(int64_t o) { return thread_of(o)->alive; }

void jc_thread_interrupt(int64_t o) { thread_of(o)->interrupted = 1; }

int32_t jc_thread_isInterrupted(int64_t o) { return thread_of(o)->interrupted; }

int32_t jc_thread_interrupted_clear(void) {
  jc_thread *t = thread_of(jc_thread_current());
  int32_t was = t->interrupted;
  t->interrupted = 0;
  return was;
}

int64_t jc_thread_id(int64_t o) { return thread_of(o)->id; }

void jc_thread_yield(void) { sched_yield(); }

void jc_thread_setDaemon(int64_t o, int32_t v) { thread_of(o)->daemon = v; }

int32_t jc_thread_isDaemon(int64_t o) { return thread_of(o)->daemon; }

void jc_thread_noop(int64_t o) { (void)o; }

void jc_thread_setDefaultUncaughtExceptionHandler(int64_t h) {
  pthread_mutex_lock(&g_handler_lock);
  g_default_uncaught_handler = h;
  pthread_mutex_unlock(&g_handler_lock);
}

int64_t jc_thread_getDefaultUncaughtExceptionHandler(void) {
  pthread_mutex_lock(&g_handler_lock);
  int64_t h = g_default_uncaught_handler;
  pthread_mutex_unlock(&g_handler_lock);
  return h;
}

void jc_thread_setUncaughtExceptionHandler(int64_t o, int64_t h) {
  if (o == 0) jc_throw_null();
  thread_of(o)->uncaught_handler = h;
}

int64_t jc_thread_getUncaughtExceptionHandler(int64_t o) {
  if (o == 0) jc_throw_null();
  return thread_of(o)->uncaught_handler;
}

int32_t jc_thread_wasStarted(int64_t o) {
  if (o == 0) jc_throw_null();
  return thread_of(o)->ever_started;
}

void jc_thread_run_hook(int64_t o) {
  if (o == 0) return;
  jc_thread *t = thread_of(o);
  int64_t prev = g_current;
  g_current = o;
  t->alive = 1;
  jc_run_caught(dispatch_run, o);
  t->alive = 0;
  g_current = prev;
}

int32_t jc_thread_priority(int64_t o) {
  (void)o;
  return 5;
}

int32_t jc_thread_holds_lock(int64_t o) {
  if (o == 0) return 0;
  jc_mon *m = mon_get((void *)(intptr_t)o);
  return m->owner == pthread_self();
}

/* ------------------------------------------------ monitor helpers (locks) */

int32_t jc_monitor_tryenter(int64_t o) {
  if (o == 0) return 0;
  jc_mon *m = mon_get((void *)(intptr_t)o);
  if (pthread_mutex_trylock(&m->mu) == 0) {
    if (m->owner == pthread_self()) {
      m->count++;
    } else {
      m->owner = pthread_self();
      m->count = 1;
    }
    return 1;
  }
  return 0;
}

int32_t jc_monitor_owned_by_current(int64_t o) {
  if (o == 0) return 0;
  jc_mon *m = mon_get((void *)(intptr_t)o);
  return m->owner == pthread_self();
}

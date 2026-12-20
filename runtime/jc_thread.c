/* Threads, monitors and object wait/notify for jc compiled programs. */
#include "jc.h"
#include "jc_gui.h"

#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <sched.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifndef _WIN32
#include <poll.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#else
#include <winsock2.h>
#include <windows.h>
#endif

#ifndef JC_NO_GC
#include <gc.h>
#endif

typedef struct jc_mon jc_mon;
typedef struct jc_group jc_group;
typedef struct jc_thread jc_thread;
typedef struct jc_tls_entry jc_tls_entry;

typedef struct jc_tls_entry {
  int64_t key;
  int64_t value;
  jc_tls_entry *next;
} jc_tls_entry;

typedef struct jc_thread {
  pthread_t tid;
  int64_t target;
  int64_t runnable;
  int64_t name;
  int64_t id;
  int64_t handler;
  int64_t context_loader;
  jc_group *group;
  jc_tls_entry *tls;
  void *scoped_bindings;
  int32_t started;
  int32_t alive;
  int32_t joined;
  int32_t interrupted;
  int32_t daemon;
  int32_t priority;
  int32_t ever_started;
  int32_t name_seq;
  int32_t park_permit;
  int32_t is_virtual;
  int32_t inherit_tls;
  pthread_mutex_t mu;
  pthread_cond_t cv;
  jc_mon *waiting_mon;
  jc_thread *joining;
  struct jc_thread *next;
} jc_thread;

typedef struct jc_mon_waiter {
  jc_thread *thread;
  int32_t notified;
  int32_t queued;
  struct jc_mon_waiter *prev;
  struct jc_mon_waiter *next;
} jc_mon_waiter;

struct jc_mon {
  void *obj;
  pthread_mutex_t mu;
  pthread_cond_t cv;
  pthread_cond_t wait_cv;
  uintptr_t owner;
  int32_t count;
  jc_mon_waiter *waiters;
  struct jc_mon *next;
};

typedef struct jc_group {
  int64_t object;
  int64_t name;
  jc_group *parent;
  int32_t daemon;
  int32_t max_priority;
  int32_t destroyed;
  struct jc_group *next;
} jc_group;

static JC_THREAD_LOCAL int64_t g_current;
static pthread_mutex_t g_threads_lock = PTHREAD_MUTEX_INITIALIZER;
static jc_thread *g_threads;
static int64_t g_next_id = 1;
static int64_t g_total_started;
static int32_t g_peak_threads;
static int32_t g_next_name;
static int64_t g_default_uncaught;
static pthread_mutex_t g_group_lock = PTHREAD_MUTEX_INITIALIZER;
static jc_group *g_system_group;
static jc_group *g_main_group;
static jc_group *g_virtual_group;
static jc_group *g_groups;

typedef struct jc_builder {
  int32_t is_virtual;
  int32_t pattern; /* 0 default, 1 fixed, 2 prefix+counter */
  int32_t inherit_tls;
  int32_t daemon; /* -1 inherit, 0 platform, 1 daemon */
  int32_t priority; /* 0 inherit */
  int64_t name;
  int64_t prefix;
  int64_t next_seq;
  int64_t handler;
  int64_t group;
  int64_t stack_size;
} jc_builder;

static jc_run_entry *g_runs;
static int32_t g_run_count;

void jc_register_run_entries(jc_run_entry *entries, int32_t count) {
  g_runs = entries;
  g_run_count = count;
}

static int64_t str_new(const char *bytes) {
  return jc_string_from_utf8(bytes, (int32_t)strlen(bytes));
}

static int32_t thread_is_interrupted(jc_thread *t) {
  return __atomic_load_n(&t->interrupted, __ATOMIC_SEQ_CST);
}

static int32_t thread_take_interrupted(jc_thread *t) {
  return __atomic_exchange_n(&t->interrupted, 0, __ATOMIC_SEQ_CST);
}

static void throw_interrupted(void) {
  jc_class *k = jc_class_for_name("java/lang/InterruptedException");
  if (k == NULL) k = jc_class_for_name("java/lang/Exception");
  jc_throw_class(k, NULL);
}

static void throw_illegal_thread_state(const char *msg) {
  jc_class *k = jc_class_for_name("java/lang/IllegalThreadStateException");
  if (k == NULL) k = jc_class_for_name("java/lang/IllegalArgumentException");
  if (k == NULL) k = jc_class_for_name("java/lang/RuntimeException");
  jc_throw_class(k, msg);
}

static void throw_illegal_arg(const char *msg) {
  jc_class *k = jc_class_for_name("java/lang/IllegalArgumentException");
  if (k == NULL) k = jc_class_for_name("java/lang/RuntimeException");
  jc_throw_class(k, msg);
}

static void deadline_from(struct timespec *ts, int64_t millis, int32_t nanos) {
  clock_gettime(CLOCK_REALTIME, ts);
  int64_t total_ns = (int64_t)ts->tv_nsec + ((millis % 1000) * 1000000LL) + nanos;
  ts->tv_sec += (time_t)(millis / 1000 + total_ns / 1000000000LL);
  ts->tv_nsec = (long)(total_ns % 1000000000LL);
}

/* ---------------------------------------------------------------- groups */

static jc_group *group_of_obj(int64_t o) {
  if (o == 0) return NULL;
  return *(jc_group **)((char *)(intptr_t)o + 8);
}

static int64_t group_obj_ensure(jc_group *g);

static jc_group *group_new_state(jc_group *parent, int64_t name) {
  jc_group *g = (jc_group *)GC_MALLOC(sizeof(jc_group));
  memset(g, 0, sizeof *g);
  g->name = name;
  g->parent = parent;
  g->daemon = parent != NULL ? parent->daemon : 0;
  g->max_priority = parent != NULL ? parent->max_priority : 10;
  g->next = g_groups;
  g_groups = g;
  return g;
}

static int64_t group_obj_ensure(jc_group *g) {
  if (g == NULL) return 0;
  if (g->object != 0) return g->object;
  jc_class *k = jc_class_for_name("java/lang/ThreadGroup");
  if (k == NULL) return 0;
  int64_t o = (int64_t)(intptr_t)jc_alloc(k);
  *(jc_group **)((char *)(intptr_t)o + 8) = g;
  g->object = o;
  return o;
}

static void ensure_root_groups_locked(void) {
  if (g_system_group == NULL) {
    g_system_group = group_new_state(NULL, str_new("system"));
    group_obj_ensure(g_system_group);
  }
  if (g_main_group == NULL) {
    g_main_group = group_new_state(g_system_group, str_new("main"));
    group_obj_ensure(g_main_group);
  }
  if (g_virtual_group == NULL) {
    g_virtual_group = group_new_state(g_system_group, str_new("VirtualThreads"));
    group_obj_ensure(g_virtual_group);
  }
}

static jc_group *virtual_group_state(void) {
  pthread_mutex_lock(&g_group_lock);
  ensure_root_groups_locked();
  jc_group *g = g_virtual_group;
  pthread_mutex_unlock(&g_group_lock);
  return g;
}

static jc_group *main_group_state(void) {
  pthread_mutex_lock(&g_group_lock);
  ensure_root_groups_locked();
  jc_group *g = g_main_group;
  pthread_mutex_unlock(&g_group_lock);
  return g;
}

static int32_t group_is_group_or_descendant(jc_group *root, jc_group *g) {
  for (; g != NULL; g = g->parent) {
    if (g == root) return 1;
  }
  return 0;
}

/* ----------------------------------------------------------------- thread state */

static jc_thread *thread_state_alloc(int64_t target, int64_t id) {
  jc_thread *t = (jc_thread *)GC_MALLOC(sizeof(jc_thread));
  memset(t, 0, sizeof *t);
  t->target = target;
  t->id = id;
  t->priority = 5;
  t->name_seq = -1;
  t->inherit_tls = 1;
  t->context_loader = jc_classloader_getSystem();
  pthread_mutex_init(&t->mu, NULL);
  pthread_cond_init(&t->cv, NULL);
  pthread_mutex_lock(&g_threads_lock);
  t->next = g_threads;
  g_threads = t;
  pthread_mutex_unlock(&g_threads_lock);
  return t;
}

static void mgmt_update_peak_locked(void) {
  int32_t alive = 0;
  for (jc_thread *t = g_threads; t; t = t->next)
    if (t->alive && !t->is_virtual) alive++;
  if (alive > g_peak_threads) g_peak_threads = alive;
}

static jc_thread *thread_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_thread **slot = (jc_thread **)((char *)(intptr_t)o + 8);
  if (*slot == NULL) {
    int64_t id = __sync_add_and_fetch(&g_next_id, 1);
    *slot = thread_state_alloc(o, id);
  }
  return *slot;
}

int64_t jc_thread_current(void) {
  if (g_current != 0) return g_current;
  jc_class *k = jc_class_for_name("java/lang/Thread");
  if (k == NULL) return 0;
  int64_t o = (int64_t)(intptr_t)jc_alloc(k);
  jc_thread *t = thread_state_alloc(o, 1);
  t->alive = 1;
  t->started = 1;
  t->daemon = 0;
  t->priority = 5;
  t->inherit_tls = 1;
  t->name = str_new("main");
  t->tid = pthread_self();
  t->group = main_group_state();
  *(jc_thread **)((char *)(intptr_t)o + 8) = t;
  g_current = o;
  pthread_mutex_lock(&g_threads_lock); g_total_started++; mgmt_update_peak_locked(); pthread_mutex_unlock(&g_threads_lock);
  return o;
}

static jc_thread *current_thread_state(void) {
  return thread_of(jc_thread_current());
}

int64_t jc_thread_current_get_raw(void) { return g_current; }
void jc_thread_current_set_raw(int64_t o) { g_current = o; }
uintptr_t jc_thread_current_token(void) {
  if (g_current == 0) return (uintptr_t)pthread_self();
  return (uintptr_t)thread_of(g_current);
}
static JC_THREAD_LOCAL void *tls_raw_scoped_bindings;
void *jc_thread_scoped_snapshot(void) {
  if (g_current == 0) return tls_raw_scoped_bindings;
  return thread_of(g_current)->scoped_bindings;
}
void jc_thread_scoped_restore(void *snap) {
  if (g_current == 0) {
    tls_raw_scoped_bindings = snap;
    return;
  }
  thread_of(g_current)->scoped_bindings = snap;
}
void jc_thread_scoped_set_for(int64_t thread_obj, void *snap) {
  if (thread_obj == 0) return;
  thread_of(thread_obj)->scoped_bindings = snap;
}

static int32_t thread_is_inheritable_local(int64_t key) {
  if (key == 0) return 0;
  for (jc_class *c = jc_class_of(key); c != NULL; c = c->super) {
    if (c->name != NULL && strcmp(c->name, "java/lang/InheritableThreadLocal") == 0)
      return 1;
  }
  return 0;
}

static void thread_copy_inheritable_tls(jc_thread *dst, jc_thread *src) {
  if (dst == NULL || src == NULL || !dst->inherit_tls) return;
  for (jc_tls_entry *e = src->tls; e != NULL; e = e->next) {
    if (!thread_is_inheritable_local(e->key)) continue;
    int64_t value = e->value;
    jc_class *kk = jc_class_of(e->key);
    if (kk != NULL && kk->vtable_len > 1 && kk->vtable != NULL &&
        kk->vtable[1] != NULL) {
      value = ((int64_t (*)(int64_t, int64_t))kk->vtable[1])(e->key, value);
    }
    jc_tls_entry *copy = (jc_tls_entry *)GC_MALLOC(sizeof(jc_tls_entry));
    copy->key = e->key;
    copy->value = value;
    copy->next = dst->tls;
    dst->tls = copy;
  }
}

int32_t jc_thread_tls_lookup(int64_t key, int64_t *out) {
  jc_thread *t = current_thread_state();
  for (jc_tls_entry *e = t->tls; e != NULL; e = e->next) {
    if (e->key == key) {
      if (out != NULL) *out = e->value;
      return 1;
    }
  }
  return 0;
}

void jc_thread_tls_store(int64_t key, int64_t value) {
  jc_thread *t = current_thread_state();
  for (jc_tls_entry *e = t->tls; e != NULL; e = e->next) {
    if (e->key == key) {
      e->value = value;
      return;
    }
  }
  jc_tls_entry *e = (jc_tls_entry *)GC_MALLOC(sizeof(jc_tls_entry));
  e->key = key;
  e->value = value;
  e->next = t->tls;
  t->tls = e;
}

void jc_thread_tls_delete(int64_t key) {
  jc_thread *t = current_thread_state();
  jc_tls_entry **pp = &t->tls;
  while (*pp != NULL) {
    if ((*pp)->key == key) {
      *pp = (*pp)->next;
      return;
    }
    pp = &(*pp)->next;
  }
}

int64_t jc_thread_register_worker(const char *prefix) {
  jc_frames_register_current();
  if (g_current != 0) return g_current;
  jc_class *k = jc_class_for_name("java/lang/Thread");
  if (k == NULL) return 0;
  int64_t o = (int64_t)(intptr_t)jc_alloc(k);
  int64_t id = __sync_add_and_fetch(&g_next_id, 1);
  jc_thread *t = thread_state_alloc(o, id);
  t->alive = 1;
  t->started = 1;
  t->daemon = 1;
  t->priority = 5;
  int32_t seq = __sync_add_and_fetch(&g_next_name, 1);
  char buf[128];
  snprintf(buf, sizeof buf, "%s-%d", prefix ? prefix : "worker", seq);
  t->name = str_new(buf);
  t->tid = pthread_self();
  t->group = main_group_state();
  *(jc_thread **)((char *)(intptr_t)o + 8) = t;
  g_current = o;
  pthread_mutex_lock(&g_threads_lock);
  g_total_started++;
  mgmt_update_peak_locked();
  pthread_mutex_unlock(&g_threads_lock);
  return o;
}

void jc_thread_worker_exit(void) {
  if (g_current == 0) return;
  jc_thread *t = thread_of(g_current);
  pthread_mutex_lock(&t->mu);
  t->alive = 0;
  jc_cond_broadcast(&t->cv);
  pthread_mutex_unlock(&t->mu);
  g_current = 0;
}

/* Interruptible fd wait used by blocking I/O paths. Returns 1 when readable,
 * 0 when the socket receive timeout elapsed, and throws InterruptedException
 * after clearing the interrupt flag when the current thread is interrupted. */
static int64_t mono_ms(void) {
  struct timespec ts;
#ifdef CLOCK_MONOTONIC
  clock_gettime(CLOCK_MONOTONIC, &ts);
#else
  clock_gettime(CLOCK_REALTIME, &ts);
#endif
  return (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

static int32_t fd_timeout_ms(int64_t fd) {
#ifdef _WIN32
  (void)fd;
  return 0;
#else
  struct timeval tv;
  socklen_t len = sizeof tv;
  if (getsockopt((int)fd, SOL_SOCKET, SO_RCVTIMEO, &tv, &len) == 0) {
    int64_t ms = (int64_t)tv.tv_sec * 1000 + (tv.tv_usec + 999) / 1000;
    return ms > 0 ? (int32_t)ms : 0;
  }
  return 0;
#endif
}

int32_t jc_thread_wait_readable(int64_t fd) {
  if (fd < 0) return 1;
  int32_t timeout = fd_timeout_ms(fd);
  int64_t deadline = timeout > 0 ? mono_ms() + timeout : 0;
  for (;;) {
    jc_thread *cur = g_current != 0 ? thread_of(g_current) : NULL;
    if (cur != NULL && thread_is_interrupted(cur)) {
      thread_take_interrupted(cur);
      throw_interrupted();
      return 1;
    }
    int32_t wait_ms = 10;
    if (deadline != 0) {
      int64_t left = deadline - mono_ms();
      if (left <= 0) return 0;
      if (left < wait_ms) wait_ms = (int32_t)left;
      if (wait_ms < 1) wait_ms = 1;
    }
    int32_t is_v = jc_vthread_active();
    int32_t poll_ms = is_v ? 0 : wait_ms;
#ifdef _WIN32
    fd_set rfds;
    FD_ZERO(&rfds);
    FD_SET((SOCKET)(intptr_t)fd, &rfds);
    struct timeval tv;
    tv.tv_sec = poll_ms / 1000;
    tv.tv_usec = (poll_ms % 1000) * 1000;
    int r = select(0, &rfds, NULL, NULL, &tv);
    if (r > 0) return 1;
    if (r < 0) return 1;
    if (is_v) jc_vthread_park_ms(wait_ms);
#else
    struct pollfd pfd;
    pfd.fd = (int)fd;
    pfd.events = POLLIN;
    pfd.revents = 0;
    int r = poll(&pfd, 1, poll_ms);
    if (r > 0) return 1;
    if (r < 0 && errno != EINTR) return 1;
    if (r == 0 && is_v) jc_vthread_park_ms(wait_ms);
#endif
  }
}

/* ---------------------------------------------------------------- monitors */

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
    pthread_mutex_init(&m->mu, NULL);
    pthread_cond_init(&m->cv, NULL);
    pthread_cond_init(&m->wait_cv, NULL);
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

static void mon_waiter_unlink(jc_mon *m, jc_mon_waiter *w) {
  if (!w->queued) return;
  if (w->prev) w->prev->next = w->next;
  else if (m->waiters == w) m->waiters = w->next;
  if (w->next) w->next->prev = w->prev;
  w->prev = w->next = NULL;
  w->queued = 0;
}

void jc_monitor_enter(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_mon *m = mon_get((void *)(intptr_t)o);
  uintptr_t self = jc_thread_current_token();
  pthread_mutex_lock(&m->mu);
  while (m->count > 0 && m->owner != self) {
    jc_cond_wait(&m->cv, &m->mu);
  }
  if (m->owner == self) m->count++;
  else { m->owner = self; m->count = 1; }
  pthread_mutex_unlock(&m->mu);
}

void jc_monitor_exit(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_mon *m = mon_get((void *)(intptr_t)o);
  uintptr_t self = jc_thread_current_token();
  pthread_mutex_lock(&m->mu);
  if (m->owner != self) {
    pthread_mutex_unlock(&m->mu);
    throw_state("current thread is not owner");
    return;
  }
  if (--m->count <= 0) {
    m->count = 0;
    m->owner = 0;
    jc_cond_broadcast(&m->cv);
  }
  pthread_mutex_unlock(&m->mu);
}

void jc_monitor_wait2(int64_t o, int64_t millis, int32_t nanos) {
  if (o == 0) jc_throw_null();
  if (millis < 0) millis = 0;
  if (nanos < 0 || nanos > 999999) {
    throw_illegal_arg("nanosecond timeout value out of range");
    return;
  }
  jc_mon *m = mon_get((void *)(intptr_t)o);
  uintptr_t self = jc_thread_current_token();
  jc_thread *cur = g_current != 0 ? thread_of(g_current) : NULL;
  pthread_mutex_lock(&m->mu);
  if (m->owner != self) {
    pthread_mutex_unlock(&m->mu);
    throw_state("current thread is not owner");
    return;
  }
  if (cur != NULL && thread_is_interrupted(cur)) {
    pthread_mutex_unlock(&m->mu);
    thread_take_interrupted(cur);
    throw_interrupted();
    return;
  }
  int32_t saved = m->count > 0 ? m->count : 1;
  int32_t timed = (millis > 0 || nanos > 0);
  struct timespec ts;
  if (timed) deadline_from(&ts, millis, nanos);
  m->owner = 0;
  m->count = 0;
  jc_cond_broadcast(&m->cv);
  jc_mon_waiter w;
  memset(&w, 0, sizeof w);
  w.thread = cur;
  w.queued = 1;
  w.next = m->waiters;
  if (m->waiters) m->waiters->prev = &w;
  m->waiters = &w;
  if (cur != NULL) __atomic_store_n(&cur->waiting_mon, m, __ATOMIC_SEQ_CST);
  int32_t interrupted = 0, timedout = 0;
  for (;;) {
    if (cur != NULL && thread_is_interrupted(cur)) { interrupted = 1; break; }
    if (w.notified) break;
    if (timed) {
      if (jc_cond_timedwait(&m->wait_cv, &m->mu, &ts) == ETIMEDOUT) {
        timedout = 1;
        break;
      }
    } else {
      jc_cond_wait(&m->wait_cv, &m->mu);
    }
  }
  mon_waiter_unlink(m, &w);
  (void)timedout;
  if (cur != NULL) __atomic_store_n(&cur->waiting_mon, NULL, __ATOMIC_SEQ_CST);
  pthread_mutex_unlock(&m->mu);
  /* Reacquire monitor ownership restoring recursion count. */
  pthread_mutex_lock(&m->mu);
  while (m->count > 0 && m->owner != self) {
    jc_cond_wait(&m->cv, &m->mu);
  }
  if (m->owner == self) m->count += saved;
  else { m->owner = self; m->count = saved; }
  pthread_mutex_unlock(&m->mu);
  if (interrupted && cur != NULL) {
    thread_take_interrupted(cur);
    throw_interrupted();
  }
}

void jc_monitor_wait(int64_t o, int64_t millis) {
  jc_monitor_wait2(o, millis < 0 ? 0 : millis, 0);
}

void jc_monitor_notify(int64_t o, int32_t all) {
  if (o == 0) jc_throw_null();
  jc_mon *m = mon_get((void *)(intptr_t)o);
  uintptr_t self = jc_thread_current_token();
  pthread_mutex_lock(&m->mu);
  if (m->owner != self) {
    pthread_mutex_unlock(&m->mu);
    throw_state("current thread is not owner");
    return;
  }
  int32_t any = 0;
  if (all) {
    for (jc_mon_waiter *w = m->waiters; w != NULL; w = w->next) {
      w->notified = 1;
      w->queued = 0;
      w->prev = w->next = NULL;
      any = 1;
    }
    m->waiters = NULL;
    if (any) jc_cond_broadcast(&m->wait_cv);
  } else if (m->waiters != NULL) {
    jc_mon_waiter *w = m->waiters;
    m->waiters = w->next;
    if (m->waiters) m->waiters->prev = NULL;
    w->prev = w->next = NULL;
    w->queued = 0;
    w->notified = 1;
    any = 1;
    jc_cond_signal(&m->wait_cv);
  }
  (void)any;
  pthread_mutex_unlock(&m->mu);
}

/* ----------------------------------------------------------------- threads */

static void thread_init_common(int64_t o, int64_t group_obj, int64_t runnable, int64_t name) {
  if (o == 0) jc_throw_null();
  jc_thread *parent = current_thread_state();
  jc_thread *t = thread_of(o);
  t->target = o;
  t->runnable = runnable;
  if (name != 0) t->name = name;
  if (group_obj != 0) {
    jc_group *g = group_of_obj(group_obj);
    if (g == NULL) jc_throw_null();
    t->group = g;
  } else {
    t->group = parent->group != NULL ? parent->group : main_group_state();
  }
  t->daemon = parent->daemon;
  t->priority = parent->priority;
  if (t->group != NULL && t->priority > t->group->max_priority) {
    t->priority = t->group->max_priority;
  }
  if (t->priority < 1) t->priority = 1;
  t->context_loader = parent->context_loader;
  if (t->name_seq < 0) t->name_seq = __sync_fetch_and_add(&g_next_name, 1);
  t->inherit_tls = 1;
  thread_copy_inheritable_tls(t, parent);
}

void jc_thread_init(int64_t o) { thread_init_common(o, 0, 0, 0); }
void jc_thread_init_r(int64_t o, int64_t runnable) { thread_init_common(o, 0, runnable, 0); }
void jc_thread_init_name(int64_t o, int64_t name) { thread_init_common(o, 0, 0, name); }
void jc_thread_init_rn(int64_t o, int64_t runnable, int64_t name) {
  thread_init_common(o, 0, runnable, name);
}

void jc_thread_init_ex(int64_t o, int64_t group, int64_t runnable, int64_t name) {
  if (group == 0) jc_throw_null();
  thread_init_common(o, group, runnable, name);
}

void jc_thread_init_ex_stack(int64_t o, int64_t group, int64_t runnable, int64_t name,
                             int64_t stack_size) {
  (void)stack_size;
  if (group == 0) jc_throw_null();
  thread_init_common(o, group, runnable, name);
}

void jc_thread_init_group_name(int64_t o, int64_t group, int64_t name) {
  if (group == 0) jc_throw_null();
  thread_init_common(o, group, 0, name);
}

/* ------------------------------------------------------- Thread builders */

static jc_builder *builder_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_builder **slot = (jc_builder **)((char *)(intptr_t)o + 8);
  if (*slot == NULL) {
    *slot = (jc_builder *)GC_MALLOC(sizeof(jc_builder));
    memset(*slot, 0, sizeof(jc_builder));
    (*slot)->inherit_tls = 1;
    (*slot)->daemon = -1;
  }
  return *slot;
}

static int64_t new_builder_obj(int32_t is_virtual) {
  jc_class *k = jc_class_for_name(is_virtual ? "jc/VirtualThreadBuilder"
                                             : "jc/PlatformThreadBuilder");
  if (k == NULL) jc_throw_null();
  jc_object *o = (jc_object *)jc_alloc(k);
  jc_builder *b = (jc_builder *)GC_MALLOC(sizeof(jc_builder));
  memset(b, 0, sizeof *b);
  b->is_virtual = is_virtual;
  b->inherit_tls = 1;
  b->daemon = -1;
  *(jc_builder **)((char *)o + 8) = b;
  return (int64_t)(intptr_t)o;
}

int64_t jc_thread_ofVirtual(void) { return new_builder_obj(1); }
int64_t jc_thread_ofPlatform(void) { return new_builder_obj(0); }

int64_t jc_builder_name(int64_t o, int64_t name) {
  if (name == 0) jc_throw_null();
  jc_builder *b = builder_of(o);
  b->pattern = 1;
  b->name = name;
  return o;
}

int64_t jc_builder_name_seq(int64_t o, int64_t prefix, int64_t start) {
  if (prefix == 0) jc_throw_null();
  jc_builder *b = builder_of(o);
  b->pattern = 2;
  b->prefix = prefix;
  b->next_seq = start;
  return o;
}

int64_t jc_builder_inherit(int64_t o, int32_t v) {
  jc_builder *b = builder_of(o);
  b->inherit_tls = v != 0;
  return o;
}

int64_t jc_builder_uncaught(int64_t o, int64_t h) {
  jc_builder *b = builder_of(o);
  b->handler = h;
  return o;
}

int64_t jc_builder_group(int64_t o, int64_t g) {
  if (g == 0) jc_throw_null();
  jc_builder *b = builder_of(o);
  b->group = g;
  return o;
}

int64_t jc_builder_daemon0(int64_t o) {
  builder_of(o)->daemon = 1;
  return o;
}

int64_t jc_builder_daemon(int64_t o, int32_t v) {
  builder_of(o)->daemon = v != 0 ? 1 : 0;
  return o;
}

int64_t jc_builder_priority(int64_t o, int32_t p) {
  if (p < 1 || p > 10) {
    throw_illegal_arg("priority out of range");
    return o;
  }
  builder_of(o)->priority = p;
  return o;
}

int64_t jc_builder_stackSize(int64_t o, int64_t n) {
  if (n < 0) {
    throw_illegal_arg("negative stack size");
    return o;
  }
  builder_of(o)->stack_size = n;
  return o;
}

int64_t jc_builder_factory(int64_t o) {
  jc_builder *src = builder_of(o);
  int64_t out = new_builder_obj(src->is_virtual);
  jc_builder *dst = builder_of(out);
  *dst = *src;
  return out;
}

static int64_t builder_make_name(jc_builder *b, int32_t is_virtual) {
  if (b != NULL && b->pattern == 1) return b->name;
  if (b != NULL && b->pattern == 2) {
    long long seq = (long long)__sync_fetch_and_add(&b->next_seq, 1);
    int64_t sb = jc_sb_new();
    jc_sb_append_str(sb, b->prefix);
    jc_sb_append_str(sb, jc_long_to_string(seq));
    return jc_sb_to_string(sb);
  }
  if (is_virtual) return jc_string_from_utf8("", 0);
  return 0;
}

static void thread_init_from_builder(int64_t o, int64_t bo, int64_t runnable,
                                     int32_t default_virtual) {
  if (o == 0) jc_throw_null();
  jc_builder *b = bo != 0 ? builder_of(bo) : NULL;
  jc_thread *parent = current_thread_state();
  jc_thread *t = thread_of(o);
  t->is_virtual = b != NULL ? b->is_virtual : default_virtual;
  t->target = o;
  t->runnable = runnable;
  t->handler = b != NULL ? b->handler : 0;
  if (t->is_virtual) {
    t->daemon = 1;
    t->priority = 5;
    t->group = virtual_group_state();
  } else {
    t->daemon = (b != NULL && b->daemon >= 0) ? b->daemon : parent->daemon;
    t->priority = (b != NULL && b->priority > 0) ? b->priority : parent->priority;
    if (b != NULL && b->group != 0) {
      jc_group *g = group_of_obj(b->group);
      if (g == NULL) jc_throw_null();
      t->group = g;
    } else {
      t->group = parent->group != NULL ? parent->group : main_group_state();
    }
  }
  if (t->group != NULL && t->priority > t->group->max_priority)
    t->priority = t->group->max_priority;
  if (t->priority < 1) t->priority = 1;
  t->context_loader = parent->context_loader;
  t->inherit_tls = b != NULL ? b->inherit_tls : 1;
  t->name = builder_make_name(b, t->is_virtual);
  if (!t->is_virtual && t->name_seq < 0)
    t->name_seq = __sync_fetch_and_add(&g_next_name, 1);
  thread_copy_inheritable_tls(t, parent);
}

int64_t jc_builder_unstarted(int64_t bo, int64_t runnable) {
  if (bo == 0 || runnable == 0) jc_throw_null();
  jc_class *k = jc_class_for_name("java/lang/Thread");
  if (k == NULL) jc_throw_null();
  int64_t o = (int64_t)(intptr_t)jc_alloc(k);
  thread_init_from_builder(o, bo, runnable, builder_of(bo)->is_virtual);
  return o;
}

int64_t jc_builder_start(int64_t bo, int64_t runnable) {
  int64_t o = jc_builder_unstarted(bo, runnable);
  jc_thread_start(o);
  return o;
}

static int64_t new_virtual_thread(int64_t runnable) {
  if (runnable == 0) jc_throw_null();
  jc_class *k = jc_class_for_name("java/lang/Thread");
  if (k == NULL) jc_throw_null();
  int64_t o = (int64_t)(intptr_t)jc_alloc(k);
  thread_init_from_builder(o, 0, runnable, 1);
  return o;
}

int64_t jc_thread_startVirtualThread(int64_t runnable) {
  int64_t o = new_virtual_thread(runnable);
  jc_thread_start(o);
  return o;
}

int64_t jc_thread_new_virtual(int64_t runnable) {
  return new_virtual_thread(runnable);
}

int64_t jc_threadfactory_newThread(int64_t factory_obj, int64_t runnable) {
  if (factory_obj == 0 || runnable == 0) jc_throw_null();
  const char *fname = jc_class_of(factory_obj)->name;
  if (fname != NULL && (strcmp(fname, "jc/VirtualThreadBuilder") == 0 ||
                        strcmp(fname, "jc/PlatformThreadBuilder") == 0)) {
    return jc_builder_unstarted(factory_obj, runnable);
  }
  jc_class *iface = jc_class_for_name("java/util/concurrent/ThreadFactory");
  void *fn = jc_itab_lookup(jc_class_of(factory_obj), iface, "newThread",
                            "(Ljava/lang/Runnable;)Ljava/lang/Thread;");
  int64_t t = ((int64_t (*)(int64_t, int64_t))fn)(factory_obj, runnable);
  if (t == 0) jc_throw_null();
  return t;
}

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
  jc_frames_register_current();
  jc_stack_init_current();
  jc_safepoint_register_current();
  jc_run_caught(dispatch_run, t->target);
  jc_safepoint_unregister_current();
  pthread_mutex_lock(&t->mu);
  t->alive = 0;
  jc_cond_broadcast(&t->cv);
  pthread_mutex_unlock(&t->mu);
  return NULL;
}

void jc_thread_vthread_dispatch(int64_t target) {
  jc_run_caught(dispatch_run, target);
}

void jc_thread_vthread_finish(int64_t target) {
  jc_thread *t = thread_of(target);
  pthread_mutex_lock(&t->mu);
  t->alive = 0;
  jc_cond_broadcast(&t->cv);
  pthread_mutex_unlock(&t->mu);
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
  pthread_mutex_lock(&t->mu);
  if (t->started) {
    pthread_mutex_unlock(&t->mu);
    throw_illegal_thread_state("Thread already started");
    return;
  }
  t->started = 1;
  t->ever_started = 1;
  t->alive = 1;
  t->joined = 0;
  pthread_mutex_unlock(&t->mu);
  if (!t->is_virtual) {
    pthread_mutex_lock(&g_threads_lock); g_total_started++; mgmt_update_peak_locked(); pthread_mutex_unlock(&g_threads_lock);
  }
  if (t->is_virtual && jc_vthread_start(o)) return;
  if (t->is_virtual) {
    pthread_mutex_lock(&g_threads_lock); g_total_started++; pthread_mutex_unlock(&g_threads_lock);
  }
  if (thread_create(&t->tid, t) != 0) {
    pthread_mutex_lock(&t->mu);
    t->alive = 0;
    t->started = 0;
    jc_cond_broadcast(&t->cv);
    pthread_mutex_unlock(&t->mu);
  }
}

static void thread_join_impl(jc_thread *t, int32_t timed, int64_t millis, int32_t nanos) {
  if (millis < 0 || nanos < 0 || nanos > 999999) {
    throw_illegal_arg("timeout value out of range");
    return;
  }
  jc_thread *cur = current_thread_state();
  int32_t use_timeout = timed && (millis > 0 || nanos > 0);
  struct timespec deadline;
  if (use_timeout) deadline_from(&deadline, millis, nanos);
  int32_t interrupted = 0;
  pthread_mutex_lock(&t->mu);
  int32_t started = t->started;
  int32_t alive = t->alive;
  if (started && alive && t != cur) {
    __atomic_store_n(&cur->joining, t, __ATOMIC_SEQ_CST);
    for (;;) {
      if (thread_is_interrupted(cur)) {
        interrupted = 1;
        break;
      }
      if (!t->alive) break;
      if (!use_timeout) {
        jc_cond_wait(&t->cv, &t->mu);
      } else {
        int r = jc_cond_timedwait(&t->cv, &t->mu, &deadline);
        if (r == ETIMEDOUT) break;
      }
    }
    __atomic_store_n(&cur->joining, NULL, __ATOMIC_SEQ_CST);
    alive = t->alive;
  }
  pthread_mutex_unlock(&t->mu);
  if (interrupted) {
    thread_take_interrupted(cur);
    throw_interrupted();
    return;
  }
  if (started && !alive && t != cur && !t->is_virtual) {
    int32_t do_join = 0;
    pthread_mutex_lock(&t->mu);
    if (!t->joined) {
      t->joined = 1;
      do_join = 1;
    }
    pthread_mutex_unlock(&t->mu);
    if (do_join) thread_join_tid(t->tid);
  }
}

void jc_thread_join(int64_t o) { thread_join_impl(thread_of(o), 0, 0, 0); }

void jc_thread_join_ms(int64_t o, int64_t millis) {
  if (millis < 0) {
    throw_illegal_arg("timeout value is negative");
    return;
  }
  if (millis == 0) {
    thread_join_impl(thread_of(o), 0, 0, 0);
  } else {
    thread_join_impl(thread_of(o), 1, millis, 0);
  }
}

void jc_thread_join_nanos(int64_t o, int64_t millis, int32_t nanos) {
  if (millis < 0 || nanos < 0 || nanos > 999999) {
    throw_illegal_arg("timeout value out of range");
    return;
  }
  if (millis == 0 && nanos == 0) {
    thread_join_impl(thread_of(o), 0, 0, 0);
  } else {
    thread_join_impl(thread_of(o), 1, millis, nanos);
  }
}

/* Keep the optional JFR runtime out of binaries that never use JFR. */
#if defined(__GNUC__) || defined(__clang__)
int64_t jc_jfr_clock_ns(void) __attribute__((weak, visibility("hidden")));
void jc_jfr_on_thread_sleep(int64_t start_ns, int64_t end_ns) __attribute__((weak, visibility("hidden")));
#else
int64_t jc_jfr_clock_ns(void);
void jc_jfr_on_thread_sleep(int64_t start_ns, int64_t end_ns);
#endif

static int64_t jfr_sleep_clock_ns(void) {
  return jc_jfr_clock_ns ? jc_jfr_clock_ns() : 0;
}

static void jfr_on_thread_sleep(int64_t start_ns) {
  if (jc_jfr_on_thread_sleep) jc_jfr_on_thread_sleep(start_ns, jfr_sleep_clock_ns());
}

void jc_thread_sleep2(int64_t millis, int32_t nanos) {
  int64_t jfr_start_ns = jfr_sleep_clock_ns();
  if (millis < 0 || nanos < 0 || nanos > 999999) {
    throw_illegal_arg("timeout value out of range");
    return;
  }
  jc_thread *cur = current_thread_state();
  if (thread_is_interrupted(cur)) {
    thread_take_interrupted(cur);
    throw_interrupted();
    return;
  }
  if (millis == 0 && nanos == 0) {
    sched_yield();
    jfr_on_thread_sleep(jfr_start_ns);
    return;
  }
  struct timespec ts;
  deadline_from(&ts, millis, nanos);
  pthread_mutex_lock(&cur->mu);
  int32_t interrupted = 0;
  for (;;) {
    if (thread_is_interrupted(cur)) {
      interrupted = 1;
      break;
    }
    struct timespec now;
    clock_gettime(CLOCK_REALTIME, &now);
    if (now.tv_sec > ts.tv_sec ||
        (now.tv_sec == ts.tv_sec && now.tv_nsec >= ts.tv_nsec)) break;
    struct timespec slice = now;
    slice.tv_nsec += 10 * 1000 * 1000;
    if (slice.tv_nsec >= 1000 * 1000 * 1000) {
      slice.tv_sec++; slice.tv_nsec -= 1000 * 1000 * 1000;
    }
    int last = slice.tv_sec > ts.tv_sec ||
               (slice.tv_sec == ts.tv_sec && slice.tv_nsec >= ts.tv_nsec);
    if (last) slice = ts;
    int r = jc_cond_timedwait(&cur->cv, &cur->mu, &slice);
    if (r == 0) {
      if (thread_is_interrupted(cur)) {
        interrupted = 1;
        break;
      }
      continue;
    }
    if (r == ETIMEDOUT) {
      if (last) break;
      pthread_mutex_unlock(&cur->mu);
      jc_gui_main_pump();
      pthread_mutex_lock(&cur->mu);
      continue;
    }
    break;
  }
  if (!interrupted && thread_is_interrupted(cur)) interrupted = 1;
  pthread_mutex_unlock(&cur->mu);
  if (interrupted) {
    thread_take_interrupted(cur);
    throw_interrupted();
  }
  jfr_on_thread_sleep(jfr_start_ns);
}

void jc_thread_sleep(int64_t millis) { jc_thread_sleep2(millis, 0); }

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

int64_t jc_thread_toString(int64_t o) {
  jc_thread *t = thread_of(o);
  int64_t sb = jc_sb_new();
  if (t->is_virtual) {
    char buf[64];
    snprintf(buf, sizeof buf, "VirtualThread[#%lld", (long long)t->id);
    jc_sb_append_str(sb, str_new(buf));
    int64_t nm = jc_thread_getName(o);
    if (nm != 0 && jc_str_length(nm) > 0) {
      jc_sb_append_str(sb, str_new(","));
      jc_sb_append_str(sb, nm);
    }
    jc_sb_append_str(sb, str_new("]"));
    return jc_sb_to_string(sb);
  }
  jc_sb_append_str(sb, str_new("Thread["));
  jc_sb_append_str(sb, jc_thread_getName(o));
  char buf[64];
  snprintf(buf, sizeof buf, ",%d,", t->priority);
  jc_sb_append_str(sb, str_new(buf));
  if (t->group != NULL && t->group->name != 0) {
    jc_sb_append_str(sb, t->group->name);
  }
  jc_sb_append_str(sb, str_new("]"));
  return jc_sb_to_string(sb);
}

int32_t jc_thread_isAlive(int64_t o) {
  jc_thread *t = thread_of(o);
  return __atomic_load_n(&t->alive, __ATOMIC_SEQ_CST);
}

int32_t jc_thread_isVirtual(int64_t o) {
  if (o == 0) return 0;
  return thread_of(o)->is_virtual != 0;
}

void jc_thread_interrupt(int64_t o) {
  jc_thread *t = thread_of(o);
  pthread_mutex_lock(&t->mu);
  __atomic_store_n(&t->interrupted, 1, __ATOMIC_SEQ_CST);
  jc_cond_broadcast(&t->cv);
  jc_mon *m = __atomic_load_n(&t->waiting_mon, __ATOMIC_SEQ_CST);
  jc_thread *j = __atomic_load_n(&t->joining, __ATOMIC_SEQ_CST);
  pthread_mutex_unlock(&t->mu);
  if (m != NULL) {
    pthread_mutex_lock(&m->mu);
    jc_cond_broadcast(&m->cv);
    jc_cond_broadcast(&m->wait_cv);
    pthread_mutex_unlock(&m->mu);
  }
  if (j != NULL) {
    pthread_mutex_lock(&j->mu);
    jc_cond_broadcast(&j->cv);
    pthread_mutex_unlock(&j->mu);
  }
}

int32_t jc_thread_isInterrupted(int64_t o) {
  return thread_is_interrupted(thread_of(o));
}

int32_t jc_thread_interrupted_clear(void) {
  jc_thread *t = current_thread_state();
  return thread_take_interrupted(t);
}

int64_t jc_thread_id(int64_t o) { return thread_of(o)->id; }

void jc_thread_yield(void) {
  if (jc_vthread_active()) { jc_vthread_yield(); return; }
  sched_yield();
}

void jc_thread_current_mark_daemon(void) {
  jc_thread *t = current_thread_state();
  pthread_mutex_lock(&t->mu);
  t->daemon = 1;
  pthread_mutex_unlock(&t->mu);
}

void jc_thread_setDaemon(int64_t o, int32_t v) {
  jc_thread *t = thread_of(o);
  if (t->is_virtual) {
    if (!v) throw_illegal_arg("'false' not legal for virtual threads");
    return;
  }
  pthread_mutex_lock(&t->mu);
  if (t->alive) {
    pthread_mutex_unlock(&t->mu);
    throw_illegal_thread_state("cannot set daemon status of active thread");
    return;
  }
  t->daemon = v != 0;
  pthread_mutex_unlock(&t->mu);
}

int32_t jc_thread_isDaemon(int64_t o) { return thread_of(o)->daemon; }

void jc_thread_noop(int64_t o) { (void)o; }

int32_t jc_thread_priority(int64_t o) { return thread_of(o)->priority; }

void jc_thread_setPriority(int64_t o, int32_t p) {
  if (p < 1 || p > 10) {
    throw_illegal_arg("priority out of range");
    return;
  }
  jc_thread *t = thread_of(o);
  if (t->is_virtual) return;
  if (t->group != NULL && p > t->group->max_priority) p = t->group->max_priority;
  t->priority = p;
}

int64_t jc_thread_getThreadGroup(int64_t o) {
  jc_thread *t = thread_of(o);
  if (t->group == NULL) t->group = main_group_state();
  return group_obj_ensure(t->group);
}

void jc_thread_setContextClassLoader(int64_t o, int64_t loader) {
  thread_of(o)->context_loader = loader;
}

int64_t jc_thread_getContextClassLoader(int64_t o) {
  return thread_of(o)->context_loader;
}

static void call_uncaught_handler(int64_t handler, int64_t thread, int64_t exc) {
  if (handler == 0) return;
  jc_class *iface = jc_class_for_name("java/lang/Thread$UncaughtExceptionHandler");
  if (iface == NULL) return;
  void *fn = jc_itab_lookup_opt(jc_class_of(handler), iface, "uncaughtException",
                                "(Ljava/lang/Thread;Ljava/lang/Throwable;)V");
  if (fn != NULL) {
    jc_catch_call3(fn, handler, thread, exc);
  }
}

void jc_thread_dispatch_uncaught(int64_t thread_obj, int64_t exc) {
  if (thread_obj == 0) {
    jc_print_uncaught(0, exc);
    return;
  }
  jc_thread *t = thread_of(thread_obj);
  int64_t handler = t->handler;
  if (handler != 0) {
    call_uncaught_handler(handler, thread_obj, exc);
    return;
  }
  if (t->group != NULL) {
    int64_t gobj = group_obj_ensure(t->group);
    if (gobj != 0) {
      call_uncaught_handler(gobj, thread_obj, exc);
      return;
    }
  }
  int64_t def = jc_thread_getDefaultUncaughtExceptionHandler();
  if (def != 0) {
    call_uncaught_handler(def, thread_obj, exc);
    return;
  }
  jc_print_uncaught(thread_obj, exc);
}

void jc_thread_setUncaughtExceptionHandler(int64_t o, int64_t handler) {
  thread_of(o)->handler = handler;
}

int64_t jc_thread_getUncaughtExceptionHandler(int64_t o) {
  jc_thread *t = thread_of(o);
  if (t->handler != 0) return t->handler;
  if (t->group != NULL) return group_obj_ensure(t->group);
  return 0;
}

void jc_thread_setDefaultUncaughtExceptionHandler(int64_t handler) {
  pthread_mutex_lock(&g_threads_lock);
  g_default_uncaught = handler;
  pthread_mutex_unlock(&g_threads_lock);
}

int64_t jc_thread_getDefaultUncaughtExceptionHandler(void) {
  pthread_mutex_lock(&g_threads_lock);
  int64_t h = g_default_uncaught;
  pthread_mutex_unlock(&g_threads_lock);
  return h;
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

int32_t jc_thread_holds_lock(int64_t o) {
  if (o == 0) return 0;
  jc_mon *m = mon_get((void *)(intptr_t)o);
  return m->owner == jc_thread_current_token();
}

void jc_unsafe_unpark(int64_t o) {
  if (o == 0) return;
  jc_thread *t = thread_of(o);
  pthread_mutex_lock(&t->mu);
  t->park_permit = 1;
  jc_cond_broadcast(&t->cv);
  pthread_mutex_unlock(&t->mu);
}

void jc_unsafe_park(int32_t is_absolute, int64_t time) {
  jc_thread *cur = current_thread_state();
  pthread_mutex_lock(&cur->mu);
  if (cur->park_permit) {
    cur->park_permit = 0;
    pthread_mutex_unlock(&cur->mu);
    return;
  }
  if (thread_is_interrupted(cur)) {
    pthread_mutex_unlock(&cur->mu);
    return;
  }
  if (time < 0) {
    pthread_mutex_unlock(&cur->mu);
    return;
  }
  int32_t timed = time > 0;
  struct timespec ts;
  if (timed) {
    if (is_absolute) {
      clock_gettime(CLOCK_REALTIME, &ts);
      int64_t target_sec = time / 1000;
      int64_t target_ns = (time % 1000) * 1000000LL;
      ts.tv_sec = (time_t)target_sec;
      ts.tv_nsec = (long)target_ns;
    } else {
      int64_t millis = time / 1000000LL;
      int32_t nanos = (int32_t)(time % 1000000LL);
      deadline_from(&ts, millis, nanos);
    }
  }
  while (!cur->park_permit && !thread_is_interrupted(cur)) {
    if (!timed) {
      jc_cond_wait(&cur->cv, &cur->mu);
    } else {
      int r = jc_cond_timedwait(&cur->cv, &cur->mu, &ts);
      if (r == ETIMEDOUT) break;
      if (r != 0) break;
    }
  }
  if (cur->park_permit) cur->park_permit = 0;
  pthread_mutex_unlock(&cur->mu);
}

void jc_thread_shutdown(void) {
  jc_thread *cur = g_current != 0 ? thread_of(g_current) : NULL;
  for (;;) {
    jc_thread *target = NULL;
    pthread_mutex_lock(&g_threads_lock);
    for (jc_thread *t = g_threads; t != NULL; t = t->next) {
      if (t == cur || t->daemon) continue;
      if (__atomic_load_n(&t->alive, __ATOMIC_SEQ_CST) &&
          __atomic_load_n(&t->started, __ATOMIC_SEQ_CST)) {
        target = t;
        break;
      }
    }
    pthread_mutex_unlock(&g_threads_lock);
    if (target == NULL) break;
    pthread_mutex_lock(&target->mu);
    while (target->alive) jc_cond_wait(&target->cv, &target->mu);
    pthread_mutex_unlock(&target->mu);
  }
}

/* --------------------------------------------------------------- ThreadGroup */

void jc_threadgroup_init_name(int64_t o, int64_t name) {
  if (o == 0 || name == 0) jc_throw_null();
  jc_thread *cur = current_thread_state();
  jc_group *parent = cur->group != NULL ? cur->group : main_group_state();
  jc_group *g = group_new_state(parent, name);
  g->object = o;
  *(jc_group **)((char *)(intptr_t)o + 8) = g;
}

void jc_threadgroup_init(int64_t o, int64_t parent_obj, int64_t name) {
  if (o == 0 || parent_obj == 0 || name == 0) jc_throw_null();
  jc_group *parent = group_of_obj(parent_obj);
  if (parent == NULL) jc_throw_null();
  jc_group *g = group_new_state(parent, name);
  g->object = o;
  *(jc_group **)((char *)(intptr_t)o + 8) = g;
}

static jc_group *group_require(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_group *g = group_of_obj(o);
  if (g == NULL) jc_throw_null();
  return g;
}

int64_t jc_threadgroup_getName(int64_t o) {
  jc_group *g = group_require(o);
  return g->name;
}

int64_t jc_threadgroup_getParent(int64_t o) {
  jc_group *g = group_require(o);
  if (g->parent == NULL) return 0;
  return group_obj_ensure(g->parent);
}

static int32_t group_active_count(jc_group *g, int32_t recurse) {
  int32_t n = 0;
  pthread_mutex_lock(&g_threads_lock);
  for (jc_thread *t = g_threads; t != NULL; t = t->next) {
    if (!__atomic_load_n(&t->alive, __ATOMIC_SEQ_CST) || t->is_virtual) continue;
    if (t->group == NULL) continue;
    int32_t match = recurse ? group_is_group_or_descendant(g, t->group) : (t->group == g);
    if (match) n++;
  }
  pthread_mutex_unlock(&g_threads_lock);
  return n;
}

int32_t jc_threadgroup_activeCount(int64_t o) {
  jc_group *g = group_require(o);
  return group_active_count(g, 1);
}

int32_t jc_threadgroup_enumerate(int64_t o, int64_t arr, int32_t recurse) {
  jc_group *g = group_require(o);
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  int64_t *elems = (int64_t *)a->data;
  int32_t n = 0;
  pthread_mutex_lock(&g_threads_lock);
  for (jc_thread *t = g_threads; t != NULL && n < a->length; t = t->next) {
    if (!__atomic_load_n(&t->alive, __ATOMIC_SEQ_CST) || t->is_virtual) continue;
    if (t->group == NULL) continue;
    int32_t match = recurse ? group_is_group_or_descendant(g, t->group) : (t->group == g);
    if (match) elems[n++] = t->target;
  }
  pthread_mutex_unlock(&g_threads_lock);
  return n;
}

int32_t jc_threadgroup_isDaemon(int64_t o) { return group_require(o)->daemon; }

void jc_threadgroup_setDaemon(int64_t o, int32_t v) { group_require(o)->daemon = v != 0; }

void jc_threadgroup_destroy(int64_t o) {
  jc_group *g = group_require(o);
  if (g->destroyed) return;
  if (group_active_count(g, 1) > 0) {
    throw_illegal_thread_state("ThreadGroup is not empty");
    return;
  }
  if (g->parent != NULL) {
    jc_group **pp = &g->parent->next;
    (void)pp;
  }
  g->destroyed = 1;
}

int32_t jc_threadgroup_parentOf(int64_t o, int64_t child_obj) {
  jc_group *g = group_require(o);
  if (child_obj == 0) return 0;
  jc_group *child = group_of_obj(child_obj);
  if (child == NULL || child->parent == NULL) return 0;
  return group_is_group_or_descendant(g, child->parent);
}

int32_t jc_threadgroup_getMaxPriority(int64_t o) { return group_require(o)->max_priority; }

void jc_threadgroup_setMaxPriority(int64_t o, int32_t p) {
  if (p < 1 || p > 10) return;
  jc_group *g = group_require(o);
  if (g->parent != NULL && p > g->parent->max_priority) p = g->parent->max_priority;
  g->max_priority = p;
}

void jc_threadgroup_uncaughtException(int64_t o, int64_t thread_obj, int64_t exc) {
  jc_group *g = group_of_obj(o);
  if (g != NULL && g->parent != NULL) {
    int64_t pobj = group_obj_ensure(g->parent);
    if (pobj != 0) {
      jc_class *iface = jc_class_for_name("java/lang/Thread$UncaughtExceptionHandler");
      if (iface != NULL) {
        void *fn = jc_itab_lookup_opt(jc_class_of(pobj), iface, "uncaughtException",
                                      "(Ljava/lang/Thread;Ljava/lang/Throwable;)V");
        if (fn != NULL) {
          jc_catch_call3(fn, pobj, thread_obj, exc);
          return;
        }
      }
    }
  }
  int64_t def = jc_thread_getDefaultUncaughtExceptionHandler();
  if (def != 0) {
    call_uncaught_handler(def, thread_obj, exc);
    return;
  }
  jc_print_uncaught(thread_obj, exc);
}

int64_t jc_threadgroup_toString(int64_t o) {
  jc_group *g = group_require(o);
  int64_t sb = jc_sb_new();
  jc_sb_append_str(sb, str_new("java.lang.ThreadGroup[name="));
  if (g->name != 0) jc_sb_append_str(sb, g->name);
  jc_sb_append_str(sb, str_new(","));
  if (g->parent != NULL && g->parent->name != 0) {
    jc_sb_append_str(sb, str_new("parent="));
    jc_sb_append_str(sb, g->parent->name);
  } else {
    jc_sb_append_str(sb, str_new("maxpri="));
    char buf[32];
    snprintf(buf, sizeof buf, "%d", g->max_priority);
    jc_sb_append_str(sb, str_new(buf));
  }
  jc_sb_append_str(sb, str_new("]"));
  return jc_sb_to_string(sb);
}

void jc_threadgroup_interrupt(int64_t o) {
  jc_group *g = group_require(o);
  int64_t *targets = NULL;
  int32_t n = 0, cap = 0;
  pthread_mutex_lock(&g_threads_lock);
  for (jc_thread *t = g_threads; t != NULL; t = t->next) {
    if (!__atomic_load_n(&t->alive, __ATOMIC_SEQ_CST)) continue;
    if (t->group == NULL || !group_is_group_or_descendant(g, t->group)) continue;
    if (n == cap) {
      int32_t ncap = cap ? cap * 2 : 8;
      int64_t *grown = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)ncap);
      if (n > 0) memcpy(grown, targets, sizeof(int64_t) * (size_t)n);
      targets = grown;
      cap = ncap;
    }
    targets[n++] = t->target;
  }
  pthread_mutex_unlock(&g_threads_lock);
  for (int32_t i = 0; i < n; i++) jc_thread_interrupt(targets[i]);
}

/* ------------------------------------------------ monitor helpers (locks) */

int32_t jc_monitor_tryenter(int64_t o) {
  if (o == 0) return 0;
  jc_mon *m = mon_get((void *)(intptr_t)o);
  uintptr_t self = jc_thread_current_token();
  pthread_mutex_lock(&m->mu);
  int32_t ok = 0;
  if (m->count == 0 || m->owner == self) {
    if (m->owner == self) m->count++;
    else { m->owner = self; m->count = 1; }
    ok = 1;
  }
  pthread_mutex_unlock(&m->mu);
  return ok;
}

int32_t jc_monitor_owned_by_current(int64_t o) {
  if (o == 0) return 0;
  jc_mon *m = mon_get((void *)(intptr_t)o);
  return m->owner == jc_thread_current_token();
}


int64_t jc_mgmt_current_thread_id(void) { return jc_thread_id(jc_thread_current()); }
int32_t jc_mgmt_thread_count(void) {
  jc_thread_current(); pthread_mutex_lock(&g_threads_lock); int32_t n = 0;
  for (jc_thread *t = g_threads; t; t = t->next) if (t->alive && !t->is_virtual) n++;
  pthread_mutex_unlock(&g_threads_lock); return n;
}
int32_t jc_mgmt_daemon_thread_count(void) {
  jc_thread_current(); pthread_mutex_lock(&g_threads_lock); int32_t n = 0;
  for (jc_thread *t = g_threads; t; t = t->next) if (t->alive && t->daemon && !t->is_virtual) n++;
  pthread_mutex_unlock(&g_threads_lock); return n;
}
int64_t jc_mgmt_total_started_threads(void) {
  jc_thread_current(); pthread_mutex_lock(&g_threads_lock); int64_t n = g_total_started; pthread_mutex_unlock(&g_threads_lock); return n;
}
int32_t jc_mgmt_peak_threads(void) {
  jc_thread_current(); pthread_mutex_lock(&g_threads_lock); int32_t n = g_peak_threads; pthread_mutex_unlock(&g_threads_lock); return n;
}
void jc_mgmt_reset_peak_threads(void) {
  jc_thread_current(); pthread_mutex_lock(&g_threads_lock); int32_t n = 0;
  for (jc_thread *t = g_threads; t; t = t->next) if (t->alive && !t->is_virtual) n++;
  g_peak_threads = n; pthread_mutex_unlock(&g_threads_lock);
}
int32_t jc_mgmt_thread_ids(int64_t *out, int32_t max) {
  jc_thread_current(); pthread_mutex_lock(&g_threads_lock); int32_t n = 0;
  for (jc_thread *t = g_threads; t && n < max; t = t->next) if (t->alive && !t->is_virtual) out[n++] = t->id;
  pthread_mutex_unlock(&g_threads_lock); return n;
}
int32_t jc_mgmt_thread_snapshot(int64_t id, int64_t *name, int32_t *state, int32_t *daemon, int32_t *priority) {
  jc_thread_current(); int32_t found = 0; pthread_mutex_lock(&g_threads_lock);
  for (jc_thread *t = g_threads; t; t = t->next) {
    if (t->id != id || !t->alive) continue;
    found = 1;
    if (name) {
      if (t->name) *name = t->name;
      else { char b[64]; long long n = t->name_seq >= 0 ? (long long)t->name_seq : (long long)(t->id > 0 ? t->id - 1 : 0); snprintf(b, sizeof b, "Thread-%lld", n); *name = jc_string_from_utf8(b, (int32_t)strlen(b)); }
    }
    if (state) *state = (!t->ever_started && !t->alive) ? 0 : (!t->alive ? 5 : (t->waiting_mon ? 3 : 1));
    if (daemon) *daemon = t->daemon;
    if (priority) *priority = t->priority;
    break;
  }
  pthread_mutex_unlock(&g_threads_lock); return found;
}
int32_t jc_thread_snapshot_all(jc_thread_snapshot *out, int32_t max) {
  jc_thread_current();
  pthread_mutex_lock(&g_threads_lock);
  int32_t n = 0;
  for (jc_thread *t = g_threads; t != NULL && n < max; t = t->next) {
    if (!t->alive) continue;
    jc_thread_snapshot *s = &out[n++];
    memset(s, 0, sizeof *s);
    s->tid = t->started ? (uintptr_t)t->tid : 0;
    s->id = t->id;
    s->daemon = t->daemon;
    s->priority = t->priority;
    s->state = (!t->ever_started && !t->alive) ? 0 : (!t->alive ? 5 : (t->waiting_mon ? 3 : 1));
    s->object = t->target;
    s->waiting_on = t->waiting_mon != NULL ? (int64_t)(intptr_t)t->waiting_mon->obj : 0;
    if (t->name != 0) {
      jc_string *ns = (jc_string *)(intptr_t)t->name;
      int32_t k = 0;
      for (int32_t i = 0; i < ns->length && k < (int32_t)sizeof(s->name) - 1; i++) {
        uint32_t c = ns->chars[i];
        if (c < 0x80) s->name[k++] = (char)c;
        else if (c < 0x800) { s->name[k++] = (char)(0xC0 | (c >> 6)); if (k < (int32_t)sizeof(s->name)-1) s->name[k++] = (char)(0x80 | (c & 0x3F)); }
        else { s->name[k++] = (char)(0xE0 | (c >> 12)); if (k < (int32_t)sizeof(s->name)-1) s->name[k++] = (char)(0x80 | ((c >> 6) & 0x3F)); if (k < (int32_t)sizeof(s->name)-1) s->name[k++] = (char)(0x80 | (c & 0x3F)); }
      }
      s->name[k] = 0;
    } else {
      char b[64];
      long long seq = t->name_seq >= 0 ? (long long)t->name_seq : (long long)(t->id > 0 ? t->id - 1 : 0);
      snprintf(b, sizeof b, "Thread-%lld", seq);
      snprintf(s->name, sizeof s->name, "%s", b);
    }
  }
  pthread_mutex_unlock(&g_threads_lock);
  return n;
}
int64_t jc_mgmt_thread_obj_state(int64_t o) {
  if (!o) jc_throw_null(); jc_thread *t = thread_of(o); int32_t ord = 1;
  if (!t->ever_started && !t->alive) ord = 0; else if (!t->alive) ord = 5; else if (o == jc_thread_current()) ord = 1;
  return jc_mgmt_thread_state(ord);
}
int64_t jc_mgmt_current_thread_cpu_ns(void) { return jc_system_nanoTime(); }

int32_t jc_thread_owned_monitors(uintptr_t tid, int64_t *out, int32_t max) {
  if (tid == 0) return 0;
  /* Monitor owners are thread-state tokens, not OS thread ids. */
  uintptr_t token = 0;
  pthread_mutex_lock(&g_threads_lock);
  for (jc_thread *t = g_threads; t != NULL; t = t->next) {
    if (t->started && (uintptr_t)t->tid == tid) {
      token = (uintptr_t)t;
      break;
    }
  }
  pthread_mutex_unlock(&g_threads_lock);
  if (token == 0) return 0;
  int32_t n = 0;
  pthread_mutex_lock(&g_mon_table);
  for (jc_mon *m = g_mons; m != NULL; m = m->next) {
    if (m->obj == NULL) continue;
    if ((uintptr_t)m->owner != token) continue;
    if (out != NULL && n < max) out[n] = (int64_t)(intptr_t)m->obj;
    n++;
  }
  pthread_mutex_unlock(&g_mon_table);
  return n;
}

int64_t jc_mgmt_thread_stack_trace(int64_t id) {
  jc_thread_current();
  uintptr_t tid = 0;
  pthread_mutex_lock(&g_threads_lock);
  for (jc_thread *t = g_threads; t != NULL; t = t->next) {
    if (t->id == id && t->alive) {
      tid = t->started ? (uintptr_t)t->tid : 0;
      break;
    }
  }
  pthread_mutex_unlock(&g_threads_lock);
  if (id == jc_mgmt_current_thread_id()) return jc_current_stack_trace();
  return tid != 0 ? jc_frames_stack_trace_for(tid) : 0;
}

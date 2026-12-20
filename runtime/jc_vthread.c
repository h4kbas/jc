/* Continuation-based virtual-thread carrier multiplexing.
 *
 * On POSIX targets with ucontext we map virtual threads to user-space stacks
 * and multiplex them over a small carrier-thread pool.  Runtime blocking
 * primitives use the jc_cond_* wrappers below to suspend only the virtual
 * thread (not the carrier).  Platforms without ucontext retain the pthread
 * fallback and simply forward the wrappers to pthread_cond_*.
 */
#if !defined(_WIN32) && !defined(__ANDROID__) && \
    (defined(__linux__) || defined(__APPLE__))
#ifndef _XOPEN_SOURCE
#define _XOPEN_SOURCE 600
#endif
#endif
#include "jc.h"

#include <errno.h>
#include <pthread.h>
#include <sched.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#if !defined(_WIN32) && !defined(JC_PLATFORM_ANDROID) && \
    ((defined(__linux__) && defined(__GLIBC__)) || defined(__APPLE__))
#define JC_USE_UCONTEXT 1
#include <ucontext.h>
#else
#define JC_USE_UCONTEXT 0
#endif

#if !defined(_WIN32)
#include <unistd.h>
#endif

#ifndef JC_NO_GC
#include <gc.h>
#endif

extern int64_t jc_thread_current_get_raw(void);
extern void jc_thread_current_set_raw(int64_t o);
extern void jc_thread_vthread_dispatch(int64_t target);
extern void jc_thread_vthread_finish(int64_t target);

/* frame/stack TLS swap hooks */
extern jc_frame *jc_frames_get_current(void);
extern void jc_frames_set_current(jc_frame *f);
extern uintptr_t jc_stack_limit_get(void);
extern void jc_stack_limit_set(uintptr_t v);

#if JC_USE_UCONTEXT

enum {
  FIB_NEW = 0,
  FIB_RUNNING = 1,
  FIB_PARKING = 2,
  FIB_PARKED = 3,
  FIB_RUNNABLE = 4,
  FIB_DONE = 5
};

typedef struct jc_fiber {
  int64_t target;
  ucontext_t ctx;
  ucontext_t *sched_ctx;
  void *stack;
  size_t stack_size;
  int32_t status;
  int32_t wake_pending;
  int32_t wake_timed_out;
  int32_t yield_requested;
  int32_t timer_index;
  int64_t wake_at; /* CLOCK_MONOTONIC milliseconds, 0 = untimed */
  pthread_cond_t *wait_cv;
  struct jc_fiber *q_next;
  struct jc_fiber *wait_prev;
  struct jc_fiber *wait_next;
  struct jc_fiber *all_next;
  jc_frame *saved_frames;
  uintptr_t saved_stack_limit;
} jc_fiber;

#define JC_VTHREAD_STACK_BYTES (64u * 1024u)
#define JC_VTHREAD_STACK_RESERVE (12u * 1024u)

static pthread_mutex_t g_sched_mu = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t g_sched_cv = PTHREAD_COND_INITIALIZER;
static jc_fiber *g_run_head;
static jc_fiber *g_run_tail;
static jc_fiber *g_wait_head;
static jc_fiber *g_fibers;
static jc_fiber **g_timer_heap;
static int32_t g_timer_len;
static int32_t g_timer_cap;
static int32_t g_carriers_started;

static JC_THREAD_LOCAL jc_fiber *tls_running_fiber;

static int64_t mono_ms(void) {
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

static void sched_lock(void) { pthread_mutex_lock(&g_sched_mu); }
static void sched_unlock(void) { pthread_mutex_unlock(&g_sched_mu); }

/* --------------------------------------------------------- timer heap */
static void timer_swap(int32_t a, int32_t b) {
  jc_fiber *t = g_timer_heap[a];
  g_timer_heap[a] = g_timer_heap[b];
  g_timer_heap[b] = t;
  g_timer_heap[a]->timer_index = a;
  g_timer_heap[b]->timer_index = b;
}

static void timer_up(int32_t i) {
  while (i > 0) {
    int32_t p = (i - 1) / 2;
    if (g_timer_heap[p]->wake_at <= g_timer_heap[i]->wake_at) break;
    timer_swap(p, i);
    i = p;
  }
}

static void timer_down(int32_t i) {
  for (;;) {
    int32_t l = i * 2 + 1, r = l + 1, m = i;
    if (l < g_timer_len && g_timer_heap[l]->wake_at < g_timer_heap[m]->wake_at) m = l;
    if (r < g_timer_len && g_timer_heap[r]->wake_at < g_timer_heap[m]->wake_at) m = r;
    if (m == i) break;
    timer_swap(i, m);
    i = m;
  }
}

static void timer_remove(jc_fiber *f) {
  int32_t i = f->timer_index;
  if (i < 0 || i >= g_timer_len || g_timer_heap[i] != f) {
    f->timer_index = -1;
    return;
  }
  int32_t last = --g_timer_len;
  f->timer_index = -1;
  if (i != last) {
    jc_fiber *moved = g_timer_heap[last];
    g_timer_heap[i] = moved;
    moved->timer_index = i;
    if (i > 0 && moved->wake_at < g_timer_heap[(i - 1) / 2]->wake_at) timer_up(i);
    else timer_down(i);
  }
}

static void timer_insert(jc_fiber *f) {
  if (f->timer_index >= 0) timer_remove(f);
  if (g_timer_len == g_timer_cap) {
    int32_t nc = g_timer_cap ? g_timer_cap * 2 : 64;
    jc_fiber **nh = (jc_fiber **)GC_MALLOC(sizeof(jc_fiber *) * (size_t)nc);
    if (g_timer_len > 0)
      memcpy(nh, g_timer_heap, sizeof(jc_fiber *) * (size_t)g_timer_len);
    g_timer_heap = nh;
    g_timer_cap = nc;
  }
  int32_t i = g_timer_len++;
  g_timer_heap[i] = f;
  f->timer_index = i;
  timer_up(i);
}

/* --------------------------------------------------------- wait lists */
static void wait_add(jc_fiber *f, pthread_cond_t *cv) {
  f->wait_cv = cv;
  f->wait_prev = NULL;
  f->wait_next = g_wait_head;
  if (g_wait_head) g_wait_head->wait_prev = f;
  g_wait_head = f;
}

static void wait_remove(jc_fiber *f) {
  if (f->wait_cv == NULL) return;
  if (f->wait_prev) f->wait_prev->wait_next = f->wait_next;
  else g_wait_head = f->wait_next;
  if (f->wait_next) f->wait_next->wait_prev = f->wait_prev;
  f->wait_prev = f->wait_next = NULL;
  f->wait_cv = NULL;
}

static void run_push_locked(jc_fiber *f) {
  f->q_next = NULL;
  if (g_run_tail) g_run_tail->q_next = f;
  else g_run_head = f;
  g_run_tail = f;
  pthread_cond_signal(&g_sched_cv);
}

static jc_fiber *run_pop_locked(void) {
  jc_fiber *f = g_run_head;
  if (!f) return NULL;
  g_run_head = f->q_next;
  if (!g_run_head) g_run_tail = NULL;
  f->q_next = NULL;
  return f;
}

static void fiber_wake_locked(jc_fiber *f, int32_t timed_out) {
  wait_remove(f);
  if (timed_out) f->wake_timed_out = 1;
  else f->wake_timed_out = 0;
  if (f->status == FIB_PARKING) {
    f->wake_pending = 1;
  } else if (f->status == FIB_PARKED) {
    timer_remove(f);
    f->status = FIB_RUNNABLE;
    run_push_locked(f);
  }
}

/* --------------------------------------------------------- fiber entry */
static void fiber_entry_lo(uint32_t lo, uint32_t hi) {
  uintptr_t p = ((uintptr_t)hi << 32) | (uintptr_t)lo;
  jc_fiber *f = (jc_fiber *)p;
  jc_thread_vthread_dispatch(f->target);
  sched_lock();
  f->status = FIB_DONE;
  sched_unlock();
  swapcontext(&f->ctx, f->sched_ctx);
  /* never resumed */
  for (;;) sched_yield();
}

static jc_fiber *fiber_create(int64_t target) {
  jc_fiber *f = (jc_fiber *)GC_MALLOC(sizeof(jc_fiber));
  if (f == NULL) return NULL;
  memset(f, 0, sizeof *f);
  f->target = target;
  f->stack_size = JC_VTHREAD_STACK_BYTES;
  void *raw = GC_MALLOC(f->stack_size + 16);
  if (raw == NULL) return NULL;
  uintptr_t base = ((uintptr_t)raw + 15u) & ~(uintptr_t)15u;
  f->stack = (void *)base;
  f->status = FIB_RUNNABLE;
  f->timer_index = -1;
  f->saved_frames = NULL;
  f->saved_stack_limit = base + JC_VTHREAD_STACK_RESERVE;
  if (getcontext(&f->ctx) != 0) return NULL;
  f->ctx.uc_stack.ss_sp = f->stack;
  f->ctx.uc_stack.ss_size = f->stack_size;
  f->ctx.uc_link = NULL;
  uintptr_t p = (uintptr_t)f;
  makecontext(&f->ctx, (void (*)(void))fiber_entry_lo, 2,
              (uint32_t)(p & 0xffffffffu), (uint32_t)(p >> 32));
  sched_lock();
  f->all_next = g_fibers;
  g_fibers = f;
  run_push_locked(f);
  sched_unlock();
  return f;
}

/* --------------------------------------------------------- carriers */
static void *carrier_main(void *arg) {
  (void)arg;
  jc_frames_register_current();
  jc_stack_init_current();
  jc_safepoint_register_current();
  const uintptr_t carrier_stack_limit = jc_stack_limit_get();
  ucontext_t sched_ctx;
  for (;;) {
    sched_lock();
    int64_t now = mono_ms();
    while (g_timer_len > 0 && g_timer_heap[0]->wake_at <= now) {
      jc_fiber *f = g_timer_heap[0];
      timer_remove(f);
      fiber_wake_locked(f, 1);
    }
    jc_fiber *f = run_pop_locked();
    if (f == NULL) {
      if (g_timer_len > 0) {
        int64_t wait_ms = g_timer_heap[0]->wake_at - now;
        if (wait_ms < 1) wait_ms = 1;
        struct timespec ts;
        clock_gettime(CLOCK_MONOTONIC, &ts);
        ts.tv_sec += (time_t)(wait_ms / 1000);
        ts.tv_nsec += (long)((wait_ms % 1000) * 1000000L);
        if (ts.tv_nsec >= 1000000000L) { ts.tv_sec++; ts.tv_nsec -= 1000000000L; }
        pthread_cond_timedwait(&g_sched_cv, &g_sched_mu, &ts);
      } else {
        pthread_cond_wait(&g_sched_cv, &g_sched_mu);
      }
      sched_unlock();
      continue;
    }
    f->status = FIB_RUNNING;
    sched_unlock();

    jc_frame *cf = jc_frames_get_current();
    uintptr_t cl = jc_stack_limit_get();
    int64_t cc = jc_thread_current_get_raw();

    jc_frames_set_current(f->saved_frames);
    jc_stack_limit_set(f->saved_stack_limit);
    jc_thread_current_set_raw(f->target);
    tls_running_fiber = f;
    f->sched_ctx = &sched_ctx;
    swapcontext(&sched_ctx, &f->ctx);

    f->saved_frames = jc_frames_get_current();
    f->saved_stack_limit = jc_stack_limit_get();
    tls_running_fiber = NULL;
    jc_frames_set_current(cf);
    jc_stack_limit_set(cl);
    jc_thread_current_set_raw(cc);

    int32_t status;
    sched_lock();
    status = f->status;
    if (status == FIB_PARKING) {
      if (f->yield_requested) {
        f->yield_requested = 0;
        f->wake_pending = 0;
        f->status = FIB_RUNNABLE;
        run_push_locked(f);
      } else if (f->wake_pending) {
        f->wake_pending = 0;
        f->status = FIB_RUNNABLE;
        run_push_locked(f);
      } else {
        f->status = FIB_PARKED;
        if (f->wake_at > 0) {
          if (f->wake_at <= mono_ms()) {
            f->status = FIB_RUNNABLE;
            f->wake_timed_out = 1;
            run_push_locked(f);
          } else {
            timer_insert(f);
          }
        }
      }
    } else if (status == FIB_RUNNABLE) {
      run_push_locked(f);
    } else if (status == FIB_DONE) {
      /* remove from all list lazily (kept for clarity) */
    }
    sched_unlock();

    if (status == FIB_DONE) {
      int64_t target = f->target;
      jc_thread_vthread_finish(target);
      sched_lock();
      jc_fiber **pp = &g_fibers;
      while (*pp != NULL) {
        if (*pp == f) { *pp = f->all_next; break; }
        pp = &(*pp)->all_next;
      }
      sched_unlock();
    }
  }
  return NULL;
}

static void ensure_carriers_locked(void) {
  if (g_carriers_started) return;
  int32_t n = 4;
#if !defined(_WIN32) && defined(_SC_NPROCESSORS_ONLN)
  long cpus = sysconf(_SC_NPROCESSORS_ONLN);
  if (cpus > 0) n = (int32_t)cpus;
#endif
  if (n < 1) n = 1;
  if (n > 16) n = 16;
  g_carriers_started = n;
  for (int32_t i = 0; i < n; i++) {
    pthread_t t;
#ifndef JC_NO_GC
    int rc = GC_pthread_create(&t, NULL, carrier_main, NULL);
#else
    int rc = pthread_create(&t, NULL, carrier_main, NULL);
#endif
    if (rc == 0) {
#ifndef JC_NO_GC
      GC_pthread_detach(t);
#else
      pthread_detach(t);
#endif
    }
  }
}

int32_t jc_vthread_start(int64_t target) {
  sched_lock();
  ensure_carriers_locked();
  sched_unlock();
  jc_fiber *f = fiber_create(target);
  if (f == NULL) return 0;
  /* fiber_create enqueued it */
  sched_lock();
  pthread_cond_broadcast(&g_sched_cv);
  sched_unlock();
  return 1;
}

int32_t jc_vthread_active(void) {
  return tls_running_fiber != NULL;
}

void jc_vthread_yield(void) {
  jc_fiber *f = tls_running_fiber;
  if (f == NULL) return;
  sched_lock();
  f->status = FIB_PARKING;
  f->yield_requested = 1;
  sched_unlock();
  swapcontext(&f->ctx, f->sched_ctx);
}

void jc_vthread_park_ms(int64_t ms) {
  jc_fiber *f = tls_running_fiber;
  if (f == NULL) {
    if (ms > 0) {
      struct timespec ts;
      ts.tv_sec = (time_t)(ms / 1000);
      ts.tv_nsec = (long)((ms % 1000) * 1000000L);
      nanosleep(&ts, NULL);
    } else {
      sched_yield();
    }
    return;
  }
  if (ms <= 0) {
    jc_vthread_yield();
    return;
  }
  sched_lock();
  f->wake_pending = 0;
  f->wake_timed_out = 0;
  f->yield_requested = 0;
  f->wake_at = mono_ms() + ms;
  f->status = FIB_PARKING;
  sched_unlock();
  swapcontext(&f->ctx, f->sched_ctx);
}

/* --------------------------------------------------------- cond wrappers */

static jc_fiber *current_virtual_fiber(void) {
  return tls_running_fiber;
}

int jc_cond_wait(pthread_cond_t *cv, pthread_mutex_t *mu) {
  jc_fiber *f = current_virtual_fiber();
  if (f == NULL) return pthread_cond_wait(cv, mu);
  sched_lock();
  f->wake_pending = 0;
  f->wake_timed_out = 0;
  f->yield_requested = 0;
  f->wake_at = 0;
  wait_add(f, cv);
  f->status = FIB_PARKING;
  sched_unlock();
  pthread_mutex_unlock(mu);
  swapcontext(&f->ctx, f->sched_ctx);
  pthread_mutex_lock(mu);
  return 0;
}

int jc_cond_timedwait(pthread_cond_t *cv, pthread_mutex_t *mu,
                      const struct timespec *ts) {
  jc_fiber *f = current_virtual_fiber();
  if (f == NULL) return pthread_cond_timedwait(cv, mu, ts);
  struct timespec nowr;
  clock_gettime(CLOCK_REALTIME, &nowr);
  int64_t rem_ns = ((int64_t)ts->tv_sec - (int64_t)nowr.tv_sec) * 1000000000LL +
                   ((int64_t)ts->tv_nsec - (int64_t)nowr.tv_nsec);
  if (rem_ns <= 0) return ETIMEDOUT;
  int64_t rem_ms = (rem_ns + 999999LL) / 1000000LL;
  if (rem_ms < 1) rem_ms = 1;
  sched_lock();
  f->wake_pending = 0;
  f->wake_timed_out = 0;
  f->yield_requested = 0;
  f->wake_at = mono_ms() + rem_ms;
  wait_add(f, cv);
  f->status = FIB_PARKING;
  sched_unlock();
  pthread_mutex_unlock(mu);
  swapcontext(&f->ctx, f->sched_ctx);
  pthread_mutex_lock(mu);
  return f->wake_timed_out ? ETIMEDOUT : 0;
}

void jc_cond_broadcast(pthread_cond_t *cv) {
  sched_lock();
  jc_fiber *f = g_wait_head;
  while (f != NULL) {
    jc_fiber *next = f->wait_next;
    if (f->wait_cv == cv) fiber_wake_locked(f, 0);
    f = next;
  }
  sched_unlock();
  pthread_cond_broadcast(cv);
}

void jc_cond_signal(pthread_cond_t *cv) {
  sched_lock();
  for (jc_fiber *f = g_wait_head; f != NULL; f = f->wait_next) {
    if (f->wait_cv == cv) {
      fiber_wake_locked(f, 0);
      break;
    }
  }
  sched_unlock();
  pthread_cond_signal(cv);
}

#else /* !JC_USE_UCONTEXT */

int jc_cond_wait(pthread_cond_t *cv, pthread_mutex_t *mu) {
  return pthread_cond_wait(cv, mu);
}
int jc_cond_timedwait(pthread_cond_t *cv, pthread_mutex_t *mu,
                      const struct timespec *ts) {
  return pthread_cond_timedwait(cv, mu, ts);
}
void jc_cond_broadcast(pthread_cond_t *cv) { pthread_cond_broadcast(cv); }
void jc_cond_signal(pthread_cond_t *cv) { pthread_cond_signal(cv); }
int32_t jc_vthread_start(int64_t target) { (void)target; return 0; }
int32_t jc_vthread_active(void) { return 0; }
void jc_vthread_yield(void) { sched_yield(); }
void jc_vthread_park_ms(int64_t ms) {
  if (ms > 0) jc_thread_sleep(ms);
  else sched_yield();
}

#endif

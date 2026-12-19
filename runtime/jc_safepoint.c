/* Cooperative/signal safepoint coordination for stop-the-world collectors.
 *
 * Generated methods poll at entry and at loop backedges.  POSIX targets also
 * interrupt registered threads with SIGUSR2 so a thread inside a long runtime
 * call or backedge-free native operation reaches the safepoint promptly.  On
 * Windows the same handshake is cooperative until a thread polls.
 */
#include "jc.h"
#include "jc_platform.h"

#include <pthread.h>
#include <sched.h>
#include <stdlib.h>
#include <string.h>

#ifndef _WIN32
#include <signal.h>
#endif

#ifndef JC_SAFEPOINT_SIGNAL
#define JC_SAFEPOINT_SIGNAL SIGUSR2
#endif

typedef struct jc_sp_thread {
  pthread_t tid;
  struct jc_sp_thread *next;
  volatile int32_t active;
  volatile int32_t acked;
  volatile int32_t stop_depth;
  int32_t gc_hold;
} jc_sp_thread;

static pthread_mutex_t g_sp_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t g_sp_world_lock = PTHREAD_MUTEX_INITIALIZER;
static jc_sp_thread *g_sp_threads;
volatile int32_t jc_safepoint_stop;
static int32_t g_sp_ready;
#ifndef _WIN32
static int g_sp_signal;
#endif
static JC_THREAD_LOCAL jc_sp_thread *tls_sp_self;

/* GC/JNI critical-section gate.  JNI critical sections pin their arrays and
   defer collections; explicit GC and safepoint stops wait for them to drain
   and block new ones until the stop completes. */
static pthread_mutex_t g_gate_mu = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t g_gate_cv = PTHREAD_COND_INITIALIZER;
static int32_t g_gc_active;
static int32_t g_gc_waiting;
static int32_t g_jni_critical;
static JC_THREAD_LOCAL int32_t tls_gc_hold_depth;
static JC_THREAD_LOCAL int32_t tls_jni_critical_depth;

static void jc_sp_relax(void) {
#if defined(__x86_64__) || defined(__i386__)
  __asm__ volatile("pause" ::: "memory");
#elif defined(__aarch64__)
  __asm__ volatile("yield" ::: "memory");
#else
  __asm__ volatile("" ::: "memory");
#endif
}

static jc_sp_thread *jc_sp_new_self_locked(void) {
  jc_sp_thread *t = (jc_sp_thread *)calloc(1, sizeof *t);
  if (t == NULL) return NULL;
  t->tid = pthread_self();
  t->active = 1;
  t->next = g_sp_threads;
  g_sp_threads = t;
  tls_sp_self = t;
  return t;
}

#ifndef _WIN32
static void jc_sp_signal_handler(int sig) {
  (void)sig;
  jc_sp_thread *self = tls_sp_self;
  if (self == NULL) return;
  __atomic_store_n(&self->acked, 1, __ATOMIC_RELEASE);
  while (__atomic_load_n(&jc_safepoint_stop, __ATOMIC_ACQUIRE)) jc_sp_relax();
  __atomic_store_n(&self->acked, 0, __ATOMIC_RELEASE);
}
#endif

void jc_safepoint_init(void) {
  if (__atomic_exchange_n(&g_sp_ready, 1, __ATOMIC_ACQ_REL) != 0) return;
#ifndef _WIN32
  int candidates[4];
  int nc = 0;
  candidates[nc++] = JC_SAFEPOINT_SIGNAL;
#ifdef SIGUSR1
  if (SIGUSR1 != JC_SAFEPOINT_SIGNAL) candidates[nc++] = SIGUSR1;
#endif
#ifdef SIGURG
  candidates[nc++] = SIGURG;
#endif
#ifdef SIGWINCH
  candidates[nc++] = SIGWINCH;
#endif
  int gc_sigs[2] = {-1, -1};
#ifndef JC_NO_GC
  gc_sigs[0] = GC_get_suspend_signal();
  gc_sigs[1] = GC_get_thr_restart_signal();
#endif
  for (int i = 0; i < nc; i++) {
    int sig = candidates[i];
    if (sig == gc_sigs[0] || sig == gc_sigs[1]) continue;
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = jc_sp_signal_handler;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = SA_RESTART;
    if (sigaction(sig, &sa, NULL) == 0) {
      g_sp_signal = sig;
      break;
    }
  }
  signal(SIGPIPE, SIG_IGN);
#endif
  jc_safepoint_register_current();
}

void jc_safepoint_register_current(void) {
  if (tls_sp_self != NULL) return;
  pthread_mutex_lock(&g_sp_lock);
  if (tls_sp_self == NULL) jc_sp_new_self_locked();
  jc_sp_thread *self = tls_sp_self;
  int32_t stopped = self != NULL && __atomic_load_n(&jc_safepoint_stop, __ATOMIC_ACQUIRE);
  pthread_mutex_unlock(&g_sp_lock);
  if (stopped) {
    /* Registration raced with a stop request: park until it is released. */
    __atomic_store_n(&self->acked, 1, __ATOMIC_RELEASE);
    while (__atomic_load_n(&jc_safepoint_stop, __ATOMIC_ACQUIRE)) jc_sp_relax();
    __atomic_store_n(&self->acked, 0, __ATOMIC_RELEASE);
  }
}

int32_t jc_safepoint_current_registered(void) {
  return tls_sp_self != NULL ? 1 : 0;
}

int32_t jc_gc_hold_begin(void) {
  if (tls_jni_critical_depth > 0) return 0;
  if (tls_gc_hold_depth++ > 0) return 1;
  pthread_mutex_lock(&g_gate_mu);
  g_gc_waiting++;
  while (g_gc_active || g_jni_critical > 0) {
    pthread_cond_wait(&g_gate_cv, &g_gate_mu);
  }
  g_gc_waiting--;
  g_gc_active = 1;
  pthread_mutex_unlock(&g_gate_mu);
  return 1;
}

void jc_gc_hold_end(void) {
  if (tls_gc_hold_depth <= 0) return;
  if (--tls_gc_hold_depth > 0) return;
  pthread_mutex_lock(&g_gate_mu);
  g_gc_active = 0;
  pthread_cond_broadcast(&g_gate_cv);
  pthread_mutex_unlock(&g_gate_mu);
}

void jc_jni_critical_enter(void) {
  pthread_mutex_lock(&g_gate_mu);
  while ((g_gc_active || g_gc_waiting) && tls_gc_hold_depth == 0) {
    pthread_cond_wait(&g_gate_cv, &g_gate_mu);
  }
  if (g_jni_critical++ == 0) {
#ifndef JC_NO_GC
    GC_disable();
#endif
  }
  pthread_mutex_unlock(&g_gate_mu);
  tls_jni_critical_depth++;
}

void jc_jni_critical_leave(void) {
  if (tls_jni_critical_depth <= 0) return;
  tls_jni_critical_depth--;
  pthread_mutex_lock(&g_gate_mu);
  if (g_jni_critical > 0 && --g_jni_critical == 0) {
#ifndef JC_NO_GC
    GC_enable();
#endif
    pthread_cond_broadcast(&g_gate_cv);
  }
  pthread_mutex_unlock(&g_gate_mu);
}

int32_t jc_jni_in_critical(void) {
  return tls_jni_critical_depth > 0 ? 1 : 0;
}

void jc_safepoint_unregister_current(void) {
  jc_sp_thread *self = tls_sp_self;
  if (self == NULL) return;
  while (__atomic_load_n(&jc_safepoint_stop, __ATOMIC_ACQUIRE)) jc_sp_relax();
  pthread_mutex_lock(&g_sp_lock);
  self->active = 0;
  tls_sp_self = NULL;
  pthread_mutex_unlock(&g_sp_lock);
}

void jc_safepoint_poll(void) {
  jc_sp_thread *self = tls_sp_self;
  if (self == NULL) {
    jc_safepoint_register_current();
    self = tls_sp_self;
    if (self == NULL) return;
  }
  if (self->stop_depth > 0) return;
  if (__atomic_load_n(&jc_safepoint_stop, __ATOMIC_ACQUIRE)) {
    __atomic_store_n(&self->acked, 1, __ATOMIC_RELEASE);
    while (__atomic_load_n(&jc_safepoint_stop, __ATOMIC_ACQUIRE)) jc_sp_relax();
    __atomic_store_n(&self->acked, 0, __ATOMIC_RELEASE);
  }
}

int32_t jc_safepoint_in_progress(void) {
  return __atomic_load_n(&jc_safepoint_stop, __ATOMIC_ACQUIRE);
}

void jc_safepoint_begin(void) {
  jc_sp_thread *self = tls_sp_self;
  if (self == NULL) {
    jc_safepoint_register_current();
    self = tls_sp_self;
  }
  if (self == NULL) return;
  if (self->stop_depth++ > 0) return;
  self->gc_hold = jc_gc_hold_begin();
  pthread_mutex_lock(&g_sp_world_lock);

  jc_sp_thread **targets = NULL;
  int ntargets = 0;
  pthread_mutex_lock(&g_sp_lock);
  for (jc_sp_thread *t = g_sp_threads; t != NULL; t = t->next) {
    if (t->active && t != self) ntargets++;
  }
  if (ntargets > 0) {
    targets = (jc_sp_thread **)calloc((size_t)ntargets, sizeof *targets);
  }
  int n = 0;
  __atomic_store_n(&jc_safepoint_stop, 1, __ATOMIC_SEQ_CST);
  if (targets != NULL) {
    for (jc_sp_thread *t = g_sp_threads; t != NULL; t = t->next) {
      if (t->active && t != self && n < ntargets) targets[n++] = t;
    }
  }
  pthread_mutex_unlock(&g_sp_lock);

#ifndef _WIN32
  if (g_sp_signal != 0) {
    for (int i = 0; i < n; i++) {
      if (__atomic_load_n(&targets[i]->active, __ATOMIC_ACQUIRE)) {
        pthread_kill(targets[i]->tid, g_sp_signal);
      }
    }
  }
#endif
  /* Wait for every registered thread (including one that registered while
     the stop was being set up) to acknowledge. */
  for (;;) {
    pthread_mutex_lock(&g_sp_lock);
    int waiting = 0;
    for (jc_sp_thread *t = g_sp_threads; t != NULL; t = t->next) {
      if (t->active && t != self && !__atomic_load_n(&t->acked, __ATOMIC_ACQUIRE)) {
        waiting = 1;
        break;
      }
    }
    if (!waiting) {
      pthread_mutex_unlock(&g_sp_lock);
      break;
    }
    pthread_mutex_unlock(&g_sp_lock);
    sched_yield();
  }
  free(targets);
}

void jc_safepoint_end(void) {
  jc_sp_thread *self = tls_sp_self;
  if (self == NULL || self->stop_depth == 0) return;
  if (--self->stop_depth > 0) return;
  __atomic_store_n(&jc_safepoint_stop, 0, __ATOMIC_SEQ_CST);
  pthread_mutex_unlock(&g_sp_world_lock);
  if (self->gc_hold) {
    self->gc_hold = 0;
    jc_gc_hold_end();
  }
}

/* Convenience API used by the collector and by tests that need an explicit
 * stop-the-world point. */
void jc_safepoint_test_stop(int32_t millis) {
  jc_safepoint_begin();
  for (int32_t i = 0; i < millis; i++) sched_yield();
  jc_safepoint_end();
}

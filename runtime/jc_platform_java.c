/* Java-facing platform APIs: sun.misc.Signal, java.util.Timer/TimerTask and
 * small FileChannel$MapMode constants.  The OS operations live in jc_sys.c. */
#include "jc.h"

#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include <time.h>
#ifdef _WIN32
#include <process.h>
#else
#include <unistd.h>
#endif

#ifndef JC_NO_GC
#include <gc.h>
#endif

static char *plat_to_utf8(int64_t s) {
  if (s == 0) return NULL;
  jc_string *str = (jc_string *)(intptr_t)s;
  char *out = (char *)GC_MALLOC((size_t)str->length * 3 + 1);
  size_t n = 0;
  for (int32_t i = 0; i < str->length; i++) {
    uint32_t c = str->chars[i];
    if (c < 0x80) {
      out[n++] = (char)c;
    } else if (c < 0x800) {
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

/* -------------------------------------------------------- MapMode consts */

int64_t jc_mapmode_const(int32_t ordinal) { return jc_mapmode_of(ordinal); }

/* --------------------------------------------------------- sun.misc.Signal */

#define JC_MAX_SIGNALS 128
static int64_t g_sig_current[JC_MAX_SIGNALS];
static volatile int32_t g_sig_pending[JC_MAX_SIGNALS];
static int64_t g_sig_dfl;
static int64_t g_sig_ign;
static int64_t g_sig_null_marker;
static int32_t g_sig_term_marker;
static int64_t g_sig_term_obj;
static JC_THREAD_LOCAL int32_t tls_sig_dispatcher;
static int32_t g_sig_initial_ignored[JC_MAX_SIGNALS];
static int32_t g_sig_dispatcher_started;
static int32_t g_sig_start_ready;
static pthread_mutex_t g_sig_dispatch_mu = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t g_sig_dispatch_cv = PTHREAD_COND_INITIALIZER;
static pthread_mutex_t g_sig_start_mu = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t g_sig_start_cv = PTHREAD_COND_INITIALIZER;

static int signal_num_of(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(int32_t *)((char *)(intptr_t)o + 8);
}

int64_t jc_sun_signal_dfl(void) {
  if (g_sig_dfl == 0) {
    jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("jc/SignalDefaultHandler"));
    g_sig_dfl = (int64_t)(intptr_t)o;
  }
  return g_sig_dfl;
}

int64_t jc_sun_signal_ign(void) {
  if (g_sig_ign == 0) {
    jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("jc/SignalDefaultHandler"));
    g_sig_ign = (int64_t)(intptr_t)o;
  }
  return g_sig_ign;
}

void jc_sun_signal_default_handle(int64_t o, int64_t sig) {
  (void)o;
  (void)sig;
}

int64_t jc_sun_signal_term(void) {
  if (g_sig_term_obj == 0) {
    jc_class *k = jc_class_for_name("jc/SignalTermHandler");
    if (k == NULL) k = jc_class_for_name("jc/SignalDefaultHandler");
    if (k != NULL) g_sig_term_obj = (int64_t)(intptr_t)jc_alloc(k);
  }
  return g_sig_term_obj;
}

static void jc_platform_terminate(int sig) {
  jc_shutdown();
  jc_runtime_cleanup_on_exit();
  fflush(stdout);
  fflush(stderr);
#ifndef _WIN32
  struct sigaction sa;
  memset(&sa, 0, sizeof sa);
  sa.sa_handler = SIG_DFL;
  sigemptyset(&sa.sa_mask);
  sigaction(sig, &sa, NULL);
  raise(sig);
#endif
  _exit(128 + sig);
}

void jc_sun_signal_term_handle(int64_t o, int64_t sigObj) {
  (void)o;
  int num = sigObj != 0 ? signal_num_of(sigObj) : SIGTERM;
  jc_platform_terminate(num > 0 ? num : SIGTERM);
}

static void sun_signal_trampoline(int sig) {
  if (sig > 0 && sig < JC_MAX_SIGNALS) {
    __atomic_store_n(&g_sig_pending[sig], 1, __ATOMIC_RELEASE);
  }
}

static void sun_signal_dispatch_one(int sig) {
  if (sig <= 0 || sig >= JC_MAX_SIGNALS) return;
  int64_t handler = __atomic_load_n(&g_sig_current[sig], __ATOMIC_ACQUIRE);
  if (handler == (int64_t)(intptr_t)&g_sig_term_marker) {
    jc_platform_terminate(sig);
    return;
  }
  if (handler != 0) {
    jc_class *hk = jc_class_of(handler);
    if (hk != NULL && hk->name != NULL &&
        strcmp(hk->name, "jc/SignalTermHandler") == 0) {
      jc_platform_terminate(sig);
      return;
    }
  }
  if (handler == 0 || handler == g_sig_dfl || handler == g_sig_ign) return;
  if (tls_sig_dispatcher && handler != (int64_t)(intptr_t)&g_sig_null_marker) {
    jc_thread_register_worker("Signal Dispatcher");
  }
  if (handler == (int64_t)(intptr_t)&g_sig_null_marker) {
    const char *nm = jc_signal_name(sig);
    fprintf(stderr,
            "Exception in thread \"SIG%s handler\" java.lang.NullPointerException\n",
            nm ? nm : "?");
    fflush(stderr);
    return;
  }
  jc_class *iface = jc_class_for_name("sun/misc/SignalHandler");
  if (iface == NULL) return;
  void *fn = jc_itab_lookup_opt(jc_class_of(handler), iface, "handle",
                                "(Lsun/misc/Signal;)V");
  if (fn == NULL) return;
  jc_object *so = (jc_object *)jc_alloc(jc_class_for_name("sun/misc/Signal"));
  *(int32_t *)((char *)so + 8) = sig;
  const char *nm = jc_signal_name(sig);
  *(int64_t *)((char *)so + 16) = nm ? jc_string_from_utf8(nm, (int32_t)strlen(nm)) : 0;
  int64_t argv[2] = {handler, (int64_t)(intptr_t)so};
  int64_t exc = 0;
  int rc = jc_call_with_loader_caught(NULL, fn, argv, 2, &exc);
  if (rc != 0 && exc != 0) jc_print_uncaught(0, exc);
}

static void *sun_signal_dispatcher(void *arg) {
  (void)arg;
  tls_sig_dispatcher = 1;
  jc_stack_init_current();
  jc_safepoint_register_current();
  pthread_mutex_lock(&g_sig_start_mu);
  g_sig_start_ready = 1;
  pthread_cond_broadcast(&g_sig_start_cv);
  pthread_mutex_unlock(&g_sig_start_mu);
  for (;;) {
    int any = 0;
    for (int i = 1; i < JC_MAX_SIGNALS; i++) {
      if (__atomic_exchange_n(&g_sig_pending[i], 0, __ATOMIC_ACQ_REL) != 0) {
        any = 1;
        sun_signal_dispatch_one(i);
      }
    }
    if (!any) {
      struct timespec ts;
      clock_gettime(CLOCK_REALTIME, &ts);
      ts.tv_nsec += 20000000L;
      if (ts.tv_nsec >= 1000000000L) {
        ts.tv_sec++;
        ts.tv_nsec -= 1000000000L;
      }
      pthread_mutex_lock(&g_sig_dispatch_mu);
      pthread_cond_timedwait(&g_sig_dispatch_cv, &g_sig_dispatch_mu, &ts);
      pthread_mutex_unlock(&g_sig_dispatch_mu);
    }
  }
  return NULL;
}

static void sun_signal_ensure_dispatcher(void) {
  if (__atomic_load_n(&g_sig_dispatcher_started, __ATOMIC_ACQUIRE)) return;
  pthread_mutex_lock(&g_sig_dispatch_mu);
  if (!g_sig_dispatcher_started) {
    pthread_t tid;
#ifndef JC_NO_GC
    int rc = GC_pthread_create(&tid, NULL, sun_signal_dispatcher, NULL);
#else
    int rc = pthread_create(&tid, NULL, sun_signal_dispatcher, NULL);
#endif
    if (rc == 0) {
      pthread_mutex_lock(&g_sig_start_mu);
      while (!g_sig_start_ready)
        pthread_cond_wait(&g_sig_start_cv, &g_sig_start_mu);
      pthread_mutex_unlock(&g_sig_start_mu);
      pthread_detach(tid);
      __atomic_store_n(&g_sig_dispatcher_started, 1, __ATOMIC_RELEASE);
    }
  }
  pthread_mutex_unlock(&g_sig_dispatch_mu);
}

void jc_platform_signals_init(void) {
#ifndef _WIN32
  static int32_t initialized;
  if (__atomic_exchange_n(&initialized, 1, __ATOMIC_ACQ_REL) != 0) return;
  int sigs[3];
  int ns = 0;
#ifdef SIGHUP
  sigs[ns++] = SIGHUP;
#endif
#ifdef SIGINT
  sigs[ns++] = SIGINT;
#endif
#ifdef SIGTERM
  sigs[ns++] = SIGTERM;
#endif
  int installed = 0;
  for (int i = 0; i < ns; i++) {
    int sig = sigs[i];
    if (sig <= 0 || sig >= JC_MAX_SIGNALS) continue;
    struct sigaction old;
    memset(&old, 0, sizeof old);
    if (sigaction(sig, NULL, &old) == 0 && old.sa_handler == SIG_IGN) {
      g_sig_initial_ignored[sig] = 1;
      continue;
    }
    if (jc_signal_install(sig, sun_signal_trampoline) == 0) {
      __atomic_store_n(&g_sig_current[sig], (int64_t)(intptr_t)&g_sig_term_marker,
                       __ATOMIC_RELEASE);
      installed = 1;
    }
  }
  if (installed) sun_signal_ensure_dispatcher();
#endif
}

void jc_sun_signal_new_name(int64_t o, int64_t nameStr) {
  if (o == 0 || nameStr == 0) jc_throw_null();
  char *name = plat_to_utf8(nameStr);
  int num = jc_signal_number(name);
  if (num < 0) {
    char msg[256];
    snprintf(msg, sizeof msg, "Unknown signal: %s", name ? name : "");
    jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"), msg);
    return;
  }
  *(int32_t *)((char *)(intptr_t)o + 8) = num;
  const char *canon = jc_signal_name(num);
  int32_t len = canon ? (int32_t)strlen(canon) : 0;
  *(int64_t *)((char *)(intptr_t)o + 16) = len > 0 ? jc_string_from_utf8(canon, len) : 0;
}

void jc_sun_signal_new_number(int64_t o, int32_t number) {
  if (o == 0) jc_throw_null();
  const char *canon = jc_signal_name(number);
  if (canon == NULL) {
    char msg[64];
    snprintf(msg, sizeof msg, "Unknown signal: %d", number);
    jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"), msg);
    return;
  }
  *(int32_t *)((char *)(intptr_t)o + 8) = number;
  *(int64_t *)((char *)(intptr_t)o + 16) =
      jc_string_from_utf8(canon, (int32_t)strlen(canon));
}

int64_t jc_sun_signal_getName(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(int64_t *)((char *)(intptr_t)o + 16);
}

int32_t jc_sun_signal_getNumber(int64_t o) { return signal_num_of(o); }

int32_t jc_sun_signal_equals(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (a == 0 || b == 0) return 0;
  jc_class *ka = jc_class_of(a);
  jc_class *kb = jc_class_of(b);
  if (ka == NULL || kb == NULL || strcmp(ka->name, "sun/misc/Signal") != 0 ||
      strcmp(kb->name, "sun/misc/Signal") != 0) return 0;
  return signal_num_of(a) == signal_num_of(b);
}

int32_t jc_sun_signal_hashCode(int64_t o) {
  if (o == 0) return 0;
  return signal_num_of(o) * 31 + 1;
}

int64_t jc_sun_signal_toString(int64_t o) {
  if (o == 0) jc_throw_null();
  const char *nm = jc_signal_name(signal_num_of(o));
  char buf[64];
  snprintf(buf, sizeof buf, "SIG%s", nm ? nm : "?");
  return jc_string_from_utf8(buf, (int32_t)strlen(buf));
}

int64_t jc_sun_signal_handle(int64_t sigObj, int64_t handler) {
  if (sigObj == 0) jc_throw_null();
  int num = signal_num_of(sigObj);
  if (num <= 0 || num >= JC_MAX_SIGNALS || jc_signal_name(num) == NULL) {
    jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"),
                   "invalid signal");
    return 0;
  }
  int64_t null_marker = (int64_t)(intptr_t)&g_sig_null_marker;
  int64_t term_marker = (int64_t)(intptr_t)&g_sig_term_marker;
  int64_t raw_prev = __atomic_load_n(&g_sig_current[num], __ATOMIC_ACQUIRE);
  int64_t prev = raw_prev == 0 ? (g_sig_initial_ignored[num] ? jc_sun_signal_ign() : jc_sun_signal_dfl())
                 : raw_prev == null_marker ? 0
                 : raw_prev == term_marker ? jc_sun_signal_term()
                 : raw_prev;
  if (handler == 0) {
    __atomic_store_n(&g_sig_current[num], null_marker, __ATOMIC_RELEASE);
    if (jc_signal_install(num, sun_signal_trampoline) != 0) {
      char msg[128];
      char errbuf[96];
      jc_sys_error_string(jc_sys_error(), errbuf, sizeof errbuf);
      snprintf(msg, sizeof msg, "signal install failed: %s", errbuf);
      jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"), msg);
      return 0;
    }
    sun_signal_ensure_dispatcher();
  } else if (handler == jc_sun_signal_dfl()) {
    jc_signal_install_default(num);
    __atomic_store_n(&g_sig_current[num], jc_sun_signal_dfl(), __ATOMIC_RELEASE);
  } else if (handler == jc_sun_signal_ign()) {
    jc_signal_ignore(num);
    __atomic_store_n(&g_sig_current[num], jc_sun_signal_ign(), __ATOMIC_RELEASE);
  } else {
    __atomic_store_n(&g_sig_current[num], handler, __ATOMIC_RELEASE);
    if (jc_signal_install(num, sun_signal_trampoline) != 0) {
      char msg[128];
      char errbuf[96];
      jc_sys_error_string(jc_sys_error(), errbuf, sizeof errbuf);
      snprintf(msg, sizeof msg, "signal install failed: %s", errbuf);
      jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"), msg);
      return 0;
    }
    sun_signal_ensure_dispatcher();
  }
  return prev;
}

void jc_sun_signal_raise(int64_t sigObj) {
  if (sigObj == 0) jc_throw_null();
  int num = signal_num_of(sigObj);
  if (num <= 0 || num >= JC_MAX_SIGNALS) return;
  int64_t current = __atomic_load_n(&g_sig_current[num], __ATOMIC_ACQUIRE);
  int64_t dfl = g_sig_dfl != 0 ? g_sig_dfl : jc_sun_signal_dfl();
  if (!g_sig_initial_ignored[num] && (current == 0 || current == dfl)) {
    const char *nm = jc_signal_name(num);
    char msg[128];
    snprintf(msg, sizeof msg, "Unhandled signal: SIG%s", nm ? nm : "?");
    jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"), msg);
    return;
  }
  if (jc_signal_raise(num) != 0) {
    char msg[128];
    char errbuf[96];
    jc_sys_error_string(jc_sys_error(), errbuf, sizeof errbuf);
    snprintf(msg, sizeof msg, "signal raise failed: %s", errbuf);
    jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"), msg);
    return;
  }
  if (__atomic_exchange_n(&g_sig_pending[num], 0, __ATOMIC_ACQ_REL) != 0) {
    sun_signal_dispatch_one(num);
  }
}

/* ---------------------------------------------------- java.util.Timer */

typedef struct jc_timer_state {
  pthread_mutex_t mu;
  pthread_cond_t cv;
  pthread_mutex_t start_mu;
  pthread_cond_t start_cv;
  pthread_t tid;
  int32_t start_ready;
  int32_t started;
  int32_t cancelled;
  int32_t daemon;
  struct jc_timer_node *head;
} jc_timer_state;

typedef struct jc_task_state {
  int32_t cancelled;
  int32_t scheduled;
  int64_t when_ms;
} jc_task_state;

typedef struct jc_timer_node {
  int64_t task;
  jc_task_state *ts;
  uint64_t due_ns;
  uint64_t period_ns;
  int32_t fixed_rate;
  int32_t cancelled;
  int32_t running;
  struct jc_timer_node *next;
} jc_timer_node;

static pthread_mutex_t g_timer_mu = PTHREAD_MUTEX_INITIALIZER;

static jc_task_state *task_state(int64_t o, int create) {
  if (o == 0) jc_throw_null();
  jc_task_state **slot = (jc_task_state **)((char *)(intptr_t)o + 8);
  if (*slot == NULL && create) {
    jc_task_state *ts = (jc_task_state *)GC_MALLOC(sizeof *ts);
    memset(ts, 0, sizeof *ts);
    *slot = ts;
  }
  return *slot;
}

static jc_timer_state *timer_state_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_timer_state *st = *(jc_timer_state **)((char *)(intptr_t)o + 8);
  if (st == NULL) jc_throw_null();
  return st;
}

static void timer_cleanup_nodes(jc_timer_state *st) {
  jc_timer_node **pp = &st->head;
  while (*pp != NULL) {
    jc_timer_node *n = *pp;
    if (n->cancelled || n->ts->cancelled) {
      *pp = n->next;
      if (n->ts->scheduled && n->ts->cancelled) n->ts->scheduled = 0;
      continue;
    }
    pp = &n->next;
  }
}

static void *jtimer_thread(void *arg) {
  jc_timer_state *st = (jc_timer_state *)arg;
  jc_stack_init_current();
  jc_safepoint_register_current();
  jc_thread_current_mark_daemon();
  pthread_mutex_lock(&st->start_mu);
  st->start_ready = 1;
  pthread_cond_broadcast(&st->start_cv);
  pthread_mutex_unlock(&st->start_mu);
  pthread_mutex_lock(&g_timer_mu);
  for (;;) {
    if (st->cancelled) break;
    timer_cleanup_nodes(st);
    jc_timer_node *best = NULL;
    for (jc_timer_node *n = st->head; n != NULL; n = n->next) {
      if (n->cancelled || n->ts->cancelled) continue;
      if (best == NULL || n->due_ns < best->due_ns) best = n;
    }
    if (best == NULL) {
      pthread_cond_wait(&st->cv, &g_timer_mu);
      continue;
    }
    uint64_t now = jc_clock_monotonic_ns();
    if (now < best->due_ns) {
      uint64_t wait_ns = best->due_ns - now;
      struct timespec ts;
      clock_gettime(CLOCK_REALTIME, &ts);
      uint64_t total = (uint64_t)ts.tv_nsec + wait_ns;
      ts.tv_sec += (time_t)(total / 1000000000ull);
      ts.tv_nsec = (long)(total % 1000000000ull);
      pthread_cond_timedwait(&st->cv, &g_timer_mu, &ts);
      continue;
    }
    jc_timer_node *n = best;
    int64_t task = n->task;
    n->ts->when_ms = (int64_t)(jc_clock_realtime_ns() / 1000000ull);
    n->ts->scheduled = 1;
    n->running = 1;
    if (n->period_ns == 0) {
      n->cancelled = 1;
      n->ts->scheduled = 0;
    } else if (n->fixed_rate) {
      n->due_ns += n->period_ns;
      if (n->due_ns <= now) n->due_ns = now + n->period_ns;
    }
    pthread_mutex_unlock(&g_timer_mu);

    jc_reflect_method_info info;
    if (jc_reflect_lookup_method(jc_class_of(task), "run", "()V", 1, 0, &info) &&
        info.fn != NULL) {
      int64_t argv[1] = {task};
      int64_t exc = 0;
      int rc = jc_call_with_loader_caught(NULL, info.fn, argv, 1, &exc);
      if (rc != 0 && exc != 0) jc_print_uncaught(0, exc);
    }

    pthread_mutex_lock(&g_timer_mu);
    n->running = 0;
    if (n->period_ns > 0 && !n->cancelled && !n->ts->cancelled) {
      if (!n->fixed_rate) {
        n->due_ns = jc_clock_monotonic_ns() + n->period_ns;
      }
      n->ts->when_ms = (int64_t)(jc_clock_realtime_ns() / 1000000ull);
    }
    pthread_cond_broadcast(&st->cv);
  }
  pthread_mutex_unlock(&g_timer_mu);
  return NULL;
}

void jc_jtimer_init(int64_t o, int32_t daemon) {
  if (o == 0) jc_throw_null();
  jc_timer_state *st = (jc_timer_state *)GC_MALLOC(sizeof *st);
  memset(st, 0, sizeof *st);
  pthread_mutex_init(&st->mu, NULL);
  pthread_cond_init(&st->cv, NULL);
  pthread_mutex_init(&st->start_mu, NULL);
  pthread_cond_init(&st->start_cv, NULL);
  st->daemon = daemon;
  *(jc_timer_state **)((char *)(intptr_t)o + 8) = st;
  pthread_mutex_lock(&g_timer_mu);
  int rc;
#ifndef JC_NO_GC
  rc = GC_pthread_create(&st->tid, NULL, jtimer_thread, st);
#else
  rc = pthread_create(&st->tid, NULL, jtimer_thread, st);
#endif
  if (rc == 0) {
    pthread_mutex_lock(&st->start_mu);
    while (!st->start_ready)
      pthread_cond_wait(&st->start_cv, &st->start_mu);
    pthread_mutex_unlock(&st->start_mu);
    st->started = 1;
    pthread_detach(st->tid);
  }
  pthread_mutex_unlock(&g_timer_mu);
}

static void jtimer_schedule_common(int64_t o, int64_t task, int64_t delay_ms,
                                   int64_t period_ms, int32_t fixed_rate) {
  if (o == 0 || task == 0) jc_throw_null();
  jc_timer_state *st = timer_state_of(o);
  if (delay_ms < 0) {
    jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"),
                   "negative delay");
    return;
  }
  if (period_ms < 0) {
    jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"),
                   "negative period");
    return;
  }
  if (fixed_rate && period_ms == 0) {
    jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"),
                   "non-positive period");
    return;
  }
  jc_task_state *ts = task_state(task, 1);
  pthread_mutex_lock(&g_timer_mu);
  if (st->cancelled) {
    pthread_mutex_unlock(&g_timer_mu);
    jc_throw_class(jc_class_for_name("java/lang/IllegalStateException"),
                   "Timer already cancelled");
    return;
  }
  if (ts->cancelled || ts->scheduled) {
    pthread_mutex_unlock(&g_timer_mu);
    jc_throw_class(jc_class_for_name("java/lang/IllegalStateException"),
                   "TimerTask already scheduled or cancelled");
    return;
  }
  for (jc_timer_node *n = st->head; n != NULL; n = n->next) {
    if (!n->cancelled && n->task == task) {
      pthread_mutex_unlock(&g_timer_mu);
      jc_throw_class(jc_class_for_name("java/lang/IllegalStateException"),
                     "TimerTask already scheduled");
      return;
    }
  }
  jc_timer_node *node = (jc_timer_node *)GC_MALLOC(sizeof *node);
  memset(node, 0, sizeof *node);
  uint64_t now = jc_clock_monotonic_ns();
  node->task = task;
  node->ts = ts;
  node->due_ns = now + (uint64_t)delay_ms * 1000000ull;
  node->period_ns = (uint64_t)period_ms * 1000000ull;
  node->fixed_rate = fixed_rate;
  node->next = st->head;
  st->head = node;
  ts->scheduled = 1;
  ts->cancelled = 0;
  ts->when_ms = (int64_t)(jc_clock_realtime_ns() / 1000000ull) + delay_ms;
  pthread_cond_broadcast(&st->cv);
  pthread_mutex_unlock(&g_timer_mu);
}

void jc_jtimer_schedule(int64_t o, int64_t task, int64_t delay_ms,
                        int64_t period_ms, int32_t fixed_rate) {
  jtimer_schedule_common(o, task, delay_ms, period_ms, fixed_rate);
}

void jc_jtimer_schedule_at(int64_t o, int64_t task, int64_t date_obj,
                           int64_t period_ms, int32_t fixed_rate) {
  if (date_obj == 0) jc_throw_null();
  int64_t when = jc_date_getTime(date_obj);
  int64_t now = (int64_t)(jc_clock_realtime_ns() / 1000000ull);
  int64_t delay = when - now;
  if (delay < 0) delay = 0;
  jtimer_schedule_common(o, task, delay, period_ms, fixed_rate);
}

void jc_jtimer_cancel(int64_t o) {
  jc_timer_state *st = timer_state_of(o);
  pthread_mutex_lock(&g_timer_mu);
  st->cancelled = 1;
  for (jc_timer_node *n = st->head; n != NULL; n = n->next) {
    n->cancelled = 1;
    if (!n->running) n->ts->scheduled = 0;
  }
  pthread_cond_broadcast(&st->cv);
  pthread_mutex_unlock(&g_timer_mu);
}

int32_t jc_jtimer_purge(int64_t o) {
  jc_timer_state *st = timer_state_of(o);
  int32_t removed = 0;
  pthread_mutex_lock(&g_timer_mu);
  jc_timer_node **pp = &st->head;
  while (*pp != NULL) {
    jc_timer_node *n = *pp;
    if ((n->cancelled || n->ts->cancelled) && !n->running) {
      *pp = n->next;
      removed++;
      continue;
    }
    pp = &n->next;
  }
  pthread_mutex_unlock(&g_timer_mu);
  return removed;
}

void jc_timertask_init(int64_t o) {
  if (o == 0) jc_throw_null();
  task_state(o, 1);
}

int32_t jc_timertask_cancel(int64_t o) {
  jc_task_state *ts = task_state(o, 1);
  pthread_mutex_lock(&g_timer_mu);
  int32_t had = ts->scheduled && !ts->cancelled;
  ts->cancelled = 1;
  ts->scheduled = 0;
  pthread_mutex_unlock(&g_timer_mu);
  return had;
}

int64_t jc_timertask_scheduledExecutionTime(int64_t o) {
  jc_task_state *ts = task_state(o, 0);
  if (ts == NULL) return 0;
  pthread_mutex_lock(&g_timer_mu);
  int64_t v = ts->scheduled ? ts->when_ms : 0;
  pthread_mutex_unlock(&g_timer_mu);
  return v;
}

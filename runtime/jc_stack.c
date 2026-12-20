#if defined(__linux__) && !defined(_GNU_SOURCE)
#define _GNU_SOURCE
#endif
#include "jc.h"
#include "jc_platform.h"

#include <stdint.h>

#ifdef _WIN32
#include <windows.h>
#else
#include <pthread.h>
#endif

/* Per-thread lower bound for the native stack. Generated Java methods poll
 * this at entry so runaway recursion raises StackOverflowError instead of
 * touching the OS guard page. The limit leaves a reserve for throwing and
 * running handlers. */
static JC_THREAD_LOCAL uintptr_t tls_stack_limit;

static int stack_bounds(uintptr_t *low_out, uintptr_t *high_out) {
#ifdef _WIN32
  (void)low_out;
  (void)high_out;
  return 0;
#elif defined(__linux__) && !defined(JC_PLATFORM_ANDROID)
  pthread_attr_t attr;
  if (pthread_getattr_np(pthread_self(), &attr) != 0) return 0;
  void *addr = NULL;
  size_t size = 0;
  int ok = pthread_attr_getstack(&attr, &addr, &size) == 0 &&
           addr != NULL && size > 0;
  pthread_attr_destroy(&attr);
  if (!ok) return 0;
  *low_out = (uintptr_t)addr;
  *high_out = *low_out + size;
  return 1;
#elif defined(__APPLE__)
  void *top = pthread_get_stackaddr_np(pthread_self());
  size_t size = pthread_get_stacksize_np(pthread_self());
  if (top == NULL || size == 0) return 0;
  *high_out = (uintptr_t)top;
  *low_out = *high_out - size;
  return 1;
#else
  (void)low_out;
  (void)high_out;
  return 0;
#endif
}

uintptr_t jc_stack_limit_get(void) { return tls_stack_limit; }
void jc_stack_limit_set(uintptr_t v) { tls_stack_limit = v; }

void jc_stack_init_current(void) {
  volatile char probe;
  uintptr_t sp = (uintptr_t)&probe;
  uintptr_t low = 0, high = 0;
  if (stack_bounds(&low, &high) && high > low) {
    uintptr_t size = high - low;
    uintptr_t reserve = size / 8;
    if (reserve < 64u * 1024u) reserve = 64u * 1024u;
    if (reserve > 256u * 1024u) reserve = 256u * 1024u;
    uintptr_t limit = low + reserve;
    /* Keep recursion depth in the same range as the JVM's default stack
     * rather than consuming an 8 MiB pthread stack. */
    if (high > 1024u * 1024u) {
      uintptr_t cap = high - 1024u * 1024u;
      if (cap > limit) limit = cap;
    }
    tls_stack_limit = limit;
    return;
  }
  /* Portable fallback for platforms without stack bounds queries. */
  tls_stack_limit = sp > 512u * 1024u ? sp - 512u * 1024u : 0;
}

JC_NOINLINE void jc_stack_check(void) {
  volatile char probe;
  uintptr_t sp = (uintptr_t)&probe;
  uintptr_t limit = tls_stack_limit;
  if (limit == 0) {
    jc_stack_init_current();
    limit = tls_stack_limit;
  }
  if (limit != 0 && sp < limit) {
    jc_class *k = jc_class_for_name("java/lang/StackOverflowError");
    jc_throw_class(k, NULL);
  }
}

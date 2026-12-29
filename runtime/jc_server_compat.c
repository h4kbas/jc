/* Small server/Netty compatibility helpers: selector provider bridge,
 * scatter/gather channel I/O, executor adapters and a few JDK odds and ends. */
#include "jc.h"

#include <string.h>

static int64_t g_selector_provider = 0;

int64_t jc_selectorprovider_provider(void) {
  if (g_selector_provider == 0) {
    jc_class *k = jc_class_for_name("java/nio/channels/spi/SelectorProvider");
    if (k == NULL) jc_throw_null();
    g_selector_provider = (int64_t)(intptr_t)jc_alloc(k);
  }
  return g_selector_provider;
}

int64_t jc_selector_provider(int64_t sel) {
  (void)sel;
  return jc_selectorprovider_provider();
}

int64_t jc_selectorprovider_openSelector(int64_t provider) {
  (void)provider;
  return jc_selector_open();
}

int64_t jc_selectorprovider_openServerSocketChannel(int64_t provider) {
  (void)provider;
  return jc_serversocketchannel_open(0);
}

int64_t jc_selectorprovider_openSocketChannel(int64_t provider) {
  (void)provider;
  return jc_socketchannel_open(0);
}

int64_t jc_selectorprovider_openDatagramChannel(int64_t provider) {
  (void)provider;
  jc_throw_class(jc_class_for_name("java/lang/UnsupportedOperationException"), "datagram channels not supported");
  return 0;
}

int64_t jc_selectorprovider_openDatagramChannel_family(int64_t provider, int64_t family) {
  (void)provider;
  (void)family;
  jc_throw_class(jc_class_for_name("java/lang/UnsupportedOperationException"), "datagram channels not supported");
  return 0;
}

static int64_t chan_xfer_array(int64_t o, int64_t arr, int32_t off, int32_t len, int32_t isRead) {
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  if (off < 0 || len < 0 || off > a->length - len) jc_throw_index(off, a->length);
  int64_t total = 0;
  for (int32_t i = off; i < off + len; i++) {
    int64_t bb = jc_array_get(arr, i);
    if (bb == 0) jc_throw_null();
    int32_t n = isRead ? jc_chan_read(o, bb) : jc_chan_write(o, bb);
    if (isRead) {
      if (n < 0) return total > 0 ? total : -1;
      total += n;
      if (n == 0) break;
    } else {
      total += n;
      if (n == 0) break;
    }
  }
  return total;
}

int64_t jc_chan_write_array(int64_t o, int64_t arr, int32_t off, int32_t len) {
  return chan_xfer_array(o, arr, off, len, 0);
}

int64_t jc_chan_write_array_all(int64_t o, int64_t arr) {
  if (arr == 0) jc_throw_null();
  return chan_xfer_array(o, arr, 0, jc_arraylength(arr), 0);
}

int64_t jc_chan_read_array(int64_t o, int64_t arr, int32_t off, int32_t len) {
  return chan_xfer_array(o, arr, off, len, 1);
}

int64_t jc_chan_read_array_all(int64_t o, int64_t arr) {
  if (arr == 0) jc_throw_null();
  return chan_xfer_array(o, arr, 0, jc_arraylength(arr), 1);
}

int64_t jc_filechannel_transferTo(int64_t fc, int64_t pos, int64_t count, int64_t target) {
  (void)fc; (void)pos; (void)count; (void)target;
  return 0;
}

/* DatagramChannel stubs. TCP servers never instantiate them; these keep the
 * closed-world Netty graph buildable. */
int64_t jc_dgramchannel_socket(int64_t o) { (void)o; return 0; }
int32_t jc_dgramchannel_isConnected(int64_t o) { (void)o; return 0; }
int32_t jc_dgramchannel_isOpen(int64_t o) { (void)o; return 0; }
void jc_dgramchannel_close(int64_t o) { (void)o; }
int64_t jc_dgramchannel_bind(int64_t o, int64_t a) { (void)a; return o; }
int64_t jc_dgramchannel_connect(int64_t o, int64_t a) { (void)a; return o; }
int64_t jc_dgramchannel_disconnect(int64_t o) { return o; }
int64_t jc_dgramchannel_receive(int64_t o, int64_t bb) { (void)o; (void)bb; return 0; }
int32_t jc_dgramchannel_read(int64_t o, int64_t bb) { (void)o; (void)bb; return 0; }
int32_t jc_dgramchannel_send(int64_t o, int64_t bb, int64_t addr) { (void)o; (void)bb; (void)addr; return 0; }
int32_t jc_dgramchannel_write(int64_t o, int64_t bb) { (void)o; (void)bb; return 0; }
int64_t jc_dgramchannel_join(int64_t o, int64_t g, int64_t n) { (void)o; (void)g; (void)n; return 0; }
int64_t jc_dgramchannel_join3(int64_t o, int64_t g, int64_t n, int64_t s) { (void)o; (void)g; (void)n; (void)s; return 0; }
int64_t jc_dgramchannel_local(int64_t o) { (void)o; return 0; }
int64_t jc_dgramchannel_remote(int64_t o) { (void)o; return 0; }
int64_t jc_dgramchannel_configureBlocking(int64_t o, int32_t b) { (void)b; return o; }
int32_t jc_dgramchannel_isBlocking(int64_t o) { (void)o; return 0; }
int32_t jc_dgramchannel_validOps(int64_t o) { (void)o; return 5; }
int32_t jc_dgramchannel_false(int64_t o) { (void)o; return 0; }
int64_t jc_dgramchannel_null(int64_t o) { (void)o; return 0; }
int64_t jc_membershipkey_null(int64_t o) { (void)o; return 0; }
int64_t jc_membershipkey_self(int64_t o, int64_t a) { (void)a; return o; }

/* AbstractExecutorService fallbacks used only by Netty's less common paths. */
int64_t jc_abstract_executor_invokeAny(int64_t ex, int64_t tasks) {
  (void)ex; (void)tasks; return 0;
}
int64_t jc_abstract_executor_invokeAny_timed(int64_t ex, int64_t tasks, int64_t t, int64_t u) {
  (void)ex; (void)tasks; (void)t; (void)u; return 0;
}
int64_t jc_abstract_executor_invokeAll(int64_t ex, int64_t tasks) {
  (void)ex; (void)tasks; return 0;
}
int64_t jc_abstract_executor_invokeAll_timed(int64_t ex, int64_t tasks, int64_t t, int64_t u) {
  (void)ex; (void)tasks; (void)t; (void)u; return 0;
}

int64_t jc_executors_defaultThreadFactory(void) {
  jc_class *k = jc_class_for_name("jc/DefaultThreadFactory");
  if (k == NULL) jc_throw_null();
  return (int64_t)(intptr_t)jc_alloc(k);
}

int64_t jc_defaultThreadFactory_newThread(int64_t factory, int64_t runnable) {
  (void)factory;
  if (runnable == 0) jc_throw_null();
  jc_class *k = jc_class_for_name("java/lang/Thread");
  if (k == NULL) jc_throw_null();
  int64_t t = (int64_t)(intptr_t)jc_alloc(k);
  jc_thread_init_r(t, runnable);
  return t;
}

typedef struct jc_runnable_callable {
  int64_t runnable;
  int64_t result;
} jc_runnable_callable;

static jc_runnable_callable *callable_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_runnable_callable **slot = (jc_runnable_callable **)((char *)(intptr_t)o + 8);
  if (*slot == NULL) jc_throw_null();
  return *slot;
}

int64_t jc_executors_callable_result(int64_t runnable, int64_t result) {
  if (runnable == 0) jc_throw_null();
  jc_class *k = jc_class_for_name("jc/RunnableCallable");
  if (k == NULL) jc_throw_null();
  jc_object *o = (jc_object *)jc_alloc(k);
  jc_runnable_callable *st = (jc_runnable_callable *)GC_MALLOC(sizeof(jc_runnable_callable));
  st->runnable = runnable;
  st->result = result;
  *(jc_runnable_callable **)((char *)o + 8) = st;
  return (int64_t)(intptr_t)o;
}

int64_t jc_runnable_callable_call(int64_t o) {
  jc_runnable_callable *st = callable_of(o);
  jc_class *rk = jc_class_of(st->runnable);
  void *fn = jc_itab_lookup(rk, jc_class_for_name("java/lang/Runnable"), "run", "()V");
  if (fn != NULL) ((void (*)(int64_t))fn)(st->runnable);
  return st->result;
}

void jc_locksupport_park(void) { jc_thread_yield(); }
void jc_locksupport_parkNanos(int64_t nanos) {
  if (nanos > 0) {
    int64_t ms = nanos / 1000000LL;
    int32_t ns = (int32_t)(nanos % 1000000LL);
    jc_thread_sleep2(ms, ns);
  }
}
void jc_locksupport_parkUntil(int64_t deadline) { (void)deadline; jc_thread_yield(); }
void jc_locksupport_unpark(int64_t thread) { (void)thread; }

void jc_runtimeexception_init4(int64_t o, int64_t msg, int64_t cause, int32_t a, int32_t b) {
  (void)a; (void)b;
  jc_throwable_init_cause(o, msg, cause);
}

void jc_noop_null_exc(int64_t o) { (void)o; }

int64_t jc_data_input_readUTF(int64_t in) {
  (void)in;
  return jc_string_from_utf8("", 0);
}

void jc_collections_rotate(int64_t list, int32_t dist) {
  if (list == 0) jc_throw_null();
  int32_t n = jc_list_size(list);
  if (n <= 1) return;
  int32_t d = dist % n;
  if (d < 0) d += n;
  if (d == 0) return;
  int64_t *tmp = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)n);
  for (int32_t i = 0; i < n; i++) tmp[i] = jc_list_get(list, i);
  for (int32_t i = 0; i < n; i++) {
    int32_t src = i - d;
    if (src < 0) src += n;
    jc_list_set(list, i, tmp[src]);
  }
}

void jc_dgram_bind_sockaddr(int64_t o, int64_t a) { jc_dgram_init_sockaddr(o, a); }
void jc_packet_setData_range(int64_t o, int64_t data, int32_t off, int32_t len) {
  (void)off;
  jc_packet_setData(o, data);
  jc_packet_setLength(o, len);
}
void jc_packet_setSocketAddress(int64_t o, int64_t a) { (void)o; (void)a; }
int64_t jc_packet_getSocketAddress(int64_t o) { (void)o; return 0; }
void jc_sched_init_tf_handler(int64_t o, int32_t n, int64_t tf, int64_t h) {
  (void)h;
  jc_sched_init_tf(o, n, tf);
}

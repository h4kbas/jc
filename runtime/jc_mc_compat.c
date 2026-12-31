/* Minecraft logging/bootstrap and optional native-dependency compatibility
 * bridges: Log4j 1.2 facade used by Netty's optional detector, disabled
 * native tcnative/zstd/brotli loaders (so Netty falls back to JDK paths),
 * Files.writeString, checksum ByteBuffer updates and misc tolerant helpers. */
#include "jc.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

static int64_t mc_str(const char *s) {
  if (s == NULL) s = "";
  return jc_string_from_utf8(s, (int32_t)strlen(s));
}

static int64_t mc_new_obj(const char *name) {
  jc_class *k = jc_class_for_name(name);
  if (k == NULL) return 0;
  return (int64_t)(intptr_t)jc_alloc(k);
}

static void mc_throw_unsatisfied(const char *msg) {
  jc_class *k = jc_class_for_name("java/lang/UnsatisfiedLinkError");
  if (k == NULL) k = jc_class_for_name("java/lang/RuntimeException");
  jc_throw_class(k, msg ? msg : "optional native library unavailable");
}

int64_t jc_mc_self_i32(int64_t self, int32_t ignored) {
  (void)ignored;
  return self;
}

int64_t jc_mc_self_obj(int64_t self, int64_t ignored) {
  (void)ignored;
  return self;
}

int64_t jc_mc_empty_string(void) { return mc_str(""); }

void jc_mc_unsatisfied_void(void) {
  mc_throw_unsatisfied("optional native library unavailable");
}

int32_t jc_mc_tcnative_library_initialize(void) {
  mc_throw_unsatisfied("netty-tcnative native library unavailable");
  return 0;
}

int64_t jc_mc_brotli_unavail(void) {
  jc_class *k = jc_class_for_name("java/lang/UnsatisfiedLinkError");
  if (k == NULL) return 0;
  int64_t o = (int64_t)(intptr_t)jc_alloc(k);
  jc_throwable_init(o, mc_str("brotli4j native library unavailable"));
  return o;
}

/* ----------------------------------------------------------- Log4j 1.2 API */

int64_t jc_mc_log4j_logger_getLogger(int64_t name) {
  int64_t o = mc_new_obj("org/apache/log4j/Logger");
  if (o != 0) *(int64_t *)((char *)(intptr_t)o + 8) = name;
  return o;
}

void jc_mc_log4j_logger_init(int64_t self, int64_t name) {
  if (self == 0) jc_throw_null();
  *(int64_t *)((char *)(intptr_t)self + 8) = name;
}

int64_t jc_mc_log4j_logger_getName(int64_t self) {
  if (self == 0) jc_throw_null();
  int64_t name = *(int64_t *)((char *)(intptr_t)self + 8);
  return name != 0 ? name : mc_str("");
}

int32_t jc_mc_log4j_logger_isEnabledFor(int64_t self, int64_t level) {
  (void)self;
  (void)level;
  return 0;
}

void jc_mc_log4j_logger_log(int64_t self, int64_t msg, int64_t level,
                            int64_t obj, int64_t thr) {
  (void)self;
  (void)msg;
  (void)level;
  (void)obj;
  (void)thr;
}

static int64_t g_mc_log4j_levels[8];

int64_t jc_mc_log4j_level_const(int32_t idx) {
  if (idx < 0 || idx >= 8) idx = 2;
  if (g_mc_log4j_levels[idx] != 0) return g_mc_log4j_levels[idx];
  static const char *names[8] = {"TRACE", "DEBUG", "INFO", "WARN",
                                 "ERROR", "FATAL", "ALL", "OFF"};
  static const int32_t values[8] = {5000, 10000, 20000, 30000,
                                    40000, 50000, -2147483648, 2147483647};
  int64_t o = mc_new_obj("org/apache/log4j/Level");
  if (o != 0) {
    *(int64_t *)((char *)(intptr_t)o + 8) = mc_str(names[idx]);
    *(int32_t *)((char *)(intptr_t)o + 16) = values[idx];
  }
  g_mc_log4j_levels[idx] = o;
  return o;
}

int64_t jc_mc_log4j_level_name(int64_t self) {
  if (self == 0) jc_throw_null();
  int64_t name = *(int64_t *)((char *)(intptr_t)self + 8);
  return name != 0 ? name : mc_str("");
}

int32_t jc_mc_log4j_level_int(int64_t self) {
  if (self == 0) jc_throw_null();
  return *(int32_t *)((char *)(intptr_t)self + 16);
}

/* ------------------------------------------------------- Files.writeString */

int64_t jc_mc_files_writeString(int64_t path, int64_t seq, int64_t opts) {
  if (path == 0 || seq == 0) jc_throw_null();
  int64_t s = jc_obj_toString(seq);
  int64_t bytes = jc_str_getbytes_utf8(s);
  return jc_files_write(path, bytes, opts);
}

int64_t jc_mc_files_writeString_cs(int64_t path, int64_t seq, int64_t cs,
                                   int64_t opts) {
  if (path == 0 || seq == 0 || cs == 0) jc_throw_null();
  int64_t s = jc_obj_toString(seq);
  int64_t bytes = jc_str_getbytes_cs(s, cs);
  return jc_files_write(path, bytes, opts);
}

/* ----------------------------------------------- Checksum ByteBuffer update */

void jc_mc_checksum_reset(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_class *k = jc_class_of(o);
  const char *n = k != NULL ? k->name : "";
  if (strcmp(n, "java/util/zip/Adler32") == 0) jc_adler32_init(o);
  else jc_crc32_init(o);
}

void jc_mc_checksum_update_bb(int64_t o, int64_t bb) {
  if (o == 0 || bb == 0) jc_throw_null();
  int32_t n = 0;
  void *p = jc_bb_read_ptr(bb, &n);
  if (n <= 0 || p == NULL) return;
  jc_array *a = (jc_array *)jc_newarray(jc_class_for_name("[B"), n, 1);
  memcpy(a->data, p, (size_t)n);
  jc_checksum_update_arr(o, (int64_t)(intptr_t)a, 0, n);
  jc_bb_commit_write(bb, n);
}

/* --------------------------------------------------- optional zstd stubs */

int32_t jc_mc_zstd_min(void) { return -131072; }
int32_t jc_mc_zstd_max(void) { return 22; }
int32_t jc_mc_zstd_default(void) { return 3; }

int64_t jc_mc_zstd_compressBound(int64_t srcSize) {
  return srcSize > 0 ? srcSize + srcSize / 128 + 64 : 64;
}

/* ------------------------------------------- SessionTicketKey data holder */

void jc_mc_sessionticketkey_init(int64_t self, int64_t name, int64_t hmac,
                                 int64_t aes) {
  if (self == 0) jc_throw_null();
  *(int64_t *)((char *)(intptr_t)self + 8) = name;
  *(int64_t *)((char *)(intptr_t)self + 16) = hmac;
  *(int64_t *)((char *)(intptr_t)self + 24) = aes;
}

int64_t jc_mc_sessionticketkey_name(int64_t self) {
  return self != 0 ? *(int64_t *)((char *)(intptr_t)self + 8) : 0;
}

int64_t jc_mc_sessionticketkey_hmac(int64_t self) {
  return self != 0 ? *(int64_t *)((char *)(intptr_t)self + 16) : 0;
}

int64_t jc_mc_sessionticketkey_aes(int64_t self) {
  return self != 0 ? *(int64_t *)((char *)(intptr_t)self + 24) : 0;
}

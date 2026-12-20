/* jdk.jartool JarSigner and KeyStore entry accessors. */
#include "jc.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>

#ifndef _WIN32
#include <sys/wait.h>
#include <unistd.h>
#else
#include <direct.h>
#include <io.h>
#include <process.h>
#include <windows.h>
#define mkdir(p, m) _mkdir(p)
#endif

extern int64_t jc_keystore_getInstance(int64_t typeStr);
extern void jc_keystore_setKeyEntry(int64_t o, int64_t aliasStr, int64_t keyObj, int64_t pwArr, int64_t chainArr);
extern void jc_keystore_store(int64_t o, int64_t outStream, int64_t pwArr);
extern int64_t jc_key_getAlgorithm(int64_t);

static char *js_utf8(int64_t s) {
  if (s == 0) return NULL;
  jc_string *str = (jc_string *)(intptr_t)s;
  char *out = (char *)GC_MALLOC((size_t)str->length * 3 + 1);
  size_t n = 0;
  for (int32_t i = 0; i < str->length; i++) {
    uint32_t c = str->chars[i];
    if (c < 0x80) out[n++] = (char)c;
    else if (c < 0x800) { out[n++] = (char)(0xC0 | (c >> 6)); out[n++] = (char)(0x80 | (c & 0x3F)); }
    else if (c < 0x10000) { out[n++] = (char)(0xE0 | (c >> 12)); out[n++] = (char)(0x80 | ((c >> 6) & 0x3F)); out[n++] = (char)(0x80 | (c & 0x3F)); }
    else { out[n++] = (char)(0xF0 | (c >> 18)); out[n++] = (char)(0x80 | ((c >> 12) & 0x3F)); out[n++] = (char)(0x80 | ((c >> 6) & 0x3F)); out[n++] = (char)(0x80 | (c & 0x3F)); }
  }
  out[n] = 0;
  return out;
}

static int64_t js_str(const char *s) {
  if (!s) s = "";
  return jc_string_from_utf8(s, (int32_t)strlen(s));
}

static char *js_dup(const char *s) {
  if (!s) return NULL;
  size_t n = strlen(s);
  char *p = (char *)GC_MALLOC(n + 1);
  memcpy(p, s, n + 1);
  return p;
}

static void js_throw(const char *cls, const char *msg) {
  jc_class *k = jc_class_for_name(cls);
  if (!k) k = jc_class_for_name("java/lang/RuntimeException");
  jc_throw_class(k, msg);
}

static int64_t js_obj(const char *cls) {
  jc_class *k = jc_class_for_name(cls);
  return k ? (int64_t)(intptr_t)jc_alloc(k) : 0;
}

typedef struct jsigner {
  int64_t private_key;
  int64_t cert_chain;
  char *digest_alg;
  char *sig_alg;
  char *signer_name;
  int64_t tsa_obj;
  int64_t properties;
  int64_t handler;
} jsigner;

static jsigner *jsg_of(int64_t o) {
  if (!o) jc_throw_null();
  return *(jsigner **)((char *)(intptr_t)o + 8);
}

static void js_mkdir_p(const char *path) {
  if (!path || !*path) return;
  char tmp[4096];
  size_t n = strlen(path);
  if (n >= sizeof tmp) return;
  memcpy(tmp, path, n + 1);
  for (size_t i = 1; i < n; i++) if (tmp[i] == '/') { tmp[i] = 0; mkdir(tmp, 0777); tmp[i] = '/'; }
  mkdir(tmp, 0777);
}

static void js_rm_rf(const char *path) {
  if (!path || !*path) return;
  struct stat st;
  if (stat(path, &st) != 0) return;
  if (S_ISDIR(st.st_mode)) {
    DIR *d = opendir(path);
    if (d) {
      struct dirent *e;
      while ((e = readdir(d)) != NULL) {
        if (strcmp(e->d_name, ".") == 0 || strcmp(e->d_name, "..") == 0) continue;
        size_t n = strlen(path) + strlen(e->d_name) + 2;
        char *child = (char *)GC_MALLOC(n);
        snprintf(child, n, "%s/%s", path, e->d_name);
        js_rm_rf(child);
      }
      closedir(d);
    }
#ifndef _WIN32
    rmdir(path);
#else
    _rmdir(path);
#endif
  } else remove(path);
}

static void js_temp_dir(char *out, size_t cap) {
#ifndef _WIN32
  const char *base = getenv("TMPDIR");
  if (!base || !*base) base = "/tmp";
  snprintf(out, cap, "%s/jc-jarsigner-XXXXXX", base);
  if (mkdtemp(out) == NULL) snprintf(out, cap, "/tmp/jc-jarsigner-tmp");
#else
  char base[1024];
  DWORD n = GetTempPathA(sizeof base, base);
  if (n == 0 || n >= sizeof base) snprintf(base, sizeof base, ".\\");
  snprintf(out, cap, "%sjc-jarsigner-XXXXXX", base);
  if (_mktemp(out) == NULL) snprintf(out, cap, "jc-jarsigner-tmp");
  js_mkdir_p(out);
#endif
}

static int js_write_file(const char *path, const uint8_t *p, size_t len) {
  FILE *f = jc_sys_fopen(path, "wb");
  if (!f) return -1;
  if (len && fwrite(p, 1, len, f) != len) { fclose(f); return -1; }
  fclose(f);
  return 0;
}

static uint8_t *js_read_file(const char *path, size_t *outlen) {
  if (outlen) *outlen = 0;
  FILE *f = jc_sys_fopen(path, "rb");
  if (!f) return NULL;
  fseek(f, 0, SEEK_END);
  long sz = ftell(f);
  fseek(f, 0, SEEK_SET);
  uint8_t *p = (uint8_t *)GC_MALLOC((size_t)(sz > 0 ? sz : 0) + 1);
  size_t n = sz > 0 ? fread(p, 1, (size_t)sz, f) : 0;
  fclose(f);
  if (outlen) *outlen = n;
  return p;
}

static const char *js_find_tool(const char *name) {
  const char *jh = getenv("JAVA_HOME");
  static char cand[4096];
  if (jh && *jh) {
#ifdef _WIN32
    snprintf(cand, sizeof cand, "%s\\bin\\%s.exe", jh, name);
#else
    snprintf(cand, sizeof cand, "%s/bin/%s", jh, name);
#endif
    struct stat st;
    if (stat(cand, &st) == 0) return cand;
  }
  return name;
}

static int js_run(char **argv, const char *tmpdir, char *errbuf, size_t errcap) {
  if (errbuf && errcap) errbuf[0] = 0;
  char outpath[4096], errpath[4096];
  snprintf(outpath, sizeof outpath, "%s/cmd.out", tmpdir);
  snprintf(errpath, sizeof errpath, "%s/cmd.err", tmpdir);
  int code = 127;
#ifndef _WIN32
  pid_t pid = fork();
  if (pid == 0) {
    int fdout = open(outpath, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    int fderr = open(errpath, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    int fdnull = open("/dev/null", O_RDONLY);
    if (fdnull >= 0) { dup2(fdnull, 0); close(fdnull); }
    if (fdout >= 0) { dup2(fdout, 1); close(fdout); }
    if (fderr >= 0) { dup2(fderr, 2); close(fderr); }
    execvp(argv[0], argv);
    _exit(127);
  } else if (pid > 0) {
    int st = 0;
    while (waitpid(pid, &st, 0) < 0 && errno == EINTR) {}
    if (WIFEXITED(st)) code = WEXITSTATUS(st);
    else if (WIFSIGNALED(st)) code = 128 + WTERMSIG(st);
  }
#else
  int saved_out = _dup(1), saved_err = _dup(2);
  int fdout = _open(outpath, _O_WRONLY | _O_CREAT | _O_TRUNC | _O_BINARY, _S_IREAD | _S_IWRITE);
  int fderr = _open(errpath, _O_WRONLY | _O_CREAT | _O_TRUNC | _O_BINARY, _S_IREAD | _S_IWRITE);
  if (fdout >= 0) { _dup2(fdout, 1); _close(fdout); }
  if (fderr >= 0) { _dup2(fderr, 2); _close(fderr); }
  intptr_t rc = _spawnvp(_P_WAIT, argv[0], (const char *const *)argv);
  if (saved_out >= 0) { _dup2(saved_out, 1); _close(saved_out); }
  if (saved_err >= 0) { _dup2(saved_err, 2); _close(saved_err); }
  code = rc < 0 ? 127 : (int)rc;
#endif
  if (errbuf && errcap) {
    size_t n = 0;
    uint8_t *e = js_read_file(errpath, &n);
    if (e && n) {
      if (n >= errcap) n = errcap - 1;
      memcpy(errbuf, e, n);
      errbuf[n] = 0;
    }
  }
  remove(outpath);
  remove(errpath);
  return code;
}

static int64_t js_char_array(const char *pw) {
  jc_class *k = jc_class_for_name("[C");
  int32_t n = (int32_t)strlen(pw);
  jc_array *a = (jc_array *)jc_newarray(k, n, 2);
  uint16_t *c = (uint16_t *)a->data;
  for (int32_t i = 0; i < n; i++) c[i] = (uint8_t)pw[i];
  return (int64_t)(intptr_t)a;
}

static int64_t js_certs_from_list(int64_t list) {
  jc_class *arrk = jc_class_for_name("[Ljava/security/cert/Certificate;");
  if (!arrk) return 0;
  int32_t n = list ? jc_list_size(list) : 0;
  jc_array *a = (jc_array *)jc_newarray(arrk, n, 8);
  for (int32_t i = 0; i < n; i++) ((int64_t *)a->data)[i] = jc_list_get(list, i);
  return (int64_t)(intptr_t)a;
}

static void js_common_init(jsigner *js) {
  js->digest_alg = js_dup("SHA-256");
  js->sig_alg = js_dup("SHA256withRSA");
  js->signer_name = js_dup("signer");
  js->properties = js_obj("java/util/HashMap");
  if (js->properties) jc_map_init(js->properties);
}

int64_t jc_ks_pke_getPrivateKey(int64_t self) {
  return self ? *(int64_t *)((char *)(intptr_t)self + 8) : 0;
}
int64_t jc_ks_pke_getCertificateChain(int64_t self) {
  return self ? *(int64_t *)((char *)(intptr_t)self + 16) : 0;
}
int64_t jc_ks_pke_getCertificate(int64_t self) {
  int64_t chain = jc_ks_pke_getCertificateChain(self);
  if (!chain) return 0;
  jc_array *a = (jc_array *)(intptr_t)chain;
  return a->length > 0 ? ((int64_t *)a->data)[0] : 0;
}
int64_t jc_certpath_getCertificates(int64_t self) {
  int64_t out = 0;
  if (self && jc_reflect_try_invoke(self, "getCertificates", 0, NULL, &out)) return out;
  return 0;
}

void jc_jarsigner_builder_init_entry(int64_t self, int64_t entry) {
  if (!self) jc_throw_null();
  jsigner *js = (jsigner *)GC_MALLOC(sizeof(jsigner));
  memset(js, 0, sizeof *js);
  js_common_init(js);
  if (entry) {
    js->private_key = *(int64_t *)((char *)(intptr_t)entry + 8);
    js->cert_chain = *(int64_t *)((char *)(intptr_t)entry + 16);
  }
  *(jsigner **)((char *)(intptr_t)self + 8) = js;
}

void jc_jarsigner_builder_init_path(int64_t self, int64_t key, int64_t path) {
  if (!self) jc_throw_null();
  jsigner *js = (jsigner *)GC_MALLOC(sizeof(jsigner));
  memset(js, 0, sizeof *js);
  js_common_init(js);
  js->private_key = key;
  int64_t list = 0;
  if (path && jc_reflect_try_invoke(path, "getCertificates", 0, NULL, &list)) {
    js->cert_chain = js_certs_from_list(list);
  } else {
    js->cert_chain = 0;
  }
  *(jsigner **)((char *)(intptr_t)self + 8) = js;
}

int64_t jc_jarsigner_builder_digest(int64_t self, int64_t alg) {
  jsigner *js = jsg_of(self);
  char *a = js_utf8(alg);
  if (a && *a) js->digest_alg = js_dup(a);
  return self;
}
int64_t jc_jarsigner_builder_sigalg(int64_t self, int64_t alg) {
  jsigner *js = jsg_of(self);
  char *a = js_utf8(alg);
  if (a && *a) js->sig_alg = js_dup(a);
  return self;
}
int64_t jc_jarsigner_builder_tsa(int64_t self, int64_t uri) {
  jsg_of(self)->tsa_obj = uri;
  return self;
}
int64_t jc_jarsigner_builder_signerName(int64_t self, int64_t name) {
  jsigner *js = jsg_of(self);
  char *a = js_utf8(name);
  if (a && *a) js->signer_name = js_dup(a);
  return self;
}
int64_t jc_jarsigner_builder_handler(int64_t self, int64_t h) {
  jsg_of(self)->handler = h;
  return self;
}
int64_t jc_jarsigner_builder_property(int64_t self, int64_t k, int64_t v) {
  jsigner *js = jsg_of(self);
  if (js->properties && k && v) jc_map_put(js->properties, k, v);
  return self;
}
int64_t jc_jarsigner_default_digest(void) { return js_str("SHA-256"); }
int64_t jc_jarsigner_default_sigalg(int64_t key) {
  if (key) {
    int64_t name = jc_key_getAlgorithm(key);
    char *n = name ? js_utf8(name) : NULL;
    if (n && strstr(n, "EC")) return js_str("SHA256withECDSA");
  }
  return js_str("SHA256withRSA");
}

int64_t jc_jarsigner_build(int64_t self) {
  jsigner *src = jsg_of(self);
  int64_t o = js_obj("jdk/security/jarsigner/JarSigner");
  if (!o) return 0;
  jsigner *dst = (jsigner *)GC_MALLOC(sizeof(jsigner));
  memset(dst, 0, sizeof *dst);
  dst->private_key = src->private_key;
  dst->cert_chain = src->cert_chain;
  dst->digest_alg = js_dup(src->digest_alg ? src->digest_alg : "SHA-256");
  dst->sig_alg = js_dup(src->sig_alg ? src->sig_alg : "SHA256withRSA");
  dst->signer_name = js_dup(src->signer_name ? src->signer_name : "signer");
  dst->tsa_obj = src->tsa_obj;
  dst->properties = src->properties;
  dst->handler = src->handler;
  *(jsigner **)((char *)(intptr_t)o + 8) = dst;
  return o;
}

int64_t jc_jarsigner_getDigest(int64_t self) {
  jsigner *js = jsg_of(self);
  return js_str(js->digest_alg ? js->digest_alg : "SHA-256");
}
int64_t jc_jarsigner_getSigAlg(int64_t self) {
  jsigner *js = jsg_of(self);
  return js_str(js->sig_alg ? js->sig_alg : "SHA256withRSA");
}
int64_t jc_jarsigner_getTsa(int64_t self) { return jsg_of(self)->tsa_obj; }
int64_t jc_jarsigner_getSignerName(int64_t self) {
  jsigner *js = jsg_of(self);
  return js_str(js->signer_name ? js->signer_name : "signer");
}
int64_t jc_jarsigner_getProperty(int64_t self, int64_t key) {
  jsigner *js = jsg_of(self);
  if (!js->properties || !key) return 0;
  return jc_map_get(js->properties, key);
}

void jc_jarsigner_sign(int64_t self, int64_t zip, int64_t out) {
  jsigner *js = jsg_of(self);
  if (!js->private_key) js_throw("java/lang/IllegalStateException", "no private key");
  int64_t zipName = jc_zipfile_getName(zip);
  char *inpath = js_utf8(zipName);
  if (!inpath || !*inpath) js_throw("java/io/IOException", "invalid jar file");
  char tmp[2048];
  js_temp_dir(tmp, sizeof tmp);
  /* Build a temporary PKCS12 keystore containing the signer key and chain. */
  int64_t ks = jc_keystore_getInstance(js_str("PKCS12"));
  int64_t pwArr = js_char_array("changeit");
  int64_t alias = js_str(js->signer_name && *js->signer_name ? js->signer_name : "signer");
  jc_keystore_setKeyEntry(ks, alias, js->private_key, pwArr, js->cert_chain);
  int64_t baos = js_obj("java/io/ByteArrayOutputStream");
  jc_baos_init(baos);
  jc_keystore_store(ks, baos, pwArr);
  int64_t ksBytes = jc_baos_toByteArray(baos);
  jc_array *ka = (jc_array *)(intptr_t)ksBytes;
  char kspath[4096];
  snprintf(kspath, sizeof kspath, "%s/signer.p12", tmp);
  if (js_write_file(kspath, (const uint8_t *)ka->data, (size_t)ka->length) != 0) {
    js_rm_rf(tmp);
    js_throw("java/io/IOException", "cannot write temporary keystore");
  }
  char outpath[4096];
  snprintf(outpath, sizeof outpath, "%s/signed.jar", tmp);
  const char *jarsigner = js_find_tool("jarsigner");
  char *argv[24];
  int ac = 0;
  argv[ac++] = (char *)jarsigner;
  argv[ac++] = (char *)"-keystore";
  argv[ac++] = kspath;
  argv[ac++] = (char *)"-storetype";
  argv[ac++] = (char *)"PKCS12";
  argv[ac++] = (char *)"-storepass";
  argv[ac++] = (char *)"changeit";
  argv[ac++] = (char *)"-keypass";
  argv[ac++] = (char *)"changeit";
  argv[ac++] = (char *)"-sigfile";
  argv[ac++] = (char *)(js->signer_name && *js->signer_name ? js->signer_name : "SIGNER");
  if (js->digest_alg && *js->digest_alg) {
    argv[ac++] = (char *)"-digestalg";
    argv[ac++] = js->digest_alg;
  }
  if (js->sig_alg && *js->sig_alg) {
    argv[ac++] = (char *)"-sigalg";
    argv[ac++] = js->sig_alg;
  }
  if (js->tsa_obj) {
    int64_t ts = jc_obj_toString(js->tsa_obj);
    char *t = ts ? js_utf8(ts) : NULL;
    if (t && *t) {
      argv[ac++] = (char *)"-tsa";
      argv[ac++] = t;
    }
  }
  argv[ac++] = (char *)"-signedjar";
  argv[ac++] = outpath;
  argv[ac++] = inpath;
  argv[ac++] = js->signer_name && *js->signer_name ? js->signer_name : "signer";
  argv[ac] = NULL;
  char errbuf[2048];
  int code = js_run(argv, tmp, errbuf, sizeof errbuf);
  if (code != 0) {
    js_rm_rf(tmp);
    js_throw("java/io/IOException", errbuf[0] ? errbuf : "jarsigner failed");
  }
  size_t outlen = 0;
  uint8_t *signedBytes = js_read_file(outpath, &outlen);
  if (!signedBytes) {
    js_rm_rf(tmp);
    js_throw("java/io/IOException", "cannot read signed jar");
  }
  jc_stream_write_bytes(out, signedBytes, (int32_t)outlen);
  js_rm_rf(tmp);
}

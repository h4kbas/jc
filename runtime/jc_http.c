/* java.net.InetAddress, URL and a minimal HTTP/1.1 client. */
#include "jc.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct jc_url {
  int64_t proto;
  int64_t host;
  int64_t file;
  int32_t port;
  int32_t secure;
} jc_url;

typedef struct jc_conn {
  jc_url url;
  int32_t code;
  int64_t message;
  int64_t headers; /* map: lower-case name -> value */
  int64_t body;    /* jc_array of bytes */
  int64_t in;      /* InputStream over body */
  int32_t connected;
  int32_t connectTimeout;
  int32_t readTimeout;
  int64_t method;    /* request method string, 0 = GET */
  int64_t reqProps;  /* request headers */
  int64_t out;       /* request body OutputStream */
  int32_t doOutput;
  int32_t doInput;
} jc_conn;

static char *to_utf8(int64_t s) {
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

static int64_t str_cstr(const char *b) { return jc_string_from_utf8(b, (int32_t)strlen(b)); }

static void throw_io(const char *msg) {
  jc_class *k = jc_class_for_name("java/io/IOException");
  if (k == NULL) k = jc_class_for_name("java/lang/RuntimeException");
  jc_throw_class(k, msg);
}

/* --------------------------------------------------------- InetAddress */

static int64_t new_inet(int64_t host) {
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/net/InetAddress"));
  *(int64_t *)((char *)o + 8) = host;
  return (int64_t)(intptr_t)o;
}

int64_t jc_inet_getByName(int64_t name) {
  if (name == 0) jc_throw_null();
  char *h = to_utf8(name);
  char buf[256];
  if (!jc_net_resolve(h, buf, (int32_t)sizeof buf)) {
    jc_class *k = jc_class_for_name("java/net/UnknownHostException");
    if (k == NULL) k = jc_class_for_name("java/io/IOException");
    jc_throw_class(k, h);
  }
  return new_inet(name);
}

int64_t jc_inet_getHostAddress(int64_t o) {
  if (o == 0) jc_throw_null();
  int64_t host = *(int64_t *)((char *)(intptr_t)o + 8);
  char *h = host != 0 ? to_utf8(host) : (char *)"127.0.0.1";
  char buf[256];
  if (jc_net_resolve(h, buf, (int32_t)sizeof buf)) return str_cstr(buf);
  return str_cstr(h);
}

int64_t jc_inet_getHostName(int64_t o) {
  if (o == 0) jc_throw_null();
  int64_t host = *(int64_t *)((char *)(intptr_t)o + 8);
  return host != 0 ? host : str_cstr("localhost");
}

int64_t jc_inet_getLocalHost(void) { return jc_inet_getByName(str_cstr("127.0.0.1")); }

int32_t jc_inet_isLoopback(int64_t o) {
  int64_t host = *(int64_t *)((char *)(intptr_t)o + 8);
  if (host == 0) return 0;
  char *h = to_utf8(host);
  char buf[256];
  if (jc_net_resolve(h, buf, (int32_t)sizeof buf)) return strncmp(buf, "127.", 4) == 0 || strcmp(buf, "::1") == 0;
  return strcmp(h, "localhost") == 0;
}

int64_t jc_inet_toString(int64_t o) { return jc_inet_getHostAddress(o); }

int64_t jc_socket_init_inet(int64_t sock, int64_t addr, int32_t port) {
  if (sock == 0 || addr == 0) jc_throw_null();
  int64_t host = *(int64_t *)((char *)(intptr_t)addr + 8);
  jc_socket_init_host(sock, host, port);
  return sock;
}

/* ------------------------------------------------------------------ URL */

static jc_url *url_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_url *u = *(jc_url **)((char *)(intptr_t)o + 8);
  if (u == NULL) jc_throw_null();
  return u;
}

static jc_conn *conn_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_conn *c = *(jc_conn **)((char *)(intptr_t)o + 8);
  if (c == NULL) jc_throw_null();
  return c;
}

static int contains_ci(const char *hay, const char *needle) {
  size_t n = strlen(needle);
  if (n == 0) return 1;
  for (; *hay; hay++) {
    size_t i = 0;
    while (i < n && hay[i] && tolower((unsigned char)hay[i]) == tolower((unsigned char)needle[i])) i++;
    if (i == n) return 1;
  }
  return 0;
}

static int64_t lower_str(const char *s, int32_t n) {
  char *buf = (char *)GC_MALLOC((size_t)n + 1);
  for (int32_t i = 0; i < n; i++) buf[i] = (char)tolower((unsigned char)s[i]);
  buf[n] = '\0';
  return str_cstr(buf);
}

void jc_url_init(int64_t o, int64_t spec) {
  if (o == 0 || spec == 0) jc_throw_null();
  char *s = to_utf8(spec);
  const char *p = strstr(s, "://");
  if (p == NULL) {
    jc_class *k = jc_class_for_name("java/net/MalformedURLException");
    if (k == NULL) k = jc_class_for_name("java/io/IOException");
    jc_throw_class(k, "no protocol");
    return;
  }
  int32_t protoLen = (int32_t)(p - s);
  int64_t proto = lower_str(s, protoLen);
  int secure = strcmp(to_utf8(proto), "https") == 0;
  if (!secure && strcmp(to_utf8(proto), "http") != 0) {
    jc_class *k = jc_class_for_name("java/net/MalformedURLException");
    if (k == NULL) k = jc_class_for_name("java/io/IOException");
    jc_throw_class(k, "unsupported protocol");
    return;
  }
  const char *rest = p + 3;
  const char *slash = strchr(rest, '/');
  const char *fileStart = slash != NULL ? slash : rest + strlen(rest);
  int32_t hostLen = (int32_t)(fileStart - rest);
  char host[512];
  if (hostLen >= (int32_t)sizeof host) hostLen = (int32_t)sizeof host - 1;
  memcpy(host, rest, (size_t)hostLen);
  host[hostLen] = '\0';
  int32_t port = secure ? 443 : 80;
  char *colon = strrchr(host, ':');
  if (colon != NULL) {
    *colon = '\0';
    port = atoi(colon + 1);
  }
  int64_t file = slash != NULL ? str_cstr(slash) : str_cstr("/");
  jc_object *obj = (jc_object *)(intptr_t)o;
  jc_url *u = (jc_url *)GC_MALLOC(sizeof(jc_url));
  u->proto = proto;
  u->host = str_cstr(host);
  u->file = file;
  u->port = port;
  u->secure = secure;
  *(jc_url **)((char *)(intptr_t)obj + 8) = u;
}

int64_t jc_url_getProtocol(int64_t o) { return url_of(o)->proto; }
int64_t jc_url_getHost(int64_t o) { return url_of(o)->host; }
int64_t jc_url_getFile(int64_t o) { return url_of(o)->file; }
int64_t jc_url_getPath(int64_t o) {
  jc_url *u = url_of(o);
  char *f = to_utf8(u->file);
  char *q = strchr(f, '?');
  int32_t n = q != NULL ? (int32_t)(q - f) : (int32_t)strlen(f);
  return jc_string_from_utf8(f, n);
}
int64_t jc_url_getQuery(int64_t o) {
  char *f = to_utf8(url_of(o)->file);
  char *q = strchr(f, '?');
  return q != NULL ? str_cstr(q + 1) : 0;
}
int32_t jc_url_getPort(int64_t o) { return url_of(o)->port; }
int32_t jc_url_getDefaultPort(int64_t o) { return url_of(o)->secure ? 443 : 80; }
int64_t jc_url_toString(int64_t o) {
  jc_url *u = url_of(o);
  char buf[1024];
  snprintf(buf, sizeof buf, "%s://%s:%d%s", to_utf8(u->proto), to_utf8(u->host), u->port,
           to_utf8(u->file));
  return str_cstr(buf);
}

/* ------------------------------------------------------------ HTTP GET */

static int64_t new_headers_map(void) {
  int64_t m = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/util/HashMap"));
  jc_map_init(m);
  return m;
}

/* read_all reads from FILE* to EOF. */
static char *read_all(FILE *f, int32_t *outLen) {
  int32_t cap = 4096, n = 0;
  char *buf = (char *)GC_MALLOC((size_t)cap);
  for (;;) {
    if (n + 4096 > cap) {
      cap *= 2;
      char *grown = (char *)GC_MALLOC((size_t)cap);
      memcpy(grown, buf, (size_t)n);
      buf = grown;
    }
    size_t got = fread(buf + n, 1, 4096, f);
    n += (int32_t)got;
    if (got == 0) break;
  }
  *outLen = n;
  return buf;
}

static void conn_connect(jc_conn *c) {
  if (c->connected) return;
  if (c->url.secure) {
    jc_class *k = jc_class_for_name("java/lang/UnsupportedOperationException");
    jc_throw_class(k, "https is not supported");
    return;
  }
  char *host = to_utf8(c->url.host);
  int fd = jc_net_connect(host, c->url.port);
  if (fd < 0) {
    throw_io("connection failed");
    return;
  }
  if (c->readTimeout > 0) jc_net_set_timeout(fd, c->readTimeout);
  FILE *f = fdopen(fd, "r+b");
  if (f == NULL) {
    jc_net_close_fd(fd);
    throw_io("cannot open connection");
    return;
  }
  const char *method = c->method != 0 ? to_utf8(c->method) : "GET";
  int64_t bodyObj = c->out != 0 ? jc_stream_mem_array(c->out) : 0;
  jc_array *bodyArr = bodyObj != 0 ? (jc_array *)(intptr_t)bodyObj : NULL;
  fprintf(f, "%s %s HTTP/1.1\r\nHost: %s\r\nConnection: close\r\nAccept: */*\r\n",
          method, to_utf8(c->url.file), host);
  if (c->reqProps != 0) {
    int64_t keys = jc_map_keySet(c->reqProps);
    while (jc_iter_hasNext(keys)) {
      int64_t k = jc_iter_next(keys);
      int64_t v = jc_map_get(c->reqProps, k);
      fprintf(f, "%s: %s\r\n", to_utf8(k), to_utf8(v));
    }
  }
  if (bodyArr != NULL) fprintf(f, "Content-Length: %d\r\n", bodyArr->length);
  fprintf(f, "\r\n");
  if (bodyArr != NULL && bodyArr->length > 0) {
    fwrite(bodyArr->data, 1, (size_t)bodyArr->length, f);
  }
  fflush(f);

  char line[2048];
  if (fgets(line, sizeof line, f) == NULL) {
    fclose(f);
    throw_io("empty response");
    return;
  }
  int code = 0;
  char msg[256] = "";
  if (sscanf(line, "HTTP/%*d.%*d %d %255[^\r\n]", &code, msg) < 1) {
    fclose(f);
    throw_io("bad status line");
    return;
  }
  c->code = code;
  c->message = str_cstr(msg);
  c->headers = new_headers_map();
  int64_t chunked = 0;
  int64_t contentLength = -1;
  for (;;) {
    if (fgets(line, sizeof line, f) == NULL) break;
    int32_t len = (int32_t)strlen(line);
    while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r')) len--;
    if (len == 0) break;
    char *colon = memchr(line, ':', (size_t)len);
    if (colon == NULL) continue;
    int32_t nameLen = (int32_t)(colon - line);
    char *val = colon + 1;
    while (*val == ' ' || *val == '\t') val++;
    int32_t valLen = (int32_t)(line + len - val);
    while (valLen > 0 && (val[valLen - 1] == '\r' || val[valLen - 1] == '\n')) valLen--;
    int64_t key = lower_str(line, nameLen);
    int64_t value = jc_string_from_utf8(val, valLen);
    jc_map_put(c->headers, key, value);
    if (strncasecmp(line, "Transfer-Encoding", 17) == 0 &&
        contains_ci(to_utf8(value), "chunked")) {
      chunked = 1;
    }
    if (strncasecmp(line, "Content-Length", 14) == 0) {
      contentLength = atoll(to_utf8(value));
    }
  }

  char *body = NULL;
  int32_t bodyLen = 0;
  if (chunked) {
    int32_t cap = 4096, outLen = 0;
    body = (char *)GC_MALLOC((size_t)cap);
    for (;;) {
      if (fgets(line, sizeof line, f) == NULL) break;
      long size = strtol(line, NULL, 16);
      if (size <= 0) break;
      if (outLen + (int32_t)size > cap) {
        while (outLen + (int32_t)size > cap) cap *= 2;
        char *grown = (char *)GC_MALLOC((size_t)cap);
        memcpy(grown, body, (size_t)outLen);
        body = grown;
      }
      if (fread(body + outLen, 1, (size_t)size, f) != (size_t)size) break;
      outLen += (int32_t)size;
      fgetc(f); /* CR */
      fgetc(f); /* LF */
    }
    bodyLen = outLen;
  } else if (contentLength >= 0) {
    body = (char *)GC_MALLOC((size_t)contentLength + 1);
    size_t got = fread(body, 1, (size_t)contentLength, f);
    bodyLen = (int32_t)got;
  } else {
    body = read_all(f, &bodyLen);
  }
  fclose(f);
  jc_array *arr = (jc_array *)jc_newarray(jc_class_for_name("[B"), bodyLen, 1);
  if (bodyLen > 0) memcpy(arr->data, body, (size_t)bodyLen);
  c->body = (int64_t)(intptr_t)arr;
  c->connected = 1;
}

int64_t jc_url_openConnection(int64_t o) {
  jc_url *u = url_of(o);
  int64_t obj = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/net/HttpURLConnection"));
  jc_conn *c = (jc_conn *)GC_MALLOC(sizeof(jc_conn));
  memset(c, 0, sizeof *c);
  c->url = *u;
  *(jc_conn **)((char *)(intptr_t)obj + 8) = c;
  return obj;
}

void jc_conn_setRequestMethod(int64_t o, int64_t method) {
  conn_of(o)->method = method;
}

void jc_conn_setDoOutput(int64_t o, int32_t flag) {
  conn_of(o)->doOutput = flag != 0;
}

void jc_conn_setDoInput(int64_t o, int32_t flag) {
  conn_of(o)->doInput = flag != 0;
}

void jc_conn_setRequestProperty(int64_t o, int64_t name, int64_t value) {
  jc_conn *c = conn_of(o);
  if (c->reqProps == 0) c->reqProps = new_headers_map();
  jc_map_put(c->reqProps, name, value);
}

int64_t jc_conn_getOutputStream(int64_t o) {
  jc_conn *c = conn_of(o);
  if (c->out == 0) c->out = jc_output_stream_mem();
  c->doOutput = 1;
  return c->out;
}

void jc_conn_setConnectTimeout(int64_t o, int32_t millis) { conn_of(o)->connectTimeout = millis; }
void jc_conn_setReadTimeout(int64_t o, int32_t millis) { conn_of(o)->readTimeout = millis; }
void jc_conn_connect(int64_t o) { conn_connect(conn_of(o)); }

int32_t jc_conn_getResponseCode(int64_t o) {
  jc_conn *c = conn_of(o);
  conn_connect(c);
  return c->code;
}

int64_t jc_conn_getResponseMessage(int64_t o) {
  jc_conn *c = conn_of(o);
  conn_connect(c);
  return c->message;
}

int64_t jc_conn_getHeaderField(int64_t o, int64_t name) {
  jc_conn *c = conn_of(o);
  conn_connect(c);
  char *n = to_utf8(name);
  int64_t key = lower_str(n, (int32_t)strlen(n));
  return jc_map_get(c->headers, key);
}

int32_t jc_conn_getHeaderFieldInt(int64_t o, int64_t name, int32_t def) {
  int64_t v = jc_conn_getHeaderField(o, name);
  if (v == 0) return def;
  return (int32_t)atoll(to_utf8(v));
}

int32_t jc_conn_getContentLength(int64_t o) {
  int64_t v = jc_conn_getHeaderField(o, str_cstr("content-length"));
  return v == 0 ? -1 : (int32_t)atoll(to_utf8(v));
}

int64_t jc_conn_getInputStream(int64_t o) {
  jc_conn *c = conn_of(o);
  conn_connect(c);
  if (c->in == 0) {
    jc_array *a = (jc_array *)(intptr_t)c->body;
    int32_t len = a != NULL ? a->length : 0;
    c->in = jc_input_stream_bytes(a != NULL ? a->data : "", len);
  }
  return c->in;
}

void jc_conn_disconnect(int64_t o) {
  jc_conn *c = conn_of(o);
  c->connected = 0;
  c->in = 0;
}

int64_t jc_url_openStream(int64_t o) {
  int64_t conn = jc_url_openConnection(o);
  return jc_conn_getInputStream(conn);
}

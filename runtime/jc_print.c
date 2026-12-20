/* javax.print virtual print services, documents, attributes, jobs and events. */
#include "jc_ps_internal.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

static int64_t S(const char *s) {
  return s ? jc_string_from_utf8(s, (int32_t)strlen(s)) : 0;
}
static char *U(int64_t s) {
  if (!s) return NULL;
  jc_string *str = (jc_string *)(intptr_t)s;
  char *out = (char *)GC_MALLOC((size_t)str->length * 3 + 1);
  size_t n = 0;
  for (int32_t i = 0; i < str->length; i++) {
    uint32_t c = str->chars[i];
    if (c < 0x80) out[n++] = (char)c;
    else if (c < 0x800) { out[n++] = (char)(0xC0 | (c >> 6)); out[n++] = (char)(0x80 | (c & 0x3F)); }
    else { out[n++] = (char)(0xE0 | (c >> 12)); out[n++] = (char)(0x80 | ((c >> 6) & 0x3F)); out[n++] = (char)(0x80 | (c & 0x3F)); }
  }
  out[n] = 0;
  return out;
}
static int seq(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (!a || !b) return 0;
  return strcmp(U(a), U(b)) == 0;
}
static int seqc(int64_t a, const char *s) {
  if (!a) return s == 0;
  return strcmp(U(a), s ? s : "") == 0;
}
static void throw_cls(const char *cls, const char *msg) {
  jc_class *k = jc_class_for_name(cls);
  if (!k) k = jc_class_for_name("java/lang/RuntimeException");
  jc_throw_class(k, msg ? msg : "");
}
static int64_t new_obj(const char *name) {
  jc_class *k = jc_class_for_name(name);
  return k ? (int64_t)(intptr_t)jc_alloc(k) : 0;
}
static void *state_at(int64_t o, int off, size_t sz) {
  if (!o) { jc_throw_null(); return NULL; }
  void **slot = (void **)((char *)(intptr_t)o + off);
  if (!*slot) { *slot = GC_MALLOC(sz); memset(*slot, 0, sz); }
  return *slot;
}
static void *state8(int64_t o, size_t sz) { return state_at(o, 8, sz); }
static float bits_f(int64_t b) { float f; uint32_t u = (uint32_t)b; memcpy(&f, &u, 4); return f; }
static int64_t f_bits(float f) { uint32_t u; memcpy(&u, &f, 4); return (int64_t)(uint64_t)u; }
static int64_t new_array_ref(const char *cls, int32_t n) {
  jc_class *k = jc_class_for_name(cls);
  return k ? (int64_t)(intptr_t)jc_newarray(k, n, 8) : 0;
}
static int32_t arr_len(int64_t a) { return a ? ((jc_array *)(intptr_t)a)->length : 0; }
static int64_t arr_get(int64_t a, int32_t i) {
  if (!a) return 0;
  jc_array *ar = (jc_array *)(intptr_t)a;
  if (i < 0 || i >= ar->length) return 0;
  if (ar->elem_size == 8) return ((int64_t *)ar->data)[i];
  return (int64_t)((int32_t *)ar->data)[i];
}
static void arr_set(int64_t a, int32_t i, int64_t v) {
  if (!a) return;
  jc_array *ar = (jc_array *)(intptr_t)a;
  if (i < 0 || i >= ar->length) return;
  ((int64_t *)ar->data)[i] = v;
}
static int64_t new_list(void) {
  int64_t l = new_obj("java/util/ArrayList");
  if (l) jc_list_init(l);
  return l;
}
static int64_t new_map(void) {
  int64_t m = new_obj("java/util/HashMap");
  if (m) jc_map_init(m);
  return m;
}
static int64_t boxi(int32_t v) { return jc_box(jc_class_for_name("java/lang/Integer"), v); }
static void list_add(int64_t l, int64_t v) { if (l) jc_list_add(l, v); }
static int32_t list_size(int64_t l) { return l ? jc_list_size(l) : 0; }
static int64_t list_get(int64_t l, int32_t i) { return l ? jc_list_get(l, i) : 0; }

static int64_t call_method(int64_t obj, const char *name, const char *desc,
                           const int64_t *args, int32_t nargs) {
  if (!obj) return 0;
  int64_t out = 0;
  void *fn = jc_reflect_method_fn(jc_class_of(obj), name, desc);
  if (fn) {
    int64_t argv[8] = {0};
    argv[0] = obj;
    for (int32_t i = 0; i < nargs && i < 7; i++) argv[i + 1] = args ? args[i] : 0;
    jc_call_with_loader_caught(jc_class_of(obj), fn, argv, nargs + 1, &out);
    return out;
  }
  jc_reflect_try_invoke(obj, name, nargs, (int64_t *)args, &out);
  return out;
}
static int64_t call_iface(int64_t obj, const char *iface, const char *name, const char *desc,
                          const int64_t *args, int32_t nargs) {
  if (!obj) return 0;
  jc_class *ik = jc_class_for_name(iface);
  void *fn = ik ? jc_itab_lookup_opt(jc_class_of(obj), ik, name, desc) : NULL;
  if (!fn) fn = jc_reflect_method_fn(jc_class_of(obj), name, desc);
  int64_t out = 0;
  if (fn) {
    int64_t argv[8] = {0};
    argv[0] = obj;
    for (int32_t i = 0; i < nargs && i < 7; i++) argv[i + 1] = args ? args[i] : 0;
    jc_call_with_loader_caught(jc_class_of(obj), fn, argv, nargs + 1, &out);
    return out;
  }
  jc_reflect_try_invoke(obj, name, nargs, (int64_t *)args, &out);
  return out;
}

/* ----------------------------------------------------------- attributes */
/* kind: 0 int, 1 text, 2 enum, 3 size, 4 uri, 5 date */
typedef struct pr_attr {
  int32_t kind;
  int32_t ival;
  int64_t sval;   /* text value or enum display */
  int64_t loc;    /* locale */
  int64_t obj;    /* URI / Date / MediaSizeName */
  int64_t xum, yum;
} pr_attr;
static pr_attr *attr_of(int64_t o) {
  return o ? (pr_attr *)state8(o, sizeof(pr_attr)) : NULL;
}
static int64_t new_attr(const char *cls, int32_t kind) {
  int64_t o = new_obj(cls);
  pr_attr *a = attr_of(o);
  if (a) a->kind = kind;
  return o;
}
static int64_t mk_attr_int(const char *cls, int32_t v) {
  int64_t o = new_attr(cls, 0); pr_attr *a = attr_of(o); if (a) a->ival = v; return o;
}
static int64_t mk_attr_text(const char *cls, const char *v, int64_t loc) {
  int64_t o = new_attr(cls, 1); pr_attr *a = attr_of(o); if (a) { a->sval = S(v); a->loc = loc; } return o;
}
static int64_t mk_attr_enum(const char *cls, int32_t v, const char *display) {
  int64_t o = new_attr(cls, 2); pr_attr *a = attr_of(o); if (a) { a->ival = v; a->sval = S(display); } return o;
}
static const char *attr_class_name(int64_t o) {
  return o ? jc_class_of(o)->name : "";
}
static const char *attr_simple(const char *cls) {
  const char *p = strrchr(cls, '/');
  return p ? p + 1 : cls;
}
static void kebab_name(const char *cls, char *out, size_t cap) {
  const char *s = attr_simple(cls);
  if (!strcmp(s, "MediaSizeName") || !strcmp(s, "MediaTray") || !strcmp(s, "Media")) {
    snprintf(out, cap, "media"); return;
  }
  size_t n = 0;
  for (size_t i = 0; s[i] && n + 2 < cap; i++) {
    char c = s[i];
    if (isupper((unsigned char)c)) {
      if (i && n && out[n-1] != '-') out[n++] = '-';
      out[n++] = (char)tolower((unsigned char)c);
    } else out[n++] = c;
  }
  out[n] = 0;
}
static const char *attr_category_name(int64_t o) {
  const char *c = attr_class_name(o);
  if (!strcmp(c, "javax/print/attribute/standard/MediaSizeName") ||
      !strcmp(c, "javax/print/attribute/standard/MediaTray") ||
      !strcmp(c, "javax/print/attribute/standard/Media"))
    return "javax/print/attribute/standard/Media";
  return c;
}
static int64_t attr_category_obj(int64_t o) {
  return (int64_t)(intptr_t)jc_class_for_name(attr_category_name(o));
}
static int64_t attr_name_str(int64_t o) {
  char b[160]; kebab_name(attr_class_name(o), b, sizeof b);
  return S(b);
}
static int attr_equal(int64_t o, int64_t other) {
  if (o == other) return 1;
  if (!o || !other) return 0;
  if (jc_class_of(o) != jc_class_of(other)) return 0;
  pr_attr *a = attr_of(o), *b = attr_of(other);
  if (!a || !b) return 0;
  if (a->kind != b->kind || a->ival != b->ival) return 0;
  if (!seq(a->sval, b->sval)) return 0;
  if (a->xum != b->xum || a->yum != b->yum) return 0;
  if (a->obj && b->obj && a->obj != b->obj) {
    int64_t sa = call_method(a->obj, "toString", "()Ljava/lang/String;", NULL, 0);
    int64_t sb = call_method(b->obj, "toString", "()Ljava/lang/String;", NULL, 0);
    if (sa || sb) { if (!seq(sa, sb)) return 0; }
    else if (a->obj != b->obj) return 0;
  } else if ((a->obj == 0) != (b->obj == 0)) return 0;
  return 1;
}
static int32_t attr_hash(int64_t o) {
  if (!o) return 0;
  pr_attr *a = attr_of(o);
  if (!a) return 0;
  int32_t h = a->ival * 31 + a->kind;
  if (a->sval) { char *u = U(a->sval); for (const char *p = u; *p; p++) h = h * 31 + (unsigned char)*p; }
  h = h * 31 + (int32_t)(a->xum ^ (a->yum >> 3));
  return h;
}

typedef struct pr_set {
  int32_t n, cap;
  int64_t *items;
} pr_set;
static pr_set *set_of(int64_t o) { return (pr_set *)state8(o, sizeof(pr_set)); }
static void set_reset(pr_set *s) { s->n = 0; s->cap = 0; s->items = NULL; }
static void set_add(pr_set *s, int64_t attr) {
  if (!attr) return;
  int64_t cat = attr_category_obj(attr);
  for (int32_t i = 0; i < s->n; i++) {
    if (attr_category_obj(s->items[i]) == cat) { s->items[i] = attr; return; }
  }
  if (s->n == s->cap) {
    int32_t nc = s->cap ? s->cap * 2 : 8;
    int64_t *ni = (int64_t *)GC_MALLOC((size_t)nc * sizeof(int64_t));
    if (s->items) memcpy(ni, s->items, (size_t)s->n * sizeof(int64_t));
    s->items = ni; s->cap = nc;
  }
  s->items[s->n++] = attr;
}
static int64_t set_remove_cat(pr_set *s, int64_t cat) {
  for (int32_t i = 0; i < s->n; i++) {
    if (attr_category_obj(s->items[i]) == cat) {
      int64_t old = s->items[i];
      for (int32_t j = i + 1; j < s->n; j++) s->items[j-1] = s->items[j];
      s->n--;
      return old;
    }
  }
  return 0;
}

static int64_t new_set_obj(const char *cls) {
  int64_t o = new_obj(cls);
  set_of(o);
  return o;
}
static void set_add_all(pr_set *s, int64_t other) {
  if (!other) return;
  pr_set *src = set_of(other);
  if (src) {
    for (int32_t i = 0; i < src->n; i++) set_add(s, src->items[i]);
    return;
  }
  int64_t arr = call_method(other, "toArray", "()[Ljavax/print/attribute/Attribute;", NULL, 0);
  int32_t n = arr_len(arr);
  for (int32_t i = 0; i < n; i++) set_add(s, arr_get(arr, i));
}
static int64_t make_empty_request_set(void) { return new_set_obj("javax/print/attribute/HashPrintRequestAttributeSet"); }
static int64_t make_empty_job_set(void) { return new_set_obj("javax/print/attribute/HashPrintJobAttributeSet"); }
static int64_t make_empty_service_set(void) { return new_set_obj("javax/print/attribute/HashPrintServiceAttributeSet"); }
static int64_t make_empty_doc_set(void) { return new_set_obj("javax/print/attribute/HashDocAttributeSet"); }

/* ------------------------------------------------------------- flavor */
typedef struct pr_flavor { int64_t mime; int64_t rep; } pr_flavor;
static pr_flavor *flavor_of(int64_t o) { return o ? (pr_flavor *)state8(o, sizeof(pr_flavor)) : NULL; }
static const char *rep_for_sub(const char *sub) {
  if (!strcmp(sub, "STRING")) return "java.lang.String";
  if (!strcmp(sub, "BYTE_ARRAY")) return "[B";
  if (!strcmp(sub, "INPUT_STREAM")) return "java.io.InputStream";
  if (!strcmp(sub, "URL")) return "java.net.URL";
  if (!strcmp(sub, "CHAR_ARRAY")) return "[C";
  if (!strcmp(sub, "READER")) return "java.io.Reader";
  if (!strcmp(sub, "SERVICE_FORMATTED")) return "javax.print.ServiceFormatted";
  return "java.lang.Object";
}
static const char *sub_of_rep(const char *rep) {
  if (!strcmp(rep, "java.lang.String")) return "STRING";
  if (!strcmp(rep, "[B")) return "BYTE_ARRAY";
  if (!strcmp(rep, "java.io.InputStream")) return "INPUT_STREAM";
  if (!strcmp(rep, "java.net.URL")) return "URL";
  if (!strcmp(rep, "[C")) return "CHAR_ARRAY";
  if (!strcmp(rep, "java.io.Reader")) return "READER";
  return "SERVICE_FORMATTED";
}
static int64_t mk_flavor(const char *sub, const char *mime, const char *rep) {
  char cls[128];
  snprintf(cls, sizeof cls, "javax/print/DocFlavor$%s", sub);
  int64_t o = new_obj(cls);
  pr_flavor *f = flavor_of(o);
  if (f) { f->mime = S(mime); f->rep = S(rep); }
  return o;
}
static int flavor_equal(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (!a || !b) return 0;
  const char *ca = jc_class_of(a)->name, *cb = jc_class_of(b)->name;
  if (strncmp(ca, "javax/print/DocFlavor", 21) || strncmp(cb, "javax/print/DocFlavor", 21)) return 0;
  pr_flavor *x = flavor_of(a), *y = flavor_of(b);
  return x && y && seq(x->mime, y->mime) && seq(x->rep, y->rep);
}

/* --------------------------------------------------------- simple doc */
typedef struct pr_doc { int64_t data, flavor, attrs; } pr_doc;
static pr_doc *doc_of(int64_t o) { return o ? (pr_doc *)state8(o, sizeof(pr_doc)) : NULL; }
static int64_t doc_flavor(int64_t doc) {
  if (!doc) return 0;
  if (!strcmp(jc_class_of(doc)->name, "javax/print/SimpleDoc")) return doc_of(doc)->flavor;
  return call_method(doc, "getDocFlavor", "()Ljavax/print/DocFlavor;", NULL, 0);
}
static int64_t doc_data(int64_t doc) {
  if (!doc) return 0;
  if (!strcmp(jc_class_of(doc)->name, "javax/print/SimpleDoc")) return doc_of(doc)->data;
  return call_method(doc, "getPrintData", "()Ljava/lang/Object;", NULL, 0);
}
static int64_t doc_attrs(int64_t doc) {
  if (!doc) return 0;
  if (!strcmp(jc_class_of(doc)->name, "javax/print/SimpleDoc")) return doc_of(doc)->attrs;
  return call_method(doc, "getAttributes", "()Ljavax/print/attribute/DocAttributeSet;", NULL, 0);
}

/* ------------------------------------------------------------- service */
typedef struct pr_service {
  int64_t name;
  int64_t out;
  int32_t disposed;
  int32_t isStream;
  int64_t format;
  int64_t listeners;
  int64_t attrs;
} pr_service;
static pr_service *svc_of(int64_t o) { return o ? (pr_service *)state8(o, sizeof(pr_service)) : NULL; }
static int svc_is_stream(int64_t o) {
  if (!o) return 0;
  const char *cn = jc_class_of(o)->name;
  return !strcmp(cn, "javax/print/StreamPrintService") || !strcmp(cn, "jc/PSStreamPrintService");
}
static int64_t svc_name(int64_t o) {
  if (!svc_is_stream(o) && strcmp(jc_class_of(o)->name, "jc/PSPrintService"))
    return call_method(o, "getName", "()Ljava/lang/String;", NULL, 0);
  pr_service *s = svc_of(o);
  if (!s->name) s->name = S(svc_is_stream(o) ? "JC Stream Printer" : "JC Virtual Printer");
  return s->name;
}
static int64_t mk_print_service(void) {
  int64_t o = new_obj("jc/PSPrintService");
  pr_service *s = svc_of(o);
  s->name = S("JC Virtual Printer");
  return o;
}
static int64_t default_print_service(void) {
  static int64_t svc = 0;
  if (!svc) svc = mk_print_service();
  return svc;
}
static int ps_supported_flavors_make(int64_t **out, int32_t *nout) {
  static int64_t arr = 0;
  if (!arr) {
    arr = new_array_ref("[Ljavax/print/DocFlavor;", 8);
    const char *subs[] = {"STRING","BYTE_ARRAY","INPUT_STREAM","URL","CHAR_ARRAY","READER","SERVICE_FORMATTED","BYTE_ARRAY"};
    const char *mimes[] = {"text/plain; charset=\"utf-16\"","application/octet-stream","application/octet-stream","application/octet-stream","text/plain; charset=\"utf-16\"","text/plain; charset=\"utf-16\"","application/x-java-jvm-local-objectref","application/pdf"};
    const char *reps[] = {"java.lang.String","[B","java.io.InputStream","java.net.URL","[C","java.io.Reader","javax.print.ServiceFormatted","[B"};
    for (int i = 0; i < 8; i++) arr_set(arr, i, mk_flavor(subs[i], mimes[i], reps[i]));
  }
  if (out) *out = NULL;
  if (nout) *nout = 8;
  return 1;
}
static int64_t ps_service_flavors(void) {
  int64_t arr = new_array_ref("[Ljavax/print/DocFlavor;", 8);
  const char *subs[] = {"STRING","BYTE_ARRAY","INPUT_STREAM","URL","CHAR_ARRAY","READER","SERVICE_FORMATTED","BYTE_ARRAY"};
  const char *mimes[] = {"text/plain; charset=\"utf-16\"","application/octet-stream","application/octet-stream","application/octet-stream","text/plain; charset=\"utf-16\"","text/plain; charset=\"utf-16\"","application/x-java-jvm-local-objectref","application/pdf"};
  const char *reps[] = {"java.lang.String","[B","java.io.InputStream","java.net.URL","[C","java.io.Reader","javax.print.ServiceFormatted","[B"};
  for (int i = 0; i < 8; i++) arr_set(arr, i, mk_flavor(subs[i], mimes[i], reps[i]));
  return arr;
}
static int64_t service_attributes_obj(void) {
  int64_t set = make_empty_service_set();
  pr_set *s = set_of(set);
  set_add(s, mk_attr_text("javax/print/attribute/standard/PrinterName", "JC Virtual Printer", 0));
  set_add(s, mk_attr_enum("javax/print/attribute/standard/PrinterState", 3, "idle"));
  set_add(s, mk_attr_enum("javax/print/attribute/standard/PrinterIsAcceptingJobs", 1, "accepting-jobs"));
  set_add(s, mk_attr_enum("javax/print/attribute/standard/ColorSupported", 1, "supported"));
  set_add(s, mk_attr_int("javax/print/attribute/standard/QueuedJobCount", 0));
  return set;
}
static int64_t service_categories_arr(void) {
  static const char *cats[] = {
    "javax/print/attribute/standard/Copies",
    "javax/print/attribute/standard/JobName",
    "javax/print/attribute/standard/Media",
    "javax/print/attribute/standard/OrientationRequested",
    "javax/print/attribute/standard/Sides",
    "javax/print/attribute/standard/Chromaticity",
    "javax/print/attribute/standard/PrintQuality",
    "javax/print/attribute/standard/Finishings",
    "javax/print/attribute/standard/SheetCollate",
    "javax/print/attribute/standard/Destination",
    "javax/print/attribute/standard/RequestingUserName"
  };
  int n = (int)(sizeof(cats) / sizeof(cats[0]));
  int64_t arr = new_array_ref("[Ljava/lang/Class;", n);
  for (int i = 0; i < n; i++) arr_set(arr, i, (int64_t)(intptr_t)jc_class_for_name(cats[i]));
  return arr;
}
static int category_supported(int64_t catClass) {
  const char *n = catClass ? ((jc_class *)(intptr_t)catClass)->name : "";
  if (!strcmp(n, "javax/print/attribute/standard/MediaSizeName") ||
      !strcmp(n, "javax/print/attribute/standard/MediaTray")) return 1;
  return 1;
}
static int64_t default_attr_value(int64_t catClass) {
  const char *n = catClass ? ((jc_class *)(intptr_t)catClass)->name : "";
  if (!strcmp(n, "javax/print/attribute/standard/Copies")) return mk_attr_int(n, 1);
  if (!strcmp(n, "javax/print/attribute/standard/JobName")) return mk_attr_text(n, "", 0);
  if (!strcmp(n, "javax/print/attribute/standard/OrientationRequested")) return mk_attr_enum(n, 3, "portrait");
  if (!strcmp(n, "javax/print/attribute/standard/Chromaticity")) return mk_attr_enum(n, 1, "color");
  if (!strcmp(n, "javax/print/attribute/standard/PrintQuality")) return mk_attr_enum(n, 4, "normal");
  if (!strcmp(n, "javax/print/attribute/standard/Sides")) return mk_attr_enum(n, 0, "one-sided");
  if (!strcmp(n, "javax/print/attribute/standard/Media")) return mk_attr_enum("javax/print/attribute/standard/MediaSizeName", 4, "iso-a4");
  if (!strcmp(n, "javax/print/attribute/standard/MediaSizeName")) return mk_attr_enum(n, 4, "iso-a4");
  return 0;
}

/* ------------------------------------------------------------- job */
typedef struct pr_job {
  int64_t service;
  int64_t attrs;
  int64_t listeners;
  int64_t attrListeners;
} pr_job;
static pr_job *job_of(int64_t o) { return o ? (pr_job *)state8(o, sizeof(pr_job)) : NULL; }
static int64_t mk_job(int64_t service) {
  int64_t o = new_obj("jc/PSDocPrintJob");
  pr_job *j = job_of(o);
  j->service = service;
  j->attrs = make_empty_job_set();
  j->listeners = new_list();
  j->attrListeners = new_list();
  return o;
}
static void fire_job_event(int64_t job, int32_t type, const char *method) {
  pr_job *j = job_of(job);
  if (!j || !j->listeners) return;
  int32_t n = list_size(j->listeners);
  for (int32_t i = 0; i < n; i++) {
    int64_t l = list_get(j->listeners, i);
    if (!l) continue;
    int64_t ev = new_obj("javax/print/event/PrintJobEvent");
    *(int64_t *)((char *)(intptr_t)ev + 8) = job;
    *(int32_t *)((char *)(intptr_t)ev + 16) = type;
    int64_t args[1] = { ev };
    call_iface(l, "javax/print/event/PrintJobListener", method, "(Ljavax/print/event/PrintJobEvent;)V", args, 1);
  }
}
static void write_service_bytes(int64_t svc, const uint8_t *p, int32_t n) {
  pr_service *s = svc_of(svc);
  if (s && s->out && n > 0) jc_out_write_bytes_any(s->out, p, n);
}
static void job_print(int64_t job, int64_t doc, int64_t reqAttrs) {
  pr_job *j = job_of(job);
  if (!j) return;
  int64_t svc = j->service;
  int64_t data = doc_data(doc);
  int64_t flavor = doc_flavor(doc);
  char *mime = flavor ? U(flavor_of(flavor)->mime) : NULL;
  pr_service *s = svc_of(svc);
  if (s && s->isStream && s->out && data) {
    const char *cn = jc_class_of(data)->name;
    if (!strcmp(cn, "java/lang/String")) {
      char *u = U(data); write_service_bytes(svc, (const uint8_t *)u, (int32_t)strlen(u));
    } else if (!strcmp(cn, "[B")) {
      jc_array *a = (jc_array *)(intptr_t)data;
      write_service_bytes(svc, (const uint8_t *)a->data, a->length);
    } else if (!strcmp(cn, "java/io/InputStream") || strstr(cn, "InputStream")) {
      int32_t len = 0; char *all = jc_stream_slurp(data, &len);
      write_service_bytes(svc, (const uint8_t *)all, len);
    }
  }
  /* Copy request attributes into job attributes, mark completed. */
  int64_t ja = j->attrs;
  pr_set *dst = set_of(ja);
  if (reqAttrs) {
    pr_set *src = set_of(reqAttrs);
    if (src) for (int32_t i = 0; i < src->n; i++) set_add(dst, src->items[i]);
  }
  set_add(dst, mk_attr_enum("javax/print/attribute/standard/JobState", 9, "completed"));
  set_add(dst, mk_attr_int("javax/print/attribute/standard/NumberOfDocuments", 1));
  set_add(dst, mk_attr_int("javax/print/attribute/standard/JobImpressionsCompleted", 1));
  (void)mime;
  if (j->attrListeners) {
    int32_t an = list_size(j->attrListeners);
    for (int32_t i = 0; i < an; i++) {
      int64_t l = list_get(j->attrListeners, i);
      if (!l) continue;
      int64_t ev = new_obj("javax/print/event/PrintJobAttributeEvent");
      *(int64_t *)((char *)(intptr_t)ev + 8) = job;
      *(int64_t *)((char *)(intptr_t)ev + 16) = ja;
      int64_t args[1] = { ev };
      call_iface(l, "javax/print/event/PrintJobAttributeListener", "attributeUpdate",
                 "(Ljavax/print/event/PrintJobAttributeEvent;)V", args, 1);
    }
  }
  fire_job_event(job, 106, "printDataTransferCompleted");
  fire_job_event(job, 102, "printJobCompleted");
  fire_job_event(job, 105, "printJobNoMoreEvents");
}

/* ------------------------------------------------ service lookup list */
static int64_t g_services[32];
static int32_t g_service_count = 0;
static int64_t all_services_arr(int64_t flavor) {
  if (!g_service_count) {
    g_services[g_service_count++] = default_print_service();
  }
  int64_t arr = new_array_ref("[Ljavax/print/PrintService;", g_service_count);
  int32_t out = 0;
  for (int32_t i = 0; i < g_service_count; i++) {
    int ok = 1;
    if (flavor) {
      int64_t sup = ps_service_flavors();
      ok = 0;
      for (int32_t k = 0; k < arr_len(sup); k++) if (flavor_equal(arr_get(sup, k), flavor)) ok = 1;
    }
    if (ok) arr_set(arr, out++, g_services[i]);
  }
  if (out == g_service_count) return arr;
  int64_t res = new_array_ref("[Ljavax/print/PrintService;", out);
  for (int32_t i = 0; i < out; i++) arr_set(res, i, arr_get(arr, i));
  return res;
}

/* --------------------------------------------- static object factory */
int64_t jc_pr_static_obj_spec(const char *spec) {
  if (!strncmp(spec, "flavor|", 7)) {
    const char *p = spec + 7;
    const char *q = strchr(p, '|');
    if (!q) return 0;
    char sub[32]; size_t sn = (size_t)(q - p); if (sn >= sizeof sub) sn = sizeof sub - 1;
    memcpy(sub, p, sn); sub[sn] = 0;
    const char *mime = q + 1;
    const char *r = strchr(mime, '|');
    char mbuf[256], rbuf[128];
    if (r) {
      size_t mn = (size_t)(r - mime); if (mn >= sizeof mbuf) mn = sizeof mbuf - 1;
      memcpy(mbuf, mime, mn); mbuf[mn] = 0;
      snprintf(rbuf, sizeof rbuf, "%s", r + 1);
    } else { snprintf(mbuf, sizeof mbuf, "%s", mime); snprintf(rbuf, sizeof rbuf, "%s", rep_for_sub(sub)); }
    return mk_flavor(sub, mbuf, rbuf);
  }
  if (!strncmp(spec, "enum|", 5)) {
    const char *cls = spec + 5;
    const char *bar = strchr(cls, '|');
    char cbuf[160]; size_t cn = bar ? (size_t)(bar - cls) : strlen(cls);
    if (cn >= sizeof cbuf) cn = sizeof cbuf - 1;
    memcpy(cbuf, cls, cn); cbuf[cn] = 0;
    const char *disp = bar ? bar + 1 : "";
    const char *bar2 = strchr(disp, '|');
    char dbuf[160]; size_t dn = bar2 ? (size_t)(bar2 - disp) : strlen(disp);
    if (dn >= sizeof dbuf) dn = sizeof dbuf - 1;
    memcpy(dbuf, disp, dn); dbuf[dn] = 0;
    int32_t val = bar2 ? atoi(bar2 + 1) : 0;
    return mk_attr_enum(cbuf, val, dbuf);
  }
  if (!strncmp(spec, "mediasize|", 10)) {
    const char *p = spec + 10;
    int x = atoi(p);
    const char *b = strchr(p, '|'); if (!b) return 0;
    int y = atoi(b + 1);
    const char *nm = strchr(b + 1, '|'); if (!nm) return 0;
    int64_t o = new_obj("javax/print/attribute/standard/MediaSize");
    pr_attr *a = attr_of(o); a->kind = 3; a->xum = x; a->yum = y;
    a->sval = S(nm + 1);
    return o;
  }
  return 0;
}

/* --------------------------------------------------------- dispatcher */
int64_t jc_pr_dispatch(int32_t op, int64_t o,
                       int64_t a0, int64_t a1, int64_t a2, int64_t a3,
                       int64_t a4, int64_t a5, int64_t a6, int64_t a7,
                       int64_t a8, int64_t a9, int64_t a10, int64_t a11,
                       int64_t a12, int64_t a13) {
  (void)a4;(void)a5;(void)a6;(void)a7;(void)a8;(void)a9;(void)a10;(void)a11;(void)a12;(void)a13;
  switch (op) {
    /* Doc / SimpleDoc / MultiDoc */
    case PS_pr_Doc_getDocFlavor:
    case PS_pr_SimpleDoc_getDocFlavor:
      return doc_of(o)->flavor;
    case PS_pr_Doc_getPrintData:
    case PS_pr_SimpleDoc_getPrintData:
      return doc_of(o)->data;
    case PS_pr_Doc_getAttributes:
    case PS_pr_SimpleDoc_getAttributes:
      return doc_of(o)->attrs;
    case PS_pr_Doc_getReaderForText:
    case PS_pr_SimpleDoc_getReaderForText: {
      int64_t d = doc_of(o)->data;
      if (d && !strcmp(jc_class_of(d)->name, "java/io/Reader")) return d;
      if (d && !strcmp(jc_class_of(d)->name, "java/lang/String")) {
        int64_t r = new_obj("java/io/StringReader");
        jc_reader_init(r, d);
        return r;
      }
      return 0;
    }
    case PS_pr_Doc_getStreamForBytes:
    case PS_pr_SimpleDoc_getStreamForBytes: {
      int64_t d = doc_of(o)->data;
      if (!d) return 0;
      const char *cn = jc_class_of(d)->name;
      if (strstr(cn, "InputStream")) return d;
      if (!strcmp(cn, "[B")) {
        jc_array *a = (jc_array *)(intptr_t)d;
        return jc_input_stream_bytes((const void *)a->data, a->length);
      }
      if (!strcmp(cn, "java/lang/String")) {
        char *u = U(d);
        return jc_input_stream_bytes(u, (int32_t)strlen(u));
      }
      return 0;
    }
    case PS_pr_SimpleDoc_init: {
      pr_doc *d = doc_of(o); d->data = a0; d->flavor = a1; d->attrs = a2; return 0;
    }
    case PS_pr_MultiDoc_getDoc: return call_method(o, "getDoc", "()Ljavax/print/Doc;", NULL, 0);
    case PS_pr_MultiDoc_next: return call_method(o, "next", "()Ljavax/print/MultiDoc;", NULL, 0);
    case PS_pr_MultiDocPrintJob_print: return 0;

    /* DocFlavor */
    case PS_pr_DocFlavor_init: {
      pr_flavor *f = flavor_of(o); f->mime = a0; f->rep = a1; return 0;
    }
    case PS_pr_DocFlavor_STRING_init:
    case PS_pr_DocFlavor_BYTE_ARRAY_init:
    case PS_pr_DocFlavor_INPUT_STREAM_init:
    case PS_pr_DocFlavor_URL_init:
    case PS_pr_DocFlavor_CHAR_ARRAY_init:
    case PS_pr_DocFlavor_READER_init:
    case PS_pr_DocFlavor_SERVICE_FORMATTED_init: {
      const char *cn = jc_class_of(o)->name;
      const char *sub = cn + strlen("javax/print/DocFlavor$");
      pr_flavor *f = flavor_of(o); f->mime = a0; f->rep = S(rep_for_sub(sub)); return 0;
    }
    case PS_pr_DocFlavor_getMimeType: return flavor_of(o)->mime;
    case PS_pr_DocFlavor_getMediaType: {
      char *m = U(flavor_of(o)->mime); char *semi = strchr(m, ';'); if (semi) *semi = 0; char *slash = strchr(m, '/'); if (slash) *slash = 0; return S(m);
    }
    case PS_pr_DocFlavor_getMediaSubtype: {
      char *m = U(flavor_of(o)->mime); char *slash = strchr(m, '/'); if (!slash) return S(""); char *p = slash + 1; char *semi = strchr(p, ';'); if (semi) *semi = 0; return S(p);
    }
    case PS_pr_DocFlavor_getParameter: {
      char *key = U(a0); char *m = U(flavor_of(o)->mime); char *p = m;
      while ((p = strchr(p, ';'))) {
        p++; while (*p == ' ') p++;
        char *eq = strchr(p, '='); if (!eq) break;
        size_t kn = (size_t)(eq - p); char *e = eq + 1;
        while (*e == ' ' || *e == '"') e++;
        char *end = e; while (*end && *end != ';' && *end != '"') end++;
        if (strlen(key) == kn && strncasecmp(key, p, kn) == 0) {
          char *v = (char *)GC_MALLOC((size_t)(end - e) + 1);
          memcpy(v, e, (size_t)(end - e)); v[end - e] = 0; return S(v);
        }
        p = end;
      }
      return 0;
    }
    case PS_pr_DocFlavor_getRepresentationClassName: return flavor_of(o)->rep;
    case PS_pr_DocFlavor_toString: {
      char *m = U(flavor_of(o)->mime); char *r = U(flavor_of(o)->rep);
      if (strstr(m, "class=")) return S(m);
      char buf[512]; snprintf(buf, sizeof buf, "%s; class=\"%s\"", m, r); return S(buf);
    }
    case PS_pr_DocFlavor_hashCode: {
      char *u = U(flavor_of(o)->mime); int32_t h = 0; for (; *u; u++) h = h * 31 + (unsigned char)*u; return h;
    }
    case PS_pr_DocFlavor_equals:
      return flavor_equal(o, a0);

    /* PrintService */
    case PS_PrintService_getName: return svc_name(o);
    case PS_PrintService_createPrintJob: return mk_job(o);
    case PS_PrintService_addListener: {
      pr_service *s = svc_of(o); if (!s->listeners) s->listeners = new_list(); list_add(s->listeners, a0); return 0;
    }
    case PS_PrintService_removeListener: {
      pr_service *s = svc_of(o); if (s->listeners) jc_list_remove_obj(s->listeners, a0); return 0;
    }
    case PS_PrintService_getAttributes:
    case PS_PrintService_getAttribute: {
      int64_t set = service_attributes_obj();
      if (op == PS_PrintService_getAttributes) return set;
      pr_set *s = set_of(set);
      if (a0) { int64_t found = set_remove_cat(s, a0); return found; }
      return 0;
    }
    case PS_PrintService_getSupportedDocFlavors: return ps_service_flavors();
    case PS_PrintService_isDocFlavorSupported: return a0 != 0;
    case PS_PrintService_getSupportedAttributeCategories: return service_categories_arr();
    case PS_PrintService_isAttributeCategorySupported: return category_supported(a0);
    case PS_PrintService_getDefaultAttributeValue: return default_attr_value(a0);
    case PS_PrintService_getSupportedAttributeValues: return default_attr_value(a0);
    case PS_PrintService_isAttributeValueSupported: return a0 != 0;
    case PS_PrintService_getUnsupportedAttributes: {
      int64_t set = new_set_obj("javax/print/attribute/HashAttributeSet"); return set;
    }
    case PS_PrintService_getServiceUIFactory: return 0;
    case PS_PrintService_equals: return a0 == o;
    case PS_PrintService_hashCode: return (int32_t)((intptr_t)o >> 3);

    /* DocPrintJob */
    case PS_DocPrintJob_getPrintService: return job_of(o)->service;
    case PS_DocPrintJob_getAttributes: return job_of(o)->attrs;
    case PS_DocPrintJob_addListener: {
      pr_job *j = job_of(o); list_add(j->listeners, a0);
      return 0;
    }
    case PS_DocPrintJob_removeListener: {
      pr_job *j = job_of(o); jc_list_remove_obj(j->listeners, a0); return 0;
    }
    case PS_DocPrintJob_addAttrListener: {
      pr_job *j = job_of(o); list_add(j->attrListeners, a0); return 0;
    }
    case PS_DocPrintJob_removeAttrListener: {
      pr_job *j = job_of(o); jc_list_remove_obj(j->attrListeners, a0); return 0;
    }
    case PS_DocPrintJob_print: job_print(o, a0, a1); return 0;
    case PS_pr_MultiDocPrintService_createMultiDocPrintJob: return mk_job(o);

    /* StreamPrintService */
    case PS_pr_StreamPrintService_init: {
      pr_service *s = svc_of(o); s->out = a0; s->isStream = 1; return 0;
    }
    case PS_pr_StreamPrintService_getOutputStream: return svc_of(o)->out;
    case PS_StreamPrintService_getOutputFormat: {
      pr_service *s = svc_of(o); return s->format ? s->format : S("application/postscript");
    }
    case PS_StreamPrintService_dispose: { pr_service *s = svc_of(o); s->disposed = 1; return 0; }
    case PS_StreamPrintService_isDisposed: return svc_of(o)->disposed;

    /* StreamPrintServiceFactory */
    case PS_SSFactory_init: { svc_of(o); return 0; }
    case PS_pr_StreamPrintServiceFactory_lookupStreamPrintServiceFactories: {
      const char *fmt = a1 ? U(a1) : NULL;
      const char *fmts[3] = {"application/postscript", "application/pdf", "image/png"};
      int keep[3] = {1,1,1};
      if (fmt && *fmt) {
        for (int i = 0; i < 3; i++) keep[i] = strcmp(fmt, fmts[i]) == 0;
      }
      int n = 0; for (int i = 0; i < 3; i++) n += keep[i];
      int64_t arr = new_array_ref("[Ljavax/print/StreamPrintServiceFactory;", n);
      int k = 0;
      for (int i = 0; i < 3; i++) if (keep[i]) {
        int64_t f = new_obj("jc/PSStreamPrintServiceFactory");
        pr_service *s = svc_of(f); s->format = S(fmts[i]); s->name = S("JC Stream Printer");
        arr_set(arr, k++, f);
      }
      (void)a0;
      return arr;
    }
    case PS_SSFactory_getOutputFormat: {
      pr_service *s = svc_of(o); return s->format ? s->format : S("application/postscript");
    }
    case PS_SSFactory_getSupportedDocFlavors: return ps_service_flavors();
    case PS_SSFactory_getPrintService: {
      int64_t f = new_obj("jc/PSStreamPrintService");
      pr_service *s = svc_of(f); s->out = a0; s->isStream = 1; s->name = S("JC Stream Printer");
      pr_service *fs = svc_of(o); s->format = fs->format; return f;
    }

    /* PrintServiceLookup */
    case PS_pr_PrintServiceLookup_init: { svc_of(o); return 0; }
    case PS_pr_PrintServiceLookup_lookupPrintServices:
      return all_services_arr(a0);
    case PS_pr_PrintServiceLookup_lookupMultiDocPrintServices:
      return new_array_ref("[Ljavax/print/MultiDocPrintService;", 0);
    case PS_pr_PrintServiceLookup_lookupDefaultPrintService:
      return default_print_service();
    case PS_pr_PrintServiceLookup_registerServiceProvider: return 0;
    case PS_pr_PrintServiceLookup_registerService: {
      if (!a0) return 0;
      for (int32_t i = 0; i < g_service_count; i++) if (g_services[i] == a0) return 0;
      if (g_service_count < 32) g_services[g_service_count++] = a0;
      return 1;
    }
    case PS_pr_PrintServiceLookup_getPrintServices:
    case PS_pr_PrintServiceLookup_getPrintServices_2:
      return all_services_arr(op == PS_pr_PrintServiceLookup_getPrintServices ? a0 : 0);
    case PS_pr_PrintServiceLookup_getMultiDocPrintServices:
      return new_array_ref("[Ljavax/print/MultiDocPrintService;", 0);
    case PS_pr_PrintServiceLookup_getDefaultPrintService:
      return default_print_service();
    case PS_pr_ServiceUIFactory_init: return 0;
    case PS_pr_ServiceUIFactory_getUI: return 0;

    /* PrintException */
    case PS_pr_PrintException_init: jc_throwable_init(o, 0); return 0;
    case PS_pr_PrintException_init_2: jc_throwable_init(o, a0); return 0;
    case PS_pr_PrintException_init_3: jc_throwable_init_cause_only(o, a0); *(int64_t *)((char *)(intptr_t)o + 40) = a0; return 0;
    case PS_pr_PrintException_init_4: jc_throwable_init_cause(o, a0, a1); *(int64_t *)((char *)(intptr_t)o + 40) = a1; return 0;
    case PS_pr_PrintException_getException: return *(int64_t *)((char *)(intptr_t)o + 40);

    /* Attribute / AttributeSet */
    case PS_pr_attribute_Attribute_getName: return attr_name_str(o);
    case PS_pr_attribute_Attribute_getCategory: return attr_category_obj(o);
    case PS_AttrSet_init:
    case PS_AttrSet_initClass: return 0;
    case PS_AttrSet_initAttr:
    case PS_AttrSet_initAttrClass: { pr_set *s = set_of(o); set_reset(s); set_add(s, a0); return 0; }
    case PS_AttrSet_initSet:
    case PS_AttrSet_initSetClass: {
      pr_set *s = set_of(o); set_reset(s);
      if (a0) { pr_set *src = set_of(a0); if (src) { s->n = src->n; s->cap = src->n; s->items = NULL; if (s->n) { s->items = (int64_t *)GC_MALLOC((size_t)s->n * sizeof(int64_t)); memcpy(s->items, src->items, (size_t)s->n * sizeof(int64_t)); } } else set_add_all(s, a0); }
      return 0;
    }
    case PS_AttrSet_initArr:
    case PS_AttrSet_initArrClass:
    case PS_AttrSet_initArr2: {
      pr_set *s = set_of(o); set_reset(s); int32_t n = arr_len(a0);
      for (int32_t i = 0; i < n; i++) set_add(s, arr_get(a0, i)); return 0;
    }
    case PS_AttrSet_get: {
      pr_set *s = set_of(o); if (!a0) return 0;
      for (int32_t i = 0; i < s->n; i++) if (attr_category_obj(s->items[i]) == a0) return s->items[i];
      return 0;
    }
    case PS_AttrSet_add: {
      pr_set *s = set_of(o);
      if (!a0) throw_cls("java/lang/NullPointerException", NULL);
      int had = 0; for (int32_t i = 0; i < s->n; i++) if (attr_category_obj(s->items[i]) == attr_category_obj(a0)) had = 1;
      set_add(s, a0); return had ? 0 : 1;
    }
    case PS_AttrSet_removeClass: {
      pr_set *s = set_of(o); return set_remove_cat(s, a0) ? 1 : 0;
    }
    case PS_AttrSet_removeAttr: {
      pr_set *s = set_of(o);
      for (int32_t i = 0; i < s->n; i++) if (s->items[i] == a0 || attr_equal(s->items[i], a0)) {
        for (int32_t j = i + 1; j < s->n; j++) s->items[j-1] = s->items[j]; s->n--; return 1;
      }
      return 0;
    }
    case PS_AttrSet_containsKey: {
      pr_set *s = set_of(o);
      for (int32_t i = 0; i < s->n; i++) if (attr_category_obj(s->items[i]) == a0) return 1;
      return 0;
    }
    case PS_AttrSet_containsValue: {
      pr_set *s = set_of(o);
      for (int32_t i = 0; i < s->n; i++) if (s->items[i] == a0 || attr_equal(s->items[i], a0)) return 1;
      return 0;
    }
    case PS_AttrSet_addAll: { pr_set *s = set_of(o); int32_t before = s->n; set_add_all(s, a0); return s->n != before; }
    case PS_AttrSet_size: return set_of(o)->n;
    case PS_AttrSet_toArray: {
      pr_set *s = set_of(o); int64_t arr = new_array_ref("[Ljavax/print/attribute/Attribute;", s->n);
      for (int32_t i = 0; i < s->n; i++) arr_set(arr, i, s->items[i]); return arr;
    }
    case PS_AttrSet_clear: set_of(o)->n = 0; return 0;
    case PS_AttrSet_isEmpty: return set_of(o)->n == 0;
    case PS_AttrSet_equals: {
      if (!a0) return 0; pr_set *a = set_of(o), *b = set_of(a0);
      if (!a || !b || a->n != b->n) return 0;
      for (int32_t i = 0; i < a->n; i++) {
        int found = 0; for (int32_t k = 0; k < b->n; k++) if (attr_equal(a->items[i], b->items[k])) found = 1;
        if (!found) return 0;
      }
      return 1;
    }
    case PS_AttrSet_hashCode: {
      pr_set *s = set_of(o); int32_t h = 0; for (int32_t i = 0; i < s->n; i++) h += attr_hash(s->items[i]); return h;
    }
    case PS_pr_attribute_HashAttributeSet_clone: {
      int64_t n = new_set_obj(jc_class_of(o)->name); pr_set *dst = set_of(n);
      int64_t arr = new_array_ref("[Ljavax/print/attribute/Attribute;", 0); (void)arr;
      pr_set *src = set_of(o);
      for (int32_t i = 0; i < src->n; i++) set_add(dst, src->items[i]);
      return n;
    }

    /* attribute syntax classes */
    case PS_IntSyntax_init: {
      pr_attr *a = attr_of(o); a->kind = 0; a->ival = (int32_t)a0; return 0;
    }
    case PS_IntSyntax_init3: {
      pr_attr *a = attr_of(o); a->kind = 0; a->ival = (int32_t)a0; return 0;
    }
    case PS_IntSyntax_getValue: return attr_of(o)->ival;
    case PS_TextSyntax_init: {
      pr_attr *a = attr_of(o); a->kind = 1; a->sval = a0; a->loc = a1; return 0;
    }
    case PS_TextSyntax_getValue: return attr_of(o)->sval;
    case PS_TextSyntax_getLocale: return attr_of(o)->loc;
    case PS_TextSyntax_hashCode: return attr_hash(o);
    case PS_TextSyntax_toString: return attr_of(o)->sval ? attr_of(o)->sval : S("null");
    case PS_DateSyntax_init: { pr_attr *a = attr_of(o); a->kind = 5; a->obj = a0; return 0; }
    case PS_DateSyntax_getValue: return attr_of(o)->obj;
    case PS_EnumSyntax_init: {
      pr_attr *a = attr_of(o); a->kind = 2; a->ival = (int32_t)a0; return 0;
    }
    case PS_EnumSyntax_getValue: return attr_of(o)->ival;
    case PS_EnumSyntax_toString: {
      pr_attr *a = attr_of(o);
      if (a->sval) return a->sval;
      char b[64]; snprintf(b, sizeof b, "%d", a->ival); return S(b);
    }
    case PS_Size2D_initF: {
      pr_attr *a = attr_of(o); a->kind = 3; float unit = (float)(int32_t)a2;
      a->xum = (int64_t)(bits_f(a0) * unit); a->yum = (int64_t)(bits_f(a1) * unit); return 0;
    }
    case PS_Size2D_initI: {
      pr_attr *a = attr_of(o); a->kind = 3; int32_t unit = (int32_t)a2;
      a->xum = (int64_t)(int32_t)a0 * unit; a->yum = (int64_t)(int32_t)a1 * unit; return 0;
    }
    case PS_MediaSize_initFName: {
      pr_attr *a = attr_of(o); a->kind = 3; float unit = (float)(int32_t)a2;
      a->xum = (int64_t)(bits_f(a0) * unit); a->yum = (int64_t)(bits_f(a1) * unit); a->obj = a3; return 0;
    }
    case PS_MediaSize_initIName: {
      pr_attr *a = attr_of(o); a->kind = 3; int32_t unit = (int32_t)a2;
      a->xum = (int64_t)(int32_t)a0 * unit; a->yum = (int64_t)(int32_t)a1 * unit; a->obj = a3; return 0;
    }
    case PS_Size2D_getSize: {
      pr_attr *a = attr_of(o); int32_t unit = (int32_t)a0;
      int64_t arr = (int64_t)(intptr_t)jc_newarray(jc_class_for_name("[F"), 2, 4);
      jc_array *ar = (jc_array *)(intptr_t)arr; float *fp = (float *)ar->data;
      fp[0] = unit ? (float)a->xum / unit : (float)a->xum; fp[1] = unit ? (float)a->yum / unit : (float)a->yum; return arr;
    }
    case PS_Size2D_getX: { pr_attr *a = attr_of(o); int32_t unit = (int32_t)a0; return f_bits(unit ? (float)a->xum / unit : (float)a->xum); }
    case PS_Size2D_getY: { pr_attr *a = attr_of(o); int32_t unit = (int32_t)a0; return f_bits(unit ? (float)a->yum / unit : (float)a->yum); }
    case PS_Size2D_toString2: {
      pr_attr *a = attr_of(o); float unit = (float)(int32_t)a0; char *un = U(a1);
      char b[128]; snprintf(b, sizeof b, "%gx%g %s", unit ? a->xum/unit : (double)a->xum, unit ? a->yum/unit : (double)a->yum, un ? un : "um"); return S(b);
    }
    case PS_Size2D_toString: { pr_attr *a = attr_of(o); char b[128]; snprintf(b, sizeof b, "%dx%d um", (int)a->xum, (int)a->yum); return S(b); }
    case PS_Size2D_getXum: return (int32_t)attr_of(o)->xum;
    case PS_Size2D_getYum: return (int32_t)attr_of(o)->yum;
    case PS_MediaSize_getName: return attr_of(o)->obj;
    case PS_MediaSize_forName: {
      if (!a0) return 0;
      pr_attr *na = attr_of(a0);
      char *name = na && na->sval ? U(na->sval) : NULL;
      if (!name) return 0;
      int n = (int)(sizeof(ps_obj_specs)/sizeof(ps_obj_specs[0]));
      for (int i = 0; i < n; i++) {
        const char *sp = ps_obj_specs[i];
        if (strncmp(sp, "mediasize|", 10)) continue;
        const char *p = sp + 10; const char *b1 = strchr(p, '|'); if (!b1) continue;
        const char *b2 = strchr(b1 + 1, '|'); if (!b2) continue;
        if (strcmp(b2 + 1, name) == 0) {
          int64_t o2 = new_obj("javax/print/attribute/standard/MediaSize");
          pr_attr *a = attr_of(o2); a->kind = 3; a->xum = atoi(p); a->yum = atoi(b1 + 1); a->obj = a0; return o2;
        }
      }
      return 0;
    }
    case PS_MediaSize_find: {
      int units = (int32_t)a2; int64_t xum = (int64_t)(bits_f(a0) * units), yum = (int64_t)(bits_f(a1) * units);
      int n = (int)(sizeof(ps_obj_specs)/sizeof(ps_obj_specs[0]));
      const char *bestName = NULL; int bestIdx = -1;
      for (int i = 0; i < n; i++) {
        const char *sp = ps_obj_specs[i];
        if (strncmp(sp, "mediasize|", 10)) continue;
        const char *p = sp + 10; const char *b1 = strchr(p, '|'); if (!b1) continue;
        const char *b2 = strchr(b1 + 1, '|'); if (!b2) continue;
        int64_t x = atoi(p), y = atoi(b1 + 1);
        int64_t dx = x - xum; if (dx < 0) dx = -dx; int64_t dy = y - yum; if (dy < 0) dy = -dy;
        if (dx < 2000 && dy < 2000) { bestName = b2 + 1; bestIdx = i; break; }
      }
      if (!bestIdx && bestIdx != 0) return 0;
      if (!bestName) return 0;
      for (int i = 0; i < n; i++) {
        const char *sp = ps_obj_specs[i];
        if (strncmp(sp, "enum|", 5)) continue;
        const char *p = sp + 5; const char *b1 = strchr(p, '|'); if (!b1) continue;
        const char *b2 = strchr(b1 + 1, '|'); if (!b2) continue;
        if (!strncmp(p, "javax/print/attribute/standard/MediaSizeName|", 45) && !strcmp(b2 + 1, bestName))
          return jc_ps_static_obj(i);
      }
      return 0;
    }
    case PS_UriSyntax_init: { pr_attr *a = attr_of(o); a->kind = 4; a->obj = a0; return 0; }
    case PS_UriSyntax_getURI: return attr_of(o)->obj;
    case PS_Syntax_clone: {
      int64_t n = new_obj(jc_class_of(o)->name);
      pr_attr *a = attr_of(o), *b = attr_of(n); if (a && b) *b = *a;
      return n;
    }
    case PS_Syntax_toString:
    case PS_Attr_getName:
      if (op == PS_Attr_getName) return attr_name_str(o);
      if (attr_of(o)->kind == 4 || attr_of(o)->kind == 5) {
        int64_t obj = attr_of(o)->obj;
        if (obj) { int64_t s = call_method(obj, "toString", "()Ljava/lang/String;", NULL, 0); if (s) return s; }
        return S("null");
      }
      if (attr_of(o)->kind == 1) return attr_of(o)->sval ? attr_of(o)->sval : S("null");
      if (attr_of(o)->kind == 2) { if (attr_of(o)->sval) return attr_of(o)->sval; return S(""); }
      { char b[64]; snprintf(b, sizeof b, "%d", attr_of(o)->ival); return S(b); }
    case PS_IntSyntax_toString: { char b[64]; snprintf(b, sizeof b, "%d", attr_of(o)->ival); return S(b); }
    case PS_Attr_getCategory:
      return attr_category_obj(o);
    case PS_Syntax_equals:
      if (op == PS_Syntax_equals) {
        if (!a0) return 0;
        if (attr_of(o) && attr_of(a0)) return attr_equal(o, a0);
        return o == a0;
      }
      return 0;
    case PS_IntSyntax_hashCode:
    case PS_Syntax_hashCode:
      return attr_hash(o);

    /* print events */
    case PS_pr_event_PrintEvent_init: *(int64_t *)((char *)(intptr_t)o + 8) = a0; return 0;
    case PS_pr_event_PrintEvent_toString: return S("javax.print.event.PrintEvent");
    case PS_pr_event_PrintJobEvent_init:
      *(int64_t *)((char *)(intptr_t)o + 8) = a0;
      *(int32_t *)((char *)(intptr_t)o + 16) = (int32_t)a1; return 0;
    case PS_pr_event_PrintJobEvent_getPrintEventType: return *(int32_t *)((char *)(intptr_t)o + 16);
    case PS_pr_event_PrintJobEvent_getPrintJob: return *(int64_t *)((char *)(intptr_t)o + 8);
    case PS_pr_event_PrintJobAttributeEvent_init:
      *(int64_t *)((char *)(intptr_t)o + 8) = a0;
      *(int64_t *)((char *)(intptr_t)o + 16) = a1; return 0;
    case PS_pr_event_PrintJobAttributeEvent_getPrintJob: return *(int64_t *)((char *)(intptr_t)o + 8);
    case PS_pr_event_PrintJobAttributeEvent_getAttributes: return *(int64_t *)((char *)(intptr_t)o + 16);
    case PS_pr_event_PrintServiceAttributeEvent_init:
      *(int64_t *)((char *)(intptr_t)o + 8) = a0;
      *(int64_t *)((char *)(intptr_t)o + 16) = a1; return 0;
    case PS_pr_event_PrintServiceAttributeEvent_getPrintService: return *(int64_t *)((char *)(intptr_t)o + 8);
    case PS_pr_event_PrintServiceAttributeEvent_getAttributes: return *(int64_t *)((char *)(intptr_t)o + 16);
    case PS_pr_event_PrintJobListener_printDataTransferCompleted:
    case PS_pr_event_PrintJobListener_printJobCompleted:
    case PS_pr_event_PrintJobListener_printJobFailed:
    case PS_pr_event_PrintJobListener_printJobCanceled:
    case PS_pr_event_PrintJobListener_printJobNoMoreEvents:
    case PS_pr_event_PrintJobListener_printJobRequiresAttention:
    case PS_PrintJobAttrListener_update:
    case PS_PrintSvcAttrListener_update:
      return 0;
    default: return 0;
  }
}

/* javax.sound.sampled and javax.sound.midi virtual implementations. */
#include "jc_ps_internal.h"
#include <ctype.h>
#include <math.h>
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
static double bits_d(int64_t b) { double d; memcpy(&d, &b, 8); return d; }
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
  if (ar->elem_size == 8) ((int64_t *)ar->data)[i] = v;
  else ((int32_t *)ar->data)[i] = (int32_t)v;
}
static int64_t new_byte_array(const unsigned char *d, int n) {
  if (n < 0) n = 0;
  jc_array *a = (jc_array *)jc_newarray(jc_class_for_name("[B"), n, 1);
  if (n > 0 && d) memcpy(a->data, d, (size_t)n);
  return (int64_t)(intptr_t)a;
}
static unsigned char *byte_array_copy(int64_t obj, int *len) {
  if (!obj) { if (len) *len = 0; return NULL; }
  jc_array *a = (jc_array *)(intptr_t)obj;
  int n = a->length;
  if (len) *len = n;
  unsigned char *d = (unsigned char *)GC_MALLOC((size_t)n + 1);
  if (n) memcpy(d, a->data, (size_t)n);
  d[n] = 0;
  return d;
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
static void list_add(int64_t l, int64_t v) { if (l) jc_list_add(l, v); }
static int32_t list_size(int64_t l) { return l ? jc_list_size(l) : 0; }
static int64_t list_get(int64_t l, int32_t i) { return l ? jc_list_get(l, i) : 0; }
static void list_remove(int64_t l, int64_t v) { if (l) jc_list_remove_obj(l, v); }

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

/* Small string-object layout used by Encoding/Type/Info/Control.Type/etc. */
typedef struct snd_info {
  int64_t name, vendor, desc, version;
} snd_info;
static snd_info *info_of(int64_t o) { return o ? (snd_info *)state8(o, sizeof(snd_info)) : NULL; }
static int64_t mk_info(const char *cls, const char *name, const char *vendor,
                       const char *desc, const char *version) {
  int64_t o = new_obj(cls);
  snd_info *i = info_of(o);
  if (i) { i->name = S(name); i->vendor = S(vendor); i->desc = S(desc); i->version = S(version); }
  return o;
}
static int64_t name_of_obj(int64_t o) {
  if (!o) return 0;
  const char *cn = jc_class_of(o)->name;
  if (!strcmp(cn, "javax/sound/sampled/AudioFormat$Encoding") ||
      !strcmp(cn, "javax/sound/sampled/LineEvent$Type") ||
      !strcmp(cn, "javax/sound/sampled/Control$Type") ||
      !strcmp(cn, "javax/sound/sampled/BooleanControl$Type") ||
      !strcmp(cn, "javax/sound/sampled/FloatControl$Type") ||
      !strcmp(cn, "javax/sound/sampled/EnumControl$Type") ||
      !strcmp(cn, "javax/sound/sampled/CompoundControl$Type") ||
      !strcmp(cn, "javax/sound/midi/Sequencer$SyncMode")) {
    snd_info *i = info_of(o); return i ? i->name : 0;
  }
  if (!strcmp(cn, "javax/sound/sampled/Mixer$Info") ||
      !strcmp(cn, "javax/sound/midi/MidiDevice$Info")) {
    snd_info *i = info_of(o); return i ? i->name : 0;
  }
  if (!strcmp(cn, "javax/sound/sampled/AudioFileFormat$Type")) {
    snd_info *i = info_of(o); return i ? i->name : 0;
  }
  return 0;
}
static const char *cname_of_obj(int64_t o) {
  int64_t s = name_of_obj(o);
  return s ? U(s) : "";
}

/* --------------------------------------------------------- AudioFormat */
typedef struct snd_fmt {
  int64_t encoding;
  float sampleRate;
  int32_t sampleSize, channels, frameSize;
  float frameRate;
  int32_t bigEndian;
  int64_t props;
} snd_fmt;
static snd_fmt *fmt_of(int64_t o) { return o ? (snd_fmt *)state8(o, sizeof(snd_fmt)) : NULL; }
static const char *enc_name(int64_t enc) {
  if (!enc) return "";
  const char *cn = jc_class_of(enc)->name;
  if (!strcmp(cn, "javax/sound/sampled/AudioFormat$Encoding")) {
    snd_info *i = info_of(enc);
    if (i && i->name) return U(i->name);
  }
  int64_t s = call_method(enc, "toString", "()Ljava/lang/String;", NULL, 0);
  return s ? U(s) : "";
}
static int enc_eq(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (!a || !b) return 0;
  return strcmp(enc_name(a), enc_name(b)) == 0;
}
static int64_t find_enc(const char *name) {
  int n = (int)(sizeof(ps_obj_specs)/sizeof(ps_obj_specs[0]));
  for (int i = 0; i < n; i++) {
    const char *sp = ps_obj_specs[i];
    if (strncmp(sp, "encoding|", 9)) continue;
    if (!strcmp(sp + 9, name)) return jc_ps_static_obj(i);
  }
  int64_t o = new_obj("javax/sound/sampled/AudioFormat$Encoding");
  snd_info *in = info_of(o); if (in) in->name = S(name);
  return o;
}
static int64_t find_file_type_by_name(const char *name) {
  int n = (int)(sizeof(ps_obj_specs)/sizeof(ps_obj_specs[0]));
  for (int i = 0; i < n; i++) {
    const char *sp = ps_obj_specs[i];
    if (strncmp(sp, "filetype|", 9)) continue;
    const char *p = sp + 9; const char *b = strchr(p, '|');
    if (b && (size_t)(b - p) == strlen(name) && !strncmp(p, name, (size_t)(b - p)))
      return jc_ps_static_obj(i);
  }
  return 0;
}
static int64_t find_line_type(const char *name) {
  int n = (int)(sizeof(ps_obj_specs)/sizeof(ps_obj_specs[0]));
  for (int i = 0; i < n; i++) {
    const char *sp = ps_obj_specs[i];
    if (strncmp(sp, "linetype|", 9)) continue;
    const char *p = sp + 9; const char *b = strchr(p, '|');
    if (b && (size_t)(b - p) == strlen(name) && !strncmp(p, name, (size_t)(b - p)))
      return jc_ps_static_obj(i);
  }
  return 0;
}
static int64_t find_sync_mode(const char *name) {
  int n = (int)(sizeof(ps_obj_specs)/sizeof(ps_obj_specs[0]));
  for (int i = 0; i < n; i++) {
    const char *sp = ps_obj_specs[i];
    if (strncmp(sp, "syncmode|", 9)) continue;
    if (!strcmp(sp + 9, name)) return jc_ps_static_obj(i);
  }
  return 0;
}
static int fmt_matches(int64_t a, int64_t b) {
  if (!a || !b) return 0;
  snd_fmt *x = fmt_of(a), *y = fmt_of(b);
  if (!x || !y) return 0;
  return enc_eq(x->encoding, y->encoding) && x->sampleRate == y->sampleRate &&
         x->sampleSize == y->sampleSize && x->channels == y->channels &&
         x->frameRate == y->frameRate && x->bigEndian == y->bigEndian;
}
static int64_t mk_format(int64_t enc, float rate, int32_t bits, int32_t ch,
                         int32_t frameSize, float frameRate, int32_t bigEndian, int64_t props) {
  int64_t o = new_obj("javax/sound/sampled/AudioFormat");
  snd_fmt *f = fmt_of(o);
  f->encoding = enc; f->sampleRate = rate; f->sampleSize = bits; f->channels = ch;
  f->frameSize = frameSize > 0 ? frameSize : ((ch > 0 && bits > 0) ? (ch * bits + 7) / 8 : 1);
  f->frameRate = frameRate > 0 ? frameRate : rate;
  f->bigEndian = bigEndian;
  f->props = props ? props : new_map();
  return o;
}

/* ------------------------------------------------------- AudioInputStream */
typedef struct snd_ais {
  int64_t stream;
  int64_t format;
  int64_t frameLength;
  int32_t frameSize;
  int64_t maxBytes;
  int64_t bytesRead;
  int64_t markBytes;
} snd_ais;
static snd_ais *ais_of(int64_t o) { return o ? (snd_ais *)state8(o, sizeof(snd_ais)) : NULL; }
static int64_t mk_ais(int64_t stream, int64_t format, int64_t frameLength) {
  int64_t o = new_obj("javax/sound/sampled/AudioInputStream");
  snd_ais *a = ais_of(o);
  snd_fmt *f = fmt_of(format);
  a->stream = stream; a->format = format; a->frameLength = frameLength;
  a->frameSize = f ? (f->frameSize > 0 ? f->frameSize : 1) : 1;
  if (frameLength >= 0) {
    int64_t max = frameLength * a->frameSize;
    if (max < 0) max = 0;
    a->maxBytes = max;
  } else a->maxBytes = -1;
  return o;
}
static int ais_read_bytes(int64_t o, void *dst, int32_t n) {
  snd_ais *a = ais_of(o);
  if (!a || !a->stream || n <= 0) return 0;
  if (a->maxBytes >= 0) {
    int64_t rem = a->maxBytes - a->bytesRead;
    if (rem <= 0) return 0;
    if (n > rem) n = (int32_t)rem;
  }
  int got = jc_stream_read_bytes(a->stream, dst, n);
  if (got > 0) a->bytesRead += got;
  return got;
}
static unsigned char *ais_read_all(int64_t o, int *outLen) {
  snd_ais *a = ais_of(o);
  if (!a) { if (outLen) *outLen = 0; return NULL; }
  int cap = 4096, len = 0;
  unsigned char *buf = (unsigned char *)GC_MALLOC((size_t)cap);
  for (;;) {
    if (len == cap) {
      int nc = cap * 2;
      unsigned char *nb = (unsigned char *)GC_MALLOC((size_t)nc);
      memcpy(nb, buf, (size_t)len); buf = nb; cap = nc;
    }
    int got = ais_read_bytes(o, buf + len, cap - len);
    if (got <= 0) break;
    len += got;
  }
  if (outLen) *outLen = len;
  return buf;
}

/* --------------------------------------------------------- audio files */
typedef struct snd_audio_info {
  int32_t type; /* 1 wav, 2 au */
  int64_t encoding;
  float sampleRate;
  int32_t sampleSize, channels, frameSize;
  int32_t bigEndian;
  int32_t dataOff, dataLen, byteLen, frames;
} snd_audio_info;
static uint16_t rd16le(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static uint32_t rd32le(const uint8_t *p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }
static uint32_t rd32be(const uint8_t *p) { return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | (uint32_t)p[3]; }
static uint16_t rd16be(const uint8_t *p) { return (uint16_t)((p[0] << 8) | p[1]); }
static int parse_wave(const uint8_t *d, int len, snd_audio_info *ai) {
  if (len < 12 || memcmp(d, "RIFF", 4) || memcmp(d + 8, "WAVE", 4)) return 0;
  int pos = 12; int tag = 0, ch = 0, bits = 0, block = 0; uint32_t rate = 0;
  int dataOff = -1, dataLen = 0; int gotFmt = 0;
  while (pos + 8 <= len) {
    const uint8_t *id = d + pos;
    uint32_t sz = rd32le(d + pos + 4);
    int body = pos + 8;
    if (!memcmp(id, "fmt ", 4) && body + 16 <= len) {
      tag = rd16le(d + body); ch = rd16le(d + body + 2); rate = rd32le(d + body + 4);
      block = rd16le(d + body + 12); bits = rd16le(d + body + 14);
      if (tag == 0xfffe && sz >= 40 && body + 26 <= len) tag = rd16le(d + body + 24);
      gotFmt = 1;
    } else if (!memcmp(id, "data", 4)) {
      dataOff = body; dataLen = (int)sz; if (dataOff + dataLen > len) dataLen = len - dataOff;
      if (dataLen < 0) dataLen = 0;
    }
    pos = body + (int)sz + ((int)sz & 1);
    if (pos < body) break;
  }
  if (!gotFmt || dataOff < 0 || ch <= 0 || rate == 0) return 0;
  memset(ai, 0, sizeof(*ai));
  ai->type = 1; ai->channels = ch; ai->sampleRate = (float)rate; ai->sampleSize = bits;
  ai->frameSize = block > 0 ? block : ((ch * bits + 7) / 8);
  if (ai->frameSize <= 0) ai->frameSize = 1;
  ai->bigEndian = 0; ai->dataOff = dataOff; ai->dataLen = dataLen; ai->byteLen = len;
  ai->frames = dataLen / ai->frameSize;
  if (tag == 1) ai->encoding = find_enc(bits <= 8 ? "PCM_UNSIGNED" : "PCM_SIGNED");
  else if (tag == 3) ai->encoding = find_enc("PCM_FLOAT");
  else if (tag == 6) ai->encoding = find_enc("ALAW");
  else if (tag == 7) ai->encoding = find_enc("ULAW");
  else return 0;
  return 1;
}
static int parse_au(const uint8_t *d, int len, snd_audio_info *ai) {
  if (len < 24 || memcmp(d, ".snd", 4)) return 0;
  uint32_t off = rd32be(d + 4), dsize = rd32be(d + 8), enc = rd32be(d + 12), rate = rd32be(d + 16), ch = rd32be(d + 20);
  if (off < 24 || (int)off > len || ch == 0) return 0;
  int dataLen = (dsize == 0xffffffffu || (int)off + (int)dsize > len) ? len - (int)off : (int)dsize;
  memset(ai, 0, sizeof(*ai));
  ai->type = 2; ai->channels = (int)ch; ai->sampleRate = (float)rate; ai->bigEndian = 1;
  ai->dataOff = (int)off; ai->dataLen = dataLen; ai->byteLen = len;
  switch (enc) {
    case 1: ai->encoding = find_enc("ULAW"); ai->sampleSize = 8; break;
    case 2: ai->encoding = find_enc("PCM_SIGNED"); ai->sampleSize = 8; break;
    case 3: ai->encoding = find_enc("PCM_SIGNED"); ai->sampleSize = 16; break;
    case 4: ai->encoding = find_enc("PCM_SIGNED"); ai->sampleSize = 24; break;
    case 5: ai->encoding = find_enc("PCM_SIGNED"); ai->sampleSize = 32; break;
    case 6: ai->encoding = find_enc("PCM_FLOAT"); ai->sampleSize = 32; break;
    case 7: ai->encoding = find_enc("PCM_FLOAT"); ai->sampleSize = 64; break;
    case 27: ai->encoding = find_enc("ALAW"); ai->sampleSize = 8; break;
    default: return 0;
  }
  ai->frameSize = ch * (ai->sampleSize / 8); if (ai->frameSize <= 0) ai->frameSize = 1;
  ai->frames = dataLen / ai->frameSize;
  return 1;
}
static int parse_audio(const uint8_t *d, int len, snd_audio_info *ai) {
  if (parse_wave(d, len, ai)) return 1;
  if (parse_au(d, len, ai)) return 1;
  return 0;
}
typedef struct snd_aff {
  int64_t type, format;
  int32_t byteLength, frames;
  int64_t props;
} snd_aff;
static snd_aff *aff_of(int64_t o) { return o ? (snd_aff *)state8(o, sizeof(snd_aff)) : NULL; }
static int64_t mk_aff(int64_t type, int64_t format, int byteLength, int frames, int64_t props) {
  int64_t o = new_obj("javax/sound/sampled/AudioFileFormat");
  snd_aff *a = aff_of(o);
  a->type = type; a->format = format; a->byteLength = byteLength; a->frames = frames;
  a->props = props ? props : new_map();
  return o;
}
static int64_t mk_file_type(const char *name, const char *ext) {
  int64_t o = new_obj("javax/sound/sampled/AudioFileFormat$Type");
  snd_info *i = info_of(o); i->name = S(name); i->vendor = S(ext); return o;
}
static int file_type_is(int64_t typeObj, const char *nameOrExt) {
  if (!typeObj) return 0;
  const char *cn = jc_class_of(typeObj)->name;
  if (strcmp(cn, "javax/sound/sampled/AudioFileFormat$Type")) return 0;
  snd_info *i = info_of(typeObj);
  if (!i) return 0;
  if (i->name && seqc(i->name, nameOrExt)) return 1;
  if (i->vendor && seqc(i->vendor, nameOrExt)) return 1;
  return 0;
}

/* ------------------------------------------------------- data lines */
typedef struct snd_linfo {
  int64_t lineClass;
  int32_t minBuf, maxBuf;
  int64_t formats;
} snd_linfo;
static snd_linfo *linfo_of(int64_t o) { return o ? (snd_linfo *)state8(o, sizeof(snd_linfo)) : NULL; }
typedef struct snd_line {
  int64_t info, format;
  int32_t open, running, active;
  int32_t bufferSize;
  int64_t listeners, controls;
  int64_t data;
  int32_t dataLen, pos;
  int32_t isClip, isSource, isTarget, isMixer;
  int32_t loopCount, framePos;
  float level;
  int64_t mixerInfo;
  int64_t loopStart, loopEnd;
} snd_line;
static snd_line *line_of(int64_t o) { return o ? (snd_line *)state8(o, sizeof(snd_line)) : NULL; }
static int64_t mk_linfo(const char *cls, int64_t lineClass, int64_t formats, int minb, int maxb) {
  int64_t o = new_obj(cls);
  snd_linfo *li = linfo_of(o);
  li->lineClass = lineClass; li->formats = formats; li->minBuf = minb; li->maxBuf = maxb;
  return o;
}
static int64_t default_data_format(void) {
  static int64_t f = 0;
  if (!f) f = mk_format(find_enc("PCM_SIGNED"), 44100.0f, 16, 1, 2, 44100.0f, 0, 0);
  return f;
}
static int64_t mk_line(const char *cls, int64_t info, int64_t format, int32_t kind) {
  int64_t o = new_obj(cls);
  snd_line *l = line_of(o);
  l->info = info; l->format = format ? format : default_data_format();
  l->bufferSize = 4096;
  l->listeners = new_list();
  l->controls = new_list();
  l->isClip = kind == 3; l->isSource = kind == 1; l->isTarget = kind == 2; l->isMixer = kind == 4;
  l->loopCount = 0;
  return o;
}
static int64_t default_mixer_info(void) {
  static int64_t info = 0;
  if (!info) info = mk_info("javax/sound/sampled/Mixer$Info", "JC Virtual Audio Engine", "JC", "Portable virtual mixer", "1.0");
  return info;
}
static int64_t default_mixer(void) {
  static int64_t m = 0;
  if (!m) {
    const char *c = "javax/sound/sampled/Mixer";
    int64_t info = mk_linfo("javax/sound/sampled/Line$Info", (int64_t)(intptr_t)jc_class_for_name(c), 0, 0, 0);
    m = mk_line("jc/PSMixer", info, 0, 4);
    line_of(m)->mixerInfo = default_mixer_info();
  }
  return m;
}
static int64_t line_info_class_obj(int64_t info) {
  snd_linfo *li = info ? linfo_of(info) : NULL;
  return li ? li->lineClass : 0;
}
static int64_t line_class_by_name(const char *name) {
  if (!name) return 0;
  return (int64_t)(intptr_t)jc_class_for_name(name);
}
static void fire_line_event(int64_t o, const char *typeName) {
  snd_line *l = line_of(o);
  if (!l || !l->listeners) return;
  int64_t type = find_line_type(typeName);
  int32_t n = list_size(l->listeners);
  for (int32_t i = 0; i < n; i++) {
    int64_t listener = list_get(l->listeners, i);
    if (!listener) continue;
    int64_t ev = new_obj("javax/sound/sampled/LineEvent");
    *(int64_t *)((char *)(intptr_t)ev + 8) = o;
    *(int64_t *)((char *)(intptr_t)ev + 16) = type;
    *(int64_t *)((char *)(intptr_t)ev + 24) = (int64_t)l->framePos;
    int64_t args[1] = { ev };
    call_iface(listener, "javax/sound/sampled/LineListener", "update", "(Ljavax/sound/sampled/LineEvent;)V", args, 1);
  }
}
static int64_t mk_line_event(int64_t line, int64_t type, int64_t pos) {
  int64_t ev = new_obj("javax/sound/sampled/LineEvent");
  *(int64_t *)((char *)(intptr_t)ev + 8) = line;
  *(int64_t *)((char *)(intptr_t)ev + 16) = type;
  *(int64_t *)((char *)(intptr_t)ev + 24) = pos;
  return ev;
}
static int line_control_supported(int64_t typeObj) {
  const char *n = cname_of_obj(typeObj);
  return !strcmp(n, "MUTE") || !strcmp(n, "APPLY_REVERB") ||
         !strcmp(n, "MASTER_GAIN") || !strcmp(n, "VOLUME") ||
         !strcmp(n, "PAN") || !strcmp(n, "BALANCE") ||
         !strcmp(n, "SAMPLE_RATE") || !strcmp(n, "REVERB");
}
static int64_t mk_control(int64_t typeObj) {
  const char *n = cname_of_obj(typeObj);
  int isBool = !strcmp(n, "MUTE") || !strcmp(n, "APPLY_REVERB");
  int64_t o = new_obj(isBool ? "javax/sound/sampled/BooleanControl" : "javax/sound/sampled/FloatControl");
  snd_info *i = (snd_info *)state8(o, 128);
  memset(i, 0, 128);
  i->name = typeObj;
  if (isBool) {
    *(int32_t *)((char *)i + 24) = 0;
  } else {
    *(int64_t *)((char *)i + 8) = f_bits(0.0f);
    *(int64_t *)((char *)i + 16) = f_bits(1.0f);
    *(int64_t *)((char *)i + 24) = f_bits(1.0f);
    *(int64_t *)((char *)i + 32) = f_bits(0.01f);
    *(int32_t *)((char *)i + 40) = 100;
    *(int64_t *)((char *)i + 48) = S("");
    *(int64_t *)((char *)i + 56) = S("");
    *(int64_t *)((char *)i + 64) = S("");
    *(int64_t *)((char *)i + 72) = S("");
  }
  return o;
}
static int64_t line_get_control(int64_t line, int64_t typeObj) {
  if (!line_control_supported(typeObj)) return 0;
  snd_line *l = line_of(line);
  if (!l->controls) l->controls = new_list();
  int32_t n = list_size(l->controls);
  for (int32_t i = 0; i < n; i++) {
    int64_t c = list_get(l->controls, i);
    snd_info *ci = info_of(c);
    if (ci && enc_eq(ci->name, typeObj)) return c;
  }
  int64_t c = mk_control(typeObj);
  list_add(l->controls, c);
  return c;
}
static int64_t line_controls_array(int64_t line) {
  snd_line *l = line_of(line);
  int32_t n = l->controls ? list_size(l->controls) : 0;
  int64_t arr = new_array_ref("[Ljavax/sound/sampled/Control;", n);
  for (int32_t i = 0; i < n; i++) arr_set(arr, i, list_get(l->controls, i));
  return arr;
}
static int64_t line_info_for_class(const char *lineCls, int64_t format) {
  int64_t cls = line_class_by_name(lineCls);
  if (!format) {
    return mk_linfo("javax/sound/sampled/Line$Info", cls, 0, 0, 0);
  }
  int64_t arr = new_array_ref("[Ljavax/sound/sampled/AudioFormat;", 1);
  arr_set(arr, 0, format);
  return mk_linfo("javax/sound/sampled/DataLine$Info", cls, arr, 0, 4096);
}
static int64_t mk_data_line_for_info(int64_t info, int32_t kind) {
  const char *cls = kind == 3 ? "jc/PSClip" : (kind == 1 ? "jc/PSSourceLine" : (kind == 2 ? "jc/PSTargetLine" : "jc/PSMixer"));
  int64_t fmt = 0;
  snd_linfo *li = info ? linfo_of(info) : NULL;
  if (li && li->formats && arr_len(li->formats) > 0) fmt = arr_get(li->formats, 0);
  return mk_line(cls, info, fmt, kind);
}
static int info_is_for(int64_t info, const char *clsname) {
  int64_t c = line_info_class_obj(info);
  if (!c) return 0;
  return !strcmp(((jc_class *)(intptr_t)c)->name, clsname);
}
static int line_info_matches(int64_t a, int64_t b) {
  if (!a || !b) return 0;
  snd_linfo *x = linfo_of(a), *y = linfo_of(b);
  if (!x || !y || x->lineClass != y->lineClass) return 0;
  if (x->formats && y->formats) {
    int32_t nx = arr_len(x->formats), ny = arr_len(y->formats);
    for (int32_t i = 0; i < nx; i++) {
      int ok = 0;
      for (int32_t j = 0; j < ny; j++) if (fmt_matches(arr_get(x->formats, i), arr_get(y->formats, j))) ok = 1;
      if (!ok) return 0;
    }
  }
  return 1;
}
static int format_supported_by_info(int64_t info, int64_t format) {
  snd_linfo *li = info ? linfo_of(info) : NULL;
  if (!li || !format) return 0;
  if (li->formats) {
    int32_t n = arr_len(li->formats);
    for (int32_t i = 0; i < n; i++) if (fmt_matches(arr_get(li->formats, i), format)) return 1;
    return 0;
  }
  return 1;
}
static int64_t audio_file_read_source(int32_t kind, int64_t src, int *outLen) {
  unsigned char *data = NULL; int len = 0;
  if (kind == 0) { /* InputStream */
    char *p = jc_stream_slurp(src, &len); data = (unsigned char *)p;
  } else if (kind == 1) { /* URL */
    int64_t st = call_method(src, "openStream", "()Ljava/io/InputStream;", NULL, 0);
    if (!st) return 0;
    char *p = jc_stream_slurp(st, &len); data = (unsigned char *)p;
    call_method(st, "close", "()V", NULL, 0);
  } else { /* File */
    int64_t fis = new_obj("java/io/FileInputStream");
    jc_is_init_file_obj(fis, src);
    char *p = jc_stream_slurp(fis, &len); data = (unsigned char *)p;
    jc_is_close_any(fis);
  }
  if (outLen) *outLen = len;
  return (int64_t)(intptr_t)data;
}
static int64_t audio_file_input_from_info(const uint8_t *d, const snd_audio_info *ai) {
  int64_t fmt = mk_format(ai->encoding, ai->sampleRate, ai->sampleSize, ai->channels,
                          ai->frameSize, ai->sampleRate, ai->bigEndian, 0);
  int64_t stream = jc_input_stream_bytes(d + ai->dataOff, ai->dataLen);
  return mk_ais(stream, fmt, ai->frames);
}
static int64_t audio_file_format_from_info(const snd_audio_info *ai, int64_t typeObj) {
  int64_t fmt = mk_format(ai->encoding, ai->sampleRate, ai->sampleSize, ai->channels,
                          ai->frameSize, ai->sampleRate, ai->bigEndian, 0);
  return mk_aff(typeObj, fmt, ai->byteLen, ai->frames, 0);
}

/* ------------------------------------------------ format conversion */
static float ulaw_decode(uint8_t u) {
  u = ~u;
  int sign = u & 0x80, exp = (u >> 4) & 7, mant = u & 0x0f;
  int t = ((mant << 3) + 0x84) << exp;
  return (float)(sign ? -(t - 0x84) : (t - 0x84)) / 32768.0f;
}
static uint8_t ulaw_encode(float f) {
  int pcm = (int)(f * 32767.0f);
  int sign = pcm < 0 ? 0x80 : 0; if (pcm < 0) pcm = -pcm;
  if (pcm > 32635) pcm = 32635; pcm += 0x84;
  int exp = 7; for (int mask = 0x4000; exp > 0 && !(pcm & mask); exp--, mask >>= 1) {}
  int mant = (pcm >> (exp + 3)) & 0x0f;
  return (uint8_t)~(sign | (exp << 4) | mant);
}
static float alaw_decode(uint8_t a) {
  a ^= 0x55; int sign = a & 0x80, exp = (a >> 4) & 7, mant = a & 0x0f;
  int t = mant == 0 ? 8 : (mant << 4) + 8;
  if (exp > 0) t <<= (exp - 1);
  return (float)(sign ? t : -t) / 32768.0f;
}
static uint8_t alaw_encode(float f) {
  int pcm = (int)(f * 32767.0f); int sign = pcm >= 0 ? 0x80 : 0; if (pcm < 0) pcm = -pcm;
  if (pcm > 32767) pcm = 32767;
  int exp = 7, mask = 0x4000;
  if (pcm >= 256) { for (exp = 7; exp > 0; exp--, mask >>= 1) if (pcm & mask) break; }
  else exp = 0;
  int mant = exp == 0 ? (pcm >> 4) : ((pcm >> (exp + 3)) & 0x0f);
  return (uint8_t)((sign | (exp << 4) | mant) ^ 0x55);
}
static int read_sample(const uint8_t *p, int bits, int big, const char *enc, float *out, int is_float, int is_signed) {
  if (!strcmp(enc, "ULAW")) { *out = ulaw_decode(p[0]); return 1; }
  if (!strcmp(enc, "ALAW")) { *out = alaw_decode(p[0]); return 1; }
  int bytes = bits / 8; if (bytes <= 0) bytes = 1;
  if (is_float) {
    if (bits == 32) {
      uint32_t u = big ? rd32be(p) : rd32le(p); float f; memcpy(&f, &u, 4); *out = f;
    } else if (bits == 64) {
      uint64_t u = 0; for (int i = 0; i < 8; i++) u = (u << 8) | p[big ? i : 7 - i];
      double d; memcpy(&d, &u, 8); *out = (float)d;
    } else *out = 0;
    return bytes;
  }
  int64_t v = 0;
  if (big) for (int i = 0; i < bytes; i++) v = (v << 8) | p[i];
  else for (int i = bytes - 1; i >= 0; i--) v = (v << 8) | p[i];
  if (!is_signed) {
    int64_t mid = (int64_t)1 << (bits - 1);
    v -= mid;
  } else if (bits < 64 && (v & ((int64_t)1 << (bits - 1)))) {
    v |= ~(((int64_t)1 << bits) - 1);
  }
  double scale = (double)((int64_t)1 << (bits - 1));
  *out = (float)((double)v / scale);
  return bytes;
}
static void write_sample(uint8_t *p, int bits, int big, const char *enc, float v, int is_float, int is_signed) {
  if (!strcmp(enc, "ULAW")) { p[0] = ulaw_encode(v); return; }
  if (!strcmp(enc, "ALAW")) { p[0] = alaw_encode(v); return; }
  int bytes = bits / 8; if (bytes <= 0) bytes = 1;
  if (is_float) {
    if (bits == 32) {
      uint32_t u; memcpy(&u, &v, 4);
      if (big) { p[0] = (uint8_t)(u >> 24); p[1] = (uint8_t)(u >> 16); p[2] = (uint8_t)(u >> 8); p[3] = (uint8_t)u; }
      else { p[0] = (uint8_t)u; p[1] = (uint8_t)(u >> 8); p[2] = (uint8_t)(u >> 16); p[3] = (uint8_t)(u >> 24); }
    } else if (bits == 64) {
      double d = v; uint64_t u; memcpy(&u, &d, 8);
      for (int i = 0; i < 8; i++) p[big ? i : 7 - i] = (uint8_t)(u >> (8 * (big ? 7 - i : i)));
    }
    return;
  }
  if (v > 1.0f) v = 1.0f; if (v < -1.0f) v = -1.0f;
  int64_t max = ((int64_t)1 << (bits - 1)) - 1;
  int64_t val = (int64_t)llround((double)v * (double)max);
  if (!is_signed) val += (int64_t)1 << (bits - 1);
  uint64_t u = (uint64_t)val;
  for (int i = 0; i < bytes; i++) p[big ? bytes - 1 - i : i] = (uint8_t)(u >> (8 * i));
}
static int64_t convert_ais(int64_t src, int64_t targetFormat, int64_t targetEnc) {
  if (!src) return 0;
  snd_ais *sa = ais_of(src);
  int64_t sfObj = sa ? sa->format : 0;
  snd_fmt *sf = fmt_of(sfObj);
  if (!sf) return src;
  if (!targetFormat) {
    targetFormat = mk_format(targetEnc, sf->sampleRate, sf->sampleSize, sf->channels,
                             sf->frameSize, sf->frameRate, sf->bigEndian, 0);
  }
  snd_fmt *tf = fmt_of(targetFormat);
  if (!tf) return src;
  if (fmt_matches(sfObj, targetFormat)) return src;
  int inLen = 0; unsigned char *in = ais_read_all(src, &inLen);
  int srcFrameSize = sf->frameSize > 0 ? sf->frameSize : ((sf->channels * sf->sampleSize + 7) / 8);
  if (srcFrameSize <= 0) srcFrameSize = 1;
  int srcFrames = inLen / srcFrameSize;
  int tgtFrameSize = tf->frameSize > 0 ? tf->frameSize : ((tf->channels * tf->sampleSize + 7) / 8);
  if (tgtFrameSize <= 0) tgtFrameSize = 1;
  int srcCh = sf->channels > 0 ? sf->channels : 1;
  int tgtCh = tf->channels > 0 ? tf->channels : 1;
  float sr = sf->sampleRate > 0 ? sf->sampleRate : 44100.0f;
  float tr = tf->sampleRate > 0 ? tf->sampleRate : sr;
  int tgtFrames = srcFrames == 0 ? 0 : (int)lround((double)srcFrames * tr / sr);
  if (tgtFrames <= 0 && srcFrames > 0) tgtFrames = 1;
  int sb = sf->sampleSize / 8; if (sb <= 0) sb = 1;
  int tb = tf->sampleSize / 8; if (tb <= 0) tb = 1;
  const char *se = enc_name(sf->encoding), *te = enc_name(tf->encoding);
  int sfloat = !strcmp(se, "PCM_FLOAT"), tfloat = !strcmp(te, "PCM_FLOAT");
  int ssigned = strcmp(se, "PCM_UNSIGNED") != 0, tsigned = strcmp(te, "PCM_UNSIGNED") != 0;
  /* decode all source samples */
  float *samples = (float *)GC_MALLOC((size_t)(srcFrames * srcCh + 1) * sizeof(float));
  for (int f = 0; f < srcFrames; f++) {
    const uint8_t *fp = in + (size_t)f * srcFrameSize;
    int off = 0;
    for (int c = 0; c < srcCh; c++) {
      read_sample(fp + off, sf->sampleSize, sf->bigEndian, se, &samples[f * srcCh + c], sfloat, ssigned);
      off += sb;
    }
  }
  unsigned char *out = (unsigned char *)GC_MALLOC((size_t)(tgtFrames * tgtFrameSize + 1));
  for (int f = 0; f < tgtFrames; f++) {
    double pos = srcFrames > 1 ? (double)f * (srcFrames - 1) / (double)(tgtFrames > 1 ? tgtFrames - 1 : 1) : 0;
    int i0 = (int)floor(pos); if (i0 >= srcFrames) i0 = srcFrames - 1; if (i0 < 0) i0 = 0;
    int i1 = i0 + 1 < srcFrames ? i0 + 1 : i0;
    double frac = pos - i0;
    uint8_t *op = out + (size_t)f * tgtFrameSize;
    int off = 0;
    for (int c = 0; c < tgtCh; c++) {
      int sc = c < srcCh ? c : srcCh - 1;
      float a = samples[i0 * srcCh + sc], b = samples[i1 * srcCh + sc];
      float v = (float)(a + (b - a) * frac);
      if (tgtCh < srcCh) {
        float sum = 0; int cnt = 0;
        for (int k = 0; k < srcCh; k++) { sum += samples[i0 * srcCh + k]; cnt++; }
        v = sum / (cnt ? cnt : 1);
      }
      write_sample(op + off, tf->sampleSize, tf->bigEndian, te, v, tfloat, tsigned);
      off += tb;
    }
  }
  int64_t stream = jc_input_stream_bytes(out, tgtFrames * tgtFrameSize);
  return mk_ais(stream, targetFormat, tgtFrames);
}

/* --------------------------------------------------------- audio write */
static void write_wave_file(const uint8_t *data, int len, snd_fmt *f, int *outLen, unsigned char **outData) {
  int tag = 1;
  const char *enc = enc_name(f->encoding);
  if (!strcmp(enc, "PCM_UNSIGNED")) tag = 1;
  else if (!strcmp(enc, "PCM_FLOAT")) tag = 3;
  else if (!strcmp(enc, "ALAW")) tag = 6;
  else if (!strcmp(enc, "ULAW")) tag = 7;
  int ch = f->channels > 0 ? f->channels : 1;
  int bits = f->sampleSize > 0 ? f->sampleSize : 16;
  int frame = f->frameSize > 0 ? f->frameSize : ((ch * bits + 7) / 8);
  if (frame <= 0) frame = 1;
  uint32_t rate = (uint32_t)(f->sampleRate > 0 ? f->sampleRate : 44100.0f);
  unsigned char *b = (unsigned char *)GC_MALLOC((size_t)44 + (size_t)len);
  memcpy(b, "RIFF", 4); uint32_t riff = (uint32_t)(36 + len);
  b[4] = (uint8_t)riff; b[5] = (uint8_t)(riff >> 8); b[6] = (uint8_t)(riff >> 16); b[7] = (uint8_t)(riff >> 24);
  memcpy(b + 8, "WAVEfmt ", 8);
  uint32_t fmtlen = 16;
  b[16] = (uint8_t)fmtlen; b[17] = b[18] = b[19] = 0;
  uint16_t t = (uint16_t)tag; b[20] = (uint8_t)t; b[21] = (uint8_t)(t >> 8);
  uint16_t c = (uint16_t)ch; b[22] = (uint8_t)c; b[23] = (uint8_t)(c >> 8);
  uint32_t r = rate; b[24] = (uint8_t)r; b[25] = (uint8_t)(r >> 8); b[26] = (uint8_t)(r >> 16); b[27] = (uint8_t)(r >> 24);
  uint32_t byteRate = rate * (uint32_t)frame;
  b[28] = (uint8_t)byteRate; b[29] = (uint8_t)(byteRate >> 8); b[30] = (uint8_t)(byteRate >> 16); b[31] = (uint8_t)(byteRate >> 24);
  uint16_t fa = (uint16_t)frame; b[32] = (uint8_t)fa; b[33] = (uint8_t)(fa >> 8);
  uint16_t bi = (uint16_t)bits; b[34] = (uint8_t)bi; b[35] = (uint8_t)(bi >> 8);
  memcpy(b + 36, "data", 4);
  uint32_t dl = (uint32_t)len; b[40] = (uint8_t)dl; b[41] = (uint8_t)(dl >> 8); b[42] = (uint8_t)(dl >> 16); b[43] = (uint8_t)(dl >> 24);
  if (len > 0) memcpy(b + 44, data, (size_t)len);
  *outLen = 44 + len; *outData = b;
}
static void write_au_file(const uint8_t *data, int len, snd_fmt *f, int *outLen, unsigned char **outData) {
  int ch = f->channels > 0 ? f->channels : 1;
  int bits = f->sampleSize > 0 ? f->sampleSize : 16;
  const char *enc = enc_name(f->encoding);
  uint32_t code = 3;
  if (!strcmp(enc, "ULAW")) code = 1;
  else if (!strcmp(enc, "ALAW")) code = 27;
  else if (!strcmp(enc, "PCM_FLOAT")) code = bits == 64 ? 7 : 6;
  else if (!strcmp(enc, "PCM_SIGNED")) code = bits == 8 ? 2 : bits == 16 ? 3 : bits == 24 ? 4 : 5;
  else code = 2;
  uint32_t rate = (uint32_t)(f->sampleRate > 0 ? f->sampleRate : 44100.0f);
  unsigned char *b = (unsigned char *)GC_MALLOC((size_t)24 + (size_t)len);
  memcpy(b, ".snd", 4);
  unsigned char *p = b + 4;
  uint32_t vals[5] = {24, (uint32_t)len, code, rate, (uint32_t)ch};
  for (int i = 0; i < 5; i++) { p[0] = (uint8_t)(vals[i] >> 24); p[1] = (uint8_t)(vals[i] >> 16); p[2] = (uint8_t)(vals[i] >> 8); p[3] = (uint8_t)vals[i]; p += 4; }
  if (len > 0) memcpy(b + 24, data, (size_t)len);
  *outLen = 24 + len; *outData = b;
}
static void write_audio_output(int32_t targetKind, int64_t out, const unsigned char *data, int len) {
  if (targetKind == 0) {
    if (out) jc_out_write_bytes_any(out, data, len);
  } else {
    int64_t fos = new_obj("java/io/FileOutputStream");
    jc_os_init_file_obj(fos, out, 0);
    jc_out_write_bytes_any(fos, data, len);
    jc_os_close(fos);
  }
}

/* ============================================================ MIDI ==== */
typedef struct mid_msg {
  int32_t len, cap;
  uint8_t *data;
} mid_msg;
static mid_msg *msg_of(int64_t o) { return o ? (mid_msg *)state8(o, sizeof(mid_msg)) : NULL; }
static void msg_set(mid_msg *m, const uint8_t *d, int32_t n) {
  if (!m) return;
  if (n < 0) n = 0;
  m->data = (uint8_t *)GC_MALLOC((size_t)n + 1);
  if (n && d) memcpy(m->data, d, (size_t)n);
  m->len = n; m->cap = n;
}
static int msg_set_obj(int64_t o, const uint8_t *d, int32_t n) {
  mid_msg *m = msg_of(o);
  msg_set(m, d, n);
  return 1;
}
static int midi_vlq_len(const uint8_t *d, int max, int *used) {
  int v = 0, i = 0;
  while (i < max) {
    uint8_t b = d[i++];
    v = (v << 7) | (b & 0x7f);
    if (!(b & 0x80)) { if (used) *used = i; return v; }
    if (i >= 4) break;
  }
  if (used) *used = i;
  return v;
}
static int midi_vlq_write(uint8_t *out, int v) {
  uint8_t tmp[5]; int n = 0;
  tmp[n++] = (uint8_t)(v & 0x7f);
  while ((v >>= 7) > 0) tmp[n++] = (uint8_t)(0x80 | (v & 0x7f));
  for (int i = 0; i < n; i++) out[i] = tmp[n - 1 - i];
  return n;
}
static int short_data_len(int status) {
  if (status >= 0xF0) {
    if (status == 0xF1 || status == 0xF3) return 1;
    if (status == 0xF2) return 2;
    return 0;
  }
  int cmd = status & 0xF0;
  if (cmd == 0xC0 || cmd == 0xD0) return 1;
  return 2;
}
static int short_status_from(int cmd, int ch) {
  if (cmd >= 0xF0) return cmd & 0xFF;
  if (cmd < 0x80) cmd |= 0x80;
  return (cmd & 0xF0) | (ch & 0x0F);
}
static void short_set_status(int64_t o, int status, int d1, int d2) {
  uint8_t b[3]; b[0] = (uint8_t)status;
  int dl = short_data_len(status & 0xFF);
  if (dl >= 1) b[1] = (uint8_t)(d1 & 0x7f);
  if (dl >= 2) b[2] = (uint8_t)(d2 & 0x7f);
  msg_set(msg_of(o), b, 1 + dl);
}
static void short_set(int64_t o, int cmd, int ch, int d1, int d2) {
  short_set_status(o, short_status_from(cmd, ch), d1, d2);
}
static int64_t new_short(int cmd, int ch, int d1, int d2) {
  int64_t o = new_obj("javax/sound/midi/ShortMessage"); short_set(o, cmd, ch, d1, d2); return o;
}
static int64_t new_meta(int type, const uint8_t *data, int len) {
  if (len < 0) len = 0;
  int vl = len < 128 ? 1 : len < 16384 ? 2 : len < 2097152 ? 3 : 4;
  uint8_t *b = (uint8_t *)GC_MALLOC((size_t)2 + vl + (size_t)len);
  b[0] = 0xFF; b[1] = (uint8_t)type; midi_vlq_write(b + 2, len);
  if (len) memcpy(b + 2 + vl, data, (size_t)len);
  int64_t o = new_obj("javax/sound/midi/MetaMessage"); msg_set(msg_of(o), b, 2 + vl + len); return o;
}
static int64_t new_sysex(int status, const uint8_t *data, int len) {
  if (len < 0) len = 0;
  uint8_t *b = (uint8_t *)GC_MALLOC((size_t)1 + (size_t)len);
  b[0] = (uint8_t)status;
  if (len) memcpy(b + 1, data, (size_t)len);
  int64_t o = new_obj("javax/sound/midi/SysexMessage"); msg_set(msg_of(o), b, 1 + len); return o;
}

typedef struct mid_track {
  int32_t n, cap;
  int64_t *events;
} mid_track;
static mid_track *track_of(int64_t o) { return o ? (mid_track *)state8(o, sizeof(mid_track)) : NULL; }
static int64_t new_track(void) {
  int64_t o = new_obj("javax/sound/midi/Track"); track_of(o); return o;
}
static int64_t mk_event(int64_t msg, int64_t tick) {
  int64_t o = new_obj("javax/sound/midi/MidiEvent");
  *(int64_t *)((char *)(intptr_t)o + 8) = msg;
  *(int64_t *)((char *)(intptr_t)o + 16) = tick;
  return o;
}
static int64_t event_msg(int64_t e) { return e ? *(int64_t *)((char *)(intptr_t)e + 8) : 0; }
static int64_t event_tick(int64_t e) { return e ? *(int64_t *)((char *)(intptr_t)e + 16) : 0; }
static void track_insert_raw(mid_track *t, int64_t ev) {
  if (t->n == t->cap) {
    int32_t nc = t->cap ? t->cap * 2 : 16;
    int64_t *ne = (int64_t *)GC_MALLOC((size_t)nc * sizeof(int64_t));
    if (t->events) memcpy(ne, t->events, (size_t)t->n * sizeof(int64_t));
    t->events = ne; t->cap = nc;
  }
  t->events[t->n++] = ev;
}
static int track_add_event(int64_t trackObj, int64_t ev) {
  mid_track *t = track_of(trackObj);
  if (!t || !ev) return 0;
  for (int32_t i = 0; i < t->n; i++) if (t->events[i] == ev) return 0;
  int64_t tick = event_tick(ev);
  int32_t pos = t->n;
  while (pos > 0 && event_tick(t->events[pos - 1]) > tick) pos--;
  if (t->n == t->cap) {
    int32_t nc = t->cap ? t->cap * 2 : 16;
    int64_t *ne = (int64_t *)GC_MALLOC((size_t)nc * sizeof(int64_t));
    if (t->events) memcpy(ne, t->events, (size_t)t->n * sizeof(int64_t));
    t->events = ne; t->cap = nc;
  }
  for (int32_t i = t->n; i > pos; i--) t->events[i] = t->events[i - 1];
  t->events[pos] = ev; t->n++;
  return 1;
}
static int track_remove_event(int64_t trackObj, int64_t ev) {
  mid_track *t = track_of(trackObj);
  if (!t) return 0;
  for (int32_t i = 0; i < t->n; i++) if (t->events[i] == ev) {
    for (int32_t j = i + 1; j < t->n; j++) t->events[j - 1] = t->events[j];
    t->n--; return 1;
  }
  return 0;
}
static int64_t track_ticks(int64_t trackObj) {
  mid_track *t = track_of(trackObj);
  if (!t || !t->n) return 0;
  int64_t max = 0;
  for (int32_t i = 0; i < t->n; i++) { int64_t tk = event_tick(t->events[i]); if (tk > max) max = tk; }
  return max;
}

typedef struct mid_seq {
  float division;
  int32_t resolution;
  int32_t n, cap;
  int64_t *tracks;
} mid_seq;
static mid_seq *seq_of(int64_t o) { return o ? (mid_seq *)state8(o, sizeof(mid_seq)) : NULL; }
static int division_supported(float d) {
  return d == 0.0f || d == 24.0f || d == 25.0f || d == 29.97f || d == 30.0f;
}
static int64_t new_seq(float div, int32_t res, int32_t ntracks) {
  if (!division_supported(div) || res <= 0) {
    throw_cls("javax/sound/midi/InvalidMidiDataException", "Invalid division type or resolution");
    return 0;
  }
  int64_t o = new_obj("javax/sound/midi/Sequence");
  mid_seq *s = seq_of(o); s->division = div; s->resolution = res;
  for (int32_t i = 0; i < ntracks; i++) {
    if (s->n == s->cap) {
      int32_t nc = s->cap ? s->cap * 2 : 4;
      int64_t *nt = (int64_t *)GC_MALLOC((size_t)nc * sizeof(int64_t));
      if (s->tracks) memcpy(nt, s->tracks, (size_t)s->n * sizeof(int64_t));
      s->tracks = nt; s->cap = nc;
    }
    s->tracks[s->n++] = new_track();
  }
  return o;
}
static void seq_add_track(mid_seq *s, int64_t track) {
  if (s->n == s->cap) {
    int32_t nc = s->cap ? s->cap * 2 : 4;
    int64_t *nt = (int64_t *)GC_MALLOC((size_t)nc * sizeof(int64_t));
    if (s->tracks) memcpy(nt, s->tracks, (size_t)s->n * sizeof(int64_t));
    s->tracks = nt; s->cap = nc;
  }
  s->tracks[s->n++] = track;
}
static int64_t seq_tick_length(int64_t seqObj) {
  mid_seq *s = seq_of(seqObj); if (!s) return 0;
  int64_t max = 0;
  for (int32_t i = 0; i < s->n; i++) { int64_t tk = track_ticks(s->tracks[i]); if (tk > max) max = tk; }
  return max;
}
typedef struct { int64_t tick; int32_t tempo; } mid_tempo;
static int tempo_cmp(const void *a, const void *b) {
  const mid_tempo *x = (const mid_tempo *)a, *y = (const mid_tempo *)b;
  return x->tick < y->tick ? -1 : x->tick > y->tick ? 1 : 0;
}
static int64_t seq_micro_length(int64_t seqObj) {
  mid_seq *s = seq_of(seqObj); if (!s) return 0;
  int64_t maxTick = seq_tick_length(seqObj);
  if (maxTick <= 0) return 0;
  if (s->division > 0.0f) {
    double fps = s->division;
    return (int64_t)llround((double)maxTick * 1000000.0 / (fps * (s->resolution > 0 ? s->resolution : 1)));
  }
  int count = 0;
  for (int32_t t = 0; t < s->n; t++) {
    mid_track *tr = track_of(s->tracks[t]);
    for (int32_t i = 0; i < tr->n; i++) {
      int64_t m = event_msg(tr->events[i]);
      mid_msg *mm = msg_of(m);
      if (mm && mm->len >= 6 && mm->data[0] == 0xFF && mm->data[1] == 0x51) count++;
    }
  }
  mid_tempo *temps = (mid_tempo *)GC_MALLOC((size_t)(count + 1) * sizeof(mid_tempo));
  int tn = 0;
  for (int32_t t = 0; t < s->n; t++) {
    mid_track *tr = track_of(s->tracks[t]);
    for (int32_t i = 0; i < tr->n; i++) {
      int64_t m = event_msg(tr->events[i]);
      mid_msg *mm = msg_of(m);
      if (mm && mm->len >= 6 && mm->data[0] == 0xFF && mm->data[1] == 0x51) {
        int used = 0; int len = midi_vlq_len(mm->data + 2, mm->len - 2, &used);
        if (len >= 3 && 2 + used + 3 <= mm->len) {
          const uint8_t *d = mm->data + 2 + used;
          int32_t tempo = ((int)d[0] << 16) | ((int)d[1] << 8) | d[2];
          temps[tn].tick = event_tick(tr->events[i]); temps[tn].tempo = tempo > 0 ? tempo : 500000; tn++;
        }
      }
    }
  }
  qsort(temps, (size_t)tn, sizeof(mid_tempo), tempo_cmp);
  int64_t us = 0; int64_t lastTick = 0; int32_t tempo = 500000; int ti = 0;
  while (lastTick < maxTick) {
    while (ti < tn && temps[ti].tick <= lastTick) { tempo = temps[ti].tempo; ti++; }
    int64_t nextTick = maxTick;
    if (ti < tn && temps[ti].tick < nextTick) nextTick = temps[ti].tick;
    int64_t dt = nextTick - lastTick;
    us += (int64_t)llround((double)dt * (double)tempo / (double)(s->resolution > 0 ? s->resolution : 1));
    lastTick = nextTick;
  }
  return us;
}

typedef struct mid_ff {
  int32_t type;
  float division;
  int32_t resolution, byteLength;
  int64_t micros, props;
} mid_ff;
static mid_ff *mff_of(int64_t o) { return o ? (mid_ff *)state8(o, sizeof(mid_ff)) : NULL; }
static int64_t mk_midi_ff(int type, float div, int res, int byteLen, int64_t micros, int64_t props) {
  int64_t o = new_obj("javax/sound/midi/MidiFileFormat");
  mid_ff *f = mff_of(o); f->type = type; f->division = div; f->resolution = res;
  f->byteLength = byteLen; f->micros = micros; f->props = props ? props : new_map();
  return o;
}

typedef struct { uint8_t *p; size_t len, cap; } mbuf;
static void mb_reserve(mbuf *b, size_t extra) {
  if (b->len + extra <= b->cap) return;
  size_t nc = b->cap ? b->cap * 2 : 256;
  while (nc < b->len + extra) nc *= 2;
  uint8_t *np = (uint8_t *)GC_MALLOC(nc);
  if (b->p && b->len) memcpy(np, b->p, b->len);
  b->p = np; b->cap = nc;
}
static void mb_put(mbuf *b, const void *p, size_t n) { mb_reserve(b, n); if (n) memcpy(b->p + b->len, p, n); b->len += n; }
static void mb_u8(mbuf *b, int v) { uint8_t c = (uint8_t)v; mb_put(b, &c, 1); }
static void mb_be16(mbuf *b, int v) { mb_u8(b, (v >> 8) & 255); mb_u8(b, v & 255); }
static void mb_be32(mbuf *b, uint32_t v) { mb_u8(b, (v >> 24) & 255); mb_u8(b, (v >> 16) & 255); mb_u8(b, (v >> 8) & 255); mb_u8(b, v & 255); }
static void mb_vlq(mbuf *b, int v) { uint8_t tmp[5]; int n = midi_vlq_write(tmp, v); mb_put(b, tmp, (size_t)n); }

static int64_t parse_sequence_bytes(const uint8_t *d, int len, int64_t *outFF) {
  if (len < 14 || memcmp(d, "MThd", 4)) {
    throw_cls("javax/sound/midi/InvalidMidiDataException", "Invalid MIDI file header");
    return 0;
  }
  int hlen = (int)rd32be(d + 4); if (hlen < 6 || 8 + hlen > len) { throw_cls("javax/sound/midi/InvalidMidiDataException", "Invalid MIDI header length"); return 0; }
  int format = (int)rd16be(d + 8);
  int ntrks = (int)rd16be(d + 10);
  int divRaw = (int)rd16be(d + 12);
  float divType = 0.0f; int res = 0;
  if (divRaw & 0x8000) {
    int fps = -(int)(int8_t)(divRaw >> 8);
    res = divRaw & 0xFF;
    if (fps == 24) divType = 24.0f;
    else if (fps == 25) divType = 25.0f;
    else if (fps == 29) divType = 29.97f;
    else if (fps == 30) divType = 30.0f;
    else { throw_cls("javax/sound/midi/InvalidMidiDataException", "Invalid SMPTE division"); return 0; }
  } else { divType = 0.0f; res = divRaw & 0x7fff; }
  if (res <= 0) { throw_cls("javax/sound/midi/InvalidMidiDataException", "Invalid resolution"); return 0; }
  int64_t seqObj = new_seq(divType, res, 0);
  int pos = 8 + hlen;
  for (int tr = 0; tr < ntrks && pos + 8 <= len; tr++) {
    if (memcmp(d + pos, "MTrk", 4)) {
      pos++;
      tr--;
      continue;
    }
    int tlen = (int)rd32be(d + pos + 4);
    int body = pos + 8;
    if (body + tlen > len) tlen = len - body;
    int64_t trackObj = new_track();
    seq_add_track(seq_of(seqObj), trackObj);
    mid_track *t = track_of(trackObj);
    int p = body, end = body + tlen;
    int64_t tick = 0;
    int running = 0;
    while (p < end) {
      int used = 0; int delta = midi_vlq_len(d + p, end - p, &used); p += used; tick += delta;
      if (p >= end) break;
      uint8_t status = d[p];
      int64_t msgObj = 0;
      if (status == 0xFF) {
        p++; if (p >= end) break;
        int type = d[p++];
        int lu = 0; int mlen = midi_vlq_len(d + p, end - p, &lu); p += lu;
        int avail = end - p; if (mlen > avail) mlen = avail;
        msgObj = new_meta(type, d + p, mlen); p += mlen;
      } else if (status == 0xF0 || status == 0xF7) {
        p++;
        int lu = 0; int mlen = midi_vlq_len(d + p, end - p, &lu); p += lu;
        int avail = end - p; if (mlen > avail) mlen = avail;
        msgObj = new_sysex(status, d + p, mlen); p += mlen;
      } else {
        if (status & 0x80) { running = status; p++; } else status = (uint8_t)running;
        int dl = short_data_len(status);
        uint8_t b[3]; b[0] = status; int di = 1;
        for (int i = 0; i < dl && p < end; i++) b[di++] = d[p++];
        msgObj = new_obj("javax/sound/midi/ShortMessage"); msg_set(msg_of(msgObj), b, di);
      }
      if (msgObj) track_insert_raw(t, mk_event(msgObj, tick));
    }
    pos = body + tlen;
  }
  if (outFF) {
    *outFF = mk_midi_ff(format, divType, res, len, seq_micro_length(seqObj), 0);
  }
  return seqObj;
}
static void midi_load_bytes(int32_t kind, int64_t src, uint8_t **outData, int *outLen) {
  unsigned char *d = NULL; int len = 0;
  if (kind == 0) { /* InputStream */
    char *p = jc_stream_slurp(src, &len); d = (unsigned char *)p;
  } else if (kind == 1) { /* URL */
    int64_t st = call_method(src, "openStream", "()Ljava/io/InputStream;", NULL, 0);
    if (st) { char *p = jc_stream_slurp(st, &len); d = (unsigned char *)p; call_method(st, "close", "()V", NULL, 0); }
  } else { /* File */
    int64_t fis = new_obj("java/io/FileInputStream");
    jc_is_init_file_obj(fis, src);
    char *p = jc_stream_slurp(fis, &len); d = (unsigned char *)p;
    jc_is_close_any(fis);
  }
  if (!d) { d = (unsigned char *)GC_MALLOC(1); len = 0; }
  *outData = d; *outLen = len;
}
static int midi_write_bytes(int32_t kind, int64_t dst, const uint8_t *data, int len) {
  if (kind == 0) {
    if (dst) jc_out_write_bytes_any(dst, data, len);
  } else {
    int64_t fos = new_obj("java/io/FileOutputStream");
    jc_os_init_file_obj(fos, dst, 0);
    jc_out_write_bytes_any(fos, data, len);
    jc_os_close(fos);
  }
  return len;
}
static int64_t write_sequence_bytes(int64_t seqObj, int fileType, const uint8_t **outData, int *outLen) {
  mid_seq *s = seq_of(seqObj);
  if (!s) { *outLen = 0; *outData = NULL; return 0; }
  int nTracks = s->n;
  if (fileType == 0) nTracks = s->n > 0 ? 1 : 0;
  mbuf out = {0};
  mb_put(&out, "MThd", 4); mb_be32(&out, 6); mb_be16(&out, fileType); mb_be16(&out, nTracks);
  if (s->division == 0.0f) mb_be16(&out, s->resolution & 0x7fff);
  else {
    int fps = s->division == 24.0f ? 24 : s->division == 25.0f ? 25 : s->division == 29.97f ? 29 : 30;
    int hi = (-fps) & 0xff;
    mb_be16(&out, (hi << 8) | (s->resolution & 0xff));
  }
  for (int ti = 0; ti < nTracks; ti++) {
    int64_t trackObj = s->tracks[ti];
    mid_track *t = track_of(trackObj);
    int64_t trackTicks = track_ticks(trackObj);
    mbuf tb = {0}; int64_t lastTick = 0;
    for (int32_t i = 0; i < t->n; i++) {
      int64_t ev = t->events[i];
      int64_t m = event_msg(ev); mid_msg *mm = msg_of(m);
      if (mm && mm->len >= 2 && mm->data[0] == 0xFF && mm->data[1] == 0x2F) continue;
      int64_t tick = event_tick(ev); if (tick < lastTick) tick = lastTick;
      mb_vlq(&tb, (int)(tick - lastTick)); lastTick = tick;
      if (mm && mm->len > 0) {
        if (mm->data[0] == 0xF0 || mm->data[0] == 0xF7) {
          mb_put(&tb, mm->data, 1);
          mb_vlq(&tb, mm->len - 1);
          if (mm->len > 1) mb_put(&tb, mm->data + 1, (size_t)mm->len - 1);
        } else {
          mb_put(&tb, mm->data, (size_t)mm->len);
        }
      }
    }
    int64_t eotTick = trackTicks > lastTick ? trackTicks : lastTick;
    mb_vlq(&tb, (int)(eotTick - lastTick));
    mb_u8(&tb, 0xFF); mb_u8(&tb, 0x2F); mb_u8(&tb, 0x00);
    mb_put(&out, "MTrk", 4); mb_be32(&out, (uint32_t)tb.len);
    if (tb.len) mb_put(&out, tb.p, tb.len);
  }
  *outLen = (int)out.len; *outData = out.p;
  return out.len;
}

typedef struct mid_dev {
  int32_t kind; /* 1 sequencer, 2 synth, 3 generic */
  int32_t open, running, recording;
  int64_t info;
  int64_t seq;
  float tempoFactor, bpm, mpq;
  int64_t tickPos, microPos;
  int32_t loopCount;
  int64_t loopStart, loopEnd;
  int64_t metaListeners, ctrlListeners;
  int64_t masterSync, slaveSync;
  int64_t receivers, transmitters;
  int64_t receiver, transmitter;
  int32_t maxReceivers, maxTransmitters;
  int64_t channels;
  int64_t defaultBank;
  int64_t loaded;
  int32_t mute[64], solo[64];
} mid_dev;
static mid_dev *dev_of(int64_t o) { return o ? (mid_dev *)state8(o, sizeof(mid_dev)) : NULL; }
static int64_t default_midi_info(int which) {
  static int64_t seqInfo = 0, synInfo = 0;
  if (which == 1) {
    if (!seqInfo) seqInfo = mk_info("javax/sound/midi/MidiDevice$Info", "JC MIDI Sequencer", "JC", "Software MIDI sequencer", "1.0");
    return seqInfo;
  }
  if (!synInfo) synInfo = mk_info("javax/sound/midi/MidiDevice$Info", "JC MIDI Synthesizer", "JC", "Software MIDI synthesizer", "1.0");
  return synInfo;
}
static int64_t mk_midi_dev(int32_t kind, int64_t info) {
  const char *cls = kind == 1 ? "jc/PSSequencer" : (kind == 2 ? "jc/PSSynthesizer" : "jc/PSMidiDevice");
  int64_t o = new_obj(cls);
  mid_dev *d = dev_of(o);
  d->kind = kind; d->info = info ? info : default_midi_info(kind == 1 ? 1 : 2);
  d->tempoFactor = 1.0f; d->bpm = 120.0f; d->mpq = 500000.0f;
  d->loopCount = 0; d->loopStart = 0; d->loopEnd = -1;
  d->masterSync = find_sync_mode("INTERNAL_CLOCK");
  d->slaveSync = find_sync_mode("NO_SYNC");
  d->maxReceivers = 1; d->maxTransmitters = 1;
  return o;
}
static int64_t mk_receiver(int64_t device) {
  int64_t o = new_obj("jc/PSReceiver");
  snd_info *i = info_of(o);
  i->name = device; /* device at +0 */
  i->vendor = 0; i->desc = 0; i->version = 0;
  return o;
}
static int64_t mk_transmitter(int64_t device) {
  int64_t o = new_obj("jc/PSTransmitter");
  snd_info *i = info_of(o);
  i->name = device; i->vendor = 0; i->desc = 0; i->version = 0;
  return o;
}
static int64_t dev_receiver(int64_t o) {
  mid_dev *d = dev_of(o);
  if (!d) return 0;
  if (!d->receivers) d->receivers = new_list();
  if (!d->receiver) { d->receiver = mk_receiver(o); list_add(d->receivers, d->receiver); }
  return d->receiver;
}
static int64_t dev_transmitter(int64_t o) {
  mid_dev *d = dev_of(o);
  if (!d) return 0;
  if (!d->transmitters) d->transmitters = new_list();
  if (!d->transmitter) { d->transmitter = mk_transmitter(o); list_add(d->transmitters, d->transmitter); }
  return d->transmitter;
}
static int64_t mk_soundbank(const char *name) {
  int64_t o = new_obj("jc/PSSoundbank");
  snd_info *i = info_of(o);
  i->name = S(name ? name : "JC Soundbank");
  i->version = S("1.0"); i->vendor = S("JC"); i->desc = S("Virtual soundbank");
  *(int32_t *)((char *)i + 32) = 0;
  return o;
}
static int64_t synth_default_channels(int64_t synth) {
  mid_dev *d = dev_of(synth); if (!d) return 0;
  if (!d->channels) {
    int64_t arr = new_array_ref("[Ljavax/sound/midi/MidiChannel;", 16);
    for (int i = 0; i < 16; i++) {
      int64_t ch = new_obj("jc/PSMidiChannel");
      /* channel state lives at offset 8, big GC block */
      void *st = state8(ch, 4096);
      memset(st, 0, 4096);
      *(int32_t *)((char *)st + 0) = i; /* channel index */
      /* program at +2048, pressure +2052, bend +2056, flags +2060... */
      arr_set(arr, i, ch);
    }
    d->channels = arr;
  }
  return d->channels;
}
static void synth_fire_events(int64_t synth, int64_t seqObj) {
  mid_dev *d = dev_of(synth); mid_seq *s = seq_of(seqObj);
  if (!d || !s) return;
  int32_t mn = d->metaListeners ? list_size(d->metaListeners) : 0;
  int32_t cn = d->ctrlListeners ? list_size(d->ctrlListeners) : 0;
  for (int32_t t = 0; t < s->n; t++) {
    mid_track *tr = track_of(s->tracks[t]);
    for (int32_t i = 0; i < tr->n; i++) {
      int64_t m = event_msg(tr->events[i]); mid_msg *mm = msg_of(m);
      if (!mm || mm->len < 1) continue;
      if (mm->data[0] == 0xFF && mn) {
        for (int32_t k = 0; k < mn; k++) {
          int64_t l = list_get(d->metaListeners, k);
          if (!l) continue; int64_t args[1] = { m };
          call_iface(l, "javax/sound/midi/MetaEventListener", "meta", "(Ljavax/sound/midi/MetaMessage;)V", args, 1);
        }
      } else if (mm->data[0] < 0xF0 && (mm->data[0] & 0xF0) == 0xB0 && cn) {
        for (int32_t k = 0; k < cn; k++) {
          int64_t l = list_get(d->ctrlListeners, k);
          if (!l) continue; int64_t args[1] = { m };
          call_iface(l, "javax/sound/midi/ControllerEventListener", "controlChange", "(Ljavax/sound/midi/ShortMessage;)V", args, 1);
        }
      }
    }
  }
}
static int64_t mk_instrument(int64_t bank, int64_t patch, int64_t name, int64_t dataClass) {
  int64_t o = new_obj("javax/sound/midi/Instrument");
  snd_info *i = (snd_info *)state8(o, 40);
  memset(i, 0, 40);
  i->name = name; i->vendor = bank; i->desc = dataClass;
  *(int64_t *)((char *)i + 32) = patch;
  return o;
}
static int64_t mk_patch(int bank, int prog) {
  int64_t o = new_obj("javax/sound/midi/Patch");
  int64_t *st = (int64_t *)state8(o, 16);
  st[0] = bank; st[1] = prog;
  return o;
}
static int64_t mk_midi_channel(void) {
  int64_t o = new_obj("jc/PSMidiChannel");
  void *st = state8(o, 4096); memset(st, 0, 4096);
  return o;
}

/* ------------------------------------------------ MIDI channel state */
typedef struct mid_chan {
  int32_t index;
  int32_t noteVel[128];
  int32_t polyPressure[128];
  int32_t controllers[128];
  int32_t program;
  int32_t channelPressure;
  int32_t pitchBend;
  int32_t mono, omni, mute, solo, local;
} mid_chan;
static mid_chan *chan_of(int64_t o) { return o ? (mid_chan *)state8(o, sizeof(mid_chan)) : NULL; }

/* --------------------------------------------- sound static factory */
int64_t jc_snd_static_obj_spec(const char *spec) {
  if (!strncmp(spec, "encoding|", 9)) {
    int64_t o = new_obj("javax/sound/sampled/AudioFormat$Encoding");
    snd_info *i = info_of(o); i->name = S(spec + 9); return o;
  }
  if (!strncmp(spec, "filetype|", 9)) {
    const char *p = spec + 9; const char *b = strchr(p, '|'); if (!b) return 0;
    char name[64]; size_t n = (size_t)(b - p); if (n >= sizeof name) n = sizeof name - 1;
    memcpy(name, p, n); name[n] = 0;
    const char *e = b + 1; const char *b2 = strchr(e, '|');
    char ext[64]; size_t en = b2 ? (size_t)(b2 - e) : strlen(e); if (en >= sizeof ext) en = sizeof ext - 1;
    memcpy(ext, e, en); ext[en] = 0;
    int64_t o = new_obj("javax/sound/sampled/AudioFileFormat$Type");
    snd_info *i = info_of(o); i->name = S(name); i->vendor = S(ext); i->desc = S(b2 ? b2 + 1 : ""); return o;
  }
  if (!strncmp(spec, "linetype|", 9)) {
    const char *p = spec + 9; const char *b = strchr(p, '|'); if (!b) return 0;
    const char *disp = b + 1;
    int64_t o = new_obj("javax/sound/sampled/LineEvent$Type");
    snd_info *i = info_of(o); i->name = S(disp); return o;
  }
  if (!strncmp(spec, "controltype|", 12)) {
    const char *p = spec + 12; const char *b = strchr(p, '|'); if (!b) return 0;
    char kind[64]; size_t kn = (size_t)(b - p); if (kn >= sizeof kind) kn = sizeof kind - 1;
    memcpy(kind, p, kn); kind[kn] = 0;
    char cname[128]; snprintf(cname, sizeof cname, "javax/sound/sampled/%s", kind);
    int64_t o = new_obj(cname);
    snd_info *i = info_of(o); i->name = S(b + 1); return o;
  }
  if (!strncmp(spec, "syncmode|", 9)) {
    int64_t o = new_obj("javax/sound/midi/Sequencer$SyncMode");
    snd_info *i = info_of(o); i->name = S(spec + 9); return o;
  }
  return 0;
}
static int64_t sync_modes_array(void) {
  int64_t arr = new_array_ref("[Ljavax/sound/midi/Sequencer$SyncMode;", 4);
  arr_set(arr, 0, find_sync_mode("INTERNAL_CLOCK"));
  arr_set(arr, 1, find_sync_mode("MIDI_SYNC"));
  arr_set(arr, 2, find_sync_mode("MIDI_TIME_CODE"));
  arr_set(arr, 3, find_sync_mode("NO_SYNC"));
  return arr;
}
static int64_t file_types_array(void) {
  const char *names[5] = {"WAVE","AU","AIFF","AIFC","SND"};
  int64_t arr = new_array_ref("[Ljavax/sound/sampled/AudioFileFormat$Type;", 5);
  for (int i = 0; i < 5; i++) arr_set(arr, i, find_file_type_by_name(names[i]));
  return arr;
}
static int64_t two_file_types_array(void) {
  int64_t arr = new_array_ref("[Ljavax/sound/sampled/AudioFileFormat$Type;", 2);
  arr_set(arr, 0, find_file_type_by_name("WAVE"));
  arr_set(arr, 1, find_file_type_by_name("AU"));
  return arr;
}
static int64_t encode_list_array(void) {
  const char *names[5] = {"PCM_SIGNED","PCM_UNSIGNED","PCM_FLOAT","ULAW","ALAW"};
  int64_t arr = new_array_ref("[Ljavax/sound/sampled/AudioFormat$Encoding;", 5);
  for (int i = 0; i < 5; i++) arr_set(arr, i, find_enc(names[i]));
  return arr;
}
static int64_t line_infos_source(void) {
  int64_t arr = new_array_ref("[Ljavax/sound/sampled/Line$Info;", 2);
  int64_t c1 = (int64_t)(intptr_t)jc_class_for_name("javax/sound/sampled/Clip");
  int64_t c2 = (int64_t)(intptr_t)jc_class_for_name("javax/sound/sampled/SourceDataLine");
  arr_set(arr, 0, mk_linfo("javax/sound/sampled/Line$Info", c1, 0, 0, 0));
  arr_set(arr, 1, mk_linfo("javax/sound/sampled/Line$Info", c2, 0, 0, 0));
  return arr;
}
static int64_t line_infos_target(void) {
  int64_t arr = new_array_ref("[Ljavax/sound/sampled/Line$Info;", 1);
  int64_t c = (int64_t)(intptr_t)jc_class_for_name("javax/sound/sampled/TargetDataLine");
  arr_set(arr, 0, mk_linfo("javax/sound/sampled/Line$Info", c, 0, 0, 0));
  return arr;
}
static int64_t mk_line_from_info(int64_t info) {
  int64_t c = line_info_class_obj(info);
  const char *cn = c ? ((jc_class *)(intptr_t)c)->name : "";
  if (strstr(cn, "Clip")) return mk_data_line_for_info(info, 3);
  if (strstr(cn, "SourceDataLine")) return mk_data_line_for_info(info, 1);
  if (strstr(cn, "TargetDataLine")) return mk_data_line_for_info(info, 2);
  if (strstr(cn, "Mixer")) return default_mixer();
  return mk_data_line_for_info(info, 1);
}
static int64_t line_info_check_supported(int64_t info) {
  int64_t c = line_info_class_obj(info);
  if (!c) return 0;
  const char *cn = ((jc_class *)(intptr_t)c)->name;
  return strstr(cn, "Line") || strstr(cn, "Clip") || strstr(cn, "Mixer");
}

/* -------------------------------------------------- sound dispatcher */
int64_t jc_snd_dispatch(int32_t op, int64_t o,
                        int64_t a0, int64_t a1, int64_t a2, int64_t a3,
                        int64_t a4, int64_t a5, int64_t a6, int64_t a7,
                        int64_t a8, int64_t a9, int64_t a10, int64_t a11,
                        int64_t a12, int64_t a13) {
  (void)a4;(void)a5;(void)a6;(void)a7;(void)a8;(void)a9;(void)a10;(void)a11;(void)a12;(void)a13;
  switch (op) {
    /* exceptions */
    case PS_snd_UnsupportedAudioFileException_init:
    case PS_snd_LineUnavailableException_init:
    case PS_midi_InvalidMidiDataException_init:
    case PS_midi_MidiUnavailableException_init:
      jc_throwable_init(o, 0); return 0;
    case PS_ThrowableInitString:
      jc_throwable_init(o, a0); return 0;

    /* AudioFormat */
    case PS_snd_AudioFormat_init:
    case PS_snd_AudioFormat_init_2: {
      snd_fmt *f = (snd_fmt *)state8(o, sizeof(snd_fmt));
      f->encoding = a0; f->sampleRate = bits_f(a1); f->sampleSize = (int32_t)a2;
      f->channels = (int32_t)a3; f->frameSize = (int32_t)a4 > 0 ? (int32_t)a4 : ((f->channels * f->sampleSize + 7) / 8);
      f->frameRate = bits_f(a5) > 0 ? bits_f(a5) : f->sampleRate;
      f->bigEndian = (int32_t)a6;
      f->props = (op == PS_snd_AudioFormat_init_2 && a7) ? a7 : new_map();
      return 0;
    }
    case PS_snd_AudioFormat_init_3: {
      snd_fmt *f = (snd_fmt *)state8(o, sizeof(snd_fmt));
      f->encoding = find_enc((int32_t)a3 ? "PCM_SIGNED" : "PCM_UNSIGNED");
      f->sampleRate = bits_f(a0); f->sampleSize = (int32_t)a1; f->channels = (int32_t)a2;
      f->frameSize = f->channels * f->sampleSize / 8; if (f->frameSize <= 0) f->frameSize = 1;
      f->frameRate = f->sampleRate; f->bigEndian = (int32_t)a4; f->props = new_map();
      return 0;
    }
    case PS_snd_AudioFormat_getEncoding: return fmt_of(o)->encoding;
    case PS_snd_AudioFormat_getSampleRate: return f_bits(fmt_of(o)->sampleRate);
    case PS_snd_AudioFormat_getSampleSizeInBits: return fmt_of(o)->sampleSize;
    case PS_snd_AudioFormat_getChannels: return fmt_of(o)->channels;
    case PS_snd_AudioFormat_getFrameSize: return fmt_of(o)->frameSize;
    case PS_snd_AudioFormat_getFrameRate: return f_bits(fmt_of(o)->frameRate);
    case PS_snd_AudioFormat_isBigEndian: return fmt_of(o)->bigEndian ? 1 : 0;
    case PS_snd_AudioFormat_properties: return fmt_of(o)->props ? fmt_of(o)->props : new_map();
    case PS_snd_AudioFormat_getProperty: {
      int64_t m = fmt_of(o)->props; if (!m) return 0; return jc_map_get(m, a0);
    }
    case PS_snd_AudioFormat_matches: return fmt_matches(o, a0);
    case PS_snd_AudioFormat_toString: {
      snd_fmt *f = fmt_of(o);
      char buf[256];
      snprintf(buf, sizeof buf, "%s %g Hz, %d bit, %s, %d bytes/frame, %s-endian",
               enc_name(f->encoding), f->sampleRate, f->sampleSize,
               f->channels == 1 ? "mono" : (f->channels == 2 ? "stereo" : "multi-channel"),
               f->frameSize, f->bigEndian ? "big" : "little");
      return S(buf);
    }
    case PS_snd_AudioFormat_Encoding_init: {
      snd_info *i = (snd_info *)state8(o, sizeof(snd_info)); i->name = a0; return 0;
    }
    case PS_snd_AudioFormat_Encoding_equals:
      if (!a0 || strcmp(jc_class_of(a0)->name, "javax/sound/sampled/AudioFormat$Encoding")) return 0;
      return enc_eq(o, a0);
    case PS_snd_AudioFormat_Encoding_hashCode: {
      char *u = U(name_of_obj(o)); int32_t h = 0; if (u) for (; *u; u++) h = h * 31 + (unsigned char)*u; return h;
    }
    case PS_snd_AudioFormat_Encoding_toString: {
      int64_t s = name_of_obj(o); return s ? s : S("");
    }

    /* AudioInputStream */
    case PS_snd_AudioInputStream_init: {
      snd_ais *a = ais_of(o); snd_fmt *f = fmt_of(a1);
      a->stream = a0; a->format = a1; a->frameLength = a2;
      a->frameSize = f ? (f->frameSize > 0 ? f->frameSize : 1) : 1;
      a->maxBytes = a2 >= 0 ? a2 * a->frameSize : -1;
      a->bytesRead = 0; a->markBytes = 0; return 0;
    }
    case PS_snd_AudioInputStream_init_2: {
      snd_ais *a = ais_of(o); snd_line *l = line_of(a0);
      a->stream = jc_input_stream_bytes("", 0);
      a->format = l ? l->format : default_data_format();
      snd_fmt *f = fmt_of(a->format);
      a->frameLength = -1; a->frameSize = f ? (f->frameSize > 0 ? f->frameSize : 1) : 1;
      a->maxBytes = -1; return 0;
    }
    case PS_snd_AudioInputStream_getFormat: return ais_of(o)->format;
    case PS_snd_AudioInputStream_getFrameLength: return ais_of(o)->frameLength;
    case PS_snd_AudioInputStream_read: {
      uint8_t b = 0; int got = ais_read_bytes(o, &b, 1); return got == 1 ? (int)b : -1;
    }
    case PS_snd_AudioInputStream_read_2: {
      jc_array *ar = (jc_array *)(intptr_t)a0; if (!ar) return 0;
      if (ar->length == 0) return 0;
      int got = ais_read_bytes(o, ar->data, ar->length);
      return got <= 0 ? -1 : got;
    }
    case PS_snd_AudioInputStream_read_3: {
      jc_array *ar = (jc_array *)(intptr_t)a0; if (!ar) return 0;
      int32_t off = (int32_t)a1, len = (int32_t)a2;
      if (off < 0 || len < 0 || off + len > ar->length) { throw_cls("java/lang/IndexOutOfBoundsException", NULL); return 0; }
      if (len == 0) return 0;
      int got = ais_read_bytes(o, (uint8_t *)ar->data + off, len);
      return got <= 0 ? -1 : got;
    }
    case PS_snd_AudioInputStream_skip: {
      snd_ais *a = ais_of(o); int64_t n = a0; if (n <= 0) return 0;
      uint8_t buf[1024]; int64_t total = 0;
      while (total < n) {
        int want = (int)((n - total) > (int64_t)sizeof buf ? (int64_t)sizeof buf : (n - total));
        int got = ais_read_bytes(o, buf, want);
        if (got <= 0) break; total += got;
      }
      (void)a; return total;
    }
    case PS_snd_AudioInputStream_available: {
      snd_ais *a = ais_of(o); if (!a || !a->stream) return 0;
      int32_t avail = jc_is_available(a->stream);
      if (a->maxBytes >= 0) {
        int64_t rem = a->maxBytes - a->bytesRead;
        if (rem < 0) rem = 0;
        if (avail > rem) avail = (int32_t)rem;
      }
      return avail > 0 ? avail : 0;
    }
    case PS_snd_AudioInputStream_close: {
      snd_ais *a = ais_of(o); if (a && a->stream) jc_is_close_any(a->stream); return 0;
    }
    case PS_snd_AudioInputStream_mark: {
      snd_ais *a = ais_of(o); if (a && a->stream) { jc_is_mark(a->stream, (int32_t)a0); a->markBytes = a->bytesRead; } return 0;
    }
    case PS_snd_AudioInputStream_reset: {
      snd_ais *a = ais_of(o); if (a && a->stream) { jc_is_reset(a->stream); a->bytesRead = a->markBytes; } return 0;
    }
    case PS_snd_AudioInputStream_markSupported: {
      snd_ais *a = ais_of(o); return a && a->stream ? jc_is_markSupported(a->stream) : 0;
    }

    /* AudioSystem */
    case PS_snd_AudioSystem_getMixerInfo: {
      int64_t arr = new_array_ref("[Ljavax/sound/sampled/Mixer$Info;", 1);
      arr_set(arr, 0, default_mixer_info()); return arr;
    }
    case PS_snd_AudioSystem_getMixer: return default_mixer();
    case PS_snd_AudioSystem_getSourceLineInfo: return line_infos_source();
    case PS_snd_AudioSystem_getTargetLineInfo: return line_infos_target();
    case PS_snd_AudioSystem_isLineSupported: return line_info_check_supported(a0);
    case PS_snd_AudioSystem_getLine: return mk_line_from_info(a0);
    case PS_snd_AudioSystem_getClip:
    case PS_snd_AudioSystem_getClip_2: {
      int64_t info = line_info_for_class("javax/sound/sampled/Clip", default_data_format());
      int64_t l = mk_data_line_for_info(info, 3); line_of(l)->format = 0; return l;
    }
    case PS_snd_AudioSystem_getSourceDataLine:
    case PS_snd_AudioSystem_getSourceDataLine_2: {
      int64_t info = line_info_for_class("javax/sound/sampled/SourceDataLine", a0);
      return mk_data_line_for_info(info, 1);
    }
    case PS_snd_AudioSystem_getTargetDataLine:
    case PS_snd_AudioSystem_getTargetDataLine_2: {
      int64_t info = line_info_for_class("javax/sound/sampled/TargetDataLine", a0);
      return mk_data_line_for_info(info, 2);
    }
    case PS_snd_AudioSystem_getTargetEncodings:
    case PS_snd_AudioSystem_getTargetEncodings_2: return encode_list_array();
    case PS_snd_AudioSystem_isConversionSupported: {
      if (!a0 || !a1) return 0;
      const char *e = enc_name(a0);
      return !strcmp(e, "PCM_SIGNED") || !strcmp(e, "PCM_UNSIGNED") || !strcmp(e, "PCM_FLOAT") || !strcmp(e, "ULAW") || !strcmp(e, "ALAW");
    }
    case PS_snd_AudioSystem_getAudioInputStream: return convert_ais(a1, 0, a0);
    case PS_snd_AudioSystem_getTargetFormats: {
      if (!a0 || !a1) return new_array_ref("[Ljavax/sound/sampled/AudioFormat;", 0);
      const char *e = enc_name(a0);
      int bits = !strcmp(e, "ULAW") || !strcmp(e, "ALAW") ? 8 : 16;
      snd_fmt *sf = fmt_of(a1);
      int64_t f = mk_format(a0, sf ? sf->sampleRate : 44100.0f, bits, sf ? sf->channels : 1, 0,
                            sf ? sf->frameRate : 44100.0f, sf ? sf->bigEndian : 0, 0);
      int64_t arr = new_array_ref("[Ljavax/sound/sampled/AudioFormat;", 1);
      arr_set(arr, 0, f); return arr;
    }
    case PS_snd_AudioSystem_isConversionSupported_2: {
      if (!a0 || !a1) return 0;
      return 1;
    }
    case PS_snd_AudioSystem_getAudioInputStream_2: return convert_ais(a1, a0, 0);
    case PS_snd_AudioSystem_getAudioFileFormat:
    case PS_snd_AudioSystem_getAudioFileFormat_2:
    case PS_snd_AudioSystem_getAudioFileFormat_3: {
      int32_t kind = op == PS_snd_AudioSystem_getAudioFileFormat ? 0 : (op == PS_snd_AudioSystem_getAudioFileFormat_2 ? 1 : 2);
      int len = 0; unsigned char *data = (unsigned char *)(intptr_t)audio_file_read_source(kind, a0, &len);
      snd_audio_info ai;
      if (!data || !parse_audio(data, len, &ai)) {
        throw_cls("javax/sound/sampled/UnsupportedAudioFileException", "Unsupported audio file format");
        return 0;
      }
      int64_t typeObj = find_file_type_by_name(ai.type == 1 ? "WAVE" : "AU");
      return audio_file_format_from_info(&ai, typeObj);
    }
    case PS_snd_AudioSystem_getAudioInputStream_3:
    case PS_snd_AudioSystem_getAudioInputStream_4:
    case PS_snd_AudioSystem_getAudioInputStream_5: {
      int32_t kind = op == PS_snd_AudioSystem_getAudioInputStream_3 ? 0 : (op == PS_snd_AudioSystem_getAudioInputStream_4 ? 1 : 2);
      int len = 0; unsigned char *data = (unsigned char *)(intptr_t)audio_file_read_source(kind, a0, &len);
      snd_audio_info ai;
      if (!data || !parse_audio(data, len, &ai)) {
        throw_cls("javax/sound/sampled/UnsupportedAudioFileException", "Unsupported audio file format");
        return 0;
      }
      return audio_file_input_from_info(data, &ai);
    }
    case PS_snd_AudioSystem_getAudioFileTypes: return file_types_array();
    case PS_snd_AudioSystem_isFileTypeSupported: {
      return file_type_is(a0, "WAVE") || file_type_is(a0, "AU") || file_type_is(a0, "wav") || file_type_is(a0, "au");
    }
    case PS_snd_AudioSystem_getAudioFileTypes_2: return two_file_types_array();
    case PS_snd_AudioSystem_isFileTypeSupported_2: {
      return file_type_is(a0, "WAVE") || file_type_is(a0, "AU") || file_type_is(a0, "wav") || file_type_is(a0, "au");
    }
    case PS_snd_AudioSystem_write:
    case PS_snd_AudioSystem_write_2: {
      int32_t kind = op == PS_snd_AudioSystem_write ? 0 : 1;
      int64_t ais = a0, typeObj = a1, target = a2;
      int len = 0; unsigned char *data = ais_read_all(ais, &len);
      int64_t fmtObj = ais_of(ais) ? ais_of(ais)->format : 0;
      snd_fmt *f = fmt_of(fmtObj);
      if (!f) { snd_fmt def = {0}; def.encoding = find_enc("PCM_SIGNED"); def.sampleRate = 44100.0f; def.sampleSize = 16; def.channels = 1; def.frameSize = 2; def.frameRate = 44100.0f; snd_fmt *tf = (snd_fmt *)state8(new_obj("javax/sound/sampled/AudioFormat"), sizeof(snd_fmt)); *tf = def; f = tf; }
      int outLen = 0; unsigned char *outData = NULL;
      if (file_type_is(typeObj, "AU") || file_type_is(typeObj, "au")) write_au_file(data, len, f, &outLen, &outData);
      else write_wave_file(data, len, f, &outLen, &outData);
      write_audio_output(kind, target, outData, outLen);
      return outLen;
    }
    case PS_snd_AudioFileFormat_init:
    case PS_snd_AudioFileFormat_init_2: {
      snd_aff *a = (snd_aff *)state8(o, sizeof(snd_aff));
      a->type = a0; a->format = a1; a->frames = (int32_t)a2;
      snd_fmt *f = fmt_of(a1); a->byteLength = a->frames * (f && f->frameSize > 0 ? f->frameSize : 1);
      a->props = (op == PS_snd_AudioFileFormat_init_2 && a3) ? a3 : new_map();
      return 0;
    }
    case PS_snd_AudioFileFormat_getType: return aff_of(o)->type;
    case PS_snd_AudioFileFormat_getByteLength: return aff_of(o)->byteLength;
    case PS_snd_AudioFileFormat_getFormat: return aff_of(o)->format;
    case PS_snd_AudioFileFormat_getFrameLength: return aff_of(o)->frames;
    case PS_AFF_properties: return aff_of(o)->props ? aff_of(o)->props : new_map();
    case PS_AFF_getProperty: {
      int64_t m = aff_of(o)->props; return m ? jc_map_get(m, a0) : 0;
    }
    case PS_snd_AudioFileFormat_toString: {
      snd_aff *a = aff_of(o); char buf[128];
      snprintf(buf, sizeof buf, "AudioFileFormat %s %d bytes", cname_of_obj(a->type), a->byteLength); return S(buf);
    }
    case PS_snd_AudioFileFormat_Type_init: {
      snd_info *i = (snd_info *)state8(o, sizeof(snd_info)); i->name = a0; i->vendor = a1; return 0;
    }
    case PS_snd_AudioFileFormat_Type_equals: {
      if (o == a0) return 1;
      if (!a0 || strcmp(jc_class_of(a0)->name, "javax/sound/sampled/AudioFileFormat$Type")) return 0;
      snd_info *i = info_of(o), *j = info_of(a0);
      return i && j && seq(i->name, j->name) && seq(i->vendor, j->vendor);
    }
    case PS_snd_AudioFileFormat_Type_hashCode: {
      snd_info *i = info_of(o); char *u = i && i->name ? U(i->name) : NULL; int32_t h = 0; if (u) for (; *u; u++) h = h * 31 + (unsigned char)*u; return h;
    }
    case PS_snd_AudioFileFormat_Type_toString: {
      snd_info *i = info_of(o); return i && i->name ? i->name : S("");
    }
    case PS_snd_AudioFileFormat_Type_getExtension: {
      snd_info *i = info_of(o); return i && i->vendor ? i->vendor : S("");
    }

    /* Line / DataLine / Clip / Mixer */
    case PS_Line_getLineInfo:
    case PS_Mixer_getLineInfo: return line_of(o)->info;
    case PS_Line_open0:
    case PS_Mixer_open0: {
      snd_line *l = line_of(o); if (!l->open) { l->open = 1; fire_line_event(o, "OPEN"); } return 0;
    }
    case PS_Line_close:
    case PS_Mixer_close: {
      snd_line *l = line_of(o); if (l->open) { l->open = 0; l->running = 0; l->active = 0; fire_line_event(o, "CLOSE"); } return 0;
    }
    case PS_Line_isOpen:
    case PS_Mixer_isOpen: return line_of(o)->open;
    case PS_Line_getControls:
    case PS_Mixer_getControls: return line_controls_array(o);
    case PS_Line_isControlSupported:
    case PS_Mixer_isControlSupported: return line_control_supported(a0);
    case PS_Line_getControl:
    case PS_Mixer_getControl: return line_get_control(o, a0);
    case PS_Line_addListener:
    case PS_Mixer_addListener: { snd_line *l = line_of(o); list_add(l->listeners, a0); return 0; }
    case PS_Line_removeListener:
    case PS_Mixer_removeListener: { snd_line *l = line_of(o); list_remove(l->listeners, a0); return 0; }
    case PS_DataLine_drain: return 0;
    case PS_DataLine_flush: { snd_line *l = line_of(o); l->pos = l->dataLen; return 0; }
    case PS_DataLine_start: { snd_line *l = line_of(o); if (!l->running) { l->running = 1; l->active = 1; fire_line_event(o, "START"); } return 0; }
    case PS_DataLine_stop: { snd_line *l = line_of(o); if (l->running) { l->running = 0; l->active = 0; fire_line_event(o, "STOP"); } return 0; }
    case PS_DataLine_isRunning: return line_of(o)->running;
    case PS_DataLine_isActive: return line_of(o)->active;
    case PS_DataLine_getFormat: return line_of(o)->format;
    case PS_DataLine_getBufferSize: return line_of(o)->bufferSize;
    case PS_DataLine_available: {
      snd_line *l = line_of(o);
      if (l->isTarget) return l->dataLen - l->pos;
      return l->bufferSize;
    }
    case PS_DataLine_getFramePosition: return line_of(o)->framePos;
    case PS_DataLine_getLongFramePosition: return line_of(o)->framePos;
    case PS_DataLine_getMicrosecondPosition: {
      snd_line *l = line_of(o); snd_fmt *f = fmt_of(l->format);
      double rate = f && f->frameRate > 0 ? f->frameRate : 44100.0;
      return (int64_t)llround((double)l->framePos * 1000000.0 / rate);
    }
    case PS_DataLine_getLevel: return f_bits(0.0f);
    case PS_Source_open:
    case PS_Target_open: {
      snd_line *l = line_of(o); l->format = a0; l->bufferSize = (int32_t)a1 > 0 ? (int32_t)a1 : l->bufferSize;
      if (!l->open) { l->open = 1; fire_line_event(o, "OPEN"); } return 0;
    }
    case PS_Source_write: {
      snd_line *l = line_of(o); jc_array *ar = (jc_array *)(intptr_t)a0; int32_t len = (int32_t)a2;
      if (ar && len > a1 && a1 >= 0) len = ar->length - (int32_t)a1; if (len < 0) len = 0;
      snd_fmt *f = fmt_of(l->format); int fs = f && f->frameSize > 0 ? f->frameSize : 1;
      l->framePos += len / fs; l->pos += len;
      return len;
    }
    case PS_Target_read: {
      snd_line *l = line_of(o); jc_array *ar = (jc_array *)(intptr_t)a0;
      int32_t off = (int32_t)a1, len = (int32_t)a2;
      if (!ar) return 0;
      if (off < 0 || len < 0 || off + len > ar->length) { throw_cls("java/lang/IndexOutOfBoundsException", NULL); return 0; }
      if (!l->open) return 0;
      memset((uint8_t *)ar->data + off, 0, (size_t)len);
      snd_fmt *f = fmt_of(l->format); int fs = f && f->frameSize > 0 ? f->frameSize : 1;
      l->framePos += len / fs; return len;
    }
    case PS_Clip_open: {
      snd_line *l = line_of(o);
      if (a0 && strcmp(jc_class_of(a0)->name, "javax/sound/sampled/AudioFormat") != 0) {
        /* open(AudioInputStream) overload shares this op id with open(format,bytes,off,len). */
        if (!ais_of(a0)) { throw_cls("java/lang/NullPointerException", NULL); return 0; }
        int len = 0; unsigned char *data = ais_read_all(a0, &len);
        int64_t fmt = ais_of(a0)->format ? ais_of(a0)->format : default_data_format();
        l->format = fmt; l->data = (int64_t)(intptr_t)data; l->dataLen = len; l->pos = 0; l->framePos = 0;
        if (!l->open) { l->open = 1; fire_line_event(o, "OPEN"); }
        return 0;
      }
      jc_array *ar = (jc_array *)(intptr_t)a1;
      int32_t off = (int32_t)a2, len = (int32_t)a3;
      if (!ar || off < 0 || len < 0 || off + len > ar->length) { throw_cls("java/lang/IndexOutOfBoundsException", NULL); return 0; }
      l->format = a0; l->data = (int64_t)(intptr_t)GC_MALLOC((size_t)len + 1);
      if (len) memcpy((void *)(intptr_t)l->data, (uint8_t *)ar->data + off, (size_t)len);
      l->dataLen = len; l->pos = 0; l->framePos = 0;
      if (!l->open) { l->open = 1; fire_line_event(o, "OPEN"); }
      return 0;
    }
    case PS_Clip_getFrameLength: {
      snd_line *l = line_of(o); snd_fmt *f = fmt_of(l->format); int fs = f && f->frameSize > 0 ? f->frameSize : 1;
      return l->dataLen / fs;
    }
    case PS_Clip_getMicrosecondLength: {
      snd_line *l = line_of(o); snd_fmt *f = fmt_of(l->format); int fs = f && f->frameSize > 0 ? f->frameSize : 1;
      double rate = f && f->frameRate > 0 ? f->frameRate : 44100.0;
      return (int64_t)llround((double)(l->dataLen / fs) * 1000000.0 / rate);
    }
    case PS_Clip_setFramePosition: line_of(o)->framePos = (int32_t)a0; return 0;
    case PS_Clip_setMicrosecondPosition: {
      snd_line *l = line_of(o); snd_fmt *f = fmt_of(l->format); double rate = f && f->frameRate > 0 ? f->frameRate : 44100.0;
      l->framePos = (int32_t)llround((double)a0 * rate / 1000000.0); return 0;
    }
    case PS_Clip_setLoopPoints: {
      snd_line *l = line_of(o); (void)a0; (void)a1; l->loopStart = a0; l->loopEnd = a1; return 0;
    }
    case PS_Clip_loop: {
      snd_line *l = line_of(o); l->loopCount = (int32_t)a0;
      if (l->loopCount != 0) { l->running = 1; l->active = 1; fire_line_event(o, "START"); }
      return 0;
    }
    case PS_Mixer_getMixerInfo: {
      snd_line *l = line_of(o); return l->mixerInfo ? l->mixerInfo : default_mixer_info();
    }
    case PS_Mixer_getSourceLineInfo: return line_infos_source();
    case PS_Mixer_getTargetLineInfo: return line_infos_target();
    case PS_Mixer_isLineSupported: return line_info_check_supported(a0);
    case PS_Mixer_getLine: return mk_line_from_info(a0);
    case PS_Mixer_getMaxLines: return 1;
    case PS_Mixer_getSourceLines: return new_array_ref("[Ljavax/sound/sampled/Line;", 0);
    case PS_Mixer_getTargetLines: return new_array_ref("[Ljavax/sound/sampled/Line;", 0);
    case PS_Mixer_synchronize:
    case PS_Mixer_unsynchronize: return 0;
    case PS_Mixer_isSynchronizationSupported: return a0 != 0;

    /* Line.Info / DataLine.Info */
    case PS_snd_Line_Info_init: {
      snd_linfo *li = linfo_of(o); li->lineClass = a0; return 0;
    }
    case PS_snd_Line_Info_getLineClass: return linfo_of(o)->lineClass;
    case PS_snd_Line_Info_matches: return line_info_matches(o, a0);
    case PS_snd_Line_Info_toString: {
      int64_t c = linfo_of(o)->lineClass; char buf[128];
      snprintf(buf, sizeof buf, "Line.Info %s", c ? ((jc_class *)(intptr_t)c)->name : "?"); return S(buf);
    }
    case PS_snd_DataLine_Info_init: {
      snd_linfo *li = linfo_of(o); li->lineClass = a0; li->formats = a1; li->minBuf = (int32_t)a2; li->maxBuf = (int32_t)a3; return 0;
    }
    case PS_snd_DataLine_Info_init_2: {
      snd_linfo *li = linfo_of(o); li->lineClass = a0;
      int64_t arr = new_array_ref("[Ljavax/sound/sampled/AudioFormat;", 1); arr_set(arr, 0, a1);
      li->formats = arr; li->minBuf = (int32_t)a2; li->maxBuf = (int32_t)a2; return 0;
    }
    case PS_snd_DataLine_Info_init_3: {
      snd_linfo *li = linfo_of(o); li->lineClass = a0;
      int64_t arr = new_array_ref("[Ljavax/sound/sampled/AudioFormat;", 1); arr_set(arr, 0, a1);
      li->formats = arr; li->minBuf = 0; li->maxBuf = 0; return 0;
    }
    case PS_snd_DataLine_Info_getFormats: return linfo_of(o)->formats;
    case PS_snd_DataLine_Info_isFormatSupported: return format_supported_by_info(o, a0);
    case PS_snd_DataLine_Info_getMinBufferSize: return linfo_of(o)->minBuf;
    case PS_snd_DataLine_Info_getMaxBufferSize: return linfo_of(o)->maxBuf;
    case PS_DataLineInfo_matches: return line_info_matches(o, a0);
    case PS_DataLineInfo_toString: {
      int64_t c = linfo_of(o)->lineClass; char buf[128];
      snprintf(buf, sizeof buf, "DataLine.Info %s", c ? ((jc_class *)(intptr_t)c)->name : "?"); return S(buf);
    }
    case PS_snd_Mixer_Info_init: {
      snd_info *i = (snd_info *)state8(o, sizeof(snd_info));
      i->name = a0; i->vendor = a1; i->desc = a2; i->version = a3; return 0;
    }
    case PS_Info_getName: return info_of(o) ? info_of(o)->name : 0;
    case PS_Info_getVendor: return info_of(o) ? info_of(o)->vendor : 0;
    case PS_Info_getDescription: return info_of(o) ? info_of(o)->desc : 0;
    case PS_Info_getVersion: return info_of(o) ? info_of(o)->version : 0;
    case PS_Info_equals: {
      if (o == a0) return 1; if (!o || !a0) return 0;
      if (jc_class_of(o) != jc_class_of(a0)) return 0;
      snd_info *i = info_of(o), *j = info_of(a0); if (!i || !j) return 0;
      return seq(i->name, j->name) && seq(i->vendor, j->vendor) &&
             seq(i->desc, j->desc) && seq(i->version, j->version);
    }
    case PS_Info_hashCode: {
      snd_info *i = info_of(o); if (!i) return 0;
      char *u = i->name ? U(i->name) : (char *)""; int32_t h = 0;
      for (; *u; u++) h = h * 31 + (unsigned char)*u;
      return h;
    }
    case PS_Info_toString: {
      snd_info *i = info_of(o); if (!i || !i->name) return S("null");
      if (!i->vendor && !i->version) return i->name;
      char *n = U(i->name); char *v = i->version ? U(i->version) : (char *)"";
      char buf[256]; snprintf(buf, sizeof buf, "%s, version %s", n, v); return S(buf);
    }
    case PS_snd_LineEvent_init: {
      *(int64_t *)((char *)(intptr_t)o + 8) = a0;
      *(int64_t *)((char *)(intptr_t)o + 16) = a1;
      *(int64_t *)((char *)(intptr_t)o + 24) = a2; return 0;
    }
    case PS_snd_LineEvent_getLine: return *(int64_t *)((char *)(intptr_t)o + 8);
    case PS_snd_LineEvent_getType: return *(int64_t *)((char *)(intptr_t)o + 16);
    case PS_snd_LineEvent_getFramePosition: return *(int64_t *)((char *)(intptr_t)o + 24);
    case PS_snd_LineEvent_toString: return S("javax.sound.sampled.LineEvent");
    case PS_snd_LineEvent_Type_init: {
      snd_info *i = (snd_info *)state8(o, sizeof(snd_info)); i->name = a0; return 0;
    }
    case PS_snd_LineEvent_Type_equals: {
      if (o == a0) return 1; if (!a0 || strcmp(jc_class_of(a0)->name, "javax/sound/sampled/LineEvent$Type")) return 0;
      return seq(name_of_obj(o), name_of_obj(a0));
    }
    case PS_snd_LineEvent_Type_hashCode: return (int32_t)((intptr_t)o >> 3);
    case PS_snd_LineEvent_Type_toString: { int64_t s = name_of_obj(o); return s ? s : S(""); }
    case PS_snd_LineListener_update: return 0;

    /* controls */
    case PS_snd_Control_init: {
      snd_info *i = (snd_info *)state8(o, sizeof(snd_info)); i->name = a0; return 0;
    }
    case PS_snd_Control_getType: return info_of(o) ? info_of(o)->name : 0;
    case PS_Control_toString: {
      int64_t ty = info_of(o) ? info_of(o)->name : 0; int64_t s = name_of_obj(ty); return s ? s : S("Control");
    }
    case PS_ControlType_init:
    case PS_ControlType_init_ControlType:
    case PS_ControlType_init_BooleanControlType:
    case PS_ControlType_init_FloatControlType:
    case PS_ControlType_init_EnumControlType:
    case PS_ControlType_init_CompoundControlType: {
      snd_info *i = (snd_info *)state8(o, sizeof(snd_info)); i->name = a0; return 0;
    }
    case PS_snd_BooleanControl_init:
    case PS_BooleanControl_init2: {
      snd_info *i = (snd_info *)state8(o, 128); i->name = a0; i->vendor = 0; i->desc = 0; i->version = 0;
      *(int32_t *)((char *)i + 24) = (int32_t)a1; return 0;
    }
    case PS_snd_BooleanControl_setValue: {
      snd_info *i = (snd_info *)state8(o, 128); *(int32_t *)((char *)i + 24) = (int32_t)a0; return 0;
    }
    case PS_snd_BooleanControl_getValue: {
      snd_info *i = (snd_info *)state8(o, 128); return *(int32_t *)((char *)i + 24);
    }
    case PS_snd_BooleanControl_getStateLabel: return S((int32_t)a0 ? "true" : "false");
    case PS_snd_FloatControl_init:
    case PS_FloatControl_init2: {
      snd_info *i = (snd_info *)state8(o, 128); memset(i, 0, 128);
      i->name = a0;
      /* args: type,min,max,precision,updatePeriod,value,... */
      int64_t minb = a1, maxb = a2, preb = a3;
      int32_t upd = (int32_t)a4; int64_t valb = a5;
      *(int64_t *)((char *)i + 8) = minb;
      *(int64_t *)((char *)i + 16) = maxb;
      *(int64_t *)((char *)i + 24) = valb;
      *(int64_t *)((char *)i + 32) = preb;
      *(int32_t *)((char *)i + 40) = upd;
      if (op == PS_snd_FloatControl_init) {
        i->vendor = a6; i->desc = a7; i->version = a8;
        *(int64_t *)((char *)i + 56) = a9;
      } else {
        i->vendor = a6;
      }
      return 0;
    }
    case PS_snd_FloatControl_setValue: {
      snd_info *i = (snd_info *)state8(o, 128);
      float v = bits_f(a0), mn = bits_f(*(int64_t *)((char *)i + 8)), mx = bits_f(*(int64_t *)((char *)i + 16));
      if (v < mn) v = mn; if (v > mx) v = mx;
      *(int64_t *)((char *)i + 24) = f_bits(v); return 0;
    }
    case PS_snd_FloatControl_getValue: { snd_info *i = (snd_info *)state8(o, 128); return *(int64_t *)((char *)i + 24); }
    case PS_snd_FloatControl_getMaximum: { snd_info *i = (snd_info *)state8(o, 128); return *(int64_t *)((char *)i + 16); }
    case PS_snd_FloatControl_getMinimum: { snd_info *i = (snd_info *)state8(o, 128); return *(int64_t *)((char *)i + 8); }
    case PS_FloatControl_getUnits: { snd_info *i = (snd_info *)state8(o, 128); return i->vendor ? i->vendor : S(""); }
    case PS_snd_FloatControl_getMinLabel: { snd_info *i = (snd_info *)state8(o, 128); return i->desc ? i->desc : S(""); }
    case PS_snd_FloatControl_getMidLabel: { snd_info *i = (snd_info *)state8(o, 128); return i->version ? i->version : S(""); }
    case PS_snd_FloatControl_getMaxLabel: { snd_info *i = (snd_info *)state8(o, 128); return *(int64_t *)((char *)i + 56); }
    case PS_snd_FloatControl_getPrecision: { snd_info *i = (snd_info *)state8(o, 128); return *(int64_t *)((char *)i + 32); }
    case PS_snd_FloatControl_getUpdatePeriod: { snd_info *i = (snd_info *)state8(o, 128); return *(int32_t *)((char *)i + 40); }
    case PS_snd_FloatControl_shift: {
      snd_info *i = (snd_info *)state8(o, 128);
      float v = bits_f(*(int64_t *)((char *)i + 24));
      v += bits_f(a1) * (float)(int32_t)a2 + bits_f(a0);
      float mn = bits_f(*(int64_t *)((char *)i + 8)), mx = bits_f(*(int64_t *)((char *)i + 16));
      if (v < mn) v = mn; if (v > mx) v = mx;
      *(int64_t *)((char *)i + 24) = f_bits(v); return 0;
    }
    case PS_snd_EnumControl_init: {
      snd_info *i = (snd_info *)state8(o, 64); memset(i, 0, 64);
      i->name = a0; i->vendor = a1; i->desc = a2; i->version = 0; return 0;
    }
    case PS_snd_EnumControl_setValue: { snd_info *i = (snd_info *)state8(o, 64); i->desc = a0; return 0; }
    case PS_EnumControl_getValue: { snd_info *i = (snd_info *)state8(o, 64); return i->desc; }
    case PS_snd_EnumControl_getValues: { snd_info *i = (snd_info *)state8(o, 64); return i->vendor; }
    case PS_snd_CompoundControl_init: {
      snd_info *i = (snd_info *)state8(o, 64); memset(i, 0, 64);
      i->name = a0; i->vendor = a1; return 0;
    }
    case PS_snd_CompoundControl_getMemberControls: { snd_info *i = (snd_info *)state8(o, 64); return i->vendor; }

    /* MIDI messages */
    case PS_midi_MidiMessage_init: {
      int n = 0; unsigned char *d = byte_array_copy(a0, &n); msg_set(msg_of(o), d, n); return 0;
    }
    case PS_MidiMessage_setMessage: {
      int n = 0; unsigned char *d = byte_array_copy(a0, &n); if ((int32_t)a1 < n) n = (int32_t)a1; if (n < 0) n = 0;
      msg_set(msg_of(o), d, n); return 0;
    }
    case PS_MidiMessage_getMessage: {
      mid_msg *m = msg_of(o); return new_byte_array(m && m->len ? m->data : NULL, m ? m->len : 0);
    }
    case PS_MidiMessage_getStatus: {
      mid_msg *m = msg_of(o); return m && m->len > 0 ? (m->data[0] & 0xff) : 0;
    }
    case PS_MidiMessage_getLength: { mid_msg *m = msg_of(o); return m ? m->len : 0; }
    case PS_MidiMessage_clone: {
      int64_t n = new_obj(jc_class_of(o)->name); mid_msg *src = msg_of(o);
      msg_set(msg_of(n), src ? src->data : NULL, src ? src->len : 0); return n;
    }
    case PS_midi_ShortMessage_init: { mid_msg *m = msg_of(o); if (m) msg_set(m, NULL, 0); return 0; }
    case PS_midi_ShortMessage_init_2:
      short_set_status(o, (int)a0, 0, 0); return 0;
    case PS_ShortMessage_init2:
      short_set(o, (int)a0, 0, (int)a1, 0); return 0;
    case PS_ShortMessage_init3: short_set_status(o, (int)a0, (int)a1, (int)a2); return 0;
    case PS_ShortMessage_init4: short_set(o, (int)a0, (int)a1, (int)a2, (int)a3); return 0;
    case PS_ShortMessage_initBytes: {
      int n = 0; unsigned char *d = byte_array_copy(a0, &n); msg_set(msg_of(o), d, n); return 0;
    }
    case PS_ShortMessage_set1: short_set_status(o, (int)a0, 0, 0); return 0;
    case PS_ShortMessage_set2: short_set(o, (int)a0, 0, (int)a1, 0); return 0;
    case PS_ShortMessage_set3: short_set_status(o, (int)a0, (int)a1, (int)a2); return 0;
    case PS_ShortMessage_set4: short_set(o, (int)a0, (int)a1, (int)a2, (int)a3); return 0;
    case PS_midi_ShortMessage_getChannel: {
      mid_msg *m = msg_of(o); if (!m || !m->len) return 0;
      int st = m->data[0] & 0xff; return st >= 0xF0 ? 0 : (st & 0x0f);
    }
    case PS_midi_ShortMessage_getCommand: {
      mid_msg *m = msg_of(o); if (!m || !m->len) return 0;
      int st = m->data[0] & 0xff; return st >= 0xF0 ? st : (st & 0xf0);
    }
    case PS_midi_ShortMessage_getData1: { mid_msg *m = msg_of(o); return m && m->len > 1 ? m->data[1] : 0; }
    case PS_midi_ShortMessage_getData2: { mid_msg *m = msg_of(o); return m && m->len > 2 ? m->data[2] : 0; }
    case PS_midi_MetaMessage_init: { msg_set(msg_of(o), NULL, 0); return 0; }
    case PS_midi_MetaMessage_init_2:
    case PS_MetaMessage_set: {
      int len = (int)a2; unsigned char *d = byte_array_copy(a1, &len); if (len < 0) len = 0;
      int vl = len < 128 ? 1 : len < 16384 ? 2 : len < 2097152 ? 3 : 4;
      uint8_t *b = (uint8_t *)GC_MALLOC((size_t)2 + vl + (size_t)len);
      b[0] = 0xFF; b[1] = (uint8_t)a0; midi_vlq_write(b + 2, len);
      if (len) memcpy(b + 2 + vl, d, (size_t)len);
      msg_set(msg_of(o), b, 2 + vl + len); return 0;
    }
    case PS_MetaMessage_initBytes: {
      int n = 0; unsigned char *d = byte_array_copy(a0, &n); msg_set(msg_of(o), d, n); return 0;
    }
    case PS_midi_MetaMessage_getType: { mid_msg *m = msg_of(o); return m && m->len > 1 ? m->data[1] : 0; }
    case PS_MetaMessage_getData: {
      mid_msg *m = msg_of(o);
      if (!m || m->len < 3) return new_byte_array(NULL, 0);
      int used = 0; int len = midi_vlq_len(m->data + 2, m->len - 2, &used);
      int off = 2 + used; if (off > m->len) off = m->len;
      if (len > m->len - off) len = m->len - off;
      return new_byte_array(m->data + off, len);
    }
    case PS_midi_SysexMessage_init: { msg_set(msg_of(o), NULL, 0); return 0; }
    case PS_midi_SysexMessage_init_2: {
      int n = 0; unsigned char *d = byte_array_copy(a0, &n); if ((int32_t)a1 < n) n = (int32_t)a1; if (n < 0) n = 0;
      msg_set(msg_of(o), d, n); return 0;
    }
    case PS_Sysex_init3:
    case PS_Sysex_set3: {
      int len = (int)a2; unsigned char *d = byte_array_copy(a1, &len); if (len < 0) len = 0;
      uint8_t *b = (uint8_t *)GC_MALLOC((size_t)1 + (size_t)len);
      b[0] = (uint8_t)a0;
      if (len) memcpy(b + 1, d, (size_t)len);
      msg_set(msg_of(o), b, 1 + len); return 0;
    }
    case PS_Sysex_initBytes: {
      int n = 0; unsigned char *d = byte_array_copy(a0, &n); msg_set(msg_of(o), d, n); return 0;
    }
    case PS_Sysex_set2: {
      int n = 0; unsigned char *d = byte_array_copy(a0, &n); if ((int32_t)a1 < n) n = (int32_t)a1; if (n < 0) n = 0;
      msg_set(msg_of(o), d, n); return 0;
    }
    case PS_Sysex_getData: {
      mid_msg *m = msg_of(o); if (!m || !m->len) return new_byte_array(NULL, 0);
      if (m->data[0] == 0xF0 || m->data[0] == 0xF7)
        return new_byte_array(m->len > 1 ? m->data + 1 : NULL, m->len - 1);
      return new_byte_array(m->data, m->len);
    }

    /* events, tracks, sequences, file formats */
    case PS_midi_MidiEvent_init: {
      *(int64_t *)((char *)(intptr_t)o + 8) = a0;
      *(int64_t *)((char *)(intptr_t)o + 16) = a1; return 0;
    }
    case PS_midi_MidiEvent_getMessage: return *(int64_t *)((char *)(intptr_t)o + 8);
    case PS_midi_MidiEvent_setTick: *(int64_t *)((char *)(intptr_t)o + 16) = a0; return 0;
    case PS_midi_MidiEvent_getTick: return *(int64_t *)((char *)(intptr_t)o + 16);
    case PS_midi_Track_add: return track_add_event(o, a0);
    case PS_midi_Track_remove: return track_remove_event(o, a0);
    case PS_midi_Track_get: {
      mid_track *t = track_of(o); int32_t i = (int32_t)a0;
      if (!t || i < 0 || i >= t->n) { throw_cls("java/lang/ArrayIndexOutOfBoundsException", NULL); return 0; }
      return t->events[i];
    }
    case PS_midi_Track_size: { mid_track *t = track_of(o); return t ? t->n : 0; }
    case PS_midi_Track_ticks: return track_ticks(o);
    case PS_midi_Sequence_init:
    case PS_midi_Sequence_init_2: {
      float div = bits_f(a0); int res = (int)a1; int nt = op == PS_midi_Sequence_init_2 ? (int)a2 : 0;
      if (!division_supported(div) || res <= 0) { throw_cls("javax/sound/midi/InvalidMidiDataException", "Invalid division type or resolution"); return 0; }
      mid_seq *s = (mid_seq *)state8(o, sizeof(mid_seq)); memset(s, 0, sizeof(mid_seq));
      s->division = div; s->resolution = res;
      for (int i = 0; i < nt; i++) seq_add_track(s, new_track());
      return 0;
    }
    case PS_midi_Sequence_getDivisionType: return f_bits(seq_of(o)->division);
    case PS_midi_Sequence_getResolution: return seq_of(o)->resolution;
    case PS_midi_Sequence_createTrack: {
      int64_t t = new_track(); seq_add_track(seq_of(o), t); return t;
    }
    case PS_midi_Sequence_deleteTrack: {
      mid_seq *s = seq_of(o);
      for (int32_t i = 0; i < s->n; i++) if (s->tracks[i] == a0) {
        for (int32_t j = i + 1; j < s->n; j++) s->tracks[j-1] = s->tracks[j];
        s->n--; return 1;
      }
      return 0;
    }
    case PS_midi_Sequence_getTracks: {
      mid_seq *s = seq_of(o); int64_t arr = new_array_ref("[Ljavax/sound/midi/Track;", s->n);
      for (int32_t i = 0; i < s->n; i++) arr_set(arr, i, s->tracks[i]);
      return arr;
    }
    case PS_midi_Sequence_getMicrosecondLength: return seq_micro_length(o);
    case PS_midi_Sequence_getTickLength: return seq_tick_length(o);
    case PS_midi_Sequence_getPatchList: return new_array_ref("[Ljavax/sound/midi/Patch;", 0);
    case PS_midi_MidiFileFormat_init:
    case PS_MFF_initMap: {
      mid_ff *f = (mid_ff *)state8(o, sizeof(mid_ff));
      f->type = (int32_t)a0; f->division = bits_f(a1); f->resolution = (int32_t)a2;
      f->byteLength = (int32_t)a3; f->micros = a4;
      f->props = (op == PS_MFF_initMap && a5) ? a5 : new_map(); return 0;
    }
    case PS_midi_MidiFileFormat_getType: return mff_of(o)->type;
    case PS_midi_MidiFileFormat_getDivisionType: return f_bits(mff_of(o)->division);
    case PS_midi_MidiFileFormat_getResolution: return mff_of(o)->resolution;
    case PS_midi_MidiFileFormat_getByteLength: return mff_of(o)->byteLength;
    case PS_midi_MidiFileFormat_getMicrosecondLength: return mff_of(o)->micros;
    case PS_MFF_properties: return mff_of(o)->props ? mff_of(o)->props : new_map();
    case PS_MFF_getProperty: { int64_t m = mff_of(o)->props; return m ? jc_map_get(m, a0) : 0; }

    /* MidiSystem */
    case PS_midi_MidiSystem_getMidiDeviceInfo: {
      int64_t arr = new_array_ref("[Ljavax/sound/midi/MidiDevice$Info;", 2);
      arr_set(arr, 0, default_midi_info(1)); arr_set(arr, 1, default_midi_info(2)); return arr;
    }
    case PS_midi_MidiSystem_getMidiDevice: {
      const char *n = cname_of_obj(a0);
      if (strstr(n, "Sequencer")) return mk_midi_dev(1, a0);
      if (strstr(n, "Synthesizer")) return mk_midi_dev(2, a0);
      return mk_midi_dev(3, a0);
    }
    case PS_midi_MidiSystem_getReceiver: return mk_receiver(0);
    case PS_midi_MidiSystem_getTransmitter: return mk_transmitter(0);
    case PS_midi_MidiSystem_getSynthesizer: return mk_midi_dev(2, default_midi_info(2));
    case PS_midi_MidiSystem_getSequencer:
    case PS_midi_MidiSystem_getSequencer_2: return mk_midi_dev(1, default_midi_info(1));
    case PS_midi_MidiSystem_getSoundbank:
    case PS_midi_MidiSystem_getSoundbank_2:
    case PS_midi_MidiSystem_getSoundbank_3: return mk_soundbank("JC Soundbank");
    case PS_midi_MidiSystem_getMidiFileFormat:
    case PS_midi_MidiSystem_getMidiFileFormat_2:
    case PS_midi_MidiSystem_getMidiFileFormat_3: {
      int32_t kind = op == PS_midi_MidiSystem_getMidiFileFormat ? 0 : (op == PS_midi_MidiSystem_getMidiFileFormat_2 ? 1 : 2);
      uint8_t *data = NULL; int len = 0; midi_load_bytes(kind, a0, &data, &len);
      int64_t ff = 0; parse_sequence_bytes(data, len, &ff); return ff;
    }
    case PS_midi_MidiSystem_getSequence:
    case PS_midi_MidiSystem_getSequence_2:
    case PS_midi_MidiSystem_getSequence_3: {
      int32_t kind = op == PS_midi_MidiSystem_getSequence ? 0 : (op == PS_midi_MidiSystem_getSequence_2 ? 1 : 2);
      uint8_t *data = NULL; int len = 0; midi_load_bytes(kind, a0, &data, &len);
      return parse_sequence_bytes(data, len, NULL);
    }
    case PS_midi_MidiSystem_getMidiFileTypes:
    case PS_midi_MidiSystem_getMidiFileTypes_2: {
      int64_t arr = (int64_t)(intptr_t)jc_newarray(jc_class_for_name("[I"), 2, 4);
      int32_t *ip = (int32_t *)((jc_array *)(intptr_t)arr)->data;
      ip[0] = 0; ip[1] = 1; return arr;
    }
    case PS_midi_MidiSystem_isFileTypeSupported:
    case PS_midi_MidiSystem_isFileTypeSupported_2: return ((int32_t)a0 == 0 || (int32_t)a0 == 1) ? 1 : 0;
    case PS_midi_MidiSystem_write:
    case PS_midi_MidiSystem_write_2: {
      int32_t kind = op == PS_midi_MidiSystem_write ? 0 : 1;
      const uint8_t *data = NULL; int len = 0;
      write_sequence_bytes(a0, (int)a1, &data, &len);
      return midi_write_bytes(kind, a2, data, len);
    }
    case PS_midi_MidiDevice_Info_init: {
      snd_info *i = (snd_info *)state8(o, sizeof(snd_info));
      i->name = a0; i->vendor = a1; i->desc = a2; i->version = a3; return 0;
    }

    /* MidiDevice / Sequencer / Synthesizer */
    case PS_MidiDevice_getDeviceInfo: return dev_of(o)->info;
    case PS_MidiDevice_open0: { mid_dev *d = dev_of(o); d->open = 1; return 0; }
    case PS_MidiDevice_close: { mid_dev *d = dev_of(o); d->open = 0; d->running = 0; return 0; }
    case PS_MidiDevice_isOpen: return dev_of(o)->open;
    case PS_MidiDevice_getMicrosecondPosition: return dev_of(o)->microPos;
    case PS_MidiDevice_getMaxReceivers: return dev_of(o)->maxReceivers;
    case PS_MidiDevice_getMaxTransmitters: return dev_of(o)->maxTransmitters;
    case PS_MidiDevice_getReceiver: return dev_receiver(o);
    case PS_MidiDevice_getReceivers: {
      mid_dev *d = dev_of(o); if (!d->receivers) d->receivers = new_list(); return d->receivers;
    }
    case PS_MidiDevice_getTransmitter: return dev_transmitter(o);
    case PS_MidiDevice_getTransmitters: {
      mid_dev *d = dev_of(o); if (!d->transmitters) d->transmitters = new_list(); return d->transmitters;
    }
    case PS_Sequencer_setSequence: { mid_dev *d = dev_of(o); d->seq = a0; return 0; }
    case PS_Sequencer_setSequenceStream: {
      mid_dev *d = dev_of(o); uint8_t *data = NULL; int len = 0;
      midi_load_bytes(0, a0, &data, &len);
      int64_t seq = parse_sequence_bytes(data, len, NULL); if (seq) d->seq = seq; return 0;
    }
    case PS_Sequencer_getSequence: return dev_of(o)->seq;
    case PS_Sequencer_start: {
      mid_dev *d = dev_of(o); d->running = 1; if (d->seq) synth_fire_events(o, d->seq); return 0;
    }
    case PS_Sequencer_stop: dev_of(o)->running = 0; return 0;
    case PS_Sequencer_isRunning: return dev_of(o)->running;
    case PS_Sequencer_startRecording: dev_of(o)->recording = 1; return 0;
    case PS_Sequencer_stopRecording: dev_of(o)->recording = 0; return 0;
    case PS_Sequencer_isRecording: return dev_of(o)->recording;
    case PS_Sequencer_recordEnable:
    case PS_Sequencer_recordDisable: return 0;
    case PS_Sequencer_getTempoInBPM: return f_bits(dev_of(o)->bpm);
    case PS_Sequencer_setTempoInBPM: {
      mid_dev *d = dev_of(o); d->bpm = bits_f(a0); if (d->bpm > 0) d->mpq = 60000000.0f / d->bpm; return 0;
    }
    case PS_Sequencer_getTempoInMPQ: return f_bits(dev_of(o)->mpq);
    case PS_Sequencer_setTempoInMPQ: {
      mid_dev *d = dev_of(o); d->mpq = bits_f(a0); if (d->mpq > 0) d->bpm = 60000000.0f / d->mpq; return 0;
    }
    case PS_Sequencer_setTempoFactor: { float f = bits_f(a0); dev_of(o)->tempoFactor = f > 0 ? f : 1.0f; return 0; }
    case PS_Sequencer_getTempoFactor: return f_bits(dev_of(o)->tempoFactor);
    case PS_Sequencer_getTickLength: { int64_t s = dev_of(o)->seq; return s ? seq_tick_length(s) : 0; }
    case PS_Sequencer_getTickPosition: return dev_of(o)->tickPos;
    case PS_Sequencer_setTickPosition: {
      mid_dev *d = dev_of(o); d->tickPos = a0;
      if (d->seq) {
        int64_t tl = seq_tick_length(d->seq), ml = seq_micro_length(d->seq);
        if (tl > 0) d->microPos = ml * a0 / tl;
      }
      return 0;
    }
    case PS_Sequencer_getMicrosecondLength: { int64_t s = dev_of(o)->seq; return s ? seq_micro_length(s) : 0; }
    case PS_Sequencer_getMicrosecondPosition2: return dev_of(o)->microPos;
    case PS_Sequencer_setMicrosecondPosition: {
      mid_dev *d = dev_of(o); d->microPos = a0;
      if (d->seq) {
        int64_t tl = seq_tick_length(d->seq), ml = seq_micro_length(d->seq);
        if (ml > 0) d->tickPos = tl * a0 / ml;
      }
      return 0;
    }
    case PS_Sequencer_setMasterSyncMode: dev_of(o)->masterSync = a0; return 0;
    case PS_Sequencer_getMasterSyncMode: return dev_of(o)->masterSync;
    case PS_Sequencer_getMasterSyncModes: return sync_modes_array();
    case PS_Sequencer_setSlaveSyncMode: dev_of(o)->slaveSync = a0; return 0;
    case PS_Sequencer_getSlaveSyncMode: return dev_of(o)->slaveSync;
    case PS_Sequencer_getSlaveSyncModes: return sync_modes_array();
    case PS_Sequencer_setTrackMute: { int i = (int)a0; if (i >= 0 && i < 64) dev_of(o)->mute[i] = (int)a1; return 0; }
    case PS_Sequencer_getTrackMute: { int i = (int)a0; return (i >= 0 && i < 64) ? dev_of(o)->mute[i] : 0; }
    case PS_Sequencer_setTrackSolo: { int i = (int)a0; if (i >= 0 && i < 64) dev_of(o)->solo[i] = (int)a1; return 0; }
    case PS_Sequencer_getTrackSolo: { int i = (int)a0; return (i >= 0 && i < 64) ? dev_of(o)->solo[i] : 0; }
    case PS_Sequencer_addMeta: { mid_dev *d = dev_of(o); if (!d->metaListeners) d->metaListeners = new_list(); list_add(d->metaListeners, a0); return 1; }
    case PS_Sequencer_removeMeta: { mid_dev *d = dev_of(o); if (d->metaListeners) list_remove(d->metaListeners, a0); return 0; }
    case PS_Sequencer_addController:
    case PS_Sequencer_removeController: {
      mid_dev *d = dev_of(o); if (!d->ctrlListeners) d->ctrlListeners = new_list();
      if (op == PS_Sequencer_addController) list_add(d->ctrlListeners, a0);
      else list_remove(d->ctrlListeners, a0);
      if (a1) return a1;
      int64_t arr = (int64_t)(intptr_t)jc_newarray(jc_class_for_name("[I"), 128, 4);
      int32_t *ip = (int32_t *)((jc_array *)(intptr_t)arr)->data;
      for (int i = 0; i < 128; i++) ip[i] = i;
      return arr;
    }
    case PS_Sequencer_setLoopStart: dev_of(o)->loopStart = a0; return 0;
    case PS_Sequencer_getLoopStart: return dev_of(o)->loopStart;
    case PS_Sequencer_setLoopEnd: dev_of(o)->loopEnd = a0; return 0;
    case PS_Sequencer_getLoopEnd: return dev_of(o)->loopEnd;
    case PS_Sequencer_setLoopCount: dev_of(o)->loopCount = (int32_t)a0; return 0;
    case PS_Sequencer_getLoopCount: return dev_of(o)->loopCount;

    case PS_Synthesizer_getMaxPolyphony: return 64;
    case PS_Synthesizer_getLatency: return 0;
    case PS_Synthesizer_getChannels: return synth_default_channels(o);
    case PS_Synthesizer_getVoiceStatus: {
      int64_t arr = new_array_ref("[Ljavax/sound/midi/VoiceStatus;", 128);
      for (int i = 0; i < 128; i++) arr_set(arr, i, new_obj("javax/sound/midi/VoiceStatus"));
      return arr;
    }
    case PS_Synthesizer_isSoundbankSupported: return a0 != 0;
    case PS_Synthesizer_loadInstrument: {
      mid_dev *d = dev_of(o); if (!a0) return 0;
      if (!d->loaded) d->loaded = new_list();
      if (jc_list_contains(d->loaded, a0) == 0) list_add(d->loaded, a0);
      return 1;
    }
    case PS_Synthesizer_unloadInstrument: {
      mid_dev *d = dev_of(o); if (d->loaded) list_remove(d->loaded, a0); return 0;
    }
    case PS_Synthesizer_remapInstrument: return a0 != 0 && a1 != 0;
    case PS_Synthesizer_getDefaultSoundbank: {
      mid_dev *d = dev_of(o); if (!d->defaultBank) d->defaultBank = mk_soundbank("JC Default Soundbank"); return d->defaultBank;
    }
    case PS_Synthesizer_getAvailableInstruments: return new_array_ref("[Ljavax/sound/midi/Instrument;", 0);
    case PS_Synthesizer_getLoadedInstruments: {
      mid_dev *d = dev_of(o); int32_t n = d->loaded ? list_size(d->loaded) : 0;
      int64_t arr = new_array_ref("[Ljavax/sound/midi/Instrument;", n);
      for (int32_t i = 0; i < n; i++) arr_set(arr, i, list_get(d->loaded, i));
      return arr;
    }
    case PS_Synthesizer_loadAllInstruments: return a0 != 0;
    case PS_Synthesizer_unloadAllInstruments: return 0;
    case PS_Synthesizer_loadInstruments: return a0 != 0;
    case PS_Synthesizer_unloadInstruments: return 0;

    /* receiver/transmitter */
    case PS_Receiver_send: {
      snd_info *i = (snd_info *)state8(o, sizeof(snd_info));
      i->vendor = a0; i->version = a1; return 0;
    }
    case PS_Receiver_close: return 0;
    case PS_MidiDeviceReceiver_getMidiDevice: { snd_info *i = info_of(o); return i ? i->name : 0; }
    case PS_Transmitter_setReceiver: { snd_info *i = (snd_info *)state8(o, sizeof(snd_info)); i->vendor = a0; return 0; }
    case PS_Transmitter_getReceiver: { snd_info *i = info_of(o); return i ? i->vendor : 0; }
    case PS_Transmitter_close: return 0;
    case PS_MidiDeviceTransmitter_getMidiDevice: { snd_info *i = info_of(o); return i ? i->name : 0; }
    case PS_midi_Sequencer_SyncMode_init: {
      snd_info *i = (snd_info *)state8(o, sizeof(snd_info)); i->name = a0; return 0;
    }

    /* MidiChannel */
    case PS_MidiChannel_noteOn: { mid_chan *c = chan_of(o); int note = (int)a0, vel = (int)a1; if (c && note >= 0 && note < 128) c->noteVel[note] = vel; return 0; }
    case PS_MidiChannel_noteOff:
    case PS_MidiChannel_noteOff1: { mid_chan *c = chan_of(o); int note = (int)a0; if (c && note >= 0 && note < 128) c->noteVel[note] = 0; return 0; }
    case PS_MidiChannel_setPolyPressure: { mid_chan *c = chan_of(o); int note = (int)a0; if (c && note >= 0 && note < 128) c->polyPressure[note] = (int)a1; return 0; }
    case PS_MidiChannel_getPolyPressure: { mid_chan *c = chan_of(o); int note = (int)a0; return (c && note >= 0 && note < 128) ? c->polyPressure[note] : 0; }
    case PS_MidiChannel_setChannelPressure: { mid_chan *c = chan_of(o); if (c) c->channelPressure = (int)a0; return 0; }
    case PS_MidiChannel_getChannelPressure: { mid_chan *c = chan_of(o); return c ? c->channelPressure : 0; }
    case PS_MidiChannel_controlChange: { mid_chan *c = chan_of(o); int cc = (int)a0; if (c && cc >= 0 && cc < 128) c->controllers[cc] = (int)a1; return 0; }
    case PS_MidiChannel_getController: { mid_chan *c = chan_of(o); int cc = (int)a0; return (c && cc >= 0 && cc < 128) ? c->controllers[cc] : 0; }
    case PS_MidiChannel_pc1: { mid_chan *c = chan_of(o); if (c) c->program = (int)a0; return 0; }
    case PS_MidiChannel_pc2: { mid_chan *c = chan_of(o); if (c) c->program = (int)a1; return 0; }
    case PS_MidiChannel_getProgram: { mid_chan *c = chan_of(o); return c ? c->program : 0; }
    case PS_MidiChannel_setPitchBend: { mid_chan *c = chan_of(o); if (c) c->pitchBend = (int)a0; return 0; }
    case PS_MidiChannel_getPitchBend: { mid_chan *c = chan_of(o); return c ? c->pitchBend : 0; }
    case PS_MidiChannel_resetAllControllers: {
      mid_chan *c = chan_of(o); if (c) { memset(c->controllers, 0, sizeof c->controllers); c->channelPressure = 0; c->pitchBend = 0; } return 0;
    }
    case PS_MidiChannel_allNotesOff:
    case PS_MidiChannel_allSoundOff: {
      mid_chan *c = chan_of(o); if (c) memset(c->noteVel, 0, sizeof c->noteVel); return 0;
    }
    case PS_MidiChannel_localControl: { mid_chan *c = chan_of(o); int32_t old = c ? c->local : 0; if (c) c->local = (int32_t)a0; return old; }
    case PS_MidiChannel_setMono: { mid_chan *c = chan_of(o); if (c) c->mono = (int32_t)a0; return 0; }
    case PS_MidiChannel_getMono: { mid_chan *c = chan_of(o); return c ? c->mono : 0; }
    case PS_MidiChannel_setOmni: { mid_chan *c = chan_of(o); if (c) c->omni = (int32_t)a0; return 0; }
    case PS_MidiChannel_getOmni: { mid_chan *c = chan_of(o); return c ? c->omni : 0; }
    case PS_MidiChannel_setMute: { mid_chan *c = chan_of(o); if (c) c->mute = (int32_t)a0; return 0; }
    case PS_MidiChannel_getMute: { mid_chan *c = chan_of(o); return c ? c->mute : 0; }
    case PS_MidiChannel_setSolo: { mid_chan *c = chan_of(o); if (c) c->solo = (int32_t)a0; return 0; }
    case PS_MidiChannel_getSolo: { mid_chan *c = chan_of(o); return c ? c->solo : 0; }

    /* Soundbank / Instrument / Patch */
    case PS_SB_getName: { snd_info *i = info_of(o); return i ? i->name : 0; }
    case PS_SB_getVersion: { snd_info *i = info_of(o); return i ? i->version : 0; }
    case PS_SB_getVendor: { snd_info *i = info_of(o); return i ? i->vendor : 0; }
    case PS_SB_getDescription: { snd_info *i = info_of(o); return i ? i->desc : 0; }
    case PS_SB_getResources: return new_array_ref("[Ljavax/sound/midi/SoundbankResource;", 0);
    case PS_SB_getInstruments: return new_array_ref("[Ljavax/sound/midi/Instrument;", 0);
    case PS_SB_getInstrument: return 0;
    case PS_midi_Patch_init: {
      int64_t *st = (int64_t *)state8(o, 16); st[0] = (int32_t)a0; st[1] = (int32_t)a1; return 0;
    }
    case PS_midi_Patch_getBank: { int64_t *st = (int64_t *)state8(o, 16); return (int32_t)st[0]; }
    case PS_midi_Patch_getProgram: { int64_t *st = (int64_t *)state8(o, 16); return (int32_t)st[1]; }
    case PS_midi_SoundbankResource_init: {
      snd_info *i = (snd_info *)state8(o, 40);
      i->vendor = a0; i->name = a1; i->desc = a2; i->version = 0; return 0;
    }
    case PS_midi_SoundbankResource_getSoundbank: { snd_info *i = info_of(o); return i ? i->vendor : 0; }
    case PS_SBR_getName: { snd_info *i = info_of(o); return i ? i->name : 0; }
    case PS_midi_SoundbankResource_getDataClass: { snd_info *i = info_of(o); return i ? i->desc : 0; }
    case PS_SBR_getData: return 0;
    case PS_midi_Instrument_init: {
      snd_info *i = (snd_info *)state8(o, 40);
      i->vendor = a0; i->name = a2; i->desc = a3; i->version = 0;
      *(int64_t *)((char *)i + 32) = a1; return 0;
    }
    case PS_midi_Instrument_getPatch: {
      snd_info *i = (snd_info *)state8(o, 40); return *(int64_t *)((char *)i + 32);
    }
    case PS_midi_MetaEventListener_meta:
    case PS_midi_ControllerEventListener_controlChange: return 0;
    default: return 0;
  }
}

/* X.509 certificates, X500Principal and CertificateFactory. */
#include "jc_crypto_internal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>

typedef struct {
  uint8_t *der; size_t der_len;
  const uint8_t *tbs; size_t tbs_len;
  int version;
  uint8_t *serial; size_t serial_len;
  uint8_t *sig_oid; size_t sig_oid_len;
  uint8_t *sig; size_t sig_len;
  uint8_t *issuer_der; size_t issuer_len;
  uint8_t *subject_der; size_t subject_len;
  uint8_t *spki; size_t spki_len;
  int64_t not_before, not_after;
  int is_ca, path_len, has_basic_constraints, has_path_len;
  uint8_t *key_usage; size_t key_usage_len;
  uint8_t *san; size_t san_len;
  uint8_t *eku; size_t eku_len;
  uint8_t *ski; size_t ski_len;
  JcKey *pubkey;
} JcCert;
static JcCert *cert_of(int64_t o) { if (!o) jc_throw_null(); JcCert *c = *(JcCert **)((char *)(intptr_t)o + 8); if (!c) jc_throw_null(); return c; }

static int64_t days_from_civil(int y, unsigned m, unsigned d) {
  y -= m <= 2; const int era = (y >= 0 ? y : y - 399) / 400;
  const unsigned yoe = (unsigned)(y - era * 400);
  const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return (int64_t)era * 146097 + (int64_t)doe - 719468;
}
static int parse_time(const uint8_t *v, size_t n, int64_t *ms) {
  char buf[32]; if (n >= sizeof buf) return 0; memcpy(buf, v, n); buf[n] = 0;
  int y = 0, mo = 0, d = 0, h = 0, mi = 0, s = 0;
  if (n == 13 && buf[n - 1] == 'Z') {
    if (sscanf(buf, "%2d%2d%2d%2d%2d%2dZ", &y, &mo, &d, &h, &mi, &s) != 6) return 0;
    y += y >= 50 ? 1900 : 2000;
  } else if (n == 15 && buf[n - 1] == 'Z') {
    if (sscanf(buf, "%4d%2d%2d%2d%2d%2dZ", &y, &mo, &d, &h, &mi, &s) != 6) return 0;
  } else if (sscanf(buf, "%4d%2d%2d%2d%2d%2dZ", &y, &mo, &d, &h, &mi, &s) != 6) return 0;
  if (mo < 1 || mo > 12 || d < 1 || d > 31) return 0;
  int64_t days = days_from_civil(y, (unsigned)mo, (unsigned)d);
  *ms = ((days * 24 + h) * 60 + mi) * 60 * 1000LL + (int64_t)s * 1000LL; return 1;
}

typedef struct { const char *oid; const char *name; } DnName;
static const DnName DN_NAMES[] = {
  {"\x55\x04\x03", "CN"}, {"\x55\x04\x06", "C"}, {"\x55\x04\x07", "L"}, {"\x55\x04\x08", "ST"},
  {"\x55\x04\x0A", "O"}, {"\x55\x04\x0B", "OU"}, {"\x55\x04\x05", "SERIALNUMBER"},
  {"\x2A\x86\x48\x86\xF7\x0D\x01\x09\x01", "EMAILADDRESS"},
  {"\x09\x92\x26\x89\x93\xF2\x2C\x64\x01\x19", "DC"}, {"\x09\x92\x26\x89\x93\xF2\x2C\x64\x01\x01", "UID"},
  {"\x55\x04\x09", "STREET"}, {"\x55\x04\x04", "SURNAME"}, {"\x55\x04\x2A", "GIVENNAME"}, {"\x55\x04\x0C", "TITLE"},
};
static const char *dn_name(const uint8_t *oid, size_t n) {
  for (size_t i = 0; i < sizeof DN_NAMES / sizeof DN_NAMES[0]; i++)
    if (strlen(DN_NAMES[i].oid) == n && memcmp(DN_NAMES[i].oid, oid, n) == 0) return DN_NAMES[i].name;
  return NULL;
}
static void utf8_append_byte(JcBuf *b, uint32_t c) {
  if (c < 0x80) jc_buf_byte(b, (uint8_t)c);
  else if (c < 0x800) { jc_buf_byte(b, (uint8_t)(0xC0 | (c >> 6))); jc_buf_byte(b, (uint8_t)(0x80 | (c & 0x3F))); }
  else if (c < 0x10000) {
    jc_buf_byte(b, (uint8_t)(0xE0 | (c >> 12))); jc_buf_byte(b, (uint8_t)(0x80 | ((c >> 6) & 0x3F)));
    jc_buf_byte(b, (uint8_t)(0x80 | (c & 0x3F)));
  } else {
    jc_buf_byte(b, (uint8_t)(0xF0 | (c >> 18))); jc_buf_byte(b, (uint8_t)(0x80 | ((c >> 12) & 0x3F)));
    jc_buf_byte(b, (uint8_t)(0x80 | ((c >> 6) & 0x3F))); jc_buf_byte(b, (uint8_t)(0x80 | (c & 0x3F)));
  }
}
static void dn_append_value(JcBuf *b, int tag, const uint8_t *v, size_t n) {
  if (tag == 0x1e) {
    for (size_t i = 0; i + 1 < n; i += 2) {
      uint32_t c = ((uint32_t)v[i] << 8) | v[i + 1];
      if (c >= 0xD800 && c <= 0xDBFF && i + 3 < n) {
        uint32_t lo = ((uint32_t)v[i + 2] << 8) | v[i + 3];
        if (lo >= 0xDC00 && lo <= 0xDFFF) { c = 0x10000 + ((c - 0xD800) << 10) + (lo - 0xDC00); i += 2; }
      }
      utf8_append_byte(b, c);
    }
  } else if (tag == 0x1c) {
    for (size_t i = 0; i + 3 < n; i += 4) {
      uint32_t c = ((uint32_t)v[i] << 24) | ((uint32_t)v[i+1] << 16) | ((uint32_t)v[i+2] << 8) | v[i+3];
      utf8_append_byte(b, c);
    }
  } else {
    for (size_t i = 0; i < n; i++) {
      uint8_t c = v[i];
      if (c == ',' || c == '+' || c == '"' || c == '\\' || c == '<' || c == '>' || c == ';' || c == '=' || c == '#') jc_buf_byte(b, '\\');
      if (c < 0x20) { char h[8]; snprintf(h, sizeof h, "\\%02X", c); jc_buf_put(b, h, 3); }
      else jc_buf_byte(b, c);
    }
  }
}
static char *dn_to_string(const uint8_t *der, size_t len) {
  char **parts = NULL; int count = 0, cap = 0;
  size_t off = 0; const uint8_t *seq; size_t seqlen;
  if (!jc_der_expect(der, len, &off, 0x30, &seq, &seqlen)) { char *r = (char *)GC_MALLOC(1); r[0] = 0; return r; }
  size_t p = 0;
  while (p < seqlen) {
    const uint8_t *set; size_t setlen;
    if (!jc_der_expect(seq, seqlen, &p, 0x31, &set, &setlen)) break;
    size_t sp = 0;
    while (sp < setlen) {
      const uint8_t *atv; size_t atvlen;
      if (!jc_der_expect(set, setlen, &sp, 0x30, &atv, &atvlen)) break;
      size_t ap = 0; const uint8_t *oid; size_t oidlen; int vtag; const uint8_t *val; size_t vlen;
      if (!jc_der_expect(atv, atvlen, &ap, 0x06, &oid, &oidlen)) break;
      if (!jc_der_read(atv, atvlen, &ap, &vtag, &val, &vlen)) break;
      const char *nm = dn_name(oid, oidlen); JcBuf b = {0};
      if (nm) jc_buf_put(&b, nm, strlen(nm));
      else { char tmp[16]; snprintf(tmp, sizeof tmp, "OID.%u", (unsigned)oid[0]); jc_buf_put(&b, tmp, strlen(tmp)); }
      jc_buf_byte(&b, '='); dn_append_value(&b, vtag, val, vlen);
      char *s = (char *)GC_MALLOC(b.len + 1); if (b.len) memcpy(s, b.data, b.len); s[b.len] = 0;
      if (count == cap) {
        cap = cap ? cap * 2 : 8;
        char **np = (char **)GC_MALLOC(sizeof(char *) * (size_t)cap);
        if (count) memcpy(np, parts, sizeof(char *) * (size_t)count);
        parts = np;
      }
      parts[count++] = s;
    }
  }
  JcBuf out = {0};
  for (int i = count - 1; i >= 0; i--) { if (i != count - 1) jc_buf_byte(&out, ','); jc_buf_put(&out, parts[i], strlen(parts[i])); }
  char *r = (char *)GC_MALLOC(out.len + 1); if (out.len) memcpy(r, out.data, out.len); r[out.len] = 0; return r;
}

typedef struct { uint8_t *der; size_t len; char *name; } JcX500;
static JcX500 *x500_of(int64_t o) { if (!o) jc_throw_null(); JcX500 *x = *(JcX500 **)((char *)(intptr_t)o + 8); if (!x) jc_throw_null(); return x; }
int64_t jc_x500_from_der(const uint8_t *der, size_t len) {
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("javax/security/auth/x500/X500Principal"));
  JcX500 *x = (JcX500 *)GC_MALLOC(sizeof(JcX500));
  x->der = (uint8_t *)GC_MALLOC(len ? len : 1); memcpy(x->der, der, len); x->len = len; x->name = dn_to_string(der, len);
  *(JcX500 **)((char *)o + 8) = x; return (int64_t)(intptr_t)o;
}
static const uint8_t *dn_oid_for(const char *key, size_t *olen) {
  for (size_t i = 0; i < sizeof DN_NAMES / sizeof DN_NAMES[0]; i++)
    if (strcasecmp(DN_NAMES[i].name, key) == 0) { *olen = strlen(DN_NAMES[i].oid); return (const uint8_t *)DN_NAMES[i].oid; }
  return NULL;
}
int64_t jc_x500_from_string(const char *dn) {
  char keys[32][32]; char *vals[32]; int n = 0; const char *p = dn;
  while (*p && n < 32) {
    while (*p == ' ' || *p == ',') p++;
    if (!*p) break;
    const char *eq = strchr(p, '='); if (!eq) break;
    size_t kl = 0; for (const char *q = p; q < eq && kl < 31; q++) keys[n][kl++] = *q;
    keys[n][kl] = 0;
    const char *vs = eq + 1, *ve = vs;
    while (*ve) { if (*ve == '\\' && ve[1]) ve += 2; else if (*ve == ',') break; else ve++; }
    size_t vl = (size_t)(ve - vs); char *val = (char *)GC_MALLOC(vl + 1); size_t o = 0;
    for (const char *q = vs; q < ve; q++) { if (*q == '\\' && q + 1 < ve) q++; val[o++] = *q; }
    val[o] = 0; vals[n] = val; n++; p = ve;
  }
  JcBuf seq = {0};
  for (int i = n - 1; i >= 0; i--) {
    size_t olen = 0; const uint8_t *oid = dn_oid_for(keys[i], &olen); if (!oid) continue;
    JcBuf atv = {0}; jc_der_oid(&atv, oid, olen);
    size_t l = strlen(vals[i]);
    int printable = l > 0;
    for (size_t k = 0; k < l && printable; k++) {
      unsigned char c = (unsigned char)vals[i][k];
      int ok = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
               c == ' ' || c == '\'' || c == '(' || c == ')' || c == '+' || c == ',' ||
               c == '-' || c == '.' || c == '/' || c == ':' || c == '=' || c == '?';
      if (!ok) printable = 0;
    }
    if (strcasecmp(keys[i], "C") == 0 && l == 2) jc_der_tlv(&atv, 0x13, vals[i], l);
    else if (printable) jc_der_tlv(&atv, 0x13, vals[i], l);
    else jc_der_tlv(&atv, 0x0c, vals[i], l);
    JcBuf atvseq = {0}; jc_der_wrap(&atvseq, 0x30, &atv);
    JcBuf set = {0}; jc_der_wrap(&set, 0x31, &atvseq); jc_buf_put(&seq, set.data, set.len);
  }
  JcBuf name = {0}; jc_der_wrap(&name, 0x30, &seq);
  return jc_x500_from_der(name.data, name.len);
}
int64_t jc_x500_init_str(int64_t o, int64_t str) {
  int64_t tmp = jc_x500_from_string(jc_utf8(str)); *(JcX500 **)((char *)(intptr_t)o + 8) = x500_of(tmp); return o;
}
void jc_x500_init_der(int64_t o, int64_t arr) {
  jc_array *a = jc_bytes_obj(arr); int64_t tmp = jc_x500_from_der((const uint8_t *)a->data, (size_t)a->length);
  *(JcX500 **)((char *)(intptr_t)o + 8) = x500_of(tmp);
}
int64_t jc_x500_getName(int64_t o) { JcX500 *x = x500_of(o); return jc_cstr(x->name ? x->name : ""); }
int64_t jc_x500_getName_fmt(int64_t o, int64_t fmt) { (void)fmt; return jc_x500_getName(o); }
int64_t jc_x500_getEncoded(int64_t o) { JcX500 *x = x500_of(o); return jc_new_bytes(x->der, x->len); }
int32_t jc_x500_equals(int64_t a, int64_t b) {
  if (a == b) return 1; JcX500 *x = x500_of(a), *y = x500_of(b);
  return x->len == y->len && memcmp(x->der, y->der, x->len) == 0;
}
int32_t jc_x500_hashCode(int64_t o) { JcX500 *x = x500_of(o); uint32_t h = 0; for (size_t i = 0; i < x->len; i++) h = h * 31 + x->der[i]; return (int32_t)h; }
int64_t jc_x500_toString(int64_t o) { return jc_x500_getName(o); }
int64_t jc_x500_principal_getName(int64_t o) { return jc_x500_getName(o); }

static int cert_parse_extensions(JcCert *c, const uint8_t *exts, size_t extslen) {
  size_t p = 0; const uint8_t *seq; size_t seqlen;
  if (!jc_der_expect(exts, extslen, &p, 0x30, &seq, &seqlen)) return 0;
  size_t q = 0;
  while (q < seqlen) {
    const uint8_t *ext; size_t extlen;
    if (!jc_der_expect(seq, seqlen, &q, 0x30, &ext, &extlen)) break;
    size_t ep = 0; const uint8_t *oid; size_t oidlen;
    if (!jc_der_expect(ext, extlen, &ep, 0x06, &oid, &oidlen)) continue;
    const uint8_t *v; size_t vlen;
    if (ep < extlen && ext[ep] == 0x01) { const uint8_t *cv; size_t cl; if (!jc_der_expect(ext, extlen, &ep, 0x01, &cv, &cl)) break; }
    if (!jc_der_expect(ext, extlen, &ep, 0x04, &v, &vlen)) continue;
    static const uint8_t OID_BASIC[] = {0x55,0x1D,0x13}, OID_KEYUSE[] = {0x55,0x1D,0x0F};
    static const uint8_t OID_SAN[] = {0x55,0x1D,0x11}, OID_EKU[] = {0x55,0x1D,0x25};
    static const uint8_t OID_SKI[] = {0x55,0x1D,0x0E}, OID_AKI[] = {0x55,0x1D,0x23};
    if (jc_der_oid_eq(oid, oidlen, OID_BASIC, sizeof OID_BASIC)) {
      size_t bp = 0; const uint8_t *bseq; size_t bslen;
      if (jc_der_expect(v, vlen, &bp, 0x30, &bseq, &bslen)) {
        c->has_basic_constraints = 1; size_t rp = 0;
        if (rp < bslen && bseq[rp] == 0x01) { int t; const uint8_t *bv; size_t bl; if (jc_der_read(bseq, bslen, &rp, &t, &bv, &bl)) c->is_ca = bl > 0 && bv[0] != 0; }
        if (rp < bslen && bseq[rp] == 0x02) { int t; const uint8_t *bv; size_t bl; if (jc_der_read(bseq, bslen, &rp, &t, &bv, &bl)) { c->path_len = (int)jc_der_uint_u64(bv, bl); c->has_path_len = 1; } }
      }
    } else if (jc_der_oid_eq(oid, oidlen, OID_KEYUSE, sizeof OID_KEYUSE)) {
      size_t bp = 0; const uint8_t *bs; size_t bl;
      if (jc_der_expect(v, vlen, &bp, 0x03, &bs, &bl) && bl > 1) {
        c->key_usage = (uint8_t *)GC_MALLOC(bl - 1); memcpy(c->key_usage, bs + 1, bl - 1); c->key_usage_len = bl - 1;
      }
    } else if (jc_der_oid_eq(oid, oidlen, OID_SAN, sizeof OID_SAN)) {
      c->san = (uint8_t *)GC_MALLOC(vlen ? vlen : 1); memcpy(c->san, v, vlen); c->san_len = vlen;
    } else if (jc_der_oid_eq(oid, oidlen, OID_EKU, sizeof OID_EKU)) {
      c->eku = (uint8_t *)GC_MALLOC(vlen ? vlen : 1); memcpy(c->eku, v, vlen); c->eku_len = vlen;
    } else if (jc_der_oid_eq(oid, oidlen, OID_SKI, sizeof OID_SKI)) {
      size_t bp = 0; const uint8_t *oct; size_t ol;
      if (jc_der_expect(v, vlen, &bp, 0x04, &oct, &ol)) { c->ski = (uint8_t *)GC_MALLOC(ol ? ol : 1); memcpy(c->ski, oct, ol); c->ski_len = ol; }
    } else if (jc_der_oid_eq(oid, oidlen, OID_AKI, sizeof OID_AKI)) { (void)v; (void)vlen; }
  }
  return 1;
}

int64_t jc_x509_from_der(const uint8_t *der, size_t len) {
  size_t off = 0; const uint8_t *seq; size_t seqlen;
  if (!jc_der_expect(der, len, &off, 0x30, &seq, &seqlen))
    jc_throw_sec("java/security/cert/CertificateException", "Invalid X.509 certificate");
  size_t p = 0; const uint8_t *tbs; size_t tbslen;
  if (!jc_der_expect(seq, seqlen, &p, 0x30, &tbs, &tbslen))
    jc_throw_sec("java/security/cert/CertificateException", "Invalid X.509 TBS");
  JcCert *c = (JcCert *)GC_MALLOC(sizeof(JcCert)); memset(c, 0, sizeof *c);
  c->der = (uint8_t *)GC_MALLOC(len); memcpy(c->der, der, len); c->der_len = len;
  c->tbs = seq; c->tbs_len = (size_t)(tbs - seq) + tbslen;
  size_t tp = 0; const uint8_t *v; size_t vl; int tag;
  if (tp < tbslen && tbs[tp] == 0xa0) {
    if (!jc_der_expect(tbs, tbslen, &tp, 0xa0, &v, &vl)) goto fail;
    size_t vp = 0; const uint8_t *iv; size_t il;
    if (jc_der_expect(v, vl, &vp, 0x02, &iv, &il)) c->version = (int)jc_der_uint_u64(iv, il) + 1;
    else c->version = 1;
  } else c->version = 1;
  if (!jc_der_expect(tbs, tbslen, &tp, 0x02, &v, &vl)) goto fail;
  c->serial = (uint8_t *)GC_MALLOC(vl ? vl : 1); memcpy(c->serial, v, vl); c->serial_len = vl;
  { const uint8_t *alg; size_t alglen; if (!jc_der_expect(tbs, tbslen, &tp, 0x30, &alg, &alglen)) goto fail;
    size_t ap = 0; const uint8_t *oid; size_t oidlen;
    if (!jc_der_expect(alg, alglen, &ap, 0x06, &oid, &oidlen)) goto fail;
    c->sig_oid = (uint8_t *)GC_MALLOC(oidlen); memcpy(c->sig_oid, oid, oidlen); c->sig_oid_len = oidlen; }
  { size_t is = tp, tmp = tp; const uint8_t *issuer; size_t issuerlen;
    if (!jc_der_expect(tbs, tbslen, &tmp, 0x30, &issuer, &issuerlen)) goto fail;
    c->issuer_len = (size_t)(issuer - (tbs + is)) + issuerlen;
    c->issuer_der = (uint8_t *)GC_MALLOC(c->issuer_len); memcpy(c->issuer_der, tbs + is, c->issuer_len); tp = tmp; }
  { const uint8_t *val; size_t vallen; if (!jc_der_expect(tbs, tbslen, &tp, 0x30, &val, &vallen)) goto fail;
    size_t vp = 0; const uint8_t *a; size_t al, b; const uint8_t *bb;
    if (!jc_der_read(val, vallen, &vp, &tag, &a, &al)) goto fail;
    if (!jc_der_read(val, vallen, &vp, &tag, &bb, &b)) goto fail;
    if (!parse_time(a, al, &c->not_before) || !parse_time(bb, b, &c->not_after)) goto fail; }
  { size_t ss = tp, tmp = tp; const uint8_t *subj; size_t subjlen;
    if (!jc_der_expect(tbs, tbslen, &tmp, 0x30, &subj, &subjlen)) goto fail;
    c->subject_len = (size_t)(subj - (tbs + ss)) + subjlen;
    c->subject_der = (uint8_t *)GC_MALLOC(c->subject_len); memcpy(c->subject_der, tbs + ss, c->subject_len); tp = tmp; }
  { size_t ss = tp, tmp = tp; const uint8_t *spki; size_t spkilen;
    if (!jc_der_expect(tbs, tbslen, &tmp, 0x30, &spki, &spkilen)) goto fail;
    c->spki_len = (size_t)(spki - (tbs + ss)) + spkilen;
    c->spki = (uint8_t *)GC_MALLOC(c->spki_len); memcpy(c->spki, tbs + ss, c->spki_len); tp = tmp; }
  while (tp < tbslen) {
    size_t before = tp;
    if (!jc_der_read(tbs, tbslen, &tp, &tag, &v, &vl)) break;
    if (tag == 0xa3) {
      size_t ep = 0; const uint8_t *exts; size_t extslen;
      if (jc_der_expect(v, vl, &ep, 0x30, &exts, &extslen)) {
        JcBuf eb = {0}; jc_der_tlv(&eb, 0x30, exts, extslen); cert_parse_extensions(c, eb.data, eb.len);
      }
    }
    if (tp <= before) break;
  }
  if (!jc_key_parse_spki(c->spki, c->spki_len, &c->pubkey)) goto fail;
  { const uint8_t *alg; size_t alglen; if (!jc_der_expect(seq, seqlen, &p, 0x30, &alg, &alglen)) goto fail;
    size_t ap = 0; const uint8_t *oid; size_t oidlen;
    if (!jc_der_expect(alg, alglen, &ap, 0x06, &oid, &oidlen)) goto fail;
    c->sig_oid = (uint8_t *)GC_MALLOC(oidlen); memcpy(c->sig_oid, oid, oidlen); c->sig_oid_len = oidlen; }
  { const uint8_t *bits; size_t bitslen; if (!jc_der_expect(seq, seqlen, &p, 0x03, &bits, &bitslen)) goto fail;
    if (bitslen < 2 || bits[0] != 0) goto fail;
    c->sig_len = bitslen - 1; c->sig = (uint8_t *)GC_MALLOC(c->sig_len); memcpy(c->sig, bits + 1, c->sig_len); }
  { jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/security/cert/X509Certificate")); *(JcCert **)((char *)o + 8) = c; return (int64_t)(intptr_t)o; }
fail:
  jc_throw_sec("java/security/cert/CertificateException", "Invalid X.509 certificate"); return 0;
}
const uint8_t *jc_x509_der(int64_t cert, size_t *len) { JcCert *c = cert_of(cert); *len = c->der_len; return c->der; }
int64_t jc_x509_pubkey_obj(int64_t cert) {
  JcCert *c = cert_of(cert); if (!c->pubkey) return 0;
  if (c->pubkey->kind == JC_KEY_RSA_PUB || c->pubkey->kind == JC_KEY_EC_PUB) return jc_key_public_obj(jc_key_clone(c->pubkey));
  return 0;
}
int64_t jc_x509_getType(int64_t c) { (void)c; return jc_cstr("X.509"); }
int64_t jc_x509_getEncoded(int64_t c) { JcCert *x = cert_of(c); return jc_new_bytes(x->der, x->der_len); }
int32_t jc_x509_getVersion(int64_t c) { return cert_of(c)->version; }
int64_t jc_x509_getSerialNumber(int64_t c) { JcCert *x = cert_of(c); return jc_bigint_from_be_obj(x->serial, x->serial_len); }
int64_t jc_x509_getTBSCertificate(int64_t c) { JcCert *x = cert_of(c); return jc_new_bytes(x->tbs, x->tbs_len); }
int64_t jc_x509_getSignature(int64_t c) { JcCert *x = cert_of(c); return jc_new_bytes(x->sig, x->sig_len); }
static const char *sig_alg_name(const uint8_t *oid, size_t n) {
  static const uint8_t A[][12] = {
    {9,0x2A,0x86,0x48,0x86,0xF7,0x0D,0x01,0x01,0x04}, {9,0x2A,0x86,0x48,0x86,0xF7,0x0D,0x01,0x01,0x05},
    {9,0x2A,0x86,0x48,0x86,0xF7,0x0D,0x01,0x01,0x0B}, {9,0x2A,0x86,0x48,0x86,0xF7,0x0D,0x01,0x01,0x0C},
    {9,0x2A,0x86,0x48,0x86,0xF7,0x0D,0x01,0x01,0x0D}, {7,0x2A,0x86,0x48,0xCE,0x3D,0x04,0x01},
    {8,0x2A,0x86,0x48,0xCE,0x3D,0x04,0x03,0x02}, {8,0x2A,0x86,0x48,0xCE,0x3D,0x04,0x03,0x03},
    {8,0x2A,0x86,0x48,0xCE,0x3D,0x04,0x03,0x04}
  };
  static const char *names[] = {"MD5withRSA","SHA1withRSA","SHA256withRSA","SHA384withRSA","SHA512withRSA","SHA1withECDSA","SHA256withECDSA","SHA384withECDSA","SHA512withECDSA"};
  for (int i = 0; i < 9; i++) if (n == A[i][0] && memcmp(oid, A[i] + 1, n) == 0) return names[i];
  return "UNKNOWN";
}
int64_t jc_x509_getSigAlgName(int64_t c) { JcCert *x = cert_of(c); return jc_cstr(sig_alg_name(x->sig_oid, x->sig_oid_len)); }
int64_t jc_x509_getSigAlgOID(int64_t c) {
  JcCert *x = cert_of(c); JcBuf out = {0};
  if (x->sig_oid_len > 0) {
    uint32_t v = 0; char tmp[64];
    snprintf(tmp, sizeof tmp, "%u.%u", x->sig_oid[0] / 40, x->sig_oid[0] % 40); jc_buf_put(&out, tmp, strlen(tmp));
    for (size_t i = 1; i < x->sig_oid_len; i++) {
      uint8_t b = x->sig_oid[i];
      if (b & 0x80) v = (v << 7) | (b & 0x7F);
      else { v = (v << 7) | b; snprintf(tmp, sizeof tmp, ".%u", v); jc_buf_put(&out, tmp, strlen(tmp)); v = 0; }
    }
  }
  char *r = (char *)GC_MALLOC(out.len + 1); if (out.len) memcpy(r, out.data, out.len); r[out.len] = 0; return jc_cstr(r);
}
int64_t jc_x509_getIssuerDN(int64_t c) { JcCert *x = cert_of(c); return jc_x500_from_der(x->issuer_der, x->issuer_len); }
int64_t jc_x509_getSubjectDN(int64_t c) { JcCert *x = cert_of(c); return jc_x500_from_der(x->subject_der, x->subject_len); }
int64_t jc_x509_getIssuerX500(int64_t c) { return jc_x509_getIssuerDN(c); }
int64_t jc_x509_getSubjectX500(int64_t c) { return jc_x509_getSubjectDN(c); }
static int64_t date_from_ms(int64_t ms) { jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/util/Date")); jc_date_init_long((int64_t)(intptr_t)o, ms); return (int64_t)(intptr_t)o; }
int64_t jc_x509_getNotBefore(int64_t c) { return date_from_ms(cert_of(c)->not_before); }
int64_t jc_x509_getNotAfter(int64_t c) { return date_from_ms(cert_of(c)->not_after); }
void jc_x509_checkValidity(int64_t c) {
  JcCert *x = cert_of(c); int64_t now = (int64_t)time(NULL) * 1000;
  if (now < x->not_before) jc_throw_sec("java/security/cert/CertificateNotYetValidException", "Certificate not yet valid");
  if (now > x->not_after) jc_throw_sec("java/security/cert/CertificateExpiredException", "Certificate expired");
}
void jc_x509_checkValidity_date(int64_t c, int64_t dateObj) {
  JcCert *x = cert_of(c); int64_t now = dateObj ? *(int64_t *)((char *)(intptr_t)dateObj + 8) : 0;
  if (now < x->not_before) jc_throw_sec("java/security/cert/CertificateNotYetValidException", "Certificate not yet valid");
  if (now > x->not_after) jc_throw_sec("java/security/cert/CertificateExpiredException", "Certificate expired");
}
int64_t jc_x509_getPublicKey(int64_t c) { return jc_x509_pubkey_obj(c); }
int32_t jc_x509_getBasicConstraints(int64_t c) { JcCert *x = cert_of(c); if (!x->has_basic_constraints || !x->is_ca) return -1; return x->has_path_len ? x->path_len : 2147483647; }
int64_t jc_x509_getKeyUsage(int64_t c) {
  JcCert *x = cert_of(c); if (!x->key_usage || x->key_usage_len == 0) return 0;
  jc_class *k = jc_class_for_name("[Z"); jc_array *a = (jc_array *)jc_newarray(k, 9, 1); uint8_t *d = (uint8_t *)a->data;
  for (int i = 0; i < 9; i++) { int byte = i / 8, bit = 7 - (i % 8); d[i] = (byte < (int)x->key_usage_len && (x->key_usage[byte] & (1u << bit))) ? 1 : 0; }
  return (int64_t)(intptr_t)a;
}
int64_t jc_x509_getExtensionValue(int64_t c, int64_t oidStr) {
  JcCert *x = cert_of(c); char *oid = jc_utf8(oidStr);
  const uint8_t *v = NULL; size_t n = 0;
  if (oid && strcmp(oid, "2.5.29.17") == 0 && x->san) { v = x->san; n = x->san_len; }
  if (oid && strcmp(oid, "2.5.29.37") == 0 && x->eku) { v = x->eku; n = x->eku_len; }
  if (oid && strcmp(oid, "2.5.29.14") == 0 && x->ski) { v = x->ski; n = x->ski_len; }
  if (!v) return 0;
  JcBuf wrap = {0}; jc_der_tlv(&wrap, 0x04, v, n); return jc_new_bytes(wrap.data, wrap.len);
}
int64_t jc_x509_getSubjectAlternativeNames(int64_t c) {
  JcCert *x = cert_of(c); if (!x->san || x->san_len == 0) return 0;
  size_t off = 0; const uint8_t *seq; size_t seqlen;
  if (!jc_der_expect(x->san, x->san_len, &off, 0x30, &seq, &seqlen)) return 0;
  jc_object *outer = (jc_object *)jc_alloc(jc_class_for_name("java/util/ArrayList"));
  int64_t outerId = (int64_t)(intptr_t)outer; jc_list_init(outerId);
  size_t p = 0;
  while (p < seqlen) {
    int tag; const uint8_t *v; size_t vl;
    if (!jc_der_read(seq, seqlen, &p, &tag, &v, &vl)) break;
    int kind = 0;
    if (tag == 0x81) kind = 1; else if (tag == 0x82) kind = 2; else if (tag == 0x86) kind = 6; else if (tag == 0x87) kind = 7; else continue;
    char *tmp = (char *)GC_MALLOC(vl + 1);
    if (kind == 7 && (vl == 4 || vl == 16)) {
      char ip[64]; size_t o = 0;
      for (size_t i = 0; i < vl; i++) {
        if (i) ip[o++] = (vl == 16 && i == 8) ? ':' : '.';
        o += (size_t)snprintf(ip + o, sizeof ip - o, "%u", (unsigned)v[i]);
      }
      ip[o] = 0; memcpy(tmp, ip, o + 1);
    } else { memcpy(tmp, v, vl); tmp[vl] = 0; }
    jc_object *inner = (jc_object *)jc_alloc(jc_class_for_name("java/util/ArrayList"));
    int64_t innerId = (int64_t)(intptr_t)inner; jc_list_init(innerId);
    jc_list_add(innerId, jc_box(jc_class_for_name("java/lang/Integer"), kind));
    jc_list_add(innerId, jc_cstr(tmp)); jc_list_add(outerId, innerId);
  }
  return outerId;
}
int32_t jc_x509_hasUnsupportedCriticalExtension(int64_t c) { (void)c; return 0; }
int jc_x509_verify_signature(int64_t cert, int64_t pubkeyObj) {
  JcCert *c = cert_of(cert); JcKey *pk = jc_key_state(pubkeyObj); if (!pk) return 0;
  static const uint8_t RSA_MD5[] = {0x2A,0x86,0x48,0x86,0xF7,0x0D,0x01,0x01,0x04};
  static const uint8_t RSA_SHA1[] = {0x2A,0x86,0x48,0x86,0xF7,0x0D,0x01,0x01,0x05};
  static const uint8_t RSA_SHA256[] = {0x2A,0x86,0x48,0x86,0xF7,0x0D,0x01,0x01,0x0B};
  static const uint8_t RSA_SHA384[] = {0x2A,0x86,0x48,0x86,0xF7,0x0D,0x01,0x01,0x0C};
  static const uint8_t RSA_SHA512[] = {0x2A,0x86,0x48,0x86,0xF7,0x0D,0x01,0x01,0x0D};
  static const uint8_t EC_SHA1[] = {0x2A,0x86,0x48,0xCE,0x3D,0x04,0x01};
  static const uint8_t EC_SHA256[] = {0x2A,0x86,0x48,0xCE,0x3D,0x04,0x03,0x02};
  static const uint8_t EC_SHA384[] = {0x2A,0x86,0x48,0xCE,0x3D,0x04,0x03,0x03};
  static const uint8_t EC_SHA512[] = {0x2A,0x86,0x48,0xCE,0x3D,0x04,0x03,0x04};
  int alg = 0, is_ec = 0;
  if (jc_der_oid_eq(c->sig_oid, c->sig_oid_len, RSA_MD5, sizeof RSA_MD5)) alg = JC_HASH_MD5;
  else if (jc_der_oid_eq(c->sig_oid, c->sig_oid_len, RSA_SHA1, sizeof RSA_SHA1)) alg = JC_HASH_SHA1;
  else if (jc_der_oid_eq(c->sig_oid, c->sig_oid_len, RSA_SHA256, sizeof RSA_SHA256)) alg = JC_HASH_SHA256;
  else if (jc_der_oid_eq(c->sig_oid, c->sig_oid_len, RSA_SHA384, sizeof RSA_SHA384)) alg = JC_HASH_SHA384;
  else if (jc_der_oid_eq(c->sig_oid, c->sig_oid_len, RSA_SHA512, sizeof RSA_SHA512)) alg = JC_HASH_SHA512;
  else if (jc_der_oid_eq(c->sig_oid, c->sig_oid_len, EC_SHA1, sizeof EC_SHA1)) { alg = JC_HASH_SHA1; is_ec = 1; }
  else if (jc_der_oid_eq(c->sig_oid, c->sig_oid_len, EC_SHA256, sizeof EC_SHA256)) { alg = JC_HASH_SHA256; is_ec = 1; }
  else if (jc_der_oid_eq(c->sig_oid, c->sig_oid_len, EC_SHA384, sizeof EC_SHA384)) { alg = JC_HASH_SHA384; is_ec = 1; }
  else if (jc_der_oid_eq(c->sig_oid, c->sig_oid_len, EC_SHA512, sizeof EC_SHA512)) { alg = JC_HASH_SHA512; is_ec = 1; }
  else return 0;
  uint8_t hash[64]; jc_hash_data(alg, c->tbs, c->tbs_len, hash);
  if (is_ec) {
    if (pk->kind != JC_KEY_EC_PUB) return 0;
    br_ec_public_key ek; if (!jc_key_ec_public(pk, &ek)) return 0;
    return (int)br_ecdsa_vrfy_asn1_get_default()(br_ec_get_default(), hash, (size_t)jc_hash_size(alg), &ek, c->sig, c->sig_len);
  } else {
    if (pk->kind != JC_KEY_RSA_PUB) return 0;
    br_rsa_public_key rk; if (!jc_key_rsa_public(pk, &rk)) return 0;
    unsigned char got[64];
    static const unsigned char O_MD5[] = {0x08,0x2A,0x86,0x48,0x86,0xF7,0x0D,0x02,0x05};
    const unsigned char *ho = alg == JC_HASH_MD5 ? O_MD5 : alg == JC_HASH_SHA1 ? BR_HASH_OID_SHA1 : alg == JC_HASH_SHA224 ? BR_HASH_OID_SHA224 :
                              alg == JC_HASH_SHA256 ? BR_HASH_OID_SHA256 : alg == JC_HASH_SHA384 ? BR_HASH_OID_SHA384 : BR_HASH_OID_SHA512;
    if (!br_rsa_pkcs1_vrfy_get_default()(c->sig, c->sig_len, ho, (size_t)jc_hash_size(alg), &rk, got)) return 0;
    return memcmp(got, hash, (size_t)jc_hash_size(alg)) == 0;
  }
}
void jc_x509_verify(int64_t cert, int64_t pubkeyObj) {
  if (!jc_x509_verify_signature(cert, pubkeyObj)) jc_throw_sec("java/security/SignatureException", "Certificate signature invalid");
}
void jc_x509_verify_provider(int64_t cert, int64_t pubkeyObj, int64_t provider) { (void)provider; jc_x509_verify(cert, pubkeyObj); }
int32_t jc_x509_equals(int64_t a, int64_t b) { if (a == b) return 1; JcCert *x = cert_of(a), *y = cert_of(b); return x->der_len == y->der_len && memcmp(x->der, y->der, x->der_len) == 0; }
int32_t jc_x509_hashCode(int64_t a) { JcCert *x = cert_of(a); uint32_t h = 0; for (size_t i = 0; i < x->der_len; i++) h = h * 31 + x->der[i]; return (int32_t)h; }
int64_t jc_x509_toString(int64_t a) { JcCert *c = cert_of(a); char *subj = dn_to_string(c->subject_der, c->subject_len); char buf[512]; snprintf(buf, sizeof buf, "X.509 certificate subject=%s", subj); return jc_cstr(buf); }

typedef struct { char type[16]; } JcCF;
static JcCF *cf_of(int64_t o) { if (!o) jc_throw_null(); JcCF *f = *(JcCF **)((char *)(intptr_t)o + 8); if (!f) jc_throw_null(); return f; }
int64_t jc_cf_getInstance(int64_t typeStr) {
  char *t = jc_utf8(typeStr);
  if (!t || !(strcasecmp(t, "X.509") == 0 || strcasecmp(t, "X509") == 0)) jc_throw_sec("java/security/cert/CertificateException", "Unsupported CertificateFactory type");
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/security/cert/CertificateFactory"));
  JcCF *f = (JcCF *)GC_MALLOC(sizeof(JcCF)); snprintf(f->type, sizeof f->type, "X.509");
  *(JcCF **)((char *)o + 8) = f; return (int64_t)(intptr_t)o;
}
int64_t jc_cf_getInstance_provider(int64_t t, int64_t p) {
  jc_security_validate_provider(p, "CertificateFactory", jc_utf8(t), NULL);
  return jc_cf_getInstance(t);
}
static int b64val(int c) {
  if (c >= 'A' && c <= 'Z') return c - 'A';
  if (c >= 'a' && c <= 'z') return c - 'a' + 26;
  if (c >= '0' && c <= '9') return c - '0' + 52;
  if (c == '+') return 62; if (c == '/') return 63; return -1;
}
static uint8_t *decode_pem_cert(const uint8_t *data, size_t len, size_t *outlen) {
  const char *mark = "-----BEGIN CERTIFICATE-----"; const uint8_t *start = NULL;
  for (size_t i = 0; i + 27 <= len; i++) if (memcmp(data + i, mark, 27) == 0) { start = data + i + 27; break; }
  if (!start) return NULL;
  const char *endmark = "-----END CERTIFICATE-----"; const uint8_t *end = NULL;
  for (const uint8_t *p = start; p + 25 <= data + len; p++) if (memcmp(p, endmark, 25) == 0) { end = p; break; }
  if (!end) return NULL;
  size_t cap = (size_t)(end - start) * 3 / 4 + 4; uint8_t *out = (uint8_t *)GC_MALLOC(cap);
  size_t n = 0; int val = 0, bits = 0;
  for (const uint8_t *p = start; p < end; p++) {
    int c = *p; if (c == '-' || c == '\r' || c == '\n' || c == ' ' || c == '\t') continue;
    int v = b64val(c); if (v < 0) break; val = (val << 6) | v; bits += 6;
    if (bits >= 8) { bits -= 8; out[n++] = (uint8_t)(val >> bits); }
  }
  *outlen = n; return out;
}
int64_t jc_cf_generateCertificate(int64_t o, int64_t in) {
  (void)o; int64_t bytes = jc_is_read_all_bytes(in); jc_array *a = jc_bytes_obj(bytes);
  const uint8_t *p = (const uint8_t *)a->data; size_t n = (size_t)a->length;
  if (n > 20 && memcmp(p, "-----BEGIN", 10) == 0) { size_t dn = 0; uint8_t *der = decode_pem_cert(p, n, &dn); if (der) { p = der; n = dn; } }
  return jc_x509_from_der(p, n);
}
int64_t jc_cf_generateCertificates(int64_t o, int64_t in) {
  (void)o; jc_object *list = (jc_object *)jc_alloc(jc_class_for_name("java/util/ArrayList"));
  int64_t listId = (int64_t)(intptr_t)list; jc_list_init(listId);
  int64_t bytes = jc_is_read_all_bytes(in); jc_array *a = jc_bytes_obj(bytes);
  const uint8_t *p = (const uint8_t *)a->data; size_t n = (size_t)a->length; size_t off = 0;
  while (off + 2 <= n) {
    int tag; const uint8_t *v; size_t tl; size_t save = off;
    if (!jc_der_read(p, n, &off, &tag, &v, &tl) || tag != 0x30) break;
    (void)v; int64_t cert = jc_x509_from_der(p + save, off - save); jc_list_add(listId, cert);
  }
  return listId;
}
int64_t jc_cf_getType(int64_t o) { return jc_cstr(cf_of(o)->type); }
int64_t jc_cf_getProvider(int64_t o) { (void)o; return jc_provider_named("SUN"); }


/* Build a BearSSL trust anchor from a Java X509Certificate object. */
int jc_x509_trust_anchor_from_cert(int64_t certObj, br_x509_trust_anchor *out) {
  if (!out) return 0;
  memset(out, 0, sizeof *out);
  JcCert *c = cert_of(certObj);
  if (!c || !c->subject_der || c->subject_len == 0 || !c->pubkey) return 0;
  out->dn.data = (unsigned char *)GC_MALLOC(c->subject_len);
  memcpy(out->dn.data, c->subject_der, c->subject_len);
  out->dn.len = c->subject_len;
  out->flags = BR_X509_TA_CA;
  JcKey *k = c->pubkey;
  if (k->kind == JC_KEY_RSA_PUB) {
    out->pkey.key_type = BR_KEYTYPE_RSA;
    out->pkey.key.rsa.n = (unsigned char *)GC_MALLOC(k->nlen ? k->nlen : 1);
    out->pkey.key.rsa.e = (unsigned char *)GC_MALLOC(k->elen ? k->elen : 1);
    if (k->nlen) memcpy(out->pkey.key.rsa.n, k->n, k->nlen);
    if (k->elen) memcpy(out->pkey.key.rsa.e, k->e, k->elen);
    out->pkey.key.rsa.nlen = k->nlen;
    out->pkey.key.rsa.elen = k->elen;
    return 1;
  }
  if (k->kind == JC_KEY_EC_PUB) {
    out->pkey.key_type = BR_KEYTYPE_EC;
    out->pkey.key.ec.curve = k->curve;
    out->pkey.key.ec.q = (unsigned char *)GC_MALLOC(k->publen ? k->publen : 1);
    if (k->publen) memcpy(out->pkey.key.ec.q, k->pub, k->publen);
    out->pkey.key.ec.qlen = k->publen;
    return 1;
  }
  return 0;
}

static int host_ci_eq(const char *a, const char *b, size_t n) {
  for (size_t i = 0; i < n; i++) {
    unsigned char x = (unsigned char)a[i], y = (unsigned char)b[i];
    if (x >= 'A' && x <= 'Z') x = (unsigned char)(x - 'A' + 'a');
    if (y >= 'A' && y <= 'Z') y = (unsigned char)(y - 'A' + 'a');
    if (x != y) return 0;
  }
  return 1;
}

static int hostname_pattern_match(const char *pattern, size_t plen, const char *host) {
  if (!pattern || plen == 0 || !host) return 0;
  size_t hlen = strlen(host);
  while (hlen > 0 && host[hlen - 1] == '.') hlen--;
  while (plen > 0 && pattern[plen - 1] == '.') plen--;
  if (plen == hlen && host_ci_eq(pattern, host, plen)) return 1;
  if (plen > 2 && pattern[0] == '*' && pattern[1] == '.') {
    const char *dot = host;
    while (dot < host + hlen && *dot != '.') dot++;
    if (dot == host || dot >= host + hlen) return 0;
    size_t rest = (size_t)(host + hlen - (dot + 1));
    size_t want = plen - 2;
    if (rest != want) return 0;
    return host_ci_eq(pattern + 2, dot + 1, want);
  }
  return 0;
}

static int parse_ipv4_literal(const char *host, unsigned char out[4]) {
  int part = 0, val = 0, digits = 0;
  for (const char *p = host; ; p++) {
    if (*p >= '0' && *p <= '9') {
      val = val * 10 + (*p - '0');
      digits++;
      if (val > 255) return 0;
    } else if (*p == '.' || *p == '\0') {
      if (!digits || part > 3) return 0;
      out[part++] = (unsigned char)val;
      if (*p == '\0') return part == 4;
      val = 0; digits = 0;
    } else return 0;
  }
}

static char *cert_cn_value(JcCert *c) {
  size_t p = 0; const uint8_t *seq; size_t seqlen;
  if (!jc_der_expect(c->subject_der, c->subject_len, &p, 0x30, &seq, &seqlen)) return NULL;
  size_t sp = 0;
  while (sp < seqlen) {
    const uint8_t *set; size_t setlen;
    if (!jc_der_expect(seq, seqlen, &sp, 0x31, &set, &setlen)) break;
    size_t q = 0;
    while (q < setlen) {
      const uint8_t *atv; size_t atvlen;
      if (!jc_der_expect(set, setlen, &q, 0x30, &atv, &atvlen)) break;
      size_t ap = 0; const uint8_t *oid; size_t oidlen; int tag; const uint8_t *val; size_t vlen;
      if (!jc_der_expect(atv, atvlen, &ap, 0x06, &oid, &oidlen)) break;
      if (!jc_der_read(atv, atvlen, &ap, &tag, &val, &vlen)) break;
      if (oidlen == 3 && oid[0] == 0x55 && oid[1] == 0x04 && oid[2] == 0x03) {
        if (tag == 0x1e) {
          JcBuf b = {0};
          for (size_t i = 0; i + 1 < vlen; i += 2) {
            uint32_t ch = ((uint32_t)val[i] << 8) | val[i + 1];
            utf8_append_byte(&b, ch);
          }
          char *r = (char *)GC_MALLOC(b.len + 1);
          if (b.len) memcpy(r, b.data, b.len);
          r[b.len] = 0; return r;
        }
        char *r = (char *)GC_MALLOC(vlen + 1);
        if (vlen) memcpy(r, val, vlen);
        r[vlen] = 0; return r;
      }
    }
  }
  return NULL;
}

int jc_x509_matches_hostname(int64_t certObj, const char *host) {
  if (!host || !*host) return 0;
  JcCert *c = cert_of(certObj);
  int had_dns = 0;
  unsigned char ip4[4]; int host_is_ip4 = parse_ipv4_literal(host, ip4);
  if (c->san && c->san_len > 0) {
    size_t off = 0; const uint8_t *seq; size_t seqlen;
    if (jc_der_expect(c->san, c->san_len, &off, 0x30, &seq, &seqlen)) {
      size_t p = 0;
      while (p < seqlen) {
        int tag; const uint8_t *v; size_t vl;
        if (!jc_der_read(seq, seqlen, &p, &tag, &v, &vl)) break;
        if (tag == 0x82) {
          had_dns = 1;
          if (hostname_pattern_match((const char *)v, vl, host)) return 1;
        } else if (tag == 0x87 && host_is_ip4 && vl == 4) {
          had_dns = 1;
          if (memcmp(v, ip4, 4) == 0) return 1;
        }
      }
    }
  }
  if (had_dns) return 0;
  char *cn = cert_cn_value(c);
  if (!cn) return 0;
  return hostname_pattern_match(cn, strlen(cn), host);
}


static int cert_dn_bytes(const uint8_t *der, size_t len, int want_subject,
                         const uint8_t **out, size_t *outlen) {
  size_t off = 0; const uint8_t *seq; size_t seqlen;
  if (!jc_der_expect(der, len, &off, 0x30, &seq, &seqlen)) return 0;
  size_t p = 0; const uint8_t *tbs; size_t tbslen;
  if (!jc_der_expect(seq, seqlen, &p, 0x30, &tbs, &tbslen)) return 0;
  size_t tp = 0;
  if (tp < tbslen && tbs[tp] == 0xa0) {
    const uint8_t *v; size_t vl;
    if (!jc_der_expect(tbs, tbslen, &tp, 0xa0, &v, &vl)) return 0;
  }
  const uint8_t *v; size_t vl;
  if (!jc_der_expect(tbs, tbslen, &tp, 0x02, &v, &vl)) return 0; /* serial */
  if (!jc_der_expect(tbs, tbslen, &tp, 0x30, &v, &vl)) return 0; /* sig alg */
  size_t start = tp;
  if (!jc_der_expect(tbs, tbslen, &tp, 0x30, &v, &vl)) return 0; /* issuer */
  if (!want_subject) { *out = tbs + start; *outlen = tp - start; return 1; }
  if (!jc_der_expect(tbs, tbslen, &tp, 0x30, &v, &vl)) return 0; /* validity */
  start = tp;
  if (!jc_der_expect(tbs, tbslen, &tp, 0x30, &v, &vl)) return 0; /* subject */
  *out = tbs + start; *outlen = tp - start; return 1;
}

int jc_x509_der_issuer_matches_cert_subject(const uint8_t *certDer, size_t certLen,
                                            const uint8_t *caDer, size_t caLen) {
  const uint8_t *issuer = NULL, *subject = NULL;
  size_t ilen = 0, slen = 0;
  if (!cert_dn_bytes(certDer, certLen, 0, &issuer, &ilen)) return 0;
  if (!cert_dn_bytes(caDer, caLen, 1, &subject, &slen)) return 0;
  return ilen == slen && memcmp(issuer, subject, ilen) == 0;
}

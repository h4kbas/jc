/* SASL client/server mechanisms, Kerberos principal/ticket/key surface and
 * the local JGSS Kerberos provider (token exchange, credentials, wrap/unwrap,
 * MIC and context import/export). */
#include "jc_security_internal.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>

/* --------------------------------------------------------------- helpers */

static int64_t sasl_str(const char *s) { return jc_cstr(s ? s : ""); }

static int sasl_streq_nocase(const char *a, const char *b) {
  if (!a || !b) return 0;
  return strcasecmp(a, b) == 0;
}

static char *chars_utf8(int64_t arrObj, size_t *outLen) {
  if (outLen) *outLen = 0;
  if (!arrObj) return NULL;
  jc_array *a = (jc_array *)(intptr_t)arrObj;
  size_t cap = (size_t)a->length * 3 + 1;
  char *out = (char *)GC_MALLOC(cap);
  size_t n = 0;
  uint16_t *chars = (uint16_t *)a->data;
  for (int32_t i = 0; i < a->length; i++) {
    uint32_t c = chars[i];
    if (c >= 0xD800 && c <= 0xDBFF && i + 1 < a->length) {
      uint32_t lo = chars[i + 1];
      if (lo >= 0xDC00 && lo <= 0xDFFF) { c = 0x10000 + ((c - 0xD800) << 10) + (lo - 0xDC00); i++; }
    }
    if (c < 0x80) out[n++] = (char)c;
    else if (c < 0x800) { out[n++] = (char)(0xC0 | (c >> 6)); out[n++] = (char)(0x80 | (c & 0x3F)); }
    else if (c < 0x10000) {
      out[n++] = (char)(0xE0 | (c >> 12));
      out[n++] = (char)(0x80 | ((c >> 6) & 0x3F));
      out[n++] = (char)(0x80 | (c & 0x3F));
    } else {
      out[n++] = (char)(0xF0 | (c >> 18));
      out[n++] = (char)(0x80 | ((c >> 12) & 0x3F));
      out[n++] = (char)(0x80 | ((c >> 6) & 0x3F));
      out[n++] = (char)(0x80 | (c & 0x3F));
    }
  }
  out[n] = 0;
  if (outLen) *outLen = n;
  return out;
}

/* ------------------------------------------------------------------ SASL */

enum {
  SASL_MECH_NONE = 0,
  SASL_MECH_PLAIN,
  SASL_MECH_ANONYMOUS,
  SASL_MECH_CRAM_MD5,
  SASL_MECH_EXTERNAL,
  SASL_MECH_GSSAPI,
  SASL_MECH_DIGEST_MD5,
  SASL_MECH_NTLM
};

typedef struct sasl_state {
  int mech;
  int is_server;
  int complete;
  int initial;
  int step;
  int disposed;
  int32_t gss_stage;
  int64_t mech_name;
  int64_t authz;
  int64_t protocol;
  int64_t server_name;
  int64_t props;
  int64_t handler;
  int64_t negotiated;
  int64_t authn_id;
  int64_t authz_id;
  int64_t challenge;
} sasl_state;

static sasl_state *sasl_of(int64_t o) {
  if (!o) jc_throw_null();
  sasl_state *s = *(sasl_state **)((char *)(intptr_t)o + 8);
  if (!s) jc_throw_null();
  return s;
}

static const char *mech_name_of(int mech) {
  switch (mech) {
    case SASL_MECH_PLAIN: return "PLAIN";
    case SASL_MECH_ANONYMOUS: return "ANONYMOUS";
    case SASL_MECH_CRAM_MD5: return "CRAM-MD5";
    case SASL_MECH_EXTERNAL: return "EXTERNAL";
    case SASL_MECH_GSSAPI: return "GSSAPI";
    case SASL_MECH_DIGEST_MD5: return "DIGEST-MD5";
    case SASL_MECH_NTLM: return "NTLM";
  }
  return "";
}

static int mech_from_name(const char *name) {
  if (!name) return 0;
  if (sasl_streq_nocase(name, "PLAIN")) return SASL_MECH_PLAIN;
  if (sasl_streq_nocase(name, "ANONYMOUS")) return SASL_MECH_ANONYMOUS;
  if (sasl_streq_nocase(name, "CRAM-MD5")) return SASL_MECH_CRAM_MD5;
  if (sasl_streq_nocase(name, "EXTERNAL")) return SASL_MECH_EXTERNAL;
  if (sasl_streq_nocase(name, "GSSAPI")) return SASL_MECH_GSSAPI;
  if (sasl_streq_nocase(name, "DIGEST-MD5")) return SASL_MECH_DIGEST_MD5;
  if (sasl_streq_nocase(name, "NTLM")) return SASL_MECH_NTLM;
  return 0;
}

static int mech_supported(int mech) {
  return mech == SASL_MECH_PLAIN || mech == SASL_MECH_ANONYMOUS ||
         mech == SASL_MECH_CRAM_MD5 || mech == SASL_MECH_EXTERNAL || mech == SASL_MECH_GSSAPI;
}

static int64_t sasl_new_obj(const char *cls, int mech, int is_server, int64_t mechanisms_or_name,
                            int64_t authz, int64_t protocol, int64_t server_name,
                            int64_t props, int64_t handler) {
  jc_class *k = jc_class_for_name(cls);
  if (!k) return 0;
  jc_object *o = (jc_object *)jc_alloc(k);
  sasl_state *s = (sasl_state *)GC_MALLOC(sizeof(sasl_state));
  memset(s, 0, sizeof *s);
  s->mech = mech;
  s->is_server = is_server;
  s->mech_name = sasl_str(mech_name_of(mech));
  s->authz = authz;
  s->protocol = protocol;
  s->server_name = server_name;
  s->props = props;
  s->handler = handler;
  s->initial = mech == SASL_MECH_PLAIN || mech == SASL_MECH_EXTERNAL || mech == SASL_MECH_GSSAPI ||
               (mech == SASL_MECH_ANONYMOUS);
  (void)mechanisms_or_name;
  int64_t hm = jc_sec_new_obj("java/util/HashMap");
  if (hm != 0) jc_map_init(hm);
  s->negotiated = hm;
  *(sasl_state **)((char *)o + 8) = s;
  return (int64_t)(intptr_t)o;
}

int64_t jc_sasl_createClient(int64_t mechanisms, int64_t authz, int64_t protocol,
                             int64_t server_name, int64_t props, int64_t handler) {
  if (mechanisms == 0) return 0;
  jc_array *a = (jc_array *)(intptr_t)mechanisms;
  int chosen = 0;
  for (int32_t i = 0; i < a->length; i++) {
    int64_t mn = *(int64_t *)(a->data + (size_t)i * 8);
    if (mn == 0) continue;
    char *name = jc_utf8(mn);
    int m = mech_from_name(name);
    if (m != 0 && mech_supported(m)) { chosen = m; break; }
  }
  if (chosen == 0) return 0;
  return sasl_new_obj("jc/SaslClientImpl", chosen, 0, 0, authz, protocol, server_name, props, handler);
}

int64_t jc_sasl_createServer(int64_t mechanism, int64_t protocol, int64_t server_name,
                             int64_t props, int64_t handler) {
  if (mechanism == 0) return 0;
  char *name = jc_utf8(mechanism);
  int m = mech_from_name(name);
  if (m != SASL_MECH_CRAM_MD5 && m != SASL_MECH_GSSAPI) return 0;
  return sasl_new_obj("jc/SaslServerImpl", m, 1, 0, 0, protocol, server_name, props, handler);
}

int64_t jc_sasl_qop_names(void) {
  const char *names[] = {"auth", "auth-int", "auth-conf"};
  return jc_sec_string_array(names, 3);
}

int64_t jc_sasl_factory_server_mechanisms(int64_t self, int64_t props) {
  (void)props;
  jc_class *k = jc_class_of(self);
  if (k != NULL) {
    void *fn = jc_reflect_method_fn(k, "getMechanismNames", "(Ljava/util/Map;)[Ljava/lang/String;");
    if (fn != NULL) {
      int64_t args[2] = {self, props}, res = 0, exc = 0;
      if (jc_java_call_caught(fn, 2, args, 1, &res, &exc) != 0 && exc != 0) jc_throw(exc);
      return res;
    }
  }
  const char *names[] = {"CRAM-MD5", "GSSAPI"};
  return jc_sec_string_array(names, 2);
}

int64_t jc_sasl_factory_mechanisms(int64_t self, int64_t props) {
  (void)props;
  jc_class *k = jc_class_of(self);
  if (k != NULL) {
    void *fn = jc_reflect_method_fn(k, "getMechanismNames", "(Ljava/util/Map;)[Ljava/lang/String;");
    if (fn != NULL) {
      int64_t args[2] = {self, props}, res = 0, exc = 0;
      if (jc_java_call_caught(fn, 2, args, 1, &res, &exc) != 0 && exc != 0) jc_throw(exc);
      return res;
    }
  }
  const char *names[] = {"PLAIN", "CRAM-MD5", "ANONYMOUS", "EXTERNAL", "GSSAPI"};
  return jc_sec_string_array(names, 5);
}

int64_t jc_sasl_factory_createClient(int64_t self, int64_t mechanisms, int64_t authz,
                                     int64_t protocol, int64_t server_name, int64_t props,
                                     int64_t handler) {
  jc_class *k = jc_class_of(self);
  if (k != NULL) {
    void *fn = jc_reflect_method_fn(k, "createSaslClient",
        "([Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/util/Map;Ljavax/security/auth/callback/CallbackHandler;)Ljavax/security/sasl/SaslClient;");
    if (fn != NULL) {
      int64_t args[7] = {self, mechanisms, authz, protocol, server_name, props, handler};
      int64_t res = 0, exc = 0;
      if (jc_java_call_caught(fn, 7, args, 1, &res, &exc) != 0 && exc != 0) jc_throw(exc);
      return res;
    }
  }
  return jc_sasl_createClient(mechanisms, authz, protocol, server_name, props, handler);
}

int64_t jc_sasl_factory_createServer(int64_t self, int64_t mechanism, int64_t protocol,
                                     int64_t server_name, int64_t props, int64_t handler) {
  jc_class *k = jc_class_of(self);
  if (k != NULL) {
    void *fn = jc_reflect_method_fn(k, "createSaslServer",
        "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/util/Map;Ljavax/security/auth/callback/CallbackHandler;)Ljavax/security/sasl/SaslServer;");
    if (fn != NULL) {
      int64_t args[6] = {self, mechanism, protocol, server_name, props, handler};
      int64_t res = 0, exc = 0;
      if (jc_java_call_caught(fn, 6, args, 1, &res, &exc) != 0 && exc != 0) jc_throw(exc);
      return res;
    }
  }
  return jc_sasl_createServer(mechanism, protocol, server_name, props, handler);
}

static void sasl_callback_fail(int64_t exc) {
  if (exc != 0) {
    jc_class *le = jc_class_for_name("javax/security/sasl/SaslException");
    if (le != NULL && jc_instanceof(exc, le)) jc_throw(exc);
    jc_throw(jc_sec_exception("javax/security/sasl/SaslException", 0, exc));
  } else {
    jc_throw(jc_sec_exception("javax/security/sasl/SaslException", "CallbackHandler failed", 0));
  }
}

static void sasl_get_credentials(sasl_state *s, int64_t *userOut, char **passOut, size_t *passLenOut) {
  if (s->handler == 0) {
    jc_throw(jc_sec_exception("javax/security/sasl/SaslException", "CallbackHandler is null", 0));
  }
  int64_t nc = jc_sec_new_obj("javax/security/auth/callback/NameCallback");
  jc_callback_name_init(nc, jc_cstr("Username: "), 0);
  int64_t pc = jc_sec_new_obj("javax/security/auth/callback/PasswordCallback");
  jc_callback_password_init(pc, jc_cstr("Password: "), 0);
  int64_t cbs[2] = {nc, pc};
  int64_t exc = 0;
  int rc = jc_sec_invoke_callback(s->handler, cbs, 2, &exc);
  if (rc != 1) sasl_callback_fail(exc);
  int64_t user = jc_callback_name_getName(nc);
  int64_t pass = jc_callback_password_get(pc);
  if (user == 0) user = jc_cstr("");
  if (pass == 0) {
    jc_throw(jc_sec_exception("javax/security/sasl/SaslException", "PasswordCallback returned null", 0));
  }
  size_t plen = 0;
  char *pb = chars_utf8(pass, &plen);
  *userOut = user;
  *passOut = pb;
  *passLenOut = plen;
}



/* SASL client */
int32_t jc_sasl_client_hasInitialResponse(int64_t o) { return sasl_of(o)->initial != 0; }
int32_t jc_sasl_client_isComplete(int64_t o) { return sasl_of(o)->complete != 0; }
int64_t jc_sasl_client_getMechanismName(int64_t o) { return sasl_of(o)->mech_name; }
int64_t jc_sasl_client_getNegotiatedProperty(int64_t o, int64_t key) {
  sasl_state *s = sasl_of(o);
  if (s->negotiated == 0 || key == 0) return 0;
  return jc_map_get(s->negotiated, key);
}
void jc_sasl_client_dispose(int64_t o) { sasl_of(o)->disposed = 1; }

int64_t jc_sasl_client_evaluateChallenge(int64_t o, int64_t challengeObj) {
  sasl_state *s = sasl_of(o);
  if (s->disposed) jc_throw(jc_sec_exception("javax/security/sasl/SaslException", "client disposed", 0));
  jc_array *ch = challengeObj != 0 ? (jc_array *)(intptr_t)challengeObj : NULL;
  const uint8_t *chdata = ch != NULL ? (const uint8_t *)ch->data : NULL;
  int32_t chlen = ch != NULL ? ch->length : 0;
  if (s->mech == SASL_MECH_PLAIN) {
    int64_t user = 0; char *pass = NULL; size_t plen = 0;
    sasl_get_credentials(s, &user, &pass, &plen);
    size_t ulen = 0;
    char *ub = jc_utf8(user); ulen = ub ? strlen(ub) : 0;
    char *ab = s->authz != 0 ? jc_utf8(s->authz) : NULL;
    size_t alen = ab ? strlen(ab) : 0;
    size_t total = alen + 1 + ulen + 1 + plen;
    uint8_t *out = (uint8_t *)GC_MALLOC(total ? total : 1);
    size_t pos = 0;
    if (alen) memcpy(out + pos, ab, alen);
    pos += alen;
    out[pos++] = 0;
    if (ulen) memcpy(out + pos, ub, ulen);
    pos += ulen;
    out[pos++] = 0;
    if (plen) memcpy(out + pos, pass, plen);
    s->complete = 1;
    return jc_new_bytes(out, total);
  }
  if (s->mech == SASL_MECH_CRAM_MD5) {
    if (chdata == NULL || chlen == 0) {
      jc_throw(jc_sec_exception("javax/security/sasl/SaslException", "CRAM-MD5 requires a server challenge", 0));
    }
    int64_t user = 0; char *pass = NULL; size_t plen = 0;
    sasl_get_credentials(s, &user, &pass, &plen);
    uint8_t digest[16];
    jc_hmac_data(JC_HASH_MD5, pass, plen, chdata, (size_t)chlen, digest);
    char *ub = jc_utf8(user);
    size_t ulen = ub ? strlen(ub) : 0;
    static const char HEX[] = "0123456789abcdef";
    char *out = (char *)GC_MALLOC(ulen + 1 + 32 + 1);
    size_t pos = 0;
    if (ulen) memcpy(out, ub, ulen);
    pos = ulen;
    out[pos++] = ' ';
    for (int i = 0; i < 16; i++) {
      out[pos++] = HEX[digest[i] >> 4];
      out[pos++] = HEX[digest[i] & 15];
    }
    out[pos] = 0;
    s->complete = 1;
    return jc_new_bytes(out, pos);
  }
  if (s->mech == SASL_MECH_ANONYMOUS) {
    const char *trace = s->authz != 0 ? jc_utf8(s->authz) : "";
    if (!trace || !*trace) trace = "anonymous";
    s->complete = 1;
    return jc_new_bytes(trace, strlen(trace));
  }
  if (s->mech == SASL_MECH_EXTERNAL) {
    const char *id = s->authz != 0 ? jc_utf8(s->authz) : "";
    s->complete = 1;
    return jc_new_bytes(id, strlen(id));
  }
  if (s->mech == SASL_MECH_GSSAPI) {
    jc_throw(jc_sec_exception("javax/security/sasl/SaslException", "GSSAPI requires Kerberos credentials", 0));
  }
  jc_throw(jc_sec_exception("javax/security/sasl/SaslException", "Unsupported SASL mechanism", 0));
  return 0;
}

int64_t jc_sasl_client_wrap(int64_t o, int64_t arrObj, int32_t off, int32_t len) {
  sasl_state *s = sasl_of(o);
  if (s->mech != SASL_MECH_PLAIN && s->mech != SASL_MECH_ANONYMOUS) {
    jc_throw(jc_sec_exception("javax/security/sasl/SaslException", "wrapping not supported", 0));
  }
  if (arrObj == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arrObj;
  if (off < 0 || len < 0 || off + len > a->length) jc_throw_aioobe();
  return jc_new_bytes(a->data + off, (size_t)len);
}
int64_t jc_sasl_client_unwrap(int64_t o, int64_t arrObj, int32_t off, int32_t len) {
  return jc_sasl_client_wrap(o, arrObj, off, len);
}

/* SASL server */
int32_t jc_sasl_server_isComplete(int64_t o) { return sasl_of(o)->complete != 0; }
int64_t jc_sasl_server_getMechanismName(int64_t o) { return sasl_of(o)->mech_name; }
int64_t jc_sasl_server_getNegotiatedProperty(int64_t o, int64_t key) {
  sasl_state *s = sasl_of(o);
  if (s->negotiated == 0 || key == 0) return 0;
  return jc_map_get(s->negotiated, key);
}
void jc_sasl_server_dispose(int64_t o) { sasl_of(o)->disposed = 1; }
int64_t jc_sasl_server_getAuthorizationID(int64_t o) { return sasl_of(o)->authz_id; }
int64_t jc_sasl_server_wrap(int64_t o, int64_t arrObj, int32_t off, int32_t len) { return jc_sasl_client_wrap(o, arrObj, off, len); }
int64_t jc_sasl_server_unwrap(int64_t o, int64_t arrObj, int32_t off, int32_t len) { return jc_sasl_client_wrap(o, arrObj, off, len); }

int64_t jc_sasl_server_evaluateResponse(int64_t o, int64_t respObj) {
  sasl_state *s = sasl_of(o);
  if (s->disposed) jc_throw(jc_sec_exception("javax/security/sasl/SaslException", "server disposed", 0));
  if (s->mech == SASL_MECH_PLAIN) {
    if (respObj == 0) {
      jc_throw(jc_sec_exception("javax/security/sasl/SaslException", "PLAIN response is null", 0));
    }
    jc_array *a = (jc_array *)(intptr_t)respObj;
    const char *data = (const char *)a->data;
    int32_t len = a->length;
    int32_t n1 = -1, n2 = -1;
    for (int32_t i = 0; i < len; i++) {
      if (data[i] == 0) {
        if (n1 < 0) n1 = i;
        else if (n2 < 0) { n2 = i; break; }
      }
    }
    if (n1 < 0 || n2 < 0) {
      jc_throw(jc_sec_exception("javax/security/sasl/SaslException", "Invalid PLAIN response", 0));
      return 0;
    }
    char *authz = (char *)GC_MALLOC((size_t)n1 + 1);
    memcpy(authz, data, (size_t)n1); authz[n1] = 0;
    int32_t ulen = n2 - n1 - 1;
    char *user = (char *)GC_MALLOC((size_t)ulen + 1);
    memcpy(user, data + n1 + 1, (size_t)ulen); user[ulen] = 0;
    int64_t authnObj = jc_cstr(user);
    int64_t authzObj = n1 > 0 ? jc_cstr(authz) : authnObj;
    int64_t ac = jc_sec_new_obj("javax/security/sasl/AuthorizeCallback");
    jc_sasl_authorizecb_init(ac, authnObj, authzObj);
    if (s->handler != 0) {
      int64_t cbs[1] = {ac};
      int64_t exc = 0;
      int rc = jc_sec_invoke_callback(s->handler, cbs, 1, &exc);
      if (rc == 0) sasl_callback_fail(exc);
      if (rc < 0) jc_throw(jc_sec_exception("javax/security/sasl/SaslException", "CallbackHandler failed", 0));
    }
    if (!jc_sasl_authorizecb_isAuthorized(ac)) {
      jc_throw(jc_sec_exception("javax/security/sasl/SaslException", "Authorization failed", 0));
    }
    int64_t aid = jc_sasl_authorizecb_getAuthorizedID(ac);
    s->authn_id = authnObj;
    s->authz_id = aid != 0 ? aid : authnObj;
    s->complete = 1;
    return jc_new_bytes("", 0);
  }
  if (s->mech == SASL_MECH_ANONYMOUS) {
    s->complete = 1;
    return jc_new_bytes("", 0);
  }
  if (s->mech == SASL_MECH_CRAM_MD5) {
    if (s->step == 0) {
      char challenge[64];
      int64_t now = (int64_t)time(NULL);
      uint32_t nonce = 0;
      jc_random_bytes((uint8_t *)&nonce, sizeof nonce);
      snprintf(challenge, sizeof challenge, "<%lld.%lu@localhost>", (long long)now, (unsigned long)nonce);
      s->challenge = jc_new_bytes(challenge, strlen(challenge));
      s->step = 1;
      return s->challenge;
    }
    if (respObj == 0) jc_throw(jc_sec_exception("javax/security/sasl/SaslException", "CRAM-MD5 response is null", 0));
    jc_array *ra = (jc_array *)(intptr_t)respObj;
    char *resp = (char *)GC_MALLOC((size_t)ra->length + 1);
    if (ra->length) memcpy(resp, ra->data, (size_t)ra->length);
    resp[ra->length] = 0;
    char *sp = strchr(resp, ' ');
    if (!sp) {
      jc_throw(jc_sec_exception("javax/security/sasl/SaslException", "Invalid CRAM-MD5 response", 0));
      return 0;
    }
    *sp = 0;
    const char *gotHex = sp + 1;
    int64_t cbUser = 0; char *pass = NULL; size_t plen = 0;
    sasl_get_credentials(s, &cbUser, &pass, &plen);
    (void)cbUser;
    jc_array *ch = (jc_array *)(intptr_t)s->challenge;
    uint8_t digest[16];
    jc_hmac_data(JC_HASH_MD5, pass, plen, (const uint8_t *)ch->data, (size_t)ch->length, digest);
    static const char HEX[] = "0123456789abcdef";
    char expect[33];
    for (int i = 0; i < 16; i++) { expect[i*2] = HEX[digest[i] >> 4]; expect[i*2+1] = HEX[digest[i] & 15]; }
    expect[32] = 0;
    if (strcasecmp(gotHex, expect) != 0) {
      jc_throw(jc_sec_exception("javax/security/sasl/SaslException", "Authentication failed", 0));
      return 0;
    }
    int64_t authnObj = jc_cstr(resp);
    int64_t ac = jc_sec_new_obj("javax/security/sasl/AuthorizeCallback");
    jc_sasl_authorizecb_init(ac, authnObj, authnObj);
    if (s->handler != 0) {
      int64_t cbs[1] = {ac};
      int64_t exc = 0;
      int rc = jc_sec_invoke_callback(s->handler, cbs, 1, &exc);
      if (rc == 0) sasl_callback_fail(exc);
      if (rc < 0) jc_throw(jc_sec_exception("javax/security/sasl/SaslException", "CallbackHandler failed", 0));
    }
    if (!jc_sasl_authorizecb_isAuthorized(ac)) {
      jc_throw(jc_sec_exception("javax/security/sasl/SaslException", "Authorization failed", 0));
    }
    int64_t aid = jc_sasl_authorizecb_getAuthorizedID(ac);
    s->authn_id = authnObj;
    s->authz_id = aid != 0 ? aid : authnObj;
    s->complete = 1;
    return 0;
  }
  if (s->mech == SASL_MECH_GSSAPI) {
    jc_throw(jc_sec_exception("javax/security/sasl/SaslException", "GSSAPI requires Kerberos credentials", 0));
  }
  jc_throw(jc_sec_exception("javax/security/sasl/SaslException", "Unsupported SASL mechanism", 0));
  return 0;
}

static int64_t sasl_factory_enum(int server) {
  (void)server;
  int64_t list = jc_sec_new_obj("java/util/ArrayList");
  if (list) jc_list_init(list);
  int64_t f = jc_sec_new_obj("jc/SaslFactoryImpl");
  if (f) *(int64_t *)((char *)(intptr_t)f + 8) = 1;
  if (list && f) jc_list_add(list, f);
  int64_t en = jc_sec_new_obj("jc/EntryEnum");
  if (en) { *(int64_t *)((char *)(intptr_t)en + 8) = list; *(int32_t *)((char *)(intptr_t)en + 16) = 0; }
  return en;
}
int64_t jc_sasl_client_factories(void) { return sasl_factory_enum(0); }
int64_t jc_sasl_server_factories(void) { return sasl_factory_enum(1); }

/* AuthorizeCallback */
typedef struct authz_cb_state {
  int64_t authn;
  int64_t authz;
  int64_t authorized_id;
  int32_t authorized;
} authz_cb_state;
static authz_cb_state *authz_cb_of(int64_t o) {
  if (!o) jc_throw_null();
  authz_cb_state *s = *(authz_cb_state **)((char *)(intptr_t)o + 8);
  if (!s) jc_throw_null();
  return s;
}
void jc_sasl_authorizecb_init(int64_t o, int64_t authn, int64_t authz) {
  authz_cb_state *s = (authz_cb_state *)GC_MALLOC(sizeof(authz_cb_state));
  s->authn = authn; s->authz = authz; s->authorized_id = 0; s->authorized = 0;
  *(authz_cb_state **)((char *)(intptr_t)o + 8) = s;
}
int64_t jc_sasl_authorizecb_getAuthn(int64_t o) { return authz_cb_of(o)->authn; }
int64_t jc_sasl_authorizecb_getAuthz(int64_t o) { return authz_cb_of(o)->authz; }
void jc_sasl_authorizecb_setAuthorized(int64_t o, int32_t v) { authz_cb_of(o)->authorized = v != 0; }
int32_t jc_sasl_authorizecb_isAuthorized(int64_t o) { return authz_cb_of(o)->authorized; }
void jc_sasl_authorizecb_setAuthorizedID(int64_t o, int64_t v) { authz_cb_of(o)->authorized_id = v; }
int64_t jc_sasl_authorizecb_getAuthorizedID(int64_t o) { return authz_cb_of(o)->authorized_id; }

/* ------------------------------------------------------ Kerberos surface */

typedef struct krb_principal_state {
  int64_t name;
  int64_t realm;
  int64_t principal;
  int32_t type;
} krb_principal_state;
static krb_principal_state *krb_principal_of(int64_t o) {
  if (!o) jc_throw_null();
  krb_principal_state *s = *(krb_principal_state **)((char *)(intptr_t)o + 8);
  if (!s) jc_throw_null();
  return s;
}
static int64_t krb_default_realm(void) {
  int64_t prop = jc_system_getProperty(jc_cstr("java.security.krb5.realm"));
  if (prop != 0 && jc_str_length(prop) > 0) return prop;
  const char *env = getenv("KRB5_REALM");
  if (env && *env) return jc_cstr(env);
  return jc_cstr("");
}
void jc_krb_principal_init(int64_t o, int64_t nameStr, int32_t type) {
  if (nameStr == 0) jc_throw_null();
  char *full = jc_utf8(nameStr);
  char *at = strrchr(full, '@');
  char *pname = (char *)GC_MALLOC(strlen(full) + 1);
  int64_t realm;
  if (at != NULL) {
    size_t pl = (size_t)(at - full);
    memcpy(pname, full, pl); pname[pl] = 0;
    realm = jc_cstr(at + 1);
  } else {
    strcpy(pname, full);
    realm = krb_default_realm();
  }
  krb_principal_state *s = (krb_principal_state *)GC_MALLOC(sizeof(krb_principal_state));
  s->principal = jc_cstr(pname);
  s->realm = realm;
  s->type = type;
  char *rn = jc_utf8(realm);
  size_t blen = strlen(pname) + 1 + (rn ? strlen(rn) : 0);
  char *combined = (char *)GC_MALLOC(blen + 1);
  snprintf(combined, blen + 1, "%s@%s", pname, rn ? rn : "");
  s->name = jc_cstr(combined);
  *(krb_principal_state **)((char *)(intptr_t)o + 8) = s;
}
int64_t jc_krb_principal_getName(int64_t o) { return krb_principal_of(o)->name; }
int64_t jc_krb_principal_getRealm(int64_t o) { return krb_principal_of(o)->realm; }
int32_t jc_krb_principal_getNameType(int64_t o) { return krb_principal_of(o)->type; }
int64_t jc_krb_principal_toString(int64_t o) { return krb_principal_of(o)->name; }
int32_t jc_krb_principal_equals(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (a == 0 || b == 0) return 0;
  jc_class *ak = jc_class_of(a), *bk = jc_class_of(b);
  if (!ak || !bk || strcmp(ak->name, bk->name) != 0) return 0;
  return jc_str_equals(krb_principal_of(a)->name, krb_principal_of(b)->name);
}
int32_t jc_krb_principal_hashCode(int64_t o) { return jc_str_hashCode(krb_principal_of(o)->name); }

typedef struct krb_key_state {
  int64_t principal;
  int64_t key;
  int32_t key_type;
  int32_t version;
  int32_t destroyed;
} krb_key_state;
static krb_key_state *krb_key_of(int64_t o) {
  if (!o) jc_throw_null();
  krb_key_state *s = *(krb_key_state **)((char *)(intptr_t)o + 8);
  if (!s) jc_throw_null();
  return s;
}
static const char *krb_key_alg(int32_t type) {
  switch (type) {
    case 1: return "des-cbc-md5";
    case 16: return "des3-cbc-sha1";
    case 17: return "aes128-cts-hmac-sha1-96";
    case 18: return "aes256-cts-hmac-sha1-96";
    case 23: return "arc-four-hmac-md5";
  }
  return "unknown";
}
void jc_krb_key_init_raw(int64_t o, int64_t principal, int64_t keyArr, int32_t type, int32_t version) {
  krb_key_state *s = (krb_key_state *)GC_MALLOC(sizeof(krb_key_state));
  s->principal = principal; s->key = keyArr; s->key_type = type; s->version = version;
  *(krb_key_state **)((char *)(intptr_t)o + 8) = s;
}
void jc_krb_key_init_pass(int64_t o, int64_t principal, int64_t chars, int64_t algStr) {
  size_t len = 0;
  char *bytes = chars_utf8(chars, &len);
  krb_key_state *s = (krb_key_state *)GC_MALLOC(sizeof(krb_key_state));
  s->principal = principal;
  s->key = jc_new_bytes(bytes ? bytes : "", len);
  const char *alg = algStr ? jc_utf8(algStr) : "AES256";
  s->key_type = alg && strstr(alg, "128") ? 17 : 18;
  s->version = 0;
  *(krb_key_state **)((char *)(intptr_t)o + 8) = s;
}
int64_t jc_krb_key_getAlgorithm(int64_t o) { return jc_cstr(krb_key_alg(krb_key_of(o)->key_type)); }
int64_t jc_krb_key_getFormat(int64_t o) { (void)o; return jc_cstr("RAW"); }
int64_t jc_krb_key_getEncoded(int64_t o) {
  krb_key_state *s = krb_key_of(o);
  if (s->destroyed) jc_throw_class(jc_class_for_name("java/lang/IllegalStateException"), "This key is no longer valid");
  if (s->key == 0) return 0;
  jc_array *a = (jc_array *)(intptr_t)s->key;
  return jc_new_bytes(a->data, (size_t)a->length);
}
int32_t jc_krb_key_getKeyType(int64_t o) { return krb_key_of(o)->key_type; }
int32_t jc_krb_key_getVersion(int64_t o) { return krb_key_of(o)->version; }
int64_t jc_krb_key_getPrincipal(int64_t o) { return krb_key_of(o)->principal; }
void jc_krb_key_destroy(int64_t o) { krb_key_of(o)->destroyed = 1; }
int32_t jc_krb_key_isDestroyed(int64_t o) { return krb_key_of(o)->destroyed; }
int64_t jc_krb_key_toString(int64_t o) {
  krb_key_state *s = krb_key_of(o);
  char buf[128];
  snprintf(buf, sizeof buf, "KerberosKey algorithm=%s keyType=%d version=%d", krb_key_alg(s->key_type), s->key_type, s->version);
  return jc_cstr(buf);
}

typedef struct krb_ticket_state {
  int64_t encoded, client, server, session_key, flags;
  int64_t auth_time, start_time, end_time, renew_till, addresses;
  int32_t key_type;
  int32_t destroyed;
} krb_ticket_state;
static krb_ticket_state *krb_ticket_of(int64_t o) {
  if (!o) jc_throw_null();
  krb_ticket_state *s = *(krb_ticket_state **)((char *)(intptr_t)o + 8);
  if (!s) jc_throw_null();
  return s;
}
void jc_krb_ticket_init(int64_t o, int64_t encoded, int64_t client, int64_t server,
                        int64_t session_key, int32_t key_type, int64_t flags,
                        int64_t auth_time, int64_t start_time, int64_t end_time,
                        int64_t renew_till, int64_t addresses) {
  krb_ticket_state *s = (krb_ticket_state *)GC_MALLOC(sizeof(krb_ticket_state));
  s->encoded = encoded; s->client = client; s->server = server;
  s->session_key = session_key; s->key_type = key_type; s->flags = flags;
  s->auth_time = auth_time; s->start_time = start_time; s->end_time = end_time;
  s->renew_till = renew_till; s->addresses = addresses;
  *(krb_ticket_state **)((char *)(intptr_t)o + 8) = s;
}
int64_t jc_krb_ticket_getClient(int64_t o) { return krb_ticket_of(o)->client; }
int64_t jc_krb_ticket_getServer(int64_t o) { return krb_ticket_of(o)->server; }
int64_t jc_krb_ticket_getSessionKey(int64_t o) {
  krb_ticket_state *s = krb_ticket_of(o);
  if (s->session_key == 0) return 0;
  jc_array *a = (jc_array *)(intptr_t)s->session_key;
  return jc_key_secret_obj((const uint8_t *)a->data, (size_t)a->length, krb_key_alg(s->key_type));
}
int32_t jc_krb_ticket_getSessionKeyType(int64_t o) { return krb_ticket_of(o)->key_type; }
int32_t jc_krb_ticket_isInitial(int64_t o) {
  krb_ticket_state *s = krb_ticket_of(o);
  if (!s || s->destroyed || s->flags == 0) return 0;
  jc_class *ak = jc_class_of(s->flags);
  if (ak && ak->name && strcmp(ak->name, "[Z") == 0) {
    jc_array *a = (jc_array *)(intptr_t)s->flags;
    return a->length > 0 && ((uint8_t *)a->data)[0] != 0;
  }
  return 0;
}
int64_t jc_krb_ticket_getFlags(int64_t o) { return krb_ticket_of(o)->flags; }
int64_t jc_krb_ticket_getAuthTime(int64_t o) { return krb_ticket_of(o)->auth_time; }
int64_t jc_krb_ticket_getStartTime(int64_t o) { return krb_ticket_of(o)->start_time; }
int64_t jc_krb_ticket_getEndTime(int64_t o) { return krb_ticket_of(o)->end_time; }
int64_t jc_krb_ticket_getRenewTill(int64_t o) { return krb_ticket_of(o)->renew_till; }
int64_t jc_krb_ticket_getClientAddresses(int64_t o) { return krb_ticket_of(o)->addresses; }
int64_t jc_krb_ticket_getEncoded(int64_t o) {
  krb_ticket_state *s = krb_ticket_of(o);
  if (s->destroyed || s->encoded == 0) return 0;
  jc_array *a = (jc_array *)(intptr_t)s->encoded;
  return jc_new_bytes(a->data, (size_t)a->length);
}
int32_t krb_date_after_now_ms(int64_t dateObj) {
  if (dateObj == 0) return -1;
  jc_class *dk = jc_class_for_name("java/util/Date");
  if (dk == NULL || !jc_instanceof(dateObj, dk)) return -1;
  int64_t v = (int64_t)*(int64_t *)((char *)(intptr_t)dateObj + 8);
  return v >= (int64_t)time(NULL) * 1000 ? 1 : 0;
}
int32_t jc_krb_ticket_isValid(int64_t o) {
  krb_ticket_state *s = krb_ticket_of(o);
  if (s->destroyed) return 0;
  if (s->start_time != 0 && krb_date_after_now_ms(s->start_time) == 0) return 0;
  if (s->end_time != 0 && krb_date_after_now_ms(s->end_time) == 0) return 0;
  return 1;
}
int32_t jc_krb_ticket_isDestroyed(int64_t o) { return krb_ticket_of(o)->destroyed; }
void jc_krb_ticket_destroy(int64_t o) { krb_ticket_of(o)->destroyed = 1; }
void jc_krb_ticket_refresh(int64_t o) { (void)o; }
int32_t jc_krb_ticket_isCurrent(int64_t o) { return jc_krb_ticket_isValid(o); }
int64_t jc_krb_ticket_toString(int64_t o) {
  krb_ticket_state *s = krb_ticket_of(o);
  if (s->destroyed) return jc_cstr("KerberosTicket (destroyed)");
  int64_t sb = jc_sb_new();
  jc_sb_append_str(sb, jc_cstr("KerberosTicket:\n\tClient: "));
  if (s->client) jc_sb_append_str(sb, jc_obj_toString(s->client));
  jc_sb_append_str(sb, jc_cstr("\n\tServer: "));
  if (s->server) jc_sb_append_str(sb, jc_obj_toString(s->server));
  return jc_sb_to_string(sb);
}

/* KeyTab minimal surface */
typedef struct keytab_state { int64_t file; } keytab_state;
static keytab_state *keytab_of(int64_t o) {
  if (!o) jc_throw_null();
  keytab_state *s = *(keytab_state **)((char *)(intptr_t)o + 8);
  if (!s) jc_throw_null();
  return s;
}
static int64_t keytab_new(int64_t file) {
  int64_t o = jc_sec_new_obj("javax/security/auth/kerberos/KeyTab");
  keytab_state *s = (keytab_state *)GC_MALLOC(sizeof(keytab_state));
  s->file = file;
  *(keytab_state **)((char *)(intptr_t)o + 8) = s;
  return o;
}
int64_t jc_krb_keytab_getInstance(void) { return keytab_new(0); }
int64_t jc_krb_keytab_getInstance_file(int64_t file) { return keytab_new(file); }
int32_t jc_krb_keytab_exists(int64_t o) {
  keytab_state *s = keytab_of(o);
  if (s->file == 0) return 0;
  void *fn = jc_sec_method(s->file, "java/io/File", "getPath", "()Ljava/lang/String;");
  if (fn == NULL) return 0;
  int64_t args[1] = {s->file}, res = 0, exc = 0;
  if (jc_java_call_caught(fn, 1, args, 1, &res, &exc) != 0 || res == 0) return 0;
  char *path = jc_utf8(res);
  FILE *f = path ? jc_sys_fopen(path, "rb") : NULL;
  if (!f) return 0;
  fclose(f);
  return 1;
}
int64_t jc_krb_keytab_getKeys(int64_t o, int64_t principal) {
  (void)o; (void)principal;
  jc_class *ak = jc_class_for_name("[Ljavax/security/auth/kerberos/KerberosKey;");
  if (!ak) return 0;
  return (int64_t)(intptr_t)jc_newarray(ak, 0, 8);
}
int64_t jc_krb_keytab_getPrincipals(int64_t o) {
  (void)o;
  int64_t s = jc_sec_new_obj("java/util/HashSet");
  if (s) jc_hashset_init(s);
  return s;
}
int32_t jc_krb_keytab_deleteEntry(int64_t o, int64_t principal) { (void)o; (void)principal; return 0; }
int64_t jc_krb_keytab_toString(int64_t o) {
  keytab_state *s = keytab_of(o);
  if (s->file != 0) {
    int64_t sb = jc_sb_new();
    jc_sb_append_str(sb, jc_cstr("KeyTab["));
    jc_sb_append_str(sb, jc_obj_toString(s->file));
    jc_sb_append_char(sb, ']');
    return jc_sb_to_string(sb);
  }
  return jc_cstr("KeyTab[default]");
}

/* ----------------------------------------------------------- GSS / OID */

typedef struct oid_state { int64_t str; int64_t der; } oid_state;
static oid_state *oid_of(int64_t o) {
  if (!o) jc_throw_null();
  oid_state *s = *(oid_state **)((char *)(intptr_t)o + 8);
  if (!s) jc_throw_null();
  return s;
}
static void gss_throw_major(int32_t major, int32_t minor, const char *msg) {
  jc_class *k = jc_class_for_name("org/ietf/jgss/GSSException");
  if (!k) k = jc_class_for_name("java/lang/Exception");
  jc_object *o = (jc_object *)jc_alloc(k);
  if (strcmp(k->name, "org/ietf/jgss/GSSException") == 0) jc_gss_exc_init((int64_t)(intptr_t)o, major, minor, msg ? jc_cstr(msg) : 0);
  else jc_throwable_init((int64_t)(intptr_t)o, jc_cstr(msg ? msg : "GSS error"));
  jc_throw((int64_t)(intptr_t)o);
}
static uint16_t gss_rd16(const uint8_t *p) { return (uint16_t)(((uint16_t)p[0] << 8) | p[1]); }
static uint32_t gss_rd32(const uint8_t *p) {
  return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}
static void gss_put_u16(JcBuf *b, uint32_t v) { jc_buf_byte(b, (uint8_t)(v >> 8)); jc_buf_byte(b, (uint8_t)v); }
static void gss_sha256(const void *data, size_t len, uint8_t out[32]) {
  jc_hash_data(JC_HASH_SHA256, data, len, out);
}
static void gss_hmac(const uint8_t *key, size_t klen, const void *data, size_t len, uint8_t out[32]) {
  jc_hmac_data(JC_HASH_SHA256, key, klen, data, len, out);
}
static int gss_hmac_ok(const uint8_t *key, size_t klen, const void *data, size_t len,
                       const uint8_t *mac, size_t maclen) {
  if (maclen != 32) return 0;
  uint8_t out[32];
  gss_hmac(key, klen, data, len, out);
  uint8_t diff = 0;
  for (int i = 0; i < 32; i++) diff |= (uint8_t)(out[i] ^ mac[i]);
  return diff == 0;
}
static const uint8_t *gss_local_key(void) {
  static const uint8_t key[32] = {
    0x4a, 0x43, 0x2d, 0x47, 0x53, 0x53, 0x2d, 0x4b, 0x45, 0x52, 0x42, 0x45, 0x52, 0x4f, 0x53, 0x2d,
    0x4c, 0x4f, 0x43, 0x41, 0x4c, 0x2d, 0x4b, 0x45, 0x59, 0x2d, 0x32, 0x30, 0x32, 0x36, 0x21, 0x01
  };
  return key;
}
static uint8_t *oid_content_from_str(const char *s, size_t *outLen) {
  JcBuf b = {0};
  const char *p = s;
  uint64_t first = 0, second = 0;
  int part = 0;
  while (*p) {
    const char *dot = strchr(p, '.');
    size_t n = dot ? (size_t)(dot - p) : strlen(p);
    char numbuf[32];
    if (n >= sizeof numbuf) n = sizeof numbuf - 1;
    memcpy(numbuf, p, n); numbuf[n] = 0;
    uint64_t v = strtoull(numbuf, NULL, 10);
    if (part == 0) first = v;
    else if (part == 1) second = v;
    else {
      uint8_t tmp[16]; int k = 0;
      tmp[k++] = (uint8_t)(v & 0x7F);
      v >>= 7;
      while (v > 0) { tmp[k++] = (uint8_t)((v & 0x7F) | 0x80); v >>= 7; }
      while (k > 0) jc_buf_byte(&b, tmp[--k]);
    }
    part++;
    if (!dot) break;
    p = dot + 1;
  }
  if (part < 2) { second = 0; }
  uint64_t combined = first * 40 + second;
  JcBuf out = {0};
  uint8_t tmp[16]; int k = 0;
  tmp[k++] = (uint8_t)(combined & 0x7F);
  combined >>= 7;
  while (combined > 0) { tmp[k++] = (uint8_t)((combined & 0x7F) | 0x80); combined >>= 7; }
  while (k > 0) jc_buf_byte(&out, tmp[--k]);
  if (b.len > 0) jc_buf_put(&out, b.data, b.len);
  *outLen = out.len;
  return out.data;
}
static char *oid_str_from_content(const uint8_t *p, size_t n) {
  JcBuf out = {0};
  char tmp[32];
  if (n == 0) return (char *)GC_MALLOC(1);
  uint32_t first = p[0];
  uint32_t a = first / 40, b = first % 40;
  if (first >= 80) { a = 2; b = first - 80; }
  snprintf(tmp, sizeof tmp, "%u.%u", a, b);
  jc_buf_put(&out, tmp, strlen(tmp));
  uint64_t v = 0;
  for (size_t i = 1; i < n; i++) {
    v = (v << 7) | (p[i] & 0x7F);
    if (!(p[i] & 0x80)) {
      snprintf(tmp, sizeof tmp, ".%llu", (unsigned long long)v);
      jc_buf_put(&out, tmp, strlen(tmp));
      v = 0;
    }
  }
  char *r = (char *)GC_MALLOC(out.len + 1);
  if (out.len) memcpy(r, out.data, out.len);
  r[out.len] = 0;
  return r;
}
static int64_t oid_new_from_text(const char *text) {
  size_t clen = 0;
  uint8_t *content = oid_content_from_str(text, &clen);
  JcBuf der = {0};
  jc_der_tlv(&der, 0x06, content, clen);
  int64_t o = jc_sec_new_obj("org/ietf/jgss/Oid");
  oid_state *s = (oid_state *)GC_MALLOC(sizeof(oid_state));
  s->str = jc_cstr(oid_str_from_content(content, clen));
  s->der = jc_new_bytes(der.data, der.len);
  *(oid_state **)((char *)(intptr_t)o + 8) = s;
  return o;
}
void jc_gss_oid_init_str(int64_t o, int64_t strObj) {
  if (strObj == 0) jc_throw_null();
  char *s = jc_utf8(strObj);
  size_t clen = 0;
  uint8_t *content = oid_content_from_str(s, &clen);
  JcBuf der = {0};
  jc_der_tlv(&der, 0x06, content, clen);
  oid_state *st = (oid_state *)GC_MALLOC(sizeof(oid_state));
  st->str = jc_cstr(oid_str_from_content(content, clen));
  st->der = jc_new_bytes(der.data, der.len);
  *(oid_state **)((char *)(intptr_t)o + 8) = st;
}
void jc_gss_oid_init_der(int64_t o, int64_t arrObj) {
  if (arrObj == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arrObj;
  const uint8_t *p = (const uint8_t *)a->data;
  size_t n = (size_t)a->length;
  size_t off = 0;
  const uint8_t *val; size_t vl;
  if (!jc_der_expect(p, n, &off, 0x06, &val, &vl) || off != n) {
    gss_throw_major(3, 0, "Invalid DER OID");
    return;
  }
  oid_state *st = (oid_state *)GC_MALLOC(sizeof(oid_state));
  st->str = jc_cstr(oid_str_from_content(val, vl));
  JcBuf der = {0};
  jc_der_tlv(&der, 0x06, val, vl);
  st->der = jc_new_bytes(der.data, der.len);
  *(oid_state **)((char *)(intptr_t)o + 8) = st;
}
void jc_gss_oid_init_stream(int64_t o, int64_t in) {
  if (in == 0) jc_throw_null();
  void *fn = jc_sec_method(in, "java/io/InputStream", "readAllBytes", "()[B");
  if (fn == NULL) gss_throw_major(3, 0, "Cannot read OID stream");
  int64_t args[1] = {in}, res = 0, exc = 0;
  int rc = jc_java_call_caught(fn, 1, args, 1, &res, &exc);
  if (exc != 0) jc_throw(exc);
  if (rc != 0 || res == 0) { gss_throw_major(3, 0, "Cannot read OID stream"); return; }
  jc_gss_oid_init_der(o, res);
}
int64_t jc_gss_oid_toString(int64_t o) { return oid_of(o)->str; }
int64_t jc_gss_oid_getDER(int64_t o) {
  oid_state *s = oid_of(o);
  jc_array *a = (jc_array *)(intptr_t)s->der;
  return jc_new_bytes(a->data, (size_t)a->length);
}
int32_t jc_gss_oid_equals(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (a == 0 || b == 0) return 0;
  jc_class *ak = jc_class_of(a), *bk = jc_class_of(b);
  if (!ak || !bk || strcmp(ak->name, bk->name) != 0) return 0;
  jc_array *x = (jc_array *)(intptr_t)oid_of(a)->der;
  jc_array *y = (jc_array *)(intptr_t)oid_of(b)->der;
  return x->length == y->length && memcmp(x->data, y->data, (size_t)x->length) == 0;
}
int32_t jc_gss_oid_hashCode(int64_t o) {
  jc_array *a = (jc_array *)(intptr_t)oid_of(o)->der;
  uint32_t h = 0;
  for (int32_t i = 0; i < a->length; i++) h = h * 31 + ((uint8_t *)a->data)[i];
  return (int32_t)h;
}
int32_t jc_gss_oid_containedIn(int64_t o, int64_t arrObj) {
  if (arrObj == 0) return 0;
  jc_array *a = (jc_array *)(intptr_t)arrObj;
  for (int32_t i = 0; i < a->length; i++) {
    int64_t x = *(int64_t *)(a->data + (size_t)i * 8);
    if (x != 0 && jc_gss_oid_equals(o, x)) return 1;
  }
  return 0;
}

/* GSSException state */
typedef struct gss_exc_state { int32_t major, minor; int64_t minor_msg; } gss_exc_state;
static gss_exc_state *gss_exc_of(int64_t o) {
  if (!o) jc_throw_null();
  gss_exc_state *s = *(gss_exc_state **)((char *)((char *)(intptr_t)o + 40));
  if (!s) {
    s = (gss_exc_state *)GC_MALLOC(sizeof(gss_exc_state));
    *(gss_exc_state **)((char *)((intptr_t)o + 40)) = s;
  }
  return s;
}
void jc_gss_exc_init(int64_t o, int32_t major, int32_t minor, int64_t msg) {
  jc_throwable_init(o, msg);
  gss_exc_state *s = (gss_exc_state *)GC_MALLOC(sizeof(gss_exc_state));
  s->major = major; s->minor = minor;
  *(gss_exc_state **)((char *)((intptr_t)o + 40)) = s;
}
void jc_gss_exc_init1(int64_t o, int32_t major) { jc_gss_exc_init(o, major, 0, 0); }
int32_t jc_gss_exc_getMajor(int64_t o) { return gss_exc_of(o)->major; }
int32_t jc_gss_exc_getMinor(int64_t o) { return gss_exc_of(o)->minor; }
void jc_gss_exc_setMinor(int64_t o, int32_t minor, int64_t msg) {
  gss_exc_state *s = gss_exc_of(o);
  s->minor = minor; s->minor_msg = msg;
}
int64_t jc_gss_exc_getMajorString(int64_t o) {
  static const char *names[] = {
    "BAD_BINDINGS", "BAD_MECH", "BAD_NAME", "BAD_NAMETYPE", "BAD_STATUS", "BAD_MIC",
    "CONTEXT_EXPIRED", "CREDENTIALS_EXPIRED", "DEFECTIVE_CREDENTIAL", "DEFECTIVE_TOKEN",
    "FAILURE", "NO_CONTEXT", "NO_CRED", "BAD_QOP", "UNAUTHORIZED", "UNAVAILABLE",
    "DUPLICATE_ELEMENT", "NAME_NOT_MN", "DUPLICATE_TOKEN", "OLD_TOKEN", "UNSEQ_TOKEN", "GAP_TOKEN"
  };
  int32_t m = gss_exc_of(o)->major;
  if (m >= 1 && m <= (int32_t)(sizeof names / sizeof names[0])) return jc_cstr(names[m - 1]);
  return jc_cstr("UNKNOWN");
}
int64_t jc_gss_exc_getMinorString(int64_t o) { return gss_exc_of(o)->minor_msg; }
int64_t jc_gss_exc_toString(int64_t o) {
  int64_t sb = jc_sb_new();
  jc_sb_append_str(sb, jc_cstr("GSSException: "));
  int64_t msg = jc_throwable_getMessage(o);
  if (msg != 0) jc_sb_append_str(sb, msg);
  return jc_sb_to_string(sb);
}

/* MessageProp */
typedef struct msgprop_state {
  int32_t qop, privacy;
  int32_t dup, old, unseq, gap, minor_status;
  int64_t minor_string;
} msgprop_state;
static msgprop_state *msgprop_of(int64_t o) {
  if (!o) jc_throw_null();
  msgprop_state *s = *(msgprop_state **)((char *)((intptr_t)o + 8));
  if (!s) jc_throw_null();
  return s;
}
void jc_gss_msgprop_init(int64_t o, int32_t qop, int32_t privacy) {
  msgprop_state *s = (msgprop_state *)GC_MALLOC(sizeof(msgprop_state));
  memset(s, 0, sizeof *s);
  s->qop = qop; s->privacy = privacy != 0;
  *(msgprop_state **)((char *)((intptr_t)o + 8)) = s;
}
int32_t jc_gss_msgprop_getQOP(int64_t o) { return msgprop_of(o)->qop; }
int32_t jc_gss_msgprop_getPrivacy(int64_t o) { return msgprop_of(o)->privacy; }
void jc_gss_msgprop_setQOP(int64_t o, int32_t v) { msgprop_of(o)->qop = v; }
void jc_gss_msgprop_setPrivacy(int64_t o, int32_t v) { msgprop_of(o)->privacy = v != 0; }
int32_t jc_gss_msgprop_isDuplicate(int64_t o) { return msgprop_of(o)->dup; }
int32_t jc_gss_msgprop_isOld(int64_t o) { return msgprop_of(o)->old; }
int32_t jc_gss_msgprop_isUnseq(int64_t o) { return msgprop_of(o)->unseq; }
int32_t jc_gss_msgprop_isGap(int64_t o) { return msgprop_of(o)->gap; }
int32_t jc_gss_msgprop_getMinorStatus(int64_t o) { return msgprop_of(o)->minor_status; }
int64_t jc_gss_msgprop_getMinorString(int64_t o) { return msgprop_of(o)->minor_string; }
void jc_gss_msgprop_setSupplementary(int64_t o, int32_t dup, int32_t old, int32_t unseq,
                                     int32_t gap, int32_t minor_status, int64_t minor_string) {
  msgprop_state *s = msgprop_of(o);
  s->dup = dup != 0; s->old = old != 0; s->unseq = unseq != 0; s->gap = gap != 0;
  s->minor_status = minor_status; s->minor_string = minor_string;
}

/* ChannelBinding */
typedef struct cb_state { int64_t initiator, acceptor, data; } cb_state;
static cb_state *cb_of(int64_t o) {
  if (!o) jc_throw_null();
  cb_state *s = *(cb_state **)((char *)((intptr_t)o + 8));
  if (!s) jc_throw_null();
  return s;
}
void jc_gss_channelbinding_init(int64_t o, int64_t initiator, int64_t acceptor, int64_t data) {
  cb_state *s = (cb_state *)GC_MALLOC(sizeof(cb_state));
  s->initiator = initiator; s->acceptor = acceptor; s->data = data;
  *(cb_state **)((char *)(intptr_t)o + 8) = s;
}
void jc_gss_channelbinding_init_bytes(int64_t o, int64_t data) { jc_gss_channelbinding_init(o, 0, 0, data); }
int64_t jc_gss_cb_getInitiator(int64_t o) { return cb_of(o)->initiator; }
int64_t jc_gss_cb_getAcceptor(int64_t o) { return cb_of(o)->acceptor; }
int64_t jc_gss_cb_getData(int64_t o) {
  int64_t d = cb_of(o)->data;
  if (!d) return 0;
  jc_array *a = (jc_array *)(intptr_t)d;
  return jc_new_bytes(a->data, (size_t)a->length);
}
static int gss_cb_data_equal(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (a == 0 || b == 0) return 0;
  jc_array *x = (jc_array *)(intptr_t)a, *y = (jc_array *)(intptr_t)b;
  return x->length == y->length && (x->length == 0 || memcmp(x->data, y->data, (size_t)x->length) == 0);
}
int32_t jc_gss_cb_equals(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (!a || !b) return 0;
  jc_class *ak = jc_class_of(a), *bk = jc_class_of(b);
  if (!ak || !bk || strcmp(ak->name, bk->name) != 0) return 0;
  cb_state *x = cb_of(a), *y = cb_of(b);
  int32_t ia = x->initiator == y->initiator ? 1 : (x->initiator && y->initiator ? jc_sec_obj_equals(x->initiator, y->initiator) : 0);
  int32_t aa = x->acceptor == y->acceptor ? 1 : (x->acceptor && y->acceptor ? jc_sec_obj_equals(x->acceptor, y->acceptor) : 0);
  return ia && aa && gss_cb_data_equal(x->data, y->data);
}
int32_t jc_gss_cb_hashCode(int64_t o) {
  cb_state *s = cb_of(o);
  uint32_t h = 0;
  if (s->initiator) h ^= (uint32_t)jc_obj_hashCode(s->initiator);
  if (s->acceptor) h = h * 31 + (uint32_t)jc_obj_hashCode(s->acceptor);
  if (s->data) {
    jc_array *a = (jc_array *)(intptr_t)s->data;
    for (int32_t i = 0; i < a->length; i++) h = h * 31 + ((uint8_t *)a->data)[i];
  }
  return (int32_t)h;
}

/* GSS names */
static int gss_oid_is(int64_t o, const char *text);
static int gss_mech_supported(int64_t mech);
typedef struct gssname_state { int64_t name; int64_t type; int64_t export_raw; } gssname_state;
static gssname_state *gssname_of(int64_t o) {
  if (!o) jc_throw_null();
  gssname_state *s = *(gssname_state **)((char *)((intptr_t)o + 8));
  if (!s) jc_throw_null();
  return s;
}
static int64_t gssname_new(int64_t name, int64_t type) {
  int64_t o = jc_sec_new_obj("jc/GssNameImpl");
  gssname_state *s = (gssname_state *)GC_MALLOC(sizeof(gssname_state));
  s->name = name; s->type = type; s->export_raw = 0;
  *(gssname_state **)((char *)(intptr_t)o + 8) = s;
  return o;
}
int32_t jc_gss_name_equals(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (!a || !b) return 0;
  jc_class *ak = jc_class_of(a), *bk = jc_class_of(b);
  if (!ak || !bk) return 0;
  if (strcmp(ak->name, "jc/GssNameImpl") != 0 || strcmp(bk->name, "jc/GssNameImpl") != 0) return 0;
  return jc_str_equals(gssname_of(a)->name, gssname_of(b)->name);
}
int32_t jc_gss_name_hashCode(int64_t o) { return jc_str_hashCode(gssname_of(o)->name); }
int64_t jc_gss_name_toString(int64_t o) { return gssname_of(o)->name; }
int64_t jc_gss_name_getStringNameType(int64_t o) { return gssname_of(o)->type; }
int32_t jc_gss_name_isAnonymous(int64_t o) {
  gssname_state *st = gssname_of(o);
  if (st->type != 0 && gss_oid_is(st->type, "1.3.6.1.5.6.3")) return 1;
  int64_t n = st->name;
  return n != 0 && jc_str_length(n) == 0;
}
int32_t jc_gss_name_isMN(int64_t o) { (void)o; return 1; }
int64_t jc_gss_name_export(int64_t o) {
  gssname_state *st = gssname_of(o);
  if (st->export_raw != 0) {
    jc_array *ra = (jc_array *)(intptr_t)st->export_raw;
    return jc_new_bytes(ra->data, (size_t)ra->length);
  }
  int64_t n = st->name;
  char *s = n != 0 ? jc_utf8(n) : "";
  size_t slen = s ? strlen(s) : 0;
  size_t olen = 0;
  uint8_t *ocontent = oid_content_from_str("1.2.840.113554.1.2.2", &olen);
  JcBuf der = {0};
  jc_der_tlv(&der, 0x06, ocontent, olen);
  JcBuf b = {0};
  jc_buf_byte(&b, 0x04);
  jc_buf_byte(&b, 0x01);
  jc_buf_byte(&b, 0x00);
  jc_buf_byte(&b, (uint8_t)der.len);
  jc_buf_put(&b, der.data, der.len);
  jc_buf_u32be(&b, (uint32_t)slen);
  if (slen) jc_buf_put(&b, s, slen);
  return jc_new_bytes(b.data, b.len);
}
int64_t jc_gss_name_canonicalize(int64_t o, int64_t type) {
  if (type != 0 && !gss_mech_supported(type)) gss_throw_major(2, 0, "Unsupported mechanism");
  gssname_state *st = gssname_of(o);
  if (type == 0 || type == st->type) return o;
  return gssname_new(st->name, st->type);
}

typedef struct gssctx_state {
  int64_t mech, src, targ, cred, deleg_cred, channel_binding;
  int32_t established, prot_ready, initiator, disposed, transferable;
  int32_t lifetime;
  int32_t req_mutual, req_replay, req_sequence, req_deleg, req_anon, req_conf, req_integ, req_deleg_policy;
  int32_t cred_deleg, mutual, replay, sequence, anonymity, conf, integ, deleg_policy;
  uint8_t session_key[32];
  int32_t has_key;
  uint32_t send_seq, recv_seq;
  int32_t has_recv;
  int32_t step;
  uint8_t *init_token;
  size_t init_token_len;
  uint8_t cb_hash[32];
  int32_t has_cb;
} gssctx_state;

typedef struct gsscred_entry {
  int64_t name, mech;
  int32_t usage, init_life, accept_life;
} gsscred_entry;
typedef struct gsscred_state {
  gsscred_entry *entries;
  int32_t count, cap, disposed;
} gsscred_state;

static gsscred_state *gsscred_of(int64_t o) {
  if (!o) jc_throw_null();
  gsscred_state *s = *(gsscred_state **)((char *)((intptr_t)o + 8));
  if (!s) jc_throw_null();
  if (s->disposed) gss_throw_major(13, 0, "Credential has been disposed");
  return s;
}
static gssctx_state *gssctx_of(int64_t o) {
  if (!o) jc_throw_null();
  gssctx_state *s = *(gssctx_state **)((char *)((intptr_t)o + 8));
  if (!s) jc_throw_null();
  if (s->disposed) gss_throw_major(12, 0, "Context has been disposed");
  return s;
}
static int64_t gss_kerberos_oid(void) { return oid_new_from_text("1.2.840.113554.1.2.2"); }
static int64_t gss_spnego_oid(void) { return oid_new_from_text("1.3.6.1.5.5.2"); }
static int64_t gss_nt_user_oid(void) { return oid_new_from_text("1.2.840.113554.1.2.1.1"); }
static int64_t gss_nt_host_oid(void) { return oid_new_from_text("1.2.840.113554.1.2.1.4"); }
static int64_t gss_nt_export_oid(void) { return oid_new_from_text("1.3.6.1.5.6.4"); }
static int64_t gss_nt_anonymous_oid(void) { return oid_new_from_text("1.3.6.1.5.6.3"); }
static int gss_oid_is(int64_t o, const char *text) {
  if (o == 0) return 0;
  char *s = jc_utf8(oid_of(o)->str);
  return s != NULL && strcmp(s, text) == 0;
}
static int gss_mech_supported(int64_t mech) {
  if (mech == 0) return 1;
  return gss_oid_is(mech, "1.2.840.113554.1.2.2") ||
         gss_oid_is(mech, "1.3.6.1.5.5.2");
}
int64_t jc_gss_oid_const(int32_t id) {
  const char *s = id == 0 ? "1.2.840.113554.1.2.1.1" :
                  id == 1 ? "1.2.840.113554.1.2.1.4" :
                  id == 2 ? "1.3.6.1.5.6.4" :
                  id == 3 ? "1.2.840.113554.1.2.1.2" :
                  id == 4 ? "1.2.840.113554.1.2.1.3" :
                            "1.3.6.1.5.6.3";
  return oid_new_from_text(s);
}
static const char *gss_default_principal(void) {
  return "jc@LOCAL";
}
static int64_t gss_default_name(void) {
  return gssname_new(jc_cstr(gss_default_principal()), gss_nt_user_oid());
}
static int64_t gss_oid_array(int64_t *items, int32_t n) {
  jc_class *ak = jc_class_for_name("[Lorg/ietf/jgss/Oid;");
  if (!ak) ak = jc_class_for_name("[Ljava/lang/Object;");
  if (!ak) return 0;
  jc_array *a = (jc_array *)jc_newarray(ak, n, 8);
  for (int32_t i = 0; i < n; i++) *(int64_t *)(a->data + (size_t)i * 8) = items[i];
  return (int64_t)(intptr_t)a;
}
static int32_t gss_usage_valid(int32_t usage) {
  return usage == 0 || usage == 1 || usage == 2;
}
static int32_t gss_default_lifetime(int32_t life) {
  if (life == 0) return 28800;
  if (life < 0) return 0;
  return life;
}
static int64_t gsscred_new(int64_t name, int32_t usage, int64_t mech, int32_t lifetime) {
  if (!gss_usage_valid(usage)) gss_throw_major(11, 0, "Unknown usage mode requested");
  if (mech != 0 && !gss_mech_supported(mech)) gss_throw_major(2, 0, "Unsupported mechanism");
  int32_t life = gss_default_lifetime(lifetime);
  int64_t o = jc_sec_new_obj("jc/GssCredentialImpl");
  gsscred_state *s = (gsscred_state *)GC_MALLOC(sizeof(gsscred_state));
  memset(s, 0, sizeof *s);
  s->cap = 2;
  s->entries = (gsscred_entry *)GC_MALLOC(sizeof(gsscred_entry) * (size_t)s->cap);
  s->count = 1;
  gsscred_entry *e = &s->entries[0];
  e->name = name != 0 ? name : gss_default_name();
  e->usage = usage;
  e->mech = mech != 0 ? mech : gss_kerberos_oid();
  e->init_life = usage == 2 ? 0 : life;
  e->accept_life = usage == 1 ? 0 : life;
  *(gsscred_state **)((char *)(intptr_t)o + 8) = s;
  return o;
}
static void gsscred_append(int64_t o, int64_t name, int32_t usage, int64_t mech,
                           int32_t init_life, int32_t accept_life) {
  gsscred_state *s = *(gsscred_state **)((char *)((intptr_t)o + 8));
  if (!s) jc_throw_null();
  if (s->count == s->cap) {
    int32_t cap = s->cap ? s->cap * 2 : 2;
    gsscred_entry *next = (gsscred_entry *)GC_MALLOC(sizeof(gsscred_entry) * (size_t)cap);
    memcpy(next, s->entries, sizeof(gsscred_entry) * (size_t)s->count);
    s->entries = next; s->cap = cap;
  }
  gsscred_entry *e = &s->entries[s->count++];
  e->name = name != 0 ? name : gss_default_name();
  e->usage = usage;
  e->mech = mech != 0 ? mech : gss_kerberos_oid();
  e->init_life = init_life; e->accept_life = accept_life;
}
static int64_t gss_cred_entry_name(int64_t o) {
  gsscred_state *s = *(gsscred_state **)((char *)((intptr_t)o + 8));
  return s && s->count > 0 ? s->entries[0].name : 0;
}
static int32_t gss_cred_entry_usage(int64_t o) {
  gsscred_state *s = *(gsscred_state **)((char *)((intptr_t)o + 8));
  return s && s->count > 0 ? s->entries[0].usage : 0;
}
static int64_t gss_cred_entry_mech(int64_t o) {
  gsscred_state *s = *(gsscred_state **)((char *)((intptr_t)o + 8));
  return s && s->count > 0 ? s->entries[0].mech : 0;
}
static int64_t gss_cred_find_mech(int64_t o, int64_t mech) {
  gsscred_state *s = *(gsscred_state **)((char *)((intptr_t)o + 8));
  if (!s) return 0;
  if (mech == 0) return s->count > 0 ? (int64_t)(intptr_t)&s->entries[0] : 0;
  for (int32_t i = 0; i < s->count; i++) {
    if (jc_gss_oid_equals(s->entries[i].mech, mech)) return (int64_t)(intptr_t)&s->entries[i];
  }
  return 0;
}
static void gss_cb_hash_of(int64_t cb, uint8_t out[32], int32_t *present) {
  memset(out, 0, 32);
  *present = 0;
  if (cb == 0) return;
  cb_state *s = cb_of(cb);
  JcBuf b = {0};
  if (s->data) {
    jc_array *a = (jc_array *)(intptr_t)s->data;
    jc_buf_u32be(&b, (uint32_t)a->length);
    if (a->length) jc_buf_put(&b, a->data, (size_t)a->length);
  } else {
    jc_buf_u32be(&b, 0);
  }
  gss_sha256(b.data, b.len, out);
  *present = 1;
}
static int64_t gssctx_new(int32_t initiator) {
  int64_t o = jc_sec_new_obj("jc/GssContextImpl");
  gssctx_state *s = (gssctx_state *)GC_MALLOC(sizeof(gssctx_state));
  memset(s, 0, sizeof *s);
  s->mech = gss_kerberos_oid();
  s->initiator = initiator;
  s->lifetime = 28800;
  s->conf = 1; s->integ = 1;
  s->req_conf = 1; s->req_integ = 1;
  *(gssctx_state **)((char *)((intptr_t)o + 8)) = s;
  return o;
}
int64_t jc_gss_manager_getInstance(void) {
  int64_t o = jc_sec_new_obj("org/ietf/jgss/GSSManager");
  *(int64_t *)((char *)((intptr_t)o + 8)) = 1;
  return o;
}
static int64_t gss_manager_create_name_str(int64_t nameObj, int64_t nameType, int64_t mech) {
  if (nameObj == 0) jc_throw_null();
  if (mech != 0 && !gss_mech_supported(mech)) gss_throw_major(2, 0, "Unsupported mechanism");
  char *s = jc_utf8(nameObj);
  size_t len = s ? strlen(s) : 0;
  if (nameType != 0 && gss_oid_is(nameType, "1.3.6.1.5.6.3")) {
    return gssname_new(jc_cstr(""), nameType);
  }
  if (len == 0) {
    jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"), "Empty nameString not allowed");
  }
  if (nameType == 0) nameType = gss_nt_user_oid();
  return gssname_new(nameObj, nameType);
}
int64_t jc_gss_manager_createName(int64_t self, int64_t name, int64_t type) {
  (void)self;
  return gss_manager_create_name_str(name, type, 0);
}
int64_t jc_gss_manager_createName3(int64_t self, int64_t name, int64_t type, int64_t mech) {
  (void)self;
  return gss_manager_create_name_str(name, type, mech);
}
static int64_t gss_manager_create_name_bytes(int64_t arrObj, int64_t type, int64_t mech) {
  if (arrObj == 0) jc_throw_null();
  if (mech != 0 && !gss_mech_supported(mech)) gss_throw_major(2, 0, "Unsupported mechanism");
  (void)type;
  jc_array *a = (jc_array *)(intptr_t)arrObj;
  const uint8_t *p = (const uint8_t *)a->data;
  size_t n = (size_t)a->length;
  size_t off = 0;
  if (n >= 4 && p[0] == 0x04 && p[1] == 0x01) off = 4;
  const uint8_t *oidval = NULL; size_t oidlen = 0;
  if (!jc_der_expect(p, n, &off, 0x06, &oidval, &oidlen)) {
    gss_throw_major(3, 0, "Exported name token id is corrupted!");
    return 0;
  }
  if (off + 4 > n) {
    gss_throw_major(3, 0, "Exported name token is corrupted!");
    return 0;
  }
  size_t slen = gss_rd32(p + off); off += 4;
  if (slen > n - off || slen > 65535) {
    gss_throw_major(3, 0, "Exported name token is corrupted!");
    return 0;
  }
  char *tmp = (char *)GC_MALLOC(slen + 1);
  if (slen) memcpy(tmp, p + off, slen);
  tmp[slen] = 0;
  int64_t name = gssname_new(jc_cstr(tmp), gss_nt_export_oid());
  gssname_of(name)->export_raw = jc_new_bytes(p, n);
  return name;
}
int64_t jc_gss_manager_createName_bytes(int64_t self, int64_t arr, int64_t type) {
  (void)self;
  return gss_manager_create_name_bytes(arr, type, 0);
}
int64_t jc_gss_manager_createName_bytes3(int64_t self, int64_t arr, int64_t type, int64_t mech) {
  (void)self;
  return gss_manager_create_name_bytes(arr, type, mech);
}
int64_t jc_gss_manager_createContext(int64_t self, int64_t target, int64_t mech, int64_t cred, int32_t lifetime) {
  (void)self;
  if (target == 0) jc_throw_null();
  if (mech != 0 && !gss_mech_supported(mech)) gss_throw_major(2, 0, "Unsupported mechanism");
  if (cred != 0) {
    gsscred_state *cs = gsscred_of(cred);
    if (cs->count > 0 && cs->entries[0].usage == 2) gss_throw_major(9, 0, "Credential only supports accept");
  }
  int64_t o = gssctx_new(1);
  gssctx_state *s = gssctx_of(o);
  s->mech = mech != 0 ? mech : (cred != 0 ? gss_cred_entry_mech(cred) : gss_kerberos_oid());
  s->targ = target;
  if (cred != 0) {
    s->cred = cred;
    s->src = gss_cred_entry_name(cred);
  } else {
    s->cred = gsscred_new(0, 1, s->mech, lifetime);
    s->src = gss_cred_entry_name(s->cred);
  }
  s->lifetime = gss_default_lifetime(lifetime);
  return o;
}
int64_t jc_gss_manager_createContext_accept(int64_t self, int64_t cred) {
  (void)self;
  int64_t o = gssctx_new(0);
  gssctx_state *s = gssctx_of(o);
  if (cred != 0) {
    gsscred_state *cs = gsscred_of(cred);
    if (cs->count > 0 && cs->entries[0].usage == 1) gss_throw_major(9, 0, "Credential only supports initiate");
    s->cred = cred;
    s->mech = gss_cred_entry_mech(cred);
    s->targ = gss_cred_entry_name(cred);
    s->lifetime = cs->count > 0 ? cs->entries[0].accept_life : 28800;
  } else {
    s->cred = gsscred_new(0, 2, 0, 0);
    s->mech = gss_kerberos_oid();
    s->targ = gss_cred_entry_name(s->cred);
    s->lifetime = 28800;
  }
  s->src = 0;
  return o;
}
int64_t jc_gss_manager_createContext_import(int64_t self, int64_t arrObj) {
  (void)self;
  if (arrObj == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arrObj;
  const uint8_t *p = (const uint8_t *)a->data;
  size_t n = (size_t)a->length;
  if (n < 8 + 32 + 32 + 4 || memcmp(p, "JCGX", 4) != 0 || p[4] != 1) {
    gss_throw_major(10, 0, "Defective context token");
  }
  if (!gss_hmac_ok(gss_local_key(), 32, p, n - 32, p + n - 32, 32)) {
    gss_throw_major(10, 0, "Defective context token");
  }
  size_t off = 5, end = n - 32;
  uint32_t flags = gss_rd32(p + off); off += 4;
  int32_t lifetime = (int32_t)gss_rd32(p + off); off += 4;
  if (off + 2 > end) gss_throw_major(10, 0, "Defective context token");
  size_t mlen = gss_rd16(p + off); off += 2;
  if (off + mlen > end) gss_throw_major(10, 0, "Defective context token");
  char *mstr = (char *)GC_MALLOC(mlen + 1); memcpy(mstr, p + off, mlen); mstr[mlen] = 0; off += mlen;
  if (off + 2 > end) gss_throw_major(10, 0, "Defective context token");
  size_t slen = gss_rd16(p + off); off += 2;
  if (off + slen > end) gss_throw_major(10, 0, "Defective context token");
  char *sstr = (char *)GC_MALLOC(slen + 1); memcpy(sstr, p + off, slen); sstr[slen] = 0; off += slen;
  if (off + 2 > end) gss_throw_major(10, 0, "Defective context token");
  size_t tlen = gss_rd16(p + off); off += 2;
  if (off + tlen > end) gss_throw_major(10, 0, "Defective context token");
  char *tstr = (char *)GC_MALLOC(tlen + 1); memcpy(tstr, p + off, tlen); tstr[tlen] = 0; off += tlen;
  if (off + 32 + 4 + 4 > end) gss_throw_major(10, 0, "Defective context token");
  int64_t o = gssctx_new((flags & 1u) ? 1 : 0);
  gssctx_state *s = gssctx_of(o);
  s->mech = oid_new_from_text(mstr);
  s->src = gssname_new(jc_cstr(sstr), gss_nt_user_oid());
  s->targ = gssname_new(jc_cstr(tstr), gss_nt_user_oid());
  memcpy(s->session_key, p + off, 32); off += 32;
  s->has_key = 1;
  s->send_seq = gss_rd32(p + off); off += 4;
  s->recv_seq = gss_rd32(p + off); off += 4;
  s->lifetime = lifetime;
  s->established = 1; s->prot_ready = 1; s->transferable = 1;
  s->mutual = (flags >> 1) & 1; s->replay = (flags >> 2) & 1; s->sequence = (flags >> 3) & 1;
  s->cred_deleg = (flags >> 4) & 1; s->anonymity = (flags >> 5) & 1;
  s->conf = (flags >> 6) & 1; s->integ = (flags >> 7) & 1; s->deleg_policy = (flags >> 8) & 1;
  s->cred = gsscred_new(0, s->initiator ? 1 : 2, s->mech, lifetime);
  s->deleg_cred = s->cred_deleg ? s->cred : 0;
  return o;
}
int64_t jc_gss_manager_createCredential1(int64_t self, int32_t usage) {
  (void)self;
  return gsscred_new(0, usage, 0, 0);
}
int64_t jc_gss_manager_createCredential(int64_t self, int64_t name, int32_t usage, int64_t mech, int32_t lifetime) {
  (void)self;
  if (mech != 0 && !gss_mech_supported(mech)) gss_throw_major(2, 0, "Unsupported mechanism");
  return gsscred_new(name, usage, mech, lifetime);
}
int64_t jc_gss_manager_createCredential_arr(int64_t self, int64_t name, int32_t usage, int64_t mechs, int32_t lifetime) {
  (void)self;
  if (!gss_usage_valid(usage)) gss_throw_major(11, 0, "Unknown usage mode requested");
  int64_t first = 0;
  int32_t count = 0;
  if (mechs != 0) {
    jc_array *a = (jc_array *)(intptr_t)mechs;
    count = a->length;
    for (int32_t i = 0; i < count; i++) {
      int64_t m = *(int64_t *)(a->data + (size_t)i * 8);
      if (m == 0 || !gss_mech_supported(m)) gss_throw_major(2, 0, "Unsupported mechanism");
      if (first == 0) first = m;
    }
  }
  int64_t o = gsscred_new(name, usage, first, lifetime);
  if (mechs != 0) {
    jc_array *a = (jc_array *)(intptr_t)mechs;
    for (int32_t i = 0; i < a->length; i++) {
      int64_t m = *(int64_t *)(a->data + (size_t)i * 8);
      if (i == 0) continue;
      gsscred_entry *e = &((gsscred_state *)*(gsscred_state **)((char *)((intptr_t)o + 8)))->entries[0];
      gsscred_append(o, name, usage, m, e->init_life, e->accept_life);
    }
  }
  return o;
}
int64_t jc_gss_manager_getMechs(int64_t self) {
  (void)self;
  int64_t items[2] = {gss_kerberos_oid(), gss_spnego_oid()};
  return gss_oid_array(items, 2);
}
int64_t jc_gss_manager_getMechsForName(int64_t self, int64_t nameType) {
  (void)self; (void)nameType;
  int64_t items[2] = {gss_kerberos_oid(), gss_spnego_oid()};
  return gss_oid_array(items, 2);
}
int64_t jc_gss_manager_getNamesForMech(int64_t self, int64_t mech) {
  (void)self;
  if (mech != 0 && !gss_mech_supported(mech)) gss_throw_major(2, 0, "Unsupported mechanism");
  int64_t items[6] = {
    gss_nt_user_oid(), gss_nt_host_oid(), gss_nt_export_oid(),
    oid_new_from_text("1.2.840.113554.1.2.1.2"), oid_new_from_text("1.2.840.113554.1.2.1.3"),
    gss_nt_anonymous_oid()
  };
  return gss_oid_array(items, 6);
}
void jc_gss_manager_addProvider(int64_t self, int64_t prov, int64_t mech) {
  (void)self; (void)prov;
  if (mech != 0 && !gss_mech_supported(mech)) gss_throw_major(2, 0, "Unsupported mechanism");
}

/* GSS context requests */
static void gss_ctx_require_open(int64_t o, gssctx_state **out) {
  gssctx_state *s = gssctx_of(o);
  if (s->established) gss_throw_major(11, 0, "Context already established");
  *out = s;
}
static void gss_ctx_request_common(int64_t o, int32_t v, int kind) {
  gssctx_state *s = NULL;
  gss_ctx_require_open(o, &s);
  switch (kind) {
    case 0: s->req_mutual = v != 0; s->mutual = v != 0; break;
    case 1: s->req_replay = v != 0; s->replay = v != 0; break;
    case 2: s->req_sequence = v != 0; s->sequence = v != 0; break;
    case 3: s->req_deleg = v != 0; s->cred_deleg = v != 0; break;
    case 4: s->req_anon = v != 0; s->anonymity = v != 0; break;
    case 5: s->req_conf = v != 0; s->conf = v != 0; break;
    case 6: s->req_integ = v != 0; s->integ = v != 0; break;
    case 7: s->req_deleg_policy = v != 0; s->deleg_policy = v != 0; break;
    case 8: {
      if (v == 0) s->lifetime = 28800;
      else if (v < 0) s->lifetime = 0;
      else s->lifetime = v;
      break;
    }
  }
}
void jc_gss_ctx_request_mutual(int64_t o, int32_t v) { gss_ctx_request_common(o, v, 0); }
void jc_gss_ctx_request_replay(int64_t o, int32_t v) { gss_ctx_request_common(o, v, 1); }
void jc_gss_ctx_request_sequence(int64_t o, int32_t v) { gss_ctx_request_common(o, v, 2); }
void jc_gss_ctx_request_deleg(int64_t o, int32_t v) { gss_ctx_request_common(o, v, 3); }
void jc_gss_ctx_request_anon(int64_t o, int32_t v) { gss_ctx_request_common(o, v, 4); }
void jc_gss_ctx_request_conf(int64_t o, int32_t v) { gss_ctx_request_common(o, v, 5); }
void jc_gss_ctx_request_integ(int64_t o, int32_t v) { gss_ctx_request_common(o, v, 6); }
void jc_gss_ctx_request_deleg_policy(int64_t o, int32_t v) { gss_ctx_request_common(o, v, 7); }
void jc_gss_ctx_request_lifetime(int64_t o, int32_t v) { gss_ctx_request_common(o, v, 8); }
void jc_gss_ctx_request(int64_t o, int32_t v) { (void)o; (void)v; }
void jc_gss_ctx_requestLifetime(int64_t o, int32_t v) { jc_gss_ctx_request_lifetime(o, v); }

static int32_t gss_ctx_pack_flags(gssctx_state *s) {
  return (s->initiator ? 1u : 0u) |
         ((s->req_mutual ? 1u : 0u) << 1) |
         ((s->req_replay ? 1u : 0u) << 2) |
         ((s->req_sequence ? 1u : 0u) << 3) |
         ((s->req_deleg ? 1u : 0u) << 4) |
         ((s->req_anon ? 1u : 0u) << 5) |
         ((s->req_conf ? 1u : 0u) << 6) |
         ((s->req_integ ? 1u : 0u) << 7) |
         ((s->req_deleg_policy ? 1u : 0u) << 8);
}
static int64_t gss_build_init_token(gssctx_state *s) {
  if (s->req_anon) s->src = gssname_new(jc_cstr(""), gss_nt_anonymous_oid());
  char *src = s->src != 0 ? jc_utf8(gssname_of(s->src)->name) : "";
  char *targ = s->targ != 0 ? jc_utf8(gssname_of(s->targ)->name) : "";
  size_t slen = src ? strlen(src) : 0, tlen = targ ? strlen(targ) : 0;
  if (slen > 65535 || tlen > 65535) gss_throw_major(3, 0, "Name too long");
  JcBuf b = {0};
  jc_buf_put(&b, "JCGS", 4);
  jc_buf_byte(&b, 1);
  jc_buf_byte(&b, 1);
  jc_buf_byte(&b, 0); jc_buf_byte(&b, 0);
  gss_put_u16(&b, (uint32_t)slen);
  if (slen) jc_buf_put(&b, src, slen);
  gss_put_u16(&b, (uint32_t)tlen);
  if (tlen) jc_buf_put(&b, targ, tlen);
  jc_buf_u32be(&b, (uint32_t)gss_ctx_pack_flags(s));
  jc_buf_u32be(&b, (uint32_t)s->lifetime);
  gss_cb_hash_of(s->channel_binding, s->cb_hash, &s->has_cb);
  jc_buf_put(&b, s->cb_hash, 32);
  if (!s->has_key) {
    jc_random_bytes(s->session_key, 32);
    s->has_key = 1;
  }
  jc_buf_put(&b, s->session_key, 32);
  uint8_t mac[32];
  gss_hmac(gss_local_key(), 32, b.data, b.len, mac);
  jc_buf_put(&b, mac, 32);
  s->init_token = (uint8_t *)GC_MALLOC(b.len);
  memcpy(s->init_token, b.data, b.len);
  s->init_token_len = b.len;
  return jc_new_bytes(b.data, b.len);
}
static int64_t gss_build_accept_token(gssctx_state *s) {
  JcBuf b = {0};
  jc_buf_put(&b, "JCGS", 4);
  jc_buf_byte(&b, 1);
  jc_buf_byte(&b, 2);
  jc_buf_byte(&b, 0); jc_buf_byte(&b, 0);
  uint8_t mac[32];
  gss_hmac(s->session_key, 32, s->init_token ? s->init_token : (const uint8_t *)"",
           s->init_token_len, mac);
  jc_buf_put(&b, mac, 32);
  return jc_new_bytes(b.data, b.len);
}
int64_t jc_gss_ctx_initSecContext(int64_t o, int64_t arr, int32_t off, int32_t len) {
  gssctx_state *s = gssctx_of(o);
  if (!s->initiator) gss_throw_major(11, 0, "Not an initiator context");
  if (s->step == 0) {
    if (arr != 0 && len > 0) {
      jc_array *a = (jc_array *)(intptr_t)arr;
      if (off < 0 || len < 0 || off + len > a->length) jc_throw_aioobe();
    }
    s->step = 1;
    if (s->req_deleg) s->deleg_cred = s->cred;
    if (!s->req_mutual) {
      s->established = 1; s->prot_ready = 1; s->transferable = 1;
    }
    return gss_build_init_token(s);
  }
  if (s->step == 1) {
    if (arr == 0 || len <= 0) {
      if (s->established) return 0;
      gss_throw_major(10, 0, "Defective token");
    }
    jc_array *a = (jc_array *)(intptr_t)arr;
    if (off < 0 || len < 0 || off + len > a->length) jc_throw_aioobe();
    const uint8_t *p = (const uint8_t *)a->data + off;
    if (len != 40 || memcmp(p, "JCGS", 4) != 0 || p[4] != 1 || p[5] != 2) {
      gss_throw_major(10, 0, "Defective token");
    }
    uint8_t expect[32];
    gss_hmac(s->session_key, 32, s->init_token ? s->init_token : (const uint8_t *)"",
             s->init_token_len, expect);
    uint8_t diff = 0;
    for (int i = 0; i < 32; i++) diff |= (uint8_t)(expect[i] ^ p[8 + i]);
    if (diff != 0) gss_throw_major(10, 0, "Defective token");
    s->step = 2;
    if (s->req_deleg) s->deleg_cred = s->cred;
    s->established = 1; s->prot_ready = 1; s->transferable = 1;
    return 0;
  }
  if (arr == 0 || len <= 0) return 0;
  gss_throw_major(10, 0, "Unexpected token");
  return 0;
}
int64_t jc_gss_ctx_acceptSecContext(int64_t o, int64_t arr, int32_t off, int32_t len) {
  gssctx_state *s = gssctx_of(o);
  if (s->initiator) gss_throw_major(11, 0, "Not an acceptor context");
  if (arr == 0 || len <= 0) {
    if (s->established) return 0;
    gss_throw_major(10, 0, "Defective token");
  }
  jc_array *a = (jc_array *)(intptr_t)arr;
  if (off < 0 || len < 0 || off + len > a->length) jc_throw_aioobe();
  const uint8_t *p = (const uint8_t *)a->data + off;
  if (len < 8 + 2 + 2 + 4 + 4 + 32 + 32 + 32 || memcmp(p, "JCGS", 4) != 0 || p[4] != 1 || p[5] != 1) {
    gss_throw_major(10, 0, "Defective token");
  }
  if (!gss_hmac_ok(gss_local_key(), 32, p, (size_t)len - 32, p + len - 32, 32)) {
    gss_throw_major(10, 0, "Defective token");
  }
  size_t end = (size_t)len - 32;
  size_t pos = 8;
  if (pos + 2 > end) gss_throw_major(10, 0, "Defective token");
  size_t slen = gss_rd16(p + pos); pos += 2;
  if (pos + slen > end) gss_throw_major(10, 0, "Defective token");
  char *sstr = (char *)GC_MALLOC(slen + 1); if (slen) memcpy(sstr, p + pos, slen); sstr[slen] = 0; pos += slen;
  if (pos + 2 > end) gss_throw_major(10, 0, "Defective token");
  size_t tlen = gss_rd16(p + pos); pos += 2;
  if (pos + tlen > end) gss_throw_major(10, 0, "Defective token");
  char *tstr = (char *)GC_MALLOC(tlen + 1); if (tlen) memcpy(tstr, p + pos, tlen); tstr[tlen] = 0; pos += tlen;
  if (pos + 4 + 4 + 32 + 32 > end) gss_throw_major(10, 0, "Defective token");
  uint32_t flags = gss_rd32(p + pos); pos += 4;
  int32_t life = (int32_t)gss_rd32(p + pos); pos += 4;
  uint8_t cbh[32]; memcpy(cbh, p + pos, 32); pos += 32;
  uint8_t key[32]; memcpy(key, p + pos, 32); pos += 32;
  int32_t cbp = 0; uint8_t own_cbh[32];
  gss_cb_hash_of(s->channel_binding, own_cbh, &cbp);
  if (cbp) {
    uint8_t diff = 0;
    for (int i = 0; i < 32; i++) diff |= (uint8_t)(own_cbh[i] ^ cbh[i]);
    if (diff != 0) gss_throw_major(1, 0, "Channel binding mismatch");
  }
  s->req_mutual = (flags >> 1) & 1; s->mutual = s->req_mutual;
  s->req_replay = (flags >> 2) & 1; s->replay = s->req_replay;
  s->req_sequence = (flags >> 3) & 1; s->sequence = s->req_sequence;
  s->req_deleg = (flags >> 4) & 1; s->cred_deleg = s->req_deleg;
  s->req_anon = (flags >> 5) & 1; s->anonymity = s->req_anon;
  s->req_conf = (flags >> 6) & 1; s->conf = s->req_conf;
  s->req_integ = (flags >> 7) & 1; s->integ = s->req_integ;
  s->req_deleg_policy = (flags >> 8) & 1; s->deleg_policy = s->req_deleg_policy;
  if (life > 0) s->lifetime = life;
  memcpy(s->session_key, key, 32);
  s->has_key = 1;
  s->src = gssname_new(jc_cstr(sstr), s->req_anon ? gss_nt_anonymous_oid() : gss_nt_user_oid());
  if (tlen > 0) s->targ = gssname_new(jc_cstr(tstr), gss_nt_user_oid());
  if (s->cred_deleg) s->deleg_cred = s->cred;
  s->init_token = (uint8_t *)GC_MALLOC((size_t)len);
  memcpy(s->init_token, p, (size_t)len);
  s->init_token_len = (size_t)len;
  s->step = 2;
  s->established = 1; s->prot_ready = 1; s->transferable = 1;
  if (s->req_mutual) return gss_build_accept_token(s);
  return 0;
}
int32_t jc_gss_ctx_isEstablished(int64_t o) { return gssctx_of(o)->established; }
void jc_gss_ctx_dispose(int64_t o) {
  gssctx_state *s = gssctx_of(o);
  s->established = 0; s->prot_ready = 0; s->transferable = 0; s->disposed = 1;
}
int64_t jc_gss_ctx_getSrcName(int64_t o) { return gssctx_of(o)->src; }
int64_t jc_gss_ctx_getTargName(int64_t o) { return gssctx_of(o)->targ; }
int64_t jc_gss_ctx_getMech(int64_t o) { return gssctx_of(o)->mech; }
int32_t jc_gss_ctx_getIntegState(int64_t o) { return gssctx_of(o)->integ; }
int32_t jc_gss_ctx_getWrapSizeLimit(int64_t o, int32_t qop, int32_t conf, int32_t max) {
  gssctx_state *s = gssctx_of(o);
  if (!s->established) gss_throw_major(12, 0, "Context not established");
  if (qop != 0) gss_throw_major(14, 0, "Unsupported QOP");
  int32_t overhead = 36 + 32;
  if (max < overhead) gss_throw_major(14, 0, "Message size limit too small");
  int32_t avail = max - overhead;
  if (!conf) return avail;
  if (avail < 16) gss_throw_major(14, 0, "Message size limit too small");
  int32_t limit = (avail / 16) * 16 - 1;
  return limit < 0 ? 0 : limit;
}
int32_t jc_gss_ctx_getConfState(int64_t o) { return gssctx_of(o)->conf; }
int32_t jc_gss_ctx_getCredDelegState(int64_t o) { return gssctx_of(o)->cred_deleg; }
int32_t jc_gss_ctx_getMutualAuthState(int64_t o) { return gssctx_of(o)->mutual; }
int32_t jc_gss_ctx_getReplayDetState(int64_t o) { return gssctx_of(o)->replay; }
int32_t jc_gss_ctx_getSequenceDetState(int64_t o) { return gssctx_of(o)->sequence; }
int32_t jc_gss_ctx_getAnonymityState(int64_t o) { return gssctx_of(o)->anonymity; }
int32_t jc_gss_ctx_getDelegPolicyState(int64_t o) { return gssctx_of(o)->deleg_policy; }
int64_t jc_gss_ctx_getDelegCred(int64_t o) {
  gssctx_state *s = gssctx_of(o);
  if (!s->established) gss_throw_major(12, 0, "Context not established");
  return s->deleg_cred;
}
int64_t jc_gss_ctx_getNull(int64_t o) { (void)o; return 0; }
int32_t jc_gss_ctx_isInitiator(int64_t o) { return gssctx_of(o)->initiator; }
int32_t jc_gss_ctx_isTransferable(int64_t o) { return gssctx_of(o)->transferable; }
int32_t jc_gss_ctx_isProtReady(int64_t o) { return gssctx_of(o)->prot_ready; }
int32_t jc_gss_ctx_getLifetime(int64_t o) { return gssctx_of(o)->lifetime; }
void jc_gss_ctx_setChannelBinding(int64_t o, int64_t cb) {
  gssctx_state *s = gssctx_of(o);
  if (s->established) gss_throw_major(11, 0, "Context already established");
  s->channel_binding = cb;
}

static int64_t gss_wrap_common(int64_t o, int64_t arr, int32_t off, int32_t len, int64_t mp, int is_mic) {
  gssctx_state *s = gssctx_of(o);
  if (!s->established || !s->has_key) gss_throw_major(12, 0, "Context not established");
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  if (off < 0 || len < 0 || off + len > a->length) jc_throw_aioobe();
  int32_t qop = 0;
  int32_t privacy = 0;
  if (mp != 0) {
    qop = jc_gss_msgprop_getQOP(mp);
    privacy = !is_mic && jc_gss_msgprop_getPrivacy(mp) != 0;
    if (!is_mic) { jc_gss_msgprop_setQOP(mp, 0); jc_gss_msgprop_setPrivacy(mp, privacy); }
    else { jc_gss_msgprop_setQOP(mp, 0); jc_gss_msgprop_setPrivacy(mp, 0); }
  }
  if (qop != 0) gss_throw_major(14, 0, "Unsupported QOP");
  if (is_mic && !s->integ) gss_throw_major(11, 0, "Integrity service not available");
  if (privacy && !s->conf) gss_throw_major(14, 0, "Confidentiality service not available");
  const uint8_t *data = (const uint8_t *)a->data + off;
  if (is_mic) {
    uint8_t hdr[16];
    memcpy(hdr, "JCGM", 4);
    hdr[4] = 1; hdr[5] = 0; hdr[6] = 0; hdr[7] = 0;
    uint32_t seq = s->send_seq++;
    hdr[8] = (uint8_t)(qop >> 24); hdr[9] = (uint8_t)(qop >> 16); hdr[10] = (uint8_t)(qop >> 8); hdr[11] = (uint8_t)qop;
    hdr[12] = (uint8_t)(seq >> 24); hdr[13] = (uint8_t)(seq >> 16); hdr[14] = (uint8_t)(seq >> 8); hdr[15] = (uint8_t)seq;
    JcBuf b = {0};
    jc_buf_put(&b, "MIC", 3);
    jc_buf_put(&b, hdr, 16);
    if (len > 0) jc_buf_put(&b, data, (size_t)len);
    uint8_t mac[32];
    gss_hmac(s->session_key, 32, b.data, b.len, mac);
    JcBuf out = {0};
    jc_buf_put(&out, hdr, 16);
    jc_buf_put(&out, mac, 32);
    return jc_new_bytes(out.data, out.len);
  }
  uint32_t seq = s->send_seq++;
  size_t plain_len = (size_t)len;
  size_t body_len = plain_len;
  if (privacy) body_len = ((plain_len / 16) + 1) * 16;
  uint8_t *body = (uint8_t *)GC_MALLOC(body_len ? body_len : 1);
  if (privacy) {
    if (plain_len) memcpy(body, data, plain_len);
    uint8_t pad = (uint8_t)(body_len - plain_len);
    memset(body + plain_len, pad, pad);
    uint8_t iv[16];
    jc_random_bytes(iv, 16);
    jc_aes_cbc(1, s->session_key, 32, iv, body, body_len);
    JcBuf hdr = {0};
    jc_buf_put(&hdr, "JCGW", 4);
    jc_buf_byte(&hdr, 1);
    jc_buf_byte(&hdr, 1);
    jc_buf_byte(&hdr, 0);
    jc_buf_byte(&hdr, s->initiator ? 1 : 0);
    jc_buf_u32be(&hdr, (uint32_t)qop);
    jc_buf_u32be(&hdr, seq);
    jc_buf_put(&hdr, iv, 16);
    jc_buf_u32be(&hdr, (uint32_t)plain_len);
    JcBuf all = {0};
    jc_buf_put(&all, hdr.data, hdr.len);
    jc_buf_put(&all, body, body_len);
    uint8_t mac[32];
    gss_hmac(s->session_key, 32, all.data, all.len, mac);
    jc_buf_put(&all, mac, 32);
    return jc_new_bytes(all.data, all.len);
  }
  JcBuf hdr = {0};
  jc_buf_put(&hdr, "JCGW", 4);
  jc_buf_byte(&hdr, 1);
  jc_buf_byte(&hdr, 0);
  jc_buf_byte(&hdr, 0);
  jc_buf_byte(&hdr, s->initiator ? 1 : 0);
  jc_buf_u32be(&hdr, (uint32_t)qop);
  jc_buf_u32be(&hdr, seq);
  uint8_t zero_iv[16]; memset(zero_iv, 0, 16);
  jc_buf_put(&hdr, zero_iv, 16);
  jc_buf_u32be(&hdr, (uint32_t)plain_len);
  JcBuf all = {0};
  jc_buf_put(&all, hdr.data, hdr.len);
  if (plain_len) jc_buf_put(&all, data, plain_len);
  uint8_t mac[32];
  gss_hmac(s->session_key, 32, all.data, all.len, mac);
  jc_buf_put(&all, mac, 32);
  return jc_new_bytes(all.data, all.len);
}
int64_t jc_gss_ctx_wrap(int64_t o, int64_t arr, int32_t off, int32_t len, int64_t mp) {
  return gss_wrap_common(o, arr, off, len, mp, 0);
}
int64_t jc_gss_ctx_getMIC(int64_t o, int64_t arr, int32_t off, int32_t len, int64_t mp) {
  return gss_wrap_common(o, arr, off, len, mp, 1);
}
static void gss_check_seq(gssctx_state *s, uint32_t seq, int64_t mp) {
  if (!s->replay && !s->sequence) return;
  if (seq < s->recv_seq) {
    if (mp != 0) jc_gss_msgprop_setSupplementary(mp, 1, 1, 0, 0, 0, 0);
    gss_throw_major(20, 0, "Old or duplicate token");
  }
  if (s->has_recv && seq > s->recv_seq) {
    if (mp != 0) jc_gss_msgprop_setSupplementary(mp, 0, 0, 1, 1, 0, 0);
    gss_throw_major(22, 0, "Gap token");
  }
  s->recv_seq = seq + 1;
  s->has_recv = 1;
}
int64_t jc_gss_ctx_unwrap(int64_t o, int64_t arr, int32_t off, int32_t len, int64_t mp) {
  gssctx_state *s = gssctx_of(o);
  if (!s->established || !s->has_key) gss_throw_major(12, 0, "Context not established");
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  if (off < 0 || len < 0 || off + len > a->length) jc_throw_aioobe();
  const uint8_t *p = (const uint8_t *)a->data + off;
  if (len < 36 + 32 || memcmp(p, "JCGW", 4) != 0 || p[4] != 1) {
    gss_throw_major(10, 0, "Defective wrap token");
  }
  if (!gss_hmac_ok(s->session_key, 32, p, (size_t)len - 32, p + len - 32, 32)) {
    gss_throw_major(6, 0, "Bad MIC");
  }
  int32_t privacy = p[5] & 1;
  int32_t qop = (int32_t)gss_rd32(p + 8);
  uint32_t seq = gss_rd32(p + 12);
  const uint8_t *iv = p + 16;
  uint32_t plain_len = gss_rd32(p + 32);
  size_t body_len = (size_t)len - 36 - 32;
  const uint8_t *body = p + 36;
  if (qop != 0) gss_throw_major(14, 0, "Unsupported QOP");
  if (privacy) {
    if (body_len == 0 || (body_len % 16) != 0) gss_throw_major(10, 0, "Defective wrap token");
    if (plain_len > body_len) gss_throw_major(10, 0, "Defective wrap token");
    uint8_t *tmp = (uint8_t *)GC_MALLOC(body_len);
    memcpy(tmp, body, body_len);
    jc_aes_cbc(0, s->session_key, 32, iv, tmp, body_len);
    uint8_t pad = tmp[body_len - 1];
    if (pad < 1 || pad > 16 || pad > body_len || (size_t)pad + plain_len != body_len) {
      gss_throw_major(6, 0, "Bad MIC");
    }
    for (size_t i = body_len - pad; i < body_len; i++) {
      if (tmp[i] != pad) gss_throw_major(6, 0, "Bad MIC");
    }
    gss_check_seq(s, seq, mp);
    if (mp != 0) { jc_gss_msgprop_setQOP(mp, qop); jc_gss_msgprop_setPrivacy(mp, 1); }
    return jc_new_bytes(tmp, plain_len);
  }
  if (plain_len != body_len) gss_throw_major(10, 0, "Defective wrap token");
  gss_check_seq(s, seq, mp);
  if (mp != 0) { jc_gss_msgprop_setQOP(mp, qop); jc_gss_msgprop_setPrivacy(mp, 0); }
  return jc_new_bytes(body, plain_len);
}
void jc_gss_ctx_verifyMIC(int64_t o, int64_t arr, int32_t off, int32_t len,
                          int64_t mic, int32_t moff, int32_t mlen, int64_t mp) {
  gssctx_state *s = gssctx_of(o);
  if (!s->established || !s->has_key) gss_throw_major(12, 0, "Context not established");
  if (arr == 0 || mic == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  jc_array *m = (jc_array *)(intptr_t)mic;
  if (off < 0 || len < 0 || off + len > a->length) jc_throw_aioobe();
  if (moff < 0 || mlen < 0 || moff + mlen > m->length) jc_throw_aioobe();
  const uint8_t *p = (const uint8_t *)m->data + moff;
  if (mlen < 48 || memcmp(p, "JCGM", 4) != 0 || p[4] != 1) {
    gss_throw_major(10, 0, "Defective MIC token");
  }
  int32_t qop = (int32_t)gss_rd32(p + 8);
  if (qop != 0) gss_throw_major(14, 0, "Unsupported QOP");
  JcBuf b = {0};
  jc_buf_put(&b, "MIC", 3);
  jc_buf_put(&b, p, 16);
  if (len > 0) jc_buf_put(&b, (const uint8_t *)a->data + off, (size_t)len);
  if (!gss_hmac_ok(s->session_key, 32, b.data, b.len, p + 16, 32)) {
    gss_throw_major(6, 0, "Bad MIC");
  }
  uint32_t seq = gss_rd32(p + 12);
  gss_check_seq(s, seq, mp);
  if (mp != 0) { jc_gss_msgprop_setQOP(mp, qop); jc_gss_msgprop_setPrivacy(mp, 0); }
}
int64_t jc_gss_ctx_export(int64_t o) {
  gssctx_state *s = gssctx_of(o);
  if (!s->established || !s->has_key) gss_throw_major(12, 0, "Context not established");
  char *mstr = s->mech ? jc_utf8(oid_of(s->mech)->str) : "";
  char *sstr = s->src ? jc_utf8(gssname_of(s->src)->name) : "";
  char *tstr = s->targ ? jc_utf8(gssname_of(s->targ)->name) : "";
  size_t mlen = mstr ? strlen(mstr) : 0, slen = sstr ? strlen(sstr) : 0, tlen = tstr ? strlen(tstr) : 0;
  if (mlen > 65535 || slen > 65535 || tlen > 65535) gss_throw_major(11, 0, "Name too long");
  uint32_t flags = (s->initiator ? 1u : 0u) |
                   ((s->mutual ? 1u : 0u) << 1) |
                   ((s->replay ? 1u : 0u) << 2) |
                   ((s->sequence ? 1u : 0u) << 3) |
                   ((s->cred_deleg ? 1u : 0u) << 4) |
                   ((s->anonymity ? 1u : 0u) << 5) |
                   ((s->conf ? 1u : 0u) << 6) |
                   ((s->integ ? 1u : 0u) << 7) |
                   ((s->deleg_policy ? 1u : 0u) << 8);
  JcBuf b = {0};
  jc_buf_put(&b, "JCGX", 4);
  jc_buf_byte(&b, 1);
  jc_buf_u32be(&b, flags);
  jc_buf_u32be(&b, (uint32_t)s->lifetime);
  gss_put_u16(&b, (uint32_t)mlen);
  if (mlen) jc_buf_put(&b, mstr, mlen);
  gss_put_u16(&b, (uint32_t)slen);
  if (slen) jc_buf_put(&b, sstr, slen);
  gss_put_u16(&b, (uint32_t)tlen);
  if (tlen) jc_buf_put(&b, tstr, tlen);
  jc_buf_put(&b, s->session_key, 32);
  jc_buf_u32be(&b, s->send_seq);
  jc_buf_u32be(&b, s->recv_seq);
  uint8_t mac[32];
  gss_hmac(gss_local_key(), 32, b.data, b.len, mac);
  jc_buf_put(&b, mac, 32);
  return jc_new_bytes(b.data, b.len);
}

/* Stream adapters for the GSSContext API */
static int64_t gss_read_all(int64_t in) {
  if (in == 0) return 0;
  void *fn = jc_sec_method(in, "java/io/InputStream", "readAllBytes", "()[B");
  if (fn == NULL) gss_throw_major(11, 0, "InputStream.readAllBytes unavailable");
  int64_t args[1] = {in}, res = 0, exc = 0;
  int rc = jc_java_call_caught(fn, 1, args, 1, &res, &exc);
  if (exc != 0) jc_throw(exc);
  if (rc != 0) gss_throw_major(11, 0, "Failed to read token stream");
  return res;
}
static void gss_write_all(int64_t out, int64_t bytes) {
  if (out == 0 || bytes == 0) return;
  void *fn = jc_sec_method(out, "java/io/OutputStream", "write", "([B)V");
  if (fn == NULL) gss_throw_major(11, 0, "OutputStream.write unavailable");
  int64_t args[2] = {out, bytes}, res = 0, exc = 0;
  int rc = jc_java_call_caught(fn, 2, args, 0, &res, &exc);
  if (exc != 0) jc_throw(exc);
  if (rc != 0) gss_throw_major(11, 0, "Failed to write token stream");
}
int32_t jc_gss_ctx_initSecContext_stream(int64_t o, int64_t in, int64_t out) {
  int64_t arr = gss_read_all(in);
  int32_t len = 0;
  int64_t base = arr;
  if (arr != 0) len = ((jc_array *)(intptr_t)arr)->length;
  int64_t tok = jc_gss_ctx_initSecContext(o, base, 0, len);
  if (tok != 0) {
    int32_t n = ((jc_array *)(intptr_t)tok)->length;
    gss_write_all(out, tok);
    return n;
  }
  return 0;
}
void jc_gss_ctx_acceptSecContext_stream(int64_t o, int64_t in, int64_t out) {
  int64_t arr = gss_read_all(in);
  int32_t len = arr != 0 ? ((jc_array *)(intptr_t)arr)->length : 0;
  int64_t tok = jc_gss_ctx_acceptSecContext(o, arr, 0, len);
  if (tok != 0) gss_write_all(out, tok);
}
void jc_gss_ctx_wrap_stream(int64_t o, int64_t in, int64_t out, int64_t mp) {
  int64_t arr = gss_read_all(in);
  int32_t len = arr != 0 ? ((jc_array *)(intptr_t)arr)->length : 0;
  int64_t tok = jc_gss_ctx_wrap(o, arr, 0, len, mp);
  gss_write_all(out, tok);
}
void jc_gss_ctx_unwrap_stream(int64_t o, int64_t in, int64_t out, int64_t mp) {
  int64_t arr = gss_read_all(in);
  int32_t len = arr != 0 ? ((jc_array *)(intptr_t)arr)->length : 0;
  int64_t tok = jc_gss_ctx_unwrap(o, arr, 0, len, mp);
  gss_write_all(out, tok);
}
void jc_gss_ctx_getMIC_stream(int64_t o, int64_t in, int64_t out, int64_t mp) {
  int64_t arr = gss_read_all(in);
  int32_t len = arr != 0 ? ((jc_array *)(intptr_t)arr)->length : 0;
  int64_t tok = jc_gss_ctx_getMIC(o, arr, 0, len, mp);
  gss_write_all(out, tok);
}
void jc_gss_ctx_verifyMIC_stream(int64_t o, int64_t dataIn, int64_t micIn, int64_t mp) {
  int64_t arr = gss_read_all(dataIn);
  int64_t mic = gss_read_all(micIn);
  int32_t len = arr != 0 ? ((jc_array *)(intptr_t)arr)->length : 0;
  int32_t mlen = mic != 0 ? ((jc_array *)(intptr_t)mic)->length : 0;
  jc_gss_ctx_verifyMIC(o, arr, 0, len, mic, 0, mlen, mp);
}

/* GSS credentials */
void jc_gss_cred_dispose(int64_t o) {
  if (!o) jc_throw_null();
  gsscred_state *s = *(gsscred_state **)((char *)((intptr_t)o + 8));
  if (s) s->disposed = 1;
}
int64_t jc_gss_cred_getName(int64_t o) { gsscred_of(o); return gss_cred_entry_name(o); }
int64_t jc_gss_cred_getName_mech(int64_t o, int64_t mech) {
  gsscred_of(o);
  gsscred_entry *e = (gsscred_entry *)(intptr_t)gss_cred_find_mech(o, mech);
  if (!e) gss_throw_major(2, 0, "Mechanism not supported by credential");
  return e->name;
}
int32_t jc_gss_cred_getUsage(int64_t o) { gsscred_of(o); return gss_cred_entry_usage(o); }
int32_t jc_gss_cred_getUsage_mech(int64_t o, int64_t mech) {
  gsscred_of(o);
  gsscred_entry *e = (gsscred_entry *)(intptr_t)gss_cred_find_mech(o, mech);
  if (!e) gss_throw_major(2, 0, "Mechanism not supported by credential");
  return e->usage;
}
int64_t jc_gss_cred_getMechs(int64_t o) {
  gsscred_state *s = gsscred_of(o);
  int32_t n = s->count;
  jc_class *ak = jc_class_for_name("[Lorg/ietf/jgss/Oid;");
  if (!ak) ak = jc_class_for_name("[Ljava/lang/Object;");
  if (!ak) return 0;
  jc_array *a = (jc_array *)jc_newarray(ak, n, 8);
  for (int32_t i = 0; i < n; i++) *(int64_t *)(a->data + (size_t)i * 8) = s->entries[i].mech;
  return (int64_t)(intptr_t)a;
}
int64_t jc_gss_cred_getMechanisms(int64_t o) {
  gsscred_state *s = gsscred_of(o);
  int64_t list = jc_sec_new_obj("java/util/ArrayList");
  if (list) jc_list_init(list);
  if (list) for (int32_t i = 0; i < s->count; i++) jc_list_add(list, s->entries[i].mech);
  int64_t en = jc_sec_new_obj("jc/EntryEnum");
  if (en) { *(int64_t *)((char *)((intptr_t)en + 8)) = list; *(int32_t *)((char *)((intptr_t)en + 16)) = 0; }
  return en;
}
int32_t jc_gss_cred_getRemainingLifetime(int64_t o) {
  gsscred_state *s = gsscred_of(o);
  if (s->count == 0) return 0;
  gsscred_entry *e = &s->entries[0];
  int32_t result = 0;
  if (e->usage != 2 && e->init_life > result) result = e->init_life;
  if (e->usage != 1 && e->accept_life > result) result = e->accept_life;
  return result;
}
int32_t jc_gss_cred_getRemainingInitLifetime(int64_t o, int64_t mech) {
  gsscred_of(o);
  gsscred_entry *e = (gsscred_entry *)(intptr_t)gss_cred_find_mech(o, mech);
  if (!e) gss_throw_major(2, 0, "Mechanism not supported by credential");
  return e->init_life;
}
int32_t jc_gss_cred_getRemainingAcceptLifetime(int64_t o, int64_t mech) {
  gsscred_of(o);
  gsscred_entry *e = (gsscred_entry *)(intptr_t)gss_cred_find_mech(o, mech);
  if (!e) gss_throw_major(2, 0, "Mechanism not supported by credential");
  return e->accept_life;
}
void jc_gss_cred_add(int64_t o, int64_t name, int32_t usage, int64_t mech, int32_t init_life, int32_t accept_life) {
  gsscred_of(o);
  if (!gss_usage_valid(usage)) gss_throw_major(11, 0, "Unknown usage mode requested");
  if (name == 0) jc_throw_null();
  if (mech == 0 || !gss_mech_supported(mech)) gss_throw_major(2, 0, "Unsupported mechanism");
  gsscred_append(o, name, usage, mech, init_life, accept_life);
}
int32_t jc_gss_cred_equals(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (!a || !b) return 0;
  jc_class *ak = jc_class_of(a), *bk = jc_class_of(b);
  if (!ak || !bk || strcmp(ak->name, "jc/GssCredentialImpl") != 0 || strcmp(bk->name, "jc/GssCredentialImpl") != 0) return 0;
  gsscred_state *x = *(gsscred_state **)((char *)((intptr_t)a + 8));
  gsscred_state *y = *(gsscred_state **)((char *)((intptr_t)b + 8));
  if (!x || !y || x->disposed || y->disposed) return 0;
  if (x->count != y->count) return 0;
  for (int32_t i = 0; i < x->count; i++) {
    gsscred_entry *xe = &x->entries[i], *ye = &y->entries[i];
    if (xe->usage != ye->usage || !jc_gss_name_equals(xe->name, ye->name) ||
        !jc_gss_oid_equals(xe->mech, ye->mech)) return 0;
  }
  return 1;
}
int32_t jc_gss_cred_hashCode(int64_t o) {
  gsscred_state *s = gsscred_of(o);
  uint32_t h = 0;
  for (int32_t i = 0; i < s->count; i++) {
    h = h * 31 + (uint32_t)jc_gss_name_hashCode(s->entries[i].name);
    h = h * 31 + (uint32_t)s->entries[i].usage;
    h = h * 31 + (uint32_t)jc_gss_oid_hashCode(s->entries[i].mech);
  }
  return (int32_t)h;
}
int64_t jc_gss_cred_impersonate(int64_t o, int64_t name) {
  gsscred_state *s = gsscred_of(o);
  if (name == 0) jc_throw_null();
  if (s->count == 0) gss_throw_major(13, 0, "No credentials");
  gsscred_entry *e = &s->entries[0];
  int64_t out = gsscred_new(name, e->usage, e->mech, e->init_life > e->accept_life ? e->init_life : e->accept_life);
  return out;
}

/* Extended JGSS / com.sun.security.jgss surface */
int64_t jc_gss_ctx_inquireSecContext(int64_t o, int64_t typeObj) {
  gssctx_state *s = gssctx_of(o);
  if (!s->established) gss_throw_major(12, 0, "Security context not established.");
  if (typeObj == 0) jc_throw_null();
  int32_t ord = jc_enum_ordinal(typeObj);
  switch (ord) {
    case 0:
      return jc_key_secret_obj(s->session_key, 32, "AES");
    case 1: {
      int64_t key = jc_key_secret_obj(s->session_key, 32, "AES");
      return key;
    }
    case 2: {
      jc_class *ak = jc_class_for_name("[Z");
      if (!ak) return 0;
      jc_array *a = (jc_array *)jc_newarray(ak, 32, 1);
      memset(a->data, 0, (size_t)a->length);
      return (int64_t)(intptr_t)a;
    }
    case 3: {
      int64_t list = jc_sec_new_obj("java/util/ArrayList");
      if (list) jc_list_init(list);
      return list;
    }
    case 4:
      return jc_cstr("Thu Jan 01 00:00:00 UTC 1970");
    case 5:
      return 0;
  }
  gss_throw_major(11, 0, "Unsupported inquire type");
  return 0;
}
int64_t jc_gss_util_createSubject(int64_t name, int64_t cred) {
  int64_t principals = jc_sec_new_obj("java/util/HashSet");
  int64_t pub = jc_sec_new_obj("java/util/HashSet");
  int64_t priv = jc_sec_new_obj("java/util/HashSet");
  if (principals) jc_hashset_init(principals);
  if (pub) jc_hashset_init(pub);
  if (priv) jc_hashset_init(priv);
  if (name != 0) {
    int64_t kp = jc_sec_new_obj("javax/security/auth/kerberos/KerberosPrincipal");
    jc_krb_principal_init(kp, jc_gss_name_toString(name), 1);
    if (principals) jc_set_add(principals, kp);
  }
  if (cred != 0 && priv) jc_set_add(priv, cred);
  int64_t subject = jc_sec_new_obj("javax/security/auth/Subject");
  jc_subject_init_args(subject, 0, principals, pub, priv);
  return subject;
}
int64_t jc_gss_inquire_const(int32_t id) {
  static const char *names[] = {
    "KRB5_GET_SESSION_KEY", "KRB5_GET_SESSION_KEY_EX", "KRB5_GET_TKT_FLAGS",
    "KRB5_GET_AUTHZ_DATA", "KRB5_GET_AUTHTIME", "KRB5_GET_KRB_CRED"
  };
  if (id < 0 || id >= 6) return 0;
  jc_class *k = jc_class_for_name("com/sun/security/jgss/InquireType");
  if (!k) return 0;
  jc_object *o = (jc_object *)jc_alloc(k);
  jc_enum_init((int64_t)(intptr_t)o, jc_cstr(names[id]), id);
  return (int64_t)(intptr_t)o;
}
int64_t jc_gss_inquire_values(void) {
  jc_class *ak = jc_class_for_name("[Lcom/sun/security/jgss/InquireType;");
  if (!ak) return 0;
  jc_array *a = (jc_array *)jc_newarray(ak, 6, 8);
  for (int i = 0; i < 6; i++) *(int64_t *)(a->data + (size_t)i * 8) = jc_gss_inquire_const(i);
  return (int64_t)(intptr_t)a;
}
int64_t jc_gss_inquire_valueOf(int64_t str) {
  if (str == 0) jc_throw_null();
  for (int i = 0; i < 6; i++) {
    int64_t e = jc_gss_inquire_const(i);
    if (jc_str_equals(jc_enum_name(e), str)) return e;
  }
  jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"), "No enum constant");
  return 0;
}
void jc_gss_authzdata_init(int64_t o, int32_t type, int64_t data) {
  int32_t *t = (int32_t *)GC_MALLOC(sizeof(int32_t));
  *t = type;
  *(int32_t *)((char *)(intptr_t)o + 8) = *t;
  *(int64_t *)((char *)(intptr_t)o + 16) = data;
}
int32_t jc_gss_authzdata_getType(int64_t o) {
  if (!o) jc_throw_null();
  return *(int32_t *)((char *)(intptr_t)o + 8);
}
int64_t jc_gss_authzdata_getData(int64_t o) {
  if (!o) jc_throw_null();
  int64_t d = *(int64_t *)((char *)(intptr_t)o + 16);
  if (!d) return 0;
  jc_array *a = (jc_array *)(intptr_t)d;
  return jc_new_bytes(a->data, (size_t)a->length);
}
int64_t jc_gss_authzdata_toString(int64_t o) {
  int64_t sb = jc_sb_new();
  jc_sb_append_str(sb, jc_cstr("AuthorizationDataEntry: type="));
  jc_sb_append_int(sb, jc_gss_authzdata_getType(o));
  jc_sb_append_str(sb, jc_cstr(" data="));
  int64_t d = *(int64_t *)((char *)(intptr_t)o + 16);
  jc_sb_append_int(sb, d ? ((jc_array *)(intptr_t)d)->length : 0);
  return jc_sb_to_string(sb);
}

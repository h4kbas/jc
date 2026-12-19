/* SASL client/server mechanisms, Kerberos principal/ticket/key surface and
 * the JGSS OID/name/context scaffolding. Kerberos network exchange is not
 * implemented; GSS context establishment reports GSSException. */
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
static int64_t oid_new_from_content(const uint8_t *content, size_t len) {
  JcBuf der = {0};
  jc_der_tlv(&der, 0x06, content, len);
  char *text = oid_str_from_content(content, len);
  int64_t o = jc_sec_new_obj("org/ietf/jgss/Oid");
  oid_state *s = (oid_state *)GC_MALLOC(sizeof(oid_state));
  s->str = jc_cstr(text);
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
  if (!jc_der_expect(p, n, &off, 0x06, &val, &vl)) {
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

/* GSSException state */
typedef struct gss_exc_state { int32_t major, minor; int64_t minor_msg; } gss_exc_state;
static gss_exc_state *gss_exc_of(int64_t o) {
  if (!o) jc_throw_null();
  gss_exc_state *s = *(gss_exc_state **)((char *)((char *)(intptr_t)o + 40));
  if (!s) {
    s = (gss_exc_state *)GC_MALLOC(sizeof(gss_exc_state));
    *(gss_exc_state **)((char *)(intptr_t)o + 40) = s;
  }
  return s;
}
void jc_gss_exc_init(int64_t o, int32_t major, int32_t minor, int64_t msg) {
  jc_throwable_init(o, msg);
  gss_exc_state *s = (gss_exc_state *)GC_MALLOC(sizeof(gss_exc_state));
  s->major = major; s->minor = minor;
  *(gss_exc_state **)((char *)(intptr_t)o + 40) = s;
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
typedef struct msgprop_state { int32_t qop; int32_t privacy; } msgprop_state;
static msgprop_state *msgprop_of(int64_t o) {
  if (!o) jc_throw_null();
  return *(msgprop_state **)((char *)(intptr_t)o + 8);
}
void jc_gss_msgprop_init(int64_t o, int32_t qop, int32_t privacy) {
  msgprop_state *s = (msgprop_state *)GC_MALLOC(sizeof(msgprop_state));
  s->qop = qop; s->privacy = privacy != 0;
  *(msgprop_state **)((char *)(intptr_t)o + 8) = s;
}
int32_t jc_gss_msgprop_getQOP(int64_t o) { return msgprop_of(o)->qop; }
int32_t jc_gss_msgprop_getPrivacy(int64_t o) { return msgprop_of(o)->privacy; }
void jc_gss_msgprop_setQOP(int64_t o, int32_t v) { msgprop_of(o)->qop = v; }
void jc_gss_msgprop_setPrivacy(int64_t o, int32_t v) { msgprop_of(o)->privacy = v != 0; }

/* ChannelBinding */
typedef struct cb_state { int64_t initiator, acceptor, data; } cb_state;
static cb_state *cb_of(int64_t o) {
  if (!o) jc_throw_null();
  cb_state *s = *(cb_state **)((char *)(intptr_t)o + 8);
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
int32_t jc_gss_cb_equals(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (!a || !b) return 0;
  cb_state *x = cb_of(a), *y = cb_of(b);
  return x->initiator == y->initiator && x->acceptor == y->acceptor && x->data == y->data;
}
int32_t jc_gss_cb_hashCode(int64_t o) {
  cb_state *s = cb_of(o);
  return (int32_t)((uintptr_t)s->initiator ^ ((uintptr_t)s->acceptor >> 4) ^ ((uintptr_t)s->data >> 8));
}

/* GSS names / contexts / credentials / manager */
typedef struct gssname_state { int64_t name; int64_t type; } gssname_state;
static gssname_state *gssname_of(int64_t o) {
  if (!o) jc_throw_null();
  gssname_state *s = *(gssname_state **)((char *)(intptr_t)o + 8);
  if (!s) jc_throw_null();
  return s;
}
static int64_t gssname_new(int64_t name, int64_t type) {
  int64_t o = jc_sec_new_obj("jc/GssNameImpl");
  gssname_state *s = (gssname_state *)GC_MALLOC(sizeof(gssname_state));
  s->name = name; s->type = type;
  *(gssname_state **)((char *)(intptr_t)o + 8) = s;
  return o;
}
int32_t jc_gss_name_equals(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (!a || !b) return 0;
  jc_class *ak = jc_class_of(a), *bk = jc_class_of(b);
  if (!ak || !bk || strcmp(ak->name, bk->name) != 0) return 0;
  return jc_str_equals(gssname_of(a)->name, gssname_of(b)->name);
}
int32_t jc_gss_name_hashCode(int64_t o) { return jc_str_hashCode(gssname_of(o)->name); }
int64_t jc_gss_name_toString(int64_t o) { return gssname_of(o)->name; }
int64_t jc_gss_name_getStringNameType(int64_t o) { return gssname_of(o)->type; }
int32_t jc_gss_name_isAnonymous(int64_t o) {
  int64_t n = gssname_of(o)->name;
  return n != 0 && jc_str_length(n) == 0;
}
int32_t jc_gss_name_isMN(int64_t o) { (void)o; return 0; }
int64_t jc_gss_name_export(int64_t o) {
  gssname_state *st = gssname_of(o);
  int64_t n = st->name;
  char *s = n != 0 ? jc_utf8(n) : "";
  size_t slen = s ? strlen(s) : 0;
  {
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
  return jc_new_bytes(s ? s : "", slen);
}
int64_t jc_gss_name_canonicalize(int64_t o, int64_t type) {
  if (type == 0 || type == gssname_of(o)->type) return o;
  return gssname_new(gssname_of(o)->name, type);
}

typedef struct gssctx_state {
  int64_t mech, src, targ;
  int32_t established, cred_deleg, mutual, replay, sequence, anonymity, conf, integ;
  int32_t initiator, lifetime;
} gssctx_state;
static gssctx_state *gssctx_of(int64_t o) {
  if (!o) jc_throw_null();
  gssctx_state *s = *(gssctx_state **)((char *)(intptr_t)o + 8);
  if (!s) jc_throw_null();
  return s;
}
static int64_t gss_kerberos_oid(void) {
  int64_t o = jc_sec_new_obj("org/ietf/jgss/Oid");
  jc_gss_oid_init_str(o, jc_cstr("1.2.840.113554.1.2.2"));
  return o;
}
int64_t jc_gss_oid_const(int32_t id) {
  const char *s = id == 0 ? "1.2.840.113554.1.2.1.1" :
                  id == 1 ? "1.2.840.113554.1.2.1.4" :
                            "1.3.6.1.5.6.4";
  int64_t o = jc_sec_new_obj("org/ietf/jgss/Oid");
  jc_gss_oid_init_str(o, jc_cstr(s));
  return o;
}
int64_t jc_gss_manager_getInstance(void) {
  int64_t o = jc_sec_new_obj("org/ietf/jgss/GSSManager");
  *(int64_t *)((char *)(intptr_t)o + 8) = 1;
  return o;
}
int64_t jc_gss_manager_createName(int64_t self, int64_t name, int64_t type) {
  (void)self;
  if (name == 0) jc_throw_null();
  return gssname_new(name, type != 0 ? type : gss_kerberos_oid());
}
int64_t jc_gss_manager_createName3(int64_t self, int64_t name, int64_t type, int64_t mech) {
  (void)self; (void)mech;
  return gssname_new(name, type != 0 ? type : gss_kerberos_oid());
}
int64_t jc_gss_manager_createContext(int64_t self, int64_t target, int64_t mech, int64_t cred, int32_t lifetime) {
  (void)self; (void)cred;
  int64_t o = jc_sec_new_obj("jc/GssContextImpl");
  gssctx_state *s = (gssctx_state *)GC_MALLOC(sizeof(gssctx_state));
  s->mech = mech != 0 ? mech : gss_kerberos_oid();
  s->targ = target; s->initiator = 1; s->lifetime = lifetime;
  *(gssctx_state **)((char *)(intptr_t)o + 8) = s;
  return o;
}
int64_t jc_gss_manager_createCredential1(int64_t self, int32_t usage) {
  (void)self;
  int64_t o = jc_sec_new_obj("jc/GssCredentialImpl");
  gssctx_state *s = (gssctx_state *)GC_MALLOC(sizeof(gssctx_state));
  s->lifetime = usage;
  *(gssctx_state **)((char *)(intptr_t)o + 8) = s;
  return o;
}
int64_t jc_gss_manager_createCredential(int64_t self, int64_t name, int32_t usage, int64_t mech, int32_t lifetime) {
  (void)self; (void)name; (void)mech;
  return jc_gss_manager_createCredential1(self, usage + lifetime);
}
int64_t jc_gss_manager_createCredential_arr(int64_t self, int64_t name, int32_t usage, int64_t mechs, int32_t lifetime) {
  (void)name; (void)mechs;
  return jc_gss_manager_createCredential1(self, usage + lifetime);
}
int64_t jc_gss_manager_getMechs(int64_t self) {
  (void)self;
  jc_class *ak = jc_class_for_name("[Lorg/ietf/jgss/Oid;");
  if (!ak) ak = jc_class_for_name("[Ljava/lang/Object;");
  if (!ak) return 0;
  jc_array *a = (jc_array *)jc_newarray(ak, 1, 8);
  *(int64_t *)a->data = gss_kerberos_oid();
  return (int64_t)(intptr_t)a;
}
int64_t jc_gss_ctx_initSecContext(int64_t o, int64_t arr, int32_t off, int32_t len) {
  (void)o; (void)arr; (void)off; (void)len;
  gss_throw_major(29, 0, "Kerberos credentials are not available");
  return 0;
}
int64_t jc_gss_ctx_acceptSecContext(int64_t o, int64_t arr, int32_t off, int32_t len) {
  (void)o; (void)arr; (void)off; (void)len;
  gss_throw_major(29, 0, "Kerberos credentials are not available");
  return 0;
}
int32_t jc_gss_ctx_isEstablished(int64_t o) { return gssctx_of(o)->established; }
void jc_gss_ctx_dispose(int64_t o) { gssctx_of(o)->established = 0; }
int64_t jc_gss_ctx_getSrcName(int64_t o) { return gssctx_of(o)->src; }
int64_t jc_gss_ctx_getTargName(int64_t o) { return gssctx_of(o)->targ; }
int64_t jc_gss_ctx_getMech(int64_t o) { return gssctx_of(o)->mech; }
int32_t jc_gss_ctx_getIntegState(int64_t o) { return gssctx_of(o)->integ; }
int32_t jc_gss_ctx_getWrapSizeLimit(int64_t o, int32_t qop, int32_t conf, int32_t max) {
  (void)o; (void)qop; (void)conf;
  return max;
}
int32_t jc_gss_ctx_getConfState(int64_t o) { return gssctx_of(o)->conf; }
void jc_gss_ctx_request(int64_t o, int32_t v) { (void)o; (void)v; }
int32_t jc_gss_ctx_getCredDelegState(int64_t o) { return gssctx_of(o)->cred_deleg; }
int32_t jc_gss_ctx_getMutualAuthState(int64_t o) { return gssctx_of(o)->mutual; }
int32_t jc_gss_ctx_getReplayDetState(int64_t o) { return gssctx_of(o)->replay; }
int32_t jc_gss_ctx_getSequenceDetState(int64_t o) { return gssctx_of(o)->sequence; }
int32_t jc_gss_ctx_getAnonymityState(int64_t o) { return gssctx_of(o)->anonymity; }
int64_t jc_gss_ctx_getDelegCred(int64_t o) { (void)o; return 0; }
int64_t jc_gss_ctx_getNull(int64_t o) { (void)o; return 0; }
int32_t jc_gss_ctx_isInitiator(int64_t o) { return gssctx_of(o)->initiator; }
int32_t jc_gss_ctx_isTransferable(int64_t o) { (void)o; return 0; }
int32_t jc_gss_ctx_isProtReady(int64_t o) { return gssctx_of(o)->established; }
int32_t jc_gss_ctx_getLifetime(int64_t o) { return gssctx_of(o)->lifetime; }
void jc_gss_ctx_setChannelBinding(int64_t o, int64_t cb) { (void)o; (void)cb; }
int64_t jc_gss_ctx_wrap(int64_t o, int64_t arr, int32_t off, int32_t len, int64_t mp) {
  (void)o; (void)mp;
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  if (off < 0 || len < 0 || off + len > a->length) jc_throw_aioobe();
  return jc_new_bytes(a->data + off, (size_t)len);
}
int64_t jc_gss_ctx_unwrap(int64_t o, int64_t arr, int32_t off, int32_t len, int64_t mp) {
  return jc_gss_ctx_wrap(o, arr, off, len, mp);
}
int64_t jc_gss_ctx_getMIC(int64_t o, int64_t arr, int32_t off, int32_t len, int64_t mp) {
  return jc_gss_ctx_wrap(o, arr, off, len, mp);
}
void jc_gss_ctx_verifyMIC(int64_t o, int64_t arr, int32_t off, int32_t len, int64_t mic, int32_t moff, int32_t mlen, int64_t mp) {
  (void)o; (void)arr; (void)off; (void)len; (void)mic; (void)moff; (void)mlen; (void)mp;
}
int64_t jc_gss_ctx_export(int64_t o) { (void)o; return 0; }

void jc_gss_cred_dispose(int64_t o) { (void)o; }
int64_t jc_gss_cred_getName(int64_t o) { (void)o; return 0; }
int32_t jc_gss_cred_getUsage(int64_t o) { return gssctx_of(o)->lifetime; }
int64_t jc_gss_cred_getMechanisms(int64_t o) {
  (void)o;
  int64_t list = jc_sec_new_obj("java/util/ArrayList");
  if (list) jc_list_init(list);
  int64_t en = jc_sec_new_obj("jc/EntryEnum");
  if (en) { *(int64_t *)((char *)(intptr_t)en + 8) = list; *(int32_t *)((char *)(intptr_t)en + 16) = 0; }
  return en;
}
int32_t jc_gss_cred_getRemainingLifetime(int64_t o) { return gssctx_of(o)->lifetime; }
void jc_gss_cred_add(int64_t o, int64_t name, int32_t usage, int64_t mech, int32_t init_life, int32_t accept_life) {
  (void)o; (void)name; (void)usage; (void)mech; (void)init_life; (void)accept_life;
}

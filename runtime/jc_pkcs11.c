/* Host-backed PKCS#11 provider (jdk.crypto.cryptoki) and the
   sun.security.pkcs11.wrapper surface. Configuration and wrapper calls load
   the host PKCS#11 module through jc_dl_* and invoke its C API directly.
   JCA operations selected through the provider use JC's embedded BearSSL
   engine; token/session/object/cipher/digest/signature calls on the wrapper
   PKCS11 class execute against the host module. */
#include "jc_crypto_internal.h"
#include "jc_sys.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

/* ---------- minimal PKCS#11 v2.40 ABI (no external header required) ---------- */
typedef unsigned char CK_BYTE, CK_CHAR, CK_UTF8CHAR, CK_BBOOL;
typedef unsigned long CK_ULONG;
typedef long CK_LONG;
typedef CK_ULONG CK_FLAGS, CK_RV, CK_SLOT_ID, CK_SESSION_HANDLE, CK_OBJECT_HANDLE;
typedef CK_ULONG CK_MECHANISM_TYPE, CK_ATTRIBUTE_TYPE, CK_USER_TYPE, CK_KEY_TYPE, CK_OBJECT_CLASS;
typedef void *CK_VOID_PTR;

typedef struct CK_VERSION { CK_BYTE major; CK_BYTE minor; } CK_VERSION;
typedef struct CK_INFO {
  CK_VERSION cryptokiVersion;
  CK_UTF8CHAR manufacturerID[32];
  CK_FLAGS flags;
  CK_UTF8CHAR libraryDescription[32];
  CK_VERSION libraryVersion;
} CK_INFO;
typedef struct CK_SLOT_INFO {
  CK_UTF8CHAR slotDescription[64];
  CK_UTF8CHAR manufacturerID[32];
  CK_FLAGS flags;
  CK_VERSION hardwareVersion;
  CK_VERSION firmwareVersion;
} CK_SLOT_INFO;
typedef struct CK_TOKEN_INFO {
  CK_UTF8CHAR label[32];
  CK_UTF8CHAR manufacturerID[32];
  CK_UTF8CHAR model[16];
  CK_CHAR serialNumber[16];
  CK_FLAGS flags;
  CK_ULONG ulMaxSessionCount, ulSessionCount, ulMaxRwSessionCount, ulRwSessionCount;
  CK_ULONG ulMaxPinLen, ulMinPinLen, ulTotalPublicMemory, ulFreePublicMemory;
  CK_ULONG ulTotalPrivateMemory, ulFreePrivateMemory;
  CK_VERSION hardwareVersion, firmwareVersion;
  CK_CHAR utcTime[16];
} CK_TOKEN_INFO;
typedef struct CK_SESSION_INFO {
  CK_SLOT_ID slotID;
  CK_ULONG state;
  CK_FLAGS flags;
  CK_ULONG ulDeviceError;
} CK_SESSION_INFO;
typedef struct CK_MECHANISM_INFO {
  CK_ULONG ulMinKeySize, ulMaxKeySize;
  CK_FLAGS flags;
} CK_MECHANISM_INFO;
typedef struct CK_MECHANISM {
  CK_MECHANISM_TYPE mechanism;
  CK_VOID_PTR pParameter;
  CK_ULONG ulParameterLen;
} CK_MECHANISM;
typedef struct CK_ATTRIBUTE {
  CK_ATTRIBUTE_TYPE type;
  CK_VOID_PTR pValue;
  CK_ULONG ulValueLen;
} CK_ATTRIBUTE;
typedef CK_RV (*CK_NOTIFY)(CK_SESSION_HANDLE, CK_ULONG, CK_VOID_PTR);

typedef CK_RV (*CK_C_Initialize)(CK_VOID_PTR);
typedef CK_RV (*CK_C_Finalize)(CK_VOID_PTR);
typedef CK_RV (*CK_C_GetInfo)(CK_INFO *);
typedef CK_RV (*CK_C_GetFunctionList)(void **);
typedef CK_RV (*CK_C_GetSlotList)(CK_BBOOL, CK_SLOT_ID *, CK_ULONG *);
typedef CK_RV (*CK_C_GetSlotInfo)(CK_SLOT_ID, CK_SLOT_INFO *);
typedef CK_RV (*CK_C_GetTokenInfo)(CK_SLOT_ID, CK_TOKEN_INFO *);
typedef CK_RV (*CK_C_GetMechanismList)(CK_SLOT_ID, CK_MECHANISM_TYPE *, CK_ULONG *);
typedef CK_RV (*CK_C_GetMechanismInfo)(CK_SLOT_ID, CK_MECHANISM_TYPE, CK_MECHANISM_INFO *);
typedef CK_RV (*CK_C_InitToken)(CK_SLOT_ID, CK_UTF8CHAR *, CK_ULONG, CK_UTF8CHAR *);
typedef CK_RV (*CK_C_InitPIN)(CK_SESSION_HANDLE, CK_UTF8CHAR *, CK_ULONG);
typedef CK_RV (*CK_C_SetPIN)(CK_SESSION_HANDLE, CK_UTF8CHAR *, CK_ULONG, CK_UTF8CHAR *, CK_ULONG);
typedef CK_RV (*CK_C_OpenSession)(CK_SLOT_ID, CK_FLAGS, CK_VOID_PTR, CK_NOTIFY, CK_SESSION_HANDLE *);
typedef CK_RV (*CK_C_CloseSession)(CK_SESSION_HANDLE);
typedef CK_RV (*CK_C_CloseAllSessions)(CK_SLOT_ID);
typedef CK_RV (*CK_C_GetSessionInfo)(CK_SESSION_HANDLE, CK_SESSION_INFO *);
typedef CK_RV (*CK_C_GetOperationState)(CK_SESSION_HANDLE, CK_BYTE *, CK_ULONG *);
typedef CK_RV (*CK_C_SetOperationState)(CK_SESSION_HANDLE, CK_BYTE *, CK_ULONG, CK_OBJECT_HANDLE, CK_OBJECT_HANDLE);
typedef CK_RV (*CK_C_Login)(CK_SESSION_HANDLE, CK_USER_TYPE, CK_UTF8CHAR *, CK_ULONG);
typedef CK_RV (*CK_C_Logout)(CK_SESSION_HANDLE);
typedef CK_RV (*CK_C_CreateObject)(CK_SESSION_HANDLE, CK_ATTRIBUTE *, CK_ULONG, CK_OBJECT_HANDLE *);
typedef CK_RV (*CK_C_CopyObject)(CK_SESSION_HANDLE, CK_OBJECT_HANDLE, CK_ATTRIBUTE *, CK_ULONG, CK_OBJECT_HANDLE *);
typedef CK_RV (*CK_C_DestroyObject)(CK_SESSION_HANDLE, CK_OBJECT_HANDLE);
typedef CK_RV (*CK_C_GetObjectSize)(CK_SESSION_HANDLE, CK_OBJECT_HANDLE, CK_ULONG *);
typedef CK_RV (*CK_C_GetAttributeValue)(CK_SESSION_HANDLE, CK_OBJECT_HANDLE, CK_ATTRIBUTE *, CK_ULONG);
typedef CK_RV (*CK_C_SetAttributeValue)(CK_SESSION_HANDLE, CK_OBJECT_HANDLE, CK_ATTRIBUTE *, CK_ULONG);
typedef CK_RV (*CK_C_FindObjectsInit)(CK_SESSION_HANDLE, CK_ATTRIBUTE *, CK_ULONG);
typedef CK_RV (*CK_C_FindObjects)(CK_SESSION_HANDLE, CK_OBJECT_HANDLE *, CK_ULONG, CK_ULONG *);
typedef CK_RV (*CK_C_FindObjectsFinal)(CK_SESSION_HANDLE);
typedef CK_RV (*CK_C_EncryptInit)(CK_SESSION_HANDLE, CK_MECHANISM *, CK_OBJECT_HANDLE);
typedef CK_RV (*CK_C_Encrypt)(CK_SESSION_HANDLE, CK_BYTE *, CK_ULONG, CK_BYTE *, CK_ULONG *);
typedef CK_RV (*CK_C_EncryptUpdate)(CK_SESSION_HANDLE, CK_BYTE *, CK_ULONG, CK_BYTE *, CK_ULONG *);
typedef CK_RV (*CK_C_EncryptFinal)(CK_SESSION_HANDLE, CK_BYTE *, CK_ULONG *);
typedef CK_RV (*CK_C_DecryptInit)(CK_SESSION_HANDLE, CK_MECHANISM *, CK_OBJECT_HANDLE);
typedef CK_RV (*CK_C_Decrypt)(CK_SESSION_HANDLE, CK_BYTE *, CK_ULONG, CK_BYTE *, CK_ULONG *);
typedef CK_RV (*CK_C_DecryptUpdate)(CK_SESSION_HANDLE, CK_BYTE *, CK_ULONG, CK_BYTE *, CK_ULONG *);
typedef CK_RV (*CK_C_DecryptFinal)(CK_SESSION_HANDLE, CK_BYTE *, CK_ULONG *);
typedef CK_RV (*CK_C_DigestInit)(CK_SESSION_HANDLE, CK_MECHANISM *);
typedef CK_RV (*CK_C_Digest)(CK_SESSION_HANDLE, CK_BYTE *, CK_ULONG, CK_BYTE *, CK_ULONG *);
typedef CK_RV (*CK_C_DigestUpdate)(CK_SESSION_HANDLE, CK_BYTE *, CK_ULONG);
typedef CK_RV (*CK_C_DigestKey)(CK_SESSION_HANDLE, CK_OBJECT_HANDLE);
typedef CK_RV (*CK_C_DigestFinal)(CK_SESSION_HANDLE, CK_BYTE *, CK_ULONG *);
typedef CK_RV (*CK_C_SignInit)(CK_SESSION_HANDLE, CK_MECHANISM *, CK_OBJECT_HANDLE);
typedef CK_RV (*CK_C_Sign)(CK_SESSION_HANDLE, CK_BYTE *, CK_ULONG, CK_BYTE *, CK_ULONG *);
typedef CK_RV (*CK_C_SignUpdate)(CK_SESSION_HANDLE, CK_BYTE *, CK_ULONG);
typedef CK_RV (*CK_C_SignFinal)(CK_SESSION_HANDLE, CK_BYTE *, CK_ULONG *);
typedef CK_RV (*CK_C_SignRecoverInit)(CK_SESSION_HANDLE, CK_MECHANISM *, CK_OBJECT_HANDLE);
typedef CK_RV (*CK_C_SignRecover)(CK_SESSION_HANDLE, CK_BYTE *, CK_ULONG, CK_BYTE *, CK_ULONG *);
typedef CK_RV (*CK_C_VerifyInit)(CK_SESSION_HANDLE, CK_MECHANISM *, CK_OBJECT_HANDLE);
typedef CK_RV (*CK_C_Verify)(CK_SESSION_HANDLE, CK_BYTE *, CK_ULONG, CK_BYTE *, CK_ULONG);
typedef CK_RV (*CK_C_VerifyUpdate)(CK_SESSION_HANDLE, CK_BYTE *, CK_ULONG);
typedef CK_RV (*CK_C_VerifyFinal)(CK_SESSION_HANDLE, CK_BYTE *, CK_ULONG);
typedef CK_RV (*CK_C_VerifyRecoverInit)(CK_SESSION_HANDLE, CK_MECHANISM *, CK_OBJECT_HANDLE);
typedef CK_RV (*CK_C_VerifyRecover)(CK_SESSION_HANDLE, CK_BYTE *, CK_ULONG, CK_BYTE *, CK_ULONG *);
typedef CK_RV (*CK_C_DigestEncryptUpdate)(CK_SESSION_HANDLE, CK_BYTE *, CK_ULONG, CK_BYTE *, CK_ULONG *);
typedef CK_RV (*CK_C_DecryptDigestUpdate)(CK_SESSION_HANDLE, CK_BYTE *, CK_ULONG, CK_BYTE *, CK_ULONG *);
typedef CK_RV (*CK_C_SignEncryptUpdate)(CK_SESSION_HANDLE, CK_BYTE *, CK_ULONG, CK_BYTE *, CK_ULONG *);
typedef CK_RV (*CK_C_DecryptVerifyUpdate)(CK_SESSION_HANDLE, CK_BYTE *, CK_ULONG, CK_BYTE *, CK_ULONG *);
typedef CK_RV (*CK_C_GenerateKey)(CK_SESSION_HANDLE, CK_MECHANISM *, CK_ATTRIBUTE *, CK_ULONG, CK_OBJECT_HANDLE *);
typedef CK_RV (*CK_C_GenerateKeyPair)(CK_SESSION_HANDLE, CK_MECHANISM *, CK_ATTRIBUTE *, CK_ULONG, CK_ATTRIBUTE *, CK_ULONG, CK_OBJECT_HANDLE *, CK_OBJECT_HANDLE *);
typedef CK_RV (*CK_C_WrapKey)(CK_SESSION_HANDLE, CK_MECHANISM *, CK_OBJECT_HANDLE, CK_OBJECT_HANDLE, CK_BYTE *, CK_ULONG *);
typedef CK_RV (*CK_C_UnwrapKey)(CK_SESSION_HANDLE, CK_MECHANISM *, CK_OBJECT_HANDLE, CK_BYTE *, CK_ULONG, CK_ATTRIBUTE *, CK_ULONG, CK_OBJECT_HANDLE *);
typedef CK_RV (*CK_C_DeriveKey)(CK_SESSION_HANDLE, CK_MECHANISM *, CK_OBJECT_HANDLE, CK_ATTRIBUTE *, CK_ULONG, CK_OBJECT_HANDLE *);
typedef CK_RV (*CK_C_SeedRandom)(CK_SESSION_HANDLE, CK_BYTE *, CK_ULONG);
typedef CK_RV (*CK_C_GenerateRandom)(CK_SESSION_HANDLE, CK_BYTE *, CK_ULONG);
typedef CK_RV (*CK_C_GetFunctionStatus)(CK_SESSION_HANDLE);
typedef CK_RV (*CK_C_CancelFunction)(CK_SESSION_HANDLE);
typedef CK_RV (*CK_C_WaitForSlotEvent)(CK_FLAGS, CK_SLOT_ID *, CK_VOID_PTR);

typedef struct CK_FUNCTION_LIST {
  CK_VERSION version;
  CK_C_Initialize C_Initialize;
  CK_C_Finalize C_Finalize;
  CK_C_GetInfo C_GetInfo;
  CK_C_GetFunctionList C_GetFunctionList;
  CK_C_GetSlotList C_GetSlotList;
  CK_C_GetSlotInfo C_GetSlotInfo;
  CK_C_GetTokenInfo C_GetTokenInfo;
  CK_C_GetMechanismList C_GetMechanismList;
  CK_C_GetMechanismInfo C_GetMechanismInfo;
  CK_C_InitToken C_InitToken;
  CK_C_InitPIN C_InitPIN;
  CK_C_SetPIN C_SetPIN;
  CK_C_OpenSession C_OpenSession;
  CK_C_CloseSession C_CloseSession;
  CK_C_CloseAllSessions C_CloseAllSessions;
  CK_C_GetSessionInfo C_GetSessionInfo;
  CK_C_GetOperationState C_GetOperationState;
  CK_C_SetOperationState C_SetOperationState;
  CK_C_Login C_Login;
  CK_C_Logout C_Logout;
  CK_C_CreateObject C_CreateObject;
  CK_C_CopyObject C_CopyObject;
  CK_C_DestroyObject C_DestroyObject;
  CK_C_GetObjectSize C_GetObjectSize;
  CK_C_GetAttributeValue C_GetAttributeValue;
  CK_C_SetAttributeValue C_SetAttributeValue;
  CK_C_FindObjectsInit C_FindObjectsInit;
  CK_C_FindObjects C_FindObjects;
  CK_C_FindObjectsFinal C_FindObjectsFinal;
  CK_C_EncryptInit C_EncryptInit;
  CK_C_Encrypt C_Encrypt;
  CK_C_EncryptUpdate C_EncryptUpdate;
  CK_C_EncryptFinal C_EncryptFinal;
  CK_C_DecryptInit C_DecryptInit;
  CK_C_Decrypt C_Decrypt;
  CK_C_DecryptUpdate C_DecryptUpdate;
  CK_C_DecryptFinal C_DecryptFinal;
  CK_C_DigestInit C_DigestInit;
  CK_C_Digest C_Digest;
  CK_C_DigestUpdate C_DigestUpdate;
  CK_C_DigestKey C_DigestKey;
  CK_C_DigestFinal C_DigestFinal;
  CK_C_SignInit C_SignInit;
  CK_C_Sign C_Sign;
  CK_C_SignUpdate C_SignUpdate;
  CK_C_SignFinal C_SignFinal;
  CK_C_SignRecoverInit C_SignRecoverInit;
  CK_C_SignRecover C_SignRecover;
  CK_C_VerifyInit C_VerifyInit;
  CK_C_Verify C_Verify;
  CK_C_VerifyUpdate C_VerifyUpdate;
  CK_C_VerifyFinal C_VerifyFinal;
  CK_C_VerifyRecoverInit C_VerifyRecoverInit;
  CK_C_VerifyRecover C_VerifyRecover;
  CK_C_DigestEncryptUpdate C_DigestEncryptUpdate;
  CK_C_DecryptDigestUpdate C_DecryptDigestUpdate;
  CK_C_SignEncryptUpdate C_SignEncryptUpdate;
  CK_C_DecryptVerifyUpdate C_DecryptVerifyUpdate;
  CK_C_GenerateKey C_GenerateKey;
  CK_C_GenerateKeyPair C_GenerateKeyPair;
  CK_C_WrapKey C_WrapKey;
  CK_C_UnwrapKey C_UnwrapKey;
  CK_C_DeriveKey C_DeriveKey;
  CK_C_SeedRandom C_SeedRandom;
  CK_C_GenerateRandom C_GenerateRandom;
  CK_C_GetFunctionStatus C_GetFunctionStatus;
  CK_C_CancelFunction C_CancelFunction;
  CK_C_WaitForSlotEvent C_WaitForSlotEvent;
} CK_FUNCTION_LIST;

#define CKR_OK 0
#define CKR_CRYPTOKI_ALREADY_INITIALIZED 0x191UL
#define CKM_RSA_PKCS_KEY_PAIR_GEN 0x0UL
#define CKM_RSA_PKCS 0x1UL
#define CKM_SHA1_RSA_PKCS 0x6UL
#define CKM_SHA256_RSA_PKCS 0x40UL
#define CKM_SHA384_RSA_PKCS 0x41UL
#define CKM_SHA512_RSA_PKCS 0x42UL
#define CKM_MD5 0x210UL
#define CKM_SHA_1 0x220UL
#define CKM_SHA256 0x250UL
#define CKM_SHA384 0x260UL
#define CKM_SHA512 0x270UL
#define CKM_SHA224 0x255UL
#define CKM_EC_KEY_PAIR_GEN 0x1040UL
#define CKM_ECDSA 0x1041UL
#define CKM_ECDSA_SHA1 0x1042UL
#define CKM_ECDSA_SHA224 0x1043UL
#define CKM_ECDSA_SHA256 0x1044UL
#define CKM_ECDSA_SHA384 0x1045UL
#define CKM_ECDSA_SHA512 0x1046UL
#define CKM_ECDH1_DERIVE 0x1050UL
#define CKM_AES_KEY_GEN 0x1080UL
#define CKM_AES_ECB 0x1081UL
#define CKM_AES_CBC 0x1082UL
#define CKM_AES_CBC_PAD 0x1085UL
#define CKM_AES_CTR 0x1086UL
#define CKM_AES_GCM 0x1087UL

typedef struct JcP11Module {
  void *dl;
  CK_FUNCTION_LIST *fn;
  int initialized;
} JcP11Module;

typedef struct JcP11Prov {
  JcP11Module *mod;
  CK_SLOT_ID slot;
  int configured;
  int logged_in;
  char name[128];
  char label[128];
} JcP11Prov;

static int64_t p11_str(const char *s) { return jc_cstr(s ? s : ""); }
static void p11_throw(const char *cls, const char *msg) {
  jc_throw_sec(cls, msg ? msg : "");
}

static int64_t p11_exc_new(CK_RV rv) {
  jc_class *k = jc_class_for_name("sun/security/pkcs11/wrapper/PKCS11Exception");
  if (!k) k = jc_class_for_name("java/lang/Exception");
  jc_object *o = (jc_object *)jc_alloc(k);
  char msg[64];
  snprintf(msg, sizeof msg, "PKCS#11 error 0x%lx", (unsigned long)rv);
  int64_t ms = p11_str(msg);
  jc_throwable_init((int64_t)(intptr_t)o, ms);
  *(int64_t *)((char *)o + 40) = (int64_t)rv;
  *(int64_t *)((char *)o + 48) = ms;
  return (int64_t)(intptr_t)o;
}

static void p11_check(CK_RV rv) {
  if (rv != CKR_OK) jc_throw(p11_exc_new(rv));
}

static JcP11Module *p11_module_of(int64_t self) {
  if (!self) jc_throw_null();
  JcP11Module *m = *(JcP11Module **)((char *)(intptr_t)self + 8);
  if (!m || !m->fn) p11_throw("java/lang/IllegalStateException", "PKCS#11 module not initialized");
  return m;
}

static JcP11Prov *p11_prov_of(int64_t self) {
  if (!self) jc_throw_null();
  JcP11Prov *p = *(JcP11Prov **)((char *)(intptr_t)self + 16);
  if (!p) {
    p = (JcP11Prov *)GC_MALLOC(sizeof(JcP11Prov));
    memset(p, 0, sizeof *p);
    *(JcP11Prov **)((char *)(intptr_t)self + 16) = p;
  }
  return p;
}

static char *p11_dup(const char *s) {
  if (!s) return NULL;
  size_t n = strlen(s);
  char *r = (char *)GC_MALLOC(n + 1);
  memcpy(r, s, n + 1);
  return r;
}

static char *p11_trim(char *s) {
  if (!s) return s;
  while (*s && isspace((unsigned char)*s)) s++;
  size_t n = strlen(s);
  while (n > 0 && isspace((unsigned char)s[n - 1])) s[--n] = 0;
  return s;
}

static char *p11_chars_utf8(int64_t arr, size_t *outlen) {
  if (!arr) { if (outlen) *outlen = 0; return NULL; }
  jc_array *a = (jc_array *)(intptr_t)arr;
  int32_t n = a->length;
  uint16_t *ch = (uint16_t *)a->data;
  uint8_t *out = (uint8_t *)GC_MALLOC((size_t)n * 4 + 1);
  size_t o = 0;
  for (int32_t i = 0; i < n; i++) {
    uint32_t c = ch[i];
    if (c >= 0xD800 && c <= 0xDBFF && i + 1 < n && ch[i + 1] >= 0xDC00 && ch[i + 1] <= 0xDFFF)
      c = 0x10000 + ((c - 0xD800) << 10) + (ch[++i] - 0xDC00);
    if (c < 0x80) out[o++] = (uint8_t)c;
    else if (c < 0x800) { out[o++] = (uint8_t)(0xC0 | (c >> 6)); out[o++] = (uint8_t)(0x80 | (c & 0x3F)); }
    else if (c < 0x10000) {
      out[o++] = (uint8_t)(0xE0 | (c >> 12));
      out[o++] = (uint8_t)(0x80 | ((c >> 6) & 0x3F));
      out[o++] = (uint8_t)(0x80 | (c & 0x3F));
    } else {
      out[o++] = (uint8_t)(0xF0 | (c >> 18));
      out[o++] = (uint8_t)(0x80 | ((c >> 12) & 0x3F));
      out[o++] = (uint8_t)(0x80 | ((c >> 6) & 0x3F));
      out[o++] = (uint8_t)(0x80 | (c & 0x3F));
    }
  }
  out[o] = 0;
  if (outlen) *outlen = o;
  return (char *)out;
}

static int64_t p11_char_array(const CK_UTF8CHAR *p, size_t n) {
  if (!p) n = 0;
  jc_array *a = (jc_array *)jc_newarray(jc_class_for_name("[C"), (int32_t)n, 2);
  uint16_t *d = (uint16_t *)a->data;
  for (size_t i = 0; i < n; i++) d[i] = (uint16_t)p[i];
  return (int64_t)(intptr_t)a;
}

static int64_t p11_long_array(const CK_ULONG *v, size_t n) {
  jc_array *a = (jc_array *)jc_newarray(jc_class_for_name("[J"), (int32_t)n, 8);
  int64_t *d = (int64_t *)a->data;
  for (size_t i = 0; i < n; i++) d[i] = (int64_t)v[i];
  return (int64_t)(intptr_t)a;
}

static int64_t p11_new_obj(const char *cls) {
  jc_class *k = jc_class_for_name(cls);
  if (!k) k = jc_class_for_name("java/lang/Object");
  return (int64_t)(intptr_t)jc_alloc(k);
}

static int64_t p11_version_obj(CK_VERSION v) {
  int64_t o = p11_new_obj("sun/security/pkcs11/wrapper/CK_VERSION");
  *(int64_t *)((char *)(intptr_t)o + 8) = (int64_t)v.major;
  *(int64_t *)((char *)(intptr_t)o + 16) = (int64_t)v.minor;
  return o;
}

static int p11_open_module(const char *library, JcP11Module **out, char *err, size_t errcap) {
  if (!library || !*library) {
    snprintf(err, errcap, "no PKCS#11 library configured");
    return 0;
  }
  void *h = jc_dl_open_search(library);
  if (!h) {
    const char *e = jc_dl_error();
    snprintf(err, errcap, "failed to load PKCS#11 library %s: %.160s", library, e ? e : "unknown error");
    return 0;
  }
  CK_C_GetFunctionList getList = (CK_C_GetFunctionList)jc_dl_symbol(h, "C_GetFunctionList");
  if (!getList) {
    snprintf(err, errcap, "library %s does not export C_GetFunctionList", library);
    return 0;
  }
  CK_FUNCTION_LIST *fn = NULL;
  CK_RV rv = getList((void **)&fn);
  if (rv != CKR_OK || !fn) {
    snprintf(err, errcap, "C_GetFunctionList failed (0x%lx)", (unsigned long)rv);
    return 0;
  }
  rv = fn->C_Initialize(NULL);
  if (rv != CKR_OK && rv != CKR_CRYPTOKI_ALREADY_INITIALIZED) {
    snprintf(err, errcap, "C_Initialize failed (0x%lx)", (unsigned long)rv);
    return 0;
  }
  JcP11Module *m = (JcP11Module *)GC_MALLOC(sizeof(JcP11Module));
  memset(m, 0, sizeof *m);
  m->dl = h;
  m->fn = fn;
  m->initialized = 1;
  *out = m;
  return 1;
}

/* ---------------------------------------------------- provider integration */

void jc_p11_sunpkcs11_init(int64_t self) {
  if (!self) jc_throw_null();
  JcP11Prov *p = (JcP11Prov *)GC_MALLOC(sizeof(JcP11Prov));
  memset(p, 0, sizeof *p);
  snprintf(p->name, sizeof p->name, "SunPKCS11");
  *(JcP11Prov **)((char *)(intptr_t)self + 16) = p;
  double v = 21.0;
  int64_t bits;
  memcpy(&bits, &v, sizeof bits);
  jc_provider_init_obj(self, p11_str("SunPKCS11"), bits, p11_str("Unconfigured and unusable PKCS11 provider"));
}

int32_t jc_p11_sunpkcs11_isConfigured(int64_t self) {
  if (!self) return 0;
  JcP11Prov *p = *(JcP11Prov **)((char *)(intptr_t)self + 16);
  return p && p->configured ? 1 : 0;
}

static void p11_add_service(int64_t self, const char *type, const char *alg) {
  char key[192];
  snprintf(key, sizeof key, "%s.%s", type, alg);
  jc_provider_put(self, p11_str(key), p11_str("sun.security.pkcs11.SunPKCS11"));
}

static int p11_has_mech(const CK_MECHANISM_TYPE *mechs, CK_ULONG n, CK_MECHANISM_TYPE want) {
  for (CK_ULONG i = 0; i < n; i++) if (mechs[i] == want) return 1;
  return 0;
}

int64_t jc_p11_sunpkcs11_configure(int64_t self, int64_t pathStr) {
  if (!self) jc_throw_null();
  JcP11Prov *p = p11_prov_of(self);
  if (p->configured) p11_throw("java/security/InvalidParameterException", "PKCS11 provider already configured");
  if (!pathStr) p11_throw("java/security/InvalidParameterException", "null configuration file");
  char *path = jc_utf8(pathStr);
  if (!path || !*path) p11_throw("java/security/InvalidParameterException", "empty configuration file");
  FILE *fp = jc_sys_fopen(path, "r");
  if (!fp) {
    char msg[512];
    snprintf(msg, sizeof msg, "PKCS11 config file not found: %s", path);
    p11_throw("java/security/InvalidParameterException", msg);
  }
  char name[128] = "SunPKCS11";
  char library[1024] = "";
  char tokenLabel[128] = "";
  long slotLong = -1;
  long slotIndex = 0;
  char line[2048];
  while (fgets(line, sizeof line, fp)) {
    char *hash = strchr(line, '#'); if (hash) *hash = 0;
    char *semi = strchr(line, ';'); if (semi) *semi = 0;
    char *eq = strchr(line, '=');
    if (!eq) continue;
    *eq = 0;
    char *k = p11_trim(line);
    char *val = p11_trim(eq + 1);
    if (strcasecmp(k, "name") == 0) {
      if (*val) snprintf(name, sizeof name, "%s", val);
    } else if (strcasecmp(k, "library") == 0) {
      snprintf(library, sizeof library, "%s", val);
    } else if (strcasecmp(k, "tokenLabel") == 0) {
      snprintf(tokenLabel, sizeof tokenLabel, "%s", val);
    } else if (strcasecmp(k, "slot") == 0) {
      slotLong = strtol(val, NULL, 0);
    } else if (strcasecmp(k, "slotListIndex") == 0) {
      slotIndex = strtol(val, NULL, 0);
    }
  }
  fclose(fp);
  if (!library[0]) {
    p11_throw("java/security/InvalidParameterException", "Invalid configuration file: no library specified");
  }
  char err[512];
  JcP11Module *mod = NULL;
  if (!p11_open_module(library, &mod, err, sizeof err))
    p11_throw("java/security/InvalidParameterException", err);
  CK_ULONG slotCount = 0;
  CK_RV rv = mod->fn->C_GetSlotList(1, NULL, &slotCount);
  if (rv != CKR_OK || slotCount == 0) {
    char msg[96];
    snprintf(msg, sizeof msg, "PKCS#11 token not present (0x%lx)", (unsigned long)rv);
    p11_throw("java/security/InvalidParameterException", msg);
  }
  CK_SLOT_ID *slots = (CK_SLOT_ID *)GC_MALLOC(sizeof(CK_SLOT_ID) * (size_t)slotCount);
  rv = mod->fn->C_GetSlotList(1, slots, &slotCount);
  p11_check(rv);
  CK_SLOT_ID chosen = 0;
  int found = 0;
  if (slotLong >= 0) {
    for (CK_ULONG i = 0; i < slotCount; i++) if ((long)slots[i] == slotLong) { chosen = slots[i]; found = 1; break; }
  } else if (tokenLabel[0]) {
    for (CK_ULONG i = 0; i < slotCount; i++) {
      CK_TOKEN_INFO ti; memset(&ti, 0, sizeof ti);
      if (mod->fn->C_GetTokenInfo(slots[i], &ti) != CKR_OK) continue;
      char lab[33]; memcpy(lab, ti.label, 32); lab[32] = 0;
      char *t = p11_trim(lab);
      if (strcmp(t, tokenLabel) == 0) { chosen = slots[i]; found = 1; break; }
    }
  } else if (slotIndex >= 0 && (CK_ULONG)slotIndex < slotCount) {
    chosen = slots[slotIndex]; found = 1;
  }
  if (!found) p11_throw("java/security/InvalidParameterException", "no matching PKCS#11 slot found");
  CK_TOKEN_INFO ti; memset(&ti, 0, sizeof ti);
  rv = mod->fn->C_GetTokenInfo(chosen, &ti);
  if (rv != CKR_OK) {
    char msg[96]; snprintf(msg, sizeof msg, "C_GetTokenInfo failed (0x%lx)", (unsigned long)rv);
    p11_throw("java/security/InvalidParameterException", msg);
  }
  char label[33]; memcpy(label, ti.label, 32); label[32] = 0;
  char *trimmed = p11_trim(label);
  p->mod = mod;
  p->slot = chosen;
  p->configured = 1;
  snprintf(p->name, sizeof p->name, "%s", name);
  snprintf(p->label, sizeof p->label, "%s", trimmed);
  char info[256];
  snprintf(info, sizeof info, "SunPKCS11 %s using library %s", p->label[0] ? p->label : "token", library);
  jc_provider_set_identity(self, name, info, 21.0);

  CK_ULONG mechCount = 0;
  mod->fn->C_GetMechanismList(chosen, NULL, &mechCount);
  CK_MECHANISM_TYPE *mechs = NULL;
  if (mechCount > 0) {
    mechs = (CK_MECHANISM_TYPE *)GC_MALLOC(sizeof(CK_MECHANISM_TYPE) * (size_t)mechCount);
    if (mod->fn->C_GetMechanismList(chosen, mechs, &mechCount) != CKR_OK) mechCount = 0;
  }
  int has_sha1 = p11_has_mech(mechs, mechCount, CKM_SHA_1);
  int has_sha256 = p11_has_mech(mechs, mechCount, CKM_SHA256);
  int has_sha384 = p11_has_mech(mechs, mechCount, CKM_SHA384);
  int has_sha512 = p11_has_mech(mechs, mechCount, CKM_SHA512);
  if (has_sha1) p11_add_service(self, "MessageDigest", "SHA-1");
  if (p11_has_mech(mechs, mechCount, CKM_MD5)) p11_add_service(self, "MessageDigest", "MD5");
  if (p11_has_mech(mechs, mechCount, CKM_SHA224)) p11_add_service(self, "MessageDigest", "SHA-224");
  if (has_sha256) p11_add_service(self, "MessageDigest", "SHA-256");
  if (has_sha384) p11_add_service(self, "MessageDigest", "SHA-384");
  if (has_sha512) p11_add_service(self, "MessageDigest", "SHA-512");

  int aes = p11_has_mech(mechs, mechCount, CKM_AES_CBC) || p11_has_mech(mechs, mechCount, CKM_AES_ECB) ||
            p11_has_mech(mechs, mechCount, CKM_AES_GCM) || p11_has_mech(mechs, mechCount, CKM_AES_KEY_GEN);
  if (aes) {
    p11_add_service(self, "Cipher", "AES");
    if (p11_has_mech(mechs, mechCount, CKM_AES_ECB)) {
      p11_add_service(self, "Cipher", "AES/ECB/PKCS5Padding");
      p11_add_service(self, "Cipher", "AES/ECB/NoPadding");
    }
    if (p11_has_mech(mechs, mechCount, CKM_AES_CBC) || p11_has_mech(mechs, mechCount, CKM_AES_CBC_PAD)) {
      p11_add_service(self, "Cipher", "AES/CBC/PKCS5Padding");
      p11_add_service(self, "Cipher", "AES/CBC/NoPadding");
    }
    if (p11_has_mech(mechs, mechCount, CKM_AES_CTR)) p11_add_service(self, "Cipher", "AES/CTR/NoPadding");
    if (p11_has_mech(mechs, mechCount, CKM_AES_GCM)) p11_add_service(self, "Cipher", "AES/GCM/NoPadding");
    p11_add_service(self, "KeyGenerator", "AES");
  }
  int rsa = p11_has_mech(mechs, mechCount, CKM_RSA_PKCS) || p11_has_mech(mechs, mechCount, CKM_RSA_PKCS_KEY_PAIR_GEN);
  if (rsa) {
    p11_add_service(self, "Cipher", "RSA/ECB/PKCS1Padding");
    p11_add_service(self, "Cipher", "RSA/ECB/NoPadding");
    p11_add_service(self, "KeyPairGenerator", "RSA");
    p11_add_service(self, "KeyFactory", "RSA");
    if (p11_has_mech(mechs, mechCount, CKM_SHA1_RSA_PKCS)) p11_add_service(self, "Signature", "SHA1withRSA");
    if (p11_has_mech(mechs, mechCount, CKM_SHA256_RSA_PKCS)) p11_add_service(self, "Signature", "SHA256withRSA");
    if (p11_has_mech(mechs, mechCount, CKM_SHA384_RSA_PKCS)) p11_add_service(self, "Signature", "SHA384withRSA");
    if (p11_has_mech(mechs, mechCount, CKM_SHA512_RSA_PKCS)) p11_add_service(self, "Signature", "SHA512withRSA");
  }
  int ec = p11_has_mech(mechs, mechCount, CKM_EC_KEY_PAIR_GEN) || p11_has_mech(mechs, mechCount, CKM_ECDSA);
  if (ec) {
    p11_add_service(self, "KeyPairGenerator", "EC");
    p11_add_service(self, "KeyFactory", "EC");
    if (p11_has_mech(mechs, mechCount, CKM_ECDSA_SHA1)) p11_add_service(self, "Signature", "SHA1withECDSA");
    if (p11_has_mech(mechs, mechCount, CKM_ECDSA_SHA224)) p11_add_service(self, "Signature", "SHA224withECDSA");
    if (p11_has_mech(mechs, mechCount, CKM_ECDSA_SHA256)) p11_add_service(self, "Signature", "SHA256withECDSA");
    if (p11_has_mech(mechs, mechCount, CKM_ECDSA_SHA384)) p11_add_service(self, "Signature", "SHA384withECDSA");
    if (p11_has_mech(mechs, mechCount, CKM_ECDSA_SHA512)) p11_add_service(self, "Signature", "SHA512withECDSA");
    if (p11_has_mech(mechs, mechCount, CKM_ECDH1_DERIVE)) p11_add_service(self, "KeyAgreement", "ECDH");
  }
  p11_add_service(self, "SecureRandom", "PKCS11");
  return self;
}

void jc_p11_provider_login(int64_t self, int64_t subject, int64_t handler) {
  (void)subject; (void)handler;
  JcP11Prov *p = p11_prov_of(self);
  if (!p->configured) p11_throw("javax/security/auth/login/LoginException", "PKCS11 provider not configured");
  p->logged_in = 1;
}

void jc_p11_provider_logout(int64_t self) {
  JcP11Prov *p = p11_prov_of(self);
  if (!p->configured) p11_throw("javax/security/auth/login/LoginException", "PKCS11 provider not configured");
  p->logged_in = 0;
}

void jc_p11_provider_setCallbackHandler(int64_t self, int64_t handler) {
  (void)self; (void)handler;
}

/* ----------------------------------------------------- wrapper value types */

void jc_p11_exc_init(int64_t self, int64_t code, int64_t msg) {
  *(int64_t *)((char *)(intptr_t)self + 40) = code;
  *(int64_t *)((char *)(intptr_t)self + 48) = msg;
  jc_throwable_init(self, msg ? msg : p11_str("PKCS#11 error"));
}
int64_t jc_p11_exc_getErrorCode(int64_t self) { return *(int64_t *)((char *)(intptr_t)self + 40); }
int64_t jc_p11_exc_getMessage(int64_t self) {
  int64_t m = *(int64_t *)((char *)(intptr_t)self + 48);
  return m ? m : jc_throwable_getMessage(self);
}
int32_t jc_p11_exc_match(int64_t self, int64_t rv) {
  (void)rv;
  return *(int64_t *)((char *)(intptr_t)self + 40) == 0 ? 1 : 0;
}

void jc_p11_version_init(int64_t self, int32_t major, int32_t minor) {
  *(int64_t *)((char *)(intptr_t)self + 8) = (int64_t)(major & 0xff);
  *(int64_t *)((char *)(intptr_t)self + 16) = (int64_t)(minor & 0xff);
}
int64_t jc_p11_version_toString(int64_t self) {
  char buf[64];
  snprintf(buf, sizeof buf, "Version %ld.%ld", (long)(*(int64_t *)((char *)(intptr_t)self + 8) & 0xff),
           (long)(*(int64_t *)((char *)(intptr_t)self + 16) & 0xff));
  return p11_str(buf);
}

void jc_p11_mech_init1(int64_t self, int64_t mech) {
  *(int64_t *)((char *)(intptr_t)self + 8) = mech;
  *(int64_t *)((char *)(intptr_t)self + 16) = 0;
}
void jc_p11_mech_init2(int64_t self, int64_t mech, int64_t paramArr) {
  *(int64_t *)((char *)(intptr_t)self + 8) = mech;
  *(int64_t *)((char *)(intptr_t)self + 16) = paramArr;
}

void jc_p11_attr_init(int64_t self) {
  *(int64_t *)((char *)(intptr_t)self + 8) = 0;
  *(int64_t *)((char *)(intptr_t)self + 16) = 0;
}
void jc_p11_attr_init_type(int64_t self, int64_t type) {
  jc_p11_attr_init(self);
  *(int64_t *)((char *)(intptr_t)self + 8) = type;
}
void jc_p11_attr_init_obj(int64_t self, int64_t type, int64_t val) {
  *(int64_t *)((char *)(intptr_t)self + 8) = type;
  *(int64_t *)((char *)(intptr_t)self + 16) = val;
}
void jc_p11_attr_init_bool(int64_t self, int64_t type, int32_t val) {
  jc_p11_attr_init_obj(self, type, jc_box(jc_class_for_name("java/lang/Boolean"), val != 0 ? 1 : 0));
}
void jc_p11_attr_init_long(int64_t self, int64_t type, int64_t val) {
  jc_p11_attr_init_obj(self, type, jc_box(jc_class_for_name("java/lang/Long"), val));
}
int64_t jc_p11_attr_getByteArray(int64_t self) {
  int64_t v = *(int64_t *)((char *)(intptr_t)self + 16);
  if (!v) return 0;
  jc_class *k = jc_class_of(v);
  if (k && k->name && strcmp(k->name, "[B") == 0) return v;
  if (k && k->name && strcmp(k->name, "[C") == 0) {
    size_t n = 0;
    char *u = p11_chars_utf8(v, &n);
    return jc_new_bytes(u, n);
  }
  return 0;
}
int64_t jc_p11_attr_getLong(int64_t self) {
  int64_t v = *(int64_t *)((char *)(intptr_t)self + 16);
  if (!v) return 0;
  jc_class *k = jc_class_of(v);
  if (k && k->name && (strcmp(k->name, "java/lang/Long") == 0 || strcmp(k->name, "java/lang/Integer") == 0 ||
                       strcmp(k->name, "java/lang/Short") == 0 || strcmp(k->name, "java/lang/Byte") == 0))
    return jc_unbox(v);
  if (k && k->name && strcmp(k->name, "[B") == 0) {
    jc_array *a = (jc_array *)(intptr_t)v;
    uint64_t x = 0;
    for (int32_t i = 0; i < a->length && i < 8; i++) x = (x << 8) | (uint8_t)a->data[i];
    return (int64_t)x;
  }
  return 0;
}
int32_t jc_p11_attr_getBoolean(int64_t self) {
  int64_t v = jc_p11_attr_getLong(self);
  return v != 0 ? 1 : 0;
}
void jc_p11_cinit_init(int64_t self) {
  memset((char *)(intptr_t)self + 8, 0, 48);
}

/* ----------------------------------------------------- wrapper module calls */

void jc_p11_noop(void) {}
int64_t jc_p11_freeMechanism(int64_t p) { return 0; }

static void p11_set_handle(int64_t self, JcP11Module *m) {
  *(JcP11Module **)((char *)(intptr_t)self + 8) = m;
}

void jc_p11_module_init(int64_t self, int64_t libStr, int64_t resStr) {
  (void)resStr;
  if (!self) jc_throw_null();
  char *lib = jc_utf8(libStr);
  char err[512];
  JcP11Module *m = NULL;
  if (!p11_open_module(lib, &m, err, sizeof err)) p11_throw("java/io/IOException", err);
  p11_set_handle(self, m);
}

int64_t jc_p11_getInstance(int64_t libStr, int64_t resStr, int64_t initArgs, int32_t useSecmod) {
  (void)resStr; (void)initArgs; (void)useSecmod;
  int64_t self = p11_new_obj("sun/security/pkcs11/wrapper/PKCS11");
  jc_p11_module_init(self, libStr, 0);
  return self;
}

int64_t jc_p11_getVersion(int64_t self) {
  JcP11Module *m = p11_module_of(self);
  CK_INFO info; memset(&info, 0, sizeof info);
  CK_RV rv = m->fn->C_GetInfo(&info);
  if (rv != CKR_OK) {
    CK_VERSION v = m->fn->version;
    return p11_version_obj(v);
  }
  return p11_version_obj(info.cryptokiVersion);
}

int64_t jc_p11_C_GetInfo(int64_t self) {
  JcP11Module *m = p11_module_of(self);
  CK_INFO info; memset(&info, 0, sizeof info);
  p11_check(m->fn->C_GetInfo(&info));
  int64_t o = p11_new_obj("sun/security/pkcs11/wrapper/CK_INFO");
  *(int64_t *)((char *)(intptr_t)o + 8) = p11_version_obj(info.cryptokiVersion);
  *(int64_t *)((char *)(intptr_t)o + 16) = p11_char_array(info.manufacturerID, 32);
  *(int64_t *)((char *)(intptr_t)o + 24) = (int64_t)info.flags;
  *(int64_t *)((char *)(intptr_t)o + 32) = p11_char_array(info.libraryDescription, 32);
  *(int64_t *)((char *)(intptr_t)o + 40) = p11_version_obj(info.libraryVersion);
  return o;
}

int64_t jc_p11_C_GetSlotList(int64_t self, int32_t tokenPresent) {
  JcP11Module *m = p11_module_of(self);
  CK_ULONG count = 0;
  p11_check(m->fn->C_GetSlotList(tokenPresent ? 1 : 0, NULL, &count));
  CK_SLOT_ID *slots = count ? (CK_SLOT_ID *)GC_MALLOC(sizeof(CK_SLOT_ID) * (size_t)count) : NULL;
  if (count) p11_check(m->fn->C_GetSlotList(tokenPresent ? 1 : 0, slots, &count));
  return p11_long_array(slots, (size_t)count);
}

int64_t jc_p11_C_GetSlotInfo(int64_t self, int64_t slot) {
  JcP11Module *m = p11_module_of(self);
  CK_SLOT_INFO info; memset(&info, 0, sizeof info);
  p11_check(m->fn->C_GetSlotInfo((CK_SLOT_ID)slot, &info));
  int64_t o = p11_new_obj("sun/security/pkcs11/wrapper/CK_SLOT_INFO");
  *(int64_t *)((char *)(intptr_t)o + 8) = p11_char_array(info.slotDescription, 64);
  *(int64_t *)((char *)(intptr_t)o + 16) = p11_char_array(info.manufacturerID, 32);
  *(int64_t *)((char *)(intptr_t)o + 24) = (int64_t)info.flags;
  *(int64_t *)((char *)(intptr_t)o + 32) = p11_version_obj(info.hardwareVersion);
  *(int64_t *)((char *)(intptr_t)o + 40) = p11_version_obj(info.firmwareVersion);
  return o;
}

int64_t jc_p11_C_GetTokenInfo(int64_t self, int64_t slot) {
  JcP11Module *m = p11_module_of(self);
  CK_TOKEN_INFO info; memset(&info, 0, sizeof info);
  p11_check(m->fn->C_GetTokenInfo((CK_SLOT_ID)slot, &info));
  int64_t o = p11_new_obj("sun/security/pkcs11/wrapper/CK_TOKEN_INFO");
  char *p = (char *)(intptr_t)o;
  *(int64_t *)(p + 8) = p11_char_array(info.label, 32);
  *(int64_t *)(p + 16) = p11_char_array(info.manufacturerID, 32);
  *(int64_t *)(p + 24) = p11_char_array(info.model, 16);
  *(int64_t *)(p + 32) = p11_char_array(info.serialNumber, 16);
  *(int64_t *)(p + 40) = (int64_t)info.flags;
  *(int64_t *)(p + 48) = (int64_t)info.ulMaxSessionCount;
  *(int64_t *)(p + 56) = (int64_t)info.ulSessionCount;
  *(int64_t *)(p + 64) = (int64_t)info.ulMaxRwSessionCount;
  *(int64_t *)(p + 72) = (int64_t)info.ulRwSessionCount;
  *(int64_t *)(p + 80) = (int64_t)info.ulMaxPinLen;
  *(int64_t *)(p + 88) = (int64_t)info.ulMinPinLen;
  *(int64_t *)(p + 96) = (int64_t)info.ulTotalPublicMemory;
  *(int64_t *)(p + 104) = (int64_t)info.ulFreePublicMemory;
  *(int64_t *)(p + 112) = (int64_t)info.ulTotalPrivateMemory;
  *(int64_t *)(p + 120) = (int64_t)info.ulFreePrivateMemory;
  *(int64_t *)(p + 128) = p11_version_obj(info.hardwareVersion);
  *(int64_t *)(p + 136) = p11_version_obj(info.firmwareVersion);
  *(int64_t *)(p + 144) = p11_char_array((const CK_UTF8CHAR *)info.utcTime, 16);
  return o;
}

int64_t jc_p11_C_GetMechanismList(int64_t self, int64_t slot) {
  JcP11Module *m = p11_module_of(self);
  CK_ULONG count = 0;
  p11_check(m->fn->C_GetMechanismList((CK_SLOT_ID)slot, NULL, &count));
  CK_MECHANISM_TYPE *mechs = count ? (CK_MECHANISM_TYPE *)GC_MALLOC(sizeof(CK_MECHANISM_TYPE) * (size_t)count) : NULL;
  if (count) p11_check(m->fn->C_GetMechanismList((CK_SLOT_ID)slot, mechs, &count));
  return p11_long_array(mechs, (size_t)count);
}

int64_t jc_p11_C_GetMechanismInfo(int64_t self, int64_t slot, int64_t mech) {
  JcP11Module *m = p11_module_of(self);
  CK_MECHANISM_INFO info; memset(&info, 0, sizeof info);
  p11_check(m->fn->C_GetMechanismInfo((CK_SLOT_ID)slot, (CK_MECHANISM_TYPE)mech, &info));
  int64_t o = p11_new_obj("sun/security/pkcs11/wrapper/CK_MECHANISM_INFO");
  char *p = (char *)(intptr_t)o;
  *(int64_t *)(p + 8) = (int64_t)info.ulMinKeySize;
  *(int64_t *)(p + 16) = (int64_t)info.ulMaxKeySize;
  *(int64_t *)(p + 24) = (int64_t)info.flags;
  *(int32_t *)(p + 32) = (int32_t)info.ulMinKeySize;
  *(int32_t *)(p + 40) = (int32_t)info.ulMaxKeySize;
  return o;
}

int64_t jc_p11_C_OpenSession(int64_t self, int64_t slot, int64_t flags, int64_t app, int64_t notify) {
  (void)app; (void)notify;
  JcP11Module *m = p11_module_of(self);
  CK_SESSION_HANDLE h = 0;
  p11_check(m->fn->C_OpenSession((CK_SLOT_ID)slot, (CK_FLAGS)flags, NULL, NULL, &h));
  return (int64_t)h;
}
void jc_p11_C_CloseSession(int64_t self, int64_t session) {
  JcP11Module *m = p11_module_of(self);
  p11_check(m->fn->C_CloseSession((CK_SESSION_HANDLE)session));
}
int64_t jc_p11_C_GetSessionInfo(int64_t self, int64_t session) {
  JcP11Module *m = p11_module_of(self);
  CK_SESSION_INFO info; memset(&info, 0, sizeof info);
  p11_check(m->fn->C_GetSessionInfo((CK_SESSION_HANDLE)session, &info));
  int64_t o = p11_new_obj("sun/security/pkcs11/wrapper/CK_SESSION_INFO");
  char *p = (char *)(intptr_t)o;
  *(int64_t *)(p + 8) = (int64_t)info.slotID;
  *(int64_t *)(p + 16) = (int64_t)info.state;
  *(int64_t *)(p + 24) = (int64_t)info.flags;
  *(int64_t *)(p + 32) = (int64_t)info.ulDeviceError;
  return o;
}
void jc_p11_C_Login(int64_t self, int64_t session, int64_t userType, int64_t pwArr) {
  JcP11Module *m = p11_module_of(self);
  size_t len = 0;
  char *pw = p11_chars_utf8(pwArr, &len);
  p11_check(m->fn->C_Login((CK_SESSION_HANDLE)session, (CK_USER_TYPE)userType, (CK_UTF8CHAR *)pw, (CK_ULONG)len));
}
void jc_p11_C_Logout(int64_t self, int64_t session) {
  JcP11Module *m = p11_module_of(self);
  p11_check(m->fn->C_Logout((CK_SESSION_HANDLE)session));
}

/* attribute arrays */
typedef struct P11AttrBuf {
  CK_ATTRIBUTE *attrs;
  int32_t count;
  uint8_t **temps;
  int32_t ntemp;
} P11AttrBuf;

static void p11_attrs_from_java(int64_t arrObj, P11AttrBuf *out) {
  memset(out, 0, sizeof *out);
  if (!arrObj) return;
  jc_array *a = (jc_array *)(intptr_t)arrObj;
  int32_t n = a->length;
  out->attrs = n ? (CK_ATTRIBUTE *)GC_MALLOC(sizeof(CK_ATTRIBUTE) * (size_t)n) : NULL;
  out->count = n;
  int32_t temps = 0;
  for (int32_t i = 0; i < n; i++) {
    int64_t ao = *(int64_t *)(a->data + (size_t)i * 8);
    CK_ATTRIBUTE *at = &out->attrs[i];
    memset(at, 0, sizeof *at);
    if (!ao) continue;
    at->type = (CK_ATTRIBUTE_TYPE)*(int64_t *)((char *)(intptr_t)ao + 8);
    int64_t v = *(int64_t *)((char *)(intptr_t)ao + 16);
    if (!v) {
      at->pValue = NULL;
      at->ulValueLen = (CK_ULONG)-1;
      continue;
    }
    jc_class *k = jc_class_of(v);
    const char *kn = k && k->name ? k->name : "";
    if (strcmp(kn, "[B") == 0) {
      jc_array *ba = (jc_array *)(intptr_t)v;
      at->pValue = ba->data;
      at->ulValueLen = (CK_ULONG)ba->length;
    } else if (strcmp(kn, "[C") == 0) {
      size_t len = 0;
      char *u = p11_chars_utf8(v, &len);
      /* char[] attributes in PKCS#11 are UTF-8 bytes. */
      at->pValue = u;
      at->ulValueLen = (CK_ULONG)len;
      temps++;
    } else if (strcmp(kn, "java/lang/Boolean") == 0) {
      uint8_t *b = (uint8_t *)GC_MALLOC(1);
      b[0] = jc_unbox(v) != 0 ? 1 : 0;
      at->pValue = b;
      at->ulValueLen = 1;
      temps++;
    } else if (strcmp(kn, "java/lang/Long") == 0 || strcmp(kn, "java/lang/Integer") == 0) {
      uint64_t x = (uint64_t)jc_unbox(v);
      uint8_t *b = (uint8_t *)GC_MALLOC(8);
      for (int j = 0; j < 8; j++) b[j] = (uint8_t)(x >> (56 - 8 * j));
      at->pValue = b;
      at->ulValueLen = 8;
      temps++;
    } else {
      at->pValue = NULL;
      at->ulValueLen = 0;
    }
  }
  (void)temps;
  out->ntemp = temps;
}

static CK_MECHANISM p11_mech_from_java(int64_t mechObj, uint8_t **owned) {
  CK_MECHANISM m;
  memset(&m, 0, sizeof m);
  *owned = NULL;
  if (!mechObj) return m;
  m.mechanism = (CK_MECHANISM_TYPE)*(int64_t *)((char *)(intptr_t)mechObj + 8);
  int64_t p = *(int64_t *)((char *)(intptr_t)mechObj + 16);
  if (p) {
    jc_class *k = jc_class_of(p);
    const char *kn = k && k->name ? k->name : "";
    if (strcmp(kn, "[B") == 0) {
      jc_array *a = (jc_array *)(intptr_t)p;
      m.pParameter = a->data;
      m.ulParameterLen = (CK_ULONG)a->length;
    } else if (strcmp(kn, "[C") == 0) {
      size_t len = 0;
      char *u = p11_chars_utf8(p, &len);
      m.pParameter = u;
      m.ulParameterLen = (CK_ULONG)len;
    } else if (strcmp(kn, "sun/security/pkcs11/wrapper/CK_VERSION") == 0) {
      CK_VERSION *v = (CK_VERSION *)GC_MALLOC(sizeof(CK_VERSION));
      v->major = (CK_BYTE)*(int64_t *)((char *)(intptr_t)p + 8);
      v->minor = (CK_BYTE)*(int64_t *)((char *)(intptr_t)p + 16);
      m.pParameter = v;
      m.ulParameterLen = sizeof *v;
      *owned = (uint8_t *)v;
    } else if (strcmp(kn, "java/lang/Long") == 0 || strcmp(kn, "java/lang/Integer") == 0) {
      unsigned long *v = (unsigned long *)GC_MALLOC(sizeof(unsigned long));
      *v = (unsigned long)jc_unbox(p);
      m.pParameter = v;
      m.ulParameterLen = sizeof *v;
      *owned = (uint8_t *)v;
    }
  }
  return m;
}

int64_t jc_p11_C_CreateObject(int64_t self, int64_t session, int64_t attrs) {
  JcP11Module *m = p11_module_of(self);
  P11AttrBuf b; p11_attrs_from_java(attrs, &b);
  CK_OBJECT_HANDLE h = 0;
  p11_check(m->fn->C_CreateObject((CK_SESSION_HANDLE)session, b.attrs, (CK_ULONG)b.count, &h));
  return (int64_t)h;
}
void jc_p11_C_DestroyObject(int64_t self, int64_t session, int64_t obj) {
  JcP11Module *m = p11_module_of(self);
  p11_check(m->fn->C_DestroyObject((CK_SESSION_HANDLE)session, (CK_OBJECT_HANDLE)obj));
}
void jc_p11_C_GetAttributeValue(int64_t self, int64_t session, int64_t obj, int64_t attrs) {
  JcP11Module *m = p11_module_of(self);
  P11AttrBuf b; p11_attrs_from_java(attrs, &b);
  p11_check(m->fn->C_GetAttributeValue((CK_SESSION_HANDLE)session, (CK_OBJECT_HANDLE)obj, b.attrs, (CK_ULONG)b.count));
  if (!attrs) return;
  jc_array *a = (jc_array *)(intptr_t)attrs;
  for (int32_t i = 0; i < b.count && i < a->length; i++) {
    int64_t ao = *(int64_t *)(a->data + (size_t)i * 8);
    if (!ao) continue;
    int64_t v = *(int64_t *)((char *)(intptr_t)ao + 16);
    if (!v && b.attrs[i].pValue) {
      int64_t bytes = jc_new_bytes(b.attrs[i].pValue, (size_t)b.attrs[i].ulValueLen);
      *(int64_t *)((char *)(intptr_t)ao + 16) = bytes;
    }
  }
}
void jc_p11_C_FindObjectsInit(int64_t self, int64_t session, int64_t attrs) {
  JcP11Module *m = p11_module_of(self);
  P11AttrBuf b; p11_attrs_from_java(attrs, &b);
  p11_check(m->fn->C_FindObjectsInit((CK_SESSION_HANDLE)session, b.attrs, (CK_ULONG)b.count));
}
int64_t jc_p11_C_FindObjects(int64_t self, int64_t session, int64_t maxCount) {
  JcP11Module *m = p11_module_of(self);
  if (maxCount <= 0) maxCount = 32;
  CK_OBJECT_HANDLE *objs = (CK_OBJECT_HANDLE *)GC_MALLOC(sizeof(CK_OBJECT_HANDLE) * (size_t)maxCount);
  CK_ULONG count = 0;
  p11_check(m->fn->C_FindObjects((CK_SESSION_HANDLE)session, objs, (CK_ULONG)maxCount, &count));
  return p11_long_array(objs, (size_t)count);
}
void jc_p11_C_FindObjectsFinal(int64_t self, int64_t session) {
  JcP11Module *m = p11_module_of(self);
  p11_check(m->fn->C_FindObjectsFinal((CK_SESSION_HANDLE)session));
}

/* Cipher/digest/signature calls. The 64-bit out-pointer parameter in the
   public JDK 21 wrapper signatures is ignored; output buffers are handled
   in-process. */
void jc_p11_C_EncryptInit(int64_t self, int64_t session, int64_t mech, int64_t key) {
  JcP11Module *m = p11_module_of(self);
  uint8_t *own = NULL; CK_MECHANISM cm = p11_mech_from_java(mech, &own);
  p11_check(m->fn->C_EncryptInit((CK_SESSION_HANDLE)session, &cm, (CK_OBJECT_HANDLE)key));
}
void jc_p11_C_DecryptInit(int64_t self, int64_t session, int64_t mech, int64_t key) {
  JcP11Module *m = p11_module_of(self);
  uint8_t *own = NULL; CK_MECHANISM cm = p11_mech_from_java(mech, &own);
  p11_check(m->fn->C_DecryptInit((CK_SESSION_HANDLE)session, &cm, (CK_OBJECT_HANDLE)key));
}
static int32_t p11_crypt(int encrypt, int update, int64_t self, int64_t session, int64_t key,
                         int64_t inArr, int32_t inOff, int32_t inLen, int64_t outArr, int32_t outOff, int32_t outLen) {
  JcP11Module *m = p11_module_of(self);
  (void)key;
  if (!inArr || !outArr) p11_throw("java/lang/IllegalArgumentException", "null buffer");
  jc_array *in = (jc_array *)(intptr_t)inArr, *out = (jc_array *)(intptr_t)outArr;
  if (inLen < 0) inLen = in->length - inOff;
  if (outLen < 0) outLen = out->length - outOff;
  if (inOff < 0 || inLen < 0 || inOff + inLen > in->length ||
      outOff < 0 || outLen < 0 || outOff + outLen > out->length) jc_throw_aioobe();
  CK_ULONG got = (CK_ULONG)outLen;
  CK_RV rv;
  if (encrypt) {
    if (update) rv = m->fn->C_EncryptUpdate((CK_SESSION_HANDLE)session, in->data + inOff, (CK_ULONG)inLen, out->data + outOff, &got);
    else rv = m->fn->C_Encrypt((CK_SESSION_HANDLE)session, in->data + inOff, (CK_ULONG)inLen, out->data + outOff, &got);
  } else {
    if (update) rv = m->fn->C_DecryptUpdate((CK_SESSION_HANDLE)session, in->data + inOff, (CK_ULONG)inLen, out->data + outOff, &got);
    else rv = m->fn->C_Decrypt((CK_SESSION_HANDLE)session, in->data + inOff, (CK_ULONG)inLen, out->data + outOff, &got);
  }
  p11_check(rv);
  return (int32_t)got;
}
int32_t jc_p11_C_Encrypt(int64_t self, int64_t session, int64_t key, int64_t inArr, int32_t inOff, int32_t inLen, int64_t p6, int64_t outArr, int32_t outOff, int32_t outLen) {
  (void)p6;
  return p11_crypt(1, 0, self, session, key, inArr, inOff, inLen, outArr, outOff, outLen);
}
int32_t jc_p11_C_EncryptUpdate(int64_t self, int64_t session, int64_t key, int64_t inArr, int32_t inOff, int32_t inLen, int64_t p6, int64_t outArr, int32_t outOff, int32_t outLen) {
  (void)p6;
  return p11_crypt(1, 1, self, session, key, inArr, inOff, inLen, outArr, outOff, outLen);
}
int32_t jc_p11_C_EncryptFinal(int64_t self, int64_t session, int64_t key, int64_t outArr, int32_t outOff, int32_t outLen) {
  (void)key;
  JcP11Module *m = p11_module_of(self);
  if (!outArr) p11_throw("java/lang/IllegalArgumentException", "null buffer");
  jc_array *out = (jc_array *)(intptr_t)outArr;
  if (outLen < 0) outLen = out->length - outOff;
  if (outOff < 0 || outLen < 0 || outOff + outLen > out->length) jc_throw_aioobe();
  CK_ULONG got = (CK_ULONG)outLen;
  p11_check(m->fn->C_EncryptFinal((CK_SESSION_HANDLE)session, out->data + outOff, &got));
  return (int32_t)got;
}
int32_t jc_p11_C_Decrypt(int64_t self, int64_t session, int64_t key, int64_t inArr, int32_t inOff, int32_t inLen, int64_t p6, int64_t outArr, int32_t outOff, int32_t outLen) {
  (void)p6;
  return p11_crypt(0, 0, self, session, key, inArr, inOff, inLen, outArr, outOff, outLen);
}
int32_t jc_p11_C_DecryptUpdate(int64_t self, int64_t session, int64_t key, int64_t inArr, int32_t inOff, int32_t inLen, int64_t p6, int64_t outArr, int32_t outOff, int32_t outLen) {
  (void)p6;
  return p11_crypt(0, 1, self, session, key, inArr, inOff, inLen, outArr, outOff, outLen);
}
int32_t jc_p11_C_DecryptFinal(int64_t self, int64_t session, int64_t key, int64_t outArr, int32_t outOff, int32_t outLen) {
  (void)key;
  JcP11Module *m = p11_module_of(self);
  if (!outArr) p11_throw("java/lang/IllegalArgumentException", "null buffer");
  jc_array *out = (jc_array *)(intptr_t)outArr;
  if (outLen < 0) outLen = out->length - outOff;
  if (outOff < 0 || outLen < 0 || outOff + outLen > out->length) jc_throw_aioobe();
  CK_ULONG got = (CK_ULONG)outLen;
  p11_check(m->fn->C_DecryptFinal((CK_SESSION_HANDLE)session, out->data + outOff, &got));
  return (int32_t)got;
}

void jc_p11_C_DigestInit(int64_t self, int64_t session, int64_t mech) {
  JcP11Module *m = p11_module_of(self);
  uint8_t *own = NULL; CK_MECHANISM cm = p11_mech_from_java(mech, &own);
  p11_check(m->fn->C_DigestInit((CK_SESSION_HANDLE)session, &cm));
}
int32_t jc_p11_C_DigestSingle(int64_t self, int64_t session, int64_t mech, int64_t inArr, int32_t inOff, int32_t inLen, int64_t outArr, int32_t outOff, int32_t outLen) {
  JcP11Module *m = p11_module_of(self);
  uint8_t *own = NULL; CK_MECHANISM cm = p11_mech_from_java(mech, &own);
  if (!inArr || !outArr) p11_throw("java/lang/IllegalArgumentException", "null buffer");
  jc_array *in = (jc_array *)(intptr_t)inArr, *out = (jc_array *)(intptr_t)outArr;
  if (inLen < 0) inLen = in->length - inOff;
  if (outLen < 0) outLen = out->length - outOff;
  if (inOff < 0 || inLen < 0 || inOff + inLen > in->length ||
      outOff < 0 || outLen < 0 || outOff + outLen > out->length) jc_throw_aioobe();
  CK_ULONG got = (CK_ULONG)outLen;
  p11_check(m->fn->C_DigestInit((CK_SESSION_HANDLE)session, &cm));
  p11_check(m->fn->C_Digest((CK_SESSION_HANDLE)session, in->data + inOff, (CK_ULONG)inLen, out->data + outOff, &got));
  return (int32_t)got;
}
void jc_p11_C_DigestUpdate(int64_t self, int64_t session, int64_t inArr, int32_t inOff, int32_t inLen) {
  JcP11Module *m = p11_module_of(self);
  if (!inArr) p11_throw("java/lang/IllegalArgumentException", "null buffer");
  jc_array *in = (jc_array *)(intptr_t)inArr;
  if (inLen < 0) inLen = in->length - inOff;
  if (inOff < 0 || inLen < 0 || inOff + inLen > in->length) jc_throw_aioobe();
  p11_check(m->fn->C_DigestUpdate((CK_SESSION_HANDLE)session, in->data + inOff, (CK_ULONG)inLen));
}
int32_t jc_p11_C_DigestFinal(int64_t self, int64_t session, int64_t outArr, int32_t outOff, int32_t outLen) {
  JcP11Module *m = p11_module_of(self);
  if (!outArr) p11_throw("java/lang/IllegalArgumentException", "null buffer");
  jc_array *out = (jc_array *)(intptr_t)outArr;
  if (outLen < 0) outLen = out->length - outOff;
  if (outOff < 0 || outLen < 0 || outOff + outLen > out->length) jc_throw_aioobe();
  CK_ULONG got = (CK_ULONG)outLen;
  p11_check(m->fn->C_DigestFinal((CK_SESSION_HANDLE)session, out->data + outOff, &got));
  return (int32_t)got;
}

void jc_p11_C_SignInit(int64_t self, int64_t session, int64_t mech, int64_t key) {
  JcP11Module *m = p11_module_of(self);
  uint8_t *own = NULL; CK_MECHANISM cm = p11_mech_from_java(mech, &own);
  p11_check(m->fn->C_SignInit((CK_SESSION_HANDLE)session, &cm, (CK_OBJECT_HANDLE)key));
}
int64_t jc_p11_C_Sign(int64_t self, int64_t session, int64_t inArr) {
  JcP11Module *m = p11_module_of(self);
  if (!inArr) p11_throw("java/lang/IllegalArgumentException", "null buffer");
  jc_array *in = (jc_array *)(intptr_t)inArr;
  CK_ULONG len = 0;
  p11_check(m->fn->C_Sign((CK_SESSION_HANDLE)session, in->data, (CK_ULONG)in->length, NULL, &len));
  uint8_t *buf = (uint8_t *)GC_MALLOC(len ? len : 1);
  p11_check(m->fn->C_Sign((CK_SESSION_HANDLE)session, in->data, (CK_ULONG)in->length, buf, &len));
  return jc_new_bytes(buf, (size_t)len);
}
void jc_p11_C_SignUpdate(int64_t self, int64_t session, int64_t inArr, int32_t inOff, int32_t inLen) {
  JcP11Module *m = p11_module_of(self);
  if (!inArr) p11_throw("java/lang/IllegalArgumentException", "null buffer");
  jc_array *in = (jc_array *)(intptr_t)inArr;
  if (inLen < 0) inLen = in->length - inOff;
  if (inOff < 0 || inLen < 0 || inOff + inLen > in->length) jc_throw_aioobe();
  p11_check(m->fn->C_SignUpdate((CK_SESSION_HANDLE)session, in->data + inOff, (CK_ULONG)inLen));
}
int64_t jc_p11_C_SignFinal(int64_t self, int64_t session, int32_t maxLen) {
  JcP11Module *m = p11_module_of(self);
  CK_ULONG len = maxLen > 0 ? (CK_ULONG)maxLen : 256;
  uint8_t *buf = (uint8_t *)GC_MALLOC((size_t)len);
  CK_RV rv = m->fn->C_SignFinal((CK_SESSION_HANDLE)session, buf, &len);
  if (rv == 0x150UL) { /* CKR_BUFFER_TOO_SMALL */
    buf = (uint8_t *)GC_MALLOC((size_t)len ? (size_t)len : 1);
    rv = m->fn->C_SignFinal((CK_SESSION_HANDLE)session, buf, &len);
  }
  p11_check(rv);
  return jc_new_bytes(buf, (size_t)len);
}
void jc_p11_C_VerifyInit(int64_t self, int64_t session, int64_t mech, int64_t key) {
  JcP11Module *m = p11_module_of(self);
  uint8_t *own = NULL; CK_MECHANISM cm = p11_mech_from_java(mech, &own);
  p11_check(m->fn->C_VerifyInit((CK_SESSION_HANDLE)session, &cm, (CK_OBJECT_HANDLE)key));
}
void jc_p11_C_Verify(int64_t self, int64_t session, int64_t dataArr, int64_t sigArr) {
  JcP11Module *m = p11_module_of(self);
  jc_array *d = (jc_array *)(intptr_t)dataArr;
  jc_array *s = (jc_array *)(intptr_t)sigArr;
  p11_check(m->fn->C_Verify((CK_SESSION_HANDLE)session, d->data, (CK_ULONG)d->length, s->data, (CK_ULONG)s->length));
}
void jc_p11_C_VerifyUpdate(int64_t self, int64_t session, int64_t inArr, int32_t inOff, int32_t inLen) {
  JcP11Module *m = p11_module_of(self);
  if (!inArr) p11_throw("java/lang/IllegalArgumentException", "null buffer");
  jc_array *in = (jc_array *)(intptr_t)inArr;
  if (inLen < 0) inLen = in->length - inOff;
  if (inOff < 0 || inLen < 0 || inOff + inLen > in->length) jc_throw_aioobe();
  p11_check(m->fn->C_VerifyUpdate((CK_SESSION_HANDLE)session, in->data + inOff, (CK_ULONG)inLen));
}
void jc_p11_C_VerifyFinal(int64_t self, int64_t session, int64_t sigArr) {
  JcP11Module *m = p11_module_of(self);
  jc_array *s = (jc_array *)(intptr_t)sigArr;
  p11_check(m->fn->C_VerifyFinal((CK_SESSION_HANDLE)session, s->data, (CK_ULONG)s->length));
}

int64_t jc_p11_C_GenerateKey(int64_t self, int64_t session, int64_t mech, int64_t attrs) {
  JcP11Module *m = p11_module_of(self);
  uint8_t *own = NULL; CK_MECHANISM cm = p11_mech_from_java(mech, &own);
  P11AttrBuf b; p11_attrs_from_java(attrs, &b);
  CK_OBJECT_HANDLE h = 0;
  p11_check(m->fn->C_GenerateKey((CK_SESSION_HANDLE)session, &cm, b.attrs, (CK_ULONG)b.count, &h));
  return (int64_t)h;
}
int64_t jc_p11_C_GenerateKeyPair(int64_t self, int64_t session, int64_t mech, int64_t pubAttrs, int64_t privAttrs) {
  JcP11Module *m = p11_module_of(self);
  uint8_t *own = NULL; CK_MECHANISM cm = p11_mech_from_java(mech, &own);
  P11AttrBuf pb, vb; p11_attrs_from_java(pubAttrs, &pb); p11_attrs_from_java(privAttrs, &vb);
  CK_OBJECT_HANDLE pub = 0, priv = 0;
  p11_check(m->fn->C_GenerateKeyPair((CK_SESSION_HANDLE)session, &cm, pb.attrs, (CK_ULONG)pb.count,
                                     vb.attrs, (CK_ULONG)vb.count, &pub, &priv));
  CK_ULONG vals[2]; vals[0] = pub; vals[1] = priv;
  return p11_long_array(vals, 2);
}
void jc_p11_C_GenerateRandom(int64_t self, int64_t session, int64_t bufArr) {
  JcP11Module *m = p11_module_of(self);
  if (!bufArr) p11_throw("java/lang/IllegalArgumentException", "null buffer");
  jc_array *a = (jc_array *)(intptr_t)bufArr;
  p11_check(m->fn->C_GenerateRandom((CK_SESSION_HANDLE)session, a->data, (CK_ULONG)a->length));
}
void jc_p11_C_Finalize(int64_t self, int64_t reserved) {
  (void)reserved;
  JcP11Module *m = p11_module_of(self);
  if (m->fn && m->initialized) {
    m->fn->C_Finalize(NULL);
    m->initialized = 0;
  }
}

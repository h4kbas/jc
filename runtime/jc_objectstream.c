/* java.io ObjectOutputStream / ObjectInputStream and ObjectStreamClass.
 *
 * Implements the standard Java Object Serialization Stream Protocol
 * (magic 0xACED, version 5) so streams interoperate with HotSpot:
 * class descriptors with serialVersionUID and canonical fields, handles and
 * cycles, TC_STRING/TC_LONGSTRING/TC_ARRAY/TC_ENUM/TC_CLASS, default field
 * data, block-data framed custom writeObject/readObject and Externalizable
 * hooks, writeReplace/readResolve and replaceObject/resolveObject, plus the
 * Java 9+ deserialization filter surface.
 */
#include "jc.h"
#include "jc_big.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define STREAM_MAGIC 0xACEDu
#define STREAM_VERSION 5
#define BASE_WIRE_HANDLE 0x7E0000

enum {
  TC_NULL = 0x70,
  TC_REFERENCE = 0x71,
  TC_CLASSDESC = 0x72,
  TC_OBJECT = 0x73,
  TC_STRING = 0x74,
  TC_ARRAY = 0x75,
  TC_CLASS = 0x76,
  TC_BLOCKDATA = 0x77,
  TC_ENDBLOCKDATA = 0x78,
  TC_RESET = 0x79,
  TC_BLOCKDATALONG = 0x7A,
  TC_EXCEPTION = 0x7B,
  TC_LONGSTRING = 0x7C,
  TC_PROXYCLASSDESC = 0x7D,
  TC_ENUM = 0x7E
};

#define SC_WRITE_METHOD 0x01
#define SC_SERIALIZABLE 0x02
#define SC_EXTERNALIZABLE 0x04
#define SC_BLOCK_DATA 0x08
#define SC_ENUM 0x10

#define SER_FLAG_SERIALIZABLE 1
#define SER_FLAG_EXTERNALIZABLE 2
#define SER_FLAG_ENUM 4
#define SER_FLAG_RECORD 8
#define SER_FLAG_SUID_FIELD 16

static const jc_serial_class *g_ser_classes;
static int32_t g_ser_count;

void jc_register_serialization(const jc_serial_class *classes, int32_t count) {
  g_ser_classes = classes;
  g_ser_count = count;
}

static const jc_serial_class *ser_info(jc_class *k) {
  if (k == NULL) return NULL;
  for (int32_t i = 0; i < g_ser_count; i++) {
    if (g_ser_classes[i].cls == k) return &g_ser_classes[i];
  }
  return NULL;
}

static void ser_throw(const char *cls, const char *msg) {
  jc_class *k = jc_class_for_name(cls);
  if (k == NULL) k = jc_class_for_name("java/io/IOException");
  jc_throw_class(k, msg ? msg : "");
}

static void ser_throw_io(const char *msg) { ser_throw("java/io/IOException", msg); }

/* ---------------------------------------------------------- class helpers */

static int class_is_enum(jc_class *k) {
  for (jc_class *c = k; c != NULL; c = c->super) {
    if (strcmp(c->name, "java/lang/Enum") == 0) return 1;
  }
  return 0;
}

enum builtin_kind {
  BK_NONE = 0,
  BK_NUMBER,
  BK_STRING_DESC,
  BK_BOOLEAN,
  BK_BYTE,
  BK_CHARACTER,
  BK_SHORT,
  BK_INTEGER,
  BK_LONG,
  BK_FLOAT,
  BK_DOUBLE,
  BK_DATE,
  BK_ARRAYLIST,
  BK_LINKEDLIST,
  BK_HASHMAP,
  BK_LINKEDHASHMAP,
  BK_IDENTITYHASHMAP,
  BK_HASHSET,
  BK_LINKEDHASHSET,
  BK_BIGINTEGER,
  BK_BIGDECIMAL,
  BK_ENUM,
  BK_UUID,
  BK_PROPERTIES,
  BK_HASHTABLE,
  BK_TREEMAP,
  BK_TREESET,
  BK_ENUMSET,
  BK_ENUMSET_PROXY,
  BK_UNMOD_COLLECTION,
  BK_UNMOD_SET,
  BK_UNMOD_LIST,
  BK_UNMOD_RANDOM_ACCESS_LIST,
  BK_UNMOD_MAP,
  BK_UNMOD_SORTED_SET,
  BK_UNMOD_NAVIGABLE_SET,
  BK_UNMOD_SORTED_MAP,
  BK_UNMOD_NAVIGABLE_MAP,
  BK_SINGLETON_LIST,
  BK_SINGLETON_SET,
  BK_SINGLETON_MAP,
  BK_COPIES_LIST,
  BK_EMPTY_LIST,
  BK_EMPTY_SET,
  BK_EMPTY_MAP,
  BK_REVERSE_COMPARATOR
};

static int builtin_kind_of_name(const char *n) {
  if (n == NULL) return BK_NONE;
  if (strcmp(n, "java/lang/Number") == 0) return BK_NUMBER;
  if (strcmp(n, "java/lang/String") == 0) return BK_STRING_DESC;
  if (strcmp(n, "java/lang/Boolean") == 0) return BK_BOOLEAN;
  if (strcmp(n, "java/lang/Byte") == 0) return BK_BYTE;
  if (strcmp(n, "java/lang/Character") == 0) return BK_CHARACTER;
  if (strcmp(n, "java/lang/Short") == 0) return BK_SHORT;
  if (strcmp(n, "java/lang/Integer") == 0) return BK_INTEGER;
  if (strcmp(n, "java/lang/Long") == 0) return BK_LONG;
  if (strcmp(n, "java/lang/Float") == 0) return BK_FLOAT;
  if (strcmp(n, "java/lang/Double") == 0) return BK_DOUBLE;
  if (strcmp(n, "java/util/Date") == 0) return BK_DATE;
  if (strcmp(n, "java/util/ArrayList") == 0) return BK_ARRAYLIST;
  if (strcmp(n, "java/util/LinkedList") == 0) return BK_LINKEDLIST;
  if (strcmp(n, "java/util/HashMap") == 0) return BK_HASHMAP;
  if (strcmp(n, "java/util/LinkedHashMap") == 0) return BK_LINKEDHASHMAP;
  if (strcmp(n, "java/util/IdentityHashMap") == 0) return BK_IDENTITYHASHMAP;
  if (strcmp(n, "java/util/HashSet") == 0) return BK_HASHSET;
  if (strcmp(n, "java/util/LinkedHashSet") == 0) return BK_LINKEDHASHSET;
  if (strcmp(n, "java/math/BigInteger") == 0) return BK_BIGINTEGER;
  if (strcmp(n, "java/math/BigDecimal") == 0) return BK_BIGDECIMAL;
  if (strcmp(n, "java/lang/Enum") == 0) return BK_ENUM;
  if (strcmp(n, "java/util/UUID") == 0) return BK_UUID;
  if (strcmp(n, "java/util/Properties") == 0) return BK_PROPERTIES;
  if (strcmp(n, "java/util/Hashtable") == 0) return BK_HASHTABLE;
  if (strcmp(n, "java/util/TreeMap") == 0) return BK_TREEMAP;
  if (strcmp(n, "java/util/TreeSet") == 0) return BK_TREESET;
  if (strcmp(n, "java/util/EnumSet") == 0) return BK_ENUMSET;
  if (strcmp(n, "java/util/EnumSet$SerializationProxy") == 0) return BK_ENUMSET_PROXY;
  if (strcmp(n, "java/util/Collections$UnmodifiableCollection") == 0) return BK_UNMOD_COLLECTION;
  if (strcmp(n, "java/util/Collections$UnmodifiableSet") == 0) return BK_UNMOD_SET;
  if (strcmp(n, "java/util/Collections$UnmodifiableList") == 0) return BK_UNMOD_LIST;
  if (strcmp(n, "java/util/Collections$UnmodifiableRandomAccessList") == 0) return BK_UNMOD_RANDOM_ACCESS_LIST;
  if (strcmp(n, "java/util/Collections$UnmodifiableMap") == 0) return BK_UNMOD_MAP;
  if (strcmp(n, "java/util/Collections$UnmodifiableSortedSet") == 0) return BK_UNMOD_SORTED_SET;
  if (strcmp(n, "java/util/Collections$UnmodifiableNavigableSet") == 0) return BK_UNMOD_NAVIGABLE_SET;
  if (strcmp(n, "java/util/Collections$UnmodifiableSortedMap") == 0) return BK_UNMOD_SORTED_MAP;
  if (strcmp(n, "java/util/Collections$UnmodifiableNavigableMap") == 0) return BK_UNMOD_NAVIGABLE_MAP;
  if (strcmp(n, "java/util/Collections$SingletonList") == 0) return BK_SINGLETON_LIST;
  if (strcmp(n, "java/util/Collections$SingletonSet") == 0) return BK_SINGLETON_SET;
  if (strcmp(n, "java/util/Collections$SingletonMap") == 0) return BK_SINGLETON_MAP;
  if (strcmp(n, "java/util/Collections$CopiesList") == 0) return BK_COPIES_LIST;
  if (strcmp(n, "java/util/Collections$EmptyList") == 0) return BK_EMPTY_LIST;
  if (strcmp(n, "java/util/Collections$EmptySet") == 0) return BK_EMPTY_SET;
  if (strcmp(n, "java/util/Collections$EmptyMap") == 0) return BK_EMPTY_MAP;
  if (strcmp(n, "java/util/Collections$ReverseComparator") == 0) return BK_REVERSE_COMPARATOR;
  return BK_NONE;
}

static const jc_serial_field f_value_bool = {"value", "Z", 0, 0};
static const jc_serial_field f_value_byte = {"value", "B", 0, 0};
static const jc_serial_field f_value_char = {"value", "C", 0, 0};
static const jc_serial_field f_value_short = {"value", "S", 0, 0};
static const jc_serial_field f_value_int = {"value", "I", 0, 0};
static const jc_serial_field f_value_long = {"value", "J", 0, 0};
static const jc_serial_field f_value_float = {"value", "F", 0, 0};
static const jc_serial_field f_value_double = {"value", "D", 0, 0};
static const jc_serial_field f_arl_size = {"size", "I", 0, 0};
static const jc_serial_field f_map_fields[2] = {
  {"loadFactor", "F", 0, 0},
  {"threshold", "I", 0, 0}
};
static const jc_serial_field f_lhm_access = {"accessOrder", "Z", 0, 0};
static const jc_serial_field f_ihm_size = {"size", "I", 0, 0};
static const jc_serial_field f_bigint_fields[6] = {
  {"bitCount", "I", 0, 0},
  {"bitLength", "I", 0, 0},
  {"firstNonzeroByteNum", "I", 0, 0},
  {"lowestSetBit", "I", 0, 0},
  {"signum", "I", 0, 0},
  {"magnitude", "[B", 0, 0}
};
static const jc_serial_field f_bigdec_fields[2] = {
  {"scale", "I", 0, 0},
  {"intVal", "Ljava/math/BigInteger;", 0, 0}
};
static const jc_serial_field f_uuid_fields[2] = {
  {"leastSigBits", "J", 16, 0},
  {"mostSigBits", "J", 8, 0}
};
static const jc_serial_field f_props_fields[1] = {
  {"defaults", "Ljava/util/Properties;", 0, 0}
};
static const jc_serial_field f_hashtable_fields[2] = {
  {"loadFactor", "F", 0, 0},
  {"threshold", "I", 0, 0}
};
static const jc_serial_field f_treemap_fields[1] = {
  {"comparator", "Ljava/util/Comparator;", 32, 0}
};
static const jc_serial_field f_enumset_proxy_fields[2] = {
  {"elementType", "Ljava/lang/Class;", 8, 0},
  {"elements", "[Ljava/lang/Enum;", 16, 0}
};
static const jc_serial_field f_unmod_c = {"c", "Ljava/util/Collection;", 8, 0};
static const jc_serial_field f_unmod_list = {"list", "Ljava/util/List;", 8, 0};
static const jc_serial_field f_unmod_map = {"m", "Ljava/util/Map;", 8, 0};
static const jc_serial_field f_unmod_ss = {"ss", "Ljava/util/SortedSet;", 8, 0};
static const jc_serial_field f_unmod_ns = {"ns", "Ljava/util/NavigableSet;", 8, 0};
static const jc_serial_field f_unmod_sm = {"sm", "Ljava/util/SortedMap;", 8, 0};
static const jc_serial_field f_unmod_nm = {"nm", "Ljava/util/NavigableMap;", 8, 0};
static const jc_serial_field f_singleton_element = {"element", "Ljava/lang/Object;", 8, 0};
static const jc_serial_field f_singleton_map_fields[2] = {
  {"k", "Ljava/lang/Object;", 8, 0},
  {"v", "Ljava/lang/Object;", 16, 0}
};
static const jc_serial_field f_copies_fields[2] = {
  {"n", "I", 8, 0},
  {"element", "Ljava/lang/Object;", 16, 0}
};

static int builtin_kind_fields(int kind, const jc_serial_field **out) {
  *out = NULL;
  switch (kind) {
    case BK_BOOLEAN: *out = &f_value_bool; return 1;
    case BK_BYTE: *out = &f_value_byte; return 1;
    case BK_CHARACTER: *out = &f_value_char; return 1;
    case BK_SHORT: *out = &f_value_short; return 1;
    case BK_INTEGER: *out = &f_value_int; return 1;
    case BK_LONG: *out = &f_value_long; return 1;
    case BK_FLOAT: *out = &f_value_float; return 1;
    case BK_DOUBLE: *out = &f_value_double; return 1;
    case BK_ARRAYLIST: *out = &f_arl_size; return 1;
    case BK_HASHMAP: *out = f_map_fields; return 2;
    case BK_LINKEDHASHMAP: *out = &f_lhm_access; return 1;
    case BK_IDENTITYHASHMAP: *out = &f_ihm_size; return 1;
    case BK_BIGINTEGER: *out = f_bigint_fields; return 6;
    case BK_BIGDECIMAL: *out = f_bigdec_fields; return 2;
    case BK_UUID: *out = f_uuid_fields; return 2;
    case BK_PROPERTIES: *out = f_props_fields; return 1;
    case BK_HASHTABLE: *out = f_hashtable_fields; return 2;
    case BK_TREEMAP: *out = f_treemap_fields; return 1;
    case BK_ENUMSET_PROXY: *out = f_enumset_proxy_fields; return 2;
    case BK_UNMOD_COLLECTION: *out = &f_unmod_c; return 1;
    case BK_UNMOD_LIST: *out = &f_unmod_list; return 1;
    case BK_UNMOD_MAP: *out = &f_unmod_map; return 1;
    case BK_UNMOD_SORTED_SET: *out = &f_unmod_ss; return 1;
    case BK_UNMOD_NAVIGABLE_SET: *out = &f_unmod_ns; return 1;
    case BK_UNMOD_SORTED_MAP: *out = &f_unmod_sm; return 1;
    case BK_UNMOD_NAVIGABLE_MAP: *out = &f_unmod_nm; return 1;
    case BK_SINGLETON_LIST:
    case BK_SINGLETON_SET: *out = &f_singleton_element; return 1;
    case BK_SINGLETON_MAP: *out = f_singleton_map_fields; return 2;
    case BK_COPIES_LIST: *out = f_copies_fields; return 2;
    default: return 0;
  }
}

static int64_t builtin_kind_suid(int kind) {
  switch (kind) {
    case BK_NUMBER: return -8742448824652078965LL;
    case BK_STRING_DESC: return -6849794470754667710LL;
    case BK_BOOLEAN: return -3665804199014368530LL;
    case BK_BYTE: return -7183698231559129828LL;
    case BK_CHARACTER: return 3786198910865385080LL;
    case BK_SHORT: return 7515723908773894738LL;
    case BK_INTEGER: return 1360826667806852920LL;
    case BK_LONG: return 4290774380558885855LL;
    case BK_FLOAT: return -2671257302660747028LL;
    case BK_DOUBLE: return -9172774392245257468LL;
    case BK_DATE: return 7523967970034938905LL;
    case BK_ARRAYLIST: return 8683452581122892189LL;
    case BK_LINKEDLIST: return 876323262645176354LL;
    case BK_HASHMAP: return 362498820763181265LL;
    case BK_LINKEDHASHMAP: return 3801124242820219131LL;
    case BK_IDENTITYHASHMAP: return 8188218128353913216LL;
    case BK_HASHSET: return -5024744406713321676LL;
    case BK_LINKEDHASHSET: return -2851667679971038690LL;
    case BK_BIGINTEGER: return -8287574255936472291LL;
    case BK_BIGDECIMAL: return 6108874887143696463LL;
    case BK_ENUM: return 0;
    case BK_UUID: return -4856846361193249489LL;
    case BK_PROPERTIES: return 4112578634029874840LL;
    case BK_HASHTABLE: return 1421746759512286392LL;
    case BK_TREEMAP: return 919286545866124006LL;
    case BK_TREESET: return -2479143000061671589LL;
    case BK_ENUMSET: return 3411599620347842686LL;
    case BK_ENUMSET_PROXY: return 362491234563181265LL;
    case BK_UNMOD_COLLECTION: return 1820017752578914078LL;
    case BK_UNMOD_SET: return -9215047833775013803LL;
    case BK_UNMOD_LIST: return -283967356065247728LL;
    case BK_UNMOD_RANDOM_ACCESS_LIST: return -2542308836966382001LL;
    case BK_UNMOD_MAP: return -1034234728574286014LL;
    case BK_UNMOD_SORTED_SET: return -4929149591599911165LL;
    case BK_UNMOD_NAVIGABLE_SET: return -6027448201786391929LL;
    case BK_UNMOD_SORTED_MAP: return -8806743815996713206LL;
    case BK_UNMOD_NAVIGABLE_MAP: return -4858195264774772197LL;
    case BK_SINGLETON_LIST: return 3093736618740652951LL;
    case BK_SINGLETON_SET: return 3193687207550431679LL;
    case BK_SINGLETON_MAP: return -6979724477215052911LL;
    case BK_COPIES_LIST: return 2739099268398711800LL;
    case BK_EMPTY_LIST: return 8842843931221139166LL;
    case BK_EMPTY_SET: return 1582296315990362920LL;
    case BK_EMPTY_MAP: return 6428348081105594320LL;
    case BK_REVERSE_COMPARATOR: return 7207038068494060240LL;
    default: return 0;
  }
}

static int builtin_kind_flags(int kind) {
  switch (kind) {
    case BK_DATE:
    case BK_ARRAYLIST:
    case BK_LINKEDLIST:
    case BK_HASHMAP:
    case BK_IDENTITYHASHMAP:
    case BK_HASHSET:
    case BK_BIGINTEGER:
    case BK_BIGDECIMAL:
    case BK_HASHTABLE:
    case BK_TREEMAP:
    case BK_TREESET:
      return SC_SERIALIZABLE | SC_WRITE_METHOD;
    case BK_ENUM:
      return SC_ENUM | SC_SERIALIZABLE;
    default:
      return SC_SERIALIZABLE;
  }
}

static int is_boxed_kind(int kind) {
  return kind >= BK_BOOLEAN && kind <= BK_DOUBLE;
}

static int class_is_serializable_stream(jc_class *k) {
  if (k == NULL) return 0;
  if (k->kind == JC_KIND_ARRAY) return 1;
  if (class_is_enum(k)) return 1;
  if (builtin_kind_of_name(k->name) != BK_NONE) return 1;
  if (strcmp(k->name, "java/io/ObjectStreamClass") == 0) return 1;
  const jc_serial_class *si = ser_info(k);
  return si != NULL && (si->flags & SER_FLAG_SERIALIZABLE) != 0;
}

static int class_is_serializable(jc_class *k) {
  return class_is_serializable_stream(k);
}

static int32_t class_is_externalizable(jc_class *k) {
  const jc_serial_class *si = ser_info(k);
  return si != NULL && (si->flags & SER_FLAG_EXTERNALIZABLE) != 0;
}

static char *dotted_name(const char *name) {
  size_t n = strlen(name);
  char *out = (char *)GC_MALLOC(n + 1);
  for (size_t i = 0; i < n; i++) out[i] = name[i] == '/' ? '.' : name[i];
  out[n] = '\0';
  return out;
}

static char *internal_name(const char *name) {
  size_t n = strlen(name);
  char *out = (char *)GC_MALLOC(n + 1);
  for (size_t i = 0; i < n; i++) out[i] = name[i] == '.' ? '/' : name[i];
  out[n] = '\0';
  return out;
}

static const char *utf8_dup_cstr(int64_t str) {
  if (str == 0) return "";
  jc_string *s = (jc_string *)(intptr_t)str;
  char *out = (char *)GC_MALLOC((size_t)s->length * 3 + 1);
  size_t n = 0;
  for (int32_t i = 0; i < s->length; i++) {
    uint32_t c = s->chars[i];
    if (c >= 0xD800 && c <= 0xDBFF && i + 1 < s->length) {
      uint32_t d = s->chars[i + 1];
      if (d >= 0xDC00 && d <= 0xDFFF) {
        c = 0x10000 + ((c - 0xD800) << 10) + (d - 0xDC00);
        i++;
      }
    }
    if (c < 0x80) {
      out[n++] = (char)c;
    } else if (c < 0x800) {
      out[n++] = (char)(0xC0 | (c >> 6));
      out[n++] = (char)(0x80 | (c & 0x3F));
    } else if (c < 0x10000) {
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
  out[n] = '\0';
  return out;
}

static int64_t str_from_cstr(const char *s) {
  return jc_string_from_utf8(s, (int32_t)strlen(s));
}

static int64_t serial_uid_of(jc_class *k) {
  if (k == NULL) return 0;
  if (class_is_enum(k)) return 0;
  if (k->kind == JC_KIND_ARRAY) return 0; /* computed separately */
  int bkind = builtin_kind_of_name(k->name);
  if (bkind != BK_NONE) return builtin_kind_suid(bkind);
  const jc_serial_class *si = ser_info(k);
  if (si != NULL) {
    if ((si->flags & SER_FLAG_SUID_FIELD) != 0) {
      int64_t v = 0;
      if (jc_reflect_static_field_value(k, "serialVersionUID", "J", &v)) return v;
    }
    return si->suid;
  }
  if (strcmp(k->name, "java/io/ObjectStreamClass") == 0)
    return -6120832682080437368LL;
  return 0;
}

/* ---- SHA1 for array-class serialVersionUID (JDK computeDefaultSUID) ---- */

typedef struct ser_sha1_ctx { uint32_t h[5]; uint64_t len; uint8_t buf[64]; size_t blen; } ser_sha1_ctx;

static uint32_t ser_rol(uint32_t v, int b) { return (v << b) | (v >> (32 - b)); }

static void ser_sha1_block(ser_sha1_ctx *c, const uint8_t *p) {
  uint32_t w[80];
  for (int i = 0; i < 16; i++)
    w[i] = ((uint32_t)p[i * 4] << 24) | ((uint32_t)p[i * 4 + 1] << 16) |
           ((uint32_t)p[i * 4 + 2] << 8) | p[i * 4 + 3];
  for (int i = 16; i < 80; i++) w[i] = ser_rol(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
  uint32_t a = c->h[0], b = c->h[1], d = c->h[2], e = c->h[3], f = c->h[4];
  for (int i = 0; i < 80; i++) {
    uint32_t k, t;
    if (i < 20) { t = (b & d) | (~b & e); k = 0x5A827999u; }
    else if (i < 40) { t = b ^ d ^ e; k = 0x6ED9EBA1u; }
    else if (i < 60) { t = (b & d) | (b & e) | (d & e); k = 0x8F1BBCDCu; }
    else { t = b ^ d ^ e; k = 0xCA62C1D6u; }
    uint32_t tmp = ser_rol(a, 5) + t + f + k + w[i];
    f = e; e = d; d = ser_rol(b, 30); b = a; a = tmp;
  }
  c->h[0] += a; c->h[1] += b; c->h[2] += d; c->h[3] += e; c->h[4] += f;
}

static void ser_sha1_init(ser_sha1_ctx *c) {
  c->h[0] = 0x67452301u; c->h[1] = 0xEFCDAB89u; c->h[2] = 0x98BADCFEu;
  c->h[3] = 0x10325476u; c->h[4] = 0xC3D2E1F0u;
  c->len = 0; c->blen = 0;
}

static void ser_sha1_update(ser_sha1_ctx *c, const uint8_t *p, size_t n) {
  c->len += n;
  while (n > 0) {
    size_t take = 64 - c->blen;
    if (take > n) take = n;
    memcpy(c->buf + c->blen, p, take);
    c->blen += take; p += take; n -= take;
    if (c->blen == 64) { ser_sha1_block(c, c->buf); c->blen = 0; }
  }
}

static void ser_sha1_final(ser_sha1_ctx *c, uint8_t out[20]) {
  uint8_t pad = 0x80; ser_sha1_update(c, &pad, 1);
  uint8_t zero = 0; while (c->blen != 56) ser_sha1_update(c, &zero, 1);
  uint64_t bits = c->len * 8;
  uint8_t lb[8];
  for (int i = 0; i < 8; i++) lb[i] = (uint8_t)(bits >> (56 - 8 * i));
  ser_sha1_update(c, lb, 8);
  for (int i = 0; i < 5; i++) {
    out[i * 4] = (uint8_t)(c->h[i] >> 24);
    out[i * 4 + 1] = (uint8_t)(c->h[i] >> 16);
    out[i * 4 + 2] = (uint8_t)(c->h[i] >> 8);
    out[i * 4 + 3] = (uint8_t)c->h[i];
  }
}

static int32_t mutf8_cstr_len(const char *s) {
  int64_t js = jc_string_from_utf8(s, (int32_t)strlen(s));
  jc_string *str = (jc_string *)(intptr_t)js;
  int32_t len = 0;
  for (int32_t i = 0; i < str->length; i++) {
    uint16_t c = str->chars[i];
    if (c >= 1 && c <= 0x7F) len += 1;
    else if (c <= 0x7FF) len += 2;
    else len += 3;
  }
  return len;
}

static void mutf8_cstr_put(const char *s, uint8_t *out, int32_t *pos) {
  int64_t js = jc_string_from_utf8(s, (int32_t)strlen(s));
  jc_string *str = (jc_string *)(intptr_t)js;
  for (int32_t i = 0; i < str->length; i++) {
    uint16_t c = str->chars[i];
    if (c >= 1 && c <= 0x7F) {
      out[(*pos)++] = (uint8_t)c;
    } else if (c <= 0x7FF) {
      out[(*pos)++] = (uint8_t)(0xC0 | (c >> 6));
      out[(*pos)++] = (uint8_t)(0x80 | (c & 0x3F));
    } else {
      out[(*pos)++] = (uint8_t)(0xE0 | (c >> 12));
      out[(*pos)++] = (uint8_t)(0x80 | ((c >> 6) & 0x3F));
      out[(*pos)++] = (uint8_t)(0x80 | (c & 0x3F));
    }
  }
}

static int64_t array_suid(const char *internal) {
  char *sn = dotted_name(internal);
  int32_t ulen = mutf8_cstr_len(sn);
  uint8_t *buf = (uint8_t *)GC_MALLOC((size_t)ulen + 8 + 1);
  int32_t pos = 0;
  buf[pos++] = (uint8_t)(ulen >> 8);
  buf[pos++] = (uint8_t)ulen;
  mutf8_cstr_put(sn, buf, &pos);
  /* Class modifiers for array classes: public final abstract (0x0411). */
  buf[pos++] = 0;
  buf[pos++] = 0;
  buf[pos++] = 0x04;
  buf[pos++] = 0x11;
  ser_sha1_ctx ctx; ser_sha1_init(&ctx); ser_sha1_update(&ctx, buf, (size_t)pos);
  uint8_t dig[20]; ser_sha1_final(&ctx, dig);
  uint64_t hash = 0;
  for (int i = 7; i >= 0; i--) hash = (hash << 8) | dig[i];
  return (int64_t)hash;
}

/* --------------------------------------------------------------- writer */

typedef struct w_handle { int32_t kind; int32_t _pad; int64_t obj; void *ptr; } w_handle;
enum { WH_NONE = 0, WH_OBJ = 1, WH_DESC = 2, WH_UNSHARED = 3 };

typedef struct w_desc {
  char *name;
  char *stream_name;
  jc_class *cls;
  int kind;
  int64_t suid;
  uint8_t flags;
  int32_t fcount;
  const jc_serial_field *fields;
  struct w_desc *super_desc;
} w_desc;

typedef struct ser_putfield {
  int64_t owner;
  jc_class *cls;
  w_desc *desc;
  int32_t fcount;
  const jc_serial_field *fields;
  uint8_t *setmask;
  int64_t *vals;
} ser_putfield;

typedef struct jc_oser {
  int64_t self;
  int64_t out;
  int32_t closed;
  int32_t depth;
  int32_t protocol;
  uint8_t *buf;
  int32_t blen;
  int32_t bcap;
  uint8_t *blk;
  int32_t blk_len;
  int32_t blk_cap;
  int32_t block_mode;
  w_handle *handles;
  int32_t hcount;
  int32_t hcap;
  w_desc **descs;
  int32_t dcount;
  int32_t dcap;
  jc_class *cur_cls;
  int64_t cur_obj;
  int32_t cur_active;
  int32_t in_replace;
  int32_t replace_enabled;
  ser_putfield *cur_put;
} jc_oser;

static jc_oser *oser_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_oser *w = *(jc_oser **)((char *)(intptr_t)o + 8);
  if (w == NULL) ser_throw_io("stream not initialized");
  if (w->closed) ser_throw_io("stream closed");
  return w;
}

static void w_ensure(jc_oser *w, int32_t extra) {
  if (w->blen + extra <= w->bcap) return;
  int32_t cap = w->bcap ? w->bcap : 256;
  while (cap < w->blen + extra) cap *= 2;
  uint8_t *nb = (uint8_t *)GC_MALLOC((size_t)cap);
  if (w->blen > 0) memcpy(nb, w->buf, (size_t)w->blen);
  w->buf = nb;
  w->bcap = cap;
}

static void w_raw(jc_oser *w, const void *p, int32_t n) {
  if (n <= 0) return;
  w_ensure(w, n);
  memcpy(w->buf + w->blen, p, (size_t)n);
  w->blen += n;
}

static void w_u8_raw(jc_oser *w, uint32_t v) { uint8_t b = (uint8_t)v; w_raw(w, &b, 1); }
static void w_u16_raw(jc_oser *w, uint32_t v) {
  uint8_t b[2] = {(uint8_t)(v >> 8), (uint8_t)v};
  w_raw(w, b, 2);
}
static void w_i32_raw(jc_oser *w, int32_t v) {
  uint8_t b[4] = {(uint8_t)((uint32_t)v >> 24), (uint8_t)(v >> 16), (uint8_t)(v >> 8), (uint8_t)v};
  w_raw(w, b, 4);
}
static void w_i64_raw(jc_oser *w, int64_t v) {
  uint8_t b[8];
  for (int i = 0; i < 8; i++) b[i] = (uint8_t)((uint64_t)v >> (56 - 8 * i));
  w_raw(w, b, 8);
}

static void w_blk_append(jc_oser *w, const void *p, int32_t n) {
  if (n <= 0) return;
  if (w->blk_len + n > w->blk_cap) {
    int32_t cap = w->blk_cap ? w->blk_cap : 256;
    while (cap < w->blk_len + n) cap *= 2;
    uint8_t *nb = (uint8_t *)GC_MALLOC((size_t)cap);
    if (w->blk_len > 0) memcpy(nb, w->blk, (size_t)w->blk_len);
    w->blk = nb;
    w->blk_cap = cap;
  }
  memcpy(w->blk + w->blk_len, p, (size_t)n);
  w->blk_len += n;
}

static void w_flush_block(jc_oser *w) {
  if (w->blk_len <= 0) return;
  if (w->blk_len <= 0xFF) {
    w_u8_raw(w, TC_BLOCKDATA);
    w_u8_raw(w, (uint32_t)w->blk_len);
  } else {
    w_u8_raw(w, TC_BLOCKDATALONG);
    w_i32_raw(w, w->blk_len);
  }
  w_raw(w, w->blk, w->blk_len);
  w->blk_len = 0;
}

static void w_set_block(jc_oser *w, int32_t on) {
  if (on == w->block_mode) return;
  if (!on) w_flush_block(w);
  w->block_mode = on;
}

static void w_prim_bytes(jc_oser *w, const void *p, int32_t n) {
  if (n <= 0) return;
  if (w->block_mode) w_blk_append(w, p, n);
  else w_raw(w, p, n);
}

static void w_prim_u8(jc_oser *w, uint32_t v) { uint8_t b = (uint8_t)v; w_prim_bytes(w, &b, 1); }
static void w_prim_u16(jc_oser *w, uint32_t v) {
  uint8_t b[2] = {(uint8_t)(v >> 8), (uint8_t)v};
  w_prim_bytes(w, b, 2);
}
static void w_prim_i32(jc_oser *w, int32_t v) {
  uint8_t b[4] = {(uint8_t)((uint32_t)v >> 24), (uint8_t)(v >> 16), (uint8_t)(v >> 8), (uint8_t)v};
  w_prim_bytes(w, b, 4);
}
static void w_prim_i64(jc_oser *w, int64_t v) {
  uint8_t b[8];
  for (int i = 0; i < 8; i++) b[i] = (uint8_t)((uint64_t)v >> (56 - 8 * i));
  w_prim_bytes(w, b, 8);
}

static void w_flush_main(jc_oser *w) {
  if (w->blen > 0 && w->out != 0) {
    jc_stream_write_bytes(w->out, w->buf, w->blen);
    w->blen = 0;
  }
}

static void w_utf_cstr_raw(jc_oser *w, const char *s) {
  int32_t n = mutf8_cstr_len(s);
  if (n > 65535) ser_throw("java/io/UTFDataFormatException", "encoded string too long");
  w_u16_raw(w, (uint32_t)n);
  uint8_t *tmp = (uint8_t *)GC_MALLOC((size_t)n + 1);
  int32_t pos = 0;
  mutf8_cstr_put(s, tmp, &pos);
  w_raw(w, tmp, n);
}

static int32_t mutf8_jstr_len(jc_string *s) {
  int32_t len = 0;
  for (int32_t i = 0; i < s->length; i++) {
    uint16_t c = s->chars[i];
    if (c >= 1 && c <= 0x7F) len += 1;
    else if (c <= 0x7FF) len += 2;
    else len += 3;
  }
  return len;
}

static void mutf8_jstr_put(jc_string *s, uint8_t *out) {
  int32_t pos = 0;
  for (int32_t i = 0; i < s->length; i++) {
    uint16_t c = s->chars[i];
    if (c >= 1 && c <= 0x7F) {
      out[pos++] = (uint8_t)c;
    } else if (c <= 0x7FF) {
      out[pos++] = (uint8_t)(0xC0 | (c >> 6));
      out[pos++] = (uint8_t)(0x80 | (c & 0x3F));
    } else {
      out[pos++] = (uint8_t)(0xE0 | (c >> 12));
      out[pos++] = (uint8_t)(0x80 | ((c >> 6) & 0x3F));
      out[pos++] = (uint8_t)(0x80 | (c & 0x3F));
    }
  }
}

static int32_t w_handle_find(jc_oser *w, int32_t kind, int64_t obj, void *ptr) {
  for (int32_t i = 0; i < w->hcount; i++) {
    if (w->handles[i].kind != kind) continue;
    if (kind == WH_DESC) {
      if (w->handles[i].ptr == ptr) return i;
    } else if (w->handles[i].obj == obj) {
      return i;
    }
  }
  return -1;
}

static int32_t w_handle_add(jc_oser *w, int32_t kind, int64_t obj, void *ptr) {
  if (w->hcount == w->hcap) {
    int32_t cap = w->hcap ? w->hcap * 2 : 32;
    w_handle *nh = (w_handle *)GC_MALLOC(sizeof(w_handle) * (size_t)cap);
    if (w->hcount > 0) memcpy(nh, w->handles, sizeof(w_handle) * (size_t)w->hcount);
    w->handles = nh;
    w->hcap = cap;
  }
  w->handles[w->hcount].kind = kind;
  w->handles[w->hcount].obj = obj;
  w->handles[w->hcount].ptr = ptr;
  return w->hcount++;
}

static void w_write_handle_ref(jc_oser *w, int32_t h) {
  w_u8_raw(w, TC_REFERENCE);
  w_i32_raw(w, BASE_WIRE_HANDLE + h);
}

static w_desc *w_get_desc(jc_oser *w, const char *name, jc_class *cls, int kind);

static w_desc *w_find_desc(jc_oser *w, const char *name) {
  for (int32_t i = 0; i < w->dcount; i++) {
    if (strcmp(w->descs[i]->name, name) == 0) return w->descs[i];
  }
  return NULL;
}

static w_desc *w_get_desc(jc_oser *w, const char *name, jc_class *cls, int kind) {
  w_desc *existing = w_find_desc(w, name);
  if (existing != NULL) return existing;
  w_desc *d = (w_desc *)GC_MALLOC(sizeof(w_desc));
  memset(d, 0, sizeof *d);
  size_t n = strlen(name);
  d->name = (char *)GC_MALLOC(n + 1);
  memcpy(d->name, name, n + 1);
  d->stream_name = dotted_name(name);
  d->cls = cls;
  d->kind = kind;
  if (kind == BK_ENUM || (cls != NULL && class_is_enum(cls))) {
    d->suid = 0;
    d->flags = SC_ENUM | SC_SERIALIZABLE;
    d->fields = NULL;
    d->fcount = 0;
  } else if (kind != BK_NONE) {
    d->suid = builtin_kind_suid(kind);
    d->flags = (uint8_t)builtin_kind_flags(kind);
    d->fcount = builtin_kind_fields(kind, &d->fields);
  } else if (cls != NULL && cls->kind == JC_KIND_ARRAY) {
    d->suid = array_suid(name);
    d->flags = SC_SERIALIZABLE;
    d->fields = NULL;
    d->fcount = 0;
  } else {
    d->suid = serial_uid_of(cls);
    if (cls == NULL) {
      d->flags = 0;
    } else if (class_is_externalizable(cls)) {
      d->flags = SC_EXTERNALIZABLE;
      if (w->protocol != 1) d->flags |= SC_BLOCK_DATA;
    } else {
      d->flags = SC_SERIALIZABLE;
      if (jc_reflect_has_method(cls, "writeObject", "(Ljava/io/ObjectOutputStream;)V", 0))
        d->flags |= SC_WRITE_METHOD;
    }
    const jc_serial_class *si = ser_info(cls);
    if (si != NULL && !class_is_externalizable(cls)) {
      d->fields = si->fields;
      d->fcount = si->fcount;
    }
  }
  if (w->dcount == w->dcap) {
    int32_t cap = w->dcap ? w->dcap * 2 : 16;
    w_desc **nd = (w_desc **)GC_MALLOC(sizeof(w_desc *) * (size_t)cap);
    if (w->dcount > 0) memcpy(nd, w->descs, sizeof(w_desc *) * (size_t)w->dcount);
    w->descs = nd;
    w->dcap = cap;
  }
  w->descs[w->dcount++] = d;

  if (kind == BK_LINKEDHASHMAP) {
    d->super_desc = w_get_desc(w, "java/util/HashMap", NULL, BK_HASHMAP);
  } else if (kind == BK_LINKEDHASHSET) {
    d->super_desc = w_get_desc(w, "java/util/HashSet", NULL, BK_HASHSET);
  } else if (kind == BK_PROPERTIES) {
    d->super_desc = w_get_desc(w, "java/util/Hashtable",
                               jc_class_for_name("java/util/Hashtable"), BK_HASHTABLE);
  } else if (kind == BK_UNMOD_SET || kind == BK_UNMOD_LIST) {
    d->super_desc = w_get_desc(w, "java/util/Collections$UnmodifiableCollection",
                               jc_class_for_name("java/util/Collections$UnmodifiableCollection"),
                               BK_UNMOD_COLLECTION);
  } else if (kind == BK_UNMOD_RANDOM_ACCESS_LIST) {
    d->super_desc = w_get_desc(w, "java/util/Collections$UnmodifiableList",
                               jc_class_for_name("java/util/Collections$UnmodifiableList"),
                               BK_UNMOD_LIST);
  } else if (kind == BK_UNMOD_SORTED_SET) {
    d->super_desc = w_get_desc(w, "java/util/Collections$UnmodifiableSet",
                               jc_class_for_name("java/util/Collections$UnmodifiableSet"),
                               BK_UNMOD_SET);
  } else if (kind == BK_UNMOD_NAVIGABLE_SET) {
    d->super_desc = w_get_desc(w, "java/util/Collections$UnmodifiableSortedSet",
                               jc_class_for_name("java/util/Collections$UnmodifiableSortedSet"),
                               BK_UNMOD_SORTED_SET);
  } else if (kind == BK_UNMOD_SORTED_MAP) {
    d->super_desc = w_get_desc(w, "java/util/Collections$UnmodifiableMap",
                               jc_class_for_name("java/util/Collections$UnmodifiableMap"),
                               BK_UNMOD_MAP);
  } else if (kind == BK_UNMOD_NAVIGABLE_MAP) {
    d->super_desc = w_get_desc(w, "java/util/Collections$UnmodifiableSortedMap",
                               jc_class_for_name("java/util/Collections$UnmodifiableSortedMap"),
                               BK_UNMOD_SORTED_MAP);
  } else if (cls != NULL && cls->super != NULL &&
             strcmp(cls->super->name, "java/lang/Object") != 0 &&
             class_is_serializable_stream(cls->super)) {
    int sk = builtin_kind_of_name(cls->super->name);
    d->super_desc = w_get_desc(w, cls->super->name, cls->super, sk);
  }
  return d;
}

static void w_write_type_string(jc_oser *w, const char *desc) {
  int64_t str = jc_string_from_utf8(desc, (int32_t)strlen(desc));
  w_handle_add(w, WH_OBJ, str, NULL);
  jc_string *s = (jc_string *)(intptr_t)str;
  int32_t len = mutf8_jstr_len(s);
  if (len <= 0xFFFF) {
    w_u8_raw(w, TC_STRING);
    w_u16_raw(w, (uint32_t)len);
  } else {
    w_u8_raw(w, TC_LONGSTRING);
    w_i64_raw(w, (int64_t)len);
  }
  uint8_t *tmp = (uint8_t *)GC_MALLOC((size_t)len + 1);
  mutf8_jstr_put(s, tmp);
  w_raw(w, tmp, len);
}

static int w_has_hook1(jc_oser *w, const char *name, const char *desc) {
  jc_class *sk = jc_class_of(w->self);
  for (jc_class *c = sk; c != NULL; c = c->super) {
    if (jc_reflect_has_method(c, name, desc, 0)) return 1;
  }
  return 0;
}

static void w_call_hook1(jc_oser *w, const char *name, const char *desc, int64_t arg) {
  jc_class *sk = jc_class_of(w->self);
  for (jc_class *c = sk; c != NULL; c = c->super) {
    if (jc_reflect_call_void1_on(c, w->self, name, desc, arg)) return;
  }
}

static void w_write_class_desc(jc_oser *w, w_desc *d) {
  if (d == NULL) {
    w_u8_raw(w, TC_NULL);
    return;
  }
  int32_t h = w_handle_find(w, WH_DESC, 0, d);
  if (h >= 0) {
    w_write_handle_ref(w, h);
    return;
  }
  w_u8_raw(w, TC_CLASSDESC);
  w_handle_add(w, WH_DESC, 0, d);
  w_utf_cstr_raw(w, d->stream_name);
  w_i64_raw(w, d->suid);
  w_u8_raw(w, d->flags);
  w_u16_raw(w, (uint32_t)d->fcount);
  for (int32_t i = 0; i < d->fcount; i++) {
    const jc_serial_field *f = &d->fields[i];
    char tc = f->desc != NULL && f->desc[0] ? f->desc[0] : 'L';
    w_u8_raw(w, (uint8_t)tc);
    w_utf_cstr_raw(w, f->name);
    if (tc == 'L' || tc == '[') w_write_type_string(w, f->desc);
  }
  w_set_block(w, 1);
  if (w_has_hook1(w, "annotateClass", "(Ljava/lang/Class;)V")) {
    int64_t cl = d->cls ? (int64_t)(intptr_t)d->cls
                        : (int64_t)(intptr_t)jc_class_for_name(d->name);
    if (cl != 0) w_call_hook1(w, "annotateClass", "(Ljava/lang/Class;)V", cl);
  }
  w_set_block(w, 0);
  w_u8_raw(w, TC_ENDBLOCKDATA);
  w_write_class_desc(w, d->super_desc);
}

static void write_object0(jc_oser *w, int64_t obj, int32_t unshared);

static void write_string_obj(jc_oser *w, int64_t obj, int32_t unshared) {
  if (!unshared) {
    int32_t h = w_handle_find(w, WH_OBJ, obj, NULL);
    if (h >= 0) {
      w_write_handle_ref(w, h);
      return;
    }
  }
  if (unshared) w_handle_add(w, WH_UNSHARED, 0, NULL);
  else w_handle_add(w, WH_OBJ, obj, NULL);
  jc_string *s = (jc_string *)(intptr_t)obj;
  int32_t len = mutf8_jstr_len(s);
  if (len <= 0xFFFF) {
    w_u8_raw(w, TC_STRING);
    w_u16_raw(w, (uint32_t)len);
  } else {
    w_u8_raw(w, TC_LONGSTRING);
    w_i64_raw(w, (int64_t)len);
  }
  uint8_t *tmp = (uint8_t *)GC_MALLOC((size_t)len + 1);
  mutf8_jstr_put(s, tmp);
  w_raw(w, tmp, len);
}

static void write_class_obj(jc_oser *w, int64_t obj, int32_t unshared) {
  jc_class *k = (jc_class *)(intptr_t)obj;
  int kind = builtin_kind_of_name(k->name);
  w_desc *d = w_get_desc(w, k->name, k, kind);
  w_u8_raw(w, TC_CLASS);
  w_write_class_desc(w, d);
  if (!unshared) {
    int32_t h = w_handle_find(w, WH_OBJ, obj, NULL);
    if (h >= 0) {
      /* already referenced above, but writeClass assigns after desc; handled below */
    }
    w_handle_add(w, WH_OBJ, obj, NULL);
  } else {
    w_handle_add(w, WH_UNSHARED, 0, NULL);
  }
}

static void write_array_obj(jc_oser *w, int64_t obj, int32_t unshared) {
  jc_array *a = (jc_array *)(intptr_t)obj;
  w_desc *d = w_get_desc(w, a->klass->name, a->klass, BK_NONE);
  w_u8_raw(w, TC_ARRAY);
  w_write_class_desc(w, d);
  if (unshared) w_handle_add(w, WH_UNSHARED, 0, NULL);
  else w_handle_add(w, WH_OBJ, obj, NULL);
  w_i32_raw(w, a->length);
  if (a->length <= 0) return;
  char t = a->klass->name[1];
  if (t == 'L' || t == '[') {
    int64_t *slots = (int64_t *)a->data;
    for (int32_t i = 0; i < a->length; i++) write_object0(w, slots[i], 0);
    return;
  }
  int32_t esz = a->elem_size;
  for (int32_t i = 0; i < a->length; i++) {
    const uint8_t *p = (const uint8_t *)a->data + (size_t)i * (size_t)esz;
    switch (t) {
      case 'Z':
      case 'B':
        w_u8_raw(w, p[0]);
        break;
      case 'C': {
        uint16_t v; memcpy(&v, p, 2);
        w_u16_raw(w, v);
        break;
      }
      case 'S': {
        int16_t v; memcpy(&v, p, 2);
        w_u16_raw(w, (uint16_t)v);
        break;
      }
      case 'I':
      case 'F': {
        uint32_t v; memcpy(&v, p, 4);
        w_i32_raw(w, (int32_t)v);
        break;
      }
      case 'J':
      case 'D': {
        uint64_t v; memcpy(&v, p, 8);
        w_i64_raw(w, (int64_t)v);
        break;
      }
      default:
        break;
    }
  }
}

static void write_enum_obj(jc_oser *w, int64_t obj, int32_t unshared) {
  jc_enum *en = (jc_enum *)(intptr_t)obj;
  jc_class *k = jc_class_of(obj);
  w_desc *d = w_get_desc(w, k->name, k, BK_NONE);
  w_u8_raw(w, TC_ENUM);
  w_write_class_desc(w, d);
  if (unshared) w_handle_add(w, WH_UNSHARED, 0, NULL);
  else w_handle_add(w, WH_OBJ, obj, NULL);
  write_string_obj(w, (int64_t)(intptr_t)en->name, 0);
}

static void w_prim_field_raw(jc_oser *w, const char *desc, int64_t raw) {
  char t = desc && desc[0] ? desc[0] : 'L';
  switch (t) {
    case 'Z': w_u8_raw(w, raw != 0); break;
    case 'B': w_u8_raw(w, (uint8_t)(int8_t)raw); break;
    case 'C': w_u16_raw(w, (uint16_t)raw); break;
    case 'S': w_u16_raw(w, (uint16_t)(int16_t)raw); break;
    case 'I': w_i32_raw(w, (int32_t)raw); break;
    case 'J': w_i64_raw(w, raw); break;
    case 'F': w_i32_raw(w, (int32_t)(uint32_t)raw); break;
    case 'D': w_i64_raw(w, raw); break;
    default: break;
  }
}

static void w_default_fields(jc_oser *w, int64_t obj, const w_desc *d) {
  if (d == NULL || d->fields == NULL || obj == 0) return;
  for (int32_t i = 0; i < d->fcount; i++) {
    const jc_serial_field *f = &d->fields[i];
    int64_t raw = *(int64_t *)((char *)(intptr_t)obj + f->offset);
    char t = f->desc && f->desc[0] ? f->desc[0] : 'L';
    if (t == 'L' || t == '[') write_object0(w, raw, 0);
    else w_prim_field_raw(w, f->desc, raw);
  }
}

static int w_map_capacity(int32_t size) {
  int32_t cap = 16;
  while ((double)size > (double)cap * 0.75) cap <<= 1;
  return cap;
}

static int64_t w_bigint_magnitude(int64_t obj) {
  int32_t sign = jc_bigint_signum(obj);
  jc_class *arrk = jc_class_for_name("[B");
  if (arrk == NULL) ser_throw("java/io/NotSerializableException", "byte[] unavailable");
  if (sign == 0) {
    jc_array *z = (jc_array *)jc_newarray(arrk, 0, 1);
    return (int64_t)(intptr_t)z;
  }
  int64_t absObj = jc_bigint_abs(obj);
  int64_t bytesObj = jc_bigint_toByteArray(absObj);
  jc_array *src = (jc_array *)(intptr_t)bytesObj;
  uint8_t *srcData = (uint8_t *)src->data;
  int32_t start = 0;
  while (start + 1 < src->length && srcData[start] == 0) start++;
  int32_t len = src->length - start;
  jc_array *out = (jc_array *)jc_newarray(arrk, len, 1);
  if (len > 0) memcpy(out->data, srcData + start, (size_t)len);
  return (int64_t)(intptr_t)out;
}

static void w_builtin_data(jc_oser *w, int64_t obj, const w_desc *d) {
  int kind = d->kind;
  switch (kind) {
    case BK_NUMBER:
    case BK_ENUM:
      return;
    case BK_BOOLEAN: w_u8_raw(w, *(int64_t *)((char *)(intptr_t)obj + 8) != 0); return;
    case BK_BYTE: w_u8_raw(w, (uint8_t)(int8_t)*(int64_t *)((char *)(intptr_t)obj + 8)); return;
    case BK_CHARACTER: w_u16_raw(w, (uint16_t)*(int64_t *)((char *)(intptr_t)obj + 8)); return;
    case BK_SHORT: w_u16_raw(w, (uint16_t)(int16_t)*(int64_t *)((char *)(intptr_t)obj + 8)); return;
    case BK_INTEGER: w_i32_raw(w, (int32_t)*(int64_t *)((char *)(intptr_t)obj + 8)); return;
    case BK_LONG: w_i64_raw(w, *(int64_t *)((char *)(intptr_t)obj + 8)); return;
    case BK_FLOAT: w_i32_raw(w, (int32_t)(uint32_t)*(int64_t *)((char *)(intptr_t)obj + 8)); return;
    case BK_DOUBLE: w_i64_raw(w, *(int64_t *)((char *)(intptr_t)obj + 8)); return;
    case BK_DATE:
      w_set_block(w, 1);
      w_prim_i64(w, *(int64_t *)((char *)(intptr_t)obj + 8));
      w_set_block(w, 0);
      w_u8_raw(w, TC_ENDBLOCKDATA);
      return;
    case BK_ARRAYLIST: {
      jc_list *l = (jc_list *)(intptr_t)obj;
      w_i32_raw(w, l->size);
      w_set_block(w, 1);
      w_prim_i32(w, l->size);
      for (int32_t i = 0; i < l->size; i++) write_object0(w, l->elems[i], 0);
      w_set_block(w, 0);
      w_u8_raw(w, TC_ENDBLOCKDATA);
      return;
    }
    case BK_LINKEDLIST: {
      jc_list *l = (jc_list *)(intptr_t)obj;
      w_set_block(w, 1);
      w_prim_i32(w, l->size);
      for (int32_t i = 0; i < l->size; i++) write_object0(w, l->elems[i], 0);
      w_set_block(w, 0);
      w_u8_raw(w, TC_ENDBLOCKDATA);
      return;
    }
    case BK_HASHMAP: {
      jc_map *m = (jc_map *)(intptr_t)obj;
      int32_t cap = w_map_capacity(m->size);
      w_i32_raw(w, (int32_t)0x3F400000u); /* 0.75f */
      w_i32_raw(w, (int32_t)((double)cap * 0.75));
      w_set_block(w, 1);
      w_prim_i32(w, cap);
      w_prim_i32(w, m->size);
      for (int32_t i = 0; i < m->size; i++) {
        write_object0(w, m->keys[i], 0);
        write_object0(w, m->vals[i], 0);
      }
      w_set_block(w, 0);
      w_u8_raw(w, TC_ENDBLOCKDATA);
      return;
    }
    case BK_LINKEDHASHMAP: {
      jc_map *m = (jc_map *)(intptr_t)obj;
      w_u8_raw(w, (m->flags & JC_MAP_ACCESS) != 0);
      return;
    }
    case BK_IDENTITYHASHMAP: {
      jc_map *m = (jc_map *)(intptr_t)obj;
      w_i32_raw(w, m->size);
      w_set_block(w, 1);
      w_prim_i32(w, m->size);
      for (int32_t i = 0; i < m->size; i++) {
        write_object0(w, m->keys[i], 0);
        write_object0(w, m->vals[i], 0);
      }
      w_set_block(w, 0);
      w_u8_raw(w, TC_ENDBLOCKDATA);
      return;
    }
    case BK_HASHSET:
    case BK_LINKEDHASHSET: {
      if (kind == BK_LINKEDHASHSET) return;
      typedef struct { int32_t kind; int32_t idx; int64_t owner; } ser_iter;
      ser_iter *it = *(ser_iter **)((char *)(intptr_t)obj + 8);
      jc_map *m = it ? (jc_map *)(intptr_t)it->owner : NULL;
      int32_t size = m ? m->size : 0;
      int32_t cap = w_map_capacity(size);
      w_set_block(w, 1);
      w_prim_i32(w, cap);
      w_prim_i32(w, (int32_t)0x3F400000u);
      w_prim_i32(w, size);
      if (m) {
        for (int32_t i = 0; i < m->size; i++) write_object0(w, m->keys[i], 0);
      }
      w_set_block(w, 0);
      w_u8_raw(w, TC_ENDBLOCKDATA);
      return;
    }
    case BK_BIGINTEGER: {
      int32_t sign = jc_bigint_signum(obj);
      w_i32_raw(w, -1);
      w_i32_raw(w, -1);
      w_i32_raw(w, -2);
      w_i32_raw(w, -2);
      w_i32_raw(w, sign);
      int64_t mag = w_bigint_magnitude(obj);
      write_object0(w, mag, 0);
      w_u8_raw(w, TC_ENDBLOCKDATA);
      return;
    }
    case BK_BIGDECIMAL: {
      w_i32_raw(w, jc_bigdec_scale(obj));
      int64_t unscaled = jc_bigdec_unscaledValue(obj);
      write_object0(w, unscaled, 0);
      w_u8_raw(w, TC_ENDBLOCKDATA);
      return;
    }
    case BK_UUID:
      w_i64_raw(w, *(int64_t *)((char *)(intptr_t)obj + 16));
      w_i64_raw(w, *(int64_t *)((char *)(intptr_t)obj + 8));
      return;
    case BK_PROPERTIES:
      write_object0(w, 0, 0);
      return;
    case BK_HASHTABLE: {
      jc_map *m = (jc_map *)(intptr_t)obj;
      int32_t cap = w_map_capacity(m->size);
      w_i32_raw(w, (int32_t)0x3F400000u);
      w_i32_raw(w, (int32_t)((double)cap * 0.75));
      w_set_block(w, 1);
      w_prim_i32(w, cap);
      w_prim_i32(w, m->size);
      for (int32_t i = 0; i < m->size; i++) {
        write_object0(w, m->keys[i], 0);
        write_object0(w, m->vals[i], 0);
      }
      w_set_block(w, 0);
      w_u8_raw(w, TC_ENDBLOCKDATA);
      return;
    }
    case BK_TREEMAP: {
      int64_t cmp = *(int64_t *)((char *)(intptr_t)obj + 32);
      write_object0(w, cmp, 0);
      int32_t n = jc_map_size(obj);
      int64_t keys = jc_map_keySet(obj);
      int64_t it = jc_set_iterator(keys);
      w_set_block(w, 1);
      w_prim_i32(w, n);
      for (int32_t i = 0; i < n; i++) {
        int64_t key = jc_iter_next(it);
        write_object0(w, key, 0);
        write_object0(w, jc_map_get(obj, key), 0);
      }
      w_set_block(w, 0);
      w_u8_raw(w, TC_ENDBLOCKDATA);
      return;
    }
    case BK_TREESET: {
      write_object0(w, jc_treeset_comparator(obj), 0);
      int32_t n = jc_treeset_size(obj);
      int64_t it = jc_treeset_iterator(obj);
      w_set_block(w, 1);
      w_prim_i32(w, n);
      for (int32_t i = 0; i < n; i++) {
        write_object0(w, jc_iter_next(it), 0);
      }
      w_set_block(w, 0);
      w_u8_raw(w, TC_ENDBLOCKDATA);
      return;
    }
    case BK_ENUMSET_PROXY: {
      int64_t kc = jc_enumset_type(obj);
      write_object0(w, kc, 0);
      int32_t n = jc_set_size(obj);
      jc_class *ak = jc_class_for_name("[Ljava/lang/Enum;");
      if (ak == NULL) ak = jc_intern_array_class("[Ljava/lang/Enum;");
      if (ak == NULL) {
        ser_throw("java/io/NotSerializableException", "enum array unavailable");
        return;
      }
      jc_array *a = (jc_array *)jc_newarray(ak, n, 8);
      int64_t *slots = (int64_t *)a->data;
      int64_t it = jc_set_iterator(obj);
      for (int32_t i = 0; i < n; i++) slots[i] = jc_iter_next(it);
      write_object0(w, (int64_t)(intptr_t)a, 0);
      return;
    }
    case BK_UNMOD_COLLECTION:
    case BK_UNMOD_SET:
    case BK_UNMOD_LIST:
    case BK_UNMOD_RANDOM_ACCESS_LIST:
    case BK_UNMOD_MAP:
    case BK_UNMOD_SORTED_SET:
    case BK_UNMOD_NAVIGABLE_SET:
    case BK_UNMOD_SORTED_MAP:
    case BK_UNMOD_NAVIGABLE_MAP:
      w_default_fields(w, obj, d);
      return;
    case BK_SINGLETON_LIST:
    case BK_SINGLETON_SET:
    case BK_SINGLETON_MAP:
    case BK_COPIES_LIST:
    case BK_EMPTY_LIST:
    case BK_EMPTY_SET:
    case BK_EMPTY_MAP:
    case BK_REVERSE_COMPARATOR:
    case BK_ENUMSET:
      w_default_fields(w, obj, d);
      return;
    default:
      return;
  }
}

static void w_object_data(jc_oser *w, int64_t obj, jc_class *k) {
  int kind = builtin_kind_of_name(k->name);
  w_desc *root;
  if (kind == BK_ENUMSET) {
    jc_class *pk = jc_class_for_name("java/util/EnumSet$SerializationProxy");
    root = w_get_desc(w, "java/util/EnumSet$SerializationProxy", pk, BK_ENUMSET_PROXY);
    kind = BK_ENUMSET_PROXY;
    (void)kind;
  } else {
    root = w_get_desc(w, k->name, k, kind);
  }
  w_desc *chain[64];
  int32_t n = 0;
  for (w_desc *d = root; d != NULL && n < 64; d = d->super_desc) chain[n++] = d;
  for (int32_t i = 0; i < n / 2; i++) {
    w_desc *tmp = chain[i]; chain[i] = chain[n - 1 - i]; chain[n - 1 - i] = tmp;
  }
  w_u8_raw(w, TC_OBJECT);
  w_write_class_desc(w, root);
  w_handle_add(w, WH_OBJ, obj, NULL);
  for (int32_t i = 0; i < n; i++) {
    w_desc *d = chain[i];
    if (d->kind != BK_NONE) {
      w_builtin_data(w, obj, d);
      continue;
    }
    if (d->flags & SC_EXTERNALIZABLE) {
      if (w->protocol == 1) {
        jc_reflect_call_void1_on(d->cls, obj, "writeExternal", "(Ljava/io/ObjectOutput;)V", w->self);
      } else {
        w_set_block(w, 1);
        jc_reflect_call_void1_on(d->cls, obj, "writeExternal", "(Ljava/io/ObjectOutput;)V", w->self);
        w_set_block(w, 0);
        w_u8_raw(w, TC_ENDBLOCKDATA);
      }
    } else if (d->flags & SC_WRITE_METHOD) {
      jc_class *old_cls = w->cur_cls;
      int64_t old_obj = w->cur_obj;
      int32_t old_active = w->cur_active;
      ser_putfield *old_put = w->cur_put;
      w->cur_cls = d->cls;
      w->cur_obj = obj;
      w->cur_active = 1;
      w->cur_put = NULL;
      w_set_block(w, 1);
      jc_reflect_call_void1_on(d->cls, obj, "writeObject", "(Ljava/io/ObjectOutputStream;)V", w->self);
      w_set_block(w, 0);
      w->cur_cls = old_cls;
      w->cur_obj = old_obj;
      w->cur_active = old_active;
      w->cur_put = old_put;
      w_u8_raw(w, TC_ENDBLOCKDATA);
    } else {
      w_default_fields(w, obj, d);
    }
  }
}

static void write_object0(jc_oser *w, int64_t obj, int32_t unshared) {
  if (w->closed) ser_throw_io("stream closed");
  int32_t old_block = w->block_mode;
  w_set_block(w, 0);
  if (obj == 0) {
    w_u8_raw(w, TC_NULL);
    w_set_block(w, old_block);
    return;
  }
  int64_t orig = obj;
  if (!unshared) {
    int32_t h = w_handle_find(w, WH_OBJ, obj, NULL);
    if (h >= 0) {
      w_write_handle_ref(w, h);
      w_set_block(w, old_block);
      return;
    }
  }
  if (jc_is_class_object(obj)) {
    write_class_obj(w, obj, unshared);
    w_set_block(w, old_block);
    return;
  }
  int64_t cur = obj;
  if (!unshared) {
    for (int guard = 0; guard < 100; guard++) {
      jc_class *rk = jc_class_of(cur);
      if (rk == NULL) break;
      int kind = builtin_kind_of_name(rk->name);
      if (kind == BK_STRING_DESC) break;
      int64_t rep = cur;
      if (!jc_reflect_call_obj0(rk, cur, "writeReplace", "()Ljava/lang/Object;", &rep)) break;
      if (rep == cur) break;
      cur = rep;
      if (cur == 0) {
        w_u8_raw(w, TC_NULL);
        w_set_block(w, old_block);
        return;
      }
    }
  }
  if (w->replace_enabled) {
    jc_class *sk = jc_class_of(w->self);
    int64_t rep = cur;
    if (sk != NULL &&
        jc_reflect_call_obj1_on(sk, w->self, "replaceObject",
                                "(Ljava/lang/Object;)Ljava/lang/Object;", cur, &rep)) {
      cur = rep;
      if (cur == 0) {
        w_u8_raw(w, TC_NULL);
        w_set_block(w, old_block);
        return;
      }
    }
  }
  if (cur != orig && !unshared) {
    int32_t h = w_handle_find(w, WH_OBJ, cur, NULL);
    if (h >= 0) {
      w_write_handle_ref(w, h);
      w_set_block(w, old_block);
      return;
    }
  }
  if (jc_is_class_object(cur)) {
    write_class_obj(w, cur, unshared);
    w_set_block(w, old_block);
    return;
  }
  jc_class *k = jc_class_of(cur);
  if (k == NULL) {
    w_u8_raw(w, TC_NULL);
    w_set_block(w, old_block);
    return;
  }
  if (k->name != NULL && strcmp(k->name, "java/lang/String") == 0) {
    write_string_obj(w, cur, unshared);
  } else if (k->kind == JC_KIND_ARRAY) {
    write_array_obj(w, cur, unshared);
  } else if (class_is_enum(k)) {
    write_enum_obj(w, cur, unshared);
  } else if (class_is_serializable_stream(k)) {
    if (unshared) {
      /* w_object_data normally assigns the handle; pass unshared through a flag */
      int kind = builtin_kind_of_name(k->name);
      w_desc *root;
      if (kind == BK_ENUMSET) {
        jc_class *pk = jc_class_for_name("java/util/EnumSet$SerializationProxy");
        root = w_get_desc(w, "java/util/EnumSet$SerializationProxy", pk, BK_ENUMSET_PROXY);
      } else {
        root = w_get_desc(w, k->name, k, kind);
      }
      w_desc *chain[64];
      int32_t n = 0;
      for (w_desc *d = root; d != NULL && n < 64; d = d->super_desc) chain[n++] = d;
      for (int32_t i = 0; i < n / 2; i++) {
        w_desc *tmp = chain[i]; chain[i] = chain[n - 1 - i]; chain[n - 1 - i] = tmp;
      }
      w_u8_raw(w, TC_OBJECT);
      w_write_class_desc(w, root);
      w_handle_add(w, WH_UNSHARED, 0, NULL);
      for (int32_t i = 0; i < n; i++) {
        w_desc *d = chain[i];
        if (d->kind != BK_NONE) { w_builtin_data(w, cur, d); continue; }
        if (d->flags & SC_EXTERNALIZABLE) {
          if (w->protocol == 1) {
            jc_reflect_call_void1_on(d->cls, cur, "writeExternal", "(Ljava/io/ObjectOutput;)V", w->self);
          } else {
            w_set_block(w, 1);
            jc_reflect_call_void1_on(d->cls, cur, "writeExternal", "(Ljava/io/ObjectOutput;)V", w->self);
            w_set_block(w, 0);
            w_u8_raw(w, TC_ENDBLOCKDATA);
          }
        } else if (d->flags & SC_WRITE_METHOD) {
          jc_class *old_cls = w->cur_cls;
          int64_t old_obj = w->cur_obj;
          int32_t old_active = w->cur_active;
          ser_putfield *old_put = w->cur_put;
          w->cur_cls = d->cls;
          w->cur_obj = cur;
          w->cur_active = 1;
          w->cur_put = NULL;
          w_set_block(w, 1);
          jc_reflect_call_void1_on(d->cls, cur, "writeObject", "(Ljava/io/ObjectOutputStream;)V", w->self);
          w_set_block(w, 0);
          w->cur_cls = old_cls;
          w->cur_obj = old_obj;
          w->cur_active = old_active;
          w->cur_put = old_put;
          w_u8_raw(w, TC_ENDBLOCKDATA);
        } else {
          w_default_fields(w, cur, d);
        }
      }
    } else {
      w_object_data(w, cur, k);
    }
  } else {
    ser_throw("java/io/NotSerializableException", k->name);
  }
  w_set_block(w, old_block);
}

void jc_ser_write_init_null(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_oser *w = (jc_oser *)GC_MALLOC(sizeof(jc_oser));
  memset(w, 0, sizeof *w);
  w->self = o;
  w->protocol = 2;
  *(jc_oser **)((char *)(intptr_t)o + 8) = w;
}

void jc_ser_write_init(int64_t o, int64_t out) {
  if (out == 0) jc_throw_null();
  jc_ser_write_init_null(o);
  jc_oser *w = *(jc_oser **)((char *)(intptr_t)o + 8);
  w->out = out;
  w->block_mode = 0;
  w_u16_raw(w, STREAM_MAGIC);
  w_u16_raw(w, STREAM_VERSION);
  w_flush_main(w);
  w->block_mode = 1;
}

void jc_ser_write_object(int64_t o, int64_t obj) {
  jc_oser *w = oser_of(o);
  write_object0(w, obj, 0);
  w_flush_block(w);
  w_flush_main(w);
}

void jc_ser_write_unshared(int64_t o, int64_t obj) {
  jc_oser *w = oser_of(o);
  write_object0(w, obj, 1);
  w_flush_block(w);
  w_flush_main(w);
}

void jc_ser_write_default(int64_t o) {
  jc_oser *w = oser_of(o);
  if (!w->cur_active || w->cur_cls == NULL) {
    ser_throw("java/io/NotActiveException", "not in call to writeObject");
    return;
  }
  int32_t old = w->block_mode;
  w_set_block(w, 0);
  int kind = builtin_kind_of_name(w->cur_cls->name);
  w_desc *d = w_get_desc(w, w->cur_cls->name, w->cur_cls, kind);
  w_default_fields(w, w->cur_obj, d);
  w_set_block(w, old);
}

static ser_putfield *putfield_of(int64_t o) {
  if (o == 0) jc_throw_null();
  ser_putfield *pf = *(ser_putfield **)((char *)(intptr_t)o + 8);
  if (pf == NULL) jc_throw_null();
  return pf;
}

static void putfield_set(int64_t o, int64_t name, char want, int64_t raw) {
  ser_putfield *pf = putfield_of(o);
  if (name == 0) jc_throw_null();
  const char *n = utf8_dup_cstr(name);
  char actual = 'L';
  int32_t found = -1;
  for (int32_t i = 0; i < pf->fcount; i++) {
    if (strcmp(pf->fields[i].name, n) == 0) {
      found = i;
      actual = pf->fields[i].desc && pf->fields[i].desc[0] ? pf->fields[i].desc[0] : 'L';
      break;
    }
  }
  int32_t ok = 0;
  if (found >= 0) {
    if (want == 'L') ok = (actual == 'L' || actual == '[');
    else ok = (actual == want);
  }
  if (!ok) {
    char msg[256];
    snprintf(msg, sizeof msg, "no such field %s with type %c", n, want == 'L' ? 'L' : want);
    ser_throw("java/lang/IllegalArgumentException", msg);
    return;
  }
  pf->setmask[found] = 1;
  pf->vals[found] = raw;
}

int64_t jc_ser_write_putFields(int64_t o) {
  jc_oser *w = oser_of(o);
  if (!w->cur_active || w->cur_cls == NULL) {
    ser_throw("java/io/NotActiveException", "not in call to writeObject");
    return 0;
  }
  jc_class *pk = jc_class_for_name("java/io/ObjectOutputStream$PutField");
  if (pk == NULL) {
    ser_throw_io("PutField unavailable");
    return 0;
  }
  jc_object *obj = (jc_object *)jc_alloc(pk);
  ser_putfield *pf = (ser_putfield *)GC_MALLOC(sizeof(ser_putfield));
  memset(pf, 0, sizeof *pf);
  pf->owner = w->self;
  pf->cls = w->cur_cls;
  int kind = builtin_kind_of_name(w->cur_cls->name);
  pf->desc = w_get_desc(w, w->cur_cls->name, w->cur_cls, kind);
  pf->fcount = pf->desc->fcount;
  pf->fields = pf->desc->fields;
  pf->setmask = (uint8_t *)GC_MALLOC((size_t)(pf->fcount > 0 ? pf->fcount : 1));
  pf->vals = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)(pf->fcount > 0 ? pf->fcount : 1));
  memset(pf->setmask, 0, (size_t)(pf->fcount > 0 ? pf->fcount : 1));
  memset(pf->vals, 0, sizeof(int64_t) * (size_t)(pf->fcount > 0 ? pf->fcount : 1));
  *(ser_putfield **)((char *)obj + 8) = pf;
  w->cur_put = pf;
  return (int64_t)(intptr_t)obj;
}

void jc_ser_write_writeFields(int64_t o) {
  jc_oser *w = oser_of(o);
  if (!w->cur_active || w->cur_put == NULL || w->cur_put->cls != w->cur_cls) {
    ser_throw("java/io/NotActiveException", "not in call to writeObject");
    return;
  }
  ser_putfield *pf = w->cur_put;
  int32_t old = w->block_mode;
  w_set_block(w, 0);
  for (int32_t i = 0; i < pf->fcount; i++) {
    const jc_serial_field *f = &pf->fields[i];
    int64_t raw = pf->setmask[i] ? pf->vals[i] : 0;
    char t = f->desc && f->desc[0] ? f->desc[0] : 'L';
    if (t == 'L' || t == '[') write_object0(w, raw, 0);
    else w_prim_field_raw(w, f->desc, raw);
  }
  w_set_block(w, old);
}

void jc_ser_putfield_put_bool(int64_t o, int64_t n, int32_t v) { putfield_set(o, n, 'Z', v != 0); }
void jc_ser_putfield_put_byte(int64_t o, int64_t n, int32_t v) { putfield_set(o, n, 'B', (int8_t)v); }
void jc_ser_putfield_put_char(int64_t o, int64_t n, int32_t v) { putfield_set(o, n, 'C', (uint16_t)v); }
void jc_ser_putfield_put_short(int64_t o, int64_t n, int32_t v) { putfield_set(o, n, 'S', (int16_t)v); }
void jc_ser_putfield_put_int(int64_t o, int64_t n, int32_t v) { putfield_set(o, n, 'I', (int32_t)v); }
void jc_ser_putfield_put_long(int64_t o, int64_t n, int64_t v) { putfield_set(o, n, 'J', v); }
void jc_ser_putfield_put_float(int64_t o, int64_t n, int64_t bits) { putfield_set(o, n, 'F', bits); }
void jc_ser_putfield_put_double(int64_t o, int64_t n, int64_t bits) { putfield_set(o, n, 'D', bits); }
void jc_ser_putfield_put_obj(int64_t o, int64_t n, int64_t v) { putfield_set(o, n, 'L', v); }
void jc_ser_putfield_write(int64_t o, int64_t out) {
  ser_putfield *pf = putfield_of(o);
  if (out != pf->owner) {
    ser_throw("java/lang/UnsupportedOperationException", "PutField.write to a different stream");
    return;
  }
  jc_ser_write_writeFields(out);
}

static void w_put_prim(jc_oser *w, const void *p, int32_t n) {
  w_prim_bytes(w, p, n);
  if (!w->block_mode) w_flush_main(w);
}

void jc_ser_write_boolean(int64_t o, int32_t v) {
  jc_oser *w = oser_of(o);
  uint8_t b = v != 0; w_put_prim(w, &b, 1);
}
void jc_ser_write_byte(int64_t o, int32_t v) {
  jc_oser *w = oser_of(o);
  uint8_t b = (uint8_t)v; w_put_prim(w, &b, 1);
}
void jc_ser_write_short(int64_t o, int32_t v) {
  jc_oser *w = oser_of(o);
  uint8_t b[2] = {(uint8_t)((uint16_t)v >> 8), (uint8_t)v}; w_put_prim(w, b, 2);
}
void jc_ser_write_char(int64_t o, int32_t v) {
  jc_oser *w = oser_of(o);
  uint8_t b[2] = {(uint8_t)((uint16_t)v >> 8), (uint8_t)v}; w_put_prim(w, b, 2);
}
void jc_ser_write_int(int64_t o, int32_t v) {
  jc_oser *w = oser_of(o);
  uint8_t b[4] = {(uint8_t)((uint32_t)v >> 24), (uint8_t)(v >> 16), (uint8_t)(v >> 8), (uint8_t)v};
  w_put_prim(w, b, 4);
}
void jc_ser_write_long(int64_t o, int64_t v) {
  jc_oser *w = oser_of(o);
  uint8_t b[8];
  for (int i = 0; i < 8; i++) b[i] = (uint8_t)((uint64_t)v >> (56 - 8 * i));
  w_put_prim(w, b, 8);
}
void jc_ser_write_float(int64_t o, int64_t bits) {
  jc_oser *w = oser_of(o);
  uint32_t v = (uint32_t)bits;
  uint8_t b[4] = {(uint8_t)(v >> 24), (uint8_t)(v >> 16), (uint8_t)(v >> 8), (uint8_t)v};
  w_put_prim(w, b, 4);
}
void jc_ser_write_double(int64_t o, int64_t bits) {
  jc_oser *w = oser_of(o);
  uint8_t b[8];
  for (int i = 0; i < 8; i++) b[i] = (uint8_t)((uint64_t)bits >> (56 - 8 * i));
  w_put_prim(w, b, 8);
}

void jc_ser_write_utf(int64_t o, int64_t str) {
  jc_oser *w = oser_of(o);
  if (str == 0) jc_throw_null();
  jc_string *s = (jc_string *)(intptr_t)str;
  int32_t len = mutf8_jstr_len(s);
  if (len > 65535) {
    ser_throw("java/io/UTFDataFormatException", "encoded string too long");
    return;
  }
  uint8_t *tmp = (uint8_t *)GC_MALLOC((size_t)len + 1);
  mutf8_jstr_put(s, tmp);
  uint8_t hdr[2] = {(uint8_t)((uint32_t)len >> 8), (uint8_t)len};
  w_put_prim(w, hdr, 2);
  w_put_prim(w, tmp, len);
}

void jc_ser_write_bytes(int64_t o, int64_t str) {
  jc_oser *w = oser_of(o);
  if (str == 0) jc_throw_null();
  jc_string *s = (jc_string *)(intptr_t)str;
  for (int32_t i = 0; i < s->length; i++) {
    uint8_t b = (uint8_t)s->chars[i];
    w_put_prim(w, &b, 1);
  }
}

void jc_ser_write_chars(int64_t o, int64_t str) {
  jc_oser *w = oser_of(o);
  if (str == 0) jc_throw_null();
  jc_string *s = (jc_string *)(intptr_t)str;
  for (int32_t i = 0; i < s->length; i++) {
    uint8_t b[2] = {(uint8_t)(s->chars[i] >> 8), (uint8_t)s->chars[i]};
    w_put_prim(w, b, 2);
  }
}

void jc_ser_write_flush(int64_t o) {
  jc_oser *w = oser_of(o);
  w_flush_block(w);
  w_flush_main(w);
  if (w->out != 0) jc_os_flush(w->out);
}

void jc_ser_write_close(int64_t o) {
  if (o == 0) return;
  jc_oser *w = *(jc_oser **)((char *)(intptr_t)o + 8);
  if (w == NULL || w->closed) return;
  w_flush_block(w);
  w_flush_main(w);
  if (w->out != 0) jc_os_close(w->out);
  w->closed = 1;
}

void jc_ser_write_reset(int64_t o) {
  jc_oser *w = oser_of(o);
  int32_t old = w->block_mode;
  w_set_block(w, 0);
  w->hcount = 0;
  w_u8_raw(w, TC_RESET);
  w_flush_main(w);
  w_set_block(w, old);
}

void jc_ser_write_protocol(int64_t o, int32_t version) {
  jc_oser *w = oser_of(o);
  if (version != 1 && version != 2) {
    ser_throw("java/lang/IllegalArgumentException", "unsupported protocol version");
    return;
  }
  w->protocol = version;
}

int32_t jc_ser_write_replace_enable(int64_t o, int32_t enable) {
  jc_oser *w = oser_of(o);
  int32_t old = w->replace_enabled;
  w->replace_enabled = enable != 0;
  return old;
}

typedef struct jc_osf {
  const char *name;
  const char *desc;
  int32_t offset;
  int32_t unshared;
} jc_osf;

typedef struct jc_osc {
  jc_class *cls;
  char *name;
  int64_t suid;
  int32_t fieldCount;
  jc_osf *fields;
  int32_t serializable;
} jc_osc;

static jc_osc *osc_of(int64_t o);

/* --------------------------------------------------------------- reader */

typedef struct r_handle { int32_t kind; int32_t _pad; int64_t obj; void *ptr; } r_handle;
enum { RH_NONE = 0, RH_OBJ = 1, RH_DESC = 2, RH_UNSHARED = 3 };

typedef struct ser_field_desc {
  char type;
  char *name;
  char *desc;
} ser_field_desc;

typedef struct ser_class_desc {
  char *stream_name;
  char *name;
  int64_t suid;
  uint8_t flags;
  int32_t fcount;
  ser_field_desc *fields;
  jc_class *local;
  struct ser_class_desc *super_desc;
  int32_t handle;
} ser_class_desc;

typedef struct ser_getfield {
  ser_class_desc *desc;
  jc_class *local;
  int64_t osc;
  int32_t count;
  int64_t *vals;
  uint8_t *present;
} ser_getfield;

typedef struct jc_read_ctx {
  int64_t obj;
  ser_class_desc **chain;
  int32_t count;
  int32_t cur_index;
  struct jc_read_ctx *prev;
} jc_read_ctx;

typedef struct jc_iser {
  int64_t self;
  int64_t in;
  int32_t closed;
  uint8_t buf[4096];
  int32_t pos;
  int32_t len;
  int32_t peeked;
  int32_t block_mode;
  int32_t blk_rem;
  int64_t bytes_read;
  int64_t depth;
  int64_t total_refs;
  r_handle *handles;
  int32_t hcount;
  int32_t hcap;
  jc_read_ctx *ctx;
  int32_t replace_enabled;
  int64_t filter;
  int32_t stream_filter_set;
} jc_iser;

static int64_t g_ser_global_filter;
static int64_t g_ser_global_factory;
static int32_t g_ser_factory_set;
static int32_t g_ser_stream_seen;

static void r_filter_check(jc_iser *r, jc_class *clazz, int32_t array_length);
static int64_t read_object(jc_iser *r, int32_t unshared);

static jc_iser *iser_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_iser *r = *(jc_iser **)((char *)(intptr_t)o + 8);
  if (r == NULL) ser_throw_io("stream not initialized");
  if (r->closed) ser_throw_io("stream closed");
  return r;
}

static int32_t r_fill(jc_iser *r) {
  if (r->pos < r->len) return 1;
  if (r->in == 0) return 0;
  int32_t n = jc_stream_read_bytes(r->in, r->buf, (int32_t)sizeof r->buf);
  if (n <= 0) {
    r->len = 0;
    r->pos = 0;
    return 0;
  }
  r->pos = 0;
  r->len = n;
  r->bytes_read += n;
  return 1;
}

static uint8_t r_raw_u8_no_peek(jc_iser *r) {
  if (!r_fill(r)) {
    ser_throw("java/io/EOFException", "unexpected end of stream");
    return 0;
  }
  return r->buf[r->pos++];
}

static int r_peek_raw(jc_iser *r) {
  if (r->peeked >= 0) return r->peeked;
  if (!r_fill(r)) return -1;
  r->peeked = r->buf[r->pos++];
  return r->peeked;
}

static uint8_t r_raw_u8(jc_iser *r) {
  if (r->peeked >= 0) {
    uint8_t b = (uint8_t)r->peeked;
    r->peeked = -1;
    return b;
  }
  return r_raw_u8_no_peek(r);
}

static void r_raw_bytes(jc_iser *r, void *dst, int32_t n) {
  uint8_t *out = (uint8_t *)dst;
  int32_t got = 0;
  if (n > 0 && r->peeked >= 0) {
    out[got++] = (uint8_t)r->peeked;
    r->peeked = -1;
  }
  while (got < n) {
    if (!r_fill(r)) {
      ser_throw("java/io/EOFException", "unexpected end of stream");
      return;
    }
    int32_t avail = r->len - r->pos;
    int32_t take = n - got < avail ? n - got : avail;
    memcpy(out + got, r->buf + r->pos, (size_t)take);
    r->pos += take;
    got += take;
  }
}

static void r_skip_raw(jc_iser *r, int32_t n) {
  while (n > 0) {
    if (r->peeked >= 0) { r->peeked = -1; n--; continue; }
    if (!r_fill(r)) {
      ser_throw("java/io/EOFException", "unexpected end of stream");
      return;
    }
    int32_t avail = r->len - r->pos;
    int32_t take = n < avail ? n : avail;
    r->pos += take;
    n -= take;
  }
}

static uint32_t r_raw_u16(jc_iser *r) {
  uint8_t b[2]; r_raw_bytes(r, b, 2);
  return ((uint32_t)b[0] << 8) | b[1];
}
static int32_t r_raw_i32(jc_iser *r) {
  uint8_t b[4]; r_raw_bytes(r, b, 4);
  return (int32_t)(((uint32_t)b[0] << 24) | ((uint32_t)b[1] << 16) |
                   ((uint32_t)b[2] << 8) | b[3]);
}
static int64_t r_raw_i64(jc_iser *r) {
  uint8_t b[8]; r_raw_bytes(r, b, 8);
  uint64_t v = 0;
  for (int i = 0; i < 8; i++) v = (v << 8) | b[i];
  return (int64_t)v;
}

static void r_handle_clear(jc_iser *r) { r->hcount = 0; }

static int32_t r_handle_add(jc_iser *r, int32_t kind, int64_t obj, void *ptr) {
  if (r->hcount == r->hcap) {
    int32_t cap = r->hcap ? r->hcap * 2 : 32;
    r_handle *nh = (r_handle *)GC_MALLOC(sizeof(r_handle) * (size_t)cap);
    if (r->hcount > 0) memcpy(nh, r->handles, sizeof(r_handle) * (size_t)r->hcount);
    r->handles = nh;
    r->hcap = cap;
  }
  r->handles[r->hcount].kind = kind;
  r->handles[r->hcount].obj = obj;
  r->handles[r->hcount].ptr = ptr;
  return r->hcount++;
}

static r_handle *r_handle_at(jc_iser *r, int32_t h) {
  if (h < 0 || h >= r->hcount) {
    ser_throw("java/io/StreamCorruptedException", "invalid handle");
    return NULL;
  }
  return &r->handles[h];
}

static void r_handle_set_obj(jc_iser *r, int32_t h, int64_t obj) {
  if (h < 0 || h >= r->hcount) return;
  r->handles[h].kind = RH_OBJ;
  r->handles[h].obj = obj;
}

/* Modified UTF-8 decoding (Java UTF-16 code units). */
static int64_t r_mutf8_to_jstring(const uint8_t *buf, int32_t n) {
  jc_class *k = jc_class_for_name("java/lang/String");
  if (k == NULL) {
    ser_throw("java/io/StreamCorruptedException", "java.lang.String not available");
    return 0;
  }
  uint16_t *units = (uint16_t *)GC_MALLOC(sizeof(uint16_t) * (size_t)(n > 0 ? n : 1));
  int32_t kcount = 0;
  for (int32_t i = 0; i < n;) {
    uint32_t c = buf[i++];
    if (c < 0x80) {
      units[kcount++] = (uint16_t)c;
    } else if ((c & 0xE0) == 0xC0) {
      if (i >= n) break;
      c = ((c & 0x1F) << 6) | (buf[i++] & 0x3F);
      units[kcount++] = (uint16_t)c;
    } else if ((c & 0xF0) == 0xE0) {
      if (i + 1 >= n) break;
      c = ((c & 0x0F) << 12) | ((uint32_t)(buf[i] & 0x3F) << 6) |
          (uint32_t)(buf[i + 1] & 0x3F);
      i += 2;
      units[kcount++] = (uint16_t)c;
    } else {
      units[kcount++] = (uint16_t)c;
    }
  }
  jc_string *s = (jc_string *)jc_alloc(k);
  s->length = kcount;
  s->hash = 0;
  s->chars = (uint16_t *)GC_MALLOC(sizeof(uint16_t) * (size_t)(kcount > 0 ? kcount : 1));
  if (kcount > 0) memcpy(s->chars, units, sizeof(uint16_t) * (size_t)kcount);
  return (int64_t)(intptr_t)s;
}

static char *r_read_utf_cstr(jc_iser *r) {
  int32_t n = (int32_t)r_raw_u16(r);
  uint8_t *buf = (uint8_t *)GC_MALLOC((size_t)n + 1);
  if (n > 0) r_raw_bytes(r, buf, n);
  buf[n] = 0;
  int64_t js = r_mutf8_to_jstring(buf, n);
  return (char *)utf8_dup_cstr(js);
}

static int64_t r_read_string_body(jc_iser *r, uint8_t tok, int32_t unshared) {
  int64_t n;
  if (tok == TC_STRING) n = (int64_t)r_raw_u16(r);
  else if (tok == TC_LONGSTRING) n = r_raw_i64(r);
  else {
    ser_throw("java/io/StreamCorruptedException", "invalid string token");
    return 0;
  }
  if (n < 0 || n > (int64_t)1 << 30) {
    ser_throw("java/io/StreamCorruptedException", "bad string length");
    return 0;
  }
  uint8_t *buf = (uint8_t *)GC_MALLOC((size_t)n + 1);
  if (n > 0) r_raw_bytes(r, buf, (int32_t)n);
  int64_t js = r_mutf8_to_jstring(buf, (int32_t)n);
  if (unshared) r_handle_add(r, RH_UNSHARED, 0, NULL);
  else r_handle_add(r, RH_OBJ, js, NULL);
  return js;
}

static char *r_read_type_string(jc_iser *r) {
  int p = r_peek_raw(r);
  if (p == TC_NULL) {
    r_raw_u8(r);
    return NULL;
  }
  if (p == TC_REFERENCE) {
    r_raw_u8(r);
    int32_t wire = r_raw_i32(r);
    int32_t idx = wire - BASE_WIRE_HANDLE;
    r_handle *h = r_handle_at(r, idx);
    if (h == NULL) return NULL;
    if (h->kind == RH_OBJ) return (char *)utf8_dup_cstr(h->obj);
    ser_throw("java/io/StreamCorruptedException", "invalid type string reference");
    return NULL;
  }
  if (p == TC_STRING || p == TC_LONGSTRING) {
    uint8_t tok = r_raw_u8(r);
    int64_t js = r_read_string_body(r, tok, 0);
    return (char *)utf8_dup_cstr(js);
  }
  ser_throw("java/io/StreamCorruptedException", "invalid type string token");
  return NULL;
}

/* Block-data aware primitive input (public ObjectInputStream/DataInput API,
 * body of readObject/readExternal and externalizable data). */
static int r_prim_ensure(jc_iser *r) {
  while (r->blk_rem <= 0) {
    int p = r_peek_raw(r);
    if (p < 0) return 0;
    if (p == TC_BLOCKDATA) {
      r_raw_u8(r);
      int len = (int)r_raw_u8(r);
      if (len > 0) { r->blk_rem = len; return 1; }
      continue;
    }
    if (p == TC_BLOCKDATALONG) {
      r_raw_u8(r);
      int32_t len = r_raw_i32(r);
      if (len < 0) {
        ser_throw("java/io/StreamCorruptedException", "illegal block data header length");
        return 0;
      }
      if (len > 0) { r->blk_rem = len; return 1; }
      continue;
    }
    if (p == TC_RESET) {
      r_raw_u8(r);
      r_handle_clear(r);
      continue;
    }
    return 0;
  }
  return 1;
}

static uint8_t r_prim_u8(jc_iser *r) {
  if (!r->block_mode) return r_raw_u8(r);
  if (!r_prim_ensure(r)) {
    ser_throw("java/io/EOFException", "unexpected end of block data");
    return 0;
  }
  r->blk_rem--;
  return r_raw_u8(r);
}

static void r_prim_bytes(jc_iser *r, void *dst, int32_t n) {
  if (n <= 0) return;
  if (!r->block_mode) {
    r_raw_bytes(r, dst, n);
    return;
  }
  uint8_t *out = (uint8_t *)dst;
  int32_t got = 0;
  while (got < n) {
    if (!r_prim_ensure(r)) {
      ser_throw("java/io/EOFException", "unexpected end of block data");
      return;
    }
    int32_t take = n - got < r->blk_rem ? n - got : r->blk_rem;
    r_raw_bytes(r, out + got, take);
    r->blk_rem -= take;
    got += take;
  }
}

static uint32_t r_prim_u16(jc_iser *r) {
  uint8_t b[2]; r_prim_bytes(r, b, 2);
  return ((uint32_t)b[0] << 8) | b[1];
}
static int32_t r_prim_i32(jc_iser *r) {
  uint8_t b[4]; r_prim_bytes(r, b, 4);
  return (int32_t)(((uint32_t)b[0] << 24) | ((uint32_t)b[1] << 16) |
                   ((uint32_t)b[2] << 8) | b[3]);
}
static int64_t r_prim_i64(jc_iser *r) {
  uint8_t b[8]; r_prim_bytes(r, b, 8);
  uint64_t v = 0;
  for (int i = 0; i < 8; i++) v = (v << 8) | b[i];
  return (int64_t)v;
}

static int32_t ser_local_field_offset(const jc_serial_class *si, const char *name,
                                      const char *desc, int32_t *out) {
  if (si == NULL) return 0;
  for (int32_t i = 0; i < si->fcount; i++) {
    if (strcmp(si->fields[i].name, name) == 0 &&
        (desc == NULL || strcmp(si->fields[i].desc, desc) == 0)) {
      *out = si->fields[i].offset;
      return 1;
    }
  }
  return 0;
}

static void store_field(int64_t obj, int32_t off, const char *desc, int64_t raw) {
  if (obj == 0) return;
  int64_t v = raw;
  switch (desc ? desc[0] : 'L') {
    case 'Z': v = raw != 0 ? 1 : 0; break;
    case 'B': v = (int64_t)(int8_t)raw; break;
    case 'S': v = (int64_t)(int16_t)raw; break;
    case 'C': v = (int64_t)(uint16_t)raw; break;
    case 'I': v = (int64_t)(int32_t)raw; break;
    case 'F': v = (int64_t)(uint32_t)raw; break;
    default: break;
  }
  *(int64_t *)((char *)(intptr_t)obj + off) = v;
}

static int64_t r_value_desc(jc_iser *r, const char *desc) {
  char t = desc ? desc[0] : 'L';
  switch (t) {
    case 'Z': return r_raw_u8(r) != 0;
    case 'B': return (int64_t)(int8_t)r_raw_u8(r);
    case 'C': return (int64_t)r_raw_u16(r);
    case 'S': return (int64_t)(int16_t)r_raw_u16(r);
    case 'I': return (int64_t)r_raw_i32(r);
    case 'J': return r_raw_i64(r);
    case 'F': return (int64_t)(uint32_t)r_raw_i32(r);
    case 'D': return r_raw_i64(r);
    default: return read_object(r, 0);
  }
}

static void r_read_default_fields(jc_iser *r, int64_t obj, ser_class_desc *d) {
  const jc_serial_class *si = ser_info(d->local);
  for (int32_t i = 0; i < d->fcount; i++) {
    int32_t off = 0;
    int32_t have = ser_local_field_offset(si, d->fields[i].name, d->fields[i].desc, &off);
    int64_t val = r_value_desc(r, d->fields[i].desc);
    if (have) store_field(obj, off, d->fields[i].desc, val);
  }
}

static void r_skip_block_data(jc_iser *r) {
  for (;;) {
    if (r->blk_rem > 0) {
      r_skip_raw(r, r->blk_rem);
      r->blk_rem = 0;
    }
    int p = r_peek_raw(r);
    if (p == TC_BLOCKDATA) {
      r_raw_u8(r);
      int len = (int)r_raw_u8(r);
      if (len > 0) r_skip_raw(r, len);
      continue;
    }
    if (p == TC_BLOCKDATALONG) {
      r_raw_u8(r);
      int32_t len = r_raw_i32(r);
      if (len < 0) {
        ser_throw("java/io/StreamCorruptedException", "illegal block data header length");
        return;
      }
      if (len > 0) r_skip_raw(r, len);
      continue;
    }
    if (p == TC_RESET) {
      r_raw_u8(r);
      r_handle_clear(r);
      continue;
    }
    break;
  }
  r->block_mode = 0;
}

static void r_skip_custom_data(jc_iser *r) {
  if (r->block_mode) r_skip_block_data(r);
  for (;;) {
    int p = r_peek_raw(r);
    if (p < 0) {
      ser_throw("java/io/EOFException", "unexpected end of custom data");
      return;
    }
    if (p == TC_ENDBLOCKDATA) {
      r_raw_u8(r);
      return;
    }
    if (p == TC_BLOCKDATA || p == TC_BLOCKDATALONG) {
      r->block_mode = 1;
      r->blk_rem = 0;
      r_skip_block_data(r);
      continue;
    }
    if (p == TC_RESET) {
      r_raw_u8(r);
      r_handle_clear(r);
      continue;
    }
    read_object(r, 0);
  }
}

static int64_t r_new_osc_from_desc(ser_class_desc *d) {
  jc_osc *o = (jc_osc *)GC_MALLOC(sizeof(jc_osc));
  memset(o, 0, sizeof *o);
  o->cls = d->local;
  o->name = (char *)d->stream_name;
  o->suid = d->suid;
  o->fieldCount = d->fcount;
  o->serializable = (d->flags & (SC_SERIALIZABLE | SC_EXTERNALIZABLE)) != 0;
  if (d->fcount > 0) {
    o->fields = (jc_osf *)GC_MALLOC(sizeof(jc_osf) * (size_t)d->fcount);
    for (int32_t i = 0; i < d->fcount; i++) {
      o->fields[i].name = d->fields[i].name;
      o->fields[i].desc = d->fields[i].desc;
      o->fields[i].offset = 0;
      o->fields[i].unshared = 0;
    }
  }
  jc_class *ok = jc_class_for_name("java/io/ObjectStreamClass");
  jc_object *obj = (jc_object *)jc_alloc(ok);
  *(jc_osc **)((char *)obj + 8) = o;
  return (int64_t)(intptr_t)obj;
}

static int r_call_resolve_class_hook(jc_iser *r, int64_t osc, int64_t *out) {
  jc_class *sk = jc_class_of(r->self);
  if (sk == NULL) return 0;
  return jc_reflect_call_obj1_on(sk, r->self, "resolveClass",
                                 "(Ljava/io/ObjectStreamClass;)Ljava/lang/Class;",
                                 osc, out);
}

int64_t jc_ser_read_resolveClass_default(int64_t o, int64_t oscObj) {
  (void)o;
  jc_osc *osc = osc_of(oscObj);
  if (osc == NULL) return 0;
  char *iname = internal_name(osc->name ? osc->name : "");
  jc_class *local = jc_class_for_name(iname);
  if (local == NULL && osc->cls != NULL) local = osc->cls;
  if (local == NULL) ser_throw("java/io/ClassNotFoundException", osc->name ? osc->name : "");
  return (int64_t)(intptr_t)local;
}

void jc_ser_write_annotateClass_default(int64_t o, int64_t cls) {
  (void)o; (void)cls;
}

static jc_class *r_resolve_class_desc(jc_iser *r, ser_class_desc *d) {
  char *iname = internal_name(d->stream_name);
  jc_class *local = NULL;
  jc_class *sk = jc_class_of(r->self);
  int called = 0;
  if (sk != NULL &&
      jc_reflect_has_method(sk, "resolveClass",
                            "(Ljava/io/ObjectStreamClass;)Ljava/lang/Class;", 1)) {
    int64_t osc = r_new_osc_from_desc(d);
    int64_t out = 0;
    if (r_call_resolve_class_hook(r, osc, &out)) {
      called = 1;
      if (out != 0) local = (jc_class *)(intptr_t)out;
    }
  }
  if (!called) local = jc_class_for_name(iname);
  if (local == NULL && iname[0] == '[') local = jc_intern_array_class(iname);
  if (local == NULL) {
    ser_throw("java/io/ClassNotFoundException", d->stream_name);
    return NULL;
  }
  d->name = (char *)local->name;
  if ((d->flags & SC_EXTERNALIZABLE) && (d->flags & SC_SERIALIZABLE)) {
    ser_throw("java/io/InvalidClassException", "serializable and externalizable flags conflict");
    return local;
  }
  if (d->flags & SC_ENUM) {
    if (d->suid != 0) {
      ser_throw("java/io/InvalidClassException", "enum descriptor has non-zero serialVersionUID");
      return local;
    }
    if (d->fcount != 0) {
      ser_throw("java/io/InvalidClassException", "enum descriptor has non-zero field count");
      return local;
    }
  }
  if (local->kind != JC_KIND_ARRAY && !class_is_enum(local)) {
    int64_t lu = serial_uid_of(local);
    if (lu != d->suid) {
      char msg[256];
      snprintf(msg, sizeof msg, "%s: stream serialVersionUID = %lld, local = %lld",
               d->stream_name, (long long)d->suid, (long long)lu);
      ser_throw("java/io/InvalidClassException", msg);
      return local;
    }
  }
  return local;
}
static ser_class_desc *r_read_class_desc(jc_iser *r) {
  int p = r_peek_raw(r);
  if (p == TC_NULL) {
    r_raw_u8(r);
    return NULL;
  }
  if (p == TC_REFERENCE) {
    r_raw_u8(r);
    int32_t wire = r_raw_i32(r);
    int32_t idx = wire - BASE_WIRE_HANDLE;
    r_handle *h = r_handle_at(r, idx);
    if (h == NULL) return NULL;
    if (h->kind != RH_DESC) {
      ser_throw("java/io/StreamCorruptedException", "invalid class descriptor reference");
      return NULL;
    }
    return (ser_class_desc *)h->ptr;
  }
  uint8_t tok = r_raw_u8(r);
  if (tok == TC_PROXYCLASSDESC) {
    ser_class_desc *d = (ser_class_desc *)GC_MALLOC(sizeof(ser_class_desc));
    memset(d, 0, sizeof *d);
    d->handle = r_handle_add(r, RH_DESC, 0, d);
    int32_t nif = r_raw_i32(r);
    if (nif < 0 || nif > 65535) {
      ser_throw("java/io/InvalidObjectException", "interface limit exceeded");
      return d;
    }
    char *first = NULL;
    for (int32_t i = 0; i < nif; i++) {
      char *nm = r_read_utf_cstr(r);
      if (i == 0) first = nm;
    }
    r_skip_custom_data(r);
    d->super_desc = r_read_class_desc(r);
    d->stream_name = first ? first : "java.lang.reflect.Proxy";
    d->name = internal_name(d->stream_name);
    d->flags = SC_SERIALIZABLE;
    /* Dynamic proxy classes are not in the closed-world class table; resolve
     * to java.lang.reflect.Proxy when present so fields remain readable. */
    d->local = jc_class_for_name("java/lang/reflect/Proxy");
    if (d->local == NULL) {
      ser_throw("java/io/ClassNotFoundException", d->stream_name);
      return d;
    }
    return d;
  }
  if (tok != TC_CLASSDESC) {
    ser_throw("java/io/StreamCorruptedException", "invalid class descriptor token");
    return NULL;
  }
  ser_class_desc *d = (ser_class_desc *)GC_MALLOC(sizeof(ser_class_desc));
  memset(d, 0, sizeof *d);
  d->handle = r_handle_add(r, RH_DESC, 0, d);
  d->stream_name = r_read_utf_cstr(r);
  d->suid = r_raw_i64(r);
  d->flags = (uint8_t)r_raw_u8(r);
  int32_t fcount = (int32_t)(int16_t)r_raw_u16(r);
  if (fcount < 0 || fcount > 100000) {
    ser_throw("java/io/StreamCorruptedException", "bad field count");
    return d;
  }
  d->fcount = fcount;
  if (fcount > 0) {
    d->fields = (ser_field_desc *)GC_MALLOC(sizeof(ser_field_desc) * (size_t)fcount);
    for (int32_t i = 0; i < fcount; i++) {
      uint8_t tc = r_raw_u8(r);
      d->fields[i].type = (char)tc;
      d->fields[i].name = r_read_utf_cstr(r);
      if (tc == 'L' || tc == '[') {
        d->fields[i].desc = r_read_type_string(r);
      } else {
        char *one = (char *)GC_MALLOC(2);
        one[0] = (char)tc; one[1] = '\0';
        d->fields[i].desc = one;
      }
    }
  }
  r->block_mode = 1;
  r->blk_rem = 0;
  d->local = r_resolve_class_desc(r, d);
  if (d->local != NULL) r_filter_check(r, d->local, -1);
  r_skip_custom_data(r);
  d->super_desc = r_read_class_desc(r);
  return d;
}

static int64_t resolve_object(jc_iser *r, int64_t obj) {
  if (obj == 0 || !r->replace_enabled) return obj;
  jc_class *sk = jc_class_of(r->self);
  int64_t rep = obj;
  if (sk != NULL &&
      jc_reflect_call_obj1_on(sk, r->self, "resolveObject",
                              "(Ljava/lang/Object;)Ljava/lang/Object;", obj, &rep)) {
    if (rep != obj) {
      for (int32_t i = 0; i < r->hcount; i++) {
        if (r->handles[i].kind == RH_OBJ && r->handles[i].obj == obj) {
          r->handles[i].obj = rep;
        }
      }
      if (rep != 0) {
        if (jc_is_class_object(rep)) {
          r_filter_check(r, (jc_class *)(intptr_t)rep, -1);
        } else {
          jc_class *rk = jc_class_of(rep);
          if (rk != NULL && rk->kind == JC_KIND_ARRAY)
            r_filter_check(r, rk, ((jc_array *)(intptr_t)rep)->length);
          else
            r_filter_check(r, rk, -1);
        }
      }
      return rep;
    }
  }
  return obj;
}

static int64_t r_read_array_obj(jc_iser *r, int32_t unshared) {
  ser_class_desc *d = r_read_class_desc(r);
  if (d == NULL || d->local == NULL) {
    ser_throw("java/io/InvalidClassException", "invalid array descriptor");
    return 0;
  }
  int32_t len = r_raw_i32(r);
  if (len < 0) {
    ser_throw("java/io/StreamCorruptedException", "negative array length");
    return 0;
  }
  r_filter_check(r, d->local, len);
  jc_class *k = d->local;
  const char *name = k->name;
  char t = (name[0] == '[' && name[1] != '\0') ? name[1] : 'L';
  int32_t esz = 8;
  if (t == 'Z' || t == 'B') esz = 1;
  else if (t == 'C' || t == 'S') esz = 2;
  else if (t == 'I' || t == 'F') esz = 4;
  jc_array *a = (jc_array *)jc_newarray(k, len, esz);
  int64_t obj = (int64_t)(intptr_t)a;
  if (unshared) r_handle_add(r, RH_UNSHARED, 0, NULL);
  else r_handle_add(r, RH_OBJ, obj, NULL);
  if (len == 0) return obj;
  if (t == 'L' || t == '[') {
    int64_t *slots = (int64_t *)a->data;
    for (int32_t i = 0; i < len; i++) slots[i] = read_object(r, 0);
    return obj;
  }
  for (int32_t i = 0; i < len; i++) {
    uint8_t *p = (uint8_t *)a->data + (size_t)i * (size_t)esz;
    switch (t) {
      case 'Z':
      case 'B':
        p[0] = r_raw_u8(r);
        break;
      case 'C':
      case 'S': {
        uint16_t v = (uint16_t)r_raw_u16(r);
        memcpy(p, &v, 2);
        break;
      }
      case 'I':
      case 'F': {
        uint32_t v = (uint32_t)r_raw_i32(r);
        memcpy(p, &v, 4);
        break;
      }
      case 'J':
      case 'D': {
        uint64_t v = (uint64_t)r_raw_i64(r);
        memcpy(p, &v, 8);
        break;
      }
      default:
        break;
    }
  }
  return obj;
}

static int64_t r_read_enum_obj(jc_iser *r, int32_t unshared) {
  ser_class_desc *d = r_read_class_desc(r);
  if (d == NULL || d->local == NULL) {
    ser_throw("java/io/InvalidClassException", "invalid enum descriptor");
    return 0;
  }
  if (!(d->flags & SC_ENUM)) {
    ser_throw("java/io/InvalidClassException", "non-enum class");
    return 0;
  }
  int32_t h = unshared ? r_handle_add(r, RH_UNSHARED, 0, NULL)
                       : r_handle_add(r, RH_NONE, 0, NULL);
  int p = r_peek_raw(r);
  if (p != TC_STRING && p != TC_LONGSTRING && p != TC_REFERENCE) {
    ser_throw("java/io/StreamCorruptedException", "invalid enum name token");
    return 0;
  }
  int64_t nameObj = 0;
  if (p == TC_REFERENCE) {
    r_raw_u8(r);
    int32_t wire = r_raw_i32(r);
    r_handle *hh = r_handle_at(r, wire - BASE_WIRE_HANDLE);
    if (hh == NULL || hh->kind != RH_OBJ) {
      ser_throw("java/io/StreamCorruptedException", "invalid enum name reference");
      return 0;
    }
    nameObj = hh->obj;
  } else {
    uint8_t tok = r_raw_u8(r);
    nameObj = r_read_string_body(r, tok, 0);
  }
  const char *ename = utf8_dup_cstr(nameObj);
  int64_t val = 0;
  if (!jc_reflect_static_field_value(d->local, ename, NULL, &val) || val == 0) {
    ser_throw("java/io/InvalidObjectException", "unknown enum constant");
    return 0;
  }
  if (!unshared) r_handle_set_obj(r, h, val);
  return val;
}

static void r_builtin_data(jc_iser *r, int64_t obj, ser_class_desc *d) {
  int kind = builtin_kind_of_name(d->name);
  switch (kind) {
    case BK_NUMBER:
    case BK_ENUM:
      return;
    case BK_BOOLEAN:
    case BK_BYTE:
    case BK_CHARACTER:
    case BK_SHORT:
    case BK_INTEGER:
    case BK_LONG:
    case BK_FLOAT:
    case BK_DOUBLE: {
      for (int32_t i = 0; i < d->fcount; i++) {
        int64_t val = r_value_desc(r, d->fields[i].desc);
        if (strcmp(d->fields[i].name, "value") == 0)
          store_field(obj, 8, d->fields[i].desc, val);
      }
      return;
    }
    case BK_DATE: {
      r->block_mode = 1;
      r->blk_rem = 0;
      int64_t ms = r_prim_i64(r);
      r_skip_custom_data(r);
      *(int64_t *)((char *)(intptr_t)obj + 8) = ms;
      return;
    }
    case BK_ARRAYLIST: {
      for (int32_t i = 0; i < d->fcount; i++) (void)r_value_desc(r, d->fields[i].desc);
      r->block_mode = 1;
      r->blk_rem = 0;
      int32_t n = r_prim_i32(r);
      if (n < 0) { ser_throw("java/io/StreamCorruptedException", "bad collection size"); return; }
      jc_list_init(obj);
      for (int32_t i = 0; i < n; i++) jc_list_add(obj, read_object(r, 0));
      r_skip_custom_data(r);
      return;
    }
    case BK_LINKEDLIST: {
      r->block_mode = 1;
      r->blk_rem = 0;
      int32_t n = r_prim_i32(r);
      if (n < 0) { ser_throw("java/io/StreamCorruptedException", "bad collection size"); return; }
      jc_list_init(obj);
      for (int32_t i = 0; i < n; i++) jc_list_add(obj, read_object(r, 0));
      r_skip_custom_data(r);
      return;
    }
    case BK_HASHMAP: {
      for (int32_t i = 0; i < d->fcount; i++) (void)r_value_desc(r, d->fields[i].desc);
      jc_map_init(obj);
      r->block_mode = 1;
      r->blk_rem = 0;
      (void)r_prim_i32(r);
      int32_t n = r_prim_i32(r);
      if (n < 0) { ser_throw("java/io/StreamCorruptedException", "bad collection size"); return; }
      for (int32_t i = 0; i < n; i++) {
        int64_t key = read_object(r, 0);
        int64_t val = read_object(r, 0);
        jc_map_put(obj, key, val);
      }
      r_skip_custom_data(r);
      return;
    }
    case BK_LINKEDHASHMAP: {
      int32_t access = 0;
      for (int32_t i = 0; i < d->fcount; i++) {
        int64_t val = r_value_desc(r, d->fields[i].desc);
        if (strcmp(d->fields[i].name, "accessOrder") == 0) access = val != 0;
      }
      if (access) ((jc_map *)(intptr_t)obj)->flags |= JC_MAP_ACCESS;
      return;
    }
    case BK_IDENTITYHASHMAP: {
      for (int32_t i = 0; i < d->fcount; i++) (void)r_value_desc(r, d->fields[i].desc);
      jc_map_init_identity(obj, 0);
      r->block_mode = 1;
      r->blk_rem = 0;
      int32_t n = r_prim_i32(r);
      if (n < 0) { ser_throw("java/io/StreamCorruptedException", "bad collection size"); return; }
      for (int32_t i = 0; i < n; i++) {
        int64_t key = read_object(r, 0);
        int64_t val = read_object(r, 0);
        jc_map_put(obj, key, val);
      }
      r_skip_custom_data(r);
      return;
    }
    case BK_HASHSET: {
      r->block_mode = 1;
      r->blk_rem = 0;
      (void)r_prim_i32(r);
      (void)r_prim_i32(r);
      int32_t n = r_prim_i32(r);
      if (n < 0) { ser_throw("java/io/StreamCorruptedException", "bad collection size"); return; }
      jc_hashset_init(obj);
      for (int32_t i = 0; i < n; i++) jc_set_add(obj, read_object(r, 0));
      r_skip_custom_data(r);
      return;
    }
    case BK_LINKEDHASHSET:
      return;
    case BK_BIGINTEGER: {
      int64_t signum = 0;
      int64_t magnitude = 0;
      int32_t have_sign = 0;
      for (int32_t i = 0; i < d->fcount; i++) {
        int64_t val = r_value_desc(r, d->fields[i].desc);
        if (strcmp(d->fields[i].name, "signum") == 0) { signum = val; have_sign = 1; }
        else if (strcmp(d->fields[i].name, "magnitude") == 0) magnitude = val;
      }
      r_skip_custom_data(r);
      if (!have_sign) {
        ser_throw("java/io/StreamCorruptedException", "BigInteger: Signum not present in stream");
        return;
      }
      if (signum < -1 || signum > 1) {
        ser_throw("java/io/StreamCorruptedException", "BigInteger: Invalid signum value");
        return;
      }
      if (signum == 0) {
        jc_bigint_init(obj, str_from_cstr("0"));
      } else if (magnitude != 0) {
        jc_bigint_init_sign_bytes(obj, (int32_t)signum, magnitude);
      } else {
        ser_throw("java/io/StreamCorruptedException", "BigInteger: Magnitude not present in stream");
      }
      return;
    }
    case BK_BIGDECIMAL: {
      int64_t scale = 0;
      int64_t intVal = 0;
      int32_t have_scale = 0;
      for (int32_t i = 0; i < d->fcount; i++) {
        int64_t val = r_value_desc(r, d->fields[i].desc);
        if (strcmp(d->fields[i].name, "scale") == 0) { scale = val; have_scale = 1; }
        else if (strcmp(d->fields[i].name, "intVal") == 0) intVal = val;
      }
      r_skip_custom_data(r);
      (void)have_scale;
      if (intVal == 0) {
        ser_throw("java/io/StreamCorruptedException", "Null or missing intVal in BigDecimal stream");
        return;
      }
      jc_bigdec_init_bigint_scale(obj, intVal, (int32_t)scale);
      return;
    }
    case BK_UUID: {
      for (int32_t i = 0; i < d->fcount; i++) {
        int64_t val = r_value_desc(r, d->fields[i].desc);
        int32_t off = strcmp(d->fields[i].name, "mostSigBits") == 0 ? 8 : 16;
        store_field(obj, off, d->fields[i].desc, val);
      }
      return;
    }
    case BK_PROPERTIES: {
      for (int32_t i = 0; i < d->fcount; i++) {
        (void)r_value_desc(r, d->fields[i].desc);
      }
      return;
    }
    case BK_HASHTABLE: {
      for (int32_t i = 0; i < d->fcount; i++) {
        (void)r_value_desc(r, d->fields[i].desc);
      }
      jc_map_init(obj);
      r->block_mode = 1;
      r->blk_rem = 0;
      (void)r_prim_i32(r);
      int32_t n = r_prim_i32(r);
      if (n < 0) { ser_throw("java/io/StreamCorruptedException", "bad hashtable size"); return; }
      for (int32_t i = 0; i < n; i++) {
        int64_t key = read_object(r, 0);
        int64_t val = read_object(r, 0);
        jc_map_put(obj, key, val);
      }
      r_skip_custom_data(r);
      return;
    }
    case BK_TREEMAP: {
      int64_t cmp = 0;
      for (int32_t i = 0; i < d->fcount; i++) {
        int64_t val = r_value_desc(r, d->fields[i].desc);
        if (strcmp(d->fields[i].name, "comparator") == 0) cmp = val;
      }
      if (cmp != 0) jc_tree_init_cmp(obj, cmp);
      else jc_tree_init(obj);
      r->block_mode = 1;
      r->blk_rem = 0;
      int32_t n = r_prim_i32(r);
      if (n < 0) { ser_throw("java/io/StreamCorruptedException", "bad treemap size"); return; }
      for (int32_t i = 0; i < n; i++) {
        int64_t key = read_object(r, 0);
        int64_t val = read_object(r, 0);
        jc_tree_put(obj, key, val);
      }
      r_skip_custom_data(r);
      return;
    }
    case BK_TREESET: {
      int64_t cmp = read_object(r, 0);
      r->block_mode = 1;
      r->blk_rem = 0;
      int32_t n = r_prim_i32(r);
      if (n < 0) { ser_throw("java/io/StreamCorruptedException", "bad treeset size"); return; }
      if (cmp != 0) jc_treeset_init_cmp(obj, cmp);
      else jc_treeset_init(obj);
      for (int32_t i = 0; i < n; i++) jc_treeset_add(obj, read_object(r, 0));
      r_skip_custom_data(r);
      return;
    }
    case BK_ENUMSET_PROXY: {
      int64_t et = 0, elems = 0;
      for (int32_t i = 0; i < d->fcount; i++) {
        int64_t val = r_value_desc(r, d->fields[i].desc);
        if (strcmp(d->fields[i].name, "elementType") == 0) et = val;
        else if (strcmp(d->fields[i].name, "elements") == 0) elems = val;
      }
      store_field(obj, 8, "L", et);
      store_field(obj, 16, "L", elems);
      return;
    }
    case BK_UNMOD_COLLECTION:
    case BK_UNMOD_SET:
    case BK_UNMOD_LIST:
    case BK_UNMOD_RANDOM_ACCESS_LIST:
    case BK_UNMOD_MAP:
    case BK_UNMOD_SORTED_SET:
    case BK_UNMOD_NAVIGABLE_SET:
    case BK_UNMOD_SORTED_MAP:
    case BK_UNMOD_NAVIGABLE_MAP: {
      int64_t target = 0;
      for (int32_t i = 0; i < d->fcount; i++) {
        int64_t val = r_value_desc(r, d->fields[i].desc);
        if (val != 0) target = val;
      }
      if (target != 0) store_field(obj, 8, "L", target);
      return;
    }
    case BK_SINGLETON_LIST:
    case BK_SINGLETON_SET: {
      for (int32_t i = 0; i < d->fcount; i++) {
        int64_t val = r_value_desc(r, d->fields[i].desc);
        if (strcmp(d->fields[i].name, "element") == 0) store_field(obj, 8, "L", val);
      }
      return;
    }
    case BK_SINGLETON_MAP: {
      for (int32_t i = 0; i < d->fcount; i++) {
        int64_t val = r_value_desc(r, d->fields[i].desc);
        if (strcmp(d->fields[i].name, "k") == 0) store_field(obj, 8, "L", val);
        else if (strcmp(d->fields[i].name, "v") == 0) store_field(obj, 16, "L", val);
      }
      return;
    }
    case BK_COPIES_LIST: {
      for (int32_t i = 0; i < d->fcount; i++) {
        int64_t val = r_value_desc(r, d->fields[i].desc);
        if (strcmp(d->fields[i].name, "n") == 0) store_field(obj, 8, "I", val);
        else if (strcmp(d->fields[i].name, "element") == 0) store_field(obj, 16, "L", val);
      }
      return;
    }
    case BK_EMPTY_LIST:
    case BK_EMPTY_SET:
    case BK_EMPTY_MAP:
    case BK_REVERSE_COMPARATOR:
    case BK_ENUMSET:
      for (int32_t i = 0; i < d->fcount; i++) (void)r_value_desc(r, d->fields[i].desc);
      return;
    default:
      return;
  }
}

static int64_t r_read_object_data(jc_iser *r, int32_t unshared) {
  ser_class_desc *root = r_read_class_desc(r);
  if (root == NULL || root->local == NULL) {
    ser_throw("java/io/InvalidClassException", "invalid class descriptor");
    return 0;
  }
  ser_class_desc *chain[64];
  int32_t n = 0;
  for (ser_class_desc *d = root; d != NULL && n < 64; d = d->super_desc) chain[n++] = d;
  for (int32_t i = 0; i < n / 2; i++) {
    ser_class_desc *tmp = chain[i]; chain[i] = chain[n - 1 - i]; chain[n - 1 - i] = tmp;
  }
  jc_class *most = root->local;
  if (strcmp(most->name, "java/lang/String") == 0 ||
      strcmp(most->name, "java/lang/Class") == 0) {
    ser_throw("java/io/InvalidClassException", "invalid class descriptor");
    return 0;
  }
  int64_t obj = 0;
  if (root->flags & SC_EXTERNALIZABLE) {
    if (!jc_reflect_new_instance_noarg(most, &obj)) {
      ser_throw("java/io/InvalidClassException", "no valid constructor");
      return 0;
    }
  } else {
    obj = (int64_t)(intptr_t)jc_alloc(most);
    jc_class *c = most;
    while (c != NULL && class_is_serializable_stream(c)) c = c->super;
    if (c != NULL && strcmp(c->name, "java/lang/Object") != 0) {
      /* Runtime-defined Dictionary has no emitted constructor metadata or
       * instance fields; Hashtable/Properties inherit their state from it. */
      if (!jc_reflect_call_ctor_noarg_on(c, obj) &&
          strcmp(c->name, "java/util/Dictionary") != 0) {
        ser_throw("java/io/InvalidClassException", "no valid constructor");
        return 0;
      }
    }
  }
  int32_t h = unshared ? r_handle_add(r, RH_UNSHARED, 0, NULL)
                       : r_handle_add(r, RH_OBJ, obj, NULL);
  jc_read_ctx ctx;
  ctx.obj = obj;
  ctx.chain = chain;
  ctx.count = n;
  ctx.cur_index = 0;
  ctx.prev = r->ctx;
  r->ctx = &ctx;
  for (int32_t i = 0; i < n; i++) {
    ser_class_desc *d = chain[i];
    ctx.cur_index = i;
    int bkind = builtin_kind_of_name(d->name ? d->name : "");
    if (bkind != BK_NONE) {
      r->block_mode = 0;
      r_builtin_data(r, obj, d);
      continue;
    }
    if (d->flags & SC_EXTERNALIZABLE) {
      int blocked = (d->flags & SC_BLOCK_DATA) != 0;
      if (blocked) { r->block_mode = 1; r->blk_rem = 0; }
      else r->block_mode = 0;
      jc_reflect_call_void1_on(d->local, obj, "readExternal", "(Ljava/io/ObjectInput;)V", r->self);
      if (blocked) r_skip_custom_data(r);
      else r->block_mode = 0;
      continue;
    }
    int has_read = jc_reflect_has_method(d->local, "readObject",
                                          "(Ljava/io/ObjectInputStream;)V", 0);
    if ((d->flags & SC_SERIALIZABLE) && has_read) {
      r->block_mode = 1;
      r->blk_rem = 0;
      jc_reflect_call_void1_on(d->local, obj, "readObject",
                               "(Ljava/io/ObjectInputStream;)V", r->self);
      if (d->flags & SC_WRITE_METHOD) r_skip_custom_data(r);
      else r->block_mode = 0;
    } else {
      r->block_mode = 0;
      r_read_default_fields(r, obj, d);
      if (d->flags & SC_WRITE_METHOD) r_skip_custom_data(r);
    }
  }
  r->ctx = ctx.prev;
  if (strcmp(most->name, "java/util/EnumSet$SerializationProxy") == 0) {
    int64_t kc = *(int64_t *)((char *)(intptr_t)obj + 8);
    int64_t elems = *(int64_t *)((char *)(intptr_t)obj + 16);
    if (kc == 0) {
      ser_throw("java/io/InvalidObjectException", "enum type missing");
      return 0;
    }
    int64_t es = jc_enumset_noneOf(kc);
    if (elems != 0) {
      jc_array *a = (jc_array *)(intptr_t)elems;
      int64_t *slots = (int64_t *)a->data;
      for (int32_t i = 0; i < a->length; i++) jc_set_add(es, slots[i]);
    }
    obj = es;
    if (!unshared) r_handle_set_obj(r, h, obj);
  } else if (strcmp(most->name, "java/util/Collections$SingletonList") == 0) {
    int64_t elem = *(int64_t *)((char *)(intptr_t)obj + 8);
    int64_t l = jc_collections_empty_list();
    jc_list_add(l, elem);
    obj = jc_collections_unmodifiable_list(l);
    if (!unshared) r_handle_set_obj(r, h, obj);
  } else if (strcmp(most->name, "java/util/Collections$SingletonSet") == 0) {
    int64_t elem = *(int64_t *)((char *)(intptr_t)obj + 8);
    obj = jc_collections_singleton_set(elem);
    if (!unshared) r_handle_set_obj(r, h, obj);
  } else if (strcmp(most->name, "java/util/Collections$SingletonMap") == 0) {
    int64_t k = *(int64_t *)((char *)(intptr_t)obj + 8);
    int64_t v = *(int64_t *)((char *)(intptr_t)obj + 16);
    obj = jc_collections_singleton_map(k, v);
    if (!unshared) r_handle_set_obj(r, h, obj);
  } else if (strcmp(most->name, "java/util/Collections$CopiesList") == 0) {
    int64_t cnt = *(int64_t *)((char *)(intptr_t)obj + 8);
    int64_t elem = *(int64_t *)((char *)(intptr_t)obj + 16);
    obj = jc_collections_nCopies((int32_t)cnt, elem);
    if (!unshared) r_handle_set_obj(r, h, obj);
  } else if (strcmp(most->name, "java/util/Collections$EmptyList") == 0) {
    obj = jc_collections_empty_list();
    if (!unshared) r_handle_set_obj(r, h, obj);
  } else if (strcmp(most->name, "java/util/Collections$EmptySet") == 0) {
    obj = jc_collections_empty_set();
    if (!unshared) r_handle_set_obj(r, h, obj);
  } else if (strcmp(most->name, "java/util/Collections$EmptyMap") == 0) {
    obj = jc_collections_empty_map();
    if (!unshared) r_handle_set_obj(r, h, obj);
  }
  {
    jc_class *local_chain[64];
    int32_t ln = 0;
    for (jc_class *lc = most; lc != NULL && ln < 64; lc = lc->super) {
      if (!class_is_serializable_stream(lc)) break;
      local_chain[ln++] = lc;
    }
    for (int32_t li = ln - 1; li >= 0; li--) {
      jc_class *lc = local_chain[li];
      int present = 0;
      for (int32_t si = 0; si < n; si++) {
        if (chain[si]->name != NULL && strcmp(chain[si]->name, lc->name) == 0) {
          present = 1;
          break;
        }
      }
      if (!present && jc_reflect_has_method(lc, "readObjectNoData", "()V", 0)) {
        jc_reflect_call_void0(lc, obj, "readObjectNoData", "()V");
      }
    }
  }
  int64_t resolved = obj;
  int64_t rv = 0;
  if (jc_reflect_call_obj0(most, obj, "readResolve", "()Ljava/lang/Object;", &rv)) {
    resolved = rv;
    if (!unshared) r_handle_set_obj(r, h, resolved);
    if (resolved != obj && resolved != 0) {
      if (jc_is_class_object(resolved)) {
        r_filter_check(r, (jc_class *)(intptr_t)resolved, -1);
      } else {
        jc_class *rk = jc_class_of(resolved);
        if (rk != NULL && rk->kind == JC_KIND_ARRAY)
          r_filter_check(r, rk, ((jc_array *)(intptr_t)resolved)->length);
        else
          r_filter_check(r, rk, -1);
      }
    }
  }
  return resolved;
}

static int64_t read_object(jc_iser *r, int32_t unshared) {
  if (r->closed) ser_throw_io("stream closed");
  int32_t old_mode = r->block_mode;
  if (old_mode) {
    if (r->blk_rem > 0) {
      ser_throw("java/io/OptionalDataException", "optional data");
      return 0;
    }
    r->block_mode = 0;
  }
  r->depth++;
  r->total_refs++;
  int64_t obj = 0;
  int32_t do_resolve = 0;
  for (;;) {
    int p = r_peek_raw(r);
    if (p == TC_RESET) {
      r_raw_u8(r);
      r_handle_clear(r);
      continue;
    }
    break;
  }
  uint8_t tag = r_raw_u8(r);
  switch (tag) {
    case TC_NULL:
      obj = 0;
      break;
    case TC_REFERENCE: {
      if (unshared) {
        ser_throw("java/io/InvalidObjectException", "cannot read back reference as unshared");
        return 0;
      }
      int32_t wire = r_raw_i32(r);
      int32_t idx = wire - BASE_WIRE_HANDLE;
      r_handle *h = r_handle_at(r, idx);
      if (h == NULL) return 0;
      if (h->kind == RH_UNSHARED) {
        ser_throw("java/io/InvalidObjectException", "cannot read back reference to unshared object");
        return 0;
      }
      if (h->kind != RH_OBJ) {
        ser_throw("java/io/StreamCorruptedException", "invalid object reference");
        return 0;
      }
      r_filter_check(r, NULL, -1);
      obj = h->obj;
      break;
    }
    case TC_STRING:
    case TC_LONGSTRING:
      obj = r_read_string_body(r, tag, unshared);
      do_resolve = 1;
      break;
    case TC_ARRAY:
      obj = r_read_array_obj(r, unshared);
      do_resolve = 1;
      break;
    case TC_OBJECT:
      obj = r_read_object_data(r, unshared);
      do_resolve = 1;
      break;
    case TC_ENUM:
      obj = r_read_enum_obj(r, unshared);
      do_resolve = 1;
      break;
    case TC_CLASS: {
      ser_class_desc *d = r_read_class_desc(r);
      if (d == NULL || d->local == NULL) {
        ser_throw("java/io/ClassNotFoundException", "null class");
        return 0;
      }
      int64_t cl = (int64_t)(intptr_t)d->local;
      if (unshared) r_handle_add(r, RH_UNSHARED, 0, NULL);
      else r_handle_add(r, RH_OBJ, cl, NULL);
      obj = cl;
      break;
    }
    case TC_CLASSDESC:
    case TC_PROXYCLASSDESC:
      ser_throw("java/io/StreamCorruptedException", "class descriptor is not an object");
      return 0;
    case TC_BLOCKDATA:
    case TC_BLOCKDATALONG:
      if (old_mode) ser_throw("java/io/OptionalDataException", "optional data");
      else ser_throw("java/io/StreamCorruptedException", "unexpected block data");
      return 0;
    case TC_ENDBLOCKDATA:
      if (old_mode) ser_throw("java/io/OptionalDataException", "optional data");
      else ser_throw("java/io/StreamCorruptedException", "unexpected end of block data");
      return 0;
    case TC_EXCEPTION: {
      r_handle_clear(r);
      int64_t ex = read_object(r, 0);
      (void)ex;
      ser_throw("java/io/WriteAbortedException", "writing aborted");
      return 0;
    }
    default: {
      char msg[64];
      snprintf(msg, sizeof msg, "unknown token %u", tag);
      ser_throw("java/io/StreamCorruptedException", msg);
      return 0;
    }
  }
  if (do_resolve) obj = resolve_object(r, obj);
  r->block_mode = old_mode;
  r->depth--;
  return obj;
}

void jc_ser_read_init_null(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_iser *r = (jc_iser *)GC_MALLOC(sizeof(jc_iser));
  memset(r, 0, sizeof *r);
  r->self = o;
  r->peeked = -1;
  *(jc_iser **)((char *)(intptr_t)o + 8) = r;
}

void jc_ser_read_init(int64_t o, int64_t in) {
  if (in == 0) jc_throw_null();
  jc_ser_read_init_null(o);
  jc_iser *r = *(jc_iser **)((char *)(intptr_t)o + 8);
  r->in = in;
  r->block_mode = 0;
  uint32_t magic = r_raw_u16(r);
  uint32_t version = r_raw_u16(r);
  if (magic != STREAM_MAGIC || version != STREAM_VERSION) {
    ser_throw("java/io/StreamCorruptedException", "invalid stream header");
  }
  r->block_mode = 1;
  r->blk_rem = 0;
  r->filter = g_ser_global_filter;
  g_ser_stream_seen = 1;
}

int64_t jc_ser_read_object(int64_t o) {
  jc_iser *r = iser_of(o);
  return read_object(r, 0);
}

int64_t jc_ser_read_unshared(int64_t o) {
  jc_iser *r = iser_of(o);
  return read_object(r, 1);
}

void jc_ser_read_default(int64_t o) {
  jc_iser *r = iser_of(o);
  if (r->ctx == NULL || r->ctx->cur_index < 0 || r->ctx->cur_index >= r->ctx->count) {
    ser_throw("java/io/NotActiveException", "not in call to readObject");
    return;
  }
  int32_t old = r->block_mode;
  r->block_mode = 0;
  r_read_default_fields(r, r->ctx->obj, r->ctx->chain[r->ctx->cur_index]);
  r->block_mode = 1;
  (void)old;
}

static ser_getfield *getfield_of(int64_t o) {
  if (o == 0) jc_throw_null();
  ser_getfield *gf = *(ser_getfield **)((char *)(intptr_t)o + 8);
  if (gf == NULL) jc_throw_null();
  return gf;
}

static int32_t getfield_local_has(ser_getfield *gf, const char *name) {
  if (gf->local == NULL) return 0;
  const jc_serial_class *si = ser_info(gf->local);
  if (si != NULL) {
    for (int32_t i = 0; i < si->fcount; i++) {
      if (strcmp(si->fields[i].name, name) == 0) return 1;
    }
  }
  return 0;
}

int64_t jc_ser_read_readFields(int64_t o) {
  jc_iser *r = iser_of(o);
  if (r->ctx == NULL || r->ctx->cur_index < 0 || r->ctx->cur_index >= r->ctx->count) {
    ser_throw("java/io/NotActiveException", "not in call to readObject");
    return 0;
  }
  ser_class_desc *d = r->ctx->chain[r->ctx->cur_index];
  jc_class *gk = jc_class_for_name("java/io/ObjectInputStream$GetField");
  if (gk == NULL) {
    ser_throw_io("GetField unavailable");
    return 0;
  }
  jc_object *go = (jc_object *)jc_alloc(gk);
  ser_getfield *gf = (ser_getfield *)GC_MALLOC(sizeof(ser_getfield));
  memset(gf, 0, sizeof *gf);
  gf->desc = d;
  gf->local = d->local;
  gf->osc = r_new_osc_from_desc(d);
  gf->count = d->fcount;
  gf->vals = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)(gf->count > 0 ? gf->count : 1));
  gf->present = (uint8_t *)GC_MALLOC((size_t)(gf->count > 0 ? gf->count : 1));
  memset(gf->vals, 0, sizeof(int64_t) * (size_t)(gf->count > 0 ? gf->count : 1));
  memset(gf->present, 0, (size_t)(gf->count > 0 ? gf->count : 1));
  r->block_mode = 0;
  for (int32_t i = 0; i < gf->count; i++) {
    gf->vals[i] = r_value_desc(r, d->fields[i].desc);
    gf->present[i] = 1;
  }
  r->block_mode = 1;
  *(ser_getfield **)((char *)go + 8) = gf;
  return (int64_t)(intptr_t)go;
}

int32_t jc_ser_getfield_defaulted(int64_t o, int64_t name) {
  ser_getfield *gf = getfield_of(o);
  if (name == 0) jc_throw_null();
  const char *n = utf8_dup_cstr(name);
  for (int32_t i = 0; i < gf->count; i++) {
    if (strcmp(gf->desc->fields[i].name, n) == 0) return 0;
  }
  if (getfield_local_has(gf, n)) return 1;
  char msg[256];
  snprintf(msg, sizeof msg, "no such field %s", n);
  ser_throw("java/lang/IllegalArgumentException", msg);
  return 0;
}

int64_t jc_ser_getfield_getObjectStreamClass(int64_t o) {
  return getfield_of(o)->osc;
}

static int64_t getfield_get(int64_t o, int64_t name, char want, int64_t def) {
  ser_getfield *gf = getfield_of(o);
  if (name == 0) jc_throw_null();
  const char *n = utf8_dup_cstr(name);
  for (int32_t i = 0; i < gf->count; i++) {
    if (strcmp(gf->desc->fields[i].name, n) != 0) continue;
    char ft = gf->desc->fields[i].desc && gf->desc->fields[i].desc[0]
                  ? gf->desc->fields[i].desc[0] : 'L';
    int32_t ok;
    if (want == 'L') ok = (ft == 'L' || ft == '[');
    else ok = (ft == want);
    if (!ok) {
      char msg[256];
      snprintf(msg, sizeof msg, "no such field %s with type %c", n, want == 'L' ? 'L' : want);
      ser_throw("java/lang/IllegalArgumentException", msg);
      return 0;
    }
    return gf->vals[i];
  }
  if (getfield_local_has(gf, n)) return def;
  char msg[256];
  snprintf(msg, sizeof msg, "no such field %s", n);
  ser_throw("java/lang/IllegalArgumentException", msg);
  return 0;
}

int32_t jc_ser_getfield_get_bool(int64_t o, int64_t n, int32_t d) {
  return (int32_t)(getfield_get(o, n, 'Z', d) != 0);
}
int32_t jc_ser_getfield_get_byte(int64_t o, int64_t n, int32_t d) {
  return (int32_t)(int8_t)getfield_get(o, n, 'B', (int8_t)d);
}
int32_t jc_ser_getfield_get_char(int64_t o, int64_t n, int32_t d) {
  return (int32_t)(uint16_t)getfield_get(o, n, 'C', (uint16_t)d);
}
int32_t jc_ser_getfield_get_short(int64_t o, int64_t n, int32_t d) {
  return (int32_t)(int16_t)getfield_get(o, n, 'S', (int16_t)d);
}
int32_t jc_ser_getfield_get_int(int64_t o, int64_t n, int32_t d) {
  return (int32_t)getfield_get(o, n, 'I', d);
}
int64_t jc_ser_getfield_get_long(int64_t o, int64_t n, int64_t d) {
  return getfield_get(o, n, 'J', d);
}
int64_t jc_ser_getfield_get_float(int64_t o, int64_t n, int64_t d) {
  return getfield_get(o, n, 'F', d);
}
int64_t jc_ser_getfield_get_double(int64_t o, int64_t n, int64_t d) {
  return getfield_get(o, n, 'D', d);
}
int64_t jc_ser_getfield_get_obj(int64_t o, int64_t n, int64_t d) {
  return getfield_get(o, n, 'L', d);
}

/* Public primitive reads. */
int32_t jc_ser_read_boolean(int64_t o) { return r_prim_u8(iser_of(o)) != 0; }
int32_t jc_ser_read_byte(int64_t o) { return (int8_t)r_prim_u8(iser_of(o)); }
int32_t jc_ser_read_unsigned_byte(int64_t o) { return (int32_t)r_prim_u8(iser_of(o)); }
int32_t jc_ser_read_short(int64_t o) { return (int16_t)r_prim_u16(iser_of(o)); }
int32_t jc_ser_read_unsigned_short(int64_t o) { return (int32_t)r_prim_u16(iser_of(o)); }
int32_t jc_ser_read_char(int64_t o) { return (int32_t)r_prim_u16(iser_of(o)); }
int32_t jc_ser_read_int(int64_t o) { return r_prim_i32(iser_of(o)); }
int64_t jc_ser_read_long(int64_t o) { return r_prim_i64(iser_of(o)); }
int64_t jc_ser_read_float(int64_t o) { return (int64_t)(uint32_t)r_prim_i32(iser_of(o)); }
int64_t jc_ser_read_double(int64_t o) { return r_prim_i64(iser_of(o)); }

int64_t jc_ser_read_utf(int64_t o) {
  jc_iser *r = iser_of(o);
  int32_t n = (int32_t)r_prim_u16(r);
  uint8_t *buf = (uint8_t *)GC_MALLOC((size_t)n + 1);
  r_prim_bytes(r, buf, n);
  buf[n] = 0;
  return r_mutf8_to_jstring(buf, n);
}

void jc_ser_read_fully_range(int64_t o, int64_t arr, int32_t off, int32_t len) {
  jc_iser *r = iser_of(o);
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  if (off < 0 || len < 0 || off + len > a->length) jc_throw_aioobe();
  r_prim_bytes(r, (uint8_t *)a->data + off, len);
}

void jc_ser_read_fully(int64_t o, int64_t arr) {
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  jc_ser_read_fully_range(o, arr, 0, a->length);
}

int32_t jc_ser_read_skip(int64_t o, int32_t n) {
  jc_iser *r = iser_of(o);
  if (n <= 0) return 0;
  int32_t skipped = 0;
  while (skipped < n) {
    if (!r->block_mode) {
      r_raw_u8(r);
      skipped++;
      continue;
    }
    if (!r_prim_ensure(r)) break;
    int32_t take = n - skipped < r->blk_rem ? n - skipped : r->blk_rem;
    r_skip_raw(r, take);
    r->blk_rem -= take;
    skipped += take;
  }
  return skipped;
}

int32_t jc_ser_read_available(int64_t o) {
  jc_iser *r = iser_of(o);
  int32_t n = r->len - r->pos + (r->peeked >= 0 ? 1 : 0);
  if (r->block_mode) n += r->blk_rem;
  if (r->in != 0) n += jc_is_available(r->in);
  return n;
}

void jc_ser_read_close(int64_t o) {
  if (o == 0) return;
  jc_iser *r = *(jc_iser **)((char *)(intptr_t)o + 8);
  if (r == NULL || r->closed) return;
  if (r->in != 0) jc_is_close_virtual(r->in);
  r->closed = 1;
}

int32_t jc_ser_read_replace_enable(int64_t o, int32_t enable) {
  jc_iser *r = iser_of(o);
  int32_t old = r->replace_enabled;
  r->replace_enabled = enable != 0;
  return old;
}

/* --------------------------------------------------- deserialization filters */

typedef struct ser_filter_rule {
  int32_t negate;
  int32_t kind; /* 0 exact, 1 prefix, 2 package, 3 package prefix */
  char *pat;
} ser_filter_rule;

typedef struct ser_filter_impl {
  char *pattern;
  int64_t max_depth;
  int64_t max_refs;
  int64_t max_bytes;
  int64_t max_array;
  ser_filter_rule *rules;
  int32_t nrules;
  int32_t rcap;
} ser_filter_impl;


static int ser_parse_long_value(const char *s, int64_t *out) {
  if (s == NULL || *s == '\0') return 0;
  char *end = NULL;
  long long v = strtoll(s, &end, 10);
  if (end == s || (*end != '\0' && *end != ';') || v < 0) return 0;
  *out = (int64_t)v;
  return 1;
}

static int64_t jc_ser_filter_create_impl(const char *pattern) {
  ser_filter_impl *f = (ser_filter_impl *)GC_MALLOC(sizeof(ser_filter_impl));
  f->max_depth = 0x7FFFFFFFFFFFFFFFLL;
  f->max_refs = 0x7FFFFFFFFFFFFFFFLL;
  f->max_bytes = 0x7FFFFFFFFFFFFFFFLL;
  f->max_array = 0x7FFFFFFFFFFFFFFFLL;
  f->pattern = (char *)GC_MALLOC(strlen(pattern) + 1);
  strcpy(f->pattern, pattern);
  int has_limits = 0;
  const char *p = pattern;
  while (*p) {
    const char *semi = strchr(p, ';');
    size_t len = semi ? (size_t)(semi - p) : strlen(p);
    if (len > 0) {
      char *seg = (char *)GC_MALLOC(len + 1);
      memcpy(seg, p, len);
      seg[len] = '\0';
      char *eq = strchr(seg, '=');
      if (eq != NULL) {
        int ok = 0;
        if (strncmp(seg, "maxdepth=", 9) == 0) ok = ser_parse_long_value(eq + 1, &f->max_depth);
        else if (strncmp(seg, "maxarray=", 9) == 0) ok = ser_parse_long_value(eq + 1, &f->max_array);
        else if (strncmp(seg, "maxrefs=", 8) == 0) ok = ser_parse_long_value(eq + 1, &f->max_refs);
        else if (strncmp(seg, "maxbytes=", 9) == 0) ok = ser_parse_long_value(eq + 1, &f->max_bytes);
        else {
          ser_throw("java/lang/IllegalArgumentException", "unknown limit");
          return 0;
        }
        if (!ok) {
          ser_throw("java/lang/IllegalArgumentException", "invalid limit value");
          return 0;
        }
        has_limits = 1;
      } else {
        int32_t negate = 0;
        char *q = seg;
        if (*q == '!') { negate = 1; q++; }
        char *slash = strchr(q, '/');
        if (slash != NULL) q = slash + 1;
        if (*q == '\0') {
          ser_throw("java/lang/IllegalArgumentException", "class or package missing");
          return 0;
        }
        size_t qlen = strlen(q);
        ser_filter_rule rule;
        memset(&rule, 0, sizeof rule);
        rule.negate = negate;
        if (qlen >= 2 && q[qlen - 1] == '*' && q[qlen - 2] == '.') {
          rule.kind = 2;
          qlen -= 2;
        } else if (qlen >= 3 && q[qlen - 1] == '*' && q[qlen - 2] == '*' && q[qlen - 3] == '.') {
          rule.kind = 3;
          qlen -= 2;
        } else if (qlen >= 1 && q[qlen - 1] == '*') {
          rule.kind = 1;
          qlen -= 1;
        } else {
          rule.kind = 0;
        }
        rule.pat = (char *)GC_MALLOC(qlen + 1);
        memcpy(rule.pat, q, qlen);
        rule.pat[qlen] = '\0';
        if (f->nrules == f->rcap) {
          int32_t cap = f->rcap ? f->rcap * 2 : 8;
          ser_filter_rule *nr = (ser_filter_rule *)GC_MALLOC(sizeof(ser_filter_rule) * (size_t)cap);
          if (f->nrules > 0) memcpy(nr, f->rules, sizeof(ser_filter_rule) * (size_t)f->nrules);
          f->rules = nr;
          f->rcap = cap;
        }
        f->rules[f->nrules++] = rule;
      }
    }
    if (!semi) break;
    p = semi + 1;
  }
  if (f->nrules == 0 && !has_limits) return 0;
  jc_class *fk = jc_class_for_name("jc/SerFilterImpl");
  if (fk == NULL) {
    ser_throw("java/io/IOException", "filter implementation unavailable");
    return 0;
  }
  jc_object *o = (jc_object *)jc_alloc(fk);
  *(ser_filter_impl **)((char *)o + 8) = f;
  return (int64_t)(intptr_t)o;
}

static int ser_pattern_matches(const ser_filter_rule *rule, const char *name) {
  if (rule->kind == 0) return strcmp(name, rule->pat) == 0;
  if (rule->kind == 1) return strncmp(name, rule->pat, strlen(rule->pat)) == 0;
  if (rule->kind == 2) {
    const char *dot = strrchr(name, '.');
    if (dot == NULL) return rule->pat[0] == '\0';
    size_t plen = (size_t)(dot - name);
    return strlen(rule->pat) == plen && strncmp(name, rule->pat, plen) == 0;
  }
  return strncmp(name, rule->pat, strlen(rule->pat)) == 0;
}

static int32_t ser_pattern_check(int64_t filterObj, jc_class *clazz, int32_t arrayLength,
                                 int64_t depth, int64_t refs, int64_t bytes) {
  jc_object *o = (jc_object *)(intptr_t)filterObj;
  ser_filter_impl *f = *(ser_filter_impl **)((char *)o + 8);
  if (f == NULL) return 0;
  if (depth < 0 || refs < 0 || bytes < 0 ||
      depth > f->max_depth || refs > f->max_refs || bytes > f->max_bytes)
    return 2;
  if (clazz == NULL) return 0;
  jc_class *c = clazz;
  if (jc_class_isArray(c)) {
    if (arrayLength >= 0 && (int64_t)arrayLength > f->max_array) return 2;
    while (c != NULL && jc_class_isArray(c)) {
      c = (jc_class *)(intptr_t)jc_class_getComponentType((int64_t)(intptr_t)c);
    }
  }
  if (c == NULL || jc_class_isPrimitive((int64_t)(intptr_t)c)) return 0;
  int64_t js = jc_class_getName(c);
  const char *name = utf8_dup_cstr(js);
  for (int32_t i = 0; i < f->nrules; i++) {
    if (ser_pattern_matches(&f->rules[i], name)) {
      return f->rules[i].negate ? 2 : 1;
    }
  }
  return 0;
}

static int32_t ser_call_filter(int64_t filter, jc_class *clazz, int32_t arrayLength,
                               int64_t depth, int64_t refs, int64_t bytes) {
  if (filter == 0) return 0;
  jc_class *fk = jc_class_of(filter);
  if (fk != NULL && strcmp(fk->name, "jc/SerFilterImpl") == 0) {
    return ser_pattern_check(filter, clazz, arrayLength, depth, refs, bytes);
  }
  jc_class *iface = jc_class_for_name("java/io/ObjectInputFilter");
  if (iface == NULL || fk == NULL) return 0;
  void *fn = jc_itab_lookup_opt(fk, iface, "checkInput",
                                "(Ljava/io/ObjectInputFilter$FilterInfo;)Ljava/io/ObjectInputFilter$Status;");
  if (fn == NULL) return 0;
  jc_class *ik = jc_class_for_name("jc/SerFilterInfo");
  if (ik == NULL) return 0;
  jc_object *info = (jc_object *)jc_alloc(ik);
  *(int64_t *)((char *)info + 8) = (int64_t)(intptr_t)clazz;
  *(int64_t *)((char *)info + 16) = arrayLength;
  *(int64_t *)((char *)info + 24) = depth;
  *(int64_t *)((char *)info + 32) = refs;
  *(int64_t *)((char *)info + 40) = bytes;
  int64_t status = ((int64_t (*)(int64_t, int64_t))fn)(filter, (int64_t)(intptr_t)info);
  if (status == 0) return 0;
  return jc_enum_ordinal(status);
}

static void r_filter_check(jc_iser *r, jc_class *clazz, int32_t array_length) {
  if (r->filter == 0) return;
  int32_t status = ser_call_filter(r->filter, clazz, array_length,
                                   r->depth, r->total_refs, r->bytes_read);
  if (status == 2) {
    ser_throw("java/io/InvalidClassException", "filter status: REJECTED");
  }
}

void jc_ser_read_set_filter(int64_t o, int64_t filter) {
  jc_iser *r = iser_of(o);
  if (r->total_refs > 0) {
    ser_throw("java/lang/IllegalStateException",
              "filter can not be set after an object has been read");
    return;
  }
  if (r->stream_filter_set) {
    ser_throw("java/lang/IllegalStateException",
              "filter can not be set more than once");
    return;
  }
  if (filter == 0 && r->filter != 0) {
    ser_throw("java/lang/IllegalStateException",
              "filter can not be replaced with null filter");
    return;
  }
  r->stream_filter_set = 1;
  r->filter = filter;
}

int64_t jc_ser_read_get_filter(int64_t o) { return iser_of(o)->filter; }

int64_t jc_ser_filter_get_global(void) { return g_ser_global_filter; }

void jc_ser_filter_set_global(int64_t filter) {
  if (filter == 0) jc_throw_null();
  if (g_ser_global_filter != 0) {
    ser_throw("java/lang/IllegalStateException", "Serial filter can only be set once");
    return;
  }
  g_ser_global_filter = filter;
}

int64_t jc_ser_filter_create(int64_t s) {
  if (s == 0) jc_throw_null();
  const char *pattern = (const char *)utf8_dup_cstr(s);
  return jc_ser_filter_create_impl(pattern);
}

/* FilterInfo implementation methods (runtime-created jc/SerFilterInfo). */
int64_t jc_ser_filter_info_serialClass(int64_t o) { return *(int64_t *)((char *)(intptr_t)o + 8); }
int64_t jc_ser_filter_info_arrayLength(int64_t o) { return *(int64_t *)((char *)(intptr_t)o + 16); }
int64_t jc_ser_filter_info_depth(int64_t o) { return *(int64_t *)((char *)(intptr_t)o + 24); }
int64_t jc_ser_filter_info_references(int64_t o) { return *(int64_t *)((char *)(intptr_t)o + 32); }
int64_t jc_ser_filter_info_streamBytes(int64_t o) { return *(int64_t *)((char *)(intptr_t)o + 40); }

int64_t jc_ser_filter_impl_checkInput(int64_t f, int64_t info) {
  if (info == 0) jc_throw_null();
  int64_t cl = *(int64_t *)((char *)(intptr_t)info + 8);
  int64_t al = *(int64_t *)((char *)(intptr_t)info + 16);
  int64_t depth = *(int64_t *)((char *)(intptr_t)info + 24);
  int64_t refs = *(int64_t *)((char *)(intptr_t)info + 32);
  int64_t bytes = *(int64_t *)((char *)(intptr_t)info + 40);
  int32_t st = ser_pattern_check(f, (jc_class *)(intptr_t)cl, (int32_t)al, depth, refs, bytes);
  return jc_ser_filter_status(st);
}

/* ObjectInputFilter$Status enum helpers. */
static int64_t g_ser_status_const[3];
static const char *ser_status_names[3] = {"UNDECIDED", "ALLOWED", "REJECTED"};

int64_t jc_ser_filter_status(int32_t idx) {
  if (idx < 0 || idx > 2) idx = 0;
  if (g_ser_status_const[idx] == 0) {
    jc_class *k = jc_class_for_name("java/io/ObjectInputFilter$Status");
    jc_object *o = (jc_object *)jc_alloc(k);
    jc_enum_init((int64_t)(intptr_t)o,
                 jc_string_from_utf8(ser_status_names[idx], (int32_t)strlen(ser_status_names[idx])),
                 idx);
    g_ser_status_const[idx] = (int64_t)(intptr_t)o;
  }
  return g_ser_status_const[idx];
}

int64_t jc_ser_filter_status_values(void) {
  jc_class *ak = jc_class_for_name("[Ljava/io/ObjectInputFilter$Status;");
  if (ak == NULL) ak = jc_intern_array_class("[Ljava/io/ObjectInputFilter$Status;");
  jc_array *a = (jc_array *)jc_newarray(ak, 3, 8);
  for (int i = 0; i < 3; i++)
    jc_arr_store(a, i, jc_ser_filter_status(i), JC_EL_REF);
  return (int64_t)(intptr_t)a;
}

int64_t jc_ser_filter_status_valueOf(int64_t s) {
  if (s == 0) jc_throw_null();
  const char *given = (const char *)utf8_dup_cstr(s);
  for (int i = 0; i < 3; i++) {
    if (strcmp(given, ser_status_names[i]) == 0) return jc_ser_filter_status(i);
  }
  char msg[128];
  snprintf(msg, sizeof msg, "No enum constant java.io.ObjectInputFilter.Status.%s", given);
  ser_throw("java/lang/IllegalArgumentException", msg);
  return 0;
}

/* ------------------------------------------------------ ObjectStreamClass */

static jc_osc *osc_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_osc *d = *(jc_osc **)((char *)(intptr_t)o + 8);
  if (d == NULL) jc_throw_null();
  return d;
}

static jc_osf *osf_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_osf *f = *(jc_osf **)((char *)(intptr_t)o + 8);
  if (f == NULL) jc_throw_null();
  return f;
}

static int64_t new_osf_object(jc_osf *f) {
  jc_class *k = jc_class_for_name("java/io/ObjectStreamField");
  jc_object *o = (jc_object *)jc_alloc(k);
  *(jc_osf **)((char *)o + 8) = f;
  return (int64_t)(intptr_t)o;
}

static const char *desc_of_class(jc_class *k) {
  const char *n = k->name;
  if (strcmp(n, "int") == 0) return "I";
  if (strcmp(n, "long") == 0) return "J";
  if (strcmp(n, "short") == 0) return "S";
  if (strcmp(n, "byte") == 0) return "B";
  if (strcmp(n, "char") == 0) return "C";
  if (strcmp(n, "boolean") == 0) return "Z";
  if (strcmp(n, "float") == 0) return "F";
  if (strcmp(n, "double") == 0) return "D";
  if (n[0] == '[') return n;
  char *out = (char *)GC_MALLOC(strlen(n) + 3);
  out[0] = 'L';
  strcpy(out + 1, n);
  strcat(out, ";");
  return out;
}

int64_t jc_ser_class_lookup(int64_t cls, int32_t all) {
  if (cls == 0) jc_throw_null();
  jc_class *k = (jc_class *)(intptr_t)cls;
  int serializable = class_is_serializable(k);
  if (!all && !serializable) return 0;
  jc_osc *d = (jc_osc *)GC_MALLOC(sizeof(jc_osc));
  memset(d, 0, sizeof *d);
  d->cls = k;
  d->name = dotted_name(k->name);
  d->serializable = serializable;
  d->suid = serializable ? serial_uid_of(k) : 0;
  const jc_serial_class *si = ser_info(k);
  const jc_serial_field *bfields = NULL;
  int32_t bcount = 0;
  int bkind = builtin_kind_of_name(k->name);
  if (si == NULL && bkind != BK_NONE) bcount = builtin_kind_fields(bkind, &bfields);
  int32_t count = 0;
  if (serializable && !class_is_enum(k) && !class_is_externalizable(k)) {
    if (si != NULL) {
      bfields = si->fields;
      count = si->fcount;
    } else if (bfields != NULL) {
      count = bcount;
    }
  }
  d->fieldCount = count;
  if (count > 0) {
    d->fields = (jc_osf *)GC_MALLOC(sizeof(jc_osf) * (size_t)count);
    int32_t off = 0;
    for (int32_t i = 0; i < count; i++) {
      d->fields[i].name = bfields[i].name;
      d->fields[i].desc = bfields[i].desc;
      d->fields[i].offset = off;
      d->fields[i].unshared = 0;
      char t = bfields[i].desc[0];
      if (t == 'Z' || t == 'B') off += 1;
      else if (t == 'C' || t == 'S') off += 2;
      else if (t == 'I' || t == 'F') off += 4;
      else if (t == 'J' || t == 'D') off += 8;
      else off += 4;
    }
  }
  jc_class *ok = jc_class_for_name("java/io/ObjectStreamClass");
  jc_object *o = (jc_object *)jc_alloc(ok);
  *(jc_osc **)((char *)o + 8) = d;
  return (int64_t)(intptr_t)o;
}

int64_t jc_ser_class_getName(int64_t o) { return str_from_cstr(osc_of(o)->name); }
int64_t jc_ser_class_getSerialVersionUID(int64_t o) { return osc_of(o)->suid; }
int64_t jc_ser_class_forClass(int64_t o) { return (int64_t)(intptr_t)osc_of(o)->cls; }

int64_t jc_ser_class_getFields(int64_t o) {
  jc_osc *d = osc_of(o);
  jc_class *arrk = jc_class_for_name("[Ljava/io/ObjectStreamField;");
  if (arrk == NULL) {
    ser_throw("java/io/ObjectStreamException", "ObjectStreamField array not available");
    return 0;
  }
  jc_array *a = (jc_array *)jc_newarray(arrk, d->fieldCount, 8);
  int64_t *slots = (int64_t *)a->data;
  for (int32_t i = 0; i < d->fieldCount; i++) slots[i] = new_osf_object(&d->fields[i]);
  return (int64_t)(intptr_t)a;
}

int64_t jc_ser_class_getField(int64_t o, int64_t name) {
  jc_osc *d = osc_of(o);
  if (name == 0) jc_throw_null();
  const char *n = utf8_dup_cstr(name);
  for (int32_t i = 0; i < d->fieldCount; i++) {
    if (strcmp(d->fields[i].name, n) == 0) return new_osf_object(&d->fields[i]);
  }
  return 0;
}

int64_t jc_ser_class_toString(int64_t o) {
  jc_osc *d = osc_of(o);
  char buf[512];
  snprintf(buf, sizeof buf, "%s: static final long serialVersionUID = %lldL;",
           d->name, (long long)d->suid);
  return str_from_cstr(buf);
}

/* ObjectStreamField */
void jc_ser_field_init_unshared(int64_t o, int64_t name, int64_t type, int32_t unshared) {
  if (o == 0 || name == 0 || type == 0) jc_throw_null();
  jc_class *k = (jc_class *)(intptr_t)type;
  jc_osf *f = (jc_osf *)GC_MALLOC(sizeof(jc_osf));
  f->name = utf8_dup_cstr(name);
  f->desc = desc_of_class(k);
  f->offset = 0;
  f->unshared = unshared != 0;
  *(jc_osf **)((char *)(intptr_t)o + 8) = f;
}

void jc_ser_field_init(int64_t o, int64_t name, int64_t type) {
  jc_ser_field_init_unshared(o, name, type, 0);
}

int64_t jc_ser_field_getName(int64_t o) { return str_from_cstr(osf_of(o)->name); }
int32_t jc_ser_field_getTypeCode(int64_t o) {
  const char *d = osf_of(o)->desc;
  return d != NULL && d[0] ? (int32_t)(unsigned char)d[0] : 0;
}
int64_t jc_ser_field_getTypeString(int64_t o) {
  jc_osf *f = osf_of(o);
  if (f->desc == NULL) return 0;
  char t = f->desc[0];
  if (t != 'L' && t != '[') return 0;
  return str_from_cstr(f->desc);
}
int64_t jc_ser_field_getType(int64_t o) {
  jc_osf *f = osf_of(o);
  const char *d = f->desc ? f->desc : "Ljava/lang/Object;";
  const char *name = NULL;
  if (d[0] == 'L') {
    size_t n = strlen(d);
    char *tmp = (char *)GC_MALLOC(n + 1);
    memcpy(tmp, d + 1, n - 2);
    tmp[n - 2] = '\0';
    name = tmp;
  } else if (d[0] == '[') {
    name = d;
  } else {
    switch (d[0]) {
      case 'Z': name = "boolean"; break;
      case 'B': name = "byte"; break;
      case 'C': name = "char"; break;
      case 'S': name = "short"; break;
      case 'I': name = "int"; break;
      case 'J': name = "long"; break;
      case 'F': name = "float"; break;
      case 'D': name = "double"; break;
      default: name = "java/lang/Object"; break;
    }
  }
  jc_class *k = jc_class_for_name(name);
  return (int64_t)(intptr_t)k;
}
int32_t jc_ser_field_isPrimitive(int64_t o) {
  jc_osf *f = osf_of(o);
  char t = f->desc ? f->desc[0] : 'L';
  return t != 'L' && t != '[';
}
int32_t jc_ser_field_getOffset(int64_t o) { return osf_of(o)->offset; }
int32_t jc_ser_field_isUnshared(int64_t o) { return osf_of(o)->unshared; }
int64_t jc_ser_field_toString(int64_t o) {
  jc_osf *f = osf_of(o);
  size_t n = strlen(f->desc ? f->desc : "") + strlen(f->name ? f->name : "") + 2;
  char *buf = (char *)GC_MALLOC(n);
  snprintf(buf, n, "%s %s", f->desc ? f->desc : "", f->name ? f->name : "");
  return str_from_cstr(buf);
}

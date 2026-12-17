/* Embedded JDK security data: java.security properties, policy files and
   the default cacerts truststore (generated from JDK 21). */
#include "jc.h"
#include "jc_securitydata.h"

#include <string.h>

int32_t jc_security_builtin_resource(const char *name, const char **data) {
  if (name == NULL || *name == '\0') return -1;
  if (*name == '/') name++;
  for (int32_t i = 0; i < jc_secdat_file_count; i++) {
    if (strcmp(jc_secdat_files[i].name, name) == 0) {
      if (data != NULL) *data = jc_secdat_files[i].data;
      return jc_secdat_files[i].len;
    }
  }
  return -1;
}

const unsigned char *jc_security_cacerts(size_t *len) {
  for (int32_t i = 0; i < jc_secdat_file_count; i++) {
    if (strcmp(jc_secdat_files[i].name, "lib/security/cacerts") == 0) {
      if (len != NULL) *len = (size_t)jc_secdat_files[i].len;
      return (const unsigned char *)jc_secdat_files[i].data;
    }
  }
  if (len != NULL) *len = 0;
  return NULL;
}

int32_t jc_security_builtin_prop_count(void) { return jc_secdat_prop_count; }

void jc_security_builtin_prop_at(int32_t i, const char **key, const char **val) {
  if (i < 0 || i >= jc_secdat_prop_count) {
    if (key != NULL) *key = NULL;
    if (val != NULL) *val = NULL;
    return;
  }
  if (key != NULL) *key = jc_secdat_prop_keys[i];
  if (val != NULL) *val = jc_secdat_prop_vals[i];
}

const char *jc_security_builtin_prop_get(const char *key) {
  if (key == NULL) return NULL;
  for (int32_t i = 0; i < jc_secdat_prop_count; i++) {
    if (strcmp(jc_secdat_prop_keys[i], key) == 0) return jc_secdat_prop_vals[i];
  }
  return NULL;
}

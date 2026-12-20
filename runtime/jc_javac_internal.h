/* Shared task state between the host-javac wrapper and the in-process
   compiler/processor/documentation-tool implementation. */
#ifndef JC_JAVAC_INTERNAL_H
#define JC_JAVAC_INTERNAL_H

#include <stdint.h>

typedef struct strlist {
  char **v;
  int n, cap;
} strlist;

typedef struct objlist {
  int64_t *v;
  int n, cap;
} objlist;

typedef struct task_state {
  strlist options;
  strlist classes;
  objlist units;
  int64_t out_writer;
  int64_t file_manager;
  int64_t listener;
  int64_t processors;
  int64_t locale;
  strlist modules;
} task_state;

int jc_host_javac_available(void);
int jc_native_task_run(void *ts, int *ok);
int64_t jc_native_task_parse(void *ts);
int64_t jc_native_task_analyze(void *ts);
int jc_native_compile_args_streams(int64_t args_arr, int64_t out_stream, int64_t err_stream);
int jc_native_main_compile(int64_t args_arr, int64_t pw_out, int64_t pw_err);

#endif

/* Per-platform storage, alignment, unwind and export attributes. */
#ifndef JC_PLATFORM_H
#define JC_PLATFORM_H

#include <stdint.h>

#if defined(_WIN32)
/* Windows uses native TLS (the executable always links the runtime
   statically) and SEH unwind tables.  Clang/MinGW accepts C11 _Thread_local
   and emits a real .tls section; MSVC keeps __declspec(thread). */
#if defined(_MSC_VER) && !defined(__clang__)
#define JC_THREAD_LOCAL __declspec(thread)
#else
#define JC_THREAD_LOCAL _Thread_local
#endif
#define JC_EXPORT __declspec(dllexport)
#define JC_NOINLINE __declspec(noinline)
#define JC_ALIGNED(n) __declspec(align(n))
#define JC_UNWIND_TABLE
#else
#if defined(__ELF__)
/* Executables link the runtime statically, so the initial-exec TLS model
   avoids a dynamic TLS resolver call on every access. */
#define JC_THREAD_LOCAL __thread __attribute__((tls_model("initial-exec")))
#else
#define JC_THREAD_LOCAL __thread
#endif
#define JC_EXPORT __attribute__((visibility("default")))
#define JC_NOINLINE __attribute__((noinline))
#define JC_ALIGNED(n) __attribute__((aligned(n)))
#define JC_UNWIND_TABLE __attribute__((unwind_tables))
#endif

/* Marks runtime entry points that are part of the stable C ABI. */
#define JC_API JC_EXPORT JC_UNWIND_TABLE

#endif

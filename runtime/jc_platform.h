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
#define JC_UNWIND_TABLE
#else
#define JC_THREAD_LOCAL _Thread_local
#define JC_UNWIND_TABLE __attribute__((unwind_tables))
#endif
#define JC_EXPORT __declspec(dllexport)
#define JC_IMPORT __declspec(dllimport)
#define JC_NOINLINE __declspec(noinline)
#define JC_ALIGNED(n) __declspec(align(n))
/* Win32 stdcall/cdecl attributes matter on x86; x64/arm64 have one ABI. */
#if defined(_M_IX86) || defined(__i386__)
#define JC_CALL __stdcall
#define JC_CDECL __cdecl
#else
#define JC_CALL
#define JC_CDECL
#endif
#else
#if defined(__ELF__)
/* Executables link the runtime statically, so the initial-exec TLS model
   avoids a dynamic TLS resolver call on every access. */
#define JC_THREAD_LOCAL __thread __attribute__((tls_model("initial-exec")))
#else
#define JC_THREAD_LOCAL __thread
#endif
#define JC_EXPORT __attribute__((visibility("default")))
#define JC_IMPORT
#define JC_NOINLINE __attribute__((noinline))
#define JC_ALIGNED(n) __attribute__((aligned(n)))
#define JC_UNWIND_TABLE __attribute__((unwind_tables))
#define JC_CALL
#define JC_CDECL
#endif

/* Marks runtime entry points that are part of the stable C ABI. */
#define JC_API JC_EXPORT JC_UNWIND_TABLE

#endif

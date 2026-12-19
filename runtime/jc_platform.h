/* Per-platform storage, alignment, unwind and export attributes. */
#ifndef JC_PLATFORM_H
#define JC_PLATFORM_H

#include <stdint.h>

/* Mobile platform markers and restrictions.  Android defines __ANDROID__;
   Apple mobile targets define the iPhone deployment macro even though
   __APPLE__ is shared with macOS. */
#if defined(__ANDROID__)
#define JC_PLATFORM_ANDROID 1
#elif defined(__APPLE__) && defined(__ENVIRONMENT_IPHONE_OS_VERSION_MIN_REQUIRED__)
#define JC_PLATFORM_IOS 1
#endif

#if defined(JC_PLATFORM_IOS)
/* iOS forbids spawning child processes and loading executable code outside
   the app bundle. */
#define JC_RESTRICT_PROCESS 1
#define JC_RESTRICT_DLOPEN 1
#endif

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
#if defined(__ELF__) && !defined(__ANDROID__)
/* Executables link the runtime statically, so the initial-exec TLS model
   avoids a dynamic TLS resolver call on every access.  Android's Bionic
   linker restricts initial-exec TLS in dynamically loaded code, so keep the
   general model there. */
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

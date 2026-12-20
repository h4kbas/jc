package e2e

import (
	"os"
	"path/filepath"
	"strings"
	"testing"
)

// TestPlatformABI compiles and runs a native C harness against jc_abi.c and
// jc_safepoint.c. It checks the real register/stack call ABI on the host and
// the per-platform classification rules for every supported target.
func TestPlatformABI(t *testing.T) {
	need(t, "clang")
	root := repoRoot(t)
	tmp := t.TempDir()
	src := filepath.Join(tmp, "abi_test.c")
	if err := os.WriteFile(src, []byte(platformABITestC), 0o644); err != nil {
		t.Fatal(err)
	}
	bin := filepath.Join(tmp, "abi_test")
	r := run(t, root, "clang", "-std=gnu11", "-O2", "-pthread", "-DJC_NO_GC",
		"-I", filepath.Join(root, "runtime"), src,
		filepath.Join(root, "runtime", "jc_abi.c"),
		filepath.Join(root, "runtime", "jc_safepoint.c"),
		filepath.Join(root, "runtime", "jc_vthread.c"),
		"-o", bin)
	if r.code != 0 {
		t.Fatalf("compile C ABI harness: %s", r.err)
	}
	got := run(t, tmp, bin)
	if got.code != 0 || !strings.Contains(got.out, "ABI OK") {
		t.Fatalf("ABI harness failed: code=%d\nstdout:\n%s\nstderr:\n%s", got.code, got.out, got.err)
	}
}

// TestSafepointGC runs Java workers allocating while the main thread triggers
// System.gc(), checking that concurrent collection completes like HotSpot.
func TestSafepointGC(t *testing.T) {
	need(t, "javac", "java")
	jc := buildJC(t)
	tmp := t.TempDir()
	src := filepath.Join(tmp, "SafepointGC.java")
	if err := os.WriteFile(src, []byte(`public class SafepointGC {
    static volatile boolean stop;
    static volatile int started;
    static long sink;

    static class Worker extends Thread {
        final int id;
        Worker(int id) { this.id = id; }
        public void run() {
            synchronized (SafepointGC.class) { started++; }
            long x = id;
            while (!stop) {
                x += new Object().hashCode() + x * 31;
                for (int i = 0; i < 64; i++) x += i;
            }
            sink = x;
        }
    }

    public static void main(String[] args) throws Exception {
        Worker[] ws = new Worker[4];
        for (int i = 0; i < ws.length; i++) ws[i] = new Worker(i);
        for (Worker w : ws) w.start();
        while (started < ws.length) Thread.yield();
        for (int i = 0; i < 16; i++) {
            System.gc();
            Thread.yield();
        }
        stop = true;
        for (Worker w : ws) w.join();
        System.out.println("gc=16 joined=" + (sink != 0));
    }
}`), 0o644); err != nil {
		t.Fatal(err)
	}
	classes := filepath.Join(tmp, "classes")
	if err := os.MkdirAll(classes, 0o755); err != nil {
		t.Fatal(err)
	}
	javac(t, "--release", "8", "-d", classes, src)
	want := run(t, "", "java", "-cp", classes, "SafepointGC")
	if want.code != 0 {
		t.Fatalf("java failed: %s", want.err)
	}
	bin := filepath.Join(tmp, "safegc")
	run(t, "", jc, "build", "-release", "8", "-cp", classes, "-o", bin, src)
	got := run(t, "", bin)
	if got.code != 0 || got.out != want.out {
		t.Fatalf("native safepoint GC failed: code=%d out=%q want=%q stderr=%s",
			got.code, got.out, want.out, got.err)
	}
}

const platformABITestC = `
#include "jc.h"

#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <pthread.h>
#include <unistd.h>

/* Minimal thread/stack hooks for the standalone runtime archive harness. */
int64_t jc_thread_current_get_raw(void) { return 0; }
void jc_thread_current_set_raw(int64_t o) { (void)o; }
void jc_thread_vthread_dispatch(int64_t target) { (void)target; }
void jc_thread_vthread_finish(int64_t target) { (void)target; }
jc_frame *jc_frames_get_current(void) { return NULL; }
void jc_frames_register_current(void) {}
void jc_frames_set_current(jc_frame *f) { (void)f; }
void jc_stack_init_current(void) {}
uintptr_t jc_stack_limit_get(void) { return 0; }
void jc_stack_limit_set(uintptr_t v) { (void)v; }

#define CHECK(x) do { if (!(x)) { \
  fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #x); return 1; } } while (0)

static float f_ret(float a, double b, int c) { return a * 2.0f + (float)b + (float)c; }
static double d_ret(double a, int b, double c) { return a * b + c; }
typedef struct { long a, b; } Pair;
static Pair pair_ret(long x, long y) { Pair p = {x + 1, y + 2}; return p; }
static Pair pair_add(Pair x, Pair y) { Pair p = {x.a + y.a, x.b + y.b}; return p; }
typedef struct { double d; long i; } Mixed;
static Mixed mixed_ret(double d, long i) { Mixed m = {d * 2, i + 3}; return m; }
static Mixed mixed_arg(Mixed m) { Mixed o = {m.d + 1.0, m.i + 2}; return o; }
typedef struct { float x, y, z; } HFA;
static HFA hfa_ret(HFA in) { HFA o = {in.x + 1, in.y + 2, in.z + 3}; return o; }
static HFA hfa_arg(HFA in) { HFA o = {in.x * 2, in.y * 2, in.z * 2}; return o; }
typedef struct { long a, b, c; } Big;
static Big big_ret(Big in, long k) { Big o = {in.a + k, in.b + k, in.c + k}; return o; }
static Big big_arg(Big in) { Big o = {in.a + 1, in.b + 2, in.c + 3}; return o; }

static double var_sum(int n, ...) {
  va_list ap; va_start(ap, n);
  double s = 0;
  for (int i = 0; i < n; i++) {
    if (i % 2 == 0) s += va_arg(ap, int);
    else s += va_arg(ap, double);
  }
  va_end(ap);
  return s;
}

static double var_mix(int n, ...) {
  va_list ap; va_start(ap, n);
  int a = va_arg(ap, int);
  double b = va_arg(ap, double);
  int c = va_arg(ap, int);
  double d = va_arg(ap, double);
  va_end(ap);
  return n + a + b + c + d;
}

static int many_args(int a,int b,int c,int d,int e,int f,double x,double y,
                     int g,int h,int i,int j,double z) {
  volatile int align_check = ((uintptr_t)&a & 7) == 0;
  (void)align_check;
  return a+b+c+d+e+f+g+h+i+j+(int)(x+y+z);
}

static int check_call_abi(void) {
  int rc;
  float fv = 0;
  {
    jc_abi_type ret = jc_abi_scalar(JC_ABI_F32);
    jc_abi_type args[3] = {jc_abi_scalar(JC_ABI_F32), jc_abi_scalar(JC_ABI_F64), jc_abi_scalar(JC_ABI_I32)};
    float a = 1.5f; double b = 2.25; int c = 3;
    jc_abi_value vals[3] = {{&a,4},{&b,8},{&c,4}};
    rc = jc_abi_call((void*)f_ret, &ret, args, 3, -1, vals, &fv);
    CHECK(rc == 0 && fv > 8.249f && fv < 8.251f);
  }
  double dv = 0;
  {
    jc_abi_type ret = jc_abi_scalar(JC_ABI_F64);
    jc_abi_type args[3] = {jc_abi_scalar(JC_ABI_F64), jc_abi_scalar(JC_ABI_I32), jc_abi_scalar(JC_ABI_F64)};
    double a = 1.5, c = 0.25; int b = 4;
    jc_abi_value vals[3] = {{&a,8},{&b,4},{&c,8}};
    rc = jc_abi_call((void*)d_ret, &ret, args, 3, -1, vals, &dv);
    CHECK(rc == 0 && dv == 6.25);
  }
  Pair p = {0,0};
  {
    jc_abi_type ret; jc_abi_field f[2]={{0,JC_ABI_I64,8},{8,JC_ABI_I64,8}};
    jc_abi_finish_struct(&ret, 16, 8, f, 2);
    jc_abi_type args[2] = {jc_abi_scalar(JC_ABI_I64), jc_abi_scalar(JC_ABI_I64)};
    long x = 10, y = 20;
    jc_abi_value vals[2] = {{&x,8},{&y,8}};
    rc = jc_abi_call((void*)pair_ret, &ret, args, 2, -1, vals, &p);
    CHECK(rc == 0 && p.a == 11 && p.b == 22);
  }
  {
    jc_abi_type t; jc_abi_field f[2]={{0,JC_ABI_I64,8},{8,JC_ABI_I64,8}};
    jc_abi_finish_struct(&t, 16, 8, f, 2);
    jc_abi_type args[2] = {t, t};
    Pair x = {3,4}, y = {5,6}, out = {0,0};
    jc_abi_value vals[2] = {{&x,16},{&y,16}};
    rc = jc_abi_call((void*)pair_add, &t, args, 2, -1, vals, &out);
    CHECK(rc == 0 && out.a == 8 && out.b == 10);
  }
  Mixed m = {0,0};
  {
    jc_abi_type ret; jc_abi_field f[2]={{0,JC_ABI_F64,8},{8,JC_ABI_I64,8}};
    jc_abi_finish_struct(&ret, 16, 8, f, 2);
    jc_abi_type args[2] = {jc_abi_scalar(JC_ABI_F64), jc_abi_scalar(JC_ABI_I64)};
    double d = 4.5; long i = 7;
    jc_abi_value vals[2] = {{&d,8},{&i,8}};
    rc = jc_abi_call((void*)mixed_ret, &ret, args, 2, -1, vals, &m);
    CHECK(rc == 0 && m.d == 9.0 && m.i == 10);
  }
  {
    jc_abi_type t; jc_abi_field f[2]={{0,JC_ABI_F64,8},{8,JC_ABI_I64,8}};
    jc_abi_finish_struct(&t, 16, 8, f, 2);
    Mixed in = {2.5, 9}, out = {0,0};
    jc_abi_value vals[1] = {{&in,16}};
    rc = jc_abi_call((void*)mixed_arg, &t, &t, 1, -1, vals, &out);
    CHECK(rc == 0 && out.d == 3.5 && out.i == 11);
  }
  HFA hr = {0,0,0};
  {
    jc_abi_type ret; jc_abi_field f[3]={{0,JC_ABI_F32,4},{4,JC_ABI_F32,4},{8,JC_ABI_F32,4}};
    jc_abi_finish_struct(&ret, 12, 4, f, 3);
    jc_abi_type args[1] = {ret};
    HFA in = {1,2,3};
    jc_abi_value vals[1] = {{&in,12}};
    rc = jc_abi_call((void*)hfa_ret, &ret, args, 1, -1, vals, &hr);
    CHECK(rc == 0 && hr.x == 2 && hr.y == 4 && hr.z == 6);
  }
  {
    jc_abi_type t; jc_abi_field f[3]={{0,JC_ABI_F32,4},{4,JC_ABI_F32,4},{8,JC_ABI_F32,4}};
    jc_abi_finish_struct(&t, 12, 4, f, 3);
    HFA in = {2,3,4}, out = {0,0,0};
    jc_abi_value vals[1] = {{&in,12}};
    rc = jc_abi_call((void*)hfa_arg, &t, &t, 1, -1, vals, &out);
    CHECK(rc == 0 && out.x == 4 && out.y == 6 && out.z == 8);
  }
  Big br = {0,0,0};
  {
    jc_abi_type ret; jc_abi_field f[3]={{0,JC_ABI_I64,8},{8,JC_ABI_I64,8},{16,JC_ABI_I64,8}};
    jc_abi_finish_struct(&ret, 24, 8, f, 3);
    jc_abi_type args[2] = {ret, jc_abi_scalar(JC_ABI_I64)};
    Big in = {1,2,3}; long k = 10;
    jc_abi_value vals[2] = {{&in,24},{&k,8}};
    rc = jc_abi_call((void*)big_ret, &ret, args, 2, -1, vals, &br);
    CHECK(rc == 0 && br.a == 11 && br.b == 12 && br.c == 13);
  }
  {
    jc_abi_type t; jc_abi_field f[3]={{0,JC_ABI_I64,8},{8,JC_ABI_I64,8},{16,JC_ABI_I64,8}};
    jc_abi_finish_struct(&t, 24, 8, f, 3);
    Big in = {7,8,9}, out = {0,0,0};
    jc_abi_value vals[1] = {{&in,24}};
    rc = jc_abi_call((void*)big_arg, &t, &t, 1, -1, vals, &out);
    CHECK(rc == 0 && out.a == 8 && out.b == 10 && out.c == 12);
  }
  double vs = 0;
  {
    jc_abi_type ret = jc_abi_scalar(JC_ABI_F64);
    jc_abi_type args[5] = {jc_abi_scalar(JC_ABI_I32), jc_abi_scalar(JC_ABI_I32),
      jc_abi_scalar(JC_ABI_F64), jc_abi_scalar(JC_ABI_I32), jc_abi_scalar(JC_ABI_F64)};
    int n=4, a=2, c=3; double b=1.5, d=2.5;
    jc_abi_value vals[5] = {{&n,4},{&a,4},{&b,8},{&c,4},{&d,8}};
    rc = jc_abi_call((void*)var_sum, &ret, args, 5, 1, vals, &vs);
    CHECK(rc == 0 && vs == 9.0);
  }
  {
    jc_abi_type ret = jc_abi_scalar(JC_ABI_F64);
    jc_abi_type args[5] = {jc_abi_scalar(JC_ABI_I32), jc_abi_scalar(JC_ABI_I8),
      jc_abi_scalar(JC_ABI_F32), jc_abi_scalar(JC_ABI_I16), jc_abi_scalar(JC_ABI_F32)};
    int n=4; int8_t a=-3; float b=1.25f; int16_t c=7; float d=2.5f;
    jc_abi_value vals[5] = {{&n,4},{&a,1},{&b,4},{&c,2},{&d,4}};
    rc = jc_abi_call((void*)var_mix, &ret, args, 5, 1, vals, &vs);
    CHECK(rc == 0 && vs == 11.75);
  }
  int iv = 0;
  {
    jc_abi_type ret = jc_abi_scalar(JC_ABI_I32);
    jc_abi_type args[13];
    int a=1,b=2,c=3,d=4,e=5,f=6,g=7,h=8,i=9,j=10;
    double x=1.5,y=2.5,z=3.5;
    jc_abi_type t = jc_abi_scalar(JC_ABI_I32);
    for (int k=0;k<6;k++) args[k]=t;
    args[6]=jc_abi_scalar(JC_ABI_F64); args[7]=jc_abi_scalar(JC_ABI_F64);
    for (int k=8;k<12;k++) args[k]=t;
    args[12]=jc_abi_scalar(JC_ABI_F64);
    jc_abi_value vals[13]={{&a,4},{&b,4},{&c,4},{&d,4},{&e,4},{&f,4},{&x,8},{&y,8},{&g,4},{&h,4},{&i,4},{&j,4},{&z,8}};
    rc = jc_abi_call((void*)many_args, &ret, args, 13, -1, vals, &iv);
    CHECK(rc == 0 && iv == 62);
  }
  return 0;
}

static int check_classification(void) {
  jc_abi_type f32 = jc_abi_scalar(JC_ABI_F32);
  jc_abi_type f64 = jc_abi_scalar(JC_ABI_F64);
  jc_abi_type i32 = jc_abi_scalar(JC_ABI_I32);
  jc_abi_type i64 = jc_abi_scalar(JC_ABI_I64);
  jc_abi_type ptr = jc_abi_scalar(JC_ABI_PTR);
  jc_abi_type pair, big, hfa, mixed;
  jc_abi_field pf[2] = {{0,JC_ABI_I64,8},{8,JC_ABI_I64,8}};
  jc_abi_field bf[3] = {{0,JC_ABI_I64,8},{8,JC_ABI_I64,8},{16,JC_ABI_I64,8}};
  jc_abi_field hf[3] = {{0,JC_ABI_F32,4},{4,JC_ABI_F32,4},{8,JC_ABI_F32,4}};
  jc_abi_field mf[2] = {{0,JC_ABI_F64,8},{8,JC_ABI_I64,8}};
  jc_abi_finish_struct(&pair, 16, 8, pf, 2);
  jc_abi_finish_struct(&big, 24, 8, bf, 3);
  jc_abi_finish_struct(&hfa, 12, 4, hf, 3);
  jc_abi_finish_struct(&mixed, 16, 8, mf, 2);
  jc_abi_signature s;
  CHECK(jc_abi_host_platform() == jc_abi_host_platform());

  /* System V x86_64 */
  CHECK(jc_abi_classify(JC_ABI_PLATFORM_SYSV_X86_64, &f32, NULL, 0, -1, &s) == 0);
  CHECK(s.nret == 1 && s.ret_slots[0].kind == JC_ABI_SLOT_FPR && s.ret_slots[0].reg == 0 && s.ret_slots[0].size == 4);
  CHECK(jc_abi_classify(JC_ABI_PLATFORM_SYSV_X86_64, &pair, NULL, 0, -1, &s) == 0);
  CHECK(s.nret == 2 && s.ret_slots[0].kind == JC_ABI_SLOT_GPR && s.ret_slots[1].kind == JC_ABI_SLOT_GPR && !s.ret_via_memory);
  CHECK(jc_abi_classify(JC_ABI_PLATFORM_SYSV_X86_64, &big, &i64, 1, -1, &s) == 0);
  CHECK(s.ret_via_memory && s.hidden_ret_gpr == 0 && s.slots[0].kind == JC_ABI_SLOT_GPR && s.slots[0].reg == 1);
  {
    jc_abi_type a[7]; for (int i=0;i<7;i++) a[i]=i32;
    CHECK(jc_abi_classify(JC_ABI_PLATFORM_SYSV_X86_64, NULL, a, 7, -1, &s) == 0);
    CHECK(s.slots[6].kind == JC_ABI_SLOT_STACK);
  }
  {
    jc_abi_type a[9]; for (int i=0;i<9;i++) a[i]=f64;
    CHECK(jc_abi_classify(JC_ABI_PLATFORM_SYSV_X86_64, NULL, a, 9, -1, &s) == 0);
    CHECK(s.slots[8].kind == JC_ABI_SLOT_STACK);
  }
  {
    jc_abi_type a[1] = {big};
    CHECK(jc_abi_classify(JC_ABI_PLATFORM_SYSV_X86_64, NULL, a, 1, -1, &s) == 0);
    CHECK(s.nslots == 3 && s.slots[0].kind == JC_ABI_SLOT_STACK && s.slots[2].kind == JC_ABI_SLOT_STACK);
  }

  /* Windows x64 */
  CHECK(jc_abi_classify(JC_ABI_PLATFORM_WIN_X64, &pair, &i64, 1, -1, &s) == 0);
  CHECK(s.ret_via_memory && s.hidden_ret_gpr == 0 && s.slots[0].kind == JC_ABI_SLOT_GPR && s.slots[0].reg == 1);
  {
    jc_abi_type a[1] = {mixed};
    CHECK(jc_abi_classify(JC_ABI_PLATFORM_WIN_X64, &mixed, a, 1, -1, &s) == 0);
    CHECK(s.ret_via_memory && s.slots[0].kind == JC_ABI_SLOT_GPR && s.slots[0].by_ref);
  }
  {
    jc_abi_type a[5]; for (int i=0;i<5;i++) a[i]=i32;
    CHECK(jc_abi_classify(JC_ABI_PLATFORM_WIN_X64, NULL, a, 5, -1, &s) == 0);
    CHECK(s.slots[4].kind == JC_ABI_SLOT_STACK);
  }
  {
    jc_abi_type a[2] = {i32, f64};
    CHECK(jc_abi_classify(JC_ABI_PLATFORM_WIN_X64, NULL, a, 2, 1, &s) == 0);
    CHECK(s.slots[0].arg == 0 && s.slots[0].kind == JC_ABI_SLOT_GPR && s.slots[0].reg == 0);
    CHECK(s.slots[1].arg == 1 && s.slots[1].kind == JC_ABI_SLOT_FPR && s.slots[1].reg == 1);
    int fp=0, gp=0;
    for (int i=0;i<s.nslots;i++) {
      if (s.slots[i].arg != 1) continue;
      if (s.slots[i].kind == JC_ABI_SLOT_FPR) { fp++; CHECK(s.slots[i].reg == 1); }
      if (s.slots[i].kind == JC_ABI_SLOT_GPR) { gp++; CHECK(s.slots[i].reg == 1); }
    }
    CHECK(fp == 1 && gp == 1);
  }
  {
    /* Mixed integer/floating arguments share one positional register slot. */
    jc_abi_type a[2] = {f64, i32};
    CHECK(jc_abi_classify(JC_ABI_PLATFORM_WIN_X64, NULL, a, 2, -1, &s) == 0);
    CHECK(s.slots[0].kind == JC_ABI_SLOT_FPR && s.slots[0].reg == 0);
    CHECK(s.slots[1].kind == JC_ABI_SLOT_GPR && s.slots[1].reg == 1);
  }
  {
    /* Variadic FP duplication shares the positional slot and does not let a
       fifth argument use an XMM register. */
    jc_abi_type a[5] = {i32, f64, f64, f64, f64};
    CHECK(jc_abi_classify(JC_ABI_PLATFORM_WIN_X64, NULL, a, 5, 1, &s) == 0);
    int arg4_fp=0, arg4_gp=0;
    for (int i=0;i<s.nslots;i++) {
      if (s.slots[i].arg == 4) {
        CHECK(s.slots[i].kind == JC_ABI_SLOT_STACK);
        if (s.slots[i].kind == JC_ABI_SLOT_FPR) arg4_fp++;
        if (s.slots[i].kind == JC_ABI_SLOT_GPR) arg4_gp++;
      }
    }
    CHECK(arg4_fp == 0 && arg4_gp == 0);
    int arg3_fp=0, arg3_gp=0;
    for (int i=0;i<s.nslots;i++) {
      if (s.slots[i].arg != 3) continue;
      if (s.slots[i].kind == JC_ABI_SLOT_FPR) { arg3_fp++; CHECK(s.slots[i].reg == 3); }
      if (s.slots[i].kind == JC_ABI_SLOT_GPR) { arg3_gp++; CHECK(s.slots[i].reg == 3); }
    }
    CHECK(arg3_fp == 1 && arg3_gp == 1);
  }
  {
    /* Integer arguments fill all four positions, so a variadic float spills. */
    jc_abi_type a[5] = {i32, i32, i32, i32, f64};
    CHECK(jc_abi_classify(JC_ABI_PLATFORM_WIN_X64, NULL, a, 5, 4, &s) == 0);
    CHECK(s.slots[s.nslots - 1].arg == 4);
    CHECK(s.slots[s.nslots - 1].kind == JC_ABI_SLOT_STACK);
  }

  /* AArch64 AAPCS64 */
  CHECK(jc_abi_classify(JC_ABI_PLATFORM_AAPCS64, &hfa, NULL, 0, -1, &s) == 0);
  CHECK(s.nret == 3 && s.ret_slots[0].kind == JC_ABI_SLOT_FPR && s.ret_slots[2].reg == 2 && s.ret_slots[2].offset == 8);
  CHECK(jc_abi_classify(JC_ABI_PLATFORM_AAPCS64, &big, &ptr, 1, -1, &s) == 0);
  CHECK(s.ret_via_memory && s.hidden_ret_gpr == 8 && s.slots[0].kind == JC_ABI_SLOT_GPR && s.slots[0].reg == 0);
  {
    jc_abi_type a[9]; for (int i=0;i<9;i++) a[i]=i32;
    CHECK(jc_abi_classify(JC_ABI_PLATFORM_AAPCS64, NULL, a, 9, -1, &s) == 0);
    CHECK(s.slots[8].kind == JC_ABI_SLOT_STACK);
  }
  {
    jc_abi_type a[7]; for (int i=0;i<6;i++) a[i]=f64; a[6]=hfa;
    CHECK(jc_abi_classify(JC_ABI_PLATFORM_AAPCS64, NULL, a, 7, -1, &s) == 0);
    /* Only two FPRs remain, so the 3-float HFA spills as a whole. */
    for (int i=0;i<s.nslots;i++) if (s.slots[i].arg == 6) CHECK(s.slots[i].kind == JC_ABI_SLOT_STACK);
  }
  {
    jc_abi_type a[2] = {i32, f64};
    CHECK(jc_abi_classify(JC_ABI_PLATFORM_APPLE_ARM64, NULL, a, 2, 1, &s) == 0);
    CHECK(s.slots[1].kind == JC_ABI_SLOT_STACK);
    CHECK(s.slots[1].stack_off == 0);
  }
  {
    /* Apple arm64 packs non-variadic stack args at natural size/alignment. */
    jc_abi_type a[10];
    for (int i = 0; i < 10; i++) a[i] = i32;
    CHECK(jc_abi_classify(JC_ABI_PLATFORM_APPLE_ARM64, NULL, a, 10, -1, &s) == 0);
    CHECK(s.slots[8].kind == JC_ABI_SLOT_STACK && s.slots[8].stack_off == 0);
    CHECK(s.slots[9].kind == JC_ABI_SLOT_STACK && s.slots[9].stack_off == 4);
  }
  {
    /* Spilled HFA and following int still pack naturally after the 12 bytes. */
    jc_abi_type a[18];
    for (int i = 0; i < 8; i++) a[i] = i32;
    for (int i = 8; i < 16; i++) a[i] = f64;
    a[16] = hfa;
    a[17] = i32;
    CHECK(jc_abi_classify(JC_ABI_PLATFORM_APPLE_ARM64, NULL, a, 18, -1, &s) == 0);
    CHECK(s.slots[16].kind == JC_ABI_SLOT_STACK && s.slots[16].stack_off == 0);
    CHECK(s.slots[17].kind == JC_ABI_SLOT_STACK && s.slots[17].stack_off == 4);
    CHECK(s.slots[18].kind == JC_ABI_SLOT_STACK && s.slots[18].stack_off == 8);
    CHECK(s.slots[19].kind == JC_ABI_SLOT_STACK && s.slots[19].stack_off == 12);
  }
  {
    /* Apple arm64 variadic args remain in 8-byte stack slots. */
    jc_abi_type a[3] = {i32, i32, f64};
    CHECK(jc_abi_classify(JC_ABI_PLATFORM_APPLE_ARM64, NULL, a, 3, 1, &s) == 0);
    CHECK(s.slots[0].kind == JC_ABI_SLOT_GPR);
    CHECK(s.slots[1].kind == JC_ABI_SLOT_STACK && s.slots[1].stack_off == 0);
    CHECK(s.slots[2].kind == JC_ABI_SLOT_STACK && s.slots[2].stack_off == 8);
  }

  /* RISC-V LP64D and PowerPC64 ELFv2 */
  CHECK(jc_abi_classify(JC_ABI_PLATFORM_RISCV64, &f64, NULL, 0, -1, &s) == 0);
  CHECK(s.nret == 1 && s.ret_slots[0].kind == JC_ABI_SLOT_FPR && s.ret_slots[0].reg == 0);
  {
    jc_abi_type a[9]; for (int i=0;i<9;i++) a[i]=i64;
    CHECK(jc_abi_classify(JC_ABI_PLATFORM_RISCV64, NULL, a, 9, -1, &s) == 0);
    CHECK(s.slots[8].kind == JC_ABI_SLOT_STACK);
  }
  CHECK(jc_abi_classify(JC_ABI_PLATFORM_PPC64LE, &pair, NULL, 0, -1, &s) == 0);
  CHECK(s.nret == 2 && s.ret_slots[0].kind == JC_ABI_SLOT_GPR && s.ret_slots[1].reg == 1);
  {
    /* ELFv2 integer arguments use r3-r10 (8 GPRs); the 9th goes on stack. */
    jc_abi_type a[9]; for (int i=0;i<9;i++) a[i]=i64;
    CHECK(jc_abi_classify(JC_ABI_PLATFORM_PPC64LE, NULL, a, 9, -1, &s) == 0);
    CHECK(s.slots[7].kind == JC_ABI_SLOT_GPR && s.slots[7].reg == 7);
    CHECK(s.slots[8].kind == JC_ABI_SLOT_STACK);
  }
  CHECK(jc_abi_classify(JC_ABI_PLATFORM_PPC64LE, &big, NULL, 0, -1, &s) == 0);
  CHECK(s.ret_via_memory && s.hidden_ret_gpr == 0);
  CHECK(jc_abi_classify(JC_ABI_PLATFORM_AUTO, NULL, NULL, -1, -1, &s) < 0);
  return 0;
}

typedef struct {
  pthread_mutex_t mu;
  int started;
  int stop;
} sp_state;
static sp_state g_sp;
static volatile long g_sp_progress;
static volatile int g_sp_ready;

static void *sp_worker(void *arg) {
  (void)arg;
  jc_safepoint_register_current();
  pthread_mutex_lock(&g_sp.mu);
  g_sp.started++;
  pthread_mutex_unlock(&g_sp.mu);
  __atomic_add_fetch(&g_sp_ready, 1, __ATOMIC_SEQ_CST);
  /* Deliberately never polls: the POSIX signal handler must stop this loop. */
  while (!__atomic_load_n(&g_sp.stop, __ATOMIC_ACQUIRE)) {
    __atomic_add_fetch(&g_sp_progress, 1, __ATOMIC_RELAXED);
  }
  jc_safepoint_unregister_current();
  return NULL;
}

static int check_safepoint(void) {
  jc_safepoint_init();
#ifndef _WIN32
  pthread_mutex_init(&g_sp.mu, NULL);
  pthread_t ts[2];
  for (int i=0;i<2;i++) pthread_create(&ts[i], NULL, sp_worker, NULL);
  while (__atomic_load_n(&g_sp_ready, __ATOMIC_SEQ_CST) < 2) usleep(1000);
  jc_safepoint_begin();
  CHECK(jc_safepoint_in_progress() == 1);
  long before = __atomic_load_n(&g_sp_progress, __ATOMIC_SEQ_CST);
  usleep(20000);
  long after = __atomic_load_n(&g_sp_progress, __ATOMIC_SEQ_CST);
  CHECK(before == after);
  jc_safepoint_end();
  CHECK(jc_safepoint_in_progress() == 0);
  usleep(10000);
  CHECK(__atomic_load_n(&g_sp_progress, __ATOMIC_SEQ_CST) > after);
  __atomic_store_n(&g_sp.stop, 1, __ATOMIC_SEQ_CST);
  for (int i=0;i<2;i++) pthread_join(ts[i], NULL);
#endif
  return 0;
}

int main(void) {
  if (check_classification() != 0) return 1;
  if (check_call_abi() != 0) return 1;
  if (check_safepoint() != 0) return 1;
  printf("ABI OK\n");
  return 0;
}
`

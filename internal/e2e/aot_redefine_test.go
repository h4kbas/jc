package e2e

import (
	"os"
	"path/filepath"
	"strings"
	"testing"
)

const aotAgentSrc = `import java.lang.instrument.*;
import java.lang.reflect.*;
import java.nio.file.*;
import java.security.ProtectionDomain;

public class Agent {
  static byte[] replaceOrig(byte[] b) {
    for (int i = 0; i + 4 <= b.length; i++) {
      if (b[i] == 'o' && b[i + 1] == 'r' && b[i + 2] == 'i' && b[i + 3] == 'g') {
        b[i] = 'e'; b[i + 1] = 'v'; b[i + 2] = 'i'; b[i + 3] = 'l';
      }
    }
    return b;
  }
  public static void premain(String opts, Instrumentation inst) throws Exception {
    int sep = opts.indexOf('|');
    String badPath = opts.substring(0, sep);
    String altPath = opts.substring(sep + 1);
    Class<?> c = Class.forName("TargetAot");
    System.out.println("aot-modifiable=" + inst.isModifiableClass(c));
    byte[] bad = Files.readAllBytes(Paths.get(badPath));
    try {
      inst.redefineClasses(new ClassDefinition(c, bad));
      System.out.println("schema-rejected=false");
    } catch (UnsupportedOperationException e) {
      System.out.println("schema-rejected=true");
    }
    inst.addTransformer(new ClassFileTransformer() {
      public byte[] transform(ClassLoader loader, String name, Class<?> cls,
                              ProtectionDomain pd, byte[] bytes) {
        if (!"TargetAot".equals(name)) return null;
        return replaceOrig(bytes);
      }
    }, true);
    inst.retransformClasses(c);
    Object o = c.getDeclaredConstructor().newInstance();
    System.out.println("after-retransform=" + c.getMethod("value").invoke(o));
    byte[] alt = Files.readAllBytes(Paths.get(altPath));
    inst.redefineClasses(new ClassDefinition(c, alt));
    Object o2 = c.getDeclaredConstructor().newInstance();
    System.out.println("after-redefine=" + c.getMethod("value").invoke(o2));
  }
}`

const aotTargetSrc = `public class TargetAot {
  public String value() { return "orig"; }
}`

const aotBadTargetSrc = `public class TargetAot {
  public int extra;
  public String value() { return "orig"; }
}`

const aotAltTargetSrc = `public class TargetAot {
  public String value() { return "alt"; }
}`

const aotMainSrc = `public class Main {
  public static void main(String[] a) {
    System.out.println("value=" + new TargetAot().value());
  }
}`

func TestInstrumentationAgentAOTRedefine(t *testing.T) {
	need(t, "javac", "java", "jar")
	jc := buildJC(t)
	tmp := t.TempDir()
	agentClasses := filepath.Join(tmp, "agent")
	mainClasses := filepath.Join(tmp, "main")
	badClasses := filepath.Join(tmp, "bad")
	altClasses := filepath.Join(tmp, "alt")
	writeFileT(t, filepath.Join(tmp, "Agent.java"), aotAgentSrc)
	writeFileT(t, filepath.Join(tmp, "TargetAot.java"), aotTargetSrc)
	writeFileT(t, filepath.Join(tmp, "Main.java"), aotMainSrc)
	javac(t, "--release", "21", "-d", agentClasses, filepath.Join(tmp, "Agent.java"))
	javac(t, "--release", "21", "-d", mainClasses,
		filepath.Join(tmp, "TargetAot.java"), filepath.Join(tmp, "Main.java"))
	badSrcDir := filepath.Join(tmp, "bad-src")
	altSrcDir := filepath.Join(tmp, "alt-src")
	if err := os.MkdirAll(badSrcDir, 0o755); err != nil {
		t.Fatal(err)
	}
	if err := os.MkdirAll(altSrcDir, 0o755); err != nil {
		t.Fatal(err)
	}
	writeFileT(t, filepath.Join(badSrcDir, "TargetAot.java"), aotBadTargetSrc)
	writeFileT(t, filepath.Join(altSrcDir, "TargetAot.java"), aotAltTargetSrc)
	javac(t, "--release", "21", "-d", badClasses, filepath.Join(badSrcDir, "TargetAot.java"))
	javac(t, "--release", "21", "-d", altClasses, filepath.Join(altSrcDir, "TargetAot.java"))
	manifest := filepath.Join(tmp, "MANIFEST.MF")
	if err := os.WriteFile(manifest, []byte("Manifest-Version: 1.0\nPremain-Class: Agent\nCan-Redefine-Classes: true\nCan-Retransform-Classes: true\n\n"), 0o644); err != nil {
		t.Fatal(err)
	}
	agentJar := filepath.Join(tmp, "agent.jar")
	run(t, agentClasses, "jar", "cfm", agentJar, manifest, "Agent.class", "Agent$1.class")
	opts := filepath.Join(badClasses, "TargetAot.class") + "|" + filepath.Join(altClasses, "TargetAot.class")
	want := run(t, "", "java", "-javaagent:"+agentJar+"="+opts,
		"-cp", mainClasses, "Main")
	if want.code != 0 {
		t.Fatalf("java failed: %s\n%s", want.err, want.out)
	}
	bin := filepath.Join(tmp, "bin")
	built := run(t, "", jc, "build", "-javaagent", agentJar+"="+opts,
		"-cp", mainClasses, "-main", "Main", "-o", bin, mainClasses)
	if built.code != 0 {
		t.Fatalf("jc build failed: %s\n%s", built.err, built.out)
	}
	got := run(t, "", bin)
	if got.code != want.code || got.out != want.out {
		t.Fatalf("AOT instrumentation mismatch\n--- java ---\n%s--- jc (%d) ---\n%s--- stderr ---\n%s",
			want.out, got.code, got.out, got.err)
	}
	for _, line := range []string{
		"aot-modifiable=true", "schema-rejected=true",
		"after-retransform=evil", "after-redefine=alt", "value=alt",
	} {
		if !strings.Contains(got.out, line) {
			t.Fatalf("missing %q in output:\n%s", line, got.out)
		}
	}
}

const aotJvmtiAgentSrc = `#include "jc_jvmti.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static jvmtiEnv *g_env;

static void JNICALL on_cfhl(jvmtiEnv *env, JNIEnv *jni, jclass redef, jobject loader,
                            const char *name, jobject pd, jint len,
                            const unsigned char *data, jint *new_len,
                            unsigned char **new_data) {
  (void)env; (void)jni; (void)redef; (void)loader; (void)pd;
  if (name == NULL || strcmp(name, "TargetAot") != 0) return;
  for (jint i = 0; i + 4 <= len; i++) {
    if (data[i] == 'o' && data[i + 1] == 'r' && data[i + 2] == 'i' && data[i + 3] == 'g') {
      unsigned char *copy = (unsigned char *)malloc((size_t)len);
      memcpy(copy, data, (size_t)len);
      copy[i] = 'e'; copy[i + 1] = 'v'; copy[i + 2] = 'i'; copy[i + 3] = 'l';
      *new_data = copy;
      *new_len = len;
      fprintf(stdout, "jvmti-hook=%s\n", name);
      fflush(stdout);
      return;
    }
  }
}

static void JNICALL on_vm_init(jvmtiEnv *env, JNIEnv *jni, jthread thread) {
  (void)jni; (void)thread;
  jint n = 0;
  jclass *cs = NULL;
  if ((*env)->GetLoadedClasses(env, &n, &cs) != JVMTI_ERROR_NONE) {
    fprintf(stdout, "jvmti-loaded-error\n");
    fflush(stdout);
    return;
  }
  jclass target = NULL;
  for (jint i = 0; i < n && target == NULL; i++) {
    char *sig = NULL;
    if ((*env)->GetClassSignature(env, cs[i], &sig, NULL) == JVMTI_ERROR_NONE && sig != NULL) {
      if (strcmp(sig, "LTargetAot;") == 0) target = cs[i];
      (*env)->Deallocate(env, (unsigned char *)sig);
    }
  }
  if (cs != NULL) (*env)->Deallocate(env, (unsigned char *)cs);
  if (target == NULL) {
    fprintf(stdout, "jvmti-target-missing\n");
    fflush(stdout);
    return;
  }
  jboolean mod = JNI_FALSE;
  (*env)->IsModifiableClass(env, target, &mod);
  fprintf(stdout, "jvmti-modifiable=%d\n", (int)mod);
  jvmtiError err = (*env)->RetransformClasses(env, 1, &target);
  fprintf(stdout, "jvmti-retransform=%d\n", (int)err);
  jboolean mod2 = JNI_FALSE;
  (*env)->IsModifiableClass(env, target, &mod2);
  fprintf(stdout, "jvmti-modifiable-after=%d\n", (int)mod2);
  fflush(stdout);
}

JNIEXPORT jint JNICALL Agent_OnLoad(JavaVM *vm, char *options, void *reserved) {
  (void)options; (void)reserved;
  if ((*vm)->GetEnv(vm, (void **)&g_env, JVMTI_VERSION_1_2) != 0) return -1;
  jvmtiCapabilities caps;
  memset(&caps, 0, sizeof caps);
  caps.can_retransform_classes = 1;
  (*g_env)->AddCapabilities(g_env, &caps);
  jvmtiEventCallbacks cb;
  memset(&cb, 0, sizeof cb);
  cb.VMInit = on_vm_init;
  cb.ClassFileLoadHook = on_cfhl;
  (*g_env)->SetEventCallbacks(g_env, &cb, (jint)sizeof cb);
  (*g_env)->SetEventNotificationMode(g_env, JVMTI_ENABLE, JVMTI_EVENT_VM_INIT, NULL);
  (*g_env)->SetEventNotificationMode(g_env, JVMTI_ENABLE, JVMTI_EVENT_CLASS_FILE_LOAD_HOOK, NULL);
  return 0;
}
`

func TestJVMTIAgentAOTRetransform(t *testing.T) {
	need(t, "javac", "clang")
	jc := buildJC(t)
	tmp := t.TempDir()
	runtimeDir := filepath.Join(repoRoot(t), "runtime")
	agentC := filepath.Join(tmp, "agent.c")
	writeFileT(t, agentC, aotJvmtiAgentSrc)
	agentSo := filepath.Join(tmp, "agent.so")
	cc := run(t, "", "clang", "-shared", "-fPIC", "-I"+runtimeDir, agentC, "-o", agentSo)
	if cc.code != 0 {
		t.Fatalf("clang agent: %s\n%s", cc.err, cc.out)
	}
	mainClasses := filepath.Join(tmp, "main")
	writeFileT(t, filepath.Join(tmp, "TargetAot.java"), aotTargetSrc)
	writeFileT(t, filepath.Join(tmp, "Main.java"), aotMainSrc)
	javac(t, "--release", "21", "-d", mainClasses,
		filepath.Join(tmp, "TargetAot.java"), filepath.Join(tmp, "Main.java"))
	bin := filepath.Join(tmp, "aot-jvmti")
	built := run(t, "", jc, "build", "-agentpath", agentSo,
		"-cp", mainClasses, "-main", "Main", "-o", bin, mainClasses)
	if built.code != 0 {
		t.Fatalf("jc build agentpath: %s\n%s", built.err, built.out)
	}
	got := run(t, "", bin)
	if got.code != 0 {
		t.Fatalf("agent target exited %d\n%s\n%s", got.code, got.out, got.err)
	}
	for _, line := range []string{
		"jvmti-modifiable=1", "jvmti-retransform=0", "jvmti-modifiable-after=1",
		"jvmti-hook=TargetAot", "value=evil",
	} {
		if !strings.Contains(got.out, line) {
			t.Fatalf("missing %q in output:\n%s\nstderr:\n%s", line, got.out, got.err)
		}
	}
}

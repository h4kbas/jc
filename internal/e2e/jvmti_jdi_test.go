package e2e

import (
	"bufio"
	"bytes"
	"encoding/binary"
	"fmt"
	"io"
	"net"
	"os"
	"os/exec"
	"path/filepath"
	"runtime"
	"strconv"
	"strings"
	"sync"
	"testing"
	"time"
)

const nativeAgentSrc = `#include "jc_jvmti.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static jvmtiEnv *g_env;

static void JNICALL on_vm_init(jvmtiEnv *env, JNIEnv *jni, jthread thread) {
  (void)env; (void)jni; (void)thread;
  fprintf(stdout, "vm-init\n");
  fflush(stdout);
}

static void JNICALL on_class_prepare(jvmtiEnv *env, JNIEnv *jni, jthread thread, jclass klass) {
  (void)jni; (void)thread;
  char *sig = NULL;
  if ((*env)->GetClassSignature(env, klass, &sig, NULL) != JVMTI_ERROR_NONE || sig == NULL) return;
  if (strcmp(sig, "LTargetDynamic;") == 0) {
    fprintf(stdout, "prepare=TargetDynamic\n");
    fflush(stdout);
  }
  if (strcmp(sig, "LMain;") == 0) {
    jint n = 0;
    jmethodID *ms = NULL;
    if ((*env)->GetClassMethods(env, klass, &n, &ms) == JVMTI_ERROR_NONE && ms != NULL) {
      for (jint i = 0; i < n; i++) {
        char *name = NULL, *desc = NULL;
        if ((*env)->GetMethodName(env, ms[i], &name, &desc, NULL) != JVMTI_ERROR_NONE) continue;
        if (name && desc && strcmp(name, "work") == 0 && strcmp(desc, "(I)I") == 0) {
          jvmtiError e = (*env)->SetBreakpoint(env, ms[i], 0);
          fprintf(stdout, "set-bp=%s=%d\n", name, (int)e);
          fflush(stdout);
        }
        if (name) (*env)->Deallocate(env, (unsigned char *)name);
        if (desc) (*env)->Deallocate(env, (unsigned char *)desc);
      }
      if (ms) (*env)->Deallocate(env, (unsigned char *)ms);
    }
  }
  (*env)->Deallocate(env, (unsigned char *)sig);
}

static void JNICALL on_cfhl(jvmtiEnv *env, JNIEnv *jni, jclass redef, jobject loader,
                            const char *name, jobject pd, jint len,
                            const unsigned char *data, jint *new_len,
                            unsigned char **new_data) {
  (void)env; (void)jni; (void)redef; (void)loader; (void)pd;
  if (name == NULL || strcmp(name, "TargetDynamic") != 0) return;
  for (jint i = 0; i + 4 <= len; i++) {
    if (data[i] == 'o' && data[i + 1] == 'r' && data[i + 2] == 'i' && data[i + 3] == 'g') {
      unsigned char *copy = (unsigned char *)malloc((size_t)len);
      memcpy(copy, data, (size_t)len);
      copy[i] = 'e'; copy[i + 1] = 'v'; copy[i + 2] = 'i'; copy[i + 3] = 'l';
      *new_data = copy;
      *new_len = len;
      fprintf(stdout, "hook=%s\n", name);
      fflush(stdout);
      return;
    }
  }
}

static void JNICALL on_breakpoint(jvmtiEnv *env, JNIEnv *jni, jthread thread,
                                  jmethodID method, jlocation loc) {
  (void)jni; (void)thread;
  char *name = NULL;
  if ((*env)->GetMethodName(env, method, &name, NULL, NULL) == JVMTI_ERROR_NONE && name) {
    fprintf(stdout, "breakpoint=%s@%lld\n", name, (long long)loc);
    fflush(stdout);
    (*env)->Deallocate(env, (unsigned char *)name);
  }
}

static void JNICALL on_method_entry(jvmtiEnv *env, JNIEnv *jni, jthread thread, jmethodID method) {
  (void)jni; (void)thread;
  char *name = NULL;
  if ((*env)->GetMethodName(env, method, &name, NULL, NULL) == JVMTI_ERROR_NONE && name) {
    if (strcmp(name, "work") == 0) {
      fprintf(stdout, "entry=%s\n", name);
      fflush(stdout);
    }
    (*env)->Deallocate(env, (unsigned char *)name);
  }
}

static void JNICALL on_method_exit(jvmtiEnv *env, JNIEnv *jni, jthread thread,
                                   jmethodID method, jboolean popped, jvalue ret) {
  (void)jni; (void)thread; (void)popped;
  char *name = NULL;
  if ((*env)->GetMethodName(env, method, &name, NULL, NULL) == JVMTI_ERROR_NONE && name) {
    if (strcmp(name, "work") == 0) {
      fprintf(stdout, "exit=%s:%lld\n", name, (long long)ret.j);
      fflush(stdout);
    }
    (*env)->Deallocate(env, (unsigned char *)name);
  }
}

JNIEXPORT jint JNICALL Agent_OnLoad(JavaVM *vm, char *options, void *reserved) {
  (void)reserved;
  fprintf(stdout, "agent-loaded=%s\n", options ? options : "");
  fflush(stdout);
  if ((*vm)->GetEnv(vm, (void **)&g_env, JVMTI_VERSION_1_2) != 0) return -1;
  jvmtiEventCallbacks cb;
  memset(&cb, 0, sizeof cb);
  cb.VMInit = on_vm_init;
  cb.ClassPrepare = on_class_prepare;
  cb.ClassFileLoadHook = on_cfhl;
  cb.Breakpoint = on_breakpoint;
  cb.MethodEntry = on_method_entry;
  cb.MethodExit = on_method_exit;
  (*g_env)->SetEventCallbacks(g_env, &cb, (jint)sizeof cb);
  (*g_env)->SetEventNotificationMode(g_env, JVMTI_ENABLE, JVMTI_EVENT_VM_INIT, NULL);
  (*g_env)->SetEventNotificationMode(g_env, JVMTI_ENABLE, JVMTI_EVENT_CLASS_PREPARE, NULL);
  (*g_env)->SetEventNotificationMode(g_env, JVMTI_ENABLE, JVMTI_EVENT_CLASS_FILE_LOAD_HOOK, NULL);
  (*g_env)->SetEventNotificationMode(g_env, JVMTI_ENABLE, JVMTI_EVENT_BREAKPOINT, NULL);
  (*g_env)->SetEventNotificationMode(g_env, JVMTI_ENABLE, JVMTI_EVENT_METHOD_ENTRY, NULL);
  (*g_env)->SetEventNotificationMode(g_env, JVMTI_ENABLE, JVMTI_EVENT_METHOD_EXIT, NULL);
  return 0;
}
`

const agentMainSrc = `import java.lang.invoke.*;
import java.lang.reflect.*;
import java.nio.file.*;

public class Main {
  static int work(int x) {
    int y = x + 1;
    return y * 2;
  }
  public static void main(String[] a) throws Throwable {
    System.out.println("work=" + work(20));
    byte[] b = Files.readAllBytes(Paths.get(a[0]));
    Class<?> c = MethodHandles.lookup().defineClass(b);
    Object o = c.getDeclaredConstructor().newInstance();
    System.out.println("value=" + c.getMethod("value").invoke(o));
  }
}`

const dynamicTargetSrc = `public class TargetDynamic {
  public String value() { return "orig"; }
}`

func TestJVMTIAgentPathHooks(t *testing.T) {
	need(t, "javac", "clang")
	jc := buildJC(t)
	tmp := t.TempDir()
	runtimeDir := filepath.Join(repoRoot(t), "runtime")
	agentC := filepath.Join(tmp, "agent.c")
	writeFileT(t, agentC, nativeAgentSrc)
	agentSo := filepath.Join(tmp, "agent.so")
	cc := run(t, "", "clang", "-shared", "-fPIC", "-I"+runtimeDir, agentC, "-o", agentSo)
	if cc.code != 0 {
		t.Fatalf("clang agent: %s\n%s", cc.err, cc.out)
	}
	mainClasses := filepath.Join(tmp, "main")
	dynClasses := filepath.Join(tmp, "dyn")
	writeFileT(t, filepath.Join(tmp, "Main.java"), agentMainSrc)
	writeFileT(t, filepath.Join(tmp, "TargetDynamic.java"), dynamicTargetSrc)
	javac(t, "--release", "21", "-d", mainClasses, filepath.Join(tmp, "Main.java"))
	javac(t, "--release", "8", "-d", dynClasses, filepath.Join(tmp, "TargetDynamic.java"))
	bin := filepath.Join(tmp, "agent-target")
	built := run(t, "", jc, "build", "-agentpath", agentSo+"=hello",
		"-main", "Main", "-o", bin, mainClasses)
	if built.code != 0 {
		t.Fatalf("jc build agentpath: %s\n%s", built.err, built.out)
	}
	got := run(t, "", bin, filepath.Join(dynClasses, "TargetDynamic.class"))
	if got.code != 0 {
		t.Fatalf("agent target exited %d\n%s\n%s", got.code, got.out, got.err)
	}
	for _, want := range []string{
		"agent-loaded=hello", "prepare=TargetDynamic", "set-bp=work=0",
		"breakpoint=work@0", "entry=work", "exit=work:42",
		"hook=TargetDynamic", "work=42", "value=evil",
	} {
		if !strings.Contains(got.out, want) {
			t.Fatalf("missing %q in output:\n%s\nstderr:\n%s", want, got.out, got.err)
		}
	}
}

const debugTargetSrc = `public class Target {
    static int work(int x) {
        int y = x + 1;
        return y * 2;
    }
    public static void main(String[] args) {
        System.out.println("start");
        int r = work(20);
        System.out.println("result=" + r);
    }
}`

type targetProc struct {
	cmd    *exec.Cmd
	port   int
	mu     sync.Mutex
	stdout bytes.Buffer
	stderr bytes.Buffer
	outCh  chan string
	done   chan struct{}
}

func (p *targetProc) waitOutput() string {
	<-p.done
	return <-p.outCh
}

func buildDebugTarget(t *testing.T, jc, tmp string) string {
	t.Helper()
	classes := filepath.Join(tmp, "target-classes")
	writeFileT(t, filepath.Join(tmp, "Target.java"), debugTargetSrc)
	javac(t, "-g", "--release", "8", "-d", classes, filepath.Join(tmp, "Target.java"))
	bin := filepath.Join(tmp, "debug-target")
	built := run(t, "", jc, "build",
		"-agentlib", "jdwp=transport=dt_socket,server=y,suspend=y,address=127.0.0.1:0",
		"-main", "Target", "-o", bin, classes)
	if built.code != 0 {
		t.Fatalf("jc build jdwp target: %s\n%s", built.err, built.out)
	}
	return bin
}

func startTarget(t *testing.T, bin string) *targetProc {
	t.Helper()
	cmd := exec.Command(bin)
	stdout, err := cmd.StdoutPipe()
	if err != nil {
		t.Fatal(err)
	}
	stderr, err := cmd.StderrPipe()
	if err != nil {
		t.Fatal(err)
	}
	if err := cmd.Start(); err != nil {
		t.Fatal(err)
	}
	p := &targetProc{cmd: cmd, outCh: make(chan string, 1), done: make(chan struct{})}
	portCh := make(chan int, 1)
	go func() {
		defer close(p.done)
		sc := bufio.NewScanner(stdout)
		var out strings.Builder
		for sc.Scan() {
			out.WriteString(sc.Text())
			out.WriteString("\n")
		}
		p.outCh <- out.String()
	}()
	go func() {
		sc := bufio.NewScanner(stderr)
		for sc.Scan() {
			line := sc.Text()
			p.mu.Lock()
			p.stderr.WriteString(line + "\n")
			p.mu.Unlock()
			if strings.Contains(line, "address:") && p.port == 0 {
				if i := strings.LastIndex(line, ":"); i >= 0 {
					if port, err := strconv.Atoi(strings.TrimSpace(line[i+1:])); err == nil && port > 0 {
						p.port = port
						select {
						case portCh <- port:
						default:
						}
					}
				}
			}
		}
	}()
	select {
	case <-portCh:
	case <-time.After(10 * time.Second):
		_ = cmd.Process.Kill()
		t.Fatalf("target did not report JDWP port; stderr:\n%s", p.stderr.String())
	}
	return p
}

func (p *targetProc) wait(t *testing.T) (string, int) {
	t.Helper()
	done := make(chan error, 1)
	go func() { done <- p.cmd.Wait() }()
	var err error
	select {
	case err = <-done:
	case <-time.After(15 * time.Second):
		_ = p.cmd.Process.Kill()
		<-done
		t.Fatalf("target did not exit; stdout:\n%s\nstderr:\n%s", p.waitOutput(), p.stderr.String())
	}
	out := p.waitOutput()
	code := 0
	if ee, ok := err.(*exec.ExitError); ok {
		code = ee.ExitCode()
	} else if err != nil {
		t.Fatalf("target wait: %v", err)
	}
	return out, code
}

type jdwpPacket struct {
	id     uint32
	flags  byte
	cmdset byte
	cmd    byte
	err    uint16
	data   []byte
}

type jdwpConn struct {
	c      net.Conn
	nextID uint32
	events []jdwpPacket
}

func newJDWPConn(t *testing.T, port int) *jdwpConn {
	t.Helper()
	c, err := net.DialTimeout("tcp", fmt.Sprintf("127.0.0.1:%d", port), 5*time.Second)
	if err != nil {
		t.Fatalf("jdwp dial: %v", err)
	}
	_ = c.SetDeadline(time.Now().Add(15 * time.Second))
	if _, err := c.Write([]byte("JDWP-Handshake")); err != nil {
		t.Fatal(err)
	}
	hs := make([]byte, 14)
	if _, err := io.ReadFull(c, hs); err != nil {
		t.Fatal(err)
	}
	if string(hs) != "JDWP-Handshake" {
		t.Fatalf("bad handshake %q", hs)
	}
	return &jdwpConn{c: c, nextID: 1}
}

func (j *jdwpConn) readPacket() (jdwpPacket, error) {
	var hdr [11]byte
	if _, err := io.ReadFull(j.c, hdr[:]); err != nil {
		return jdwpPacket{}, err
	}
	n := int(binary.BigEndian.Uint32(hdr[0:4]))
	if n < 11 || n > 1<<20 {
		return jdwpPacket{}, fmt.Errorf("bad jdwp length %d", n)
	}
	p := jdwpPacket{
		id:    binary.BigEndian.Uint32(hdr[4:8]),
		flags: hdr[8],
		data:  make([]byte, n-11),
	}
	if p.flags&0x80 != 0 {
		p.err = binary.BigEndian.Uint16(hdr[9:11])
	} else {
		p.cmdset = hdr[9]
		p.cmd = hdr[10]
	}
	if _, err := io.ReadFull(j.c, p.data); err != nil {
		return jdwpPacket{}, err
	}
	return p, nil
}

func (j *jdwpConn) command(cmdset, cmd byte, payload []byte) ([]byte, error) {
	id := j.nextID
	j.nextID++
	var buf bytes.Buffer
	_ = binary.Write(&buf, binary.BigEndian, uint32(11+len(payload)))
	_ = binary.Write(&buf, binary.BigEndian, id)
	buf.WriteByte(0)
	buf.WriteByte(cmdset)
	buf.WriteByte(cmd)
	buf.Write(payload)
	if _, err := j.c.Write(buf.Bytes()); err != nil {
		return nil, err
	}
	for {
		p, err := j.readPacket()
		if err != nil {
			return nil, err
		}
		if p.flags&0x80 == 0 && p.cmdset == 64 && p.cmd == 100 {
			j.events = append(j.events, p)
			continue
		}
		if p.id != id {
			continue
		}
		if p.flags&0x80 == 0 {
			j.events = append(j.events, p)
			continue
		}
		if p.err != 0 {
			return nil, fmt.Errorf("jdwp error %d for %d/%d", p.err, cmdset, cmd)
		}
		return p.data, nil
	}
}

func (j *jdwpConn) nextEvent() (jdwpPacket, error) {
	if len(j.events) > 0 {
		p := j.events[0]
		j.events = j.events[1:]
		return p, nil
	}
	for {
		p, err := j.readPacket()
		if err != nil {
			return jdwpPacket{}, err
		}
		if p.flags&0x80 == 0 && p.cmdset == 64 && p.cmd == 100 {
			return p, nil
		}
	}
}

func readJDWPString(b []byte, off *int) string {
	n := int(binary.BigEndian.Uint32(b[*off : *off+4]))
	*off += 4
	s := string(b[*off : *off+n])
	*off += n
	return s
}

func TestJDWPAttachBreakpointFrames(t *testing.T) {
	need(t, "javac")
	jc := buildJC(t)
	tmp := t.TempDir()
	bin := buildDebugTarget(t, jc, tmp)
	proc := startTarget(t, bin)
	j := newJDWPConn(t, proc.port)
	defer j.c.Close()

	var req bytes.Buffer
	_ = binary.Write(&req, binary.BigEndian, uint32(len("LTarget;")))
	req.WriteString("LTarget;")
	rep, err := j.command(1, 2, req.Bytes())
	if err != nil {
		t.Fatalf("ClassesBySignature: %v", err)
	}
	if len(rep) < 4 {
		t.Fatal("short ClassesBySignature reply")
	}
	off := 0
	classCount := int(binary.BigEndian.Uint32(rep[off : off+4]))
	off += 4
	if classCount == 0 {
		t.Fatal("Target class not found")
	}
	off++ // refTypeTag
	classID := binary.BigEndian.Uint64(rep[off : off+8])

	var mreq bytes.Buffer
	_ = binary.Write(&mreq, binary.BigEndian, classID)
	rep, err = j.command(2, 5, mreq.Bytes())
	if err != nil {
		t.Fatalf("ReferenceType.Methods: %v", err)
	}
	off = 0
	mcount := int(binary.BigEndian.Uint32(rep[off : off+4]))
	off += 4
	var methodID uint64
	for i := 0; i < mcount; i++ {
		mid := binary.BigEndian.Uint64(rep[off : off+8])
		off += 8
		name := readJDWPString(rep, &off)
		sig := readJDWPString(rep, &off)
		off += 4
		if name == "work" && sig == "(I)I" {
			methodID = mid
		}
	}
	if methodID == 0 {
		t.Fatal("Target.work method not found")
	}

	var lreq bytes.Buffer
	_ = binary.Write(&lreq, binary.BigEndian, classID)
	_ = binary.Write(&lreq, binary.BigEndian, methodID)
	rep, err = j.command(6, 1, lreq.Bytes())
	if err != nil {
		t.Fatalf("Method.LineTable: %v", err)
	}
	off = 8 + 8
	nlines := int(binary.BigEndian.Uint32(rep[off : off+4]))
	off += 4
	var locIndex uint64
	for i := 0; i < nlines; i++ {
		bci := binary.BigEndian.Uint64(rep[off : off+8])
		off += 8
		line := int(binary.BigEndian.Uint32(rep[off : off+4]))
		off += 4
		if line == 4 {
			locIndex = bci
		}
	}
	if locIndex == 0 {
		t.Fatal("line 4 location not found in line table")
	}

	var breq bytes.Buffer
	breq.WriteByte(2) // breakpoint event
	breq.WriteByte(2) // suspend all
	_ = binary.Write(&breq, binary.BigEndian, uint32(1))
	breq.WriteByte(7) // location-only modifier
	breq.WriteByte(1) // class tag
	_ = binary.Write(&breq, binary.BigEndian, classID)
	_ = binary.Write(&breq, binary.BigEndian, methodID)
	_ = binary.Write(&breq, binary.BigEndian, locIndex)
	if _, err := j.command(15, 1, breq.Bytes()); err != nil {
		t.Fatalf("EventRequest.Set breakpoint: %v", err)
	}
	if _, err := j.command(1, 9, nil); err != nil { // VM.Resume
		t.Fatalf("VM.Resume: %v", err)
	}

	var threadID uint64
	for {
		ev, err := j.nextEvent()
		if err != nil {
			t.Fatalf("waiting for breakpoint: %v", err)
		}
		d := ev.data
		off = 0
		off++ // suspend policy
		count := int(binary.BigEndian.Uint32(d[off : off+4]))
		off += 4
		for i := 0; i < count; i++ {
			kind := d[off]
			off++
			_ = binary.BigEndian.Uint32(d[off : off+4])
			off += 4
			if kind == 90 { // VMStart
				off += 8
				continue
			}
			if kind == 2 { // Breakpoint
				threadID = binary.BigEndian.Uint64(d[off : off+8])
				off += 8
				off++ // location tag
				_ = binary.BigEndian.Uint64(d[off : off+8])
				off += 8
				mid := binary.BigEndian.Uint64(d[off : off+8])
				off += 8
				idx := binary.BigEndian.Uint64(d[off : off+8])
				off += 8
				if mid != methodID || idx != locIndex {
					t.Fatalf("breakpoint at method %d loc %d, want %d@%d", mid, idx, methodID, locIndex)
				}
				goto gotBreakpoint
			}
			t.Fatalf("unexpected event kind %d", kind)
		}
	}
gotBreakpoint:

	var freq bytes.Buffer
	_ = binary.Write(&freq, binary.BigEndian, threadID)
	rep, err = j.command(11, 6, freq.Bytes())
	if err != nil {
		t.Fatalf("ThreadReference.Frames: %v", err)
	}
	off = 0
	frames := int(binary.BigEndian.Uint32(rep[off : off+4]))
	off += 4
	if frames < 1 {
		t.Fatal("no stack frames returned at breakpoint")
	}
	frameID := binary.BigEndian.Uint64(rep[off : off+8])
	off += 8
	off++ // tag
	_ = binary.BigEndian.Uint64(rep[off : off+8])
	off += 8
	fmid := binary.BigEndian.Uint64(rep[off : off+8])
	off += 8
	fidx := binary.BigEndian.Uint64(rep[off : off+8])
	if fmid != methodID || fidx != locIndex {
		t.Fatalf("frame at %d@%d, want %d@%d", fmid, fidx, methodID, locIndex)
	}
	rep, err = j.command(11, 7, freq.Bytes())
	if err != nil {
		t.Fatalf("ThreadReference.FrameCount: %v", err)
	}
	if cnt := int(binary.BigEndian.Uint32(rep[:4])); cnt != frames {
		t.Fatalf("frame count %d != frames %d", cnt, frames)
	}

	var vreq bytes.Buffer
	_ = binary.Write(&vreq, binary.BigEndian, threadID)
	_ = binary.Write(&vreq, binary.BigEndian, frameID)
	_ = binary.Write(&vreq, binary.BigEndian, uint32(1))
	_ = binary.Write(&vreq, binary.BigEndian, uint32(0)) // local slot 0 = x
	vreq.WriteByte('I')
	rep, err = j.command(16, 1, vreq.Bytes())
	if err != nil {
		t.Fatalf("StackFrame.GetValues: %v", err)
	}
	off = 0
	if n := int(binary.BigEndian.Uint32(rep[off : off+4])); n != 1 {
		t.Fatalf("StackFrame.GetValues count %d", n)
	}
	off += 4
	if rep[off] != 'I' {
		t.Fatalf("value tag %q", rep[off])
	}
	x := int32(binary.BigEndian.Uint32(rep[off+1 : off+5]))
	if x != 20 {
		t.Fatalf("argument x = %d, want 20", x)
	}

	if _, err := j.command(1, 9, nil); err != nil { // VM.Resume
		t.Fatalf("VM.Resume: %v", err)
	}
	out, code := proc.wait(t)
	if code != 0 || !strings.Contains(out, "result=42") {
		t.Fatalf("target exit=%d out=%q stderr=%q", code, out, proc.stderr.String())
	}
}

const jdiClientSrc = `import com.sun.jdi.*;
import com.sun.jdi.connect.*;
import com.sun.jdi.event.*;
import com.sun.jdi.request.*;
import java.util.*;

public class JdiClient {
  public static void main(String[] args) throws Exception {
    VirtualMachineManager vmm = Bootstrap.virtualMachineManager();
    System.out.println("connectors=" + (vmm.allConnectors().size() >= 3));
    List attaching = vmm.attachingConnectors();
    AttachingConnector attach = null;
    for (int i = 0; i < attaching.size(); i++) {
      Object o = attaching.get(i);
      Connector c = (Connector)o;
      if ("com.sun.jdi.SocketAttach".equals(c.name())) attach = (AttachingConnector)o;
    }
    System.out.println("attach=" + (attach != null));
    Map argsMap = attach.defaultArguments();
    Connector.Argument host = (Connector.Argument)argsMap.get("hostname");
    Connector.Argument port = (Connector.Argument)argsMap.get("port");
    host.setValue("127.0.0.1");
    port.setValue(args[0]);
    VirtualMachine vm = attach.attach(argsMap);
    System.out.println("vm=" + vm.name() + ":pop=" + vm.canPopFrames() + ":cp=" + vm.canGetConstantPool());
    List classes = vm.classesByName("Target");
    System.out.println("classes=" + classes.size());
    ReferenceType rt = (ReferenceType)classes.get(0);
    List ms = rt.methodsByName("work");
    Method work = (Method)ms.get(0);
    List locs = work.locationsOfLine(4);
    Location loc = (Location)locs.get(0);
    System.out.println("location=" + loc.method().name() + ":" + loc.lineNumber());
    EventRequestManager erm = vm.eventRequestManager();
    BreakpointRequest bp = erm.createBreakpointRequest(loc);
    bp.setSuspendPolicy(EventRequest.SUSPEND_ALL);
    bp.enable();
    EventQueue q = vm.eventQueue();
    EventSet start = q.remove();
    start.resume();
    BreakpointEvent hit = null;
    for (int i = 0; i < 8 && hit == null; i++) {
      EventSet es = q.remove();
      EventIterator it = es.eventIterator();
      while (it.hasNext()) {
        Event ev = it.nextEvent();
        if (ev instanceof BreakpointEvent) hit = (BreakpointEvent)ev;
      }
      if (hit == null) {
        es.resume();
      } else {
        ThreadReference th = hit.thread();
        System.out.println("bp=" + hit.location().method().name() + ":" + hit.location().lineNumber());
        System.out.println("atbp=" + th.isAtBreakpoint());
        System.out.println("frames=" + th.frameCount());
        StackFrame fr = th.frame(0);
        System.out.println("frame=" + fr.location().method().name() + ":" + fr.location().lineNumber());
        List argv = fr.getArgumentValues();
        System.out.println("arg=" + ((IntegerValue)argv.get(0)).value());
        List vars = fr.visibleVariables();
        System.out.println("vars=" + vars.size());
        String unsupported = "no";
        try { th.ownedMonitors(); } catch (UnsupportedOperationException e) { unsupported = "yes"; }
        System.out.println("owned=" + unsupported);
        es.resume();
      }
    }
    System.out.println("hit=" + (hit != null));
    vm.dispose();
  }
}`

func TestJDIClientAttachBreakpointFrames(t *testing.T) {
	need(t, "javac")
	jc := buildJC(t)
	tmp := t.TempDir()
	targetBin := buildDebugTarget(t, jc, tmp)
	clientClasses := filepath.Join(tmp, "client-classes")
	writeFileT(t, filepath.Join(tmp, "JdiClient.java"), jdiClientSrc)
	javac(t, "--release", "21", "-d", clientClasses, filepath.Join(tmp, "JdiClient.java"))
	clientBin := filepath.Join(tmp, "jdi-client")
	built := run(t, "", jc, "build", "-release", "21", "-main", "JdiClient", "-o", clientBin, clientClasses)
	if built.code != 0 {
		t.Fatalf("jc build jdi client: %s\n%s", built.err, built.out)
	}
	proc := startTarget(t, targetBin)
	got := run(t, "", clientBin, strconv.Itoa(proc.port))
	if got.code != 0 {
		t.Fatalf("jdi client exited %d\nstdout:\n%s\nstderr:\n%s", got.code, got.out, got.err)
	}
	for _, want := range []string{
		"connectors=true", "attach=true", "vm=jc:pop=false:cp=false", "classes=1",
		"location=work:4", "bp=work:4", "atbp=true", "frames=1", "frame=work:4",
		"arg=20", "vars=2", "owned=yes", "hit=true",
	} {
		if !strings.Contains(got.out, want) {
			t.Fatalf("missing %q in JDI output:\n%s\nstderr:\n%s", want, got.out, got.err)
		}
	}
	out, code := proc.wait(t)
	if code != 0 || !strings.Contains(out, "result=42") {
		t.Fatalf("target exit=%d out=%q stderr=%q", code, out, proc.stderr.String())
	}
}

const launchTargetSrc = `import java.io.*;
public class LaunchTarget {
  public static void main(String[] args) throws Exception {
    String marker = System.getProperty("jc.marker");
    if (marker != null) new File(marker).createNewFile();
    System.out.println("prop=" + System.getProperty("jc.prop", ""));
    System.err.println("ERR-READY");
    String line = new BufferedReader(new InputStreamReader(System.in)).readLine();
    System.out.println("in=" + line);
    System.out.println("done");
  }
}`

const launchClientSrc = `import com.sun.jdi.*;
import com.sun.jdi.connect.*;
import java.io.*;
import java.util.*;

public class LaunchClient {
  static String flat(String s) { return s.replace("\n", "|"); }

  static LaunchingConnector launchingConnector() {
    VirtualMachineManager vmm = Bootstrap.virtualMachineManager();
    List launching = vmm.launchingConnectors();
    for (int i = 0; i < launching.size(); i++) {
      LaunchingConnector c = (LaunchingConnector)launching.get(i);
      if ("com.sun.jdi.CommandLineLaunch".equals(c.name())) return c;
    }
    return null;
  }

  static AttachingConnector attachingConnector() {
    List attaching = Bootstrap.virtualMachineManager().attachingConnectors();
    for (int i = 0; i < attaching.size(); i++) {
      AttachingConnector c = (AttachingConnector)attaching.get(i);
      if ("com.sun.jdi.SocketAttach".equals(c.name())) return c;
    }
    return null;
  }

  static Connector.Argument arg(Map m, String name) {
    return (Connector.Argument)m.get(name);
  }

  static VirtualMachine launch(LaunchingConnector lc, String main, String options,
                               String home, String vmexec, String suspend) throws Exception {
    Map m = lc.defaultArguments();
    arg(m, "main").setValue(main);
    arg(m, "options").setValue(options);
    if (!"-".equals(home)) arg(m, "home").setValue(home);
    if (!"-".equals(vmexec)) arg(m, "vmexec").setValue(vmexec);
    arg(m, "suspend").setValue(suspend);
    return lc.launch(m);
  }

  static void run(String[] args) throws Exception {
    String marker = args[1];
    String home = args[2];
    String vmexec = args[3];
    String suspend = args[4];
    String options = args[5];
    LaunchingConnector lc = launchingConnector();
    System.out.println("connector=" + (lc != null));
    VirtualMachine vm = launch(lc, "LaunchTarget", options, home, vmexec, suspend);
    Process p = vm.process();
    System.out.println("process=" + (p != null));
    if ("true".equals(suspend)) {
      Thread.sleep(250);
      System.out.println("preMarker=" + new File(marker).exists());
      vm.resume();
    }
    p.getOutputStream().write("ping\n".getBytes("UTF-8"));
    p.getOutputStream().close();
    String out = flat(new String(p.getInputStream().readAllBytes(), "UTF-8"));
    String err = new String(p.getErrorStream().readAllBytes(), "UTF-8");
    int code = p.waitFor();
    System.out.println("exit=" + code);
    System.out.println("out=" + out);
    System.out.println("errReady=" + err.contains("ERR-READY"));
    System.out.println("marker=" + new File(marker).exists());
    vm.dispose();
  }

  static void fail(String[] args) throws Exception {
    String missingVm = args[1];
    String fakeVm = args[2];
    String pidFile = args[3];
    String closedPort = args[4];
    LaunchingConnector lc = launchingConnector();
    Map m = lc.defaultArguments();
    arg(m, "main").setValue("Nope");
    arg(m, "options").setValue("");
    arg(m, "vmexec").setValue(missingVm);
    try {
      lc.launch(m);
      System.out.println("missingLaunch:none");
    } catch (IOException e) {
      System.out.println("missingLaunch:IOException");
    }

    Map m2 = lc.defaultArguments();
    arg(m2, "main").setValue("Nope");
    arg(m2, "options").setValue("");
    arg(m2, "vmexec").setValue(fakeVm);
    long start = System.currentTimeMillis();
    try {
      lc.launch(m2);
      System.out.println("attachLaunch:none");
    } catch (IOException e) {
      long elapsed = System.currentTimeMillis() - start;
      System.out.println("attachLaunch:IOException:" + (elapsed < 5000));
    }

    Thread.sleep(100);
    boolean alive = false;
    File pf = new File(pidFile);
    if (pf.exists()) {
      BufferedReader r = new BufferedReader(new FileReader(pf));
      long pid = Long.parseLong(r.readLine().trim());
      r.close();
      alive = ProcessHandle.of(pid).map(h -> h.isAlive()).orElse(false);
    }
    System.out.println("fakePidAlive=" + alive);

    AttachingConnector ac = attachingConnector();
    Map ma = ac.defaultArguments();
    arg(ma, "hostname").setValue("127.0.0.1");
    arg(ma, "port").setValue(closedPort);
    try {
      ac.attach(ma);
      System.out.println("attachFail:none");
    } catch (IOException e) {
      System.out.println("attachFail:IOException");
    }
    System.out.println("connected=" + Bootstrap.virtualMachineManager().connectedVirtualMachines().size());
  }

  public static void main(String[] args) throws Exception {
    if ("run".equals(args[0])) run(args);
    else fail(args);
  }
}`

func TestJDIClientCommandLineLaunch(t *testing.T) {
	if runtime.GOOS == "windows" {
		t.Skip("JDI launch uses POSIX process pipes")
	}
	need(t, "javac", "java")
	jc := buildJC(t)
	tmp := t.TempDir()
	classes := filepath.Join(tmp, "classes with spaces")
	if err := os.MkdirAll(classes, 0o755); err != nil {
		t.Fatal(err)
	}
	writeFileT(t, filepath.Join(tmp, "LaunchTarget.java"), launchTargetSrc)
	javac(t, "--release", "17", "-d", classes, filepath.Join(tmp, "LaunchTarget.java"))

	clientClasses := filepath.Join(tmp, "client-classes")
	writeFileT(t, filepath.Join(tmp, "LaunchClient.java"), launchClientSrc)
	javac(t, "--release", "21", "-d", clientClasses, filepath.Join(tmp, "LaunchClient.java"))
	clientBin := filepath.Join(tmp, "launch-client")
	built := run(t, "", jc, "build", "-release", "21", "-main", "LaunchClient", "-o", clientBin, clientClasses)
	if built.code != 0 {
		t.Fatalf("jc build launch client: %s\n%s", built.err, built.out)
	}

	// suspend=false, quoted options splitting, and launched stdio pipes.
	markerFalse := filepath.Join(tmp, "marker-false")
	optsFalse := fmt.Sprintf("-cp \"%s\" -Djc.prop=\"hello world\" -Djc.marker=\"%s\"", classes, markerFalse)
	got := run(t, "", clientBin, "run", markerFalse, "-", "-", "false", optsFalse)
	if got.code != 0 {
		t.Fatalf("launch false exited %d\nstdout:\n%s\nstderr:\n%s", got.code, got.out, got.err)
	}
	for _, want := range []string{
		"connector=true", "process=true", "exit=0",
		"prop=hello world|in=ping|done|", "errReady=true", "marker=true",
	} {
		if !strings.Contains(got.out, want) {
			t.Fatalf("launch false missing %q:\n%s\nstderr:\n%s", want, got.out, got.err)
		}
	}

	// suspend=true: target must not run until resumed, then stdio works.
	markerTrue := filepath.Join(tmp, "marker-true")
	optsTrue := fmt.Sprintf("-cp \"%s\" -Djc.prop=\"hello world\" -Djc.marker=\"%s\"", classes, markerTrue)
	got = run(t, "", clientBin, "run", markerTrue, "-", "-", "true", optsTrue)
	if got.code != 0 {
		t.Fatalf("launch true exited %d\nstdout:\n%s\nstderr:\n%s", got.code, got.out, got.err)
	}
	for _, want := range []string{
		"connector=true", "process=true", "preMarker=false", "exit=0",
		"prop=hello world|in=ping|done|", "errReady=true", "marker=true",
	} {
		if !strings.Contains(got.out, want) {
			t.Fatalf("launch true missing %q:\n%s\nstderr:\n%s", want, got.out, got.err)
		}
	}

	// home-relative vmexec: fake home/bin/java logs that it was selected.
	homeMarker := filepath.Join(tmp, "home-marker")
	fakeHome := filepath.Join(tmp, "fake-jdk")
	realJava, err := exec.LookPath("java")
	if err != nil {
		t.Fatal(err)
	}
	writeFileT(t, filepath.Join(fakeHome, "bin", "java"),
		fmt.Sprintf("#!/bin/sh\necho home-used > %s\nexec %s \"$@\"\n",
			strconv.Quote(homeMarker), strconv.Quote(realJava)))
	if err := os.Chmod(filepath.Join(fakeHome, "bin", "java"), 0o755); err != nil {
		t.Fatal(err)
	}
	markerHome := filepath.Join(tmp, "marker-home")
	optsHome := fmt.Sprintf("-cp \"%s\" -Djc.prop=\"home test\" -Djc.marker=\"%s\"", classes, markerHome)
	got = run(t, "", clientBin, "run", markerHome, fakeHome, "-", "false", optsHome)
	if got.code != 0 {
		t.Fatalf("launch home exited %d\nstdout:\n%s\nstderr:\n%s", got.code, got.out, got.err)
	}
	for _, want := range []string{
		"exit=0", "prop=home test|in=ping|done|", "errReady=true", "marker=true",
	} {
		if !strings.Contains(got.out, want) {
			t.Fatalf("launch home missing %q:\n%s\nstderr:\n%s", want, got.out, got.err)
		}
	}
	if _, err := os.Stat(homeMarker); err != nil {
		t.Fatalf("home/bin/java wrapper was not used: %v", err)
	}

	// Launch cleanup: missing executable fails; failed attach to a spawned
	// child kills and reaps it; attach to a closed port fails cleanly.
	missingVm := filepath.Join(tmp, "missing-vmexec")
	fakeVm := filepath.Join(tmp, "fake-vm.sh")
	fakePid := filepath.Join(tmp, "fake-vm.pid")
	ln, err := net.Listen("tcp", "127.0.0.1:0")
	if err != nil {
		t.Fatal(err)
	}
	closedPort := ln.Addr().(*net.TCPAddr).Port
	_ = ln.Close()
	writeFileT(t, fakeVm, fmt.Sprintf(
		"#!/bin/sh\necho $$ > %s\necho 'Listening for transport dt_socket at address: %d' >&2\nexec sleep 30\n",
		strconv.Quote(fakePid), closedPort))
	if err := os.Chmod(fakeVm, 0o755); err != nil {
		t.Fatal(err)
	}
	got = run(t, "", clientBin, "fail", missingVm, fakeVm, fakePid, strconv.Itoa(closedPort))
	if got.code != 0 {
		t.Fatalf("launch failure mode exited %d\nstdout:\n%s\nstderr:\n%s", got.code, got.out, got.err)
	}
	for _, want := range []string{
		"missingLaunch:IOException", "attachLaunch:IOException:true",
		"fakePidAlive=false", "attachFail:IOException", "connected=0",
	} {
		if !strings.Contains(got.out, want) {
			t.Fatalf("launch failure mode missing %q:\n%s\nstderr:\n%s", want, got.out, got.err)
		}
	}
}

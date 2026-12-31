package e2e

import (
	"bufio"
	"bytes"
	"encoding/binary"
	"encoding/json"
	"fmt"
	"io"
	"net"
	"os"
	"os/exec"
	"path/filepath"
	"reflect"
	"regexp"
	"sort"
	"strconv"
	"strings"
	"sync"
	"testing"
	"time"
)

const (
	mcProbePort    = 25575
	mcProbeSeed    = "123456789"
	mcProbeMotd    = "jc-minecraft-probe"
	mcDefaultStart = 180 * time.Second
)

var (
	mcDoneRE   = regexp.MustCompile(`Done \([0-9.]+s\)! For help, type "help"`)
	mcTimingRE = regexp.MustCompile(`Done \([0-9.]+s\)`)
)

type mcLockedBuffer struct {
	mu sync.Mutex
	b  bytes.Buffer
}

func (b *mcLockedBuffer) Write(p []byte) (int, error) {
	b.mu.Lock()
	defer b.mu.Unlock()
	return b.b.Write(p)
}

func (b *mcLockedBuffer) String() string {
	b.mu.Lock()
	defer b.mu.Unlock()
	return b.b.String()
}

type mcServer struct {
	cmd    *exec.Cmd
	stdin  io.WriteCloser
	output *mcLockedBuffer
	exitCh chan error
	once   sync.Once
}

func (s *mcServer) stop() error {
	s.once.Do(func() {
		if s.stdin != nil {
			_, _ = io.WriteString(s.stdin, "stop\n")
			_ = s.stdin.Close()
		}
		select {
		case <-s.exitCh:
		case <-time.After(30 * time.Second):
			if s.cmd.Process != nil {
				_ = s.cmd.Process.Kill()
			}
			<-s.exitCh
		}
	})
	return nil
}

func (s *mcServer) kill() {
	if s.cmd.Process != nil {
		_ = s.cmd.Process.Kill()
	}
}

func mcWriteProperties(t *testing.T, dir string) {
	t.Helper()
	if err := os.WriteFile(filepath.Join(dir, "eula.txt"), []byte("eula=true\n"), 0o644); err != nil {
		t.Fatal(err)
	}
	props := []string{
		"server-ip=127.0.0.1",
		fmt.Sprintf("server-port=%d", mcProbePort),
		"online-mode=false",
		"level-name=world",
		"level-seed=" + mcProbeSeed,
		"motd=" + mcProbeMotd,
		"max-players=4",
		"view-distance=2",
		"simulation-distance=2",
		"spawn-protection=0",
		"allow-nether=false",
		"spawn-animals=false",
		"spawn-monsters=false",
		"spawn-npcs=false",
		"generate-structures=false",
		"enable-command-block=false",
		"enable-rcon=false",
		"enable-query=false",
		"sync-chunk-writes=false",
	}
	body := strings.Join(props, "\n") + "\n"
	if err := os.WriteFile(filepath.Join(dir, "server.properties"), []byte(body), 0o644); err != nil {
		t.Fatal(err)
	}
}

func mcStartServer(t *testing.T, dir string, timeout time.Duration, name string, args ...string) (*mcServer, string, error) {
	t.Helper()
	mcWriteProperties(t, dir)
	cmd := exec.Command(name, args...)
	cmd.Dir = dir
	cmd.Env = append(os.Environ(), "LC_ALL=C.UTF-8", "LANG=C.UTF-8")
	stdin, err := cmd.StdinPipe()
	if err != nil {
		t.Fatal(err)
	}
	output := &mcLockedBuffer{}
	cmd.Stdout = output
	cmd.Stderr = output
	if err := cmd.Start(); err != nil {
		return nil, "", err
	}
	srv := &mcServer{cmd: cmd, stdin: stdin, output: output, exitCh: make(chan error, 1)}
	go func() { srv.exitCh <- cmd.Wait() }()

	deadline := time.Now().Add(timeout)
	for time.Now().Before(deadline) {
		if m := mcDoneRE.FindString(output.String()); m != "" {
			return srv, mcTimingRE.ReplaceAllString(m, "Done (Xs)"), nil
		}
		select {
		case err := <-srv.exitCh:
			return srv, "", fmt.Errorf("server exited before startup marker: %v\n%s", err, mcOutputTail(output.String()))
		default:
		}
		time.Sleep(100 * time.Millisecond)
	}
	srv.kill()
	return srv, "", fmt.Errorf("timed out after %s waiting for dedicated-server startup marker\n%s", timeout, mcOutputTail(output.String()))
}

func mcOutputTail(s string) string {
	const max = 12000
	if len(s) > max {
		return "...(truncated)...\n" + s[len(s)-max:]
	}
	return s
}

func mcVarInt(v int) []byte {
	u := uint32(v)
	var out []byte
	for {
		b := byte(u & 0x7f)
		u >>= 7
		if u != 0 {
			b |= 0x80
		}
		out = append(out, b)
		if u == 0 {
			return out
		}
	}
}

func mcReadVarInt(r *bufio.Reader) (int, error) {
	var result uint32
	for shift := uint(0); shift < 35; shift += 7 {
		b, err := r.ReadByte()
		if err != nil {
			return 0, err
		}
		result |= uint32(b&0x7f) << shift
		if b&0x80 == 0 {
			return int(int32(result)), nil
		}
	}
	return 0, fmt.Errorf("VarInt too long")
}

func mcReadString(r *bufio.Reader) (string, error) {
	n, err := mcReadVarInt(r)
	if err != nil {
		return "", err
	}
	if n < 0 || n > 1<<20 {
		return "", fmt.Errorf("invalid string length %d", n)
	}
	buf := make([]byte, n)
	if _, err := io.ReadFull(r, buf); err != nil {
		return "", err
	}
	return string(buf), nil
}

// mcStatusPing sends a raw TCP server-list handshake + status request and
// decodes the JSON response. It deliberately uses only net.Conn I/O, not a
// Minecraft client library.
func mcStatusPing(addr string, timeout time.Duration) (map[string]any, error) {
	conn, err := net.DialTimeout("tcp", addr, timeout)
	if err != nil {
		return nil, err
	}
	defer conn.Close()
	_ = conn.SetDeadline(time.Now().Add(timeout))

	var handshake bytes.Buffer
	handshake.Write(mcVarInt(0x00))
	handshake.Write(mcVarInt(767)) // 1.21.x status handshake; vanilla echoes its own version.
	host := []byte("127.0.0.1")
	handshake.Write(mcVarInt(len(host)))
	handshake.Write(host)
	var port [2]byte
	binary.BigEndian.PutUint16(port[:], uint16(mcProbePort))
	handshake.Write(port[:])
	handshake.Write(mcVarInt(1)) // next state: status

	var packet bytes.Buffer
	packet.Write(mcVarInt(handshake.Len()))
	packet.Write(handshake.Bytes())
	if _, err := conn.Write(packet.Bytes()); err != nil {
		return nil, err
	}
	if _, err := conn.Write([]byte{0x01, 0x00}); err != nil { // status request packet
		return nil, err
	}

	r := bufio.NewReader(conn)
	length, err := mcReadVarInt(r)
	if err != nil {
		return nil, err
	}
	if length < 1 || length > 1<<21 {
		return nil, fmt.Errorf("invalid status packet length %d", length)
	}
	body := make([]byte, length)
	if _, err := io.ReadFull(r, body); err != nil {
		return nil, err
	}
	br := bytes.NewReader(body)
	br2 := bufio.NewReader(br)
	packetID, err := mcReadVarInt(br2)
	if err != nil {
		return nil, err
	}
	if packetID != 0 {
		return nil, fmt.Errorf("unexpected status packet id %d", packetID)
	}
	payload, err := mcReadString(br2)
	if err != nil {
		return nil, err
	}
	var decoded map[string]any
	if err := json.Unmarshal([]byte(payload), &decoded); err != nil {
		return nil, fmt.Errorf("decode status JSON %q: %w", payload, err)
	}
	return decoded, nil
}

func mcRun(t *testing.T, timeout time.Duration, dir, name string, args ...string) (string, string, int, error) {
	t.Helper()
	cmd := exec.Command(name, args...)
	if dir != "" {
		cmd.Dir = dir
	}
	var out, errOut strings.Builder
	cmd.Stdout = &out
	cmd.Stderr = &errOut
	if err := cmd.Start(); err != nil {
		return "", "", -1, err
	}
	done := make(chan error, 1)
	go func() { done <- cmd.Wait() }()
	var err error
	select {
	case err = <-done:
	case <-time.After(timeout):
		if cmd.Process != nil {
			_ = cmd.Process.Kill()
		}
		<-done
		return out.String(), errOut.String(), -1, fmt.Errorf("timed out after %s", timeout)
	}
	code := 0
	if err != nil {
		if ee, ok := err.(*exec.ExitError); ok {
			code = ee.ExitCode()
			err = nil
		} else {
			return out.String(), errOut.String(), -1, err
		}
	}
	return out.String(), errOut.String(), code, err
}

func mcEnvDuration(name string, def time.Duration) time.Duration {
	if v := os.Getenv(name); v != "" {
		if secs, err := strconv.Atoi(v); err == nil && secs > 0 {
			return time.Duration(secs) * time.Second
		}
	}
	return def
}

func mcRequireWorkDir(t *testing.T, root string) (string, string) {
	t.Helper()
	work := os.Getenv("MC_WORK_DIR")
	if work == "" {
		work = filepath.Join(root, "build", "minecraft-1.21.11")
	}
	serverJar := filepath.Join(work, "server.jar")
	if st, err := os.Stat(serverJar); err != nil || st.Size() < 1000 {
		t.Skipf("Minecraft server artifacts missing in %s; run scripts/check-minecraft.sh", work)
	}
	libs, err := filepath.Glob(filepath.Join(work, "libs", "*.jar"))
	if err != nil {
		t.Fatal(err)
	}
	if len(libs) == 0 {
		t.Skipf("Minecraft libraries missing in %s; run scripts/check-minecraft.sh", work)
	}
	sort.Strings(libs)
	cp := append([]string{serverJar}, libs...)
	return serverJar, strings.Join(cp, string(os.PathListSeparator))
}

// TestMinecraftServerHeadless boots the pinned official Minecraft 1.21.11
// dedicated server twice with deterministic settings (fixed loopback port,
// offline mode, fixed seed, --nogui): once on HotSpot and once as a native jc
// binary. It compares the dedicated-server startup marker and the raw TCP
// server-list status response JSON. No client or world rendering is involved.
func TestMinecraftServerHeadless(t *testing.T) {
	need(t, "javac", "java")
	root := repoRoot(t)
	serverJar, cp := mcRequireWorkDir(t, root)
	jc := buildJC(t)
	startTimeout := mcEnvDuration("MC_START_TIMEOUT", mcDefaultStart)
	buildTimeout := mcEnvDuration("MC_BUILD_TIMEOUT", 15*time.Minute)
	statusTimeout := mcEnvDuration("MC_STATUS_TIMEOUT", 10*time.Second)

	runServer := func(t *testing.T, name string, args ...string) (string, map[string]any) {
		t.Helper()
		dir := t.TempDir()
		srv, marker, err := mcStartServer(t, dir, startTimeout, name, args...)
		if err != nil {
			t.Fatal(err)
		}
		defer srv.stop()
		status, err := mcStatusPing(net.JoinHostPort("127.0.0.1", strconv.Itoa(mcProbePort)), statusTimeout)
		if err != nil {
			srv.kill()
			t.Fatalf("status ping failed: %v\n%s", err, mcOutputTail(srv.output.String()))
		}
		if err := srv.stop(); err != nil {
			t.Fatal(err)
		}
		return marker, status
	}

	hotspotMarker, hotspotStatus := runServer(t, "java",
		"-Xms128M", "-Xmx512M", "-Djava.awt.headless=true", "-Dfile.encoding=UTF-8",
		"-cp", cp, "net.minecraft.server.Main", "--nogui")

	if os.Getenv("JC_MINECRAFT_JVM_ONLY") == "1" {
		t.Logf("HotSpot startup marker: %s", hotspotMarker)
		t.Logf("HotSpot status JSON: %s", mcJSONString(hotspotStatus))
		return
	}

	tmp := t.TempDir()
	bin := filepath.Join(tmp, "minecraft-server")
	buildOut, buildErr, buildCode, err := mcRun(t, buildTimeout, root, jc,
		"build", "-release", "21", "-cp", cp, "-main", "net.minecraft.server.Main",
		"-o", bin, serverJar)
	if err != nil || buildCode != 0 {
		t.Fatalf("jc build failed for Minecraft native server (exit %d, err=%v)\n%s\n%s", buildCode, err, buildOut, buildErr)
	}

	nativeMarker, nativeStatus := runServer(t, bin, "--nogui")
	if nativeMarker != hotspotMarker {
		t.Fatalf("startup marker mismatch\nHotSpot: %s\nnative:  %s", hotspotMarker, nativeMarker)
	}
	if !reflect.DeepEqual(hotspotStatus, nativeStatus) {
		t.Fatalf("status ping JSON mismatch\nHotSpot: %s\nnative:  %s",
			mcJSONString(hotspotStatus), mcJSONString(nativeStatus))
	}
	t.Logf("matching startup marker: %s", hotspotMarker)
	t.Logf("matching status JSON: %s", mcJSONString(nativeStatus))
}

func mcJSONString(v any) string {
	b, err := json.Marshal(v)
	if err != nil {
		return fmt.Sprintf("%v", v)
	}
	return string(b)
}

package main

import (
	"encoding/binary"
	"fmt"
	"io"
	"net"
	"os"
	"path/filepath"
	"sort"
	"strconv"
	"strings"
	"time"
)

func attachDir() string {
	if d := os.Getenv("JC_ATTACH_DIR"); d != "" {
		return d
	}
	tmp := os.Getenv("TMPDIR")
	if tmp == "" {
		tmp = "/tmp"
	}
	return filepath.Join(tmp, fmt.Sprintf("jc-attach-%d", os.Getuid()))
}

func attachSockPath(id string) string { return filepath.Join(attachDir(), id+".sock") }

func attachConnect(id string) (net.Conn, error) {
	c, err := net.DialTimeout("unix", attachSockPath(id), 3*time.Second)
	if err != nil {
		return nil, err
	}
	_ = c.SetDeadline(time.Now().Add(30 * time.Second))
	return c, nil
}

func writeU32(w io.Writer, v uint32) error {
	var b [4]byte
	binary.BigEndian.PutUint32(b[:], v)
	_, err := w.Write(b[:])
	return err
}

func readU32(r io.Reader) (uint32, error) {
	var b [4]byte
	if _, err := io.ReadFull(r, b[:]); err != nil {
		return 0, err
	}
	return binary.BigEndian.Uint32(b[:]), nil
}

func attachSend(c net.Conn, parts ...string) error {
	if err := writeU32(c, uint32(len(parts))); err != nil {
		return err
	}
	for _, p := range parts {
		if err := writeU32(c, uint32(len(p))); err != nil {
			return err
		}
		if _, err := io.WriteString(c, p); err != nil {
			return err
		}
	}
	return nil
}

func attachResp(c net.Conn) (uint32, string, error) {
	st, err := readU32(c)
	if err != nil {
		return 0, "", err
	}
	n, err := readU32(c)
	if err != nil {
		return 0, "", err
	}
	if n > 1<<27 {
		return 0, "", fmt.Errorf("response too large")
	}
	buf := make([]byte, n)
	if _, err := io.ReadFull(c, buf); err != nil {
		return 0, "", err
	}
	return st, string(buf), nil
}

func attachRequest(id string, parts ...string) (uint32, string, error) {
	c, err := attachConnect(id)
	if err != nil {
		return 1, "", err
	}
	defer c.Close()
	if err := attachSend(c, parts...); err != nil {
		return 1, "", err
	}
	return attachResp(c)
}

func attachDisplay(id string) (string, error) {
	st, resp, err := attachRequest(id, "display")
	if err != nil {
		return "", err
	}
	if st != 0 {
		return "", fmt.Errorf("%s", resp)
	}
	return resp, nil
}

func attachListIDs() []string {
	entries, err := os.ReadDir(attachDir())
	if err != nil {
		return nil
	}
	var ids []string
	for _, e := range entries {
		if e.IsDir() || !strings.HasSuffix(e.Name(), ".sock") {
			continue
		}
		ids = append(ids, strings.TrimSuffix(e.Name(), ".sock"))
	}
	sort.Slice(ids, func(i, j int) bool {
		a, _ := strconv.ParseInt(ids[i], 10, 64)
		b, _ := strconv.ParseInt(ids[j], 10, 64)
		if a == b {
			return ids[i] < ids[j]
		}
		return a < b
	})
	return ids
}

func attachDiag(id, cmd, args string) (int, string, error) {
	st, resp, err := attachRequest(id, "diag", cmd, args)
	if err != nil {
		return 1, "", err
	}
	return int(st), resp, nil
}

func attachStats(id string) (map[string]int64, error) {
	st, resp, err := attachRequest(id, "stats")
	if err != nil {
		return nil, err
	}
	if st != 0 {
		return nil, fmt.Errorf("%s", resp)
	}
	out := map[string]int64{}
	for _, line := range strings.Split(resp, "\n") {
		if i := strings.IndexByte(line, '='); i > 0 {
			v, _ := strconv.ParseInt(strings.TrimSpace(line[i+1:]), 10, 64)
			out[line[:i]] = v
		}
	}
	return out, nil
}

func diagFail(err error) int {
	fmt.Fprintln(os.Stderr, "jc:", err)
	return 1
}

func runJcmd(args []string) int {
	var pid string
	rest := args
	for len(rest) > 0 && strings.HasPrefix(rest[0], "-") {
		switch rest[0] {
		case "-l":
			for _, id := range attachListIDs() {
				if d, err := attachDisplay(id); err == nil {
					fmt.Printf("%s %s\n", id, d)
				}
			}
			return 0
		case "-h", "--help", "-help":
			fmt.Println("usage: jc jcmd [-l] <pid> [command [arguments]]")
			return 0
		default:
			if _, err := strconv.Atoi(rest[0]); err == nil {
				break
			}
			pid = strings.TrimPrefix(rest[0], "-")
			rest = rest[1:]
			if i := strings.IndexByte(pid, '='); i >= 0 {
				pid = pid[:i]
			}
			goto havePID
		}
		rest = rest[1:]
	}
havePID:
	if pid == "" {
		if len(rest) == 0 {
			fmt.Fprintln(os.Stderr, "jc: jcmd: missing pid")
			return 2
		}
		pid = rest[0]
		rest = rest[1:]
	}
	if len(rest) == 0 {
		d, err := attachDisplay(pid)
		if err != nil {
			return diagFail(err)
		}
		fmt.Printf("%s %s\n", pid, d)
		return 0
	}
	cmd := rest[0]
	argstr := strings.Join(rest[1:], " ")
	if cmd == "help" {
		cmd = "help"
	}
	st, out, err := attachDiag(pid, cmd, argstr)
	if err != nil {
		return diagFail(fmt.Errorf("Unable to attach to %s: %v", pid, err))
	}
	if st != 0 {
		fmt.Fprint(os.Stderr, out)
		return 1
	}
	fmt.Print(out)
	return 0
}

func runJstack(args []string) int {
	var pid string
	locks := false
	for _, a := range args {
		if a == "-h" || a == "--help" {
			fmt.Println("usage: jc jstack [-l] <pid>")
			return 0
		}
		if a == "-l" || a == "-locks" || a == "--locks" {
			locks = true
			continue
		}
		if strings.HasPrefix(a, "-") {
			continue
		}
		pid = a
	}
	if pid == "" {
		fmt.Fprintln(os.Stderr, "jc: jstack: missing pid")
		return 2
	}
	arg := ""
	if locks {
		arg = "-l"
	}
	st, out, err := attachDiag(pid, "Thread.print", arg)
	if err != nil {
		return diagFail(fmt.Errorf("Unable to attach to %s: %v", pid, err))
	}
	if st != 0 {
		fmt.Fprint(os.Stderr, out)
		return 1
	}
	fmt.Print(out)
	return 0
}

func runJmap(args []string) int {
	opt := ""
	var pid string
	var dumpFile string
	dumpLive := false
	dump := false
	for _, a := range args {
		switch {
		case a == "-h" || a == "--help":
			fmt.Println("usage: jc jmap [-histo[:live]|-heap|-clstats|-dump:[live,]format=b,file=<file>] <pid>")
			return 0
		case strings.HasPrefix(a, "-histo"):
			opt = "GC.class_histogram"
		case a == "-heap" || a == "-clstats":
			opt = "GC.heap_info"
		case a == "-dump" || strings.HasPrefix(a, "-dump:"):
			dump = true
			spec := strings.TrimPrefix(a, "-dump")
			spec = strings.TrimPrefix(spec, ":")
			for _, kv := range strings.Split(spec, ",") {
				kv = strings.TrimSpace(kv)
				if kv == "" {
					continue
				}
				switch {
				case kv == "live":
					dumpLive = true
				case kv == "all":
					dumpLive = false
				case strings.HasPrefix(kv, "file="):
					dumpFile = strings.TrimPrefix(kv, "file=")
				case strings.HasPrefix(kv, "format="):
					if strings.TrimPrefix(kv, "format=") != "b" {
						fmt.Fprintln(os.Stderr, "jc: jmap: only binary heap dump format b is supported")
						return 2
					}
				default:
					fmt.Fprintf(os.Stderr, "jc: jmap: unsupported dump option %q\n", kv)
					return 2
				}
			}
		case strings.HasPrefix(a, "-"):
			// ignore other flags for compatibility
		default:
			pid = a
		}
	}
	if dump {
		if dumpFile == "" {
			fmt.Fprintln(os.Stderr, "jc: jmap: -dump requires file=<path>")
			return 2
		}
		if pid == "" {
			fmt.Fprintln(os.Stderr, "jc: jmap: missing pid")
			return 2
		}
		argstr := dumpFile
		if dumpLive {
			argstr = "-live " + dumpFile
		}
		st, out, err := attachDiag(pid, "GC.heap_dump", argstr)
		if err != nil {
			return diagFail(fmt.Errorf("Unable to attach to %s: %v", pid, err))
		}
		if st != 0 {
			fmt.Fprint(os.Stderr, out)
			return 1
		}
		fmt.Print(out)
		return 0
	}
	if opt == "" {
		opt = "GC.class_histogram"
	}
	if pid == "" {
		fmt.Fprintln(os.Stderr, "jc: jmap: missing pid")
		return 2
	}
	st, out, err := attachDiag(pid, opt, "")
	if err != nil {
		return diagFail(fmt.Errorf("Unable to attach to %s: %v", pid, err))
	}
	if st != 0 {
		fmt.Fprint(os.Stderr, out)
		return 1
	}
	fmt.Print(out)
	return 0
}

func runJstat(args []string) int {
	opt := "-gcutil"
	var pid string
	for _, a := range args {
		switch {
		case a == "-h" || a == "--help":
			fmt.Println("usage: jc jstat [-class|-compiler|-gc|-gcutil] <pid> [interval [count]]")
			return 0
		case a == "-options":
			fmt.Println("-class\n-compiler\n-gc\n-gcutil")
			return 0
		case strings.HasPrefix(a, "-"):
			opt = a
		default:
			if pid == "" {
				pid = a
			}
		}
	}
	if pid == "" {
		fmt.Fprintln(os.Stderr, "jc: jstat: missing pid")
		return 2
	}
	s, err := attachStats(pid)
	if err != nil {
		return diagFail(fmt.Errorf("Unable to attach to %s: %v", pid, err))
	}
	used := float64(s["heap_used"])
	commit := float64(s["heap_committed"])
	max := float64(s["heap_max"])
	if max <= 0 {
		max = commit
	}
	pct := 0.0
	if commit > 0 {
		pct = used * 100.0 / commit
	}
	uptime := float64(s["uptime"]) / 1000.0
	switch opt {
	case "-class":
		fmt.Println("Loaded  Bytes  Unloaded  Bytes     Time")
		fmt.Printf("%6d %6d %8d %6d %8.2f\n", s["classes"], s["heap_used"], s["classes_unloaded"], 0, uptime)
	case "-compiler":
		fmt.Println("Compiled Failed Invalid   Time   FailedType FailedMethod")
		fmt.Println("       0      0       0   0.00          0 -")
	case "-gc":
		fmt.Println("S0C S1C S0U S1U EC EU OC OU MC MU CCSC CCSU YGC YGCT FGC FGCT CGC CGCT GCT")
		fmt.Printf("0 0 0 0 %.0f %.0f %.0f %.0f 0 0 0 0 0 0.000 0 0.000 0 0.000 %.3f\n",
			commit/2, used, commit, used, uptime)
	case "-gcutil":
		fmt.Println("S0 S1 E O M CCS YGC YGCT FGC FGCT CGC CGCT GCT")
		fmt.Printf("0.00 0.00 0.00 %.2f %.2f 0.00 0 0.000 0 0.000 0 0.000 %.3f\n",
			pct, pct, uptime)
	default:
		fmt.Printf("Unrecognized option: %s\n", opt)
		return 1
	}
	return 0
}

func runJps(args []string) int {
	long := false
	for _, a := range args {
		if a == "-l" || a == "-lm" || a == "-mlv" || a == "-lv" {
			long = true
		}
	}
	_ = long
	for _, id := range attachListIDs() {
		if d, err := attachDisplay(id); err == nil {
			fmt.Printf("%s %s\n", id, d)
		}
	}
	return 0
}

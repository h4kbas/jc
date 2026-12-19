//go:build unix

package e2e

import (
	"strconv"
	"syscall"
	"testing"
)

// freeTCPPort returns an available localhost TCP port without importing net,
// avoiding cgo/external linking in the test binary on macOS.
func freeTCPPort(t *testing.T) string {
	t.Helper()
	fd, err := syscall.Socket(syscall.AF_INET, syscall.SOCK_STREAM, 0)
	if err != nil {
		t.Skipf("cannot create socket: %v", err)
	}
	defer syscall.Close(fd)
	addr := &syscall.SockaddrInet4{Addr: [4]byte{127, 0, 0, 1}}
	if err := syscall.Bind(fd, addr); err != nil {
		t.Skipf("cannot reserve local port: %v", err)
	}
	sa, err := syscall.Getsockname(fd)
	if err != nil {
		t.Fatalf("getsockname: %v", err)
	}
	inet, ok := sa.(*syscall.SockaddrInet4)
	if !ok {
		t.Fatalf("unexpected socket address: %T", sa)
	}
	return strconv.Itoa(inet.Port)
}

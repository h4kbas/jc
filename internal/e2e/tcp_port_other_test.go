//go:build !unix

package e2e

import (
	"os"
	"strconv"
	"testing"
)

func freeTCPPort(t *testing.T) string {
	t.Helper()
	return strconv.Itoa(20000 + os.Getpid()%20000)
}

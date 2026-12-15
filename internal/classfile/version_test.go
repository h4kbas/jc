package classfile

import (
	"encoding/binary"
	"testing"
)

func minimalClass(minor, major uint16) []byte {
	b := make([]byte, 24)
	binary.BigEndian.PutUint32(b[0:], 0xCAFEBABE)
	binary.BigEndian.PutUint16(b[4:], minor)
	binary.BigEndian.PutUint16(b[6:], major)
	binary.BigEndian.PutUint16(b[8:], 1)     // constant_pool_count
	binary.BigEndian.PutUint16(b[10:], 0x21) // access_flags
	// this_class, super_class, interfaces, fields, methods, attributes all 0
	return b
}

func TestClassFileVersionRange(t *testing.T) {
	for major := MinMajorVersion; major <= MaxMajorVersion; major++ {
		c, err := Parse(minimalClass(0, uint16(major)))
		if err != nil {
			t.Fatalf("major %d rejected: %v", major, err)
		}
		if c.Major != uint16(major) || c.IsPreview() {
			t.Fatalf("major %d: got major=%d preview=%v", major, c.Major, c.IsPreview())
		}
	}
	// Java 1.1 used minor version 3 with major 45.
	if _, err := Parse(minimalClass(3, 45)); err != nil {
		t.Fatalf("45.3 rejected: %v", err)
	}
	for _, major := range []uint16{44, 70, 99} {
		if _, err := Parse(minimalClass(0, major)); err == nil {
			t.Fatalf("major %d should be rejected", major)
		}
	}
}

func TestPreviewFlag(t *testing.T) {
	for _, major := range []uint16{56, 61, 65, 69} {
		c, err := Parse(minimalClass(PreviewMinorVersion, major))
		if err != nil {
			t.Fatalf("preview major %d rejected: %v", major, err)
		}
		if !c.IsPreview() {
			t.Fatalf("major %d preview flag not detected", major)
		}
	}
	if _, err := Parse(minimalClass(1, 56)); err == nil {
		t.Fatal("invalid minor version for major 56 should be rejected")
	}
	// Major 55 allows any minor version as a legacy class file, but the
	// preview flag only applies to major 56 and newer.
	c, err := Parse(minimalClass(PreviewMinorVersion, 55))
	if err != nil {
		t.Fatalf("legacy minor for major 55 rejected: %v", err)
	}
	if c.IsPreview() {
		t.Fatal("major 55 minor 0xFFFF must not be reported as preview")
	}
}

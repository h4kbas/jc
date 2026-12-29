package classfile

import (
	"bytes"
	"encoding/binary"
	"strings"
	"testing"
)

func TestDecodeConformanceOpcodes(t *testing.T) {
	t.Run("legacy jsr and ret", func(t *testing.T) {
		ins, err := Decode([]byte{
			OpJsr, 0x00, 0x03,
			OpRet, 0x01,
			OpJsrW, 0x00, 0x00, 0x00, 0x05,
			OpRet, 0x02,
		})
		if err != nil {
			t.Fatal(err)
		}
		if len(ins) != 4 || ins[0].Op != OpJsr || ins[0].Off != 3 ||
			ins[1].Op != OpRet || ins[1].U16 != 1 ||
			ins[2].Op != OpJsrW || ins[2].Off != 10 ||
			ins[3].Op != OpRet || ins[3].U16 != 2 {
			t.Fatalf("unexpected decode: %+v", ins)
		}
	})

	t.Run("wide instructions", func(t *testing.T) {
		ins, err := Decode([]byte{
			OpWide, OpIload, 0x01, 0x2C,
			OpWide, OpIinc, 0x01, 0x2C, 0xFF, 0xFE,
			OpWide, OpRet, 0x01, 0x2D,
		})
		if err != nil {
			t.Fatal(err)
		}
		if len(ins) != 3 {
			t.Fatalf("decoded %d instructions", len(ins))
		}
		if !ins[0].Wide || ins[0].WideOp != OpIload || ins[0].U16 != 300 || ins[0].Len != 4 {
			t.Fatalf("wide iload: %+v", ins[0])
		}
		if !ins[1].Wide || ins[1].WideOp != OpIinc || ins[1].U16 != 300 || ins[1].I16 != -2 || ins[1].Len != 6 {
			t.Fatalf("wide iinc: %+v", ins[1])
		}
		if !ins[2].Wide || ins[2].WideOp != OpRet || ins[2].U16 != 301 || !ins[2].IsReturn() {
			t.Fatalf("wide ret: %+v", ins[2])
		}
	})

	for _, op := range []byte{0xCA, 0xCB, 0xFD, 0xFE, 0xFF} {
		if _, err := Decode([]byte{op}); err == nil || !strings.Contains(err.Error(), "reserved opcode") {
			t.Fatalf("opcode 0x%02x: got %v, want reserved opcode error", op, err)
		}
	}
	if _, err := Decode([]byte{OpWide, OpNop}); err == nil || !strings.Contains(err.Error(), "invalid opcode") {
		t.Fatalf("wide nop: got %v", err)
	}
	if _, err := Decode([]byte{OpInvokeinterface, 0, 1, 0, 0}); err == nil || !strings.Contains(err.Error(), "count is zero") {
		t.Fatalf("invokeinterface zero count: got %v", err)
	}
	if _, err := Decode([]byte{OpInvokeinterface, 0, 1, 1, 1}); err == nil || !strings.Contains(err.Error(), "reserved byte") {
		t.Fatalf("invokeinterface reserved byte: got %v", err)
	}
	if _, err := Decode([]byte{OpInvokedynamic, 0, 1, 0, 1}); err == nil || !strings.Contains(err.Error(), "reserved bytes") {
		t.Fatalf("invokedynamic reserved bytes: got %v", err)
	}
	if ins, err := Decode([]byte{OpInvokedynamic, 0, 1, 0, 0}); err != nil || len(ins) != 1 || ins[0].Len != 5 || ins[0].Idx != 1 {
		t.Fatalf("valid invokedynamic: ins=%+v err=%v", ins, err)
	}
}

func rawPoolClass(major uint16, access uint16, pool []byte, count uint16) []byte {
	var out bytes.Buffer
	out.Write([]byte{0xCA, 0xFE, 0xBA, 0xBE})
	w2 := func(v uint16) {
		var b [2]byte
		binary.BigEndian.PutUint16(b[:], v)
		out.Write(b[:])
	}
	w2(0)
	w2(major)
	w2(count)
	out.Write(pool)
	w2(access)
	w2(0) // this_class
	w2(0) // super_class
	w2(0) // interfaces
	w2(0) // fields
	w2(0) // methods
	w2(0) // attributes
	return out.Bytes()
}

func rawUtf8(s string) []byte {
	return append([]byte{TagUtf8, 0, byte(len(s))}, s...)
}

func TestParseConstantPoolConformance(t *testing.T) {
	t.Run("long and double slots", func(t *testing.T) {
		var pool []byte
		pool = append(pool, rawUtf8("L")...)
		pool = append(pool, TagLong, 0, 0, 0, 0, 1, 2, 3, 4)
		pool = append(pool, TagDouble, 0x3F, 0xF0, 0, 0, 0, 0, 0, 0)
		c, err := Parse(rawPoolClass(52, AccPublic, pool, 6))
		if err != nil {
			t.Fatalf("Parse: %v", err)
		}
		if c.Pool.LongConst(2) != 0x01020304 || c.Pool.Tag(3) != 0 {
			t.Fatalf("long entry/slot: long=%d slot3=%d", c.Pool.LongConst(2), c.Pool.Tag(3))
		}
		if c.Pool.DoubleConst(4) != 1.0 || c.Pool.Tag(5) != 0 {
			t.Fatalf("double entry/slot: double=%v slot5=%d", c.Pool.DoubleConst(4), c.Pool.Tag(5))
		}
	})

	t.Run("long at final pool slot", func(t *testing.T) {
		var pool []byte
		pool = append(pool, rawUtf8("L")...)
		pool = append(pool, TagLong, 0, 0, 0, 0, 0, 0, 0, 1)
		if _, err := Parse(rawPoolClass(52, AccPublic, pool, 3)); err == nil || !strings.Contains(err.Error(), "no second slot") {
			t.Fatalf("got %v, want no second slot error", err)
		}
	})

	t.Run("tag version gating", func(t *testing.T) {
		cases := []struct {
			tag       byte
			major     uint16
			payload   []byte
			errorText string
		}{
			{TagMethodHandle, 50, []byte{6, 0, 1}, "requires class file version 51"},
			{TagMethodType, 50, []byte{0, 1}, "requires class file version 51"},
			{TagInvokeDynamic, 50, []byte{0, 0, 0, 1}, "requires class file version 51"},
			{TagDynamic, 54, []byte{0, 0, 0, 1}, "requires class file version 55"},
			{TagModule, 52, []byte{0, 1}, "requires class file version 53"},
			{TagPackage, 52, []byte{0, 1}, "requires class file version 53"},
		}
		for _, tc := range cases {
			pool := append([]byte{tc.tag}, tc.payload...)
			_, err := Parse(rawPoolClass(tc.major, AccPublic, pool, 2))
			if err == nil || !strings.Contains(err.Error(), tc.errorText) {
				t.Fatalf("tag %d major %d: got %v, want %q", tc.tag, tc.major, err, tc.errorText)
			}
		}
	})

	t.Run("module and package tags", func(t *testing.T) {
		var pool []byte
		pool = append(pool, rawUtf8("m")...)
		pool = append(pool, TagModule, 0, 1)
		pool = append(pool, rawUtf8("p")...)
		pool = append(pool, TagPackage, 0, 3)
		if _, err := Parse(rawPoolClass(63, AccPublic, pool, 5)); err == nil || !strings.Contains(err.Error(), "outside a module class") {
			t.Fatalf("ordinary class: got %v", err)
		}
		c, err := Parse(rawPoolClass(63, AccModule, pool, 5))
		if err != nil {
			t.Fatalf("module class rejected: %v", err)
		}
		if c.Pool.Tag(2) != TagModule || c.Pool.Tag(4) != TagPackage {
			t.Fatalf("module/package entries missing: %+v", c.Pool)
		}
	})

	t.Run("invalid references and method handle", func(t *testing.T) {
		// Class entry pointing at an Integer instead of Utf8.
		var pool []byte
		pool = append(pool, TagInteger, 0, 0, 0, 7)
		pool = append(pool, TagClass, 0, 1)
		if _, err := Parse(rawPoolClass(52, AccPublic, pool, 3)); err == nil || !strings.Contains(err.Error(), "non-Utf8") {
			t.Fatalf("bad class reference: got %v", err)
		}

		// MethodHandle kind 0 is invalid.
		pool = nil
		pool = append(pool, rawUtf8("java/lang/Object")...)
		pool = append(pool, TagClass, 0, 1)
		pool = append(pool, rawUtf8("<init>")...)
		pool = append(pool, rawUtf8("()V")...)
		pool = append(pool, TagNameAndType, 0, 3, 0, 4)
		pool = append(pool, TagMethodref, 0, 2, 0, 5)
		pool = append(pool, TagMethodHandle, 0, 0, 6)
		if _, err := Parse(rawPoolClass(52, AccPublic, pool, 8)); err == nil || !strings.Contains(err.Error(), "invalid kind") {
			t.Fatalf("bad method handle kind: got %v", err)
		}

		// Kind 6 may reference an interface method (interface static method / lambda).
		pool = nil
		pool = append(pool, rawUtf8("demo/Iface")...)
		pool = append(pool, TagClass, 0, 1)
		pool = append(pool, rawUtf8("lambda$run$0")...)
		pool = append(pool, rawUtf8("()V")...)
		pool = append(pool, TagNameAndType, 0, 3, 0, 4)
		pool = append(pool, TagInterfaceMethodref, 0, 2, 0, 5)
		pool = append(pool, TagMethodHandle, 0, 6, 6)
		if _, err := Parse(rawPoolClass(52, AccPublic, pool, 8)); err != nil {
			t.Fatalf("kind 6 interface method handle rejected: %v", err)
		}
	})
}

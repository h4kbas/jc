package compile

import (
	"bytes"
	"testing"
)

func TestVerifyLegacySubroutines(t *testing.T) {
	// jsr target 4; return; astore_1; ret 1.
	code := []byte{0xA8, 0x00, 0x04, 0xB1, 0x4C, 0xA9, 0x01}

	t.Run("legacy version 49", func(t *testing.T) {
		b := newTestClass(49)
		cf, m := b.build(t, "T", []testMethod{{
			access: 0x0009, name: "main", desc: "([Ljava/lang/String;)V",
			maxStack: 1, maxLocals: 2, code: code,
		}})
		if _, err := analyzeMethod(t, cf, m); err != nil {
			t.Fatalf("Analyze: %v", err)
		}
	})

	t.Run("version 50 with stackmap still uses legacy inference for jsr", func(t *testing.T) {
		b := newTestClass(50)
		cf, m := b.build(t, "T", []testMethod{{
			access: 0x0009, name: "main", desc: "([Ljava/lang/String;)V",
			maxStack: 1, maxLocals: 2, code: code, stackmap: smData(),
		}})
		if _, err := analyzeMethod(t, cf, m); err != nil {
			t.Fatalf("Analyze: %v", err)
		}
	})

	t.Run("modern version rejects jsr", func(t *testing.T) {
		b := newTestClass(52)
		cf, m := b.build(t, "T", []testMethod{{
			access: 0x0009, name: "main", desc: "([Ljava/lang/String;)V",
			maxStack: 1, maxLocals: 2, code: code,
		}})
		wantVerifyError(t, cf, m, "jsr/ret instructions are not allowed")
	})

	t.Run("ret without return address", func(t *testing.T) {
		b := newTestClass(49)
		cf, m := b.build(t, "T", []testMethod{{
			access: 0x0009, name: "main", desc: "([Ljava/lang/String;)V",
			maxStack: 1, maxLocals: 2, code: []byte{0xA9, 0x01, 0xB1},
		}})
		wantVerifyError(t, cf, m, "ret expects returnAddress")
	})

	t.Run("wide ret", func(t *testing.T) {
		wideCode := []byte{0xA8, 0x00, 0x04, 0xB1, 0xC4, 0x3A, 0x01, 0x2C, 0xC4, 0xA9, 0x01, 0x2C}
		// jsr target 4; return; wide astore 300; wide ret 300.
		b := newTestClass(49)
		cf, m := b.build(t, "T", []testMethod{{
			access: 0x0009, name: "main", desc: "([Ljava/lang/String;)V",
			maxStack: 1, maxLocals: 301, code: wideCode,
		}})
		if _, err := analyzeMethod(t, cf, m); err != nil {
			t.Fatalf("Analyze wide ret: %v", err)
		}
	})
}

func TestVerifyInvokeinterfaceCount(t *testing.T) {
	t.Run("valid receiver and category-2 arguments", func(t *testing.T) {
		b := newTestClass(52)
		ref := b.interfaceMethodRef("I", "m", "(JD)V")
		code := []byte{0x01, 0x09, 0x0E, 0xB9, byte(ref >> 8), byte(ref), 0x05, 0x00, 0xB1}
		// aconst_null; lconst_0; dconst_0; invokeinterface I.m(JD)V count=5; return
		cf, m := b.build(t, "T", []testMethod{{
			access: 0x0009, name: "f", desc: "()V",
			maxStack: 5, maxLocals: 0, code: code,
		}})
		if _, err := analyzeMethod(t, cf, m); err != nil {
			t.Fatalf("Analyze: %v", err)
		}
	})

	t.Run("mismatched count rejected", func(t *testing.T) {
		b := newTestClass(52)
		ref := b.interfaceMethodRef("java/util/List", "size", "()I")
		code := []byte{0x01, 0xB9, byte(ref >> 8), byte(ref), 0x02, 0x00, 0x57, 0xB1}
		// aconst_null; invokeinterface List.size()I count=2; pop; return
		cf, m := b.build(t, "T", []testMethod{{
			access: 0x0009, name: "f", desc: "()V",
			maxStack: 1, maxLocals: 0, code: code,
		}})
		_, err := analyzeMethod(t, cf, m)
		if err == nil || !bytes.Contains([]byte(err.Error()), []byte("invokeinterface count 2")) {
			t.Fatalf("got %v, want invokeinterface count error", err)
		}
	})
}

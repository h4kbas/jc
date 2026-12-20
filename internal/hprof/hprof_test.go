package hprof

import (
	"bytes"
	"encoding/binary"
	"fmt"
	"io"
	"strings"
	"testing"
)

func TestWriteParseRoundTrip(t *testing.T) {
	for _, idSize := range []int{4, 8} {
		t.Run(fmt.Sprintf("id%d", idSize), func(t *testing.T) {
			const (
				objClassID   = uint64(0x100)
				strClassID   = uint64(0x101)
				pointClassID = uint64(0x102)
				arrClassID   = uint64(0x103)

				classNameObj    = uint64(0x1001)
				classNameStr    = uint64(0x1002)
				classNamePoint  = uint64(0x1003)
				classNameArr    = uint64(0x1004)
				fieldValueID    = uint64(0x1005)
				fieldHashID     = uint64(0x1006)
				fieldXID        = uint64(0x1007)
				fieldYID        = uint64(0x1008)
				frameMethodName = uint64(0x1010)
				frameMethodSig  = uint64(0x1011)
				frameSourceFile = uint64(0x1012)
				threadNameID    = uint64(0x1020)
				groupNameID     = uint64(0x1021)
				parentGroupID   = uint64(0x1022)

				pointInstID = uint64(0x200)
				objArrID    = uint64(0x300)
				intArrID    = uint64(0x400)
				byteArrID   = uint64(0x401)
				frame1ID    = uint64(0x500)
				frame2ID    = uint64(0x501)
			)

			orig := &Dump{
				Header: Header{Version: MagicV102, IDSize: idSize, Timestamp: 0x0102030405060708},
				Strings: map[uint64]string{
					classNameObj:    "java/lang/Object",
					classNameStr:    "java/lang/String",
					classNamePoint:  "test/Point",
					classNameArr:    "[Ljava/lang/Object;",
					fieldValueID:    "value",
					fieldHashID:     "hash",
					fieldXID:        "x",
					fieldYID:        "y",
					frameMethodName: "run",
					frameMethodSig:  "()V",
					frameSourceFile: "Point.java",
					threadNameID:    "worker-1",
					groupNameID:     "main",
					parentGroupID:   "system",
				},
				Classes: []*Class{
					{
						Serial: 1, ID: objClassID, NameID: classNameObj, Name: "java/lang/Object",
					},
					{
						Serial: 2, ID: strClassID, NameID: classNameStr, Name: "java/lang/String",
						SuperID: objClassID, InstanceSize: 16,
						Fields: []Field{
							{NameID: fieldValueID, Name: "value", Type: 2},
							{NameID: fieldHashID, Name: "hash", Type: 10},
						},
					},
					{
						Serial: 3, ID: pointClassID, NameID: classNamePoint, Name: "test/Point",
						SuperID: objClassID, InstanceSize: 12,
						Fields: []Field{
							{NameID: fieldXID, Name: "x", Type: 10},
							{NameID: fieldYID, Name: "y", Type: 11},
						},
					},
					{
						Serial: 4, ID: arrClassID, NameID: classNameArr, Name: "[Ljava/lang/Object;",
						SuperID: objClassID, InstanceSize: 0,
					},
				},
				Instances: []*Instance{
					{
						ID: pointInstID, ClassID: pointClassID,
						Data: []byte{0, 0, 0, 7, 0, 0, 0, 0, 0, 0, 0, 9},
					},
				},
				ObjectArrays: []*ObjectArray{
					{ID: objArrID, ClassID: arrClassID, Elements: []uint64{pointInstID, 0, intArrID}},
				},
				PrimArrays: []*PrimitiveArray{
					{ID: intArrID, Type: 10, Length: 3, Data: []byte{0, 0, 0, 1, 0, 0, 0, 2, 0, 0, 0, 3}},
					{ID: byteArrID, Type: 8, Length: 4, Data: []byte{1, 2, 3, 4}},
				},
				Roots: []Root{
					{Type: SubRootThreadObj, ID: objArrID, ThreadSerial: 1, FrameNum: 2},
					{Type: SubRootStickyClass, ID: pointClassID},
					{Type: SubRootJNIGlobal, ID: intArrID, Extra: 0x201},
					{Type: SubRootJNILocal, ID: pointInstID, ThreadSerial: 1, FrameNum: 3},
					{Type: SubRootJavaFrame, ID: pointInstID, ThreadSerial: 1, FrameNum: 4},
					{Type: SubRootNativeStack, ID: pointInstID, ThreadSerial: 1},
					{Type: SubRootThreadBlock, ID: pointInstID, ThreadSerial: 1},
					{Type: SubRootMonitorUsed, ID: byteArrID},
					{Type: SubRootUnknown, ID: objClassID},
				},
				StackFrames: map[uint64]*StackFrame{
					frame1ID: {
						ID: frame1ID, MethodNameID: frameMethodName, MethodName: "run",
						MethodSigID: frameMethodSig, MethodSig: "()V",
						SourceFileID: frameSourceFile, SourceFile: "Point.java",
						ClassSerial: 3, Line: 42,
					},
					frame2ID: {
						ID: frame2ID, MethodNameID: frameMethodName, MethodName: "run",
						MethodSigID: frameMethodSig, MethodSig: "()V",
						SourceFileID: frameSourceFile, SourceFile: "Point.java",
						ClassSerial: 3, Line: 17,
					},
				},
				StackTraces: map[uint32]*StackTrace{
					1: {Serial: 1, ThreadSerial: 1, Frames: []uint64{frame1ID, frame2ID}},
				},
				Threads: []*Thread{
					{
						Serial: 1, ObjectID: objArrID, TraceSerial: 1,
						NameID: threadNameID, Name: "worker-1",
						GroupNameID: groupNameID, GroupName: "main",
						ParentGroupID: parentGroupID, ParentGroupName: "system",
					},
				},
				Summary: &HeapSummary{
					LiveBytes: 100, LiveInstances: 2, AllocBytes: 200, AllocInstances: 3,
				},
			}

			var buf bytes.Buffer
			if err := Write(&buf, orig); err != nil {
				t.Fatalf("Write: %v", err)
			}
			data := buf.Bytes()

			d, err := Parse(data)
			if err != nil {
				t.Fatalf("Parse: %v", err)
			}
			if d.Header.Version != MagicV102 {
				t.Fatalf("version = %q, want %q", d.Header.Version, MagicV102)
			}
			if d.Header.IDSize != idSize {
				t.Fatalf("id size = %d, want %d", d.Header.IDSize, idSize)
			}
			if d.Header.Timestamp != orig.Header.Timestamp {
				t.Fatalf("timestamp = %#x, want %#x", d.Header.Timestamp, orig.Header.Timestamp)
			}
			if len(d.Classes) != 4 {
				t.Fatalf("classes = %d, want 4", len(d.Classes))
			}
			if d.Strings[classNamePoint] != "test/Point" {
				t.Fatalf("string = %q", d.Strings[classNamePoint])
			}
			point := d.ClassesByID[pointClassID]
			if point == nil || point.Name != "test/Point" || point.SuperID != objClassID {
				t.Fatalf("point class = %+v", point)
			}
			if len(point.Fields) != 2 || point.Fields[0].Name != "x" || point.Fields[1].Name != "y" ||
				point.Fields[0].Type != 10 || point.Fields[1].Type != 11 {
				t.Fatalf("point fields = %+v", point.Fields)
			}
			if d.ClassesBySer[3] != point {
				t.Fatalf("classesBySer[3] = %+v", d.ClassesBySer[3])
			}
			if len(d.Instances) != 1 {
				t.Fatalf("instances = %d, want 1", len(d.Instances))
			}
			inst := d.InstancesByID[pointInstID]
			if inst == nil || inst.Class != point || !bytes.Equal(inst.Data, orig.Instances[0].Data) {
				t.Fatalf("instance = %+v", inst)
			}
			if len(d.ObjectArrays) != 1 || d.ObjectArrays[0].Class == nil ||
				d.ObjectArrays[0].Class.ID != arrClassID || len(d.ObjectArrays[0].Elements) != 3 ||
				d.ObjectArrays[0].Elements[0] != pointInstID || d.ObjectArrays[0].Elements[1] != 0 ||
				d.ObjectArrays[0].Elements[2] != intArrID {
				t.Fatalf("object arrays = %+v", d.ObjectArrays)
			}
			if len(d.PrimArrays) != 2 {
				t.Fatalf("primitive arrays = %d, want 2", len(d.PrimArrays))
			}
			if a := d.PrimArrays[0]; a.ID != intArrID || a.Type != 10 || a.Length != 3 ||
				!bytes.Equal(a.Data, orig.PrimArrays[0].Data) {
				t.Fatalf("int array = %+v", a)
			}
			if a := d.PrimArrays[1]; a.ID != byteArrID || a.Type != 8 || a.Length != 4 ||
				!bytes.Equal(a.Data, orig.PrimArrays[1].Data) {
				t.Fatalf("byte array = %+v", a)
			}
			if len(d.Roots) != len(orig.Roots) {
				t.Fatalf("roots = %d, want %d", len(d.Roots), len(orig.Roots))
			}
			for i, want := range orig.Roots {
				if got := d.Roots[i]; got != want {
					t.Fatalf("root[%d] = %+v, want %+v", i, got, want)
				}
			}
			if len(d.StackFrames) != 2 {
				t.Fatalf("stack frames = %d, want 2", len(d.StackFrames))
			}
			f := d.StackFrames[frame1ID]
			if f == nil || f.MethodName != "run" || f.MethodSig != "()V" ||
				f.SourceFile != "Point.java" || f.ClassSerial != 3 || f.Line != 42 {
				t.Fatalf("stack frame = %+v", f)
			}
			st := d.StackTraces[1]
			if st == nil || len(st.Frames) != 2 || st.Frames[0] != frame1ID || st.Frames[1] != frame2ID {
				t.Fatalf("stack trace = %+v", st)
			}
			if len(d.Threads) != 1 {
				t.Fatalf("threads = %d, want 1", len(d.Threads))
			}
			if th := d.Threads[0]; th.Name != "worker-1" || th.GroupName != "main" ||
				th.ParentGroupName != "system" || th.ObjectID != objArrID || th.TraceSerial != 1 {
				t.Fatalf("thread = %+v", th)
			}
			if d.Summary == nil || *d.Summary != *orig.Summary {
				t.Fatalf("summary = %+v, want %+v", d.Summary, orig.Summary)
			}
			for _, tag := range []uint8{TagUTF8, TagLoadClass, TagStackFrame, TagStackTrace, TagStartThread, TagHeapSummary, TagHeapDumpSeg, TagHeapDumpEnd} {
				if d.RecordCounts[tag] == 0 {
					t.Fatalf("missing record tag 0x%02x in %v", tag, d.RecordCounts)
				}
			}

			fromReader, err := Read(bytes.NewReader(data))
			if err != nil {
				t.Fatalf("Read: %v", err)
			}
			if len(fromReader.Classes) != len(d.Classes) || len(fromReader.Instances) != len(d.Instances) {
				t.Fatalf("Read mismatch: %+v", fromReader)
			}
		})
	}
}

func TestWriteDefaultsHeader(t *testing.T) {
	var buf bytes.Buffer
	if err := Write(&buf, &Dump{}); err != nil {
		t.Fatalf("Write: %v", err)
	}
	d, err := Parse(buf.Bytes())
	if err != nil {
		t.Fatalf("Parse: %v", err)
	}
	if d.Header.Version != MagicV102 || d.Header.IDSize != 8 {
		t.Fatalf("header = %+v", d.Header)
	}
	if len(d.Classes) != 0 || len(d.Roots) != 0 {
		t.Fatalf("unexpected contents: %+v", d)
	}
}

func TestParseClassDumpStaticsAndConstantPool(t *testing.T) {
	const idSize = 8
	var b bytes.Buffer
	b.WriteString(MagicV102)
	b.WriteByte(0)
	writeTestU32(&b, idSize)
	writeTestU64(&b, 123)

	record := func(tag byte, body []byte) {
		b.WriteByte(tag)
		writeTestU32(&b, 0)
		writeTestU32(&b, uint32(len(body)))
		b.Write(body)
	}
	utf8Record := func(id uint64, s string) {
		var body bytes.Buffer
		writeTestID(&body, id, idSize)
		body.WriteString(s)
		record(TagUTF8, body.Bytes())
	}
	utf8Record(1, "StaticProbe")
	utf8Record(2, "foo")
	utf8Record(3, "bar")

	var load bytes.Buffer
	writeTestU32(&load, 7)
	writeTestID(&load, 0x10, idSize)
	writeTestU32(&load, 0)
	writeTestID(&load, 1, idSize)
	record(TagLoadClass, load.Bytes())

	var heap bytes.Buffer
	heap.WriteByte(SubClassDump)
	writeTestID(&heap, 0x10, idSize)
	writeTestU32(&heap, 0)
	writeTestID(&heap, 0, idSize)
	writeTestID(&heap, 0, idSize)
	writeTestID(&heap, 0, idSize)
	writeTestID(&heap, 0, idSize)
	writeTestID(&heap, 0, idSize)
	writeTestID(&heap, 0, idSize)
	writeTestU32(&heap, 4)
	writeTestU16(&heap, 1) // constant pool count
	writeTestU16(&heap, 1) // constant pool index
	heap.WriteByte(10)     // int
	writeTestU32(&heap, 7)
	writeTestU16(&heap, 1) // static field count
	writeTestID(&heap, 2, idSize)
	heap.WriteByte(10) // int
	writeTestU32(&heap, 42)
	writeTestU16(&heap, 1) // instance field count
	writeTestID(&heap, 3, idSize)
	heap.WriteByte(8) // byte
	record(TagHeapDumpSeg, heap.Bytes())
	record(TagHeapDumpEnd, nil)

	d, err := Parse(b.Bytes())
	if err != nil {
		t.Fatalf("Parse: %v", err)
	}
	c := d.ClassesByID[0x10]
	if c == nil || c.Name != "StaticProbe" || c.Serial != 7 {
		t.Fatalf("class = %+v", c)
	}
	if len(c.ConstantPool) != 7 || binary.BigEndian.Uint16(c.ConstantPool[:2]) != 1 ||
		c.ConstantPool[2] != 10 || binary.BigEndian.Uint32(c.ConstantPool[3:]) != 7 {
		t.Fatalf("constant pool = %v", c.ConstantPool)
	}
	if len(c.StaticFields) != 1 {
		t.Fatalf("static fields = %+v", c.StaticFields)
	}
	sf := c.StaticFields[0]
	if sf.Name != "foo" || sf.Type != 10 || len(sf.Value) != 4 || binary.BigEndian.Uint32(sf.Value) != 42 {
		t.Fatalf("static field = %+v", sf)
	}
	if len(c.Fields) != 1 || c.Fields[0].Name != "bar" || c.Fields[0].Type != 8 || c.InstanceFieldSz != 1 {
		t.Fatalf("fields = %+v size=%d", c.Fields, c.InstanceFieldSz)
	}
}

func TestParseErrors(t *testing.T) {
	validHeader := func(idSize uint32) []byte {
		var b bytes.Buffer
		b.WriteString(MagicV102)
		b.WriteByte(0)
		writeTestU32(&b, idSize)
		writeTestU64(&b, 0)
		return b.Bytes()
	}
	withRecord := func(tag byte, body []byte) []byte {
		b := append([]byte(nil), validHeader(8)...)
		b = append(b, tag)
		b = append(b, make([]byte, 8)...)
		binary.BigEndian.PutUint32(b[len(b)-4:], uint32(len(body)))
		return append(b, body...)
	}

	cases := []struct {
		name string
		data []byte
	}{
		{"missing terminator", []byte("JAVA PROFILE 1.0.2")},
		{"bad header", []byte("NOT HPROF\x00" + string(make([]byte, 12)))},
		{"truncated header", []byte("JAVA PROFILE 1.0.2\x00\x00\x00")},
		{"bad id size", append([]byte("JAVA PROFILE 1.0.2\x00"), []byte{0, 0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0}...)},
		{"truncated record", append(validHeader(8), 1, 0, 0, 0)},
		{"empty utf8 body", withRecord(TagUTF8, nil)},
		{"unknown heap subrecord", withRecord(TagHeapDumpSeg, []byte{0x99})},
		{"truncated id", withRecord(TagUTF8, []byte{0, 0, 0})},
		{"bad stack trace count", withRecord(TagStackTrace, []byte{0, 0, 0, 1, 0, 0, 0, 1, 0xff, 0xff, 0xff, 0xff})},
		{"bad primitive array type", withRecord(TagHeapDumpSeg, func() []byte {
			var body bytes.Buffer
			body.WriteByte(SubPrimArrayDump)
			writeTestID(&body, 1, 8)
			writeTestU32(&body, 0)
			writeTestU32(&body, 1)
			body.WriteByte(0x7f)
			return body.Bytes()
		}())},
	}
	for _, tc := range cases {
		t.Run(tc.name, func(t *testing.T) {
			if d, err := Parse(tc.data); err == nil {
				t.Fatalf("Parse succeeded, want error: %+v", d)
			}
		})
	}
}

func TestDumpHelpers(t *testing.T) {
	d := &Dump{
		Strings:      map[uint64]string{1: "name"},
		ClassesByID:  map[uint64]*Class{0x10: {ID: 0x10, Name: "C"}},
		Classes:      []*Class{{ID: 0x10, Name: "C"}},
		Instances:    []*Instance{{ID: 1}},
		ObjectArrays: []*ObjectArray{{ID: 2}},
		PrimArrays:   []*PrimitiveArray{{ID: 3}},
		Roots:        []Root{{Type: SubRootStickyClass, ID: 0x10}},
		Summary:      &HeapSummary{LiveBytes: 5, LiveInstances: 1},
	}
	if got := d.String(1); got != "name" {
		t.Fatalf("String() = %q", got)
	}
	if got := d.ClassName(0x10); got != "C" {
		t.Fatalf("ClassName() = %q", got)
	}
	if got := d.ClassName(0x99); got != "" {
		t.Fatalf("ClassName(missing) = %q", got)
	}
	text := d.SummaryText()
	for _, want := range []string{
		"classes=1 instances=1 object_arrays=1 primitive_arrays=1 roots=1 strings=1",
		"live_bytes=5 live_instances=1",
	} {
		if !strings.Contains(text, want) {
			t.Fatalf("SummaryText() = %q, missing %q", text, want)
		}
	}
	if d.SummaryString() != text {
		t.Fatalf("SummaryString() != SummaryText()")
	}
	if TypeSize(10) != 4 || TypeSize(2) != 8 || TypeSize(99) != 0 {
		t.Fatalf("TypeSize unexpected")
	}
	if err := Write(io.Discard, nil); err == nil {
		t.Fatalf("Write(nil) succeeded")
	}
}

func writeTestU16(b *bytes.Buffer, v uint16) {
	b.WriteByte(byte(v >> 8))
	b.WriteByte(byte(v))
}

func writeTestU32(b *bytes.Buffer, v uint32) {
	var p [4]byte
	binary.BigEndian.PutUint32(p[:], v)
	b.Write(p[:])
}

func writeTestU64(b *bytes.Buffer, v uint64) {
	var p [8]byte
	binary.BigEndian.PutUint64(p[:], v)
	b.Write(p[:])
}

func writeTestID(b *bytes.Buffer, v uint64, idSize int) {
	if idSize == 4 {
		writeTestU32(b, uint32(v))
	} else {
		writeTestU64(b, v)
	}
}

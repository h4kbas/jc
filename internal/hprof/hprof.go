// Package hprof parses and writes Java HPROF heap dumps (binary format 1.0.2).
package hprof

import (
	"bytes"
	"encoding/binary"
	"errors"
	"fmt"
	"io"
	"sort"
	"strings"
)

const (
	MagicV102 = "JAVA PROFILE 1.0.2"

	TagUTF8        = 0x01
	TagLoadClass   = 0x02
	TagUnloadClass = 0x03
	TagStackFrame  = 0x04
	TagStackTrace  = 0x05
	TagHeapSummary = 0x07
	TagStartThread = 0x0A
	TagEndThread   = 0x0B
	TagHeapDump    = 0x0C
	TagHeapDumpSeg = 0x1C
	TagHeapDumpEnd = 0x2C

	SubRootUnknown     = 0xFF
	SubRootJNIGlobal   = 0x01
	SubRootJNILocal    = 0x02
	SubRootJavaFrame   = 0x03
	SubRootNativeStack = 0x04
	SubRootStickyClass = 0x05
	SubRootThreadBlock = 0x06
	SubRootMonitorUsed = 0x07
	SubRootThreadObj   = 0x08
	SubClassDump       = 0x20
	SubInstanceDump    = 0x21
	SubObjArrayDump    = 0x22
	SubPrimArrayDump   = 0x23
)

type Header struct {
	Version   string
	IDSize    int
	Timestamp uint64
}

type Field struct {
	NameID uint64
	Name   string
	Type   uint8
}

type StaticField struct {
	NameID uint64
	Name   string
	Type   uint8
	Value  []byte
}

type Class struct {
	Serial          uint32
	ID              uint64
	StackSerial     uint32
	NameID          uint64
	Name            string
	SuperID         uint64
	LoaderID        uint64
	SignersID       uint64
	ProtectionID    uint64
	Reserved1       uint64
	Reserved2       uint64
	InstanceSize    uint32
	ConstantPool    []byte
	StaticFields    []StaticField
	Fields          []Field
	InstanceFieldSz uint32
}

type Instance struct {
	ID          uint64
	StackSerial uint32
	ClassID     uint64
	Data        []byte
	Class       *Class
}

type ObjectArray struct {
	ID          uint64
	StackSerial uint32
	ClassID     uint64
	Elements    []uint64
	Class       *Class
}

type PrimitiveArray struct {
	ID          uint64
	StackSerial uint32
	Type        uint8
	Data        []byte
	Length      uint32
}

type Root struct {
	Type         uint8
	ID           uint64
	ThreadSerial uint32
	FrameNum     uint32
	Extra        uint64
}

type StackFrame struct {
	ID           uint64
	MethodNameID uint64
	MethodSigID  uint64
	SourceFileID uint64
	ClassSerial  uint32
	Line         int32
	MethodName   string
	MethodSig    string
	SourceFile   string
}

type StackTrace struct {
	Serial       uint32
	ThreadSerial uint32
	Frames       []uint64
}

type Thread struct {
	Serial          uint32
	ObjectID        uint64
	TraceSerial     uint32
	NameID          uint64
	GroupNameID     uint64
	ParentGroupID   uint64
	Name            string
	GroupName       string
	ParentGroupName string
}

type HeapSummary struct {
	LiveBytes      uint64
	LiveInstances  uint64
	AllocBytes     uint64
	AllocInstances uint64
}

type Dump struct {
	Header        Header
	Strings       map[uint64]string
	Classes       []*Class
	ClassesByID   map[uint64]*Class
	ClassesBySer  map[uint32]*Class
	Instances     []*Instance
	InstancesByID map[uint64]*Instance
	ObjectArrays  []*ObjectArray
	PrimArrays    []*PrimitiveArray
	Roots         []Root
	StackFrames   map[uint64]*StackFrame
	StackTraces   map[uint32]*StackTrace
	Threads       []*Thread
	Summary       *HeapSummary
	RecordCounts  map[uint8]int
}

type reader struct {
	b      []byte
	off    int
	idSize int
}

func (r *reader) remaining() int { return len(r.b) - r.off }
func (r *reader) take(n int) ([]byte, error) {
	if n < 0 || r.off+n > len(r.b) {
		return nil, io.ErrUnexpectedEOF
	}
	p := r.b[r.off : r.off+n]
	r.off += n
	return p, nil
}
func (r *reader) u1() (uint8, error) {
	p, err := r.take(1)
	if err != nil {
		return 0, err
	}
	return p[0], nil
}
func (r *reader) u2() (uint16, error) {
	p, err := r.take(2)
	if err != nil {
		return 0, err
	}
	return binary.BigEndian.Uint16(p), nil
}
func (r *reader) u4() (uint32, error) {
	p, err := r.take(4)
	if err != nil {
		return 0, err
	}
	return binary.BigEndian.Uint32(p), nil
}
func (r *reader) i4() (int32, error) { v, err := r.u4(); return int32(v), err }
func (r *reader) u8() (uint64, error) {
	p, err := r.take(8)
	if err != nil {
		return 0, err
	}
	return binary.BigEndian.Uint64(p), nil
}
func (r *reader) id() (uint64, error) {
	if r.idSize == 4 {
		v, err := r.u4()
		return uint64(v), err
	}
	return r.u8()
}

func TypeSize(t uint8) int {
	switch t {
	case 2:
		return 8 // adjusted by id size at call sites
	case 4, 8:
		return 1
	case 5, 9:
		return 2
	case 6, 10:
		return 4
	case 7, 11:
		return 8
	default:
		return 0
	}
}

func Parse(data []byte) (*Dump, error) {
	z := bytes.IndexByte(data, 0)
	if z < 0 {
		return nil, errors.New("hprof: missing header terminator")
	}
	header := string(data[:z])
	if !strings.HasPrefix(header, "JAVA PROFILE") {
		return nil, fmt.Errorf("hprof: bad header %q", header)
	}
	if z+1+4+8 > len(data) {
		return nil, io.ErrUnexpectedEOF
	}
	idSize := int(binary.BigEndian.Uint32(data[z+1 : z+5]))
	if idSize != 4 && idSize != 8 {
		return nil, fmt.Errorf("hprof: unsupported id size %d", idSize)
	}
	d := &Dump{
		Header: Header{
			Version:   header,
			IDSize:    idSize,
			Timestamp: binary.BigEndian.Uint64(data[z+5 : z+13]),
		},
		Strings:       map[uint64]string{},
		ClassesByID:   map[uint64]*Class{},
		ClassesBySer:  map[uint32]*Class{},
		InstancesByID: map[uint64]*Instance{},
		StackFrames:   map[uint64]*StackFrame{},
		StackTraces:   map[uint32]*StackTrace{},
		RecordCounts:  map[uint8]int{},
	}
	off := z + 13
	for off < len(data) {
		if off+9 > len(data) {
			return nil, io.ErrUnexpectedEOF
		}
		tag := data[off]
		length := int(binary.BigEndian.Uint32(data[off+5 : off+9]))
		off += 9
		if length < 0 || off+length > len(data) {
			return nil, io.ErrUnexpectedEOF
		}
		body := data[off : off+length]
		off += length
		d.RecordCounts[tag]++
		if err := parseRecord(d, tag, body); err != nil {
			return nil, err
		}
	}
	d.resolve()
	return d, nil
}

func Read(r io.Reader) (*Dump, error) {
	data, err := io.ReadAll(r)
	if err != nil {
		return nil, err
	}
	return Parse(data)
}

func parseRecord(d *Dump, tag uint8, body []byte) error {
	r := &reader{b: body, idSize: d.Header.IDSize}
	switch tag {
	case TagUTF8:
		id, err := r.id()
		if err != nil {
			return err
		}
		p, err := r.take(r.remaining())
		if err != nil {
			return err
		}
		d.Strings[id] = string(p)
	case TagLoadClass:
		serial, err := r.u4()
		if err != nil {
			return err
		}
		id, err := r.id()
		if err != nil {
			return err
		}
		stack, err := r.u4()
		if err != nil {
			return err
		}
		nameID, err := r.id()
		if err != nil {
			return err
		}
		c := d.ClassesByID[id]
		if c == nil {
			c = &Class{ID: id}
			d.ClassesByID[id] = c
			d.Classes = append(d.Classes, c)
		}
		c.Serial = serial
		c.StackSerial = stack
		c.NameID = nameID
		d.ClassesBySer[serial] = c
	case TagUnloadClass:
		// The class serial is no longer loaded; retain metadata for parsing.
		_, _ = r.u4()
	case TagStackFrame:
		id, err := r.id()
		if err != nil {
			return err
		}
		mn, err := r.id()
		if err != nil {
			return err
		}
		ms, err := r.id()
		if err != nil {
			return err
		}
		sf, err := r.id()
		if err != nil {
			return err
		}
		cs, err := r.u4()
		if err != nil {
			return err
		}
		line, err := r.i4()
		if err != nil {
			return err
		}
		d.StackFrames[id] = &StackFrame{ID: id, MethodNameID: mn, MethodSigID: ms, SourceFileID: sf, ClassSerial: cs, Line: line}
	case TagStackTrace:
		serial, err := r.u4()
		if err != nil {
			return err
		}
		thread, err := r.u4()
		if err != nil {
			return err
		}
		n, err := r.u4()
		if err != nil {
			return err
		}
		if n > uint32(r.remaining()/d.Header.IDSize) {
			return io.ErrUnexpectedEOF
		}
		st := &StackTrace{Serial: serial, ThreadSerial: thread, Frames: make([]uint64, 0, n)}
		for i := uint32(0); i < n; i++ {
			fid, err := r.id()
			if err != nil {
				return err
			}
			st.Frames = append(st.Frames, fid)
		}
		d.StackTraces[serial] = st
	case TagHeapSummary:
		lb, err := r.u4()
		if err != nil {
			return err
		}
		li, err := r.u4()
		if err != nil {
			return err
		}
		ab, err := r.u4()
		if err != nil {
			return err
		}
		ai, err := r.u4()
		if err != nil {
			return err
		}
		d.Summary = &HeapSummary{LiveBytes: uint64(lb), LiveInstances: uint64(li), AllocBytes: uint64(ab), AllocInstances: uint64(ai)}
	case TagStartThread:
		serial, err := r.u4()
		if err != nil {
			return err
		}
		obj, err := r.id()
		if err != nil {
			return err
		}
		tr, err := r.u4()
		if err != nil {
			return err
		}
		nm, err := r.id()
		if err != nil {
			return err
		}
		gn, err := r.id()
		if err != nil {
			return err
		}
		pg, err := r.id()
		if err != nil {
			return err
		}
		d.Threads = append(d.Threads, &Thread{Serial: serial, ObjectID: obj, TraceSerial: tr, NameID: nm, GroupNameID: gn, ParentGroupID: pg})
	case TagEndThread:
		_, _ = r.u4()
	case TagHeapDump, TagHeapDumpSeg:
		return parseHeap(d, body)
	case TagHeapDumpEnd:
	default:
		// Unknown top-level records are skipped by their length.
	}
	return nil
}

func parseHeap(d *Dump, body []byte) error {
	r := &reader{b: body, idSize: d.Header.IDSize}
	for r.remaining() > 0 {
		sub, err := r.u1()
		if err != nil {
			return err
		}
		switch sub {
		case SubRootUnknown:
			id, err := r.id()
			if err != nil {
				return err
			}
			d.Roots = append(d.Roots, Root{Type: sub, ID: id})
		case SubRootJNIGlobal:
			id, err := r.id()
			if err != nil {
				return err
			}
			ex, err := r.id()
			if err != nil {
				return err
			}
			d.Roots = append(d.Roots, Root{Type: sub, ID: id, Extra: ex})
		case SubRootJNILocal, SubRootJavaFrame:
			id, err := r.id()
			if err != nil {
				return err
			}
			ts, err := r.u4()
			if err != nil {
				return err
			}
			fn, err := r.u4()
			if err != nil {
				return err
			}
			d.Roots = append(d.Roots, Root{Type: sub, ID: id, ThreadSerial: ts, FrameNum: fn})
		case SubRootNativeStack, SubRootThreadBlock:
			id, err := r.id()
			if err != nil {
				return err
			}
			ts, err := r.u4()
			if err != nil {
				return err
			}
			d.Roots = append(d.Roots, Root{Type: sub, ID: id, ThreadSerial: ts})
		case SubRootStickyClass, SubRootMonitorUsed:
			id, err := r.id()
			if err != nil {
				return err
			}
			d.Roots = append(d.Roots, Root{Type: sub, ID: id})
		case SubRootThreadObj:
			id, err := r.id()
			if err != nil {
				return err
			}
			ts, err := r.u4()
			if err != nil {
				return err
			}
			st, err := r.u4()
			if err != nil {
				return err
			}
			d.Roots = append(d.Roots, Root{Type: sub, ID: id, ThreadSerial: ts, FrameNum: st})
		case SubClassDump:
			if err := parseClassDump(d, r); err != nil {
				return err
			}
		case SubInstanceDump:
			id, err := r.id()
			if err != nil {
				return err
			}
			ss, err := r.u4()
			if err != nil {
				return err
			}
			cid, err := r.id()
			if err != nil {
				return err
			}
			n, err := r.u4()
			if err != nil {
				return err
			}
			data, err := r.take(int(n))
			if err != nil {
				return err
			}
			inst := &Instance{ID: id, StackSerial: ss, ClassID: cid, Data: append([]byte(nil), data...)}
			d.Instances = append(d.Instances, inst)
			d.InstancesByID[id] = inst
		case SubObjArrayDump:
			id, err := r.id()
			if err != nil {
				return err
			}
			ss, err := r.u4()
			if err != nil {
				return err
			}
			n, err := r.u4()
			if err != nil {
				return err
			}
			cid, err := r.id()
			if err != nil {
				return err
			}
			if n > uint32(r.remaining()/d.Header.IDSize) {
				return io.ErrUnexpectedEOF
			}
			arr := &ObjectArray{ID: id, StackSerial: ss, ClassID: cid, Elements: make([]uint64, 0, n)}
			for i := uint32(0); i < n; i++ {
				el, err := r.id()
				if err != nil {
					return err
				}
				arr.Elements = append(arr.Elements, el)
			}
			d.ObjectArrays = append(d.ObjectArrays, arr)
		case SubPrimArrayDump:
			id, err := r.id()
			if err != nil {
				return err
			}
			ss, err := r.u4()
			if err != nil {
				return err
			}
			n, err := r.u4()
			if err != nil {
				return err
			}
			typ, err := r.u1()
			if err != nil {
				return err
			}
			sz := typeSizeID(typ, d.Header.IDSize)
			if sz <= 0 || int(n) > r.remaining()/sz {
				return io.ErrUnexpectedEOF
			}
			data, err := r.take(int(n) * sz)
			if err != nil {
				return err
			}
			d.PrimArrays = append(d.PrimArrays, &PrimitiveArray{ID: id, StackSerial: ss, Type: typ, Length: n, Data: append([]byte(nil), data...)})
		default:
			return fmt.Errorf("hprof: unknown heap subrecord 0x%02x at offset %d", sub, r.off-1)
		}
	}
	return nil
}

func typeSizeID(t uint8, idSize int) int {
	if t == 2 {
		return idSize
	}
	return TypeSize(t)
}

func parseClassDump(d *Dump, r *reader) error {
	cid, err := r.id()
	if err != nil {
		return err
	}
	ss, err := r.u4()
	if err != nil {
		return err
	}
	super, err := r.id()
	if err != nil {
		return err
	}
	loader, err := r.id()
	if err != nil {
		return err
	}
	signers, err := r.id()
	if err != nil {
		return err
	}
	prot, err := r.id()
	if err != nil {
		return err
	}
	res1, err := r.id()
	if err != nil {
		return err
	}
	res2, err := r.id()
	if err != nil {
		return err
	}
	instSize, err := r.u4()
	if err != nil {
		return err
	}
	cpCount, err := r.u2()
	if err != nil {
		return err
	}
	cpBytes := make([]byte, 0)
	for i := 0; i < int(cpCount); i++ {
		start := r.off
		if _, err := r.u2(); err != nil {
			return err
		}
		typ, err := r.u1()
		if err != nil {
			return err
		}
		sz := typeSizeID(typ, r.idSize)
		if sz <= 0 {
			return fmt.Errorf("hprof: bad constant pool type %d", typ)
		}
		if _, err := r.take(sz); err != nil {
			return err
		}
		cpBytes = append(cpBytes, r.b[start:r.off]...)
	}
	sfCount, err := r.u2()
	if err != nil {
		return err
	}
	statics := make([]StaticField, 0, sfCount)
	for i := 0; i < int(sfCount); i++ {
		nid, err := r.id()
		if err != nil {
			return err
		}
		typ, err := r.u1()
		if err != nil {
			return err
		}
		sz := typeSizeID(typ, r.idSize)
		if sz <= 0 {
			return fmt.Errorf("hprof: bad static field type %d", typ)
		}
		val, err := r.take(sz)
		if err != nil {
			return err
		}
		statics = append(statics, StaticField{NameID: nid, Type: typ, Value: append([]byte(nil), val...)})
	}
	nfCount, err := r.u2()
	if err != nil {
		return err
	}
	fields := make([]Field, 0, nfCount)
	var instFieldSz uint32
	for i := 0; i < int(nfCount); i++ {
		nid, err := r.id()
		if err != nil {
			return err
		}
		typ, err := r.u1()
		if err != nil {
			return err
		}
		sz := typeSizeID(typ, r.idSize)
		if sz <= 0 {
			return fmt.Errorf("hprof: bad instance field type %d", typ)
		}
		instFieldSz += uint32(sz)
		fields = append(fields, Field{NameID: nid, Type: typ})
	}
	c := d.ClassesByID[cid]
	if c == nil {
		c = &Class{ID: cid}
		d.ClassesByID[cid] = c
		d.Classes = append(d.Classes, c)
	}
	c.StackSerial = ss
	c.SuperID = super
	c.LoaderID = loader
	c.SignersID = signers
	c.ProtectionID = prot
	c.Reserved1 = res1
	c.Reserved2 = res2
	c.InstanceSize = instSize
	c.ConstantPool = cpBytes
	c.StaticFields = statics
	c.Fields = fields
	c.InstanceFieldSz = instFieldSz
	if c.Serial != 0 {
		d.ClassesBySer[c.Serial] = c
	}
	return nil
}

func (d *Dump) String(id uint64) string { return d.Strings[id] }

func (d *Dump) resolve() {
	for _, c := range d.Classes {
		c.Name = d.Strings[c.NameID]
		for i := range c.Fields {
			c.Fields[i].Name = d.Strings[c.Fields[i].NameID]
		}
		for i := range c.StaticFields {
			c.StaticFields[i].Name = d.Strings[c.StaticFields[i].NameID]
		}
	}
	for _, i := range d.Instances {
		i.Class = d.ClassesByID[i.ClassID]
	}
	for _, a := range d.ObjectArrays {
		a.Class = d.ClassesByID[a.ClassID]
	}
	for _, f := range d.StackFrames {
		f.MethodName = d.Strings[f.MethodNameID]
		f.MethodSig = d.Strings[f.MethodSigID]
		f.SourceFile = d.Strings[f.SourceFileID]
	}
	for _, t := range d.Threads {
		t.Name = d.Strings[t.NameID]
		t.GroupName = d.Strings[t.GroupNameID]
		t.ParentGroupName = d.Strings[t.ParentGroupID]
	}
}

func (d *Dump) ClassName(id uint64) string {
	if c := d.ClassesByID[id]; c != nil {
		return c.Name
	}
	return ""
}

func (d *Dump) SummaryText() string {
	var sb strings.Builder
	fmt.Fprintf(&sb, "classes=%d instances=%d object_arrays=%d primitive_arrays=%d roots=%d strings=%d\n",
		len(d.Classes), len(d.Instances), len(d.ObjectArrays), len(d.PrimArrays), len(d.Roots), len(d.Strings))
	if d.Summary != nil {
		fmt.Fprintf(&sb, "live_bytes=%d live_instances=%d alloc_bytes=%d alloc_instances=%d\n",
			d.Summary.LiveBytes, d.Summary.LiveInstances, d.Summary.AllocBytes, d.Summary.AllocInstances)
	}
	return sb.String()
}

func (d *Dump) SummaryString() string { return d.SummaryText() }

// Write encodes a Dump as binary HPROF 1.0.2.
func Write(w io.Writer, d *Dump) error {
	if d == nil {
		return errors.New("hprof: nil dump")
	}
	version := d.Header.Version
	if version == "" {
		version = MagicV102
	}
	idSize := d.Header.IDSize
	if idSize != 4 {
		idSize = 8
	}
	stringsByID := map[uint64]string{}
	nextID := uint64(1)
	for id, s := range d.Strings {
		stringsByID[id] = s
		if id >= nextID {
			nextID = id + 1
		}
	}
	idsByString := map[string]uint64{}
	for id, s := range stringsByID {
		if _, ok := idsByString[s]; !ok || id < idsByString[s] {
			idsByString[s] = id
		}
	}
	intern := func(s string) uint64 {
		if id, ok := idsByString[s]; ok {
			return id
		}
		id := nextID
		nextID++
		idsByString[s] = id
		stringsByID[id] = s
		return id
	}
	classes := append([]*Class(nil), d.Classes...)
	if len(classes) == 0 {
		for _, c := range d.ClassesByID {
			classes = append(classes, c)
		}
	}
	sort.Slice(classes, func(i, j int) bool { return classes[i].ID < classes[j].ID })
	classByID := map[uint64]*Class{}
	classBySer := map[uint32]*Class{}
	for i, c := range classes {
		if c.Serial == 0 {
			c.Serial = uint32(i + 1)
		}
		if c.Name == "" {
			c.Name = stringsByID[c.NameID]
		}
		if c.NameID == 0 || stringsByID[c.NameID] == "" {
			c.NameID = intern(c.Name)
		}
		for fi := range c.Fields {
			if c.Fields[fi].Name == "" {
				c.Fields[fi].Name = stringsByID[c.Fields[fi].NameID]
			}
			if c.Fields[fi].NameID == 0 || stringsByID[c.Fields[fi].NameID] == "" {
				c.Fields[fi].NameID = intern(c.Fields[fi].Name)
			}
		}
		classByID[c.ID] = c
		classBySer[c.Serial] = c
	}
	for _, f := range d.StackFrames {
		if f.MethodName == "" {
			f.MethodName = stringsByID[f.MethodNameID]
		}
		if f.MethodSig == "" {
			f.MethodSig = stringsByID[f.MethodSigID]
		}
		if f.SourceFile == "" {
			f.SourceFile = stringsByID[f.SourceFileID]
		}
		if f.MethodNameID == 0 || stringsByID[f.MethodNameID] == "" {
			f.MethodNameID = intern(f.MethodName)
		}
		if f.MethodSigID == 0 || stringsByID[f.MethodSigID] == "" {
			f.MethodSigID = intern(f.MethodSig)
		}
		if f.SourceFileID == 0 || stringsByID[f.SourceFileID] == "" {
			f.SourceFileID = intern(f.SourceFile)
		}
	}
	for _, t := range d.Threads {
		if t.Name == "" {
			t.Name = stringsByID[t.NameID]
		}
		if t.NameID == 0 || stringsByID[t.NameID] == "" {
			t.NameID = intern(t.Name)
		}
		if t.GroupName == "" {
			t.GroupName = stringsByID[t.GroupNameID]
		}
		if t.GroupNameID == 0 || stringsByID[t.GroupNameID] == "" {
			t.GroupNameID = intern(t.GroupName)
		}
		if t.ParentGroupName == "" {
			t.ParentGroupName = stringsByID[t.ParentGroupID]
		}
		if t.ParentGroupID == 0 || stringsByID[t.ParentGroupID] == "" {
			t.ParentGroupID = intern(t.ParentGroupName)
		}
	}

	var buf bytes.Buffer
	buf.WriteString(version)
	buf.WriteByte(0)
	writeU32(&buf, uint32(idSize))
	writeU64(&buf, d.Header.Timestamp)
	writeID := func(buf *bytes.Buffer, v uint64) {
		if idSize == 4 {
			writeU32(buf, uint32(v))
		} else {
			writeU64(buf, v)
		}
	}
	record := func(tag uint8, body []byte) {
		buf.WriteByte(tag)
		writeU32(&buf, 0)
		writeU32(&buf, uint32(len(body)))
		buf.Write(body)
	}
	strIDs := make([]uint64, 0, len(stringsByID))
	for id := range stringsByID {
		strIDs = append(strIDs, id)
	}
	sort.Slice(strIDs, func(i, j int) bool { return strIDs[i] < strIDs[j] })
	for _, id := range strIDs {
		var body bytes.Buffer
		writeID(&body, id)
		body.WriteString(stringsByID[id])
		record(TagUTF8, body.Bytes())
	}
	for _, c := range classes {
		var body bytes.Buffer
		writeU32(&body, c.Serial)
		writeID(&body, c.ID)
		writeU32(&body, c.StackSerial)
		writeID(&body, c.NameID)
		record(TagLoadClass, body.Bytes())
	}
	frameIDs := make([]uint64, 0, len(d.StackFrames))
	for id := range d.StackFrames {
		frameIDs = append(frameIDs, id)
	}
	sort.Slice(frameIDs, func(i, j int) bool { return frameIDs[i] < frameIDs[j] })
	for _, id := range frameIDs {
		f := d.StackFrames[id]
		var body bytes.Buffer
		writeID(&body, f.ID)
		writeID(&body, f.MethodNameID)
		writeID(&body, f.MethodSigID)
		writeID(&body, f.SourceFileID)
		writeU32(&body, f.ClassSerial)
		writeU32(&body, uint32(f.Line))
		record(TagStackFrame, body.Bytes())
	}
	traceIDs := make([]uint32, 0, len(d.StackTraces))
	for id := range d.StackTraces {
		traceIDs = append(traceIDs, id)
	}
	sort.Slice(traceIDs, func(i, j int) bool { return traceIDs[i] < traceIDs[j] })
	for _, id := range traceIDs {
		st := d.StackTraces[id]
		var body bytes.Buffer
		writeU32(&body, st.Serial)
		writeU32(&body, st.ThreadSerial)
		writeU32(&body, uint32(len(st.Frames)))
		for _, fid := range st.Frames {
			writeID(&body, fid)
		}
		record(TagStackTrace, body.Bytes())
	}
	for _, t := range d.Threads {
		var body bytes.Buffer
		writeU32(&body, t.Serial)
		writeID(&body, t.ObjectID)
		writeU32(&body, t.TraceSerial)
		writeID(&body, t.NameID)
		writeID(&body, t.GroupNameID)
		writeID(&body, t.ParentGroupID)
		record(TagStartThread, body.Bytes())
	}
	if d.Summary != nil {
		var body bytes.Buffer
		writeU32(&body, uint32(d.Summary.LiveBytes))
		writeU32(&body, uint32(d.Summary.LiveInstances))
		writeU32(&body, uint32(d.Summary.AllocBytes))
		writeU32(&body, uint32(d.Summary.AllocInstances))
		record(TagHeapSummary, body.Bytes())
	}
	var heap bytes.Buffer
	addRoot := func(root Root) {
		heap.WriteByte(root.Type)
		writeID(&heap, root.ID)
		switch root.Type {
		case SubRootJNIGlobal:
			writeID(&heap, root.Extra)
		case SubRootJNILocal, SubRootJavaFrame:
			writeU32(&heap, root.ThreadSerial)
			writeU32(&heap, root.FrameNum)
		case SubRootNativeStack, SubRootThreadBlock:
			writeU32(&heap, root.ThreadSerial)
		case SubRootThreadObj:
			writeU32(&heap, root.ThreadSerial)
			writeU32(&heap, root.FrameNum)
		}
	}
	if len(d.Roots) > 0 {
		for _, root := range d.Roots {
			addRoot(root)
		}
	} else {
		for _, c := range classes {
			addRoot(Root{Type: SubRootStickyClass, ID: c.ID})
		}
	}
	for _, c := range classes {
		var body bytes.Buffer
		writeID(&body, c.ID)
		writeU32(&body, c.StackSerial)
		writeID(&body, c.SuperID)
		writeID(&body, c.LoaderID)
		writeID(&body, c.SignersID)
		writeID(&body, c.ProtectionID)
		writeID(&body, c.Reserved1)
		writeID(&body, c.Reserved2)
		instSize := c.InstanceSize
		if instSize == 0 {
			var total uint32
			for _, f := range c.Fields {
				total += uint32(typeSizeID(f.Type, idSize))
			}
			instSize = total
		}
		writeU32(&body, instSize)
		writeU16(&body, 0)
		writeU16(&body, 0)
		writeU16(&body, uint16(len(c.Fields)))
		for _, f := range c.Fields {
			writeID(&body, f.NameID)
			body.WriteByte(f.Type)
		}
		heap.WriteByte(SubClassDump)
		heap.Write(body.Bytes())
	}
	for _, inst := range d.Instances {
		heap.WriteByte(SubInstanceDump)
		writeID(&heap, inst.ID)
		writeU32(&heap, inst.StackSerial)
		writeID(&heap, inst.ClassID)
		writeU32(&heap, uint32(len(inst.Data)))
		heap.Write(inst.Data)
	}
	for _, arr := range d.ObjectArrays {
		heap.WriteByte(SubObjArrayDump)
		writeID(&heap, arr.ID)
		writeU32(&heap, arr.StackSerial)
		writeU32(&heap, uint32(len(arr.Elements)))
		writeID(&heap, arr.ClassID)
		for _, el := range arr.Elements {
			writeID(&heap, el)
		}
	}
	for _, arr := range d.PrimArrays {
		heap.WriteByte(SubPrimArrayDump)
		writeID(&heap, arr.ID)
		writeU32(&heap, arr.StackSerial)
		writeU32(&heap, arr.Length)
		heap.WriteByte(arr.Type)
		heap.Write(arr.Data)
	}
	record(TagHeapDumpSeg, heap.Bytes())
	record(TagHeapDumpEnd, nil)
	_, err := w.Write(buf.Bytes())
	return err
}

func writeU16(b *bytes.Buffer, v uint16) {
	b.WriteByte(byte(v >> 8))
	b.WriteByte(byte(v))
}
func writeU32(b *bytes.Buffer, v uint32) {
	b.WriteByte(byte(v >> 24))
	b.WriteByte(byte(v >> 16))
	b.WriteByte(byte(v >> 8))
	b.WriteByte(byte(v))
}
func writeU64(b *bytes.Buffer, v uint64) {
	b.WriteByte(byte(v >> 56))
	b.WriteByte(byte(v >> 48))
	b.WriteByte(byte(v >> 40))
	b.WriteByte(byte(v >> 32))
	b.WriteByte(byte(v >> 24))
	b.WriteByte(byte(v >> 16))
	b.WriteByte(byte(v >> 8))
	b.WriteByte(byte(v))
}

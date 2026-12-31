package compile

import "testing"

func TestBuiltinInheritedFieldLayout(t *testing.T) {
	w := NewWorld(nil)

	absList := w.mustClass("java/util/AbstractList")
	if absList == nil {
		t.Fatal("failed to load java/util/AbstractList")
	}
	if absList.Size != 16 {
		t.Fatalf("AbstractList size = %d, want 16", absList.Size)
	}
	off, _, err := w.FieldInfo("java/util/AbstractList", "modCount", "I")
	if err != nil {
		t.Fatalf("AbstractList.modCount: %v", err)
	}
	if off != 8 {
		t.Fatalf("AbstractList.modCount offset = %d, want 8", off)
	}
	// Inherited lookup through a builtin subclass.
	off, _, err = w.FieldInfo("java/util/AbstractSequentialList", "modCount", "I")
	if err != nil {
		t.Fatalf("AbstractSequentialList.modCount: %v", err)
	}
	if off != 8 {
		t.Fatalf("AbstractSequentialList.modCount offset = %d, want 8", off)
	}

	baos := w.mustClass("java/io/ByteArrayOutputStream")
	if baos == nil {
		t.Fatal("failed to load java/io/ByteArrayOutputStream")
	}
	if baos.Size != 24 {
		t.Fatalf("ByteArrayOutputStream size = %d, want 24", baos.Size)
	}
	off, _, err = w.FieldInfo("java/io/ByteArrayOutputStream", "count", "I")
	if err != nil {
		t.Fatalf("ByteArrayOutputStream.count: %v", err)
	}
	if off != 16 {
		t.Fatalf("ByteArrayOutputStream.count offset = %d, want 16", off)
	}

	// A compiled-style subclass inherits the builtin field and starts its own
	// fields after the superclass's complete layout.
	listSub := &ClassInfo{
		Name: "test/ListSub", Synthetic: true, Sup: absList,
		Fields: map[string]int{}, SynFields: []SynField{{Name: "extra", Desc: "I"}},
	}
	baosSub := &ClassInfo{
		Name: "test/RewindableBAOS", Synthetic: true, Sup: baos,
		Fields: map[string]int{}, SynFields: []SynField{{Name: "mark", Desc: "I"}},
	}
	w.Classes[listSub.Name] = listSub
	w.Classes[baosSub.Name] = baosSub
	w.Order = append(w.Order, listSub.Name, baosSub.Name)
	if err := w.layout(); err != nil {
		t.Fatalf("layout: %v", err)
	}
	if listSub.Size != 24 {
		t.Fatalf("ListSub size = %d, want 24", listSub.Size)
	}
	if baosSub.Size != 32 {
		t.Fatalf("RewindableBAOS size = %d, want 32", baosSub.Size)
	}
	off, _, err = w.FieldInfo(baosSub.Name, "count", "I")
	if err != nil {
		t.Fatalf("RewindableBAOS.count: %v", err)
	}
	if off != 16 {
		t.Fatalf("RewindableBAOS.count offset = %d, want 16", off)
	}
}

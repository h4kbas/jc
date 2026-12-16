package compile

import "testing"

func TestSignatureTypeTrees(t *testing.T) {
	super, ifaces, vars := parseClassSignature("<T:Ljava/lang/Number;>Ljava/util/ArrayList<TT;>;Ljava/util/List<TT;>;")
	if super == nil || super.Kind != typeNodeParam || len(super.Args) != 1 {
		t.Fatalf("super = %#v", super)
	}
	if super.Args[0].Kind != typeNodeVar || super.Args[0].Name != "T" {
		t.Fatalf("super arg = %#v", super.Args[0])
	}
	if len(ifaces) != 1 || vars["T"].index != 0 || len(vars["T"].bounds) != 1 {
		t.Fatalf("ifaces=%#v vars=%#v", ifaces, vars)
	}
	n := typeNodeFromDescriptor("[Ljava/lang/String;")
	if n.Kind != typeNodeArray || n.Desc != "[Ljava/lang/String;" || n.Elem.Desc != "Ljava/lang/String;" {
		t.Fatalf("array descriptor node = %#v elem=%#v", n, n.Elem)
	}
	mt := parseMethodSignature("<X:Ljava/lang/Number;>(Ljava/util/List<TX;>;)[I^Ljava/io/IOException;")
	if len(mt.Params) != 1 || mt.Return.Kind != typeNodeArray || mt.Return.Desc != "[I" {
		t.Fatalf("method types = %#v", mt)
	}
	if len(mt.Throws) != 1 || mt.Throws[0].Name != "java/io/IOException" {
		t.Fatalf("throws = %#v", mt.Throws)
	}
}

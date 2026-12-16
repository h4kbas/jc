package compile

import (
	"testing"

	"github.com/h4kbas/jc/internal/classfile"
)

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

func TestAnnotatedTypeTrees(t *testing.T) {
	// A nested class with a parameterized owner is a parameterized node even
	// with zero own type arguments, and carries its lexical owner separately.
	field := fieldTypeTree(&classfile.Field{Signature: "Lpkg/Enclosing$Outer<Ljava/lang/String;>.Inner;", Descriptor: "Lpkg/Enclosing$Outer$Inner;"})
	if field.Kind != typeNodeParam || len(field.Args) != 0 || field.Owner == nil ||
		field.Owner.Kind != typeNodeParam || field.LexicalOwner != nil {
		t.Fatalf("nested field tree = %#v", field)
	}
	if field.Owner.LexicalOwner == nil || field.Owner.LexicalOwner.Name != "pkg/Enclosing" {
		t.Fatalf("outer lexical owner = %#v", field.Owner.LexicalOwner)
	}
	// Interface-only bounds leave the class-bound slot empty in the signature.
	mt := parseMethodSignature("<M::Ljava/lang/CharSequence;>(TM;)TM;")
	if mt.Vars["M"].boundOffset != 1 || len(mt.Vars["M"].bounds) != 1 {
		t.Fatalf("method var M = %#v", mt.Vars["M"])
	}
	// Generic receivers instantiate the declaring class with its parameters.
	_, _, vars := parseClassSignature("<X:Ljava/lang/Number;>Ljava/lang/Object;")
	recv := classReceiverTree("pkg/Gen", vars)
	if recv.Kind != typeNodeParam || len(recv.Args) != 1 || recv.Args[0].Name != "X" ||
		recv.Args[0].ParamKind != 1 {
		t.Fatalf("receiver tree = %#v", recv)
	}
}

package compile

import (
	"fmt"
	"strings"

	"github.com/h4kbas/jc/internal/classfile"
	"github.com/h4kbas/jc/internal/llvm"
)

// Java RMI (java.rmi, java.rmi.registry, java.rmi.server, java.rmi.dgc and
// javax.rmi) runtime surface. The native registry, JRMP-style TCP transport,
// distributed GC leases, remote dynamic proxies and marshalled objects live
// in runtime/jc_rmi.c.

var rmiStrings = []string{
	"java.rmi.server.codebase",
	"java.rmi.server.hostname",
	"java.rmi.server.logCalls",
	"java.rmi.server.randomIDs",
	"java.rmi.server.useCodebaseOnly",
	"java.rmi.server.RMIClassLoaderSpi",
	"java.rmi.server.RMIClassLoaderSpi.default",
	"java.rmi.activation",
	"127.0.0.1",
	"localhost",
	"RMIClassLoader",
	"RMI",
	"jmx.remote.protocol.provider.pkgs",
	"jmx.remote.protocol.provider.class.loader",
	"jmx.remote.x.jndi.rebind",
	"jmx.remote.rmi.server.serial.filter.pattern",
}

var rmiReq = []string{
	"java/rmi/Remote", "java/rmi/RemoteException", "java/rmi/Naming",
	"java/rmi/registry/Registry", "java/rmi/registry/LocateRegistry",
	"java/rmi/server/RemoteObject", "java/rmi/server/RemoteServer",
	"java/rmi/server/UnicastRemoteObject", "java/rmi/server/RemoteStub",
	"java/rmi/server/RemoteRef", "java/rmi/server/ServerRef",
	"java/rmi/server/Skeleton", "java/rmi/server/ObjID", "java/rmi/server/UID",
	"java/rmi/server/RMIClassLoader", "java/rmi/server/RMIClassLoaderSpi",
	"java/rmi/server/RMISocketFactory", "java/rmi/server/RMIServerSocketFactory",
	"java/rmi/server/RMIClientSocketFactory", "java/rmi/server/RMIFailureHandler",
	"java/rmi/server/Unreferenced", "java/rmi/server/RMIServerSocketFactory",
	"java/rmi/dgc/VMID", "java/rmi/dgc/Lease", "java/rmi/dgc/DGC",
	"java/rmi/MarshalledObject",
	"javax/rmi/PortableRemoteObject",
	"jc/RmiHandler", "jc/RmiRegistry", "jc/RmiSocketFactoryImpl",
	"java/lang/Object", "java/lang/String", "java/lang/Class", "java/lang/Throwable",
	"java/lang/Exception", "java/lang/RuntimeException", "java/lang/Error",
	"java/lang/IllegalArgumentException", "java/lang/IllegalStateException",
	"java/lang/NullPointerException", "java/lang/UnsupportedOperationException",
	"java/lang/ClassNotFoundException", "java/lang/CloneNotSupportedException",
	"java/lang/ClassCastException", "java/lang/InstantiationException",
	"java/io/IOException", "java/io/Serializable", "java/io/Externalizable",
	"java/io/ObjectInputFilter", "java/io/ObjectInputStream", "java/io/ObjectOutputStream",
	"java/io/ByteArrayInputStream", "java/io/ByteArrayOutputStream",
	"java/net/ServerSocket", "java/net/Socket", "java/net/InetAddress",
	"java/net/InetSocketAddress", "java/net/URL", "java/net/URLClassLoader",
	"java/lang/reflect/Proxy", "java/lang/reflect/InvocationHandler",
	"java/lang/reflect/Method", "java/util/ArrayList", "java/util/List",
	"java/util/HashMap", "java/util/Map", "java/util/Enumeration",
	"java/util/Properties", "java/util/Hashtable", "java/util/Set", "java/util/Arrays",
	"[Ljava/lang/Class;", "[Ljava/lang/Object;", "[Ljava/lang/String;",
	"[Ljava/rmi/server/ObjID;", "[B", "[C", "[I", "[J",
}

func rmiStr(owner, field, val string) {
	idx := -1
	for i, s := range rmiStrings {
		if s == val {
			idx = i
			break
		}
	}
	if idx < 0 {
		idx = len(rmiStrings)
		rmiStrings = append(rmiStrings, val)
	}
	staticKinds[owner+"."+field] = fmt.Sprintf("rmi_str_%d", idx)
}

func init() {
	classes := map[string]builtinDef{
		"java/rmi/Remote": {Name: "java/rmi/Remote", Super: "java/lang/Object", IsIface: true, Size: 8},
		"java/rmi/RemoteException": {Name: "java/rmi/RemoteException", Super: "java/io/IOException", Size: 48,
			Fields: map[string]int{"detailLjava/lang/Throwable;": 40}},
		"java/rmi/AccessException":                  {Name: "java/rmi/AccessException", Super: "java/rmi/RemoteException", Size: 48},
		"java/rmi/AlreadyBoundException":            {Name: "java/rmi/AlreadyBoundException", Super: "java/lang/Exception", Size: 40},
		"java/rmi/NotBoundException":                {Name: "java/rmi/NotBoundException", Super: "java/lang/Exception", Size: 40},
		"java/rmi/ConnectException":                 {Name: "java/rmi/ConnectException", Super: "java/rmi/RemoteException", Size: 48},
		"java/rmi/ConnectIOException":               {Name: "java/rmi/ConnectIOException", Super: "java/rmi/RemoteException", Size: 48},
		"java/rmi/MarshalException":                 {Name: "java/rmi/MarshalException", Super: "java/rmi/RemoteException", Size: 48},
		"java/rmi/UnmarshalException":               {Name: "java/rmi/UnmarshalException", Super: "java/rmi/RemoteException", Size: 48},
		"java/rmi/NoSuchObjectException":            {Name: "java/rmi/NoSuchObjectException", Super: "java/rmi/RemoteException", Size: 48},
		"java/rmi/StubNotFoundException":            {Name: "java/rmi/StubNotFoundException", Super: "java/rmi/RemoteException", Size: 48},
		"java/rmi/UnexpectedException":              {Name: "java/rmi/UnexpectedException", Super: "java/rmi/RemoteException", Size: 48},
		"java/rmi/ServerException":                  {Name: "java/rmi/ServerException", Super: "java/rmi/RemoteException", Size: 48},
		"java/rmi/ServerError":                      {Name: "java/rmi/ServerError", Super: "java/rmi/RemoteException", Size: 48},
		"java/rmi/ServerRuntimeException":           {Name: "java/rmi/ServerRuntimeException", Super: "java/rmi/RemoteException", Size: 48},
		"java/rmi/SkeletonMismatchException":        {Name: "java/rmi/SkeletonMismatchException", Super: "java/rmi/RemoteException", Size: 48},
		"java/rmi/server/ServerCloneException":      {Name: "java/rmi/server/ServerCloneException", Super: "java/lang/CloneNotSupportedException", Size: 48},
		"java/rmi/server/ExportException":           {Name: "java/rmi/server/ExportException", Super: "java/rmi/RemoteException", Size: 48},
		"java/rmi/server/SocketSecurityException":   {Name: "java/rmi/server/SocketSecurityException", Super: "java/rmi/server/ExportException", Size: 48},
		"java/rmi/server/SkeletonNotFoundException": {Name: "java/rmi/server/SkeletonNotFoundException", Super: "java/rmi/RemoteException", Size: 48},
		"java/rmi/server/RMISecurityException":      {Name: "java/rmi/server/RMISecurityException", Super: "java/lang/SecurityException", Size: 40},
		"java/rmi/Naming":                           {Name: "java/rmi/Naming", Super: "java/lang/Object", Size: 8},
		"java/rmi/registry/Registry": {Name: "java/rmi/registry/Registry", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"list", "()[Ljava/lang/String;"},
				{"lookup", "(Ljava/lang/String;)Ljava/rmi/Remote;"},
				{"bind", "(Ljava/lang/String;Ljava/rmi/Remote;)V"},
				{"rebind", "(Ljava/lang/String;Ljava/rmi/Remote;)V"},
				{"unbind", "(Ljava/lang/String;)V"},
			}},
		"java/rmi/registry/LocateRegistry": {Name: "java/rmi/registry/LocateRegistry", Super: "java/lang/Object", Size: 8},
		"java/rmi/server/RemoteObject":     {Name: "java/rmi/server/RemoteObject", Super: "java/lang/Object", Size: 16},
		"java/rmi/server/RemoteRef": {Name: "java/rmi/server/RemoteRef", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"invoke", "(Ljava/rmi/Remote;Ljava/lang/reflect/Method;[Ljava/lang/Object;J)Ljava/lang/Object;"},
				{"newCall", "(Ljava/rmi/server/RemoteRef;Ljava/lang/reflect/Method;[Ljava/lang/Object;JLjava/rmi/server/Operation;)Ljava/rmi/server/RemoteCall;"},
				{"invoke", "(Ljava/rmi/server/RemoteCall;)V"},
				{"getRefClass", "(Ljava/io/ObjectOutput;)Ljava/lang/String;"},
				{"remoteToString", "()Ljava/lang/String;"},
				{"remoteHashCode", "()I"},
				{"remoteEquals", "(Ljava/rmi/server/RemoteRef;)Z"},
			}},
		"java/rmi/server/ServerRef": {Name: "java/rmi/server/ServerRef", Super: "java/rmi/server/RemoteRef", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"exportObject", "(Ljava/rmi/server/Remote;Ljava/lang/Object;Z)Ljava/lang/String;"},
				{"getClientHost", "()Ljava/lang/String;"},
				{"getClientHostImpl", "()Ljava/lang/String;"},
				{"getClientSocketFactory", "()Ljava/rmi/server/RMIClientSocketFactory;"},
			}},
		"java/rmi/server/Operation":         {Name: "java/rmi/server/Operation", Super: "java/lang/Object", Size: 16},
		"java/rmi/server/RemoteCall":        {Name: "java/rmi/server/RemoteCall", Super: "java/lang/Object", IsIface: true, Size: 8},
		"java/rmi/server/Skeleton":          {Name: "java/rmi/server/Skeleton", Super: "java/lang/Object", IsIface: true, Size: 8},
		"java/rmi/server/ObjID":             {Name: "java/rmi/server/ObjID", Super: "java/lang/Object", Size: 32},
		"java/rmi/server/UID":               {Name: "java/rmi/server/UID", Super: "java/lang/Object", Size: 32},
		"java/rmi/server/RMIClassLoader":    {Name: "java/rmi/server/RMIClassLoader", Super: "java/lang/Object", Size: 8},
		"java/rmi/server/RMIClassLoaderSpi": {Name: "java/rmi/server/RMIClassLoaderSpi", Super: "java/lang/Object", Size: 8},
		"java/rmi/server/RMISocketFactory":  {Name: "java/rmi/server/RMISocketFactory", Super: "java/lang/Object", Size: 8},
		"java/rmi/server/RMIServerSocketFactory": {Name: "java/rmi/server/RMIServerSocketFactory", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"createServerSocket", "(I)Ljava/net/ServerSocket;"}}},
		"java/rmi/server/RMIClientSocketFactory": {Name: "java/rmi/server/RMIClientSocketFactory", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"createSocket", "(Ljava/lang/String;I)Ljava/net/Socket;"}}},
		"java/rmi/server/RMIFailureHandler": {Name: "java/rmi/server/RMIFailureHandler", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"failure", "(Ljava/lang/Exception;)Z"}}},
		"java/rmi/server/Unreferenced": {Name: "java/rmi/server/Unreferenced", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"unreferenced", "()V"}}},
		"java/rmi/server/LogStream":                     {Name: "java/rmi/server/LogStream", Super: "java/lang/Object", Size: 8},
		"java/rmi/server/RemoteObjectInvocationHandler": {Name: "java/rmi/server/RemoteObjectInvocationHandler", Super: "java/rmi/server/RemoteObject", Size: 16},
		"java/rmi/dgc/VMID":                             {Name: "java/rmi/dgc/VMID", Super: "java/lang/Object", Size: 32},
		"java/rmi/dgc/Lease":                            {Name: "java/rmi/dgc/Lease", Super: "java/lang/Object", Size: 24},
		"java/rmi/dgc/DGC": {Name: "java/rmi/dgc/DGC", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{
				{"dirty", "([Ljava/rmi/server/ObjID;JLjava/rmi/dgc/Lease;)Ljava/rmi/dgc/Lease;"},
				{"clean", "([Ljava/rmi/server/ObjID;JLjava/rmi/dgc/VMID;Z)V"},
			}},
		"java/rmi/MarshalledObject":      {Name: "java/rmi/MarshalledObject", Super: "java/lang/Object", Size: 16},
		"javax/rmi/PortableRemoteObject": {Name: "javax/rmi/PortableRemoteObject", Super: "java/lang/Object", Size: 8},
		"jc/RmiHandler":                  {Name: "jc/RmiHandler", Super: "java/lang/Object", Size: 16},
		"jc/RmiRegistry":                 {Name: "jc/RmiRegistry", Super: "java/lang/Object", Size: 16},
		"jc/RmiSocketFactoryImpl":        {Name: "jc/RmiSocketFactoryImpl", Super: "java/rmi/server/RMISocketFactory", Size: 8},
	}
	for name, def := range classes {
		builtinDefs[name] = def
	}
	ifaces := map[string][]string{
		"java/rmi/registry/Registry":                    {"java/rmi/Remote"},
		"java/rmi/server/RemoteRef":                     {"java/io/Externalizable"},
		"java/rmi/server/ServerRef":                     {"java/rmi/server/RemoteRef"},
		"java/rmi/server/RemoteObject":                  {"java/rmi/Remote", "java/io/Serializable"},
		"java/rmi/server/RMISocketFactory":              {"java/rmi/server/RMIClientSocketFactory", "java/rmi/server/RMIServerSocketFactory"},
		"jc/RmiSocketFactoryImpl":                       {"java/rmi/server/RMISocketFactory", "java/rmi/server/RMIClientSocketFactory", "java/rmi/server/RMIServerSocketFactory"},
		"java/rmi/dgc/VMID":                             {"java/io/Serializable"},
		"java/rmi/dgc/Lease":                            {"java/io/Serializable"},
		"java/rmi/MarshalledObject":                     {"java/io/Serializable"},
		"java/rmi/server/ObjID":                         {"java/io/Serializable"},
		"java/rmi/server/UID":                           {"java/io/Serializable"},
		"java/rmi/RemoteException":                      {"java/io/Serializable"},
		"java/rmi/server/RemoteObjectInvocationHandler": {"java/lang/reflect/InvocationHandler"},
		"jc/RmiHandler":                                 {"java/lang/reflect/InvocationHandler"},
		"jc/RmiRegistry":                                {"java/rmi/registry/Registry", "java/rmi/Remote"},
		"java/rmi/server/RMIClassLoaderSpi":             nil,
		"java/rmi/server/LogStream":                     {"java/io/Serializable"},
		"java/rmi/AlreadyBoundException":                {"java/io/Serializable"},
		"java/rmi/NotBoundException":                    {"java/io/Serializable"},
	}
	for cls, list := range ifaces {
		existing := builtinIfaces[cls]
		seen := map[string]bool{}
		for _, in := range existing {
			seen[in] = true
		}
		for _, in := range list {
			if in != "" && !seen[in] {
				existing = append(existing, in)
				seen[in] = true
			}
		}
		builtinIfaces[cls] = existing
	}
	// Keep the marker interface callback implementations dynamic.
	// Static constants.
	rmiStr("java/rmi/server/RMIClassLoader", "codebase", "java.rmi.server.codebase")
	rmiStr("java/rmi/server/RMIClassLoader", "defaultProvider", "java.rmi.server.RMIClassLoaderSpi")
	staticKinds["java/rmi/server/ObjID.REGISTRY_ID"] = "lit_0"
	staticKinds["java/rmi/server/ObjID.ACTIVATOR_ID"] = "lit_1"
	staticKinds["java/rmi/server/ObjID.DGC_ID"] = "lit_2"
	staticKinds["java/rmi/server/LogStream.logName"] = "rmi_str_2"

	add := func(owner, name, desc string, in *Intrinsic) {
		if in.Instance && len(in.Params) > 0 {
			in.Recv = true
		}
		if in.Requires == nil {
			in.Requires = rmiReq
		}
		registerRuntimeDecl(in)
		intrinsics[intKey(owner, name, desc)] = in
	}
	inst := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret, Params: append([]string{"i64"}, params...), Instance: true})
	}
	stat := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret, Params: params})
	}

	// Exceptions.
	for _, exc := range []string{
		"java/rmi/RemoteException", "java/rmi/AccessException", "java/rmi/AlreadyBoundException",
		"java/rmi/NotBoundException", "java/rmi/ConnectException", "java/rmi/ConnectIOException",
		"java/rmi/MarshalException", "java/rmi/UnmarshalException", "java/rmi/NoSuchObjectException",
		"java/rmi/StubNotFoundException", "java/rmi/UnexpectedException", "java/rmi/ServerException",
		"java/rmi/ServerError", "java/rmi/ServerRuntimeException", "java/rmi/SkeletonMismatchException",
		"java/rmi/server/ServerCloneException", "java/rmi/server/ExportException",
		"java/rmi/server/SocketSecurityException", "java/rmi/server/SkeletonNotFoundException",
		"java/rmi/server/RMISecurityException",
	} {
		inst(exc, "<init>", "()V", "jc_rmi_exc_init0", "void")
		inst(exc, "<init>", "(Ljava/lang/String;)V", "jc_rmi_exc_init_msg", "void", "i64")
		inst(exc, "<init>", "(Ljava/lang/Throwable;)V", "jc_rmi_exc_init_cause", "void", "i64")
		inst(exc, "<init>", "(Ljava/lang/String;Ljava/lang/Throwable;)V", "jc_rmi_exc_init_msg_cause", "void", "i64", "i64")
	}
	inst("java/rmi/RemoteException", "getCause", "()Ljava/lang/Throwable;", "jc_rmi_remoteexc_getCause", "i64")
	inst("java/rmi/RemoteException", "detail", "()Ljava/lang/Throwable;", "jc_rmi_remoteexc_getCause", "i64")
	inst("java/rmi/RemoteException", "getMessage", "()Ljava/lang/String;", "jc_rmi_remoteexc_getMessage", "i64")

	// Naming.
	stat("java/rmi/Naming", "lookup", "(Ljava/lang/String;)Ljava/rmi/Remote;", "jc_rmi_naming_lookup", "i64", "i64")
	stat("java/rmi/Naming", "bind", "(Ljava/lang/String;Ljava/rmi/Remote;)V", "jc_rmi_naming_bind", "void", "i64", "i64")
	stat("java/rmi/Naming", "rebind", "(Ljava/lang/String;Ljava/rmi/Remote;)V", "jc_rmi_naming_rebind", "void", "i64", "i64")
	stat("java/rmi/Naming", "unbind", "(Ljava/lang/String;)V", "jc_rmi_naming_unbind", "void", "i64")
	stat("java/rmi/Naming", "list", "(Ljava/lang/String;)[Ljava/lang/String;", "jc_rmi_naming_list", "i64", "i64")

	// Registry / LocateRegistry.
	stat("java/rmi/registry/LocateRegistry", "createRegistry", "(I)Ljava/rmi/registry/Registry;", "jc_rmi_locatereg_create", "i64", "i32")
	stat("java/rmi/registry/LocateRegistry", "createRegistry", "(ILjava/rmi/server/RMIClientSocketFactory;Ljava/rmi/server/RMIServerSocketFactory;)Ljava/rmi/registry/Registry;",
		"jc_rmi_locatereg_create_factories", "i64", "i32", "i64", "i64")
	stat("java/rmi/registry/LocateRegistry", "getRegistry", "()Ljava/rmi/registry/Registry;", "jc_rmi_locatereg_get_default", "i64")
	stat("java/rmi/registry/LocateRegistry", "getRegistry", "(I)Ljava/rmi/registry/Registry;", "jc_rmi_locatereg_get_port", "i64", "i32")
	stat("java/rmi/registry/LocateRegistry", "getRegistry", "(Ljava/lang/String;I)Ljava/rmi/registry/Registry;", "jc_rmi_locatereg_get_host_port", "i64", "i64", "i32")
	stat("java/rmi/registry/LocateRegistry", "getRegistry", "(Ljava/lang/String;ILjava/rmi/server/RMIClientSocketFactory;)Ljava/rmi/registry/Registry;",
		"jc_rmi_locatereg_get_host_port_csf", "i64", "i64", "i32", "i64")

	// RemoteObject / RemoteServer / UnicastRemoteObject / RemoteStub.
	for _, owner := range []string{"java/rmi/server/RemoteObject", "java/rmi/server/RemoteServer", "java/rmi/server/RemoteStub", "java/rmi/server/UnicastRemoteObject"} {
		inst(owner, "getRef", "()Ljavax/rmi/server/RemoteRef;", "jc_rmi_remoteobject_getRef", "i64")
		inst(owner, "toStub", "()Ljava/rmi/Remote;", "jc_rmi_remoteobject_toStub", "i64")
		inst(owner, "equals", "(Ljava/lang/Object;)Z", "jc_rmi_remoteobject_equals", "i32", "i64")
		inst(owner, "hashCode", "()I", "jc_rmi_remoteobject_hashCode", "i32")
		inst(owner, "toString", "()Ljava/lang/String;", "jc_rmi_remoteobject_toString", "i64")
	}
	stat("java/rmi/server/RemoteObject", "toStub", "(Ljava/rmi/Remote;)Ljava/rmi/Remote;", "jc_rmi_remoteobject_toStub_static", "i64", "i64")
	inst("java/rmi/server/RemoteObject", "remoteToString", "()Ljava/lang/String;", "jc_rmi_remoteobject_toString", "i64")
	inst("java/rmi/server/RemoteObject", "remoteHashCode", "()I", "jc_rmi_remoteobject_hashCode", "i32")
	inst("java/rmi/server/RemoteObject", "remoteEquals", "(Ljava/rmi/server/RemoteRef;)Z", "jc_rmi_remoteobject_remoteEquals", "i32", "i64")
	inst("java/rmi/server/RemoteObject", "getClientHost", "()Ljava/lang/String;", "jc_rmi_server_getClientHost", "i64")
	stat("java/rmi/server/RemoteServer", "getClientHost", "()Ljava/lang/String;", "jc_rmi_server_getClientHost", "i64")
	stat("java/rmi/server/RemoteServer", "setLog", "(Ljava/io/OutputStream;)V", "jc_rmi_server_setLog", "void", "i64")
	stat("java/rmi/server/RemoteServer", "getLog", "()Ljava/io/PrintStream;", "jc_rmi_server_getLog", "i64")
	stat("java/rmi/server/RemoteServer", "getExportException", "()Ljava/lang/Exception;", "jc_rmi_server_getExportException", "i64")

	for _, owner := range []string{"java/rmi/server/UnicastRemoteObject", "jc/RmiRegistry"} {
		inst(owner, "<init>", "()V", "jc_rmi_unicast_init", "void")
		inst(owner, "<init>", "(I)V", "jc_rmi_unicast_init_port", "void", "i32")
		inst(owner, "<init>", "(ILjava/rmi/server/RMIClientSocketFactory;Ljava/rmi/server/RMIServerSocketFactory;)V",
			"jc_rmi_unicast_init_port_factories", "void", "i32", "i64", "i64")
		inst(owner, "<init>", "(Ljava/rmi/server/RMIClientSocketFactory;Ljava/rmi/server/RMIServerSocketFactory;)V",
			"jc_rmi_unicast_init_factories", "void", "i64", "i64")
	}
	stat("java/rmi/server/UnicastRemoteObject", "exportObject", "(Ljava/rmi/Remote;)Ljava/rmi/server/RemoteStub;", "jc_rmi_export1", "i64", "i64")
	stat("java/rmi/server/UnicastRemoteObject", "exportObject", "(Ljava/rmi/Remote;I)Ljava/rmi/Remote;", "jc_rmi_export_port", "i64", "i64", "i32")
	stat("java/rmi/server/UnicastRemoteObject", "exportObject", "(Ljava/rmi/Remote;ILjava/rmi/server/RMIClientSocketFactory;Ljava/rmi/server/RMIServerSocketFactory;)Ljava/rmi/Remote;",
		"jc_rmi_export_port_factories", "i64", "i64", "i32", "i64", "i64")
	stat("java/rmi/server/UnicastRemoteObject", "exportObject", "(Ljava/rmi/Remote;ILjava/rmi/server/RMIClientSocketFactory;Ljava/rmi/server/RMIServerSocketFactory;Z)Ljava/rmi/Remote;",
		"jc_rmi_export_port_factories_flag", "i64", "i64", "i32", "i64", "i64", "i32")
	stat("java/rmi/server/UnicastRemoteObject", "exportObject", "(Ljava/rmi/Remote;Ljava/rmi/server/RMIServerSocketFactory;Ljava/rmi/server/RMIClientSocketFactory;)Ljava/rmi/Remote;",
		"jc_rmi_export_factories", "i64", "i64", "i64", "i64")
	stat("java/rmi/server/UnicastRemoteObject", "unexportObject", "(Ljava/rmi/Remote;Z)Z", "jc_rmi_unexport", "i32", "i64", "i32")
	inst("java/rmi/server/UnicastRemoteObject", "clone", "()Ljava/lang/Object;", "jc_rmi_unicast_clone", "i64")
	inst("java/rmi/server/UnicastRemoteObject", "getPort", "()I", "jc_rmi_remoteobject_getPort", "i32")

	// ObjID / UID / VMID / Lease.
	inst("java/rmi/server/ObjID", "<init>", "()V", "jc_rmi_objid_init_rand", "void")
	inst("java/rmi/server/ObjID", "<init>", "(I)V", "jc_rmi_objid_init_num", "void", "i32")
	inst("java/rmi/server/ObjID", "<init>", "(JI)V", "jc_rmi_objid_init_full", "void", "i64", "i32")
	inst("java/rmi/server/ObjID", "getObjNum", "()J", "jc_rmi_objid_getObjNum", "i64")
	inst("java/rmi/server/ObjID", "hashCode", "()I", "jc_rmi_objid_hashCode", "i32")
	inst("java/rmi/server/ObjID", "equals", "(Ljava/lang/Object;)Z", "jc_rmi_objid_equals", "i32", "i64")
	inst("java/rmi/server/ObjID", "toString", "()Ljava/lang/String;", "jc_rmi_objid_toString", "i64")
	inst("java/rmi/server/UID", "<init>", "()V", "jc_rmi_uid_init", "void")
	inst("java/rmi/server/UID", "<init>", "(S)V", "jc_rmi_uid_init_short", "void", "i32")
	inst("java/rmi/server/UID", "hashCode", "()I", "jc_rmi_uid_hashCode", "i32")
	inst("java/rmi/server/UID", "equals", "(Ljava/lang/Object;)Z", "jc_rmi_uid_equals", "i32", "i64")
	inst("java/rmi/server/UID", "toString", "()Ljava/lang/String;", "jc_rmi_uid_toString", "i64")
	for _, owner := range []string{"java/rmi/dgc/VMID", "java/rmi/dgc/Lease"} {
		inst(owner, "hashCode", "()I", "jc_rmi_vmid_hashCode", "i32")
		inst(owner, "equals", "(Ljava/lang/Object;)Z", "jc_rmi_vmid_equals", "i32", "i64")
		inst(owner, "toString", "()Ljava/lang/String;", "jc_rmi_vmid_toString", "i64")
	}
	inst("java/rmi/dgc/VMID", "<init>", "()V", "jc_rmi_vmid_init", "void")
	inst("java/rmi/dgc/VMID", "isUnique", "()Z", "jc_rmi_vmid_isUnique", "i32")
	inst("java/rmi/dgc/Lease", "<init>", "(Ljava/rmi/dgc/VMID;J)V", "jc_rmi_lease_init", "void", "i64", "i64")
	inst("java/rmi/dgc/Lease", "getVMID", "()Ljava/rmi/dgc/VMID;", "jc_rmi_lease_getVMID", "i64")
	inst("java/rmi/dgc/Lease", "getValue", "()J", "jc_rmi_lease_getValue", "i64")
	inst("java/rmi/dgc/DGC", "dirty", "([Ljava/rmi/server/ObjID;JLjava/rmi/dgc/Lease;)Ljava/rmi/dgc/Lease;", "jc_rmi_dgc_dirty", "i64", "i64", "i64", "i64")
	inst("java/rmi/dgc/DGC", "clean", "([Ljava/rmi/server/ObjID;JLjava/rmi/dgc/VMID;Z)V", "jc_rmi_dgc_clean", "void", "i64", "i64", "i64", "i32")

	// MarshalledObject.
	inst("java/rmi/MarshalledObject", "<init>", "(Ljava/lang/Object;)V", "jc_rmi_marshalled_init", "void", "i64")
	inst("java/rmi/MarshalledObject", "<init>", "(Ljava/lang/Object;Ljava/io/ObjectInputFilter;)V", "jc_rmi_marshalled_init_filter", "void", "i64", "i64")
	inst("java/rmi/MarshalledObject", "get", "()Ljava/lang/Object;", "jc_rmi_marshalled_get", "i64")
	inst("java/rmi/MarshalledObject", "hashCode", "()I", "jc_rmi_marshalled_hashCode", "i32")
	inst("java/rmi/MarshalledObject", "equals", "(Ljava/lang/Object;)Z", "jc_rmi_marshalled_equals", "i32", "i64")

	// RMIClassLoader.
	stat("java/rmi/server/RMIClassLoader", "loadClass", "(Ljava/lang/String;)Ljava/lang/Class;", "jc_rmi_classloader_load1", "i64", "i64")
	stat("java/rmi/server/RMIClassLoader", "loadClass", "(Ljava/lang/String;Ljava/lang/String;)Ljava/lang/Class;", "jc_rmi_classloader_load2", "i64", "i64", "i64")
	stat("java/rmi/server/RMIClassLoader", "loadClass", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/ClassLoader;)Ljava/lang/Class;",
		"jc_rmi_classloader_load3", "i64", "i64", "i64", "i64")
	stat("java/rmi/server/RMIClassLoader", "loadProxyClass", "(Ljava/lang/String;[Ljava/lang/String;)Ljava/lang/Class;", "jc_rmi_classloader_loadProxy1", "i64", "i64", "i64")
	stat("java/rmi/server/RMIClassLoader", "loadProxyClass", "(Ljava/lang/String;[Ljava/lang/String;Ljava/lang/ClassLoader;)Ljava/lang/Class;",
		"jc_rmi_classloader_loadProxy2", "i64", "i64", "i64", "i64")
	stat("java/rmi/server/RMIClassLoader", "getClassLoader", "(Ljava/lang/String;)Ljava/lang/ClassLoader;", "jc_rmi_classloader_getClassLoader1", "i64", "i64")
	stat("java/rmi/server/RMIClassLoader", "getClassLoader", "(Ljava/lang/String;Ljava/lang/ClassLoader;)Ljava/lang/ClassLoader;",
		"jc_rmi_classloader_getClassLoader2", "i64", "i64", "i64")
	stat("java/rmi/server/RMIClassLoader", "getClassAnnotation", "(Ljava/lang/Class;)Ljava/lang/String;", "jc_rmi_classloader_getClassAnnotation", "i64", "i64")
	stat("java/rmi/server/RMIClassLoader", "getSecurityContext", "(Ljava/lang/Class;)Ljava/lang/Object;", "jc_rmi_classloader_getSecurityContext", "i64", "i64")
	stat("java/rmi/server/RMIClassLoader", "getDefaultProviderInstance", "()Ljava/rmi/server/RMIClassLoaderSpi;", "jc_rmi_classloader_defaultProvider", "i64")
	stat("java/rmi/server/RMIClassLoader", "loadClass", "(Ljava/net/URL;Ljava/lang/String;)Ljava/lang/Class;", "jc_rmi_classloader_load_url", "i64", "i64", "i64")
	for _, sig := range [][2]string{
		{"loadClass", "(Ljava/lang/String;)Ljava/lang/Class;"},
		{"loadClass", "(Ljava/lang/String;Ljava/lang/String;)Ljava/lang/Class;"},
		{"loadClass", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/ClassLoader;)Ljava/lang/Class;"},
		{"loadProxyClass", "(Ljava/lang/String;[Ljava/lang/String;)Ljava/lang/Class;"},
		{"loadProxyClass", "(Ljava/lang/String;[Ljava/lang/String;Ljava/lang/ClassLoader;)Ljava/lang/Class;"},
		{"getClassLoader", "(Ljava/lang/String;)Ljava/lang/ClassLoader;"},
		{"getClassLoader", "(Ljava/lang/String;Ljava/lang/ClassLoader;)Ljava/lang/ClassLoader;"},
		{"getClassAnnotation", "(Ljava/lang/Class;)Ljava/lang/String;"},
	} {
		sym := map[string]string{
			"loadClass": "jc_rmi_classloader_load1", "loadProxyClass": "jc_rmi_classloader_loadProxy1",
			"getClassLoader": "jc_rmi_classloader_getClassLoader1", "getClassAnnotation": "jc_rmi_classloader_getClassAnnotation",
		}[sig[0]]
		if sig[0] == "loadClass" && strings.Count(sig[1], ";") > 2 {
			sym = "jc_rmi_classloader_load3"
		} else if sig[0] == "loadClass" && strings.Count(sig[1], ";") == 2 {
			sym = "jc_rmi_classloader_load2"
		}
		if sig[0] == "loadProxyClass" && strings.Contains(sig[1], "ClassLoader") {
			sym = "jc_rmi_classloader_loadProxy2"
		}
		if sig[0] == "getClassLoader" && strings.Contains(sig[1], "ClassLoader") {
			sym = "jc_rmi_classloader_getClassLoader2"
		}
		params := []string{"i64"}
		if sig[0] == "loadClass" {
			params = []string{"i64"}
			if strings.Count(sig[1], ";") == 2 {
				params = []string{"i64", "i64"}
			}
			if strings.Count(sig[1], ";") > 2 {
				params = []string{"i64", "i64", "i64"}
			}
		}
		if sig[0] == "loadProxyClass" {
			params = []string{"i64", "i64"}
			if strings.Contains(sig[1], "ClassLoader") {
				params = []string{"i64", "i64", "i64"}
			}
		}
		if sig[0] == "getClassLoader" {
			params = []string{"i64"}
			if strings.Contains(sig[1], "ClassLoader") {
				params = []string{"i64", "i64"}
			}
		}
		inst("java/rmi/server/RMIClassLoaderSpi", sig[0], sig[1], sym, "i64", params...)
	}

	// Socket factories.
	stat("java/rmi/server/RMISocketFactory", "getSocketFactory", "()Ljava/rmi/server/RMISocketFactory;", "jc_rmi_sockfac_get", "i64")
	stat("java/rmi/server/RMISocketFactory", "setSocketFactory", "(Ljava/rmi/server/RMISocketFactory;)V", "jc_rmi_sockfac_set", "void", "i64")
	stat("java/rmi/server/RMISocketFactory", "getDefaultSocketFactory", "()Ljava/rmi/server/RMISocketFactory;", "jc_rmi_sockfac_default", "i64")
	stat("java/rmi/server/RMISocketFactory", "createSocket", "(Ljava/lang/String;I)Ljava/net/Socket;", "jc_rmi_sockfac_createSocket_static", "i64", "i64", "i32")
	stat("java/rmi/server/RMISocketFactory", "createServerSocket", "(I)Ljava/net/ServerSocket;", "jc_rmi_sockfac_createServerSocket_static", "i64", "i32")
	for _, owner := range []string{"java/rmi/server/RMISocketFactory", "jc/RmiSocketFactoryImpl"} {
		inst(owner, "createSocket", "(Ljava/lang/String;I)Ljava/net/Socket;", "jc_rmi_sockfac_createSocket", "i64", "i64", "i32")
		inst(owner, "createServerSocket", "(I)Ljava/net/ServerSocket;", "jc_rmi_sockfac_createServerSocket", "i64", "i32")
		inst(owner, "<init>", "()V", "jc_rmi_sockfac_init", "void")
	}

	// PortableRemoteObject and Resolver helpers.
	inst("javax/rmi/PortableRemoteObject", "<init>", "()V", "jc_rmi_noop", "void")
	stat("javax/rmi/PortableRemoteObject", "narrow", "(Ljava/lang/Object;Ljava/lang/Class;)Ljava/lang/Object;", "jc_rmi_narrow", "i64", "i64", "i64")
	stat("javax/rmi/PortableRemoteObject", "exportObject", "(Ljava/rmi/Remote;)V", "jc_rmi_export1", "void", "i64")
	stat("javax/rmi/PortableRemoteObject", "toStub", "(Ljava/rmi/Remote;)Ljava/rmi/Remote;", "jc_rmi_remoteobject_toStub_static", "i64", "i64")
	stat("javax/rmi/PortableRemoteObject", "unexportObject", "(Ljava/rmi/Remote;)V", "jc_rmi_unexport_void", "void", "i64")
	stat("javax/rmi/PortableRemoteObject", "connect", "(Ljava/rmi/Remote;Ljava/rmi/Remote;)V", "jc_rmi_noop2", "void", "i64", "i64")

	addExtraRuntimeDecl("jc_rmi_handler_invoke", "i64", "i64", "i64", "i64", "i64")

	// Optional log stream / Skeleton / RemoteCall shims.
	stat("java/rmi/server/LogStream", "getOutputStream", "()Ljava/io/PrintStream;", "jc_rmi_logstream_get", "i64")
	stat("java/rmi/server/LogStream", "setOutputStream", "(Ljava/io/OutputStream;)V", "jc_rmi_server_setLog", "void", "i64")
	stat("java/rmi/server/LogStream", "parseLevel", "(Ljava/lang/String;)I", "jc_rmi_logstream_parseLevel", "i32", "i64")
}

// Keep strings imported even when build tags change.
var _ = strings.Builder{}

// buildRmiHandler creates the synthetic InvocationHandler used by remote
// dynamic proxies. Its invoke method delegates to runtime/jc_rmi.c.
func (w *World) buildRmiHandler() {
	if w.Classes["jc/RmiHandler"] != nil && w.Classes["jc/RmiHandler"].Synthetic {
		return
	}
	obj := w.mustClass("java/lang/Object")
	iface := w.mustClass("java/lang/reflect/InvocationHandler")
	if obj == nil || iface == nil {
		return
	}
	sig, err := classfile.ParseMethodSig("(Ljava/lang/Object;Ljava/lang/reflect/Method;[Ljava/lang/Object;)Ljava/lang/Object;")
	if err != nil {
		return
	}
	w.mustClass("java/lang/reflect/Method")
	w.mustClass("[Ljava/lang/Object;")
	cc := &ClassInfo{
		Name: "jc/RmiHandler", Synthetic: true, Sup: obj,
		Ifaces: []*ClassInfo{iface}, Fields: map[string]int{},
		Statics: map[string]*StaticField{}, Methods: map[string]*MethodInfo{},
		Slots: map[string]int{}, Size: objectHeaderSize + 8,
	}
	mi := &MethodInfo{Owner: cc, Name: "invoke",
		Desc: "(Ljava/lang/Object;Ljava/lang/reflect/Method;[Ljava/lang/Object;)Ljava/lang/Object;",
		Sig:  sig, Sym: "RMIH_invoke"}
	cc.Methods[mi.Name+mi.Desc] = mi
	// The builtin class definition in rmi.go is replaced by this synthetic
	// layout so proxy dispatch through InvocationHandler resolves RMIH_invoke.
	if existing, ok := w.Classes["jc/RmiHandler"]; ok {
		_ = existing
	}
	w.Classes["jc/RmiHandler"] = cc
	found := false
	for _, n := range w.Order {
		if n == "jc/RmiHandler" {
			found = true
			break
		}
	}
	if !found {
		w.Order = append(w.Order, "jc/RmiHandler")
	}
	w.RmiHandler = cc
}

// EmitRmiHandlerBodies emits the synthetic remote invocation handler body.
func (w *World) EmitRmiHandlerBodies(m *llvm.Module) error {
	ci := w.Classes["jc/RmiHandler"]
	if ci == nil || ci.CF != nil {
		return nil
	}
	mi := ci.Methods["invoke(Ljava/lang/Object;Ljava/lang/reflect/Method;[Ljava/lang/Object;)Ljava/lang/Object;"]
	if mi == nil || !w.IsReached(mi.Sym) {
		return nil
	}
	fn := m.Function(mi.Sym, "i64", []llvm.Arg{{Type: "i64"}, {Type: "i64"}, {Type: "i64"}, {Type: "i64"}})
	b := fn.Cur()
	r := b.Call("i64", "@jc_rmi_handler_invoke",
		llvm.Arg{Type: "i64", Val: "%a0"}, llvm.Arg{Type: "i64", Val: "%a1"},
		llvm.Arg{Type: "i64", Val: "%a2"}, llvm.Arg{Type: "i64", Val: "%a3"})
	b.Ret("i64", r)
	return nil
}

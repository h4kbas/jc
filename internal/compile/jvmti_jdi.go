package compile

// JVMTI/JDWP native agent plumbing and the com.sun.jdi client surface.
// Runtime implementations live in runtime/jc_jvmti.c, runtime/jc_jdwp.c and
// runtime/jc_jdi.c.

type JvmtiAgentConfig struct {
	Name       string
	Options    string
	HasOptions bool
	IsPath     bool
}

var jdiReq = []string{
	"java/lang/Object", "java/lang/String", "java/lang/Class", "java/lang/Thread",
	"java/lang/ThreadGroup", "java/lang/Throwable", "java/lang/Exception",
	"java/lang/RuntimeException", "java/lang/UnsupportedOperationException",
	"java/lang/IllegalArgumentException", "java/util/List", "java/util/ArrayList",
	"java/util/Map", "java/util/HashMap", "java/util/Set", "java/util/Collection",
	"java/util/Iterator", "java/lang/Comparable", "java/lang/Iterable",
	"com/sun/jdi/Bootstrap", "com/sun/jdi/VirtualMachineManager", "com/sun/jdi/VirtualMachine",
	"com/sun/jdi/Mirror", "com/sun/jdi/Type", "com/sun/jdi/ReferenceType",
	"com/sun/jdi/ClassType", "com/sun/jdi/InterfaceType", "com/sun/jdi/ArrayType",
	"com/sun/jdi/PrimitiveType", "com/sun/jdi/Method", "com/sun/jdi/Field",
	"com/sun/jdi/TypeComponent", "com/sun/jdi/Accessible", "com/sun/jdi/Locatable",
	"com/sun/jdi/Location", "com/sun/jdi/LocalVariable", "com/sun/jdi/StackFrame",
	"com/sun/jdi/Value", "com/sun/jdi/PrimitiveValue", "com/sun/jdi/BooleanValue",
	"com/sun/jdi/ByteValue", "com/sun/jdi/CharValue", "com/sun/jdi/ShortValue",
	"com/sun/jdi/IntegerValue", "com/sun/jdi/LongValue", "com/sun/jdi/FloatValue",
	"com/sun/jdi/DoubleValue", "com/sun/jdi/VoidValue", "com/sun/jdi/ObjectReference",
	"com/sun/jdi/StringReference", "com/sun/jdi/ArrayReference",
	"com/sun/jdi/ClassLoaderReference", "com/sun/jdi/ClassObjectReference",
	"com/sun/jdi/ThreadReference", "com/sun/jdi/ThreadGroupReference",
	"com/sun/jdi/ModuleReference", "com/sun/jdi/connect/Connector",
	"com/sun/jdi/connect/Connector$Argument", "com/sun/jdi/connect/Connector$StringArgument",
	"com/sun/jdi/connect/Connector$IntegerArgument", "com/sun/jdi/connect/Connector$BooleanArgument",
	"com/sun/jdi/connect/LaunchingConnector", "com/sun/jdi/connect/AttachingConnector",
	"com/sun/jdi/connect/ListeningConnector", "com/sun/jdi/connect/Transport",
	"com/sun/jdi/connect/IllegalConnectorArgumentsException",
	"com/sun/jdi/connect/VMStartException", "com/sun/jdi/connect/spi/Connection",
	"com/sun/jdi/connect/spi/TransportService",
	"com/sun/jdi/event/EventQueue", "com/sun/jdi/event/EventSet",
	"com/sun/jdi/event/EventIterator", "com/sun/jdi/event/Event",
	"com/sun/jdi/event/LocatableEvent", "com/sun/jdi/event/VMStartEvent",
	"com/sun/jdi/event/VMDeathEvent", "com/sun/jdi/event/ClassPrepareEvent",
	"com/sun/jdi/event/ClassLoadEvent", "com/sun/jdi/event/ClassUnloadEvent",
	"com/sun/jdi/event/BreakpointEvent", "com/sun/jdi/event/MethodEntryEvent",
	"com/sun/jdi/event/MethodExitEvent", "com/sun/jdi/event/ThreadStartEvent",
	"com/sun/jdi/event/ThreadDeathEvent", "com/sun/jdi/event/ExceptionEvent",
	"com/sun/jdi/event/StepEvent", "com/sun/jdi/event/WatchpointEvent",
	"com/sun/jdi/event/ModificationWatchpointEvent", "com/sun/jdi/event/AccessWatchpointEvent",
	"com/sun/jdi/request/EventRequestManager", "com/sun/jdi/request/EventRequest",
	"com/sun/jdi/request/BreakpointRequest", "com/sun/jdi/request/ClassPrepareRequest",
	"com/sun/jdi/request/ClassUnloadRequest", "com/sun/jdi/request/MethodEntryRequest",
	"com/sun/jdi/request/MethodExitRequest", "com/sun/jdi/request/ThreadStartRequest",
	"com/sun/jdi/request/ThreadDeathRequest", "com/sun/jdi/request/VMDeathRequest",
	"com/sun/jdi/request/StepRequest", "com/sun/jdi/request/ExceptionRequest",
	"com/sun/jdi/request/WatchpointRequest", "com/sun/jdi/request/AccessWatchpointRequest",
	"com/sun/jdi/request/ModificationWatchpointRequest",
	"com/sun/jdi/AbsentInformationException", "com/sun/jdi/ClassNotLoadedException",
	"com/sun/jdi/ClassNotPreparedException", "com/sun/jdi/IncompatibleThreadStateException",
	"com/sun/jdi/InternalException", "com/sun/jdi/InvalidStackFrameException",
	"com/sun/jdi/InvalidTypeException", "com/sun/jdi/ObjectCollectedException",
	"com/sun/jdi/VMDisconnectedException", "com/sun/jdi/VMCannotBeModifiedException",
	"com/sun/jdi/VMOutOfMemoryException", "com/sun/jdi/InvocationException",
	"com/sun/jdi/NativeMethodException", "com/sun/jdi/InvalidCodeIndexException",
	"com/sun/jdi/InvalidLineNumberException",
	"jc/JdiManager", "jc/JdiConnector", "jc/JdiLaunchConnector", "jc/JdiAttachConnector",
	"jc/JdiListenConnector", "jc/JdiStringArg", "jc/JdiIntArg", "jc/JdiBoolArg",
	"jc/JdiVM", "jc/JdiType", "jc/JdiClassType", "jc/JdiInterfaceType", "jc/JdiArrayType",
	"jc/JdiPrimitiveType", "jc/JdiMethod", "jc/JdiField", "jc/JdiLocation",
	"jc/JdiObjectRef", "jc/JdiStringRef", "jc/JdiArrayRef", "jc/JdiThreadRef",
	"jc/JdiThreadGroupRef", "jc/JdiClassLoaderRef", "jc/JdiClassObjectRef",
	"jc/JdiInteger", "jc/JdiLong", "jc/JdiBoolean", "jc/JdiByte", "jc/JdiChar",
	"jc/JdiShort", "jc/JdiFloat", "jc/JdiDouble", "jc/JdiVoid", "jc/JdiStackFrame",
	"jc/JdiLocalVar", "jc/JdiEventQueue", "jc/JdiEventSet", "jc/JdiEventIterator",
	"jc/JdiEvent", "jc/JdiVMStartEvent", "jc/JdiVMDeathEvent", "jc/JdiClassPrepareEvent",
	"jc/JdiClassLoadEvent", "jc/JdiClassUnloadEvent", "jc/JdiBreakpointEvent",
	"jc/JdiMethodEntryEvent", "jc/JdiMethodExitEvent", "jc/JdiThreadStartEvent",
	"jc/JdiThreadDeathEvent", "jc/JdiExceptionEvent", "jc/JdiStepEvent",
	"jc/JdiRequestManager", "jc/JdiRequest", "jc/JdiBreakpointRequest",
	"jc/JdiClassPrepareRequest", "jc/JdiClassUnloadRequest", "jc/JdiMethodEntryRequest",
	"jc/JdiMethodExitRequest", "jc/JdiThreadStartRequest", "jc/JdiThreadDeathRequest",
	"jc/JdiVMDeathRequest", "jc/JdiFilter",
}

func init() {
	for name, def := range map[string]builtinDef{
		"ic/JdiDummy":                                            {Name: "ic/JdiDummy", Super: "java/lang/Object", Size: 8},
		"com/sun/jdi/Bootstrap":                                  {Name: "com/sun/jdi/Bootstrap", Super: "java/lang/Object", Size: 8},
		"com/sun/jdi/VirtualMachineManager":                      {Name: "com/sun/jdi/VirtualMachineManager", Super: "java/lang/Object", IsIface: true},
		"com/sun/jdi/VirtualMachine":                             {Name: "com/sun/jdi/VirtualMachine", Super: "java/lang/Object", IsIface: true},
		"com/sun/jdi/Mirror":                                     {Name: "com/sun/jdi/Mirror", Super: "java/lang/Object", IsIface: true},
		"com/sun/jdi/Type":                                       {Name: "com/sun/jdi/Type", Super: "java/lang/Object", IsIface: true},
		"com/sun/jdi/ReferenceType":                              {Name: "com/sun/jdi/ReferenceType", Super: "java/lang/Object", IsIface: true},
		"com/sun/jdi/ClassType":                                  {Name: "com/sun/jdi/ClassType", Super: "java/lang/Object", IsIface: true},
		"com/sun/jdi/InterfaceType":                              {Name: "com/sun/jdi/InterfaceType", Super: "java/lang/Object", IsIface: true},
		"com/sun/jdi/ArrayType":                                  {Name: "com/sun/jdi/ArrayType", Super: "java/lang/Object", IsIface: true},
		"com/sun/jdi/PrimitiveType":                              {Name: "com/sun/jdi/PrimitiveType", Super: "java/lang/Object", IsIface: true},
		"com/sun/jdi/BooleanType":                                {Name: "com/sun/jdi/BooleanType", Super: "java/lang/Object", IsIface: true},
		"com/sun/jdi/ByteType":                                   {Name: "com/sun/jdi/ByteType", Super: "java/lang/Object", IsIface: true},
		"com/sun/jdi/CharType":                                   {Name: "com/sun/jdi/CharType", Super: "java/lang/Object", IsIface: true},
		"com/sun/jdi/ShortType":                                  {Name: "com/sun/jdi/ShortType", Super: "java/lang/Object", IsIface: true},
		"com/sun/jdi/IntegerType":                                {Name: "com/sun/jdi/IntegerType", Super: "java/lang/Object", IsIface: true},
		"com/sun/jdi/LongType":                                   {Name: "com/sun/jdi/LongType", Super: "java/lang/Object", IsIface: true},
		"com/sun/jdi/FloatType":                                  {Name: "com/sun/jdi/FloatType", Super: "java/lang/Object", IsIface: true},
		"com/sun/jdi/DoubleType":                                 {Name: "com/sun/jdi/DoubleType", Super: "java/lang/Object", IsIface: true},
		"com/sun/jdi/VoidType":                                   {Name: "com/sun/jdi/VoidType", Super: "java/lang/Object", IsIface: true},
		"com/sun/jdi/Method":                                     {Name: "com/sun/jdi/Method", Super: "java/lang/Object", IsIface: true},
		"com/sun/jdi/Field":                                      {Name: "com/sun/jdi/Field", Super: "java/lang/Object", IsIface: true},
		"com/sun/jdi/TypeComponent":                              {Name: "com/sun/jdi/TypeComponent", Super: "java/lang/Object", IsIface: true},
		"com/sun/jdi/Accessible":                                 {Name: "com/sun/jdi/Accessible", Super: "java/lang/Object", IsIface: true},
		"com/sun/jdi/Locatable":                                  {Name: "com/sun/jdi/Locatable", Super: "java/lang/Object", IsIface: true},
		"com/sun/jdi/Location":                                   {Name: "com/sun/jdi/Location", Super: "java/lang/Object", IsIface: true},
		"com/sun/jdi/LocalVariable":                              {Name: "com/sun/jdi/LocalVariable", Super: "java/lang/Object", IsIface: true},
		"com/sun/jdi/StackFrame":                                 {Name: "com/sun/jdi/StackFrame", Super: "java/lang/Object", IsIface: true},
		"com/sun/jdi/Value":                                      {Name: "com/sun/jdi/Value", Super: "java/lang/Object", IsIface: true},
		"com/sun/jdi/PrimitiveValue":                             {Name: "com/sun/jdi/PrimitiveValue", Super: "java/lang/Object", IsIface: true},
		"com/sun/jdi/BooleanValue":                               {Name: "com/sun/jdi/BooleanValue", Super: "java/lang/Object", IsIface: true},
		"com/sun/jdi/ByteValue":                                  {Name: "com/sun/jdi/ByteValue", Super: "java/lang/Object", IsIface: true},
		"com/sun/jdi/CharValue":                                  {Name: "com/sun/jdi/CharValue", Super: "java/lang/Object", IsIface: true},
		"com/sun/jdi/ShortValue":                                 {Name: "com/sun/jdi/ShortValue", Super: "java/lang/Object", IsIface: true},
		"com/sun/jdi/IntegerValue":                               {Name: "com/sun/jdi/IntegerValue", Super: "java/lang/Object", IsIface: true},
		"com/sun/jdi/LongValue":                                  {Name: "com/sun/jdi/LongValue", Super: "java/lang/Object", IsIface: true},
		"com/sun/jdi/FloatValue":                                 {Name: "com/sun/jdi/FloatValue", Super: "java/lang/Object", IsIface: true},
		"com/sun/jdi/DoubleValue":                                {Name: "com/sun/jdi/DoubleValue", Super: "java/lang/Object", IsIface: true},
		"com/sun/jdi/VoidValue":                                  {Name: "com/sun/jdi/VoidValue", Super: "java/lang/Object", IsIface: true},
		"com/sun/jdi/ObjectReference":                            {Name: "com/sun/jdi/ObjectReference", Super: "java/lang/Object", IsIface: true},
		"com/sun/jdi/StringReference":                            {Name: "com/sun/jdi/StringReference", Super: "java/lang/Object", IsIface: true},
		"com/sun/jdi/ArrayReference":                             {Name: "com/sun/jdi/ArrayReference", Super: "java/lang/Object", IsIface: true},
		"com/sun/jdi/ClassLoaderReference":                       {Name: "com/sun/jdi/ClassLoaderReference", Super: "java/lang/Object", IsIface: true},
		"com/sun/jdi/ClassObjectReference":                       {Name: "com/sun/jdi/ClassObjectReference", Super: "java/lang/Object", IsIface: true},
		"com/sun/jdi/ThreadReference":                            {Name: "com/sun/jdi/ThreadReference", Super: "java/lang/Object", IsIface: true},
		"com/sun/jdi/ThreadGroupReference":                       {Name: "com/sun/jdi/ThreadGroupReference", Super: "java/lang/Object", IsIface: true},
		"com/sun/jdi/ModuleReference":                            {Name: "com/sun/jdi/ModuleReference", Super: "java/lang/Object", IsIface: true},
		"com/sun/jdi/connect/Connector":                          {Name: "com/sun/jdi/connect/Connector", Super: "java/lang/Object", IsIface: true},
		"com/sun/jdi/connect/Connector$Argument":                 {Name: "com/sun/jdi/connect/Connector$Argument", Super: "java/lang/Object", IsIface: true},
		"com/sun/jdi/connect/Connector$StringArgument":           {Name: "com/sun/jdi/connect/Connector$StringArgument", Super: "java/lang/Object", IsIface: true},
		"com/sun/jdi/connect/Connector$IntegerArgument":          {Name: "com/sun/jdi/connect/Connector$IntegerArgument", Super: "java/lang/Object", IsIface: true},
		"com/sun/jdi/connect/Connector$BooleanArgument":          {Name: "com/sun/jdi/connect/Connector$BooleanArgument", Super: "java/lang/Object", IsIface: true},
		"com/sun/jdi/connect/LaunchingConnector":                 {Name: "com/sun/jdi/connect/LaunchingConnector", Super: "java/lang/Object", IsIface: true},
		"com/sun/jdi/connect/AttachingConnector":                 {Name: "com/sun/jdi/connect/AttachingConnector", Super: "java/lang/Object", IsIface: true},
		"com/sun/jdi/connect/ListeningConnector":                 {Name: "com/sun/jdi/connect/ListeningConnector", Super: "java/lang/Object", IsIface: true},
		"com/sun/jdi/connect/Transport":                          {Name: "com/sun/jdi/connect/Transport", Super: "java/lang/Object", IsIface: true},
		"com/sun/jdi/connect/IllegalConnectorArgumentsException": {Name: "com/sun/jdi/connect/IllegalConnectorArgumentsException", Super: "java/lang/Exception", Size: 24},
		"com/sun/jdi/connect/VMStartException":                   {Name: "com/sun/jdi/connect/VMStartException", Super: "java/lang/Exception", Size: 24},
		"com/sun/jdi/connect/spi/Connection":                     {Name: "com/sun/jdi/connect/spi/Connection", Super: "java/lang/Object", IsIface: true},
		"com/sun/jdi/connect/spi/TransportService":               {Name: "com/sun/jdi/connect/spi/TransportService", Super: "java/lang/Object", IsIface: true},
		"com/sun/jdi/event/EventQueue":                           {Name: "com/sun/jdi/event/EventQueue", Super: "java/lang/Object", IsIface: true},
		"com/sun/jdi/event/EventSet":                             {Name: "com/sun/jdi/event/EventSet", Super: "java/lang/Object", IsIface: true},
		"com/sun/jdi/event/EventIterator":                        {Name: "com/sun/jdi/event/EventIterator", Super: "java/lang/Object", IsIface: true},
		"com/sun/jdi/event/Event":                                {Name: "com/sun/jdi/event/Event", Super: "java/lang/Object", IsIface: true},
		"com/sun/jdi/event/LocatableEvent":                       {Name: "com/sun/jdi/event/LocatableEvent", Super: "java/lang/Object", IsIface: true},
		"com/sun/jdi/event/VMStartEvent":                         {Name: "com/sun/jdi/event/VMStartEvent", Super: "java/lang/Object", IsIface: true},
		"com/sun/jdi/event/VMDeathEvent":                         {Name: "com/sun/jdi/event/VMDeathEvent", Super: "java/lang/Object", IsIface: true},
		"com/sun/jdi/event/ClassPrepareEvent":                    {Name: "com/sun/jdi/event/ClassPrepareEvent", Super: "java/lang/Object", IsIface: true},
		"com/sun/jdi/event/ClassLoadEvent":                       {Name: "com/sun/jdi/event/ClassLoadEvent", Super: "java/lang/Object", IsIface: true},
		"com/sun/jdi/event/ClassUnloadEvent":                     {Name: "com/sun/jdi/event/ClassUnloadEvent", Super: "java/lang/Object", IsIface: true},
		"com/sun/jdi/event/BreakpointEvent":                      {Name: "com/sun/jdi/event/BreakpointEvent", Super: "java/lang/Object", IsIface: true},
		"com/sun/jdi/event/MethodEntryEvent":                     {Name: "com/sun/jdi/event/MethodEntryEvent", Super: "java/lang/Object", IsIface: true},
		"com/sun/jdi/event/MethodExitEvent":                      {Name: "com/sun/jdi/event/MethodExitEvent", Super: "java/lang/Object", IsIface: true},
		"com/sun/jdi/event/ThreadStartEvent":                     {Name: "com/sun/jdi/event/ThreadStartEvent", Super: "java/lang/Object", IsIface: true},
		"com/sun/jdi/event/ThreadDeathEvent":                     {Name: "com/sun/jdi/event/ThreadDeathEvent", Super: "java/lang/Object", IsIface: true},
		"com/sun/jdi/event/ExceptionEvent":                       {Name: "com/sun/jdi/event/ExceptionEvent", Super: "java/lang/Object", IsIface: true},
		"com/sun/jdi/event/StepEvent":                            {Name: "com/sun/jdi/event/StepEvent", Super: "java/lang/Object", IsIface: true},
		"com/sun/jdi/event/WatchpointEvent":                      {Name: "com/sun/jdi/event/WatchpointEvent", Super: "java/lang/Object", IsIface: true},
		"com/sun/jdi/event/ModificationWatchpointEvent":          {Name: "com/sun/jdi/event/ModificationWatchpointEvent", Super: "java/lang/Object", IsIface: true},
		"com/sun/jdi/event/AccessWatchpointEvent":                {Name: "com/sun/jdi/event/AccessWatchpointEvent", Super: "java/lang/Object", IsIface: true},
		"com/sun/jdi/request/EventRequestManager":                {Name: "com/sun/jdi/request/EventRequestManager", Super: "java/lang/Object", IsIface: true},
		"com/sun/jdi/request/EventRequest":                       {Name: "com/sun/jdi/request/EventRequest", Super: "java/lang/Object", IsIface: true},
		"com/sun/jdi/request/BreakpointRequest":                  {Name: "com/sun/jdi/request/BreakpointRequest", Super: "java/lang/Object", IsIface: true},
		"com/sun/jdi/request/ClassPrepareRequest":                {Name: "com/sun/jdi/request/ClassPrepareRequest", Super: "java/lang/Object", IsIface: true},
		"com/sun/jdi/request/ClassUnloadRequest":                 {Name: "com/sun/jdi/request/ClassUnloadRequest", Super: "java/lang/Object", IsIface: true},
		"com/sun/jdi/request/MethodEntryRequest":                 {Name: "com/sun/jdi/request/MethodEntryRequest", Super: "java/lang/Object", IsIface: true},
		"com/sun/jdi/request/MethodExitRequest":                  {Name: "com/sun/jdi/request/MethodExitRequest", Super: "java/lang/Object", IsIface: true},
		"com/sun/jdi/request/ThreadStartRequest":                 {Name: "com/sun/jdi/request/ThreadStartRequest", Super: "java/lang/Object", IsIface: true},
		"com/sun/jdi/request/ThreadDeathRequest":                 {Name: "com/sun/jdi/request/ThreadDeathRequest", Super: "java/lang/Object", IsIface: true},
		"com/sun/jdi/request/VMDeathRequest":                     {Name: "com/sun/jdi/request/VMDeathRequest", Super: "java/lang/Object", IsIface: true},
		"com/sun/jdi/request/StepRequest":                        {Name: "com/sun/jdi/request/StepRequest", Super: "java/lang/Object", IsIface: true},
		"com/sun/jdi/request/ExceptionRequest":                   {Name: "com/sun/jdi/request/ExceptionRequest", Super: "java/lang/Object", IsIface: true},
		"com/sun/jdi/request/WatchpointRequest":                  {Name: "com/sun/jdi/request/WatchpointRequest", Super: "java/lang/Object", IsIface: true},
		"com/sun/jdi/request/AccessWatchpointRequest":            {Name: "com/sun/jdi/request/AccessWatchpointRequest", Super: "java/lang/Object", IsIface: true},
		"com/sun/jdi/request/ModificationWatchpointRequest":      {Name: "com/sun/jdi/request/ModificationWatchpointRequest", Super: "java/lang/Object", IsIface: true},
		"com/sun/jdi/AbsentInformationException":                 {Name: "com/sun/jdi/AbsentInformationException", Super: "java/lang/Exception", Size: 24},
		"com/sun/jdi/ClassNotLoadedException":                    {Name: "com/sun/jdi/ClassNotLoadedException", Super: "java/lang/Exception", Size: 24},
		"com/sun/jdi/ClassNotPreparedException":                  {Name: "com/sun/jdi/ClassNotPreparedException", Super: "java/lang/RuntimeException", Size: 24},
		"com/sun/jdi/IncompatibleThreadStateException":           {Name: "com/sun/jdi/IncompatibleThreadStateException", Super: "java/lang/Exception", Size: 24},
		"com/sun/jdi/InternalException":                          {Name: "com/sun/jdi/InternalException", Super: "java/lang/RuntimeException", Size: 24},
		"com/sun/jdi/InvalidStackFrameException":                 {Name: "com/sun/jdi/InvalidStackFrameException", Super: "java/lang/RuntimeException", Size: 24},
		"com/sun/jdi/InvalidTypeException":                       {Name: "com/sun/jdi/InvalidTypeException", Super: "java/lang/Exception", Size: 24},
		"com/sun/jdi/ObjectCollectedException":                   {Name: "com/sun/jdi/ObjectCollectedException", Super: "java/lang/RuntimeException", Size: 24},
		"com/sun/jdi/VMDisconnectedException":                    {Name: "com/sun/jdi/VMDisconnectedException", Super: "java/lang/RuntimeException", Size: 24},
		"com/sun/jdi/VMCannotBeModifiedException":                {Name: "com/sun/jdi/VMCannotBeModifiedException", Super: "java/lang/UnsupportedOperationException", Size: 24},
		"com/sun/jdi/VMOutOfMemoryException":                     {Name: "com/sun/jdi/VMOutOfMemoryException", Super: "java/lang/RuntimeException", Size: 24},
		"com/sun/jdi/InvocationException":                        {Name: "com/sun/jdi/InvocationException", Super: "java/lang/Exception", Size: 24},
		"com/sun/jdi/NativeMethodException":                      {Name: "com/sun/jdi/NativeMethodException", Super: "java/lang/RuntimeException", Size: 24},
		"com/sun/jdi/InvalidCodeIndexException":                  {Name: "com/sun/jdi/InvalidCodeIndexException", Super: "java/lang/RuntimeException", Size: 24},
		"com/sun/jdi/InvalidLineNumberException":                 {Name: "com/sun/jdi/InvalidLineNumberException", Super: "java/lang/RuntimeException", Size: 24},

		"jc/JdiManager":             {Name: "jc/JdiManager", Super: "java/lang/Object", Size: 24},
		"jc/JdiConnector":           {Name: "jc/JdiConnector", Super: "java/lang/Object", Size: 16},
		"jc/JdiTransport":           {Name: "jc/JdiTransport", Super: "java/lang/Object", Size: 16},
		"jc/JdiLaunchConnector":     {Name: "jc/JdiLaunchConnector", Super: "jc/JdiConnector", Size: 16},
		"jc/JdiAttachConnector":     {Name: "jc/JdiAttachConnector", Super: "jc/JdiConnector", Size: 16},
		"jc/JdiListenConnector":     {Name: "jc/JdiListenConnector", Super: "jc/JdiConnector", Size: 16},
		"jc/JdiStringArg":           {Name: "jc/JdiStringArg", Super: "java/lang/Object", Size: 16},
		"jc/JdiIntArg":              {Name: "jc/JdiIntArg", Super: "java/lang/Object", Size: 16},
		"jc/JdiBoolArg":             {Name: "jc/JdiBoolArg", Super: "java/lang/Object", Size: 16},
		"jc/JdiVM":                  {Name: "jc/JdiVM", Super: "java/lang/Object", Size: 16},
		"jc/JdiType":                {Name: "jc/JdiType", Super: "java/lang/Object", Size: 16},
		"jc/JdiClassType":           {Name: "jc/JdiClassType", Super: "jc/JdiType", Size: 16},
		"jc/JdiInterfaceType":       {Name: "jc/JdiInterfaceType", Super: "jc/JdiType", Size: 16},
		"jc/JdiArrayType":           {Name: "jc/JdiArrayType", Super: "jc/JdiType", Size: 16},
		"jc/JdiPrimitiveType":       {Name: "jc/JdiPrimitiveType", Super: "java/lang/Object", Size: 16},
		"jc/JdiMethod":              {Name: "jc/JdiMethod", Super: "java/lang/Object", Size: 16},
		"jc/JdiField":               {Name: "jc/JdiField", Super: "java/lang/Object", Size: 16},
		"jc/JdiLocation":            {Name: "jc/JdiLocation", Super: "java/lang/Object", Size: 16},
		"jc/JdiObjectRef":           {Name: "jc/JdiObjectRef", Super: "java/lang/Object", Size: 16},
		"jc/JdiStringRef":           {Name: "jc/JdiStringRef", Super: "jc/JdiObjectRef", Size: 16},
		"jc/JdiArrayRef":            {Name: "jc/JdiArrayRef", Super: "jc/JdiObjectRef", Size: 16},
		"jc/JdiThreadRef":           {Name: "jc/JdiThreadRef", Super: "jc/JdiObjectRef", Size: 16},
		"jc/JdiThreadGroupRef":      {Name: "jc/JdiThreadGroupRef", Super: "jc/JdiObjectRef", Size: 16},
		"jc/JdiClassLoaderRef":      {Name: "jc/JdiClassLoaderRef", Super: "jc/JdiObjectRef", Size: 16},
		"jc/JdiClassObjectRef":      {Name: "jc/JdiClassObjectRef", Super: "jc/JdiObjectRef", Size: 16},
		"jc/JdiInteger":             {Name: "jc/JdiInteger", Super: "java/lang/Object", Size: 16},
		"jc/JdiLong":                {Name: "jc/JdiLong", Super: "java/lang/Object", Size: 16},
		"jc/JdiBoolean":             {Name: "jc/JdiBoolean", Super: "java/lang/Object", Size: 16},
		"jc/JdiByte":                {Name: "jc/JdiByte", Super: "java/lang/Object", Size: 16},
		"jc/JdiChar":                {Name: "jc/JdiChar", Super: "java/lang/Object", Size: 16},
		"jc/JdiShort":               {Name: "jc/JdiShort", Super: "java/lang/Object", Size: 16},
		"jc/JdiFloat":               {Name: "jc/JdiFloat", Super: "java/lang/Object", Size: 16},
		"jc/JdiDouble":              {Name: "jc/JdiDouble", Super: "java/lang/Object", Size: 16},
		"jc/JdiVoid":                {Name: "jc/JdiVoid", Super: "java/lang/Object", Size: 16},
		"jc/JdiStackFrame":          {Name: "jc/JdiStackFrame", Super: "java/lang/Object", Size: 16},
		"jc/JdiLocalVar":            {Name: "jc/JdiLocalVar", Super: "java/lang/Object", Size: 16},
		"jc/JdiEventQueue":          {Name: "jc/JdiEventQueue", Super: "java/lang/Object", Size: 16},
		"jc/JdiEventSet":            {Name: "jc/JdiEventSet", Super: "java/lang/Object", Size: 16},
		"jc/JdiEventIterator":       {Name: "jc/JdiEventIterator", Super: "java/lang/Object", Size: 16},
		"jc/JdiEvent":               {Name: "jc/JdiEvent", Super: "java/lang/Object", Size: 16},
		"jc/JdiVMStartEvent":        {Name: "jc/JdiVMStartEvent", Super: "jc/JdiEvent", Size: 16},
		"jc/JdiVMDeathEvent":        {Name: "jc/JdiVMDeathEvent", Super: "jc/JdiEvent", Size: 16},
		"jc/JdiClassPrepareEvent":   {Name: "jc/JdiClassPrepareEvent", Super: "jc/JdiEvent", Size: 16},
		"jc/JdiClassLoadEvent":      {Name: "jc/JdiClassLoadEvent", Super: "jc/JdiEvent", Size: 16},
		"jc/JdiClassUnloadEvent":    {Name: "jc/JdiClassUnloadEvent", Super: "jc/JdiEvent", Size: 16},
		"jc/JdiBreakpointEvent":     {Name: "jc/JdiBreakpointEvent", Super: "jc/JdiEvent", Size: 16},
		"jc/JdiMethodEntryEvent":    {Name: "jc/JdiMethodEntryEvent", Super: "jc/JdiEvent", Size: 16},
		"jc/JdiMethodExitEvent":     {Name: "jc/JdiMethodExitEvent", Super: "jc/JdiEvent", Size: 16},
		"jc/JdiThreadStartEvent":    {Name: "jc/JdiThreadStartEvent", Super: "jc/JdiEvent", Size: 16},
		"jc/JdiThreadDeathEvent":    {Name: "jc/JdiThreadDeathEvent", Super: "jc/JdiEvent", Size: 16},
		"jc/JdiExceptionEvent":      {Name: "jc/JdiExceptionEvent", Super: "jc/JdiEvent", Size: 16},
		"jc/JdiStepEvent":           {Name: "jc/JdiStepEvent", Super: "jc/JdiEvent", Size: 16},
		"jc/JdiRequestManager":      {Name: "jc/JdiRequestManager", Super: "java/lang/Object", Size: 16},
		"jc/JdiRequest":             {Name: "jc/JdiRequest", Super: "java/lang/Object", Size: 16},
		"jc/JdiBreakpointRequest":   {Name: "jc/JdiBreakpointRequest", Super: "jc/JdiRequest", Size: 16},
		"jc/JdiClassPrepareRequest": {Name: "jc/JdiClassPrepareRequest", Super: "jc/JdiRequest", Size: 16},
		"jc/JdiClassUnloadRequest":  {Name: "jc/JdiClassUnloadRequest", Super: "jc/JdiRequest", Size: 16},
		"jc/JdiMethodEntryRequest":  {Name: "jc/JdiMethodEntryRequest", Super: "jc/JdiRequest", Size: 16},
		"jc/JdiMethodExitRequest":   {Name: "jc/JdiMethodExitRequest", Super: "jc/JdiRequest", Size: 16},
		"jc/JdiThreadStartRequest":  {Name: "jc/JdiThreadStartRequest", Super: "jc/JdiRequest", Size: 16},
		"jc/JdiThreadDeathRequest":  {Name: "jc/JdiThreadDeathRequest", Super: "jc/JdiRequest", Size: 16},
		"jc/JdiVMDeathRequest":      {Name: "jc/JdiVMDeathRequest", Super: "jc/JdiRequest", Size: 16},
		"jc/JdiFilter":              {Name: "jc/JdiFilter", Super: "java/lang/Object", Size: 16},
	} {
		builtinDefs[name] = def
	}
	// Remove placeholder definition accidentally listed above.
	delete(builtinDefs, "ic/JdiDummy")

	for name, ifaces := range map[string][]string{
		"jc/JdiManager":             {"com/sun/jdi/VirtualMachineManager"},
		"jc/JdiConnector":           {"com/sun/jdi/connect/Connector"},
		"jc/JdiTransport":           {"com/sun/jdi/connect/Transport"},
		"jc/JdiLaunchConnector":     {"com/sun/jdi/connect/LaunchingConnector", "com/sun/jdi/connect/Connector"},
		"jc/JdiAttachConnector":     {"com/sun/jdi/connect/AttachingConnector", "com/sun/jdi/connect/Connector"},
		"jc/JdiListenConnector":     {"com/sun/jdi/connect/ListeningConnector", "com/sun/jdi/connect/Connector"},
		"jc/JdiStringArg":           {"com/sun/jdi/connect/Connector$StringArgument", "com/sun/jdi/connect/Connector$Argument"},
		"jc/JdiIntArg":              {"com/sun/jdi/connect/Connector$IntegerArgument", "com/sun/jdi/connect/Connector$Argument"},
		"jc/JdiBoolArg":             {"com/sun/jdi/connect/Connector$BooleanArgument", "com/sun/jdi/connect/Connector$Argument"},
		"jc/JdiVM":                  {"com/sun/jdi/VirtualMachine", "com/sun/jdi/Mirror"},
		"jc/JdiClassType":           {"com/sun/jdi/ClassType", "com/sun/jdi/ReferenceType", "com/sun/jdi/Type", "com/sun/jdi/Accessible", "com/sun/jdi/Mirror", "java/lang/Comparable"},
		"jc/JdiInterfaceType":       {"com/sun/jdi/InterfaceType", "com/sun/jdi/ReferenceType", "com/sun/jdi/Type", "com/sun/jdi/Accessible", "com/sun/jdi/Mirror", "java/lang/Comparable"},
		"jc/JdiArrayType":           {"com/sun/jdi/ArrayType", "com/sun/jdi/ReferenceType", "com/sun/jdi/Type", "com/sun/jdi/Accessible", "com/sun/jdi/Mirror", "java/lang/Comparable"},
		"jc/JdiPrimitiveType":       {"com/sun/jdi/PrimitiveType", "com/sun/jdi/Type", "com/sun/jdi/Mirror"},
		"jc/JdiMethod":              {"com/sun/jdi/Method", "com/sun/jdi/TypeComponent", "com/sun/jdi/Accessible", "com/sun/jdi/Locatable", "com/sun/jdi/Mirror", "java/lang/Comparable"},
		"jc/JdiField":               {"com/sun/jdi/Field", "com/sun/jdi/TypeComponent", "com/sun/jdi/Accessible", "com/sun/jdi/Mirror", "java/lang/Comparable"},
		"jc/JdiLocation":            {"com/sun/jdi/Location", "com/sun/jdi/Mirror", "java/lang/Comparable"},
		"jc/JdiObjectRef":           {"com/sun/jdi/ObjectReference", "com/sun/jdi/Value", "com/sun/jdi/Mirror"},
		"jc/JdiStringRef":           {"com/sun/jdi/StringReference", "com/sun/jdi/ObjectReference", "com/sun/jdi/Value", "com/sun/jdi/Mirror"},
		"jc/JdiArrayRef":            {"com/sun/jdi/ArrayReference", "com/sun/jdi/ObjectReference", "com/sun/jdi/Value", "com/sun/jdi/Mirror"},
		"jc/JdiThreadRef":           {"com/sun/jdi/ThreadReference", "com/sun/jdi/ObjectReference", "com/sun/jdi/Value", "com/sun/jdi/Mirror"},
		"jc/JdiThreadGroupRef":      {"com/sun/jdi/ThreadGroupReference", "com/sun/jdi/ObjectReference", "com/sun/jdi/Value", "com/sun/jdi/Mirror"},
		"jc/JdiClassLoaderRef":      {"com/sun/jdi/ClassLoaderReference", "com/sun/jdi/ObjectReference", "com/sun/jdi/Value", "com/sun/jdi/Mirror"},
		"jc/JdiClassObjectRef":      {"com/sun/jdi/ClassObjectReference", "com/sun/jdi/ObjectReference", "com/sun/jdi/Value", "com/sun/jdi/Mirror"},
		"jc/JdiInteger":             {"com/sun/jdi/IntegerValue", "com/sun/jdi/PrimitiveValue", "com/sun/jdi/Value", "com/sun/jdi/Mirror", "java/lang/Comparable"},
		"jc/JdiLong":                {"com/sun/jdi/LongValue", "com/sun/jdi/PrimitiveValue", "com/sun/jdi/Value", "com/sun/jdi/Mirror", "java/lang/Comparable"},
		"jc/JdiBoolean":             {"com/sun/jdi/BooleanValue", "com/sun/jdi/PrimitiveValue", "com/sun/jdi/Value", "com/sun/jdi/Mirror"},
		"jc/JdiByte":                {"com/sun/jdi/ByteValue", "com/sun/jdi/PrimitiveValue", "com/sun/jdi/Value", "com/sun/jdi/Mirror", "java/lang/Comparable"},
		"jc/JdiChar":                {"com/sun/jdi/CharValue", "com/sun/jdi/PrimitiveValue", "com/sun/jdi/Value", "com/sun/jdi/Mirror", "java/lang/Comparable"},
		"jc/JdiShort":               {"com/sun/jdi/ShortValue", "com/sun/jdi/PrimitiveValue", "com/sun/jdi/Value", "com/sun/jdi/Mirror", "java/lang/Comparable"},
		"jc/JdiFloat":               {"com/sun/jdi/FloatValue", "com/sun/jdi/PrimitiveValue", "com/sun/jdi/Value", "com/sun/jdi/Mirror", "java/lang/Comparable"},
		"jc/JdiDouble":              {"com/sun/jdi/DoubleValue", "com/sun/jdi/PrimitiveValue", "com/sun/jdi/Value", "com/sun/jdi/Mirror", "java/lang/Comparable"},
		"jc/JdiVoid":                {"com/sun/jdi/VoidValue", "com/sun/jdi/Value", "com/sun/jdi/Mirror"},
		"jc/JdiStackFrame":          {"com/sun/jdi/StackFrame", "com/sun/jdi/Locatable", "com/sun/jdi/Mirror"},
		"jc/JdiLocalVar":            {"com/sun/jdi/LocalVariable", "com/sun/jdi/Mirror", "java/lang/Comparable"},
		"jc/JdiEventQueue":          {"com/sun/jdi/event/EventQueue", "com/sun/jdi/Mirror"},
		"jc/JdiEventSet":            {"com/sun/jdi/event/EventSet", "com/sun/jdi/Mirror", "java/util/Set", "java/util/Collection", "java/lang/Iterable"},
		"jc/JdiEventIterator":       {"com/sun/jdi/event/EventIterator", "java/util/Iterator"},
		"jc/JdiEvent":               {"com/sun/jdi/event/Event", "com/sun/jdi/Mirror"},
		"jc/JdiVMStartEvent":        {"com/sun/jdi/event/VMStartEvent", "com/sun/jdi/event/Event", "com/sun/jdi/Mirror"},
		"jc/JdiVMDeathEvent":        {"com/sun/jdi/event/VMDeathEvent", "com/sun/jdi/event/Event", "com/sun/jdi/Mirror"},
		"jc/JdiClassPrepareEvent":   {"com/sun/jdi/event/ClassPrepareEvent", "com/sun/jdi/event/Event", "com/sun/jdi/Mirror"},
		"jc/JdiClassLoadEvent":      {"com/sun/jdi/event/ClassLoadEvent", "com/sun/jdi/event/Event", "com/sun/jdi/Mirror"},
		"jc/JdiClassUnloadEvent":    {"com/sun/jdi/event/ClassUnloadEvent", "com/sun/jdi/event/Event", "com/sun/jdi/Mirror"},
		"jc/JdiBreakpointEvent":     {"com/sun/jdi/event/BreakpointEvent", "com/sun/jdi/event/LocatableEvent", "com/sun/jdi/event/Event", "com/sun/jdi/Locatable", "com/sun/jdi/Mirror"},
		"jc/JdiMethodEntryEvent":    {"com/sun/jdi/event/MethodEntryEvent", "com/sun/jdi/event/LocatableEvent", "com/sun/jdi/event/Event", "com/sun/jdi/Locatable", "com/sun/jdi/Mirror"},
		"jc/JdiMethodExitEvent":     {"com/sun/jdi/event/MethodExitEvent", "com/sun/jdi/event/LocatableEvent", "com/sun/jdi/event/Event", "com/sun/jdi/Locatable", "com/sun/jdi/Mirror"},
		"jc/JdiThreadStartEvent":    {"com/sun/jdi/event/ThreadStartEvent", "com/sun/jdi/event/Event", "com/sun/jdi/Mirror"},
		"jc/JdiThreadDeathEvent":    {"com/sun/jdi/event/ThreadDeathEvent", "com/sun/jdi/event/Event", "com/sun/jdi/Mirror"},
		"jc/JdiExceptionEvent":      {"com/sun/jdi/event/ExceptionEvent", "com/sun/jdi/event/LocatableEvent", "com/sun/jdi/event/Event", "com/sun/jdi/Locatable", "com/sun/jdi/Mirror"},
		"jc/JdiStepEvent":           {"com/sun/jdi/event/StepEvent", "com/sun/jdi/event/LocatableEvent", "com/sun/jdi/event/Event", "com/sun/jdi/Locatable", "com/sun/jdi/Mirror"},
		"jc/JdiRequestManager":      {"com/sun/jdi/request/EventRequestManager", "com/sun/jdi/Mirror"},
		"jc/JdiRequest":             {"com/sun/jdi/request/EventRequest", "com/sun/jdi/Mirror"},
		"jc/JdiBreakpointRequest":   {"com/sun/jdi/request/BreakpointRequest", "com/sun/jdi/request/EventRequest", "com/sun/jdi/Locatable", "com/sun/jdi/Mirror"},
		"jc/JdiClassPrepareRequest": {"com/sun/jdi/request/ClassPrepareRequest", "com/sun/jdi/request/EventRequest", "com/sun/jdi/Mirror"},
		"jc/JdiClassUnloadRequest":  {"com/sun/jdi/request/ClassUnloadRequest", "com/sun/jdi/request/EventRequest", "com/sun/jdi/Mirror"},
		"jc/JdiMethodEntryRequest":  {"com/sun/jdi/request/MethodEntryRequest", "com/sun/jdi/request/EventRequest", "com/sun/jdi/Mirror"},
		"jc/JdiMethodExitRequest":   {"com/sun/jdi/request/MethodExitRequest", "com/sun/jdi/request/EventRequest", "com/sun/jdi/Mirror"},
		"jc/JdiThreadStartRequest":  {"com/sun/jdi/request/ThreadStartRequest", "com/sun/jdi/request/EventRequest", "com/sun/jdi/Mirror"},
		"jc/JdiThreadDeathRequest":  {"com/sun/jdi/request/ThreadDeathRequest", "com/sun/jdi/request/EventRequest", "com/sun/jdi/Mirror"},
		"jc/JdiVMDeathRequest":      {"com/sun/jdi/request/VMDeathRequest", "com/sun/jdi/request/EventRequest", "com/sun/jdi/Mirror"},
	} {
		builtinIfaces[name] = ifaces
	}

	add := func(owner, name, desc string, in *Intrinsic) {
		if in.Instance && len(in.Params) > 0 {
			in.Recv = true
		}
		if len(in.Requires) == 0 {
			in.Requires = jdiReq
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
	_ = stat

	stat("com/sun/jdi/Bootstrap", "virtualMachineManager", "()Lcom/sun/jdi/VirtualMachineManager;", "jc_jdi_bootstrap", "i64")
	mgr := "com/sun/jdi/VirtualMachineManager"
	inst(mgr, "allConnectors", "()Ljava/util/List;", "jc_jdi_vmm_allConnectors", "i64")
	inst(mgr, "launchingConnectors", "()Ljava/util/List;", "jc_jdi_vmm_launchingConnectors", "i64")
	inst(mgr, "attachingConnectors", "()Ljava/util/List;", "jc_jdi_vmm_attachingConnectors", "i64")
	inst(mgr, "listeningConnectors", "()Ljava/util/List;", "jc_jdi_vmm_listeningConnectors", "i64")
	inst(mgr, "defaultConnector", "()Lcom/sun/jdi/connect/LaunchingConnector;", "jc_jdi_vmm_defaultConnector", "i64")
	inst(mgr, "connectedVirtualMachines", "()Ljava/util/List;", "jc_jdi_vmm_connectedVMs", "i64")
	inst(mgr, "majorInterfaceVersion", "()I", "jc_jdi_vmm_major", "i32")
	inst(mgr, "minorInterfaceVersion", "()I", "jc_jdi_vmm_minor", "i32")

	connOwners := []string{"com/sun/jdi/connect/Connector", "com/sun/jdi/connect/LaunchingConnector", "com/sun/jdi/connect/AttachingConnector", "com/sun/jdi/connect/ListeningConnector"}
	for _, o := range connOwners {
		inst(o, "name", "()Ljava/lang/String;", "jc_jdi_conn_name", "i64")
		inst(o, "description", "()Ljava/lang/String;", "jc_jdi_conn_description", "i64")
		inst(o, "transport", "()Lcom/sun/jdi/connect/Transport;", "jc_jdi_conn_transport_obj", "i64")
		inst(o, "defaultArguments", "()Ljava/util/Map;", "jc_jdi_conn_defaultArguments", "i64")
	}
	inst("com/sun/jdi/connect/AttachingConnector", "attach", "(Ljava/util/Map;)Lcom/sun/jdi/VirtualMachine;", "jc_jdi_conn_attach", "i64", "i64")
	inst("com/sun/jdi/connect/LaunchingConnector", "launch", "(Ljava/util/Map;)Lcom/sun/jdi/VirtualMachine;", "jc_jdi_conn_launch", "i64", "i64")
	inst("com/sun/jdi/connect/ListeningConnector", "startListening", "(Ljava/util/Map;)Ljava/lang/String;", "jc_jdi_conn_startListening", "i64", "i64")
	inst("com/sun/jdi/connect/ListeningConnector", "accept", "(Ljava/util/Map;)Lcom/sun/jdi/VirtualMachine;", "jc_jdi_conn_accept", "i64", "i64")
	inst("com/sun/jdi/connect/ListeningConnector", "stopListening", "(Ljava/util/Map;)V", "jc_jdi_conn_stopListening", "void", "i64")
	inst("com/sun/jdi/connect/ListeningConnector", "supportsMultipleConnections", "()Z", "jc_jdi_mirror_hashCode", "i32")
	inst("com/sun/jdi/connect/Transport", "name", "()Ljava/lang/String;", "jc_jdi_transport_name", "i64")
	for _, o := range []string{"com/sun/jdi/connect/Connector$Argument", "com/sun/jdi/connect/Connector$StringArgument", "com/sun/jdi/connect/Connector$IntegerArgument", "com/sun/jdi/connect/Connector$BooleanArgument"} {
		inst(o, "name", "()Ljava/lang/String;", "jc_jdi_arg_name", "i64")
		inst(o, "label", "()Ljava/lang/String;", "jc_jdi_arg_label", "i64")
		inst(o, "description", "()Ljava/lang/String;", "jc_jdi_arg_description", "i64")
		inst(o, "value", "()Ljava/lang/String;", "jc_jdi_arg_value", "i64")
		inst(o, "setValue", "(Ljava/lang/String;)V", "jc_jdi_arg_setValue", "void", "i64")
		inst(o, "isValid", "(Ljava/lang/String;)Z", "jc_jdi_arg_isValid", "i32", "i64")
		inst(o, "mustSpecify", "()Z", "jc_jdi_arg_isRequired", "i32")
	}
	inst("com/sun/jdi/connect/Connector$IntegerArgument", "setValue", "(I)V", "jc_jdi_arg_unused_setInt", "void", "i32")
	inst("com/sun/jdi/connect/Connector$IntegerArgument", "intValue", "()I", "jc_jdi_arg_unused_zero", "i32")
	inst("com/sun/jdi/connect/Connector$IntegerArgument", "min", "()I", "jc_jdi_intarg_min", "i32")
	inst("com/sun/jdi/connect/Connector$IntegerArgument", "max", "()I", "jc_jdi_intarg_max", "i32")
	inst("com/sun/jdi/connect/Connector$BooleanArgument", "setValue", "(Z)V", "jc_jdi_arg_unused_setBool", "void", "i32")
	inst("com/sun/jdi/connect/Connector$BooleanArgument", "booleanValue", "()Z", "jc_jdi_arg_unused_bool", "i32")

	vm := "com/sun/jdi/VirtualMachine"
	for _, m := range []struct {
		n, d, s, r string
		ps         []string
	}{
		{"allClasses", "()Ljava/util/List;", "jc_jdi_vm_allClasses", "i64", nil},
		{"classesByName", "(Ljava/lang/String;)Ljava/util/List;", "jc_jdi_vm_classesByName", "i64", []string{"i64"}},
		{"allThreads", "()Ljava/util/List;", "jc_jdi_vm_allThreads", "i64", nil},
		{"topLevelThreadGroups", "()Ljava/util/List;", "jc_jdi_vm_topLevelThreadGroups", "i64", nil},
		{"eventQueue", "()Lcom/sun/jdi/event/EventQueue;", "jc_jdi_vm_eventQueue", "i64", nil},
		{"eventRequestManager", "()Lcom/sun/jdi/request/EventRequestManager;", "jc_jdi_vm_eventRequestManager", "i64", nil},
		{"description", "()Ljava/lang/String;", "jc_jdi_vm_description", "i64", nil},
		{"version", "()Ljava/lang/String;", "jc_jdi_vm_version", "i64", nil},
		{"name", "()Ljava/lang/String;", "jc_jdi_vm_name", "i64", nil},
		{"dispose", "()V", "jc_jdi_vm_dispose", "void", nil},
		{"exit", "(I)V", "jc_jdi_vm_exit", "void", []string{"i32"}},
		{"suspend", "()V", "jc_jdi_vm_suspend", "void", nil},
		{"resume", "()V", "jc_jdi_vm_resume", "void", nil},
		{"mirrorOf", "(Z)Lcom/sun/jdi/BooleanValue;", "jc_jdi_vm_mirrorOfBool", "i64", []string{"i32"}},
		{"mirrorOf", "(B)Lcom/sun/jdi/ByteValue;", "jc_jdi_vm_mirrorOfByte", "i64", []string{"i32"}},
		{"mirrorOf", "(C)Lcom/sun/jdi/CharValue;", "jc_jdi_vm_mirrorOfChar", "i64", []string{"i32"}},
		{"mirrorOf", "(S)Lcom/sun/jdi/ShortValue;", "jc_jdi_vm_mirrorOfShort", "i64", []string{"i32"}},
		{"mirrorOf", "(I)Lcom/sun/jdi/IntegerValue;", "jc_jdi_vm_mirrorOfInt", "i64", []string{"i32"}},
		{"mirrorOf", "(J)Lcom/sun/jdi/LongValue;", "jc_jdi_vm_mirrorOfLong", "i64", []string{"i64"}},
		{"mirrorOf", "(F)Lcom/sun/jdi/FloatValue;", "jc_jdi_vm_mirrorOfFloat", "i64", []string{"i64"}},
		{"mirrorOf", "(D)Lcom/sun/jdi/DoubleValue;", "jc_jdi_vm_mirrorOfDouble", "i64", []string{"i64"}},
		{"mirrorOf", "(Ljava/lang/String;)Lcom/sun/jdi/StringReference;", "jc_jdi_vm_mirrorOfString", "i64", []string{"i64"}},
		{"mirrorOfVoid", "()Lcom/sun/jdi/VoidValue;", "jc_jdi_vm_mirrorOfVoid", "i64", nil},
		{"canWatchFieldModification", "()Z", "jc_jdi_vm_canWatchFieldModification", "i32", nil},
		{"canWatchFieldAccess", "()Z", "jc_jdi_vm_canWatchFieldAccess", "i32", nil},
		{"canGetBytecodes", "()Z", "jc_jdi_vm_canGetBytecodes", "i32", nil},
		{"canGetSyntheticAttribute", "()Z", "jc_jdi_mirror_zero", "i32", nil},
		{"canGetOwnedMonitorInfo", "()Z", "jc_jdi_vm_canGetOwnedMonitorInfo", "i32", nil},
		{"canGetCurrentContendedMonitor", "()Z", "jc_jdi_vm_canGetCurrentContendedMonitor", "i32", nil},
		{"canGetMonitorInfo", "()Z", "jc_jdi_vm_canGetMonitorInfo", "i32", nil},
		{"canUseInstanceFilters", "()Z", "jc_jdi_vm_canUseInstanceFilters", "i32", nil},
		{"canRedefineClasses", "()Z", "jc_jdi_vm_canRedefineClasses", "i32", nil},
		{"canAddMethod", "()Z", "jc_jdi_mirror_zero", "i32", nil},
		{"canUnrestrictedlyRedefineClasses", "()Z", "jc_jdi_mirror_zero", "i32", nil},
		{"canPopFrames", "()Z", "jc_jdi_vm_canPopFrames", "i32", nil},
		{"canGetSourceDebugExtension", "()Z", "jc_jdi_vm_canGetSourceDebugExtension", "i32", nil},
		{"canRequestVMDeathEvent", "()Z", "jc_jdi_vm_canRequestVMDeathEvent", "i32", nil},
		{"canGetMethodReturnValues", "()Z", "jc_jdi_vm_canGetMethodReturnValues", "i32", nil},
		{"canGetInstanceInfo", "()Z", "jc_jdi_vm_canGetInstanceInfo", "i32", nil},
		{"canUseSourceNameFilters", "()Z", "jc_jdi_mirror_zero", "i32", nil},
		{"canForceEarlyReturn", "()Z", "jc_jdi_vm_canForceEarlyReturn", "i32", nil},
		{"canBeModified", "()Z", "jc_jdi_vm_canBeModified", "i32", nil},
		{"canRequestMonitorEvents", "()Z", "jc_jdi_mirror_zero", "i32", nil},
		{"canGetMonitorFrameInfo", "()Z", "jc_jdi_mirror_zero", "i32", nil},
		{"canGetClassFileVersion", "()Z", "jc_jdi_mirror_one", "i32", nil},
		{"canGetConstantPool", "()Z", "jc_jdi_vm_canGetConstantPool", "i32", nil},
		{"canGetModuleInfo", "()Z", "jc_jdi_mirror_one", "i32", nil},
		{"setDefaultStratum", "(Ljava/lang/String;)V", "jc_jdi_stub_void", "void", []string{"i64"}},
		{"getDefaultStratum", "()Ljava/lang/String;", "jc_jdi_stub_obj", "i64", nil},
		{"setDebugTraceMode", "(I)V", "jc_jdi_stub_void", "void", []string{"i32"}},
		{"process", "()Ljava/lang/Process;", "jc_jdi_stub_obj", "i64", nil},
	} {
		inst(vm, m.n, m.d, m.s, m.r, m.ps...)
	}

	// Mirror virtualMachine()/toString/equals/hashCode shared by all mirrors.
	mirrorOwners := []string{"com/sun/jdi/Mirror", vm, "com/sun/jdi/ReferenceType", "com/sun/jdi/ClassType",
		"com/sun/jdi/InterfaceType", "com/sun/jdi/ArrayType", "com/sun/jdi/Type",
		"com/sun/jdi/Method", "com/sun/jdi/Field", "com/sun/jdi/Location",
		"com/sun/jdi/ObjectReference", "com/sun/jdi/StringReference", "com/sun/jdi/ArrayReference",
		"com/sun/jdi/ThreadReference", "com/sun/jdi/ThreadGroupReference", "com/sun/jdi/ClassLoaderReference",
		"com/sun/jdi/ClassObjectReference", "com/sun/jdi/Value", "com/sun/jdi/PrimitiveValue",
		"com/sun/jdi/BooleanValue", "com/sun/jdi/ByteValue", "com/sun/jdi/CharValue", "com/sun/jdi/ShortValue",
		"com/sun/jdi/IntegerValue", "com/sun/jdi/LongValue", "com/sun/jdi/FloatValue", "com/sun/jdi/DoubleValue",
		"com/sun/jdi/VoidValue", "com/sun/jdi/StackFrame", "com/sun/jdi/LocalVariable",
		"com/sun/jdi/event/EventQueue", "com/sun/jdi/event/EventSet", "com/sun/jdi/event/EventIterator",
		"com/sun/jdi/event/Event", "com/sun/jdi/request/EventRequestManager", "com/sun/jdi/request/EventRequest"}
	for _, o := range mirrorOwners {
		inst(o, "virtualMachine", "()Lcom/sun/jdi/VirtualMachine;", "jc_jdi_mirror_virtualMachine", "i64")
		inst(o, "equals", "(Ljava/lang/Object;)Z", "jc_jdi_mirror_equals", "i32", "i64")
		inst(o, "hashCode", "()I", "jc_jdi_mirror_hashCode", "i32")
		inst(o, "toString", "()Ljava/lang/String;", "jc_jdi_mirror_toString", "i64")
	}
	for _, o := range []string{"com/sun/jdi/ReferenceType", "com/sun/jdi/ClassType", "com/sun/jdi/InterfaceType", "com/sun/jdi/ArrayType", "com/sun/jdi/Type"} {
		inst(o, "signature", "()Ljava/lang/String;", "jc_jdi_ref_signature", "i64")
		inst(o, "name", "()Ljava/lang/String;", "jc_jdi_ref_name", "i64")
	}
	refOwners := []string{"com/sun/jdi/ReferenceType", "com/sun/jdi/ClassType", "com/sun/jdi/InterfaceType", "com/sun/jdi/ArrayType"}
	for _, o := range refOwners {
		for _, m := range []struct {
			n, d, s, r string
			ps         []string
		}{
			{"classLoader", "()Lcom/sun/jdi/ClassLoaderReference;", "jc_jdi_ref_classLoader", "i64", nil},
			{"classObject", "()Lcom/sun/jdi/ClassObjectReference;", "jc_jdi_ref_classObject", "i64", nil},
			{"modifiers", "()I", "jc_jdi_ref_modifiers", "i32", nil},
			{"isPrepared", "()Z", "jc_jdi_ref_isPrepared", "i32", nil},
			{"isVerified", "()Z", "jc_jdi_ref_isVerified", "i32", nil},
			{"isInitialized", "()Z", "jc_jdi_ref_isInitialized", "i32", nil},
			{"sourceName", "()Ljava/lang/String;", "jc_jdi_ref_sourceName", "i64", nil},
			{"sourceNames", "(Ljava/lang/String;)Ljava/util/List;", "jc_jdi_ref_sourceNames", "i64", []string{"i64"}},
			{"fields", "()Ljava/util/List;", "jc_jdi_ref_fields", "i64", nil},
			{"visibleFields", "()Ljava/util/List;", "jc_jdi_ref_fields", "i64", nil},
			{"allFields", "()Ljava/util/List;", "jc_jdi_ref_allFields", "i64", nil},
			{"fieldByName", "(Ljava/lang/String;)Lcom/sun/jdi/Field;", "jc_jdi_ref_fieldByName", "i64", []string{"i64"}},
			{"methods", "()Ljava/util/List;", "jc_jdi_ref_methods", "i64", nil},
			{"visibleMethods", "()Ljava/util/List;", "jc_jdi_ref_methods", "i64", nil},
			{"allMethods", "()Ljava/util/List;", "jc_jdi_ref_allMethods", "i64", nil},
			{"methodsByName", "(Ljava/lang/String;)Ljava/util/List;", "jc_jdi_ref_methodsByName", "i64", []string{"i64"}},
			{"methodsByName", "(Ljava/lang/String;Ljava/lang/String;)Ljava/util/List;", "jc_jdi_ref_methodsByNameSig", "i64", []string{"i64", "i64"}},
			{"allLineLocations", "()Ljava/util/List;", "jc_jdi_ref_allLineLocations", "i64", nil},
			{"allLineLocations", "(Ljava/lang/String;Ljava/lang/String;)Ljava/util/List;", "jc_jdi_ref_allLineLocations", "i64", []string{"i64", "i64"}},
			{"locationsOfLine", "(I)Ljava/util/List;", "jc_jdi_ref_locationsOfLine", "i64", []string{"i32"}},
			{"locationsOfLine", "(Ljava/lang/String;Ljava/lang/String;I)Ljava/util/List;", "jc_jdi_ref_locationsOfLine_stratum", "i64", []string{"i64", "i64", "i32"}},
			{"isStatic", "()Z", "jc_jdi_mirror_zero", "i32", nil},
			{"isAbstract", "()Z", "jc_jdi_ref_mod_isAbstract", "i32", nil},
			{"isFinal", "()Z", "jc_jdi_ref_mod_isFinal", "i32", nil},
			{"failedToInitialize", "()Z", "jc_jdi_mirror_zero", "i32", nil},
			{"nestedTypes", "()Ljava/util/List;", "jc_jdi_stub_list", "i64", nil},
			{"availableStrata", "()Ljava/util/List;", "jc_jdi_stub_list", "i64", nil},
			{"defaultStratum", "()Ljava/lang/String;", "jc_jdi_stub_str", "i64", nil},
			{"genericSignature", "()Ljava/lang/String;", "jc_jdi_stub_obj", "i64", nil},
			{"sourceDebugExtension", "()Ljava/lang/String;", "jc_jdi_stub_obj", "i64", nil},
			{"instances", "(J)Ljava/util/List;", "jc_jdi_ref_instances", "i64", []string{"i64"}},
			{"compareTo", "(Ljava/lang/Object;)I", "jc_jdi_mirror_compareTo", "i32", []string{"i64"}},
			{"majorVersion", "()I", "jc_jdi_mirror_zero", "i32", nil},
			{"minorVersion", "()I", "jc_jdi_mirror_zero", "i32", nil},
			{"constantPoolCount", "()I", "jc_jdi_mirror_zero", "i32", nil},
			{"constantPool", "()[B", "jc_jdi_ref_constantPool", "i64", nil},
		} {
			inst(o, m.n, m.d, m.s, m.r, m.ps...)
		}
	}
	inst("com/sun/jdi/ReferenceType", "fieldByName", "(Ljava/lang/String;Ljava/lang/String;)Lcom/sun/jdi/Field;", "jc_jdi_ref_fieldByNameSig", "i64", "i64", "i64")
	inst("com/sun/jdi/ReferenceType", "getValue", "(Lcom/sun/jdi/Field;)Lcom/sun/jdi/Value;", "jc_jdi_obj_getValue", "i64", "i64")
	inst("com/sun/jdi/ReferenceType", "getValues", "(Ljava/util/List;)Ljava/util/Map;", "jc_jdi_obj_getValues", "i64", "i64")
	inst("com/sun/jdi/ClassType", "superclass", "()Lcom/sun/jdi/ClassType;", "jc_jdi_class_superclass", "i64")
	inst("com/sun/jdi/ClassType", "interfaces", "()Ljava/util/List;", "jc_jdi_ref_interfaces", "i64")
	inst("com/sun/jdi/ClassType", "allInterfaces", "()Ljava/util/List;", "jc_jdi_ref_interfaces", "i64")
	inst("com/sun/jdi/ClassType", "isEnum", "()Z", "jc_jdi_ref_isEnum", "i32")
	inst("com/sun/jdi/ClassType", "setValue", "(Lcom/sun/jdi/Field;Lcom/sun/jdi/Value;)V", "jc_jdi_obj_setValue", "void", "i64", "i64")
	inst("com/sun/jdi/InterfaceType", "superinterfaces", "()Ljava/util/List;", "jc_jdi_ref_interfaces", "i64")
	inst("com/sun/jdi/ArrayType", "componentSignature", "()Ljava/lang/String;", "jc_jdi_array_component_sig", "i64")
	inst("com/sun/jdi/ArrayType", "componentTypeName", "()Ljava/lang/String;", "jc_jdi_array_component_name", "i64")
	inst("com/sun/jdi/PrimitiveType", "name", "()Ljava/lang/String;", "jc_jdi_prim_name", "i64")
	inst("com/sun/jdi/PrimitiveType", "signature", "()Ljava/lang/String;", "jc_jdi_prim_name", "i64")
	for _, o := range []string{"com/sun/jdi/Type", "com/sun/jdi/PrimitiveType", "com/sun/jdi/BooleanType", "com/sun/jdi/ByteType",
		"com/sun/jdi/CharType", "com/sun/jdi/ShortType", "com/sun/jdi/IntegerType", "com/sun/jdi/LongType",
		"com/sun/jdi/FloatType", "com/sun/jdi/DoubleType", "com/sun/jdi/VoidType"} {
		inst(o, "name", "()Ljava/lang/String;", "jc_jdi_ref_name", "i64")
		inst(o, "signature", "()Ljava/lang/String;", "jc_jdi_ref_signature", "i64")
	}

	methodOwners := []string{"com/sun/jdi/Method", "com/sun/jdi/TypeComponent"}
	for _, o := range methodOwners {
		inst(o, "name", "()Ljava/lang/String;", "jc_jdi_method_name", "i64")
		inst(o, "signature", "()Ljava/lang/String;", "jc_jdi_method_signature", "i64")
		inst(o, "declaringType", "()Lcom/sun/jdi/ReferenceType;", "jc_jdi_member_declaringType", "i64")
		inst(o, "isStatic", "()Z", "jc_jdi_method_isStatic", "i32")
		inst(o, "isFinal", "()Z", "jc_jdi_method_isFinal", "i32")
		inst(o, "isSynthetic", "()Z", "jc_jdi_method_isSynthetic", "i32")
		inst(o, "genericSignature", "()Ljava/lang/String;", "jc_jdi_stub_obj", "i64")
		inst(o, "modifiers", "()I", "jc_jdi_method_modifiers", "i32")
		inst(o, "isPublic", "()Z", "jc_jdi_method_isPublic", "i32")
		inst(o, "isPrivate", "()Z", "jc_jdi_method_isPrivate", "i32")
		inst(o, "isProtected", "()Z", "jc_jdi_method_isProtected", "i32")
		inst(o, "isPackagePrivate", "()Z", "jc_jdi_method_isPackagePrivate", "i32")
	}
	for _, m := range []struct {
		n, d, s, r string
		ps         []string
	}{
		{"location", "()Lcom/sun/jdi/Location;", "jc_jdi_method_location", "i64", nil},
		{"locationsOfLine", "(I)Ljava/util/List;", "jc_jdi_method_locationsOfLine", "i64", []string{"i32"}},
		{"locationsOfLine", "(Ljava/lang/String;Ljava/lang/String;I)Ljava/util/List;", "jc_jdi_method_locationsOfLine_stratum", "i64", []string{"i64", "i64", "i32"}},
		{"allLineLocations", "()Ljava/util/List;", "jc_jdi_method_lineTable", "i64", nil},
		{"allLineLocations", "(Ljava/lang/String;Ljava/lang/String;)Ljava/util/List;", "jc_jdi_method_lineTable", "i64", []string{"i64", "i64"}},
		{"returnTypeName", "()Ljava/lang/String;", "jc_jdi_method_returnTypeName", "i64", nil},
		{"returnType", "()Lcom/sun/jdi/Type;", "jc_jdi_method_returnType", "i64", nil},
		{"argumentTypeNames", "()Ljava/util/List;", "jc_jdi_method_argumentTypeNames", "i64", nil},
		{"argumentTypes", "()Ljava/util/List;", "jc_jdi_method_argumentTypes", "i64", nil},
		{"isAbstract", "()Z", "jc_jdi_method_isAbstract", "i32", nil},
		{"isDefault", "()Z", "jc_jdi_method_isDefault", "i32", nil},
		{"isSynchronized", "()Z", "jc_jdi_method_isSynchronized", "i32", nil},
		{"isNative", "()Z", "jc_jdi_method_isNative", "i32", nil},
		{"isVarArgs", "()Z", "jc_jdi_method_isVarArgs", "i32", nil},
		{"isBridge", "()Z", "jc_jdi_method_isBridge", "i32", nil},
		{"isConstructor", "()Z", "jc_jdi_method_isConstructor", "i32", nil},
		{"isStaticInitializer", "()Z", "jc_jdi_method_is_clinit", "i32", nil},
		{"isObsolete", "()Z", "jc_jdi_method_isObsolete", "i32", nil},
		{"variables", "()Ljava/util/List;", "jc_jdi_method_variables", "i64", nil},
		{"variablesByName", "(Ljava/lang/String;)Ljava/util/List;", "jc_jdi_method_variablesByName", "i64", []string{"i64"}},
		{"arguments", "()Ljava/util/List;", "jc_jdi_method_arguments", "i64", nil},
		{"bytecodes", "()[B", "jc_jdi_method_bytecodes", "i64", nil},
		{"locationOfCodeIndex", "(J)Lcom/sun/jdi/Location;", "jc_jdi_method_locationOfCodeIndex", "i64", []string{"i64"}},
		{"compareTo", "(Ljava/lang/Object;)I", "jc_jdi_mirror_compareTo", "i32", []string{"i64"}},
		{"compareTo", "(Lcom/sun/jdi/Method;)I", "jc_jdi_mirror_compareTo", "i32", []string{"i64"}},
	} {
		inst("com/sun/jdi/Method", m.n, m.d, m.s, m.r, m.ps...)
	}
	fieldOwners := []string{"com/sun/jdi/Field", "com/sun/jdi/TypeComponent"}
	for _, o := range fieldOwners {
		inst(o, "name", "()Ljava/lang/String;", "jc_jdi_field_name", "i64")
		inst(o, "signature", "()Ljava/lang/String;", "jc_jdi_field_signature", "i64")
		inst(o, "declaringType", "()Lcom/sun/jdi/ReferenceType;", "jc_jdi_member_declaringType", "i64")
		inst(o, "modifiers", "()I", "jc_jdi_field_modifiers", "i32")
		inst(o, "isStatic", "()Z", "jc_jdi_field_isStatic", "i32")
		inst(o, "isFinal", "()Z", "jc_jdi_field_isFinal", "i32")
		inst(o, "isSynthetic", "()Z", "jc_jdi_field_isSynthetic", "i32")
		inst(o, "isPublic", "()Z", "jc_jdi_field_isPublic", "i32")
		inst(o, "isPrivate", "()Z", "jc_jdi_field_isPrivate", "i32")
		inst(o, "isProtected", "()Z", "jc_jdi_field_isProtected", "i32")
		inst(o, "isPackagePrivate", "()Z", "jc_jdi_field_isPackagePrivate", "i32")
		inst(o, "genericSignature", "()Ljava/lang/String;", "jc_jdi_stub_obj", "i64")
	}
	for _, m := range []struct {
		n, d, s, r string
		ps         []string
	}{
		{"typeName", "()Ljava/lang/String;", "jc_jdi_field_typeName", "i64", nil},
		{"type", "()Lcom/sun/jdi/Type;", "jc_jdi_field_type", "i64", nil},
		{"isTransient", "()Z", "jc_jdi_field_isTransient", "i32", nil},
		{"isVolatile", "()Z", "jc_jdi_field_isVolatile", "i32", nil},
		{"isEnumConstant", "()Z", "jc_jdi_field_isEnumConstant", "i32", nil},
		{"compareTo", "(Ljava/lang/Object;)I", "jc_jdi_mirror_compareTo", "i32", []string{"i64"}},
		{"compareTo", "(Lcom/sun/jdi/Field;)I", "jc_jdi_mirror_compareTo", "i32", []string{"i64"}},
	} {
		inst("com/sun/jdi/Field", m.n, m.d, m.s, m.r, m.ps...)
	}
	locOwners := []string{"com/sun/jdi/Location"}
	for _, o := range locOwners {
		for _, m := range []struct {
			n, d, s, r string
			ps         []string
		}{
			{"declaringType", "()Lcom/sun/jdi/ReferenceType;", "jc_jdi_location_declaringType", "i64", nil},
			{"method", "()Lcom/sun/jdi/Method;", "jc_jdi_location_method", "i64", nil},
			{"codeIndex", "()J", "jc_jdi_location_codeIndex", "i64", nil},
			{"sourceName", "()Ljava/lang/String;", "jc_jdi_location_sourceName", "i64", nil},
			{"sourceName", "(Ljava/lang/String;)Ljava/lang/String;", "jc_jdi_location_sourceName", "i64", []string{"i64"}},
			{"lineNumber", "()I", "jc_jdi_location_lineNumber", "i32", nil},
			{"lineNumber", "(Ljava/lang/String;)I", "jc_jdi_location_lineNumber2", "i32", []string{"i64"}},
			{"compareTo", "(Ljava/lang/Object;)I", "jc_jdi_mirror_compareTo", "i32", []string{"i64"}},
			{"compareTo", "(Lcom/sun/jdi/Location;)I", "jc_jdi_mirror_compareTo", "i32", []string{"i64"}},
		} {
			inst(o, m.n, m.d, m.s, m.r, m.ps...)
		}
	}

	// Values and primitive values.
	for _, o := range []string{"java/lang/Number"} {
		_ = o
	}
	primOwners := []string{"com/sun/jdi/PrimitiveValue"}
	for _, o := range primOwners {
		for _, m := range []struct{ n, d, s, r string }{
			{"booleanValue", "()Z", "jc_jdi_value_bool", "i32"},
			{"byteValue", "()B", "jc_jdi_value_int", "i32"},
			{"charValue", "()C", "jc_jdi_value_int", "i32"},
			{"shortValue", "()S", "jc_jdi_value_int", "i32"},
			{"intValue", "()I", "jc_jdi_value_int", "i32"},
			{"longValue", "()J", "jc_jdi_value_long", "i64"},
			{"floatValue", "()F", "jc_jdi_value_long", "i64"},
			{"doubleValue", "()D", "jc_jdi_value_long", "i64"},
		} {
			inst(o, m.n, m.d, m.s, m.r)
		}
	}
	for _, o := range []string{"com/sun/jdi/BooleanValue", "com/sun/jdi/ByteValue", "com/sun/jdi/CharValue",
		"com/sun/jdi/ShortValue", "com/sun/jdi/IntegerValue", "com/sun/jdi/LongValue", "com/sun/jdi/FloatValue",
		"com/sun/jdi/DoubleValue"} {
		inst(o, "value", "()Z", "jc_jdi_value_bool", "i32")
		inst(o, "value", "()B", "jc_jdi_value_int", "i32")
		inst(o, "value", "()C", "jc_jdi_value_int", "i32")
		inst(o, "value", "()S", "jc_jdi_value_int", "i32")
		inst(o, "value", "()I", "jc_jdi_value_int", "i32")
		inst(o, "value", "()J", "jc_jdi_value_long", "i64")
		inst(o, "value", "()F", "jc_jdi_value_long", "i64")
		inst(o, "value", "()D", "jc_jdi_value_long", "i64")
		inst(o, "compareTo", "(Ljava/lang/Object;)I", "jc_jdi_mirror_compareTo", "i32", "i64")
	}
	inst("com/sun/jdi/Value", "type", "()Lcom/sun/jdi/Type;", "jc_jdi_stub_obj", "i64")
	for _, o := range []string{"com/sun/jdi/ObjectReference", "com/sun/jdi/StringReference", "com/sun/jdi/ArrayReference",
		"com/sun/jdi/ThreadReference", "com/sun/jdi/ThreadGroupReference", "com/sun/jdi/ClassLoaderReference",
		"com/sun/jdi/ClassObjectReference"} {
		inst(o, "referenceType", "()Lcom/sun/jdi/ReferenceType;", "jc_jdi_obj_referenceType", "i64")
		inst(o, "getValue", "(Lcom/sun/jdi/Field;)Lcom/sun/jdi/Value;", "jc_jdi_obj_getValue", "i64", "i64")
		inst(o, "getValues", "(Ljava/util/List;)Ljava/util/Map;", "jc_jdi_obj_getValues", "i64", "i64")
		inst(o, "setValue", "(Lcom/sun/jdi/Field;Lcom/sun/jdi/Value;)V", "jc_jdi_obj_setValue", "void", "i64", "i64")
		inst(o, "isCollected", "()Z", "jc_jdi_obj_isCollected", "i32")
		inst(o, "uniqueID", "()J", "jc_jdi_obj_uniqueID", "i64")
		inst(o, "disableCollection", "()V", "jc_jdi_stub_void", "void")
		inst(o, "enableCollection", "()V", "jc_jdi_stub_void", "void")
		inst(o, "waitingThreads", "()Ljava/util/List;", "jc_jdi_stub_list", "i64")
		inst(o, "owningThread", "()Lcom/sun/jdi/ThreadReference;", "jc_jdi_stub_obj", "i64")
		inst(o, "entryCount", "()I", "jc_jdi_mirror_zero", "i32")
		inst(o, "referringObjects", "(J)Ljava/util/List;", "jc_jdi_stub_list", "i64", "i64")
	}
	inst("com/sun/jdi/ClassObjectReference", "reflectedType", "()Lcom/sun/jdi/ReferenceType;", "jc_jdi_classobject_reflectedType", "i64")
	inst("com/sun/jdi/ClassLoaderReference", "visibleClasses", "()Ljava/util/List;", "jc_jdi_classloader_visibleClasses", "i64")
	inst("com/sun/jdi/ArrayType", "newInstance", "(I)Lcom/sun/jdi/ArrayReference;", "jc_jdi_arraytype_newInstance", "i64", "i32")
	inst("com/sun/jdi/StringReference", "value", "()Ljava/lang/String;", "jc_jdi_string_value", "i64")
	for _, o := range []string{"com/sun/jdi/ArrayReference"} {
		inst(o, "length", "()I", "jc_jdi_array_length", "i32")
		inst(o, "getValue", "(I)Lcom/sun/jdi/Value;", "jc_jdi_array_getValue", "i64", "i32")
		inst(o, "getValues", "()Ljava/util/List;", "jc_jdi_array_getValues", "i64")
		inst(o, "getValues", "(II)Ljava/util/List;", "jc_jdi_array_getValuesRange", "i64", "i32", "i32")
		inst(o, "setValue", "(ILcom/sun/jdi/Value;)V", "jc_jdi_array_setValue", "void", "i32", "i64")
		inst(o, "setValues", "(Ljava/util/List;)V", "jc_jdi_array_setValuesAll", "void", "i64")
		inst(o, "setValues", "(ILjava/util/List;II)V", "jc_jdi_array_setValuesRange", "void", "i32", "i64", "i32", "i32")
	}
	for _, o := range []string{"com/sun/jdi/ThreadReference"} {
		for _, m := range []struct {
			n, d, s, r string
			ps         []string
		}{
			{"name", "()Ljava/lang/String;", "jc_jdi_thread_name", "i64", nil},
			{"suspend", "()V", "jc_jdi_thread_suspend", "void", nil},
			{"resume", "()V", "jc_jdi_thread_resume", "void", nil},
			{"interrupt", "()V", "jc_jdi_thread_interrupt", "void", nil},
			{"status", "()I", "jc_jdi_thread_status", "i32", nil},
			{"isSuspended", "()Z", "jc_jdi_thread_isSuspended", "i32", nil},
			{"isAtBreakpoint", "()Z", "jc_jdi_thread_isAtBreakpoint", "i32", nil},
			{"threadGroup", "()Lcom/sun/jdi/ThreadGroupReference;", "jc_jdi_thread_threadGroup", "i64", nil},
			{"frameCount", "()I", "jc_jdi_thread_frameCount", "i32", nil},
			{"frames", "()Ljava/util/List;", "jc_jdi_thread_frames", "i64", nil},
			{"frame", "(I)Lcom/sun/jdi/StackFrame;", "jc_jdi_thread_frame", "i64", []string{"i32"}},
			{"frames", "(II)Ljava/util/List;", "jc_jdi_thread_framesRange", "i64", []string{"i32", "i32"}},
			{"isVirtual", "()Z", "jc_jdi_thread_isVirtual", "i32", nil},
			{"suspendCount", "()I", "jc_jdi_thread_suspendCount", "i32", nil},
			{"stop", "(Lcom/sun/jdi/ObjectReference;)V", "jc_jdi_thread_stop", "void", []string{"i64"}},
			{"ownedMonitors", "()Ljava/util/List;", "jc_jdi_thread_ownedMonitors", "i64", nil},
			{"ownedMonitorsAndFrames", "()Ljava/util/List;", "jc_jdi_thread_ownedMonitorsAndFrames", "i64", nil},
			{"currentContendedMonitor", "()Lcom/sun/jdi/ObjectReference;", "jc_jdi_thread_currentContendedMonitor", "i64", nil},
			{"popFrames", "(Lcom/sun/jdi/StackFrame;)V", "jc_jdi_thread_popFrames", "void", []string{"i64"}},
			{"forceEarlyReturn", "(Lcom/sun/jdi/Value;)V", "jc_jdi_thread_forceEarlyReturn", "void", []string{"i64"}},
		} {
			inst(o, m.n, m.d, m.s, m.r, m.ps...)
		}
	}
	for _, o := range []string{"com/sun/jdi/ThreadGroupReference"} {
		inst(o, "name", "()Ljava/lang/String;", "jc_jdi_tgroup_name", "i64")
		inst(o, "parent", "()Lcom/sun/jdi/ThreadGroupReference;", "jc_jdi_tgroup_parent", "i64")
		inst(o, "threads", "()Ljava/util/List;", "jc_jdi_stub_list", "i64")
		inst(o, "threadGroups", "()Ljava/util/List;", "jc_jdi_stub_list", "i64")
		inst(o, "suspend", "()V", "jc_jdi_stub_void", "void")
		inst(o, "resume", "()V", "jc_jdi_stub_void", "void")
	}
	for _, o := range []string{"com/sun/jdi/StackFrame"} {
		for _, m := range []struct {
			n, d, s, r string
			ps         []string
		}{
			{"location", "()Lcom/sun/jdi/Location;", "jc_jdi_frame_location", "i64", nil},
			{"thread", "()Lcom/sun/jdi/ThreadReference;", "jc_jdi_frame_thread", "i64", nil},
			{"thisObject", "()Lcom/sun/jdi/ObjectReference;", "jc_jdi_frame_thisObject", "i64", nil},
			{"visibleVariables", "()Ljava/util/List;", "jc_jdi_frame_visibleVariables", "i64", nil},
			{"visibleVariableByName", "(Ljava/lang/String;)Lcom/sun/jdi/LocalVariable;", "jc_jdi_frame_visibleVariableByName", "i64", []string{"i64"}},
			{"getValue", "(Lcom/sun/jdi/LocalVariable;)Lcom/sun/jdi/Value;", "jc_jdi_frame_getValue", "i64", []string{"i64"}},
			{"getValues", "(Ljava/util/List;)Ljava/util/Map;", "jc_jdi_frame_getValues", "i64", []string{"i64"}},
			{"setValue", "(Lcom/sun/jdi/LocalVariable;Lcom/sun/jdi/Value;)V", "jc_jdi_frame_setValue", "void", []string{"i64", "i64"}},
			{"getArgumentValues", "()Ljava/util/List;", "jc_jdi_frame_getArgumentValues", "i64", nil},
		} {
			inst(o, m.n, m.d, m.s, m.r, m.ps...)
		}
	}
	for _, o := range []string{"com/sun/jdi/LocalVariable"} {
		for _, m := range []struct {
			n, d, s, r string
			ps         []string
		}{
			{"name", "()Ljava/lang/String;", "jc_jdi_local_name", "i64", nil},
			{"signature", "()Ljava/lang/String;", "jc_jdi_local_signature", "i64", nil},
			{"typeName", "()Ljava/lang/String;", "jc_jdi_local_typeName", "i64", nil},
			{"type", "()Lcom/sun/jdi/Type;", "jc_jdi_stub_obj", "i64", nil},
			{"genericSignature", "()Ljava/lang/String;", "jc_jdi_stub_obj", "i64", nil},
			{"isArgument", "()Z", "jc_jdi_local_isArgument", "i32", nil},
			{"isVisible", "(Lcom/sun/jdi/StackFrame;)Z", "jc_jdi_local_isVisible", "i32", []string{"i64"}},
			{"compareTo", "(Ljava/lang/Object;)I", "jc_jdi_mirror_compareTo", "i32", []string{"i64"}},
			{"compareTo", "(Lcom/sun/jdi/LocalVariable;)I", "jc_jdi_mirror_compareTo", "i32", []string{"i64"}},
		} {
			inst(o, m.n, m.d, m.s, m.r, m.ps...)
		}
	}

	// Event API.
	inst("com/sun/jdi/event/EventQueue", "remove", "()Lcom/sun/jdi/event/EventSet;", "jc_jdi_eventqueue_remove", "i64")
	inst("com/sun/jdi/event/EventQueue", "remove", "(J)Lcom/sun/jdi/event/EventSet;", "jc_jdi_eventqueue_remove_timeout", "i64", "i64")
	inst("com/sun/jdi/event/EventSet", "suspendPolicy", "()I", "jc_jdi_eventset_suspendPolicy", "i32")
	inst("com/sun/jdi/event/EventSet", "eventIterator", "()Lcom/sun/jdi/event/EventIterator;", "jc_jdi_eventset_eventIterator", "i64")
	inst("com/sun/jdi/event/EventSet", "resume", "()V", "jc_jdi_eventset_resume", "void")
	inst("com/sun/jdi/event/EventIterator", "nextEvent", "()Lcom/sun/jdi/event/Event;", "jc_jdi_eventiter_next", "i64")
	inst("com/sun/jdi/event/EventIterator", "hasNext", "()Z", "jc_jdi_eventiter_hasNext", "i32")
	inst("com/sun/jdi/event/EventIterator", "next", "()Ljava/lang/Object;", "jc_jdi_eventiter_next", "i64")
	inst("com/sun/jdi/event/EventIterator", "next", "()Lcom/sun/jdi/event/Event;", "jc_jdi_eventiter_next", "i64")
	inst("com/sun/jdi/event/EventSet", "size", "()I", "jc_jdi_eventset_size", "i32")
	inst("com/sun/jdi/event/EventSet", "iterator", "()Ljava/util/Iterator;", "jc_jdi_eventset_eventIterator", "i64")
	inst("com/sun/jdi/event/EventSet", "isEmpty", "()Z", "jc_jdi_eventset_isEmpty", "i32")
	inst("com/sun/jdi/event/EventSet", "contains", "(Ljava/lang/Object;)Z", "jc_jdi_eventset_contains", "i32", "i64")
	inst("com/sun/jdi/event/Event", "request", "()Lcom/sun/jdi/request/EventRequest;", "jc_jdi_event_request", "i64")
	for _, o := range []string{"com/sun/jdi/event/Event", "com/sun/jdi/event/LocatableEvent", "com/sun/jdi/event/VMStartEvent",
		"com/sun/jdi/event/ClassPrepareEvent", "com/sun/jdi/event/BreakpointEvent", "com/sun/jdi/event/MethodEntryEvent",
		"com/sun/jdi/event/MethodExitEvent", "com/sun/jdi/event/ThreadStartEvent", "com/sun/jdi/event/ThreadDeathEvent",
		"com/sun/jdi/event/ExceptionEvent", "com/sun/jdi/event/StepEvent", "com/sun/jdi/event/WatchpointEvent"} {
		inst(o, "thread", "()Lcom/sun/jdi/ThreadReference;", "jc_jdi_event_thread", "i64")
	}
	inst("com/sun/jdi/event/ClassPrepareEvent", "referenceType", "()Lcom/sun/jdi/ReferenceType;", "jc_jdi_event_referenceType", "i64")
	inst("com/sun/jdi/event/ClassLoadEvent", "referenceType", "()Lcom/sun/jdi/ReferenceType;", "jc_jdi_event_referenceType", "i64")
	for _, o := range []string{"com/sun/jdi/event/LocatableEvent", "com/sun/jdi/event/BreakpointEvent", "com/sun/jdi/event/MethodEntryEvent",
		"com/sun/jdi/event/MethodExitEvent", "com/sun/jdi/event/ExceptionEvent", "com/sun/jdi/event/StepEvent", "com/sun/jdi/event/WatchpointEvent"} {
		inst(o, "location", "()Lcom/sun/jdi/Location;", "jc_jdi_event_location", "i64")
	}
	inst("com/sun/jdi/event/MethodEntryEvent", "method", "()Lcom/sun/jdi/Method;", "jc_jdi_event_method", "i64")
	inst("com/sun/jdi/event/MethodExitEvent", "method", "()Lcom/sun/jdi/Method;", "jc_jdi_event_method", "i64")
	inst("com/sun/jdi/event/MethodExitEvent", "returnValue", "()Lcom/sun/jdi/Value;", "jc_jdi_stub_obj", "i64")
	inst("com/sun/jdi/event/ExceptionEvent", "exception", "()Lcom/sun/jdi/ObjectReference;", "jc_jdi_stub_obj", "i64")
	inst("com/sun/jdi/event/ExceptionEvent", "catchLocation", "()Lcom/sun/jdi/Location;", "jc_jdi_stub_obj", "i64")
	inst("com/sun/jdi/event/ClassUnloadEvent", "className", "()Ljava/lang/String;", "jc_jdi_classunload_name", "i64")
	inst("com/sun/jdi/event/ClassUnloadEvent", "classSignature", "()Ljava/lang/String;", "jc_jdi_classunload_sig", "i64")
	inst("com/sun/jdi/event/WatchpointEvent", "field", "()Lcom/sun/jdi/Field;", "jc_jdi_stub_obj", "i64")
	inst("com/sun/jdi/event/WatchpointEvent", "object", "()Lcom/sun/jdi/ObjectReference;", "jc_jdi_stub_obj", "i64")
	inst("com/sun/jdi/event/WatchpointEvent", "valueCurrent", "()Lcom/sun/jdi/Value;", "jc_jdi_stub_obj", "i64")
	inst("com/sun/jdi/event/ModificationWatchpointEvent", "valueToBe", "()Lcom/sun/jdi/Value;", "jc_jdi_stub_obj", "i64")

	// Event requests.
	rm := "com/sun/jdi/request/EventRequestManager"
	inst(rm, "createBreakpointRequest", "(Lcom/sun/jdi/Location;)Lcom/sun/jdi/request/BreakpointRequest;", "jc_jdi_reqmgr_createBreakpoint", "i64", "i64")
	inst(rm, "createClassPrepareRequest", "()Lcom/sun/jdi/request/ClassPrepareRequest;", "jc_jdi_reqmgr_createClassPrepare", "i64")
	inst(rm, "createClassUnloadRequest", "()Lcom/sun/jdi/request/ClassUnloadRequest;", "jc_jdi_reqmgr_createClassUnload", "i64")
	inst(rm, "createMethodEntryRequest", "()Lcom/sun/jdi/request/MethodEntryRequest;", "jc_jdi_reqmgr_createMethodEntry", "i64")
	inst(rm, "createMethodExitRequest", "()Lcom/sun/jdi/request/MethodExitRequest;", "jc_jdi_reqmgr_createMethodExit", "i64")
	inst(rm, "createThreadStartRequest", "()Lcom/sun/jdi/request/ThreadStartRequest;", "jc_jdi_reqmgr_createThreadStart", "i64")
	inst(rm, "createThreadDeathRequest", "()Lcom/sun/jdi/request/ThreadDeathRequest;", "jc_jdi_reqmgr_createThreadDeath", "i64")
	inst(rm, "createVMDeathRequest", "()Lcom/sun/jdi/request/VMDeathRequest;", "jc_jdi_reqmgr_createVMDeath", "i64")
	inst(rm, "deleteEventRequest", "(Lcom/sun/jdi/request/EventRequest;)V", "jc_jdi_reqmgr_deleteEventRequest", "void", "i64")
	inst(rm, "deleteEventRequests", "(Ljava/util/List;)V", "jc_jdi_reqmgr_deleteEventRequests", "void", "i64")
	inst(rm, "deleteAllBreakpoints", "()V", "jc_jdi_reqmgr_deleteAllBreakpoints", "void")
	for _, m := range []struct{ n, r, s string }{
		{"breakpointRequests", "BreakpointRequest", "jc_jdi_reqmgr_breakpointRequests"},
		{"classPrepareRequests", "ClassPrepareRequest", "jc_jdi_reqmgr_classPrepareRequests"},
		{"classUnloadRequests", "ClassUnloadRequest", "jc_jdi_reqmgr_classUnloadRequests"},
		{"methodEntryRequests", "MethodEntryRequest", "jc_jdi_reqmgr_methodEntryRequests"},
		{"methodExitRequests", "MethodExitRequest", "jc_jdi_reqmgr_methodExitRequests"},
		{"threadStartRequests", "ThreadStartRequest", "jc_jdi_reqmgr_threadStartRequests"},
		{"threadDeathRequests", "ThreadDeathRequest", "jc_jdi_reqmgr_threadDeathRequests"},
		{"vmDeathRequests", "VMDeathRequest", "jc_jdi_reqmgr_vmDeathRequests"},
		{"stepRequests", "StepRequest", "jc_jdi_reqmgr_stepRequests"},
		{"exceptionRequests", "ExceptionRequest", "jc_jdi_reqmgr_exceptionRequests"},
	} {
		inst(rm, m.n, "()Ljava/util/List;", m.s, "i64")
	}
	reqOwners := []string{"com/sun/jdi/request/EventRequest", "com/sun/jdi/request/BreakpointRequest",
		"com/sun/jdi/request/ClassPrepareRequest", "com/sun/jdi/request/ClassUnloadRequest",
		"com/sun/jdi/request/MethodEntryRequest", "com/sun/jdi/request/MethodExitRequest",
		"com/sun/jdi/request/ThreadStartRequest", "com/sun/jdi/request/ThreadDeathRequest",
		"com/sun/jdi/request/VMDeathRequest"}
	for _, o := range reqOwners {
		inst(o, "enable", "()V", "jc_jdi_req_enable", "void")
		inst(o, "disable", "()V", "jc_jdi_req_disable", "void")
		inst(o, "setEnabled", "(Z)V", "jc_jdi_req_setEnabled", "void", "i32")
		inst(o, "isEnabled", "()Z", "jc_jdi_req_isEnabled", "i32")
		inst(o, "setSuspendPolicy", "(I)V", "jc_jdi_req_setSuspendPolicy", "void", "i32")
		inst(o, "suspendPolicy", "()I", "jc_jdi_req_suspendPolicy", "i32")
		inst(o, "addCountFilter", "(I)V", "jc_jdi_req_addCountFilter", "void", "i32")
		inst(o, "putProperty", "(Ljava/lang/Object;Ljava/lang/Object;)V", "jc_jdi_req_putProperty", "void", "i64", "i64")
		inst(o, "getProperty", "(Ljava/lang/Object;)Ljava/lang/Object;", "jc_jdi_req_getProperty", "i64", "i64")
		inst(o, "addClassFilter", "(Ljava/lang/String;)V", "jc_jdi_req_addClassFilter", "void", "i64")
		inst(o, "addClassExclusionFilter", "(Ljava/lang/String;)V", "jc_jdi_req_addClassExclusionFilter", "void", "i64")
		inst(o, "addThreadFilter", "(Lcom/sun/jdi/ThreadReference;)V", "jc_jdi_req_addThreadFilter", "void", "i64")
		inst(o, "addInstanceFilter", "(Lcom/sun/jdi/ObjectReference;)V", "jc_jdi_req_addInstanceFilter", "void", "i64")
	}
	for _, o := range []string{"com/sun/jdi/request/BreakpointRequest"} {
		inst(o, "location", "()Lcom/sun/jdi/Location;", "jc_jdi_req_location", "i64")
	}
	inst("com/sun/jdi/request/ClassPrepareRequest", "addClassFilter", "(Lcom/sun/jdi/ReferenceType;)V", "jc_jdi_req_addClassFilterRef", "void", "i64")
	inst("com/sun/jdi/request/MethodEntryRequest", "addClassFilter", "(Lcom/sun/jdi/ReferenceType;)V", "jc_jdi_req_addClassFilterRef", "void", "i64")
	inst("com/sun/jdi/request/MethodExitRequest", "addClassFilter", "(Lcom/sun/jdi/ReferenceType;)V", "jc_jdi_req_addClassFilterRef", "void", "i64")

	addExtraRuntimeDecl("jc_jvmti_scan_args", "void", "i32", "ptr")
	addExtraRuntimeDecl("jc_jvmti_load_agent", "void", "ptr", "ptr", "i32")
	addExtraRuntimeDecl("jc_jvmti_vm_init", "void")
	addExtraRuntimeDecl("jc_jvmti_vm_death", "void")
	addExtraRuntimeDecl("jc_jdi_thread_stop", "void", "i64", "i64")
	addExtraRuntimeDecl("jc_jdi_thread_ownedMonitors", "i64", "i64")
	addExtraRuntimeDecl("jc_jdi_thread_ownedMonitorsAndFrames", "i64", "i64")
	addExtraRuntimeDecl("jc_jdi_thread_currentContendedMonitor", "i64", "i64")
	addExtraRuntimeDecl("jc_jdi_thread_popFrames", "void", "i64", "i64")
	addExtraRuntimeDecl("jc_jdi_thread_forceEarlyReturn", "void", "i64", "i64")
	addExtraRuntimeDecl("jc_jdi_ref_instances", "i64", "i64", "i64")
	addExtraRuntimeDecl("jc_jdi_ref_constantPool", "i64", "i64")
	addExtraRuntimeDecl("jc_register_debug_info", "void", "ptr", "i32", "ptr", "i32")
	addExtraRuntimeDecl("jc_jvmti_method_entry", "void", "ptr", "ptr", "ptr", "ptr", "i32", "i32")
	addExtraRuntimeDecl("jc_jvmti_method_exit", "void", "ptr", "ptr", "ptr", "i64")
	addExtraRuntimeDecl("jc_jvmti_before_pc", "void", "ptr", "ptr", "ptr", "i32", "ptr", "i32")
	addExtraRuntimeDecl("jc_jdi_stub_obj", "i64")
	addExtraRuntimeDecl("jc_jdi_stub_str", "i64")
	addExtraRuntimeDecl("jc_jdi_stub_list", "i64")
	addExtraRuntimeDecl("jc_jdi_stub_void", "void")
	addExtraRuntimeDecl("jc_jdi_mirror_zero", "i32")
	addExtraRuntimeDecl("jc_jdi_mirror_one", "i32")
	addExtraRuntimeDecl("jc_jdi_ref_mod_isAbstract", "i32", "i64")
	addExtraRuntimeDecl("jc_jdi_ref_mod_isFinal", "i32", "i64")
	addExtraRuntimeDecl("jc_jdi_prim_name", "i64", "i64")
	addExtraRuntimeDecl("jc_jdi_array_component_sig", "i64", "i64")
	addExtraRuntimeDecl("jc_jdi_array_component_name", "i64", "i64")
	addExtraRuntimeDecl("jc_jdi_method_is_clinit", "i32", "i64")
	addExtraRuntimeDecl("jc_jdi_method_variablesByName", "i64", "i64", "i64")
	addExtraRuntimeDecl("jc_jdi_method_arguments", "i64", "i64")
	addExtraRuntimeDecl("jc_jdi_array_setValuesAll", "void", "i64", "i64")
	addExtraRuntimeDecl("jc_jdi_array_setValuesRange", "void", "i64", "i32", "i64", "i32", "i32")
	addExtraRuntimeDecl("jc_jdi_thread_framesRange", "i64", "i64", "i32", "i32")
	addExtraRuntimeDecl("jc_jdi_thread_suspendCount", "i32", "i64")
	addExtraRuntimeDecl("jc_jdi_tgroup_name", "i64", "i64")
	addExtraRuntimeDecl("jc_jdi_tgroup_parent", "i64", "i64")
	addExtraRuntimeDecl("jc_jdi_event_method", "i64", "i64")
	addExtraRuntimeDecl("jc_jdi_classunload_name", "i64", "i64")
	addExtraRuntimeDecl("jc_jdi_classunload_sig", "i64", "i64")
	addExtraRuntimeDecl("jc_jdi_req_addClassFilterRef", "void", "i64", "i64")
	addExtraRuntimeDecl("jc_jdi_arg_unused_setInt", "void", "i64", "i32")
	addExtraRuntimeDecl("jc_jdi_arg_unused_setBool", "void", "i64", "i32")
	addExtraRuntimeDecl("jc_jdi_arg_unused_zero", "i32", "i64")
	addExtraRuntimeDecl("jc_jdi_arg_unused_bool", "i32", "i64")
	addExtraRuntimeDecl("jc_jdi_wrap_set_iterator", "i64", "i64")
	addExtraRuntimeDecl("jc_jdi_wrap_set_size", "i32", "i64")
	addExtraRuntimeDecl("jc_jdi_wrap_iter_hasNext", "i32", "i64")
	addExtraRuntimeDecl("jc_jdi_eventset_isEmpty", "i32", "i64")
	addExtraRuntimeDecl("jc_jdi_eventset_contains", "i32", "i64", "i64")
	addExtraRuntimeDecl("jc_jdi_wrap_iter_next", "i64", "i64")
	addExtraRuntimeDecl("jc_jdi_conn_transport_obj", "i64", "i64")
	addExtraRuntimeDecl("jc_jdi_transport_name", "i64", "i64")
	addExtraRuntimeDecl("jc_jdi_classobject_reflectedType", "i64", "i64")
	addExtraRuntimeDecl("jc_jdi_classloader_visibleClasses", "i64", "i64")
	addExtraRuntimeDecl("jc_jdi_arraytype_newInstance", "i64", "i64", "i32")
	addExtraRuntimeDecl("jc_jdi_method_locationsOfLine", "i64", "i64", "i32")
	addExtraRuntimeDecl("jc_jdi_method_locationsOfLine_stratum", "i64", "i64", "i64", "i64", "i32")
	addExtraRuntimeDecl("jc_jdi_ref_locationsOfLine_stratum", "i64", "i64", "i64", "i64", "i32")
	addExtraRuntimeDecl("jc_jdi_ref_allLineLocations", "i64", "i64")
	addExtraRuntimeDecl("jc_jdi_ref_locationsOfLine", "i64", "i64", "i32")
	addExtraRuntimeDecl("jc_jdi_method_locationOfCodeIndex", "i64", "i64", "i64")
	// Route Set/Iterator calls for JDI event sets while preserving all other
	// collection behavior through the normal runtime helpers.
	intrinsics[intKey("java/util/Set", "iterator", "()Ljava/util/Iterator;")] = &Intrinsic{
		Sym: "jc_jdi_wrap_set_iterator", Ret: "i64", Params: []string{"i64"}, Instance: true, Recv: true,
		Requires: []string{"java/util/Iterator", "java/util/NoSuchElementException"},
	}
	intrinsics[intKey("java/util/Set", "size", "()I")] = &Intrinsic{
		Sym: "jc_jdi_wrap_set_size", Ret: "i32", Params: []string{"i64"}, Instance: true, Recv: true,
	}
	intrinsics[intKey("java/util/Iterator", "hasNext", "()Z")] = &Intrinsic{
		Sym: "jc_jdi_wrap_iter_hasNext", Ret: "i32", Params: []string{"i64"}, Instance: true, Recv: true,
	}
	intrinsics[intKey("java/util/Iterator", "next", "()Ljava/lang/Object;")] = &Intrinsic{
		Sym: "jc_jdi_wrap_iter_next", Ret: "i64", Params: []string{"i64"}, Instance: true, Recv: true,
	}
}

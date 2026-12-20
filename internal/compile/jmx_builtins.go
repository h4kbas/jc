package compile

import "fmt"

var managementRuntimeExterns = []struct {
	name   string
	ret    string
	params []string
}{
	{"jc_mgmt_memory_type", "i64", []string{"i32"}},
	{"jc_mgmt_thread_state", "i64", []string{"i32"}},
	{"jc_mgmt_const", "i64", []string{"i32"}},
}

// jmxRemoteReq lists the builtin classes and interfaces needed by remote JMX
// over the native RMI transport. The RMI transport creates dynamic proxies for
// RMIServer, RMIConnection and JmxRemoteCallback, so these must be loaded
// before the shared jc/Proxy template is built.
var jmxRemoteReq = []string{
	"javax/management/remote/JMXServiceURL",
	"javax/management/remote/JMXConnector",
	"javax/management/remote/JMXConnectorFactory",
	"javax/management/remote/JMXConnectorServer",
	"javax/management/remote/JMXConnectorServerFactory",
	"javax/management/remote/JMXConnectorServerMBean",
	"javax/management/remote/JMXAddressable",
	"javax/management/remote/JMXConnectorProvider",
	"javax/management/remote/JMXConnectorServerProvider",
	"javax/management/remote/rmi/RMIConnector",
	"javax/management/remote/rmi/RMIConnectorServer",
	"javax/management/remote/rmi/RMIServer",
	"javax/management/remote/rmi/RMIServerImpl",
	"javax/management/remote/rmi/RMIConnection",
	"jc/JmxRmiServer",
	"jc/JmxRmiConnection",
	"jc/JmxRemoteConnection",
	"jc/JmxRemoteListenerImpl",
	"jc/JmxRemoteNotifyListener",
	"jc/JmxRemoteCallback",
}

func init() {
	for name, def := range map[string]builtinDef{
		"javax/management/JMException":                    {Name: "javax/management/JMException", Super: "java/lang/Exception", Size: 24},
		"javax/management/OperationsException":            {Name: "javax/management/OperationsException", Super: "javax/management/JMException", Size: 24},
		"javax/management/RuntimeOperationsException":     {Name: "javax/management/RuntimeOperationsException", Super: "java/lang/RuntimeException", Size: 24},
		"javax/management/MalformedObjectNameException":   {Name: "javax/management/MalformedObjectNameException", Super: "javax/management/OperationsException", Size: 24},
		"javax/management/InstanceNotFoundException":      {Name: "javax/management/InstanceNotFoundException", Super: "javax/management/OperationsException", Size: 24},
		"javax/management/InstanceAlreadyExistsException": {Name: "javax/management/InstanceAlreadyExistsException", Super: "javax/management/OperationsException", Size: 24},
		"javax/management/NotCompliantMBeanException":     {Name: "javax/management/NotCompliantMBeanException", Super: "javax/management/OperationsException", Size: 24},
		"javax/management/AttributeNotFoundException":     {Name: "javax/management/AttributeNotFoundException", Super: "javax/management/OperationsException", Size: 24},
		"javax/management/IntrospectionException":         {Name: "javax/management/IntrospectionException", Super: "javax/management/OperationsException", Size: 24},
		"javax/management/InvalidAttributeValueException": {Name: "javax/management/InvalidAttributeValueException", Super: "javax/management/OperationsException", Size: 24},
		"javax/management/ListenerNotFoundException":      {Name: "javax/management/ListenerNotFoundException", Super: "javax/management/OperationsException", Size: 24},
		"javax/management/ServiceNotFoundException":       {Name: "javax/management/ServiceNotFoundException", Super: "javax/management/OperationsException", Size: 24},
		"javax/management/InvalidApplicationException":    {Name: "javax/management/InvalidApplicationException", Super: "java/lang/Exception", Size: 24},
		"javax/management/ReflectionException":            {Name: "javax/management/ReflectionException", Super: "javax/management/JMException", Size: 48},
		"javax/management/MBeanException":                 {Name: "javax/management/MBeanException", Super: "javax/management/JMException", Size: 48},
		"javax/management/MBeanRegistrationException":     {Name: "javax/management/MBeanRegistrationException", Super: "javax/management/MBeanException", Size: 48},
		"javax/management/BadAttributeValueExpException":  {Name: "javax/management/BadAttributeValueExpException", Super: "java/lang/Exception", Size: 48},
		"javax/management/BadBinaryOpValueExpException":   {Name: "javax/management/BadBinaryOpValueExpException", Super: "java/lang/Exception", Size: 24},
		"javax/management/BadStringOperationException":    {Name: "javax/management/BadStringOperationException", Super: "java/lang/Exception", Size: 24},
		"javax/management/remote/JMXProviderException":    {Name: "javax/management/remote/JMXProviderException", Super: "java/io/IOException", Size: 24},
		"javax/management/remote/JMXServerErrorException": {Name: "javax/management/remote/JMXServerErrorException", Super: "java/io/IOException", Size: 24},

		"javax/management/ObjectName":                        {Name: "javax/management/ObjectName", Super: "java/lang/Object", Size: 16},
		"javax/management/ObjectInstance":                    {Name: "javax/management/ObjectInstance", Super: "java/lang/Object", Size: 16},
		"javax/management/Attribute":                         {Name: "javax/management/Attribute", Super: "java/lang/Object", Size: 16},
		"javax/management/AttributeList":                     {Name: "javax/management/AttributeList", Super: "java/util/ArrayList", Size: 24},
		"javax/management/MBeanFeatureInfo":                  {Name: "javax/management/MBeanFeatureInfo", Super: "java/lang/Object", Size: 16},
		"javax/management/MBeanAttributeInfo":                {Name: "javax/management/MBeanAttributeInfo", Super: "javax/management/MBeanFeatureInfo", Size: 16},
		"javax/management/MBeanOperationInfo":                {Name: "javax/management/MBeanOperationInfo", Super: "javax/management/MBeanFeatureInfo", Size: 16},
		"javax/management/MBeanConstructorInfo":              {Name: "javax/management/MBeanConstructorInfo", Super: "javax/management/MBeanFeatureInfo", Size: 16},
		"javax/management/MBeanParameterInfo":                {Name: "javax/management/MBeanParameterInfo", Super: "javax/management/MBeanFeatureInfo", Size: 16},
		"javax/management/MBeanNotificationInfo":             {Name: "javax/management/MBeanNotificationInfo", Super: "javax/management/MBeanFeatureInfo", Size: 16},
		"javax/management/MBeanInfo":                         {Name: "javax/management/MBeanInfo", Super: "java/lang/Object", Size: 16},
		"javax/management/ImmutableDescriptor":               {Name: "javax/management/ImmutableDescriptor", Super: "java/lang/Object", Size: 16},
		"javax/management/DescriptorSupport":                 {Name: "javax/management/DescriptorSupport", Super: "java/lang/Object", Size: 16},
		"javax/management/StandardMBean":                     {Name: "javax/management/StandardMBean", Super: "java/lang/Object", Size: 16},
		"javax/management/NotificationBroadcasterSupport":    {Name: "javax/management/NotificationBroadcasterSupport", Super: "java/lang/Object", Size: 16},
		"javax/management/NotificationFilterSupport":         {Name: "javax/management/NotificationFilterSupport", Super: "java/lang/Object", Size: 16},
		"javax/management/MBeanServerDelegate":               {Name: "javax/management/MBeanServerDelegate", Super: "javax/management/NotificationBroadcasterSupport", Size: 16},
		"javax/management/MBeanServerDelegateMBean":          {Name: "javax/management/MBeanServerDelegateMBean", Super: "java/lang/Object", IsIface: true},
		"java/util/EventObject":                              {Name: "java/util/EventObject", Super: "java/lang/Object", Size: 16, Fields: map[string]int{"sourceLjava/lang/Object;": 8}},
		"javax/management/Notification":                      {Name: "javax/management/Notification", Super: "java/util/EventObject", Size: 24},
		"javax/management/AttributeChangeNotification":       {Name: "javax/management/AttributeChangeNotification", Super: "javax/management/Notification", Size: 32},
		"javax/management/AttributeChangeNotificationFilter": {Name: "javax/management/AttributeChangeNotificationFilter", Super: "java/lang/Object", Size: 16},
		"javax/management/MBeanServerFactory":                {Name: "javax/management/MBeanServerFactory", Super: "java/lang/Object", Size: 8},
		"javax/management/JMX":                               {Name: "javax/management/JMX", Super: "java/lang/Object", Size: 8},
		"jc/MBeanServerImpl":                                 {Name: "jc/MBeanServerImpl", Super: "java/lang/Object", Size: 16},
		"jc/JmxListener":                                     {Name: "jc/JmxListener", Super: "java/lang/Object", Size: 16},
		"javax/management/loading/ClassLoaderRepository": {Name: "javax/management/loading/ClassLoaderRepository", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{{"loadClass", "(Ljava/lang/String;)Ljava/lang/Class;"}, {"loadClassWithout", "(Ljava/lang/ClassLoader;Ljava/lang/String;)Ljava/lang/Class;"}, {"loadClassBefore", "(Ljava/lang/ClassLoader;Ljava/lang/String;)Ljava/lang/Class;"}}},

		"javax/management/remote/JMXServiceURL":             {Name: "javax/management/remote/JMXServiceURL", Super: "java/lang/Object", Size: 16},
		"javax/management/remote/JMXConnectorFactory":       {Name: "javax/management/remote/JMXConnectorFactory", Super: "java/lang/Object", Size: 8},
		"javax/management/remote/JMXConnectorServerFactory": {Name: "javax/management/remote/JMXConnectorServerFactory", Super: "java/lang/Object", Size: 8},
		"javax/management/remote/JMXConnectorServer":        {Name: "javax/management/remote/JMXConnectorServer", Super: "javax/management/NotificationBroadcasterSupport", Size: 16},
		"javax/management/remote/rmi/RMIConnectorServer":    {Name: "javax/management/remote/rmi/RMIConnectorServer", Super: "javax/management/remote/JMXConnectorServer", Size: 16},
		"javax/management/remote/rmi/RMIConnector":          {Name: "javax/management/remote/rmi/RMIConnector", Super: "java/lang/Object", Size: 16},
		"javax/management/remote/rmi/RMIServer": {Name: "javax/management/remote/rmi/RMIServer", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{{"getVersion", "()Ljava/lang/String;"}, {"newClient", "(Ljava/lang/Object;)Ljavax/management/remote/rmi/RMIConnection;"}}},
		"javax/management/remote/rmi/RMIServerImpl": {Name: "javax/management/remote/rmi/RMIServerImpl", Super: "java/lang/Object", Size: 16},
		"javax/management/remote/rmi/RMIConnection": {Name: "javax/management/remote/rmi/RMIConnection", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{
				{"getConnectionId", "()Ljava/lang/String;"}, {"close", "()V"},
				{"getAttribute", "(Ljavax/management/ObjectName;Ljava/lang/String;Ljavax/security/auth/Subject;)Ljava/lang/Object;"},
				{"getDefaultDomain", "(Ljavax/security/auth/Subject;)Ljava/lang/String;"},
				{"getDomains", "(Ljavax/security/auth/Subject;)[Ljava/lang/String;"},
				{"getMBeanCount", "(Ljavax/security/auth/Subject;)Ljava/lang/Integer;"},
				{"queryNames", "(Ljavax/management/ObjectName;Ljava/rmi/MarshalledObject;Ljavax/security/auth/Subject;)Ljava/util/Set;"},
				{"queryMBeans", "(Ljavax/management/ObjectName;Ljava/rmi/MarshalledObject;Ljavax/security/auth/Subject;)Ljava/util/Set;"},
				{"isRegistered", "(Ljavax/management/ObjectName;Ljavax/security/auth/Subject;)Z"},
				{"isInstanceOf", "(Ljavax/management/ObjectName;Ljava/lang/String;Ljavax/security/auth/Subject;)Z"},
				{"getObjectInstance", "(Ljavax/management/ObjectName;Ljavax/security/auth/Subject;)Ljavax/management/ObjectInstance;"},
				{"getMBeanInfo", "(Ljavax/management/ObjectName;Ljavax/security/auth/Subject;)Ljavax/management/MBeanInfo;"},
			}},
		"jc/JmxRmiServer":            {Name: "jc/JmxRmiServer", Super: "java/lang/Object", Size: 16},
		"jc/JmxRmiConnection":        {Name: "jc/JmxRmiConnection", Super: "java/lang/Object", Size: 16},
		"jc/JmxRemoteConnection":     {Name: "jc/JmxRemoteConnection", Super: "java/lang/Object", Size: 16},
		"jc/JmxRemoteListenerImpl":   {Name: "jc/JmxRemoteListenerImpl", Super: "java/lang/Object", Size: 16},
		"jc/JmxRemoteNotifyListener": {Name: "jc/JmxRemoteNotifyListener", Super: "java/lang/Object", Size: 16},
		"jc/JmxRemoteCallback": {Name: "jc/JmxRemoteCallback", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{{"jcHandleNotification", "(Ljava/lang/String;Ljava/lang/String;JJLjava/lang/String;Ljava/lang/Object;)V"}}},
		"javax/management/openmbean/OpenDataException":    {Name: "javax/management/openmbean/OpenDataException", Super: "javax/management/OperationsException", Size: 24},
		"javax/management/openmbean/InvalidKeyException":  {Name: "javax/management/openmbean/InvalidKeyException", Super: "java/lang/IllegalArgumentException", Size: 24},
		"javax/management/openmbean/OpenType":             {Name: "javax/management/openmbean/OpenType", Super: "java/lang/Object", Size: 16},
		"javax/management/openmbean/SimpleType":           {Name: "javax/management/openmbean/SimpleType", Super: "javax/management/openmbean/OpenType", Size: 16},
		"javax/management/openmbean/CompositeType":        {Name: "javax/management/openmbean/CompositeType", Super: "javax/management/openmbean/OpenType", Size: 16},
		"javax/management/openmbean/CompositeDataSupport": {Name: "javax/management/openmbean/CompositeDataSupport", Super: "java/lang/Object", Size: 16},
		"javax/management/openmbean/CompositeData": {Name: "javax/management/openmbean/CompositeData", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{{"getCompositeType", "()Ljavax/management/openmbean/CompositeType;"}, {"get", "(Ljava/lang/String;)Ljava/lang/Object;"}, {"getAll", "([Ljava/lang/String;)[Ljava/lang/Object;"}, {"containsKey", "(Ljava/lang/String;)Z"}, {"containsValue", "(Ljava/lang/Object;)Z"}, {"values", "()Ljava/util/Collection;"}}},
		"javax/management/openmbean/CompositeDataView": {Name: "javax/management/openmbean/CompositeDataView", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{{"toCompositeData", "(Ljavax/management/openmbean/CompositeType;)Ljavax/management/openmbean/CompositeData;"}}},
		"javax/security/auth/Subject": {Name: "javax/security/auth/Subject", Super: "java/lang/Object", Size: 16},

		"javax/management/MBeanServer":                 {Name: "javax/management/MBeanServer", Super: "java/lang/Object", IsIface: true},
		"javax/management/MBeanServerConnection":       {Name: "javax/management/MBeanServerConnection", Super: "java/lang/Object", IsIface: true},
		"javax/management/remote/MBeanServerForwarder": {Name: "javax/management/remote/MBeanServerForwarder", Super: "java/lang/Object", IsIface: true},
		"javax/management/DynamicMBean": {Name: "javax/management/DynamicMBean", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{{"getAttribute", "(Ljava/lang/String;)Ljava/lang/Object;"}, {"setAttribute", "(Ljavax/management/Attribute;)V"}, {"getAttributes", "([Ljava/lang/String;)Ljavax/management/AttributeList;"}, {"setAttributes", "(Ljavax/management/AttributeList;)Ljavax/management/AttributeList;"}, {"invoke", "(Ljava/lang/String;[Ljava/lang/Object;[Ljava/lang/String;)Ljava/lang/Object;"}, {"getMBeanInfo", "()Ljavax/management/MBeanInfo;"}}},
		"javax/management/MBeanRegistration": {Name: "javax/management/MBeanRegistration", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{{"preRegister", "(Ljavax/management/MBeanServer;Ljavax/management/ObjectName;)Ljavax/management/ObjectName;"}, {"postRegister", "(Ljava/lang/Boolean;)V"}, {"preDeregister", "()V"}, {"postDeregister", "()V"}}},
		"javax/management/NotificationListener": {Name: "javax/management/NotificationListener", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{{"handleNotification", "(Ljavax/management/Notification;Ljava/lang/Object;)V"}}},
		"javax/management/NotificationFilter": {Name: "javax/management/NotificationFilter", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{{"isNotificationEnabled", "(Ljavax/management/Notification;)Z"}}},
		"javax/management/NotificationBroadcaster": {Name: "javax/management/NotificationBroadcaster", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{{"addNotificationListener", "(Ljavax/management/NotificationListener;Ljavax/management/NotificationFilter;Ljava/lang/Object;)V"}, {"removeNotificationListener", "(Ljavax/management/NotificationListener;)V"}, {"getNotificationInfo", "()[Ljavax/management/MBeanNotificationInfo;"}}},
		"javax/management/NotificationEmitter": {Name: "javax/management/NotificationEmitter", Super: "javax/management/NotificationBroadcaster", IsIface: true,
			Methods: [][2]string{{"removeNotificationListener", "(Ljavax/management/NotificationListener;Ljavax/management/NotificationFilter;Ljava/lang/Object;)V"}}},
		"javax/management/QueryExp": {Name: "javax/management/QueryExp", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{{"apply", "(Ljavax/management/ObjectName;)Z"}, {"setMBeanServer", "(Ljavax/management/MBeanServer;)V"}}},
		"javax/management/Descriptor": {Name: "javax/management/Descriptor", Super: "java/lang/Object", IsIface: true},
		"javax/management/DescriptorRead": {Name: "javax/management/DescriptorRead", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{{"getDescriptor", "()Ljavax/management/Descriptor;"}}},
		"javax/management/remote/JMXConnectorServerMBean": {Name: "javax/management/remote/JMXConnectorServerMBean", Super: "java/lang/Object", IsIface: true},
		"javax/management/remote/JMXConnector":            {Name: "javax/management/remote/JMXConnector", Super: "java/lang/Object", IsIface: true},
		"javax/management/remote/JMXAddressable":          {Name: "javax/management/remote/JMXAddressable", Super: "java/lang/Object", IsIface: true},
		"javax/management/remote/JMXConnectorProvider": {Name: "javax/management/remote/JMXConnectorProvider", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{{"newJMXConnector", "(Ljavax/management/remote/JMXServiceURL;Ljava/util/Map;)Ljavax/management/remote/JMXConnector;"}}},
		"javax/management/remote/JMXConnectorServerProvider": {Name: "javax/management/remote/JMXConnectorServerProvider", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{{"newJMXConnectorServer", "(Ljavax/management/remote/JMXServiceURL;Ljava/util/Map;Ljavax/management/MBeanServer;)Ljavax/management/remote/JMXConnectorServer;"}}},

		"java/lang/management/ManagementFactory":      {Name: "java/lang/management/ManagementFactory", Super: "java/lang/Object", Size: 8},
		"java/lang/management/PlatformManagedObject":  {Name: "java/lang/management/PlatformManagedObject", Super: "java/lang/Object", IsIface: true, Methods: [][2]string{{"getObjectName", "()Ljavax/management/ObjectName;"}}},
		"java/lang/management/RuntimeMXBean":          {Name: "java/lang/management/RuntimeMXBean", Super: "java/lang/Object", Size: 16, IsIface: true},
		"java/lang/management/MemoryMXBean":           {Name: "java/lang/management/MemoryMXBean", Super: "java/lang/Object", Size: 16, IsIface: true},
		"java/lang/management/MemoryPoolMXBean":       {Name: "java/lang/management/MemoryPoolMXBean", Super: "java/lang/Object", Size: 16, IsIface: true},
		"java/lang/management/MemoryManagerMXBean":    {Name: "java/lang/management/MemoryManagerMXBean", Super: "java/lang/Object", Size: 16, IsIface: true},
		"java/lang/management/ThreadMXBean":           {Name: "java/lang/management/ThreadMXBean", Super: "java/lang/Object", Size: 16, IsIface: true},
		"java/lang/management/ClassLoadingMXBean":     {Name: "java/lang/management/ClassLoadingMXBean", Super: "java/lang/Object", Size: 16, IsIface: true},
		"java/lang/management/GarbageCollectorMXBean": {Name: "java/lang/management/GarbageCollectorMXBean", Super: "java/lang/Object", Size: 16, IsIface: true},
		"java/lang/management/OperatingSystemMXBean":  {Name: "java/lang/management/OperatingSystemMXBean", Super: "java/lang/Object", Size: 16, IsIface: true},
		"java/lang/management/CompilationMXBean":      {Name: "java/lang/management/CompilationMXBean", Super: "java/lang/Object", Size: 16, IsIface: true},
		"java/lang/management/BufferPoolMXBean":       {Name: "java/lang/management/BufferPoolMXBean", Super: "java/lang/Object", Size: 16, IsIface: true},
		"java/lang/management/MemoryType":             {Name: "java/lang/management/MemoryType", Super: "java/lang/Enum", Size: 24},
		"java/lang/management/MemoryUsage":            {Name: "java/lang/management/MemoryUsage", Super: "java/lang/Object", Size: 16},
		"java/lang/management/ThreadInfo":             {Name: "java/lang/management/ThreadInfo", Super: "java/lang/Object", Size: 16},
		"java/lang/management/LockInfo":               {Name: "java/lang/management/LockInfo", Super: "java/lang/Object", Size: 16},
		"java/lang/management/MonitorInfo":            {Name: "java/lang/management/MonitorInfo", Super: "java/lang/management/LockInfo", Size: 16},
		"java/lang/management/MemoryNotificationInfo": {Name: "java/lang/management/MemoryNotificationInfo", Super: "java/lang/Object", Size: 16},
		"java/lang/Thread$State":                      {Name: "java/lang/Thread$State", Super: "java/lang/Enum", Size: 24},
		"com/sun/management/OperatingSystemMXBean":    {Name: "com/sun/management/OperatingSystemMXBean", Super: "java/lang/management/OperatingSystemMXBean", IsIface: true},
		"com/sun/management/ThreadMXBean":             {Name: "com/sun/management/ThreadMXBean", Super: "java/lang/management/ThreadMXBean", IsIface: true},
		"com/sun/management/GarbageCollectorMXBean":   {Name: "com/sun/management/GarbageCollectorMXBean", Super: "java/lang/management/GarbageCollectorMXBean", IsIface: true},
		"com/sun/management/HotSpotDiagnosticMXBean":  {Name: "com/sun/management/HotSpotDiagnosticMXBean", Super: "java/lang/Object", Size: 16, IsIface: true},
		"com/sun/management/VMOption":                 {Name: "com/sun/management/VMOption", Super: "java/lang/Object", Size: 16},
		"com/sun/management/GcInfo":                   {Name: "com/sun/management/GcInfo", Super: "java/lang/Object", Size: 16},

		"jdk/internal/agent/Agent":                    {Name: "jdk/internal/agent/Agent", Super: "java/lang/Object", Size: 8},
		"jdk/internal/agent/AgentConfigurationError":  {Name: "jdk/internal/agent/AgentConfigurationError", Super: "java/lang/Error", Size: 56},
		"jdk/internal/agent/ConnectorAddressLink":     {Name: "jdk/internal/agent/ConnectorAddressLink", Super: "java/lang/Object", Size: 8},
		"sun/management/Agent":                        {Name: "sun/management/Agent", Super: "java/lang/Object", Size: 8},
		"sun/management/jmxremote/ConnectorBootstrap": {Name: "sun/management/jmxremote/ConnectorBootstrap", Super: "java/lang/Object", Size: 8},
		"java/util/Vector":                            {Name: "java/util/Vector", Super: "java/util/ArrayList", Size: 24},
	} {
		builtinDefs[name] = def
	}

	for name, ifaces := range map[string][]string{
		"javax/management/ObjectName":                     {"java/lang/Comparable", "javax/management/QueryExp", "java/io/Serializable"},
		"javax/management/AttributeList":                  {"java/util/List", "java/util/Collection", "java/lang/Iterable", "java/io/Serializable"},
		"javax/management/StandardMBean":                  {"javax/management/DynamicMBean", "javax/management/MBeanRegistration"},
		"javax/management/MBeanServerDelegate":            {"javax/management/MBeanServerDelegateMBean", "javax/management/NotificationEmitter", "javax/management/NotificationBroadcaster"},
		"javax/management/NotificationBroadcasterSupport": {"javax/management/NotificationEmitter", "javax/management/NotificationBroadcaster"},
		"javax/management/NotificationFilterSupport":      {"javax/management/NotificationFilter", "java/io/Serializable"},
		"javax/management/remote/JMXConnectorServer":      {"javax/management/remote/JMXConnectorServerMBean", "javax/management/MBeanRegistration", "javax/management/remote/JMXAddressable", "javax/management/NotificationEmitter", "javax/management/NotificationBroadcaster"},
		"javax/management/remote/rmi/RMIConnectorServer":  {"javax/management/remote/JMXConnectorServerMBean", "javax/management/MBeanRegistration", "javax/management/remote/JMXAddressable", "javax/management/NotificationEmitter", "javax/management/NotificationBroadcaster"},
		"javax/management/remote/rmi/RMIConnector":        {"javax/management/remote/JMXConnector", "java/io/Closeable", "javax/management/remote/JMXAddressable"},
		"javax/management/MBeanServer":                    {"javax/management/MBeanServerConnection"},
		"javax/management/remote/MBeanServerForwarder":    {"javax/management/MBeanServer", "javax/management/MBeanServerConnection"},
		"jc/MBeanServerImpl":                              {"javax/management/MBeanServer", "javax/management/MBeanServerConnection"},
		"jc/JmxRmiServer":                                 {"javax/management/remote/rmi/RMIServer", "java/rmi/Remote"},
		"jc/JmxRmiConnection":                             {"javax/management/remote/rmi/RMIConnection", "java/rmi/Remote", "java/io/Closeable", "java/lang/AutoCloseable"},
		"jc/JmxRemoteConnection":                          {"javax/management/MBeanServerConnection"},
		"jc/JmxRemoteListenerImpl":                        {"jc/JmxRemoteCallback", "java/rmi/Remote"},
		"jc/JmxRemoteNotifyListener":                      {"javax/management/NotificationListener"},
		"jc/JmxRemoteCallback":                            {"java/rmi/Remote"},
		"javax/management/remote/rmi/RMIServer":           {"java/rmi/Remote"},
		"javax/management/remote/rmi/RMIConnection":       {"java/rmi/Remote", "java/io/Closeable", "java/lang/AutoCloseable"},
		"java/util/Vector":                                {"java/util/List", "java/util/Collection", "java/lang/Iterable"},
		"javax/management/openmbean/CompositeDataSupport": {"javax/management/openmbean/CompositeData", "java/io/Serializable"},
		"com/sun/management/GcInfo":                       {"javax/management/openmbean/CompositeData", "javax/management/openmbean/CompositeDataView"},
		"java/util/Hashtable":                             {"java/util/Map", "java/io/Serializable", "java/lang/Cloneable"},
		"java/util/Properties":                            {"java/util/Map", "java/io/Serializable", "java/lang/Cloneable"},
	} {
		builtinIfaces[name] = ifaces
	}

	add := func(owner, name, desc string, in *Intrinsic) {
		if in.Instance && len(in.Params) > 0 {
			in.Recv = true
		}
		intrinsics[intKey(owner, name, desc)] = in
	}
	inst := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret, Params: params, Instance: true})
	}
	stat := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret, Params: params})
	}

	rmiStr("javax/management/remote/JMXConnectorFactory", "PROTOCOL_PROVIDER_PACKAGES", "jmx.remote.protocol.provider.pkgs")
	rmiStr("javax/management/remote/JMXConnectorServerFactory", "PROTOCOL_PROVIDER_PACKAGES", "jmx.remote.protocol.provider.pkgs")
	rmiStr("javax/management/remote/JMXConnectorFactory", "PROTOCOL_PROVIDER_CLASS_LOADER", "jmx.remote.protocol.provider.class.loader")
	rmiStr("javax/management/remote/JMXConnectorServerFactory", "PROTOCOL_PROVIDER_CLASS_LOADER", "jmx.remote.protocol.provider.class.loader")
	rmiStr("javax/management/remote/rmi/RMIConnectorServer", "JNDI_REBIND_ATTRIBUTE", "jmx.remote.x.jndi.rebind")
	rmiStr("javax/management/remote/rmi/RMIConnectorServer", "SERIAL_FILTER_PATTERN", "jmx.remote.rmi.server.serial.filter.pattern")
	for i, n := range []string{"HEAP", "NON_HEAP"} {
		staticKinds["java/lang/management/MemoryType."+n] = fmt.Sprintf("mgmt_memtype_%d", i)
	}
	for i, n := range []string{"NEW", "RUNNABLE", "BLOCKED", "WAITING", "TIMED_WAITING", "TERMINATED"} {
		staticKinds["java/lang/Thread$State."+n] = fmt.Sprintf("mgmt_threadstate_%d", i)
	}
	staticKinds["javax/management/ObjectName.WILDCARD"] = "mgmt_const_0"
	staticKinds["javax/management/ImmutableDescriptor.EMPTY_DESCRIPTOR"] = "mgmt_const_1"
	staticKinds["javax/management/MBeanServerDelegate.DELEGATE_NAME"] = "mgmt_const_2"
	staticKinds["javax/management/MBeanServerDelegate.DELEGATE_CLASS_NAME"] = "mgmt_const_3"
	staticKinds["java/lang/management/MemoryNotificationInfo.MEMORY_THRESHOLD_EXCEEDED"] = "mgmt_const_4"
	staticKinds["java/lang/management/MemoryNotificationInfo.MEMORY_COLLECTION_THRESHOLD_EXCEEDED"] = "mgmt_const_5"
	staticKinds["java/lang/management/ManagementFactory.CLASS_LOADING_MXBEAN_NAME"] = "mgmt_const_7"
	staticKinds["java/lang/management/ManagementFactory.COMPILATION_MXBEAN_NAME"] = "mgmt_const_8"
	staticKinds["java/lang/management/ManagementFactory.MEMORY_MXBEAN_NAME"] = "mgmt_const_9"
	staticKinds["java/lang/management/ManagementFactory.OPERATING_SYSTEM_MXBEAN_NAME"] = "mgmt_const_10"
	staticKinds["java/lang/management/ManagementFactory.RUNTIME_MXBEAN_NAME"] = "mgmt_const_11"
	staticKinds["java/lang/management/ManagementFactory.THREAD_MXBEAN_NAME"] = "mgmt_const_12"
	staticKinds["java/lang/management/ManagementFactory.GARBAGE_COLLECTOR_MXBEAN_DOMAIN_TYPE"] = "mgmt_const_13"
	staticKinds["java/lang/management/ManagementFactory.MEMORY_MANAGER_MXBEAN_DOMAIN_TYPE"] = "mgmt_const_14"
	staticKinds["java/lang/management/ManagementFactory.MEMORY_POOL_MXBEAN_DOMAIN_TYPE"] = "mgmt_const_15"
	for i, n := range []string{"VOID", "BOOLEAN", "CHARACTER", "BYTE", "SHORT", "INTEGER", "LONG", "FLOAT", "DOUBLE", "STRING", "BIGDECIMAL", "BIGINTEGER", "DATE", "OBJECTNAME"} {
		staticKinds["javax/management/openmbean/SimpleType."+n] = fmt.Sprintf("mgmt_const_%d", 20+i)
	}

	// ObjectName.
	on := "javax/management/ObjectName"
	inst(on, "<init>", "(Ljava/lang/String;)V", "jc_jmx_objname_init_str", "void", "i64", "i64")
	inst(on, "<init>", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)V", "jc_jmx_objname_init_parts", "void", "i64", "i64", "i64", "i64")
	inst(on, "<init>", "(Ljava/lang/String;Ljava/util/Hashtable;)V", "jc_jmx_objname_init_table", "void", "i64", "i64", "i64")
	stat(on, "getInstance", "(Ljava/lang/String;)Ljavax/management/ObjectName;", "jc_jmx_objname_get_instance_str", "i64", "i64")
	stat(on, "getInstance", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)Ljavax/management/ObjectName;", "jc_jmx_objname_get_instance_parts", "i64", "i64", "i64", "i64")
	stat(on, "getInstance", "(Ljava/lang/String;Ljava/util/Hashtable;)Ljavax/management/ObjectName;", "jc_jmx_objname_get_instance_table", "i64", "i64", "i64")
	stat(on, "getInstance", "(Ljavax/management/ObjectName;)Ljavax/management/ObjectName;", "jc_jmx_objname_get_instance_on", "i64", "i64")
	inst(on, "isPattern", "()Z", "jc_jmx_objname_isPattern", "i32", "i64")
	inst(on, "isDomainPattern", "()Z", "jc_jmx_objname_isDomainPattern", "i32", "i64")
	inst(on, "isPropertyPattern", "()Z", "jc_jmx_objname_isPropertyPattern", "i32", "i64")
	inst(on, "isPropertyListPattern", "()Z", "jc_jmx_objname_isPropertyListPattern", "i32", "i64")
	inst(on, "isPropertyValuePattern", "()Z", "jc_jmx_objname_isPropertyValuePattern", "i32", "i64")
	inst(on, "isPropertyValuePattern", "(Ljava/lang/String;)Z", "jc_jmx_objname_isPropertyValuePatternFor", "i32", "i64", "i64")
	inst(on, "getCanonicalName", "()Ljava/lang/String;", "jc_jmx_objname_getCanonicalName", "i64", "i64")
	inst(on, "getDomain", "()Ljava/lang/String;", "jc_jmx_objname_getDomain", "i64", "i64")
	inst(on, "getKeyProperty", "(Ljava/lang/String;)Ljava/lang/String;", "jc_jmx_objname_getKeyProperty", "i64", "i64", "i64")
	inst(on, "getKeyPropertyList", "()Ljava/util/Hashtable;", "jc_jmx_objname_getKeyPropertyList", "i64", "i64")
	inst(on, "getKeyPropertyListString", "()Ljava/lang/String;", "jc_jmx_objname_getKeyPropertyListString", "i64", "i64")
	inst(on, "getCanonicalKeyPropertyListString", "()Ljava/lang/String;", "jc_jmx_objname_getCanonicalKeyPropertyListString", "i64", "i64")
	inst(on, "toString", "()Ljava/lang/String;", "jc_jmx_objname_toString", "i64", "i64")
	inst(on, "equals", "(Ljava/lang/Object;)Z", "jc_jmx_objname_equals", "i32", "i64", "i64")
	inst(on, "hashCode", "()I", "jc_jmx_objname_hashCode", "i32", "i64")
	stat(on, "quote", "(Ljava/lang/String;)Ljava/lang/String;", "jc_jmx_objname_quote", "i64", "i64")
	stat(on, "unquote", "(Ljava/lang/String;)Ljava/lang/String;", "jc_jmx_objname_unquote", "i64", "i64")
	inst(on, "apply", "(Ljavax/management/ObjectName;)Z", "jc_jmx_objname_apply", "i32", "i64", "i64")
	inst(on, "setMBeanServer", "(Ljavax/management/MBeanServer;)V", "", "void", "i64", "i64")
	inst(on, "compareTo", "(Ljavax/management/ObjectName;)I", "jc_jmx_objname_compareTo", "i32", "i64", "i64")
	inst(on, "compareTo", "(Ljava/lang/Object;)I", "jc_jmx_objname_compareTo", "i32", "i64", "i64")

	// ObjectInstance/Attribute/AttributeList.
	oi := "javax/management/ObjectInstance"
	inst(oi, "<init>", "(Ljava/lang/String;Ljava/lang/String;)V", "jc_jmx_objectinstance_init_str", "void", "i64", "i64", "i64")
	inst(oi, "<init>", "(Ljavax/management/ObjectName;Ljava/lang/String;)V", "jc_jmx_objectinstance_init", "void", "i64", "i64", "i64")
	inst(oi, "equals", "(Ljava/lang/Object;)Z", "jc_jmx_objectinstance_equals", "i32", "i64", "i64")
	inst(oi, "hashCode", "()I", "jc_jmx_objectinstance_hashCode", "i32", "i64")
	inst(oi, "getObjectName", "()Ljavax/management/ObjectName;", "jc_jmx_objectinstance_getObjectName", "i64", "i64")
	inst(oi, "getClassName", "()Ljava/lang/String;", "jc_jmx_objectinstance_getClassName", "i64", "i64")
	inst(oi, "toString", "()Ljava/lang/String;", "jc_jmx_objectinstance_toString", "i64", "i64")
	at := "javax/management/Attribute"
	inst(at, "<init>", "(Ljava/lang/String;Ljava/lang/Object;)V", "jc_jmx_attribute_init", "void", "i64", "i64", "i64")
	inst(at, "getName", "()Ljava/lang/String;", "jc_jmx_attribute_getName", "i64", "i64")
	inst(at, "getValue", "()Ljava/lang/Object;", "jc_jmx_attribute_getValue", "i64", "i64")
	inst(at, "equals", "(Ljava/lang/Object;)Z", "jc_jmx_attribute_equals", "i32", "i64", "i64")
	inst(at, "hashCode", "()I", "jc_jmx_attribute_hashCode", "i32", "i64")
	inst(at, "toString", "()Ljava/lang/String;", "jc_jmx_attribute_toString", "i64", "i64")
	al := "javax/management/AttributeList"
	inst(al, "<init>", "()V", "jc_jmx_attrlist_init", "void", "i64")
	inst(al, "<init>", "(I)V", "jc_list_init_cap", "void", "i64", "i32")
	inst(al, "<init>", "(Ljavax/management/AttributeList;)V", "jc_list_init_coll", "void", "i64", "i64")
	inst(al, "<init>", "(Ljava/util/List;)V", "jc_list_init_coll", "void", "i64", "i64")
	add(al, "asList", "()Ljava/util/List;", &Intrinsic{Sym: "", Ret: "i64", Params: []string{"i64"}, Instance: true, Self: true})
	inst(al, "add", "(Ljavax/management/Attribute;)V", "jc_jmx_attrlist_add", "void", "i64", "i64")
	inst(al, "add", "(ILjavax/management/Attribute;)V", "jc_jmx_attrlist_add_at", "void", "i64", "i32", "i64")
	inst(al, "set", "(ILjavax/management/Attribute;)V", "jc_jmx_attrlist_set", "void", "i64", "i32", "i64")
	inst(al, "set", "(ILjavax/management/Attribute;)Ljava/lang/Object;", "jc_jmx_attrlist_set_obj", "i64", "i64", "i32", "i64")
	inst(al, "addAll", "(Ljavax/management/AttributeList;)Z", "jc_list_addAll", "i32", "i64", "i64")
	inst(al, "addAll", "(ILjavax/management/AttributeList;)Z", "jc_jmx_attrlist_addAll_at", "i32", "i64", "i32", "i64")

	// Descriptor.
	descOwners := []string{"javax/management/Descriptor", "javax/management/ImmutableDescriptor", "javax/management/DescriptorSupport"}
	for _, o := range descOwners {
		inst(o, "getFieldValue", "(Ljava/lang/String;)Ljava/lang/Object;", "jc_jmx_desc_get", "i64", "i64", "i64")
		inst(o, "setField", "(Ljava/lang/String;Ljava/lang/Object;)V", "jc_jmx_desc_set", "void", "i64", "i64", "i64")
		inst(o, "getFields", "()[Ljava/lang/String;", "jc_jmx_desc_getFields", "i64", "i64")
		inst(o, "getFieldNames", "()[Ljava/lang/String;", "jc_jmx_desc_getFieldNames", "i64", "i64")
		inst(o, "getFieldValues", "([Ljava/lang/String;)[Ljava/lang/Object;", "jc_jmx_desc_getFieldValues", "i64", "i64", "i64")
		inst(o, "removeField", "(Ljava/lang/String;)V", "jc_jmx_desc_remove", "void", "i64", "i64")
		inst(o, "setFields", "([Ljava/lang/String;[Ljava/lang/Object;)V", "jc_jmx_desc_setFields", "void", "i64", "i64", "i64")
		inst(o, "clone", "()Ljava/lang/Object;", "jc_jmx_desc_clone", "i64", "i64")
		inst(o, "isValid", "()Z", "jc_jmx_desc_isValid", "i32", "i64")
		inst(o, "equals", "(Ljava/lang/Object;)Z", "jc_jmx_desc_equals", "i32", "i64", "i64")
		inst(o, "hashCode", "()I", "jc_jmx_desc_hashCode", "i32", "i64")
		inst(o, "toString", "()Ljava/lang/String;", "jc_jmx_desc_toString", "i64", "i64")
	}
	inst("javax/management/ImmutableDescriptor", "<init>", "([Ljava/lang/String;[Ljava/lang/Object;)V", "jc_jmx_desc_init_arrays", "void", "i64", "i64", "i64")
	inst("javax/management/ImmutableDescriptor", "<init>", "([Ljava/lang/String;)V", "jc_jmx_desc_init_strings", "void", "i64", "i64")
	inst("javax/management/ImmutableDescriptor", "<init>", "(Ljava/util/Map;)V", "jc_jmx_desc_init_map", "void", "i64", "i64")
	stat("javax/management/ImmutableDescriptor", "union", "([Ljavax/management/Descriptor;)Ljavax/management/ImmutableDescriptor;", "jc_jmx_desc_union", "i64", "i64")
	inst("javax/management/ImmutableDescriptor", "clone", "()Ljavax/management/Descriptor;", "jc_jmx_desc_clone", "i64", "i64")
	inst("javax/management/DescriptorSupport", "<init>", "()V", "jc_jmx_desc_init_empty", "void", "i64")
	inst("javax/management/DescriptorSupport", "<init>", "([Ljava/lang/String;)V", "jc_jmx_desc_init_strings", "void", "i64", "i64")
	inst("javax/management/DescriptorSupport", "<init>", "([Ljava/lang/String;[Ljava/lang/Object;)V", "jc_jmx_desc_init_arrays", "void", "i64", "i64", "i64")
	inst("javax/management/DescriptorSupport", "<init>", "(Ljava/util/Map;)V", "jc_jmx_desc_init_map", "void", "i64", "i64")
	inst("javax/management/DescriptorSupport", "<init>", "(Ljavax/management/Descriptor;)V", "jc_jmx_desc_init_copy", "void", "i64", "i64")

	// MBean metadata.
	fi := "javax/management/MBeanFeatureInfo"
	inst(fi, "getName", "()Ljava/lang/String;", "jc_jmx_feature_getName", "i64", "i64")
	inst(fi, "getDescription", "()Ljava/lang/String;", "jc_jmx_feature_getDescription", "i64", "i64")
	inst(fi, "getDescriptor", "()Ljavax/management/Descriptor;", "jc_jmx_feature_getDescriptor", "i64", "i64")
	inst("javax/management/DescriptorRead", "getDescriptor", "()Ljavax/management/Descriptor;", "jc_jmx_feature_getDescriptor", "i64", "i64")

	ai := "javax/management/MBeanAttributeInfo"
	inst(ai, "<init>", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;ZZZ)V", "jc_jmx_attrinfo_init", "void", "i64", "i64", "i64", "i64", "i32", "i32", "i32")
	inst(ai, "<init>", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;ZZZLjavax/management/Descriptor;)V", "jc_jmx_attrinfo_init_desc", "void", "i64", "i64", "i64", "i64", "i32", "i32", "i32", "i64")
	inst(ai, "<init>", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/reflect/Method;Ljava/lang/reflect/Method;)V", "jc_jmx_attrinfo_init_methods", "void", "i64", "i64", "i64", "i64", "i64")
	inst(ai, "clone", "()Ljava/lang/Object;", "jc_jmx_attrinfo_clone", "i64", "i64")
	inst(ai, "getType", "()Ljava/lang/String;", "jc_jmx_attrinfo_getType", "i64", "i64")
	inst(ai, "isReadable", "()Z", "jc_jmx_attrinfo_isReadable", "i32", "i64")
	inst(ai, "isWritable", "()Z", "jc_jmx_attrinfo_isWritable", "i32", "i64")
	inst(ai, "isIs", "()Z", "jc_jmx_attrinfo_isIs", "i32", "i64")
	for _, o := range []string{ai, "javax/management/MBeanParameterInfo", "javax/management/MBeanOperationInfo", "javax/management/MBeanConstructorInfo", "javax/management/MBeanNotificationInfo"} {
		inst(o, "toString", "()Ljava/lang/String;", "jc_jmx_feature_toString", "i64", "i64")
		inst(o, "equals", "(Ljava/lang/Object;)Z", "jc_jmx_feature_equals", "i32", "i64", "i64")
		inst(o, "hashCode", "()I", "jc_jmx_feature_hashCode", "i32", "i64")
	}
	pi := "javax/management/MBeanParameterInfo"
	inst(pi, "<init>", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)V", "jc_jmx_paraminfo_init", "void", "i64", "i64", "i64", "i64")
	inst(pi, "<init>", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljavax/management/Descriptor;)V", "jc_jmx_paraminfo_init_desc", "void", "i64", "i64", "i64", "i64", "i64")
	inst(pi, "clone", "()Ljava/lang/Object;", "jc_jmx_paraminfo_clone", "i64", "i64")
	inst(pi, "getType", "()Ljava/lang/String;", "jc_jmx_paraminfo_getType", "i64", "i64")
	op := "javax/management/MBeanOperationInfo"
	inst(op, "<init>", "(Ljava/lang/String;Ljava/lang/String;[Ljavax/management/MBeanParameterInfo;Ljava/lang/String;I)V", "jc_jmx_opinfo_init", "void", "i64", "i64", "i64", "i64", "i64", "i32")
	inst(op, "<init>", "(Ljava/lang/String;Ljava/lang/String;[Ljavax/management/MBeanParameterInfo;Ljava/lang/String;ILjavax/management/Descriptor;)V", "jc_jmx_opinfo_init_desc", "void", "i64", "i64", "i64", "i64", "i64", "i32", "i64")
	inst(op, "<init>", "(Ljava/lang/String;Ljava/lang/reflect/Method;)V", "jc_jmx_opinfo_init_method", "void", "i64", "i64", "i64")
	inst(op, "clone", "()Ljava/lang/Object;", "jc_jmx_opinfo_clone", "i64", "i64")
	inst(op, "getReturnType", "()Ljava/lang/String;", "jc_jmx_opinfo_getReturnType", "i64", "i64")
	inst(op, "getSignature", "()[Ljavax/management/MBeanParameterInfo;", "jc_jmx_opinfo_getSignature", "i64", "i64")
	inst(op, "getImpact", "()I", "jc_jmx_opinfo_getImpact", "i32", "i64")
	ci := "javax/management/MBeanConstructorInfo"
	inst(ci, "<init>", "(Ljava/lang/String;Ljava/lang/String;[Ljavax/management/MBeanParameterInfo;)V", "jc_jmx_ctorinfo_init", "void", "i64", "i64", "i64", "i64")
	inst(ci, "<init>", "(Ljava/lang/String;Ljava/lang/String;[Ljavax/management/MBeanParameterInfo;Ljavax/management/Descriptor;)V", "jc_jmx_ctorinfo_init_desc", "void", "i64", "i64", "i64", "i64", "i64")
	inst(ci, "<init>", "(Ljava/lang/String;Ljava/lang/reflect/Constructor;)V", "jc_jmx_ctorinfo_init_ctor", "void", "i64", "i64", "i64")
	inst(ci, "clone", "()Ljava/lang/Object;", "jc_jmx_ctorinfo_clone", "i64", "i64")
	inst(ci, "getSignature", "()[Ljavax/management/MBeanParameterInfo;", "jc_jmx_ctorinfo_getSignature", "i64", "i64")
	ni := "javax/management/MBeanNotificationInfo"
	inst(ni, "<init>", "([Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)V", "jc_jmx_notifinfo_init", "void", "i64", "i64", "i64", "i64")
	inst(ni, "<init>", "([Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljavax/management/Descriptor;)V", "jc_jmx_notifinfo_init_desc", "void", "i64", "i64", "i64", "i64", "i64")
	inst(ni, "clone", "()Ljava/lang/Object;", "jc_jmx_notifinfo_clone", "i64", "i64")
	inst(ni, "getNotifTypes", "()[Ljava/lang/String;", "jc_jmx_notifinfo_getNotifTypes", "i64", "i64")
	mi := "javax/management/MBeanInfo"
	inst(mi, "<init>", "(Ljava/lang/String;Ljava/lang/String;[Ljavax/management/MBeanAttributeInfo;[Ljavax/management/MBeanConstructorInfo;[Ljavax/management/MBeanOperationInfo;[Ljavax/management/MBeanNotificationInfo;)V", "jc_jmx_mbeaninfo_init", "void", "i64", "i64", "i64", "i64", "i64", "i64", "i64")
	inst(mi, "<init>", "(Ljava/lang/String;Ljava/lang/String;[Ljavax/management/MBeanAttributeInfo;[Ljavax/management/MBeanConstructorInfo;[Ljavax/management/MBeanOperationInfo;[Ljavax/management/MBeanNotificationInfo;Ljavax/management/Descriptor;)V", "jc_jmx_mbeaninfo_init_desc", "void", "i64", "i64", "i64", "i64", "i64", "i64", "i64", "i64")
	inst(mi, "clone", "()Ljava/lang/Object;", "jc_jmx_mbeaninfo_clone", "i64", "i64")
	inst(mi, "getClassName", "()Ljava/lang/String;", "jc_jmx_mbeaninfo_getClassName", "i64", "i64")
	inst(mi, "getDescription", "()Ljava/lang/String;", "jc_jmx_mbeaninfo_getDescription", "i64", "i64")
	inst(mi, "getAttributes", "()[Ljavax/management/MBeanAttributeInfo;", "jc_jmx_mbeaninfo_getAttributes", "i64", "i64")
	inst(mi, "getOperations", "()[Ljavax/management/MBeanOperationInfo;", "jc_jmx_mbeaninfo_getOperations", "i64", "i64")
	inst(mi, "getConstructors", "()[Ljavax/management/MBeanConstructorInfo;", "jc_jmx_mbeaninfo_getConstructors", "i64", "i64")
	inst(mi, "getNotifications", "()[Ljavax/management/MBeanNotificationInfo;", "jc_jmx_mbeaninfo_getNotifications", "i64", "i64")
	inst(mi, "getDescriptor", "()Ljavax/management/Descriptor;", "jc_jmx_mbeaninfo_getDescriptor", "i64", "i64")
	inst(mi, "toString", "()Ljava/lang/String;", "jc_jmx_mbeaninfo_toString", "i64", "i64")
	inst(mi, "equals", "(Ljava/lang/Object;)Z", "jc_jmx_mbeaninfo_equals", "i32", "i64", "i64")
	inst(mi, "hashCode", "()I", "jc_jmx_mbeaninfo_hashCode", "i32", "i64")

	// StandardMBean.
	sm := "javax/management/StandardMBean"
	inst(sm, "<init>", "(Ljava/lang/Object;Ljava/lang/Class;)V", "jc_jmx_stdmbean_init", "void", "i64", "i64", "i64")
	inst(sm, "<init>", "(Ljava/lang/Object;Ljava/lang/Class;Z)V", "jc_jmx_stdmbean_init_mx", "void", "i64", "i64", "i64", "i32")
	inst(sm, "setImplementation", "(Ljava/lang/Object;)V", "jc_jmx_stdmbean_setImpl", "void", "i64", "i64")
	inst(sm, "getImplementation", "()Ljava/lang/Object;", "jc_jmx_stdmbean_getImpl", "i64", "i64")
	inst(sm, "getMBeanInterface", "()Ljava/lang/Class;", "jc_jmx_stdmbean_getIface", "i64", "i64")
	inst(sm, "getImplementationClass", "()Ljava/lang/Class;", "jc_jmx_stdmbean_getImplClass", "i64", "i64")
	inst(sm, "getAttribute", "(Ljava/lang/String;)Ljava/lang/Object;", "jc_jmx_stdmbean_getAttribute", "i64", "i64", "i64")
	inst(sm, "setAttribute", "(Ljavax/management/Attribute;)V", "jc_jmx_stdmbean_setAttribute", "void", "i64", "i64")
	inst(sm, "getAttributes", "([Ljava/lang/String;)Ljavax/management/AttributeList;", "jc_jmx_stdmbean_getAttributes", "i64", "i64", "i64")
	inst(sm, "setAttributes", "(Ljavax/management/AttributeList;)Ljavax/management/AttributeList;", "jc_jmx_stdmbean_setAttributes", "i64", "i64", "i64")
	inst(sm, "invoke", "(Ljava/lang/String;[Ljava/lang/Object;[Ljava/lang/String;)Ljava/lang/Object;", "jc_jmx_stdmbean_invoke", "i64", "i64", "i64", "i64", "i64")
	inst(sm, "getMBeanInfo", "()Ljavax/management/MBeanInfo;", "jc_jmx_stdmbean_getMBeanInfo", "i64", "i64")
	inst(sm, "preRegister", "(Ljavax/management/MBeanServer;Ljavax/management/ObjectName;)Ljavax/management/ObjectName;", "jc_jmx_mbeanreg_preRegister", "i64", "i64", "i64", "i64")
	inst(sm, "postRegister", "(Ljava/lang/Boolean;)V", "jc_jmx_mbeanreg_postRegister", "void", "i64", "i64")
	inst(sm, "preDeregister", "()V", "jc_jmx_mbeanreg_preDeregister", "void", "i64")
	inst(sm, "postDeregister", "()V", "jc_jmx_mbeanreg_postDeregister", "void", "i64")

	// Notifications. java.util.EventObject is registered by beans.go so the
	// beans and JMX runtime paths share one field layout and method mapping.
	no := "javax/management/Notification"
	inst(no, "<init>", "(Ljava/lang/String;Ljava/lang/Object;J)V", "jc_jmx_notif_init", "void", "i64", "i64", "i64", "i64")
	inst(no, "<init>", "(Ljava/lang/String;Ljava/lang/Object;JLjava/lang/String;)V", "jc_jmx_notif_init_msg", "void", "i64", "i64", "i64", "i64", "i64")
	inst(no, "<init>", "(Ljava/lang/String;Ljava/lang/Object;JJ)V", "jc_jmx_notif_init_seq", "void", "i64", "i64", "i64", "i64", "i64")
	inst(no, "<init>", "(Ljava/lang/String;Ljava/lang/Object;JJLjava/lang/String;)V", "jc_jmx_notif_init_seq_msg", "void", "i64", "i64", "i64", "i64", "i64", "i64")
	inst(no, "setSource", "(Ljava/lang/Object;)V", "jc_jmx_event_setSource", "void", "i64", "i64")
	inst(no, "getSource", "()Ljava/lang/Object;", "jc_jmx_event_getSource", "i64", "i64")
	inst(no, "getSequenceNumber", "()J", "jc_jmx_notif_getSeq", "i64", "i64")
	inst(no, "setSequenceNumber", "(J)V", "jc_jmx_notif_setSeq", "void", "i64", "i64")
	inst(no, "getType", "()Ljava/lang/String;", "jc_jmx_notif_getType", "i64", "i64")
	inst(no, "getTimeStamp", "()J", "jc_jmx_notif_getTime", "i64", "i64")
	inst(no, "setTimeStamp", "(J)V", "jc_jmx_notif_setTime", "void", "i64", "i64")
	inst(no, "getMessage", "()Ljava/lang/String;", "jc_jmx_notif_getMsg", "i64", "i64")
	inst(no, "getUserData", "()Ljava/lang/Object;", "jc_jmx_notif_getUserData", "i64", "i64")
	inst(no, "setUserData", "(Ljava/lang/Object;)V", "jc_jmx_notif_setUserData", "void", "i64", "i64")
	inst(no, "toString", "()Ljava/lang/String;", "jc_jmx_notif_toString", "i64", "i64")
	acn := "javax/management/AttributeChangeNotification"
	inst(acn, "<init>", "(Ljava/lang/Object;JJLjava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/Object;Ljava/lang/Object;)V", "jc_jmx_acn_init", "void", "i64", "i64", "i64", "i64", "i64", "i64", "i64", "i64", "i64")
	inst(acn, "getAttributeName", "()Ljava/lang/String;", "jc_jmx_acn_getName", "i64", "i64")
	inst(acn, "getAttributeType", "()Ljava/lang/String;", "jc_jmx_acn_getType", "i64", "i64")
	inst(acn, "getOldValue", "()Ljava/lang/Object;", "jc_jmx_acn_getOld", "i64", "i64")
	inst(acn, "getNewValue", "()Ljava/lang/Object;", "jc_jmx_acn_getNew", "i64", "i64")
	nbs := "javax/management/NotificationBroadcasterSupport"
	for _, owner := range []string{nbs, "javax/management/NotificationBroadcaster", "javax/management/NotificationEmitter"} {
		inst(owner, "addNotificationListener", "(Ljavax/management/NotificationListener;Ljavax/management/NotificationFilter;Ljava/lang/Object;)V", "jc_jmx_nbs_add", "void", "i64", "i64", "i64", "i64")
		inst(owner, "removeNotificationListener", "(Ljavax/management/NotificationListener;)V", "jc_jmx_nbs_remove", "void", "i64", "i64")
		inst(owner, "removeNotificationListener", "(Ljavax/management/NotificationListener;Ljavax/management/NotificationFilter;Ljava/lang/Object;)V", "jc_jmx_nbs_remove_all", "void", "i64", "i64", "i64", "i64")
		inst(owner, "getNotificationInfo", "()[Ljavax/management/MBeanNotificationInfo;", "jc_jmx_nbs_getInfo", "i64", "i64")
		inst(owner, "sendNotification", "(Ljavax/management/Notification;)V", "jc_jmx_nbs_send", "void", "i64", "i64")
	}
	inst(nbs, "<init>", "()V", "jc_jmx_nbs_init", "void", "i64")
	inst(nbs, "<init>", "(Ljava/util/concurrent/Executor;)V", "jc_jmx_nbs_init_exec", "void", "i64", "i64")
	inst(nbs, "<init>", "([Ljavax/management/MBeanNotificationInfo;)V", "jc_jmx_nbs_init_info", "void", "i64", "i64")
	inst(nbs, "<init>", "(Ljava/util/concurrent/Executor;[Ljavax/management/MBeanNotificationInfo;)V", "jc_jmx_nbs_init_exec_info", "void", "i64", "i64", "i64")
	nfs := "javax/management/NotificationFilterSupport"
	inst(nfs, "<init>", "()V", "jc_jmx_nfs_init", "void", "i64")
	inst(nfs, "isNotificationEnabled", "(Ljavax/management/Notification;)Z", "jc_jmx_nfs_enabled", "i32", "i64", "i64")
	inst(nfs, "enableType", "(Ljava/lang/String;)V", "jc_jmx_nfs_enable", "void", "i64", "i64")
	inst(nfs, "disableType", "(Ljava/lang/String;)V", "jc_jmx_nfs_disable", "void", "i64", "i64")
	inst(nfs, "disableAllTypes", "()V", "jc_jmx_nfs_disableAll", "void", "i64")
	inst(nfs, "getEnabledTypes", "()Ljava/util/Vector;", "jc_jmx_nfs_getTypes", "i64", "i64")

	// MBeanServer / MBeanServerConnection.
	serverMethods := []struct {
		name, desc, sym, ret string
		params               []string
	}{
		{"createMBean", "(Ljava/lang/String;Ljavax/management/ObjectName;)Ljavax/management/ObjectInstance;", "jc_jmx_mbs_create_2", "i64", []string{"i64", "i64", "i64"}},
		{"createMBean", "(Ljava/lang/String;Ljavax/management/ObjectName;Ljavax/management/ObjectName;)Ljavax/management/ObjectInstance;", "jc_jmx_mbs_create_3", "i64", []string{"i64", "i64", "i64", "i64"}},
		{"createMBean", "(Ljava/lang/String;Ljavax/management/ObjectName;[Ljava/lang/Object;[Ljava/lang/String;)Ljavax/management/ObjectInstance;", "jc_jmx_mbs_create_args", "i64", []string{"i64", "i64", "i64", "i64", "i64"}},
		{"createMBean", "(Ljava/lang/String;Ljavax/management/ObjectName;Ljavax/management/ObjectName;[Ljava/lang/Object;[Ljava/lang/String;)Ljavax/management/ObjectInstance;", "jc_jmx_mbs_create_loader_args", "i64", []string{"i64", "i64", "i64", "i64", "i64", "i64"}},
		{"unregisterMBean", "(Ljavax/management/ObjectName;)V", "jc_jmx_mbs_unregister", "void", []string{"i64", "i64"}},
		{"getObjectInstance", "(Ljavax/management/ObjectName;)Ljavax/management/ObjectInstance;", "jc_jmx_mbs_getObjectInstance", "i64", []string{"i64", "i64"}},
		{"queryMBeans", "(Ljavax/management/ObjectName;Ljavax/management/QueryExp;)Ljava/util/Set;", "jc_jmx_mbs_queryMBeans", "i64", []string{"i64", "i64", "i64"}},
		{"queryNames", "(Ljavax/management/ObjectName;Ljavax/management/QueryExp;)Ljava/util/Set;", "jc_jmx_mbs_queryNames", "i64", []string{"i64", "i64", "i64"}},
		{"isRegistered", "(Ljavax/management/ObjectName;)Z", "jc_jmx_mbs_isRegistered", "i32", []string{"i64", "i64"}},
		{"getMBeanCount", "()Ljava/lang/Integer;", "jc_jmx_mbs_getMBeanCount", "i64", []string{"i64"}},
		{"getAttribute", "(Ljavax/management/ObjectName;Ljava/lang/String;)Ljava/lang/Object;", "jc_jmx_mbs_getAttribute", "i64", []string{"i64", "i64", "i64"}},
		{"getAttributes", "(Ljavax/management/ObjectName;[Ljava/lang/String;)Ljavax/management/AttributeList;", "jc_jmx_mbs_getAttributes", "i64", []string{"i64", "i64", "i64"}},
		{"setAttribute", "(Ljavax/management/ObjectName;Ljavax/management/Attribute;)V", "jc_jmx_mbs_setAttribute", "void", []string{"i64", "i64", "i64"}},
		{"setAttributes", "(Ljavax/management/ObjectName;Ljavax/management/AttributeList;)Ljavax/management/AttributeList;", "jc_jmx_mbs_setAttributes", "i64", []string{"i64", "i64", "i64"}},
		{"invoke", "(Ljavax/management/ObjectName;Ljava/lang/String;[Ljava/lang/Object;[Ljava/lang/String;)Ljava/lang/Object;", "jc_jmx_mbs_invoke", "i64", []string{"i64", "i64", "i64", "i64", "i64"}},
		{"getDefaultDomain", "()Ljava/lang/String;", "jc_jmx_mbs_getDefaultDomain", "i64", []string{"i64"}},
		{"getDomains", "()[Ljava/lang/String;", "jc_jmx_mbs_getDomains", "i64", []string{"i64"}},
		{"addNotificationListener", "(Ljavax/management/ObjectName;Ljavax/management/NotificationListener;Ljavax/management/NotificationFilter;Ljava/lang/Object;)V", "jc_jmx_mbs_addListener", "void", []string{"i64", "i64", "i64", "i64", "i64"}},
		{"addNotificationListener", "(Ljavax/management/ObjectName;Ljavax/management/ObjectName;Ljavax/management/NotificationFilter;Ljava/lang/Object;)V", "jc_jmx_mbs_addListener_name", "void", []string{"i64", "i64", "i64", "i64", "i64"}},
		{"removeNotificationListener", "(Ljavax/management/ObjectName;Ljavax/management/ObjectName;)V", "jc_jmx_mbs_removeListener_name", "void", []string{"i64", "i64", "i64"}},
		{"removeNotificationListener", "(Ljavax/management/ObjectName;Ljavax/management/ObjectName;Ljavax/management/NotificationFilter;Ljava/lang/Object;)V", "jc_jmx_mbs_removeListener_name_all", "void", []string{"i64", "i64", "i64", "i64", "i64"}},
		{"removeNotificationListener", "(Ljavax/management/ObjectName;Ljavax/management/NotificationListener;)V", "jc_jmx_mbs_removeListener", "void", []string{"i64", "i64", "i64"}},
		{"removeNotificationListener", "(Ljavax/management/ObjectName;Ljavax/management/NotificationListener;Ljavax/management/NotificationFilter;Ljava/lang/Object;)V", "jc_jmx_mbs_removeListener_all", "void", []string{"i64", "i64", "i64", "i64", "i64"}},
		{"getMBeanInfo", "(Ljavax/management/ObjectName;)Ljavax/management/MBeanInfo;", "jc_jmx_mbs_getMBeanInfo", "i64", []string{"i64", "i64"}},
		{"isInstanceOf", "(Ljavax/management/ObjectName;Ljava/lang/String;)Z", "jc_jmx_mbs_isInstanceOf", "i32", []string{"i64", "i64", "i64"}},
		{"instantiate", "(Ljava/lang/String;)Ljava/lang/Object;", "jc_jmx_mbs_instantiate_1", "i64", []string{"i64", "i64"}},
		{"instantiate", "(Ljava/lang/String;Ljavax/management/ObjectName;)Ljava/lang/Object;", "jc_jmx_mbs_instantiate_loader", "i64", []string{"i64", "i64", "i64"}},
		{"instantiate", "(Ljava/lang/String;[Ljava/lang/Object;[Ljava/lang/String;)Ljava/lang/Object;", "jc_jmx_mbs_instantiate_args", "i64", []string{"i64", "i64", "i64", "i64"}},
		{"instantiate", "(Ljava/lang/String;Ljavax/management/ObjectName;[Ljava/lang/Object;[Ljava/lang/String;)Ljava/lang/Object;", "jc_jmx_mbs_instantiate_loader_args", "i64", []string{"i64", "i64", "i64", "i64", "i64"}},
		{"getClassLoaderFor", "(Ljavax/management/ObjectName;)Ljava/lang/ClassLoader;", "jc_jmx_mbs_getClassLoader", "i64", []string{"i64", "i64"}},
		{"getClassLoader", "(Ljavax/management/ObjectName;)Ljava/lang/ClassLoader;", "jc_jmx_mbs_getClassLoader", "i64", []string{"i64", "i64"}},
		{"getClassLoaderRepository", "()Ljavax/management/loading/ClassLoaderRepository;", "jc_jmx_mbs_getClassLoaderRepository", "i64", []string{"i64"}},
	}
	for _, owner := range []string{"javax/management/MBeanServer", "javax/management/MBeanServerConnection", "javax/management/remote/MBeanServerForwarder"} {
		for _, m := range serverMethods {
			inst(owner, m.name, m.desc, m.sym, m.ret, m.params...)
		}
	}
	inst("javax/management/MBeanServer", "registerMBean", "(Ljava/lang/Object;Ljavax/management/ObjectName;)Ljavax/management/ObjectInstance;",
		"jc_jmx_mbs_register", "i64", "i64", "i64", "i64")
	msf := "javax/management/MBeanServerFactory"
	stat(msf, "releaseMBeanServer", "(Ljavax/management/MBeanServer;)V", "jc_jmx_msf_release", "void", "i64")
	stat(msf, "createMBeanServer", "()Ljavax/management/MBeanServer;", "jc_jmx_msf_create_default", "i64")
	stat(msf, "createMBeanServer", "(Ljava/lang/String;)Ljavax/management/MBeanServer;", "jc_jmx_msf_create_domain", "i64", "i64")
	stat(msf, "newMBeanServer", "()Ljavax/management/MBeanServer;", "jc_jmx_msf_new_default", "i64")
	stat(msf, "newMBeanServer", "(Ljava/lang/String;)Ljavax/management/MBeanServer;", "jc_jmx_msf_new_domain", "i64", "i64")
	stat(msf, "findMBeanServer", "(Ljava/lang/String;)Ljava/util/ArrayList;", "jc_jmx_msf_find", "i64", "i64")
	stat(msf, "getClassLoaderRepository", "(Ljavax/management/MBeanServer;)Ljavax/management/loading/ClassLoaderRepository;", "jc_jmx_mbs_getClassLoaderRepository", "i64", "i64")
	// Delegate getters.
	for _, owner := range []string{"javax/management/MBeanServerDelegate", "javax/management/MBeanServerDelegateMBean"} {
		for _, m := range []struct{ name, sym string }{
			{"getMBeanServerId", "jc_jmx_mbsdel_getMBeanServerId"}, {"getSpecificationName", "jc_jmx_mbsdel_getSpecificationName"},
			{"getSpecificationVersion", "jc_jmx_mbsdel_getSpecificationVersion"}, {"getSpecificationVendor", "jc_jmx_mbsdel_getSpecificationVendor"},
			{"getImplementationName", "jc_jmx_mbsdel_getImplementationName"}, {"getImplementationVersion", "jc_jmx_mbsdel_getImplementationVersion"},
			{"getImplementationVendor", "jc_jmx_mbsdel_getImplementationVendor"},
		} {
			inst(owner, m.name, "()Ljava/lang/String;", m.sym, "i64", "i64")
		}
	}

	// JMX remote API.
	u := "javax/management/remote/JMXServiceURL"
	inst(u, "<init>", "(Ljava/lang/String;)V", "jc_jmx_jmxurl_init_str", "void", "i64", "i64")
	inst(u, "<init>", "(Ljava/lang/String;Ljava/lang/String;I)V", "jc_jmx_jmxurl_init_parts", "void", "i64", "i64", "i64", "i32")
	inst(u, "<init>", "(Ljava/lang/String;Ljava/lang/String;ILjava/lang/String;)V", "jc_jmx_jmxurl_init_parts_path", "void", "i64", "i64", "i64", "i32", "i64")
	inst(u, "getProtocol", "()Ljava/lang/String;", "jc_jmx_jmxurl_getProtocol", "i64", "i64")
	inst(u, "getHost", "()Ljava/lang/String;", "jc_jmx_jmxurl_getHost", "i64", "i64")
	inst(u, "getPort", "()I", "jc_jmx_jmxurl_getPort", "i32", "i64")
	inst(u, "getURLPath", "()Ljava/lang/String;", "jc_jmx_jmxurl_getURLPath", "i64", "i64")
	inst(u, "toString", "()Ljava/lang/String;", "jc_jmx_jmxurl_toString", "i64", "i64")
	inst(u, "equals", "(Ljava/lang/Object;)Z", "jc_jmx_jmxurl_equals", "i32", "i64", "i64")
	inst(u, "hashCode", "()I", "jc_jmx_jmxurl_hashCode", "i32", "i64")
	stat("javax/management/remote/JMXConnectorServerFactory", "newJMXConnectorServer", "(Ljavax/management/remote/JMXServiceURL;Ljava/util/Map;Ljavax/management/MBeanServer;)Ljavax/management/remote/JMXConnectorServer;", "jc_jmx_connserverfactory_new", "i64", "i64", "i64", "i64")
	jcf := "javax/management/remote/JMXConnectorFactory"
	stat(jcf, "connect", "(Ljavax/management/remote/JMXServiceURL;)Ljavax/management/remote/JMXConnector;", "jc_jmx_connfactory_connect_1", "i64", "i64")
	stat(jcf, "connect", "(Ljavax/management/remote/JMXServiceURL;Ljava/util/Map;)Ljavax/management/remote/JMXConnector;", "jc_jmx_connfactory_connect_map", "i64", "i64", "i64")
	stat(jcf, "newJMXConnector", "(Ljavax/management/remote/JMXServiceURL;Ljava/util/Map;)Ljavax/management/remote/JMXConnector;", "jc_jmx_connfactory_new", "i64", "i64", "i64")
	for _, o := range []string{"javax/management/remote/JMXConnectorServer", "javax/management/remote/rmi/RMIConnectorServer", "javax/management/remote/JMXConnectorServerMBean"} {
		inst(o, "getMBeanServer", "()Ljavax/management/MBeanServer;", "jc_jmx_connserver_getMBeanServer", "i64", "i64")
		inst(o, "setMBeanServerForwarder", "(Ljavax/management/remote/MBeanServerForwarder;)V", "jc_jmx_connserver_setForwarder", "void", "i64", "i64")
		inst(o, "getConnectionIds", "()[Ljava/lang/String;", "jc_jmx_connserver_getConnectionIds", "i64", "i64")
		inst(o, "toJMXConnector", "(Ljava/util/Map;)Ljavax/management/remote/JMXConnector;", "jc_jmx_connserver_toConnector", "i64", "i64", "i64")
		inst(o, "getNotificationInfo", "()[Ljavax/management/MBeanNotificationInfo;", "jc_jmx_nbs_getInfo", "i64", "i64")
		inst(o, "preRegister", "(Ljavax/management/MBeanServer;Ljavax/management/ObjectName;)Ljavax/management/ObjectName;", "jc_jmx_mbeanreg_preRegister", "i64", "i64", "i64", "i64")
		inst(o, "postRegister", "(Ljava/lang/Boolean;)V", "jc_jmx_mbeanreg_postRegister", "void", "i64", "i64")
		inst(o, "preDeregister", "()V", "jc_jmx_mbeanreg_preDeregister", "void", "i64")
		inst(o, "postDeregister", "()V", "jc_jmx_mbeanreg_postDeregister", "void", "i64")
		inst(o, "start", "()V", "jc_jmx_connserver_start", "void", "i64")
		inst(o, "stop", "()V", "jc_jmx_connserver_stop", "void", "i64")
		inst(o, "isActive", "()Z", "jc_jmx_connserver_isActive", "i32", "i64")
		inst(o, "getAddress", "()Ljavax/management/remote/JMXServiceURL;", "jc_jmx_connserver_getAddress", "i64", "i64")
		inst(o, "getAttributes", "()Ljava/util/Map;", "jc_jmx_connserver_getAttributes", "i64", "i64")
	}
	inst("javax/management/remote/JMXConnectorServer", "<init>", "()V", "jc_jmx_connserver_init", "void", "i64")
	inst("javax/management/remote/JMXConnectorServer", "<init>", "(Ljavax/management/MBeanServer;)V", "jc_jmx_connserver_init_mbs", "void", "i64", "i64")
	inst("javax/management/remote/rmi/RMIConnectorServer", "<init>", "(Ljavax/management/remote/JMXServiceURL;Ljava/util/Map;)V", "jc_jmx_rmiserver_init", "void", "i64", "i64", "i64")
	inst("javax/management/remote/rmi/RMIConnectorServer", "<init>", "(Ljavax/management/remote/JMXServiceURL;Ljava/util/Map;Ljavax/management/MBeanServer;)V", "jc_jmx_rmiserver_init_mbs", "void", "i64", "i64", "i64", "i64")
	for _, o := range []string{"javax/management/remote/rmi/RMIConnector", "javax/management/remote/JMXConnector", "javax/management/remote/JMXAddressable"} {
		inst(o, "connect", "()V", "jc_jmx_connector_connect", "void", "i64")
		inst(o, "connect", "(Ljava/util/Map;)V", "jc_jmx_connector_connect_map", "void", "i64", "i64")
		inst(o, "getConnectionId", "()Ljava/lang/String;", "jc_jmx_connector_getConnectionId", "i64", "i64")
		inst(o, "getMBeanServerConnection", "()Ljavax/management/MBeanServerConnection;", "jc_jmx_connector_getConnection", "i64", "i64")
		inst(o, "getMBeanServerConnection", "(Ljavax/security/auth/Subject;)Ljavax/management/MBeanServerConnection;", "jc_jmx_connector_getConnection_subject", "i64", "i64", "i64")
		inst(o, "close", "()V", "jc_jmx_connector_close", "void", "i64")
		inst(o, "addConnectionNotificationListener", "(Ljavax/management/NotificationListener;Ljavax/management/NotificationFilter;Ljava/lang/Object;)V", "jc_jmx_connector_addListener", "void", "i64", "i64", "i64", "i64")
		inst(o, "removeConnectionNotificationListener", "(Ljavax/management/NotificationListener;)V", "jc_jmx_connector_removeListener", "void", "i64", "i64")
		inst(o, "removeConnectionNotificationListener", "(Ljavax/management/NotificationListener;Ljavax/management/NotificationFilter;Ljava/lang/Object;)V", "jc_jmx_connector_removeListener_all", "void", "i64", "i64", "i64", "i64")
		inst(o, "getAddress", "()Ljavax/management/remote/JMXServiceURL;", "jc_jmx_connector_getAddress", "i64", "i64")
		inst(o, "toString", "()Ljava/lang/String;", "jc_jmx_connector_toString", "i64", "i64")
	}
	inst("javax/management/remote/rmi/RMIConnector", "<init>", "(Ljavax/management/remote/JMXServiceURL;Ljava/util/Map;)V", "jc_jmx_rmiconnector_init", "void", "i64", "i64", "i64")
	inst("javax/management/remote/rmi/RMIConnector", "<init>", "(Ljavax/management/remote/rmi/RMIServer;Ljava/util/Map;)V", "jc_jmx_rmiconnector_init_server", "void", "i64", "i64", "i64")

	// Platform MXBeans and ManagementFactory.
	mf := "java/lang/management/ManagementFactory"
	for _, m := range []struct {
		name, ret string
		id        int
	}{
		{"getClassLoadingMXBean", "ClassLoadingMXBean", 0}, {"getMemoryMXBean", "MemoryMXBean", 1},
		{"getThreadMXBean", "ThreadMXBean", 2}, {"getRuntimeMXBean", "RuntimeMXBean", 3},
		{"getOperatingSystemMXBean", "OperatingSystemMXBean", 4}, {"getCompilationMXBean", "CompilationMXBean", 5},
	} {
		stat(mf, m.name, "()Ljava/lang/management/"+m.ret+";", "jc_mgmt_mf_get", "i64", "i32")
		intrinsics[intKey(mf, m.name, "()Ljava/lang/management/"+m.ret+";")].Extra = []string{fmt.Sprintf("i32 %d", m.id)}
		intrinsics[intKey(mf, m.name, "()Ljava/lang/management/"+m.ret+";")].Params = []string{"i32"}
	}
	stat(mf, "getMemoryPoolMXBeans", "()Ljava/util/List;", "jc_mgmt_mf_pools", "i64")
	stat(mf, "getMemoryManagerMXBeans", "()Ljava/util/List;", "jc_mgmt_mf_managers", "i64")
	stat(mf, "getGarbageCollectorMXBeans", "()Ljava/util/List;", "jc_mgmt_mf_gcs", "i64")
	stat(mf, "getPlatformMBeanServer", "()Ljavax/management/MBeanServer;", "jc_mgmt_mf_platform_server", "i64")
	stat(mf, "newPlatformMXBeanProxy", "(Ljavax/management/MBeanServerConnection;Ljava/lang/String;Ljava/lang/Class;)Ljava/lang/Object;", "jc_mgmt_mf_proxy", "i64", "i64", "i64", "i64")
	stat(mf, "getPlatformMXBean", "(Ljava/lang/Class;)Ljava/lang/management/PlatformManagedObject;", "jc_mgmt_mf_bean", "i64", "i64")
	stat(mf, "getPlatformMXBeans", "(Ljava/lang/Class;)Ljava/util/List;", "jc_mgmt_mf_beans", "i64", "i64")
	stat(mf, "getPlatformMXBean", "(Ljavax/management/MBeanServerConnection;Ljava/lang/Class;)Ljava/lang/management/PlatformManagedObject;", "jc_mgmt_mf_conn_bean", "i64", "i64", "i64")
	stat(mf, "getPlatformMXBeans", "(Ljavax/management/MBeanServerConnection;Ljava/lang/Class;)Ljava/util/List;", "jc_mgmt_mf_conn_beans", "i64", "i64", "i64")
	stat(mf, "getPlatformManagementInterfaces", "()Ljava/util/Set;", "jc_mgmt_mf_interfaces", "i64")
	for _, o := range []string{"java/lang/management/PlatformManagedObject",
		"java/lang/management/RuntimeMXBean", "java/lang/management/MemoryMXBean", "java/lang/management/MemoryPoolMXBean",
		"java/lang/management/MemoryManagerMXBean", "java/lang/management/ThreadMXBean", "java/lang/management/ClassLoadingMXBean",
		"java/lang/management/GarbageCollectorMXBean", "java/lang/management/OperatingSystemMXBean",
		"java/lang/management/CompilationMXBean", "java/lang/management/BufferPoolMXBean",
		"com/sun/management/OperatingSystemMXBean", "com/sun/management/ThreadMXBean",
		"com/sun/management/GarbageCollectorMXBean", "com/sun/management/HotSpotDiagnosticMXBean"} {
		inst(o, "getObjectName", "()Ljavax/management/ObjectName;", "jc_mgmt_getObjectName", "i64", "i64")
	}
	rtx := "java/lang/management/RuntimeMXBean"
	for _, m := range []struct{ name, desc, sym, ret string }{
		{"getPid", "()J", "jc_mgmt_runtime_pid", "i64"}, {"getName", "()Ljava/lang/String;", "jc_mgmt_runtime_name", "i64"},
		{"getVmName", "()Ljava/lang/String;", "jc_mgmt_runtime_vmName", "i64"}, {"getVmVendor", "()Ljava/lang/String;", "jc_mgmt_runtime_vmVendor", "i64"},
		{"getVmVersion", "()Ljava/lang/String;", "jc_mgmt_runtime_vmVersion", "i64"}, {"getSpecName", "()Ljava/lang/String;", "jc_mgmt_runtime_specName", "i64"},
		{"getSpecVendor", "()Ljava/lang/String;", "jc_mgmt_runtime_specVendor", "i64"}, {"getSpecVersion", "()Ljava/lang/String;", "jc_mgmt_runtime_specVersion", "i64"},
		{"getManagementSpecVersion", "()Ljava/lang/String;", "jc_mgmt_runtime_mgmtSpecVersion", "i64"},
		{"getClassPath", "()Ljava/lang/String;", "jc_mgmt_runtime_classPath", "i64"}, {"getLibraryPath", "()Ljava/lang/String;", "jc_mgmt_runtime_libraryPath", "i64"},
		{"isBootClassPathSupported", "()Z", "jc_mgmt_runtime_bootSupported", "i32"}, {"getBootClassPath", "()Ljava/lang/String;", "jc_mgmt_runtime_bootClassPath", "i64"},
		{"getInputArguments", "()Ljava/util/List;", "jc_mgmt_runtime_args", "i64"}, {"getUptime", "()J", "jc_mgmt_runtime_uptime", "i64"},
		{"getStartTime", "()J", "jc_mgmt_runtime_startTime", "i64"}, {"getSystemProperties", "()Ljava/util/Map;", "jc_mgmt_runtime_props", "i64"},
	} {
		inst(rtx, m.name, m.desc, m.sym, m.ret, "i64")
	}
	mmx := "java/lang/management/MemoryMXBean"
	for _, m := range []struct{ name, desc, sym, ret string }{
		{"getObjectPendingFinalizationCount", "()I", "jc_mgmt_memory_pendingFinal", "i32"},
		{"getHeapMemoryUsage", "()Ljava/lang/management/MemoryUsage;", "jc_mgmt_memory_heap", "i64"},
		{"getNonHeapMemoryUsage", "()Ljava/lang/management/MemoryUsage;", "jc_mgmt_memory_nonheap", "i64"},
		{"isVerbose", "()Z", "jc_mgmt_memory_isVerbose", "i32"}, {"setVerbose", "(Z)V", "jc_mgmt_memory_setVerbose", "void"},
		{"gc", "()V", "jc_mgmt_memory_gc", "void"},
	} {
		params := []string{"i64"}
		if m.name == "setVerbose" {
			params = append(params, "i32")
		}
		inst(mmx, m.name, m.desc, m.sym, m.ret, params...)
	}
	mu := "java/lang/management/MemoryUsage"
	inst(mu, "<init>", "(JJJJ)V", "jc_mgmt_memusage_init", "void", "i64", "i64", "i64", "i64", "i64")
	for _, m := range []struct{ n, s string }{
		{"getInit", "jc_mgmt_memusage_getInit"}, {"getUsed", "jc_mgmt_memusage_getUsed"},
		{"getCommitted", "jc_mgmt_memusage_getCommitted"}, {"getMax", "jc_mgmt_memusage_getMax"},
	} {
		inst(mu, m.n, "()J", m.s, "i64", "i64")
	}
	inst(mu, "toString", "()Ljava/lang/String;", "jc_mgmt_memusage_toString", "i64", "i64")
	stat(mu, "from", "(Ljavax/management/openmbean/CompositeData;)Ljava/lang/management/MemoryUsage;", "jc_mgmt_memusage_from", "i64", "i64")
	mni := "java/lang/management/MemoryNotificationInfo"
	inst(mni, "<init>", "(Ljava/lang/String;Ljava/lang/management/MemoryUsage;J)V", "jc_mgmt_mni_init", "void", "i64", "i64", "i64", "i64")
	inst(mni, "<init>", "(Ljavax/management/openmbean/CompositeData;)V", "jc_mgmt_mni_init_cd", "void", "i64", "i64")
	inst(mni, "getPoolName", "()Ljava/lang/String;", "jc_mgmt_mni_pool", "i64", "i64")
	inst(mni, "getUsage", "()Ljava/lang/management/MemoryUsage;", "jc_mgmt_mni_usage", "i64", "i64")
	inst(mni, "getCount", "()J", "jc_mgmt_mni_count", "i64", "i64")
	stat(mni, "from", "(Ljavax/management/openmbean/CompositeData;)Ljava/lang/management/MemoryNotificationInfo;", "jc_mgmt_mni_from", "i64", "i64")
	mt := "java/lang/management/MemoryType"
	stat(mt, "values", "()[Ljava/lang/management/MemoryType;", "jc_mgmt_memory_type_values", "i64")
	stat(mt, "valueOf", "(Ljava/lang/String;)Ljava/lang/management/MemoryType;", "jc_mgmt_memory_type_valueOf", "i64", "i64")
	inst(mt, "toString", "()Ljava/lang/String;", "jc_mgmt_memory_type_toString", "i64", "i64")

	mp := "java/lang/management/MemoryPoolMXBean"
	for _, m := range []struct{ name, desc, sym, ret string }{
		{"getName", "()Ljava/lang/String;", "jc_mgmt_pool_name", "i64"}, {"getType", "()Ljava/lang/management/MemoryType;", "jc_mgmt_pool_type", "i64"},
		{"getUsage", "()Ljava/lang/management/MemoryUsage;", "jc_mgmt_pool_usage", "i64"}, {"getPeakUsage", "()Ljava/lang/management/MemoryUsage;", "jc_mgmt_pool_peakUsage", "i64"},
		{"resetPeakUsage", "()V", "jc_mgmt_pool_resetPeak", "void"}, {"isValid", "()Z", "jc_mgmt_pool_valid", "i32"},
		{"getMemoryManagerNames", "()[Ljava/lang/String;", "jc_mgmt_pool_managerNames", "i64"},
		{"getUsageThreshold", "()J", "jc_mgmt_pool_usageThreshold", "i64"}, {"setUsageThreshold", "(J)V", "jc_mgmt_pool_setUsageThreshold", "void"},
		{"isUsageThresholdExceeded", "()Z", "jc_mgmt_pool_usageExceeded", "i32"}, {"getUsageThresholdCount", "()J", "jc_mgmt_pool_usageThresholdCount", "i64"},
		{"isUsageThresholdSupported", "()Z", "jc_mgmt_pool_usageThresholdSupported", "i32"},
		{"getCollectionUsageThreshold", "()J", "jc_mgmt_pool_collThreshold", "i64"}, {"setCollectionUsageThreshold", "(J)V", "jc_mgmt_pool_setCollThreshold", "void"},
		{"isCollectionUsageThresholdExceeded", "()Z", "jc_mgmt_pool_collExceeded", "i32"}, {"getCollectionUsageThresholdCount", "()J", "jc_mgmt_pool_collThresholdCount", "i64"},
		{"getCollectionUsage", "()Ljava/lang/management/MemoryUsage;", "jc_mgmt_pool_collectionUsage", "i64"},
		{"isCollectionUsageThresholdSupported", "()Z", "jc_mgmt_pool_collThresholdSupported", "i32"},
	} {
		params := []string{"i64"}
		if m.name == "setUsageThreshold" || m.name == "setCollectionUsageThreshold" {
			params = append(params, "i64")
		}
		inst(mp, m.name, m.desc, m.sym, m.ret, params...)
	}
	for _, owner := range []string{"java/lang/management/MemoryManagerMXBean", "java/lang/management/GarbageCollectorMXBean"} {
		inst(owner, "getName", "()Ljava/lang/String;", "jc_mgmt_manager_name", "i64", "i64")
		inst(owner, "isValid", "()Z", "jc_mgmt_manager_valid", "i32", "i64")
		inst(owner, "getMemoryPoolNames", "()[Ljava/lang/String;", "jc_mgmt_manager_poolNames", "i64", "i64")
		if owner == "java/lang/management/GarbageCollectorMXBean" {
			inst(owner, "getCollectionCount", "()J", "jc_mgmt_gc_count", "i64", "i64")
			inst(owner, "getCollectionTime", "()J", "jc_mgmt_gc_time", "i64", "i64")
		}
	}
	inst("com/sun/management/GarbageCollectorMXBean", "getLastGcInfo", "()Lcom/sun/management/GcInfo;", "jc_mgmt_gc_lastInfo", "i64", "i64")
	gci := "com/sun/management/GcInfo"
	inst(gci, "getId", "()J", "jc_mgmt_gcinfo_id", "i64", "i64")
	inst(gci, "getStartTime", "()J", "jc_mgmt_gcinfo_start", "i64", "i64")
	inst(gci, "getEndTime", "()J", "jc_mgmt_gcinfo_end", "i64", "i64")
	inst(gci, "getDuration", "()J", "jc_mgmt_gcinfo_duration", "i64", "i64")
	inst(gci, "getMemoryUsageBeforeGc", "()Ljava/util/Map;", "jc_mgmt_gcinfo_before", "i64", "i64")
	inst(gci, "getMemoryUsageAfterGc", "()Ljava/util/Map;", "jc_mgmt_gcinfo_after", "i64", "i64")
	stat(gci, "from", "(Ljavax/management/openmbean/CompositeData;)Lcom/sun/management/GcInfo;", "jc_mgmt_gcinfo_from", "i64", "i64")
	for _, m := range []struct{ n, d, s string }{
		{"containsKey", "(Ljava/lang/String;)Z", "jc_mgmt_gcinfo_containsKey"},
		{"containsValue", "(Ljava/lang/Object;)Z", "jc_mgmt_gcinfo_containsValue"},
		{"get", "(Ljava/lang/String;)Ljava/lang/Object;", "jc_mgmt_gcinfo_get"},
		{"getAll", "([Ljava/lang/String;)[Ljava/lang/Object;", "jc_mgmt_gcinfo_getAll"},
		{"getCompositeType", "()Ljavax/management/openmbean/CompositeType;", "jc_mgmt_gcinfo_compositeType"},
		{"equals", "(Ljava/lang/Object;)Z", "jc_mgmt_gcinfo_equals"},
		{"hashCode", "()I", "jc_mgmt_gcinfo_hashCode"},
		{"toString", "()Ljava/lang/String;", "jc_mgmt_gcinfo_toString"},
		{"values", "()Ljava/util/Collection;", "jc_mgmt_gcinfo_values"},
		{"toCompositeData", "(Ljavax/management/openmbean/CompositeType;)Ljavax/management/openmbean/CompositeData;", "jc_mgmt_gcinfo_toCompositeData"},
	} {
		ret := "i64"
		if m.n == "containsKey" || m.n == "containsValue" || m.n == "equals" {
			ret = "i32"
		} else if m.n == "hashCode" {
			ret = "i32"
		}
		params := []string{"i64"}
		switch m.n {
		case "containsKey", "containsValue", "get", "getAll", "toCompositeData":
			params = append(params, "i64")
		}
		inst(gci, m.n, m.d, m.s, ret, params...)
	}

	tmx := "java/lang/management/ThreadMXBean"
	inst(tmx, "getThreadCount", "()I", "jc_mgmt_bean_threadCount", "i32", "i64")
	inst(tmx, "getPeakThreadCount", "()I", "jc_mgmt_bean_threadPeak", "i32", "i64")
	inst(tmx, "getTotalStartedThreadCount", "()J", "jc_mgmt_bean_threadTotal", "i64", "i64")
	inst(tmx, "getDaemonThreadCount", "()I", "jc_mgmt_bean_threadDaemon", "i32", "i64")
	inst(tmx, "getAllThreadIds", "()[J", "jc_mgmt_bean_threadAllIds", "i64", "i64")
	inst(tmx, "getThreadInfo", "(J)Ljava/lang/management/ThreadInfo;", "jc_mgmt_thread_info_1", "i64", "i64", "i64", "i32")
	intrinsics[intKey(tmx, "getThreadInfo", "(J)Ljava/lang/management/ThreadInfo;")].Extra = []string{"i32 -1"}
	inst(tmx, "getThreadInfo", "([J)[Ljava/lang/management/ThreadInfo;", "jc_mgmt_thread_info_arr", "i64", "i64", "i64", "i32")
	intrinsics[intKey(tmx, "getThreadInfo", "([J)[Ljava/lang/management/ThreadInfo;")].Extra = []string{"i32 -1"}
	inst(tmx, "getThreadInfo", "(JI)Ljava/lang/management/ThreadInfo;", "jc_mgmt_thread_info_1", "i64", "i64", "i64", "i32")
	inst(tmx, "getThreadInfo", "([JI)[Ljava/lang/management/ThreadInfo;", "jc_mgmt_thread_info_arr", "i64", "i64", "i64", "i32")
	for _, m := range []struct{ name, desc, sym, ret string }{
		{"isThreadContentionMonitoringSupported", "()Z", "jc_mgmt_thread_contSupported", "i32"},
		{"isThreadContentionMonitoringEnabled", "()Z", "jc_mgmt_thread_contEnabled", "i32"},
		{"getCurrentThreadCpuTime", "()J", "jc_mgmt_thread_curCpuTime", "i64"},
		{"getCurrentThreadUserTime", "()J", "jc_mgmt_thread_curUserTime", "i64"},
		{"getThreadCpuTime", "(J)J", "jc_mgmt_thread_cpuTime", "i64"},
		{"getThreadUserTime", "(J)J", "jc_mgmt_thread_userTime", "i64"},
		{"isThreadCpuTimeSupported", "()Z", "jc_mgmt_thread_cpuSupported", "i32"},
		{"isCurrentThreadCpuTimeSupported", "()Z", "jc_mgmt_thread_cpuSupported", "i32"},
		{"isThreadCpuTimeEnabled", "()Z", "jc_mgmt_thread_cpuEnabled", "i32"},
		{"findMonitorDeadlockedThreads", "()[J", "jc_mgmt_thread_deadlocked", "i64"},
		{"findDeadlockedThreads", "()[J", "jc_mgmt_thread_deadlocked", "i64"},
		{"isObjectMonitorUsageSupported", "()Z", "jc_mgmt_thread_false", "i32"},
		{"isSynchronizerUsageSupported", "()Z", "jc_mgmt_thread_false", "i32"},
	} {
		params := []string{"i64"}
		if m.name == "getThreadCpuTime" || m.name == "getThreadUserTime" {
			params = append(params, "i64")
		}
		inst(tmx, m.name, m.desc, m.sym, m.ret, params...)
	}
	for _, m := range []struct{ name, desc, sym string }{
		{"setThreadContentionMonitoringEnabled", "(Z)V", "jc_mgmt_thread_setCont"},
		{"setThreadCpuTimeEnabled", "(Z)V", "jc_mgmt_thread_setCpu"},
	} {
		inst(tmx, m.name, m.desc, m.sym, "void", "i64", "i32")
	}
	inst(tmx, "resetPeakThreadCount", "()V", "jc_mgmt_bean_threadResetPeak", "void", "i64")
	inst(tmx, "getThreadInfo", "([JZZ)[Ljava/lang/management/ThreadInfo;", "jc_mgmt_thread_info_arr_dump", "i64", "i64", "i64", "i32", "i32", "i32")
	intrinsics[intKey(tmx, "getThreadInfo", "([JZZ)[Ljava/lang/management/ThreadInfo;")].Extra = []string{"i32 -1"}
	inst(tmx, "getThreadInfo", "([JZZI)[Ljava/lang/management/ThreadInfo;", "jc_mgmt_thread_info_arr_dump", "i64", "i64", "i64", "i32", "i32", "i32")
	inst(tmx, "dumpAllThreads", "(ZZ)[Ljava/lang/management/ThreadInfo;", "jc_mgmt_thread_dumpAll", "i64", "i64", "i32", "i32", "i32")
	intrinsics[intKey(tmx, "dumpAllThreads", "(ZZ)[Ljava/lang/management/ThreadInfo;")].Extra = []string{"i32 -1"}
	inst(tmx, "dumpAllThreads", "(ZZI)[Ljava/lang/management/ThreadInfo;", "jc_mgmt_thread_dumpAll", "i64", "i64", "i32", "i32", "i32")

	ti := "java/lang/management/ThreadInfo"
	for _, m := range []struct{ name, desc, sym, ret string }{
		{"getThreadId", "()J", "jc_mgmt_ti_getThreadId", "i64"}, {"getThreadName", "()Ljava/lang/String;", "jc_mgmt_ti_getThreadName", "i64"},
		{"getThreadState", "()Ljava/lang/Thread$State;", "jc_mgmt_ti_getThreadState", "i64"},
		{"getBlockedTime", "()J", "jc_mgmt_ti_getBlockedTime", "i64"}, {"getBlockedCount", "()J", "jc_mgmt_ti_getBlockedCount", "i64"},
		{"getWaitedTime", "()J", "jc_mgmt_ti_getWaitedTime", "i64"}, {"getWaitedCount", "()J", "jc_mgmt_ti_getWaitedCount", "i64"},
		{"getLockInfo", "()Ljava/lang/management/LockInfo;", "jc_mgmt_ti_getLockInfo", "i64"},
		{"getLockName", "()Ljava/lang/String;", "jc_mgmt_ti_getLockName", "i64"},
		{"getLockOwnerId", "()J", "jc_mgmt_ti_getLockOwnerId", "i64"},
		{"getLockOwnerName", "()Ljava/lang/String;", "jc_mgmt_ti_getLockOwnerName", "i64"},
		{"getStackTrace", "()[Ljava/lang/StackTraceElement;", "jc_mgmt_ti_getStackTrace", "i64"},
		{"isSuspended", "()Z", "jc_mgmt_ti_isSuspended", "i32"}, {"isInNative", "()Z", "jc_mgmt_ti_isInNative", "i32"},
		{"isDaemon", "()Z", "jc_mgmt_ti_isDaemon", "i32"}, {"getPriority", "()I", "jc_mgmt_ti_getPriority", "i32"},
		{"toString", "()Ljava/lang/String;", "jc_mgmt_ti_toString", "i64"},
		{"getLockedMonitors", "()[Ljava/lang/management/MonitorInfo;", "jc_mgmt_ti_emptyMonitors", "i64"},
		{"getLockedSynchronizers", "()[Ljava/lang/management/LockInfo;", "jc_mgmt_ti_emptyLocks", "i64"},
	} {
		inst(ti, m.name, m.desc, m.sym, m.ret, "i64")
	}
	stat(ti, "from", "(Ljavax/management/openmbean/CompositeData;)Ljava/lang/management/ThreadInfo;", "jc_mgmt_ti_from", "i64", "i64")
	for _, o := range []string{"java/lang/management/LockInfo", "java/lang/management/MonitorInfo"} {
		inst(o, "getClassName", "()Ljava/lang/String;", "jc_mgmt_lock_className", "i64", "i64")
		inst(o, "getIdentityHashCode", "()I", "jc_mgmt_lock_identityHashCode", "i32", "i64")
		inst(o, "toString", "()Ljava/lang/String;", "jc_mgmt_lock_toString", "i64", "i64")
	}
	stat("java/lang/management/LockInfo", "from", "(Ljavax/management/openmbean/CompositeData;)Ljava/lang/management/LockInfo;", "jc_mgmt_lock_from", "i64", "i64")
	stat("java/lang/management/MonitorInfo", "from", "(Ljavax/management/openmbean/CompositeData;)Ljava/lang/management/MonitorInfo;", "jc_mgmt_monitor_from", "i64", "i64")
	li := "java/lang/management/LockInfo"
	inst(li, "<init>", "(Ljava/lang/String;I)V", "jc_mgmt_lock_init", "void", "i64", "i64", "i32")
	mi2 := "java/lang/management/MonitorInfo"
	inst(mi2, "<init>", "(Ljava/lang/String;IILjava/lang/StackTraceElement;)V", "jc_mgmt_monitor_init", "void", "i64", "i64", "i32", "i32", "i64")
	inst(mi2, "getLockedStackDepth", "()I", "jc_mgmt_monitor_depth", "i32", "i64")
	inst(mi2, "getLockedStackFrame", "()Ljava/lang/StackTraceElement;", "jc_mgmt_monitor_frame", "i64", "i64")
	ts := "java/lang/Thread$State"
	stat(ts, "values", "()[Ljava/lang/Thread$State;", "jc_mgmt_thread_state_values", "i64")
	stat(ts, "valueOf", "(Ljava/lang/String;)Ljava/lang/Thread$State;", "jc_mgmt_thread_state_valueOf", "i64", "i64")
	add("java/lang/Thread", "getState", "()Ljava/lang/Thread$State;", &Intrinsic{Sym: "jc_mgmt_thread_obj_state", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: []string{"java/lang/Thread$State"}})

	// ClassLoading, Compilation, OS, HotSpot.
	cl := "java/lang/management/ClassLoadingMXBean"
	for _, m := range []struct{ name, desc, sym, ret string }{
		{"getTotalLoadedClassCount", "()J", "jc_mgmt_cl_totalLoaded", "i64"}, {"getLoadedClassCount", "()I", "jc_mgmt_cl_loaded", "i32"},
		{"getUnloadedClassCount", "()J", "jc_mgmt_cl_unloaded", "i64"}, {"isVerbose", "()Z", "jc_mgmt_cl_isVerbose", "i32"},
	} {
		inst(cl, m.name, m.desc, m.sym, m.ret, "i64")
	}
	inst(cl, "setVerbose", "(Z)V", "jc_mgmt_cl_setVerbose", "void", "i64", "i32")
	cm := "java/lang/management/CompilationMXBean"
	inst(cm, "getName", "()Ljava/lang/String;", "jc_mgmt_comp_name", "i64", "i64")
	inst(cm, "isCompilationTimeMonitoringSupported", "()Z", "jc_mgmt_comp_supported", "i32", "i64")
	inst(cm, "getTotalCompilationTime", "()J", "jc_mgmt_comp_time", "i64", "i64")
	os := "java/lang/management/OperatingSystemMXBean"
	for _, m := range []struct{ name, desc, sym, ret string }{
		{"getName", "()Ljava/lang/String;", "jc_mgmt_os_name", "i64"}, {"getArch", "()Ljava/lang/String;", "jc_mgmt_os_arch", "i64"},
		{"getVersion", "()Ljava/lang/String;", "jc_mgmt_os_version", "i64"}, {"getAvailableProcessors", "()I", "jc_mgmt_os_cpus", "i32"},
		{"getSystemLoadAverage", "()D", "jc_mgmt_os_loadAverage", "i64"},
	} {
		inst(os, m.name, m.desc, m.sym, m.ret, "i64")
	}
	cos := "com/sun/management/OperatingSystemMXBean"
	for _, m := range []struct{ name, sym string }{
		{"getCommittedVirtualMemorySize", "jc_mgmt_os_committed"}, {"getTotalSwapSpaceSize", "jc_mgmt_os_totalSwap"},
		{"getFreeSwapSpaceSize", "jc_mgmt_os_freeSwap"}, {"getProcessCpuTime", "jc_mgmt_os_processCpu"},
		{"getFreePhysicalMemorySize", "jc_mgmt_os_freeMemory"}, {"getFreeMemorySize", "jc_mgmt_os_freeMemory"},
		{"getTotalPhysicalMemorySize", "jc_mgmt_os_totalMemory"}, {"getTotalMemorySize", "jc_mgmt_os_totalMemory"},
		{"getSystemCpuLoad", "jc_mgmt_os_cpuLoad"}, {"getCpuLoad", "jc_mgmt_os_cpuLoad"}, {"getProcessCpuLoad", "jc_mgmt_os_cpuLoad"},
	} {
		ret := "i64"
		if len(m.name) > 4 && m.name[len(m.name)-5:] == "Load" {
			ret = "i64"
		}
		inst(cos, m.name, "()"+map[bool]string{true: "D", false: "J"}[m.name[len(m.name)-5:] == "Load" || m.name == "getSystemCpuLoad" || m.name == "getCpuLoad" || m.name == "getProcessCpuLoad"],
			m.sym, ret, "i64")
	}
	cth := "com/sun/management/ThreadMXBean"
	inst(cth, "getThreadCpuTime", "([J)[J", "jc_mgmt_thread_cpuTime_arr", "i64", "i64", "i64")
	inst(cth, "getThreadUserTime", "([J)[J", "jc_mgmt_thread_userTime_arr", "i64", "i64", "i64")
	inst(cth, "getTotalThreadAllocatedBytes", "()J", "jc_mgmt_thread_zero", "i64", "i64")
	inst(cth, "getCurrentThreadAllocatedBytes", "()J", "jc_mgmt_thread_zero", "i64", "i64")
	inst(cth, "getThreadAllocatedBytes", "(J)J", "jc_mgmt_thread_zero_id", "i64", "i64", "i64")
	inst(cth, "getThreadAllocatedBytes", "([J)[J", "jc_mgmt_thread_zero_arr", "i64", "i64", "i64")
	inst(cth, "isThreadAllocatedMemorySupported", "()Z", "jc_mgmt_thread_false", "i32", "i64")
	inst(cth, "isThreadAllocatedMemoryEnabled", "()Z", "jc_mgmt_thread_false", "i32", "i64")
	inst(cth, "setThreadAllocatedMemoryEnabled", "(Z)V", "", "void", "i64", "i32")

	hdx := "com/sun/management/HotSpotDiagnosticMXBean"
	inst(hdx, "getDiagnosticOptions", "()Ljava/util/List;", "jc_mgmt_hotspot_options", "i64", "i64")
	inst(hdx, "getVMOption", "(Ljava/lang/String;)Lcom/sun/management/VMOption;", "jc_mgmt_hotspot_option", "i64", "i64", "i64")
	inst(hdx, "setVMOption", "(Ljava/lang/String;Ljava/lang/String;)V", "jc_mgmt_hotspot_setOption", "void", "i64", "i64", "i64")
	inst(hdx, "dumpHeap", "(Ljava/lang/String;Z)V", "jc_mgmt_hotspot_dumpHeap", "void", "i64", "i64", "i32")
	vm := "com/sun/management/VMOption"
	inst(vm, "getName", "()Ljava/lang/String;", "jc_mgmt_vmopt_name", "i64", "i64")
	inst(vm, "getValue", "()Ljava/lang/String;", "jc_mgmt_vmopt_value", "i64", "i64")
	inst(vm, "getOrigin", "()Lcom/sun/management/VMOption$Origin;", "jc_mgmt_vmopt_origin", "i64", "i64")
	inst(vm, "isWriteable", "()Z", "jc_mgmt_vmopt_writeable", "i32", "i64")
	inst(vm, "toString", "()Ljava/lang/String;", "jc_mgmt_vmopt_toString", "i64", "i64")

	// Open MBean composite data types.
	for _, o := range []string{"javax/management/openmbean/OpenType", "javax/management/openmbean/SimpleType", "javax/management/openmbean/CompositeType"} {
		inst(o, "getClassName", "()Ljava/lang/String;", "jc_mgmt_opentype_className", "i64", "i64")
		inst(o, "getTypeName", "()Ljava/lang/String;", "jc_mgmt_opentype_typeName", "i64", "i64")
		inst(o, "getDescription", "()Ljava/lang/String;", "jc_mgmt_opentype_desc", "i64", "i64")
		inst(o, "isArray", "()Z", "jc_mgmt_opentype_isArray", "i32", "i64")
		inst(o, "isValue", "(Ljava/lang/Object;)Z", "jc_mgmt_opentype_isValue", "i32", "i64", "i64")
		inst(o, "equals", "(Ljava/lang/Object;)Z", "jc_mgmt_opentype_equals", "i32", "i64", "i64")
		inst(o, "hashCode", "()I", "jc_mgmt_opentype_hashCode", "i32", "i64")
		inst(o, "toString", "()Ljava/lang/String;", "jc_mgmt_opentype_toString", "i64", "i64")
	}
	ct := "javax/management/openmbean/CompositeType"
	inst(ct, "<init>", "(Ljava/lang/String;Ljava/lang/String;[Ljava/lang/String;[Ljava/lang/String;[Ljavax/management/openmbean/OpenType;)V", "jc_mgmt_compositetype_init", "void", "i64", "i64", "i64", "i64", "i64", "i64")
	inst(ct, "containsKey", "(Ljava/lang/String;)Z", "jc_mgmt_compositetype_containsKey", "i32", "i64", "i64")
	inst(ct, "getDescription", "(Ljava/lang/String;)Ljava/lang/String;", "jc_mgmt_compositetype_itemDesc", "i64", "i64", "i64")
	inst(ct, "getType", "(Ljava/lang/String;)Ljavax/management/openmbean/OpenType;", "jc_mgmt_compositetype_itemType", "i64", "i64", "i64")
	inst(ct, "keySet", "()Ljava/util/Set;", "jc_mgmt_compositetype_keySet", "i64", "i64")
	cds := "javax/management/openmbean/CompositeDataSupport"
	inst(cds, "<init>", "(Ljavax/management/openmbean/CompositeType;[Ljava/lang/String;[Ljava/lang/Object;)V", "jc_mgmt_cdsupport_init_arrays", "void", "i64", "i64", "i64", "i64")
	inst(cds, "<init>", "(Ljavax/management/openmbean/CompositeType;Ljava/util/Map;)V", "jc_mgmt_cdsupport_init_map", "void", "i64", "i64", "i64")
	for _, o := range []string{"javax/management/openmbean/CompositeData", "javax/management/openmbean/CompositeDataSupport"} {
		inst(o, "getCompositeType", "()Ljavax/management/openmbean/CompositeType;", "jc_mgmt_cd_compositeType", "i64", "i64")
		inst(o, "get", "(Ljava/lang/String;)Ljava/lang/Object;", "jc_mgmt_cd_get", "i64", "i64", "i64")
		inst(o, "getAll", "([Ljava/lang/String;)[Ljava/lang/Object;", "jc_mgmt_cd_getAll", "i64", "i64", "i64")
		inst(o, "containsKey", "(Ljava/lang/String;)Z", "jc_mgmt_cd_containsKey", "i32", "i64", "i64")
		inst(o, "containsValue", "(Ljava/lang/Object;)Z", "jc_mgmt_cd_containsValue", "i32", "i64", "i64")
		inst(o, "values", "()Ljava/util/Collection;", "jc_mgmt_cd_values", "i64", "i64")
		inst(o, "toString", "()Ljava/lang/String;", "jc_mgmt_cd_toString", "i64", "i64")
	}
	for _, o := range []string{"javax/management/openmbean/CompositeDataSupport"} {
		inst(o, "equals", "(Ljava/lang/Object;)Z", "jc_mgmt_cd_equals", "i32", "i64", "i64")
		inst(o, "hashCode", "()I", "jc_mgmt_cd_hashCode", "i32", "i64")
	}
	inst(cds, "toString", "()Ljava/lang/String;", "jc_mgmt_cd_toString", "i64", "i64")
	inst("javax/management/openmbean/CompositeDataView", "toCompositeData", "(Ljavax/management/openmbean/CompositeType;)Ljavax/management/openmbean/CompositeData;", "jc_mgmt_gcinfo_toCompositeData", "i64", "i64", "i64")

	// Agent.
	for _, ag := range []string{"jdk/internal/agent/Agent", "sun/management/Agent"} {
		inst(ag, "<init>", "()V", "", "void", "i64")
		stat(ag, "premain", "(Ljava/lang/String;)V", "jc_agent_premain", "void", "i64")
		stat(ag, "agentmain", "(Ljava/lang/String;)V", "jc_agent_agentmain", "void", "i64")
		stat(ag, "loadManagementProperties", "()Ljava/util/Properties;", "jc_agent_load_props", "i64")
		stat(ag, "getManagementProperties", "()Ljava/util/Properties;", "jc_agent_get_props", "i64")
		stat(ag, "startAgent", "()V", "jc_agent_start", "void")
		stat(ag, "error", "(Ljava/lang/String;)V", "jc_agent_noop1", "void", "i64")
		stat(ag, "error", "(Ljava/lang/String;Ljava/lang/String;)V", "jc_agent_noop2", "void", "i64", "i64")
		stat(ag, "error", "(Ljava/lang/Exception;)V", "jc_agent_noop1", "void", "i64")
		stat(ag, "error", "(Ljdk/internal/agent/AgentConfigurationError;)V", "jc_agent_noop1", "void", "i64")
		stat(ag, "warning", "(Ljava/lang/String;Ljava/lang/String;)V", "jc_agent_noop2", "void", "i64", "i64")
		stat(ag, "getText", "(Ljava/lang/String;)Ljava/lang/String;", "jc_agent_text1", "i64", "i64")
		stat(ag, "getText", "(Ljava/lang/String;[Ljava/lang/String;)Ljava/lang/String;", "jc_agent_text2", "i64", "i64", "i64")
	}
	ac := "jdk/internal/agent/AgentConfigurationError"
	inst(ac, "<init>", "(Ljava/lang/String;)V", "jc_agent_cfg_init1", "void", "i64", "i64")
	inst(ac, "<init>", "(Ljava/lang/String;Ljava/lang/Throwable;)V", "jc_agent_cfg_init2", "void", "i64", "i64", "i64")
	inst(ac, "<init>", "(Ljava/lang/String;[Ljava/lang/String;)V", "jc_agent_cfg_init3", "void", "i64", "i64", "i64")
	inst(ac, "<init>", "(Ljava/lang/String;Ljava/lang/Throwable;[Ljava/lang/String;)V", "jc_agent_cfg_init4", "void", "i64", "i64", "i64", "i64")
	inst(ac, "getError", "()Ljava/lang/String;", "jc_agent_cfg_getError", "i64", "i64")
	inst(ac, "getParams", "()[Ljava/lang/String;", "jc_agent_cfg_getParams", "i64", "i64")
	cal := "jdk/internal/agent/ConnectorAddressLink"
	inst(cal, "<init>", "()V", "", "void", "i64")
	stat(cal, "export", "(Ljava/lang/String;)V", "jc_agent_export", "void", "i64")
	stat(cal, "unexportRemote", "()V", "jc_agent_unexport_remote", "void")
	stat(cal, "importFrom", "(I)Ljava/lang/String;", "jc_agent_import", "i64", "i32")
	stat(cal, "exportRemote", "(Ljava/util/Map;)V", "jc_agent_export_remote", "void", "i64")
	stat(cal, "importRemoteFrom", "(I)Ljava/util/Map;", "jc_agent_import_remote", "i64", "i32")
	cb := "sun/management/jmxremote/ConnectorBootstrap"
	stat(cb, "unexportRegistry", "()V", "jc_agent_unexport_remote", "void")
	stat(cb, "initialize", "()Ljavax/management/remote/JMXConnectorServer;", "jc_agent_bootstrap_init", "i64")
	stat(cb, "initialize", "(Ljava/lang/String;Ljava/util/Properties;)Ljavax/management/remote/JMXConnectorServer;", "jc_agent_bootstrap_init_props", "i64", "i64", "i64")
	stat(cb, "startRemoteConnectorServer", "(Ljava/lang/String;Ljava/util/Properties;)Ljavax/management/remote/JMXConnectorServer;", "jc_agent_bootstrap_start_remote", "i64", "i64", "i64")
	stat(cb, "startLocalConnectorServer", "()Ljavax/management/remote/JMXConnectorServer;", "jc_agent_bootstrap_start_local", "i64")

	for _, o := range []string{"javax/management/MBeanException", "javax/management/ReflectionException", "javax/management/MBeanRegistrationException"} {
		inst(o, "getTargetException", "()Ljava/lang/Exception;", "jc_jmx_mbeanex_getTarget", "i64", "i64")
		inst(o, "getCause", "()Ljava/lang/Throwable;", "jc_jmx_mbeanex_getTarget", "i64", "i64")
	}
	inst("javax/management/BadAttributeValueExpException", "<init>", "(Ljava/lang/Object;)V", "jc_jmx_badattr_init", "void", "i64", "i64")
	inst("javax/management/BadAttributeValueExpException", "toString", "()Ljava/lang/String;", "jc_jmx_badattr_toString", "i64", "i64")

	// Hashtable/Vector helpers.
	ht := "java/util/Hashtable"
	inst(ht, "<init>", "()V", "jc_map_init", "void", "i64")
	inst(ht, "<init>", "(I)V", "jc_map_init_cap", "void", "i64", "i32")
	for _, m := range []struct {
		n, d, s, r string
		p          []string
	}{
		{"put", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;", "jc_map_put", "i64", []string{"i64", "i64", "i64"}},
		{"get", "(Ljava/lang/Object;)Ljava/lang/Object;", "jc_map_get", "i64", []string{"i64", "i64"}},
		{"containsKey", "(Ljava/lang/Object;)Z", "jc_map_contains", "i32", []string{"i64", "i64"}},
		{"remove", "(Ljava/lang/Object;)Ljava/lang/Object;", "jc_map_remove", "i64", []string{"i64", "i64"}},
		{"size", "()I", "jc_map_size", "i32", []string{"i64"}},
		{"isEmpty", "()Z", "jc_map_isEmpty", "i32", []string{"i64"}},
		{"clear", "()V", "jc_map_clear", "void", []string{"i64"}},
		{"keySet", "()Ljava/util/Set;", "jc_map_keySet", "i64", []string{"i64"}},
		{"toString", "()Ljava/lang/String;", "jc_map_to_string", "i64", []string{"i64"}},
	} {
		inst(ht, m.n, m.d, m.s, m.r, m.p...)
	}
	vec := "java/util/Vector"
	inst(vec, "<init>", "()V", "jc_list_init", "void", "i64")
	inst(vec, "add", "(Ljava/lang/Object;)Z", "jc_list_add", "i32", "i64", "i64")
	inst(vec, "addElement", "(Ljava/lang/Object;)V", "jc_jmx_vector_addElement", "void", "i64", "i64")
	inst(vec, "size", "()I", "jc_list_size", "i32", "i64")
	inst(vec, "get", "(I)Ljava/lang/Object;", "jc_list_get", "i64", "i64", "i32")
	inst(vec, "elementAt", "(I)Ljava/lang/Object;", "jc_list_get", "i64", "i64", "i32")
	inst(vec, "contains", "(Ljava/lang/Object;)Z", "jc_list_contains", "i32", "i64", "i64")
	inst(vec, "isEmpty", "()Z", "jc_list_isEmpty", "i32", "i64")
}

package compile

import (
	"fmt"
	"strings"
)

// Intrinsic maps a JDK method to a runtime function.
type Intrinsic struct {
	Sym         string
	Ret         string   // LLVM return type: void, i32, i64, ptr
	Params      []string // runtime parameter types, receiver first for instance calls
	Instance    bool
	Recv        bool     // pass the receiver as the first runtime argument
	ClassArg    bool     // insert the owning class pointer as the first runtime argument
	CallerArg   bool     // append the current compiled method owner class pointer
	StaticClass string   // append this class pointer as the last runtime argument
	Requires    []string // classes that must be loaded for this intrinsic
	DropArgs    bool     // consume Java arguments without passing them
	Self        bool     // the Java method returns the receiver (StringBuilder.append)
	VirtualSym  string   // override target for virtual (non-super) calls
	Dispatch    string   // runtime virtual-dispatch symbol for invokevirtual calls
	Extra       []string // extra constant args appended to the call
}

type builtinDef struct {
	Name    string
	Super   string
	Size    int
	IsIface bool
	// Fields maps "name+descriptor" to a fixed instance field offset.
	Fields map[string]int
	// Methods lists interface signatures so itables work for JDK types that
	// only exist as stubs.
	Methods [][2]string
	// MethodExceptions maps "name+descriptor" to declared checked exceptions.
	MethodExceptions map[string][]string
}

// builtinClasses registers the runtime-class layouts that the compiler emits
// metadata for. Sizes must match the C structures in runtime/jc.h.
func init() {
	for name, def := range map[string]builtinDef{
		"java/lang/Enum":                 {Name: "java/lang/Enum", Super: "java/lang/Object", Size: 24},
		"java/lang/ref/Reference":        {Name: "java/lang/ref/Reference", Super: "java/lang/Object", Size: 16},
		"java/lang/ref/WeakReference":    {Name: "java/lang/ref/WeakReference", Super: "java/lang/ref/Reference", Size: 16},
		"java/lang/ref/SoftReference":    {Name: "java/lang/ref/SoftReference", Super: "java/lang/ref/Reference", Size: 16},
		"java/lang/ref/PhantomReference": {Name: "java/lang/ref/PhantomReference", Super: "java/lang/ref/Reference", Size: 16},
		"java/lang/ref/ReferenceQueue":   {Name: "java/lang/ref/ReferenceQueue", Super: "java/lang/Object", Size: 16},
		"java/lang/ref/Cleaner":          {Name: "java/lang/ref/Cleaner", Super: "java/lang/Object", Size: 16},
		"java/lang/ref/Cleaner$Cleanable": {Name: "java/lang/ref/Cleaner$Cleanable", Super: "java/lang/Object", IsIface: true, Size: 16,
			Methods: [][2]string{{"clean", "()V"}}},
		"java/util/HashMap":                               {Name: "java/util/HashMap", Super: "java/lang/Object", Size: 56},
		"java/util/IdentityHashMap":                       {Name: "java/util/IdentityHashMap", Super: "java/lang/Object", Size: 56},
		"java/util/LinkedHashMap":                         {Name: "java/util/LinkedHashMap", Super: "java/lang/Object", Size: 56},
		"java/util/ArrayList":                             {Name: "java/util/ArrayList", Super: "java/lang/Object", Size: 24},
		"java/util/Iterator":                              {Name: "java/util/Iterator", Super: "java/lang/Object", Size: 24},
		"java/util/Set":                                   {Name: "java/util/Set", Super: "java/lang/Object", Size: 24},
		"java/util/Map$Entry":                             {Name: "java/util/Map$Entry", Super: "java/lang/Object", Size: 24},
		"java/util/NoSuchElementException":                {Name: "java/util/NoSuchElementException", Super: "java/lang/RuntimeException", Size: 24},
		"java/util/Locale":                                {Name: "java/util/Locale", Super: "java/lang/Object", Size: 16},
		"java/util/Locale$Category":                       {Name: "java/util/Locale$Category", Super: "java/lang/Enum", Size: 24},
		"java/util/Locale$Builder":                        {Name: "java/util/Locale$Builder", Super: "java/lang/Object", Size: 16},
		"java/util/Currency":                              {Name: "java/util/Currency", Super: "java/lang/Object", Size: 16},
		"java/util/ResourceBundle":                        {Name: "java/util/ResourceBundle", Super: "java/lang/Object", Size: 16},
		"java/util/PropertyResourceBundle":                {Name: "java/util/PropertyResourceBundle", Super: "java/util/ResourceBundle", Size: 16},
		"java/util/ListResourceBundle":                    {Name: "java/util/ListResourceBundle", Super: "java/util/ResourceBundle", Size: 16},
		"java/util/ResourceBundle$Control":                {Name: "java/util/ResourceBundle$Control", Super: "java/lang/Object", Size: 16},
		"java/util/MissingResourceException":              {Name: "java/util/MissingResourceException", Super: "java/lang/RuntimeException", Size: 24},
		"java/util/IllformedLocaleException":              {Name: "java/util/IllformedLocaleException", Super: "java/lang/IllegalArgumentException", Size: 24},
		"java/util/Calendar":                              {Name: "java/util/Calendar", Super: "java/lang/Object", Size: 16},
		"java/util/GregorianCalendar":                     {Name: "java/util/GregorianCalendar", Super: "java/util/Calendar", Size: 16},
		"java/text/Normalizer":                            {Name: "java/text/Normalizer", Super: "java/lang/Object", Size: 8},
		"java/text/Normalizer$Form":                       {Name: "java/text/Normalizer$Form", Super: "java/lang/Enum", Size: 24},
		"java/text/Collator":                              {Name: "java/text/Collator", Super: "java/lang/Object", Size: 16},
		"java/text/RuleBasedCollator":                     {Name: "java/text/RuleBasedCollator", Super: "java/text/Collator", Size: 16},
		"java/text/CollationKey":                          {Name: "java/text/CollationKey", Super: "java/lang/Object", Size: 16},
		"java/text/BreakIterator":                         {Name: "java/text/BreakIterator", Super: "java/lang/Object", Size: 16},
		"java/text/DateFormatSymbols":                     {Name: "java/text/DateFormatSymbols", Super: "java/lang/Object", Size: 16},
		"java/text/DecimalFormatSymbols":                  {Name: "java/text/DecimalFormatSymbols", Super: "java/lang/Object", Size: 16},
		"java/text/ParsePosition":                         {Name: "java/text/ParsePosition", Super: "java/lang/Object", Size: 16},
		"java/text/FieldPosition":                         {Name: "java/text/FieldPosition", Super: "java/lang/Object", Size: 16},
		"java/text/AttributedString":                      {Name: "java/text/AttributedString", Super: "java/lang/Object", Size: 16},
		"java/text/AttributedCharacterIterator$Attribute": {Name: "java/text/AttributedCharacterIterator$Attribute", Super: "java/lang/Object", Size: 16},
		"java/text/Format$Field":                          {Name: "java/text/Format$Field", Super: "java/text/AttributedCharacterIterator$Attribute", Size: 16},
		"java/text/DateFormat$Field":                      {Name: "java/text/DateFormat$Field", Super: "java/text/Format$Field", Size: 16},
		"java/text/NumberFormat$Field":                    {Name: "java/text/NumberFormat$Field", Super: "java/text/Format$Field", Size: 16},
		"java/text/MessageFormat$Field":                   {Name: "java/text/MessageFormat$Field", Super: "java/text/Format$Field", Size: 16},
		"jc/AttributedIterator":                           {Name: "jc/AttributedIterator", Super: "java/lang/Object", Size: 16},
		"java/io/Reader":                                  {Name: "java/io/Reader", Super: "java/lang/Object", Size: 16},
		"java/io/StringReader":                            {Name: "java/io/StringReader", Super: "java/io/Reader", Size: 16},
		"java/io/BufferedReader":                          {Name: "java/io/BufferedReader", Super: "java/io/Reader", Size: 16},
		"java/io/InputStreamReader":                       {Name: "java/io/InputStreamReader", Super: "java/io/Reader", Size: 16},
		"java/io/FilterInputStream":                       {Name: "java/io/FilterInputStream", Super: "java/io/InputStream", Size: 16},
		"java/io/FilterOutputStream":                      {Name: "java/io/FilterOutputStream", Super: "java/io/OutputStream", Size: 16},
		"java/io/FilterReader":                            {Name: "java/io/FilterReader", Super: "java/io/Reader", Size: 16},
		"java/io/FilterWriter":                            {Name: "java/io/FilterWriter", Super: "java/io/Writer", Size: 16},
		"java/io/BufferedInputStream":                     {Name: "java/io/BufferedInputStream", Super: "java/io/FilterInputStream", Size: 16},
		"java/io/BufferedOutputStream":                    {Name: "java/io/BufferedOutputStream", Super: "java/io/FilterOutputStream", Size: 16},
		"java/io/PipedInputStream":                        {Name: "java/io/PipedInputStream", Super: "java/io/InputStream", Size: 16},
		"java/io/PipedOutputStream":                       {Name: "java/io/PipedOutputStream", Super: "java/io/OutputStream", Size: 16},
		"java/io/PipedReader":                             {Name: "java/io/PipedReader", Super: "java/io/Reader", Size: 16},
		"java/io/PipedWriter":                             {Name: "java/io/PipedWriter", Super: "java/io/Writer", Size: 16},
		"java/io/PushbackInputStream":                     {Name: "java/io/PushbackInputStream", Super: "java/io/FilterInputStream", Size: 16},
		"java/io/PushbackReader":                          {Name: "java/io/PushbackReader", Super: "java/io/FilterReader", Size: 16},
		"java/io/SequenceInputStream":                     {Name: "java/io/SequenceInputStream", Super: "java/io/InputStream", Size: 16},
		"java/io/LineNumberReader":                        {Name: "java/io/LineNumberReader", Super: "java/io/BufferedReader", Size: 16},
		"java/io/StreamTokenizer":                         {Name: "java/io/StreamTokenizer", Super: "java/lang/Object", Size: 48, Fields: map[string]int{"ttypeI": 16, "svalLjava/lang/String;": 24, "nvalD": 32, "linenoI": 40}},
		"java/io/FileDescriptor":                          {Name: "java/io/FileDescriptor", Super: "java/lang/Object", Size: 16},
		"java/io/Console":                                 {Name: "java/io/Console", Super: "java/lang/Object", Size: 16},
		"java/io/ObjectOutputStream":                      {Name: "java/io/ObjectOutputStream", Super: "java/io/OutputStream", Size: 16},
		"java/io/ObjectInputStream":                       {Name: "java/io/ObjectInputStream", Super: "java/io/InputStream", Size: 16},
		"java/io/ObjectStreamClass":                       {Name: "java/io/ObjectStreamClass", Super: "java/lang/Object", Size: 16},
		"java/io/ObjectStreamField":                       {Name: "java/io/ObjectStreamField", Super: "java/lang/Object", Size: 16},
		"java/io/ObjectStreamException":                   {Name: "java/io/ObjectStreamException", Super: "java/io/IOException", Size: 24},
		"java/io/NotSerializableException":                {Name: "java/io/NotSerializableException", Super: "java/io/ObjectStreamException", Size: 24},
		"java/io/InvalidClassException":                   {Name: "java/io/InvalidClassException", Super: "java/io/ObjectStreamException", Size: 24},
		"java/io/StreamCorruptedException":                {Name: "java/io/StreamCorruptedException", Super: "java/io/ObjectStreamException", Size: 24},
		"java/io/OptionalDataException":                   {Name: "java/io/OptionalDataException", Super: "java/io/ObjectStreamException", Size: 24},
		"java/io/WriteAbortedException":                   {Name: "java/io/WriteAbortedException", Super: "java/io/ObjectStreamException", Size: 24},
		"java/io/InvalidObjectException":                  {Name: "java/io/InvalidObjectException", Super: "java/io/ObjectStreamException", Size: 24},
		"java/io/NotActiveException":                      {Name: "java/io/NotActiveException", Super: "java/io/ObjectStreamException", Size: 24},
		"java/io/Externalizable": {Name: "java/io/Externalizable", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{{"writeExternal", "(Ljava/io/ObjectOutput;)V"}, {"readExternal", "(Ljava/io/ObjectInput;)V"}}},
		"java/io/ObjectInput":           {Name: "java/io/ObjectInput", Super: "java/lang/Object", IsIface: true},
		"java/io/ObjectOutput":          {Name: "java/io/ObjectOutput", Super: "java/lang/Object", IsIface: true},
		"java/io/ObjectStreamConstants": {Name: "java/io/ObjectStreamConstants", Super: "java/lang/Object", IsIface: true},
		"java/io/ObjectInputFilter": {Name: "java/io/ObjectInputFilter", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{{"checkInput", "(Ljava/io/ObjectInputFilter$FilterInfo;)Ljava/io/ObjectInputFilter$Status;"}}},
		"java/io/ObjectInputFilter$FilterInfo": {Name: "java/io/ObjectInputFilter$FilterInfo", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{{"serialClass", "()Ljava/lang/Class;"}, {"arrayLength", "()J"}, {"depth", "()J"}, {"references", "()J"}, {"streamBytes", "()J"}}},
		"java/io/ObjectInputFilter$Status":        {Name: "java/io/ObjectInputFilter$Status", Super: "java/lang/Enum", Size: 24},
		"java/io/ObjectInputFilter$Config":        {Name: "java/io/ObjectInputFilter$Config", Super: "java/lang/Object", Size: 8},
		"jc/SerFilterInfo":                        {Name: "jc/SerFilterInfo", Super: "java/lang/Object", Size: 48},
		"jc/SerFilterImpl":                        {Name: "jc/SerFilterImpl", Super: "java/lang/Object", Size: 16},
		"java/io/OutputStreamWriter":              {Name: "java/io/OutputStreamWriter", Super: "java/io/Writer", Size: 16},
		"java/io/SyncFailedException":             {Name: "java/io/SyncFailedException", Super: "java/io/IOException", Size: 24},
		"java/io/Writer":                          {Name: "java/io/Writer", Super: "java/lang/Object", Size: 16},
		"java/io/StringWriter":                    {Name: "java/io/StringWriter", Super: "java/io/Writer", Size: 16},
		"java/util/regex/Pattern":                 {Name: "java/util/regex/Pattern", Super: "java/lang/Object", Size: 16},
		"java/util/regex/PatternSyntaxException":  {Name: "java/util/regex/PatternSyntaxException", Super: "java/lang/IllegalArgumentException", Size: 24},
		"java/util/regex/Matcher":                 {Name: "java/util/regex/Matcher", Super: "java/lang/Object", Size: 16},
		"java/math/BigDecimal":                    {Name: "java/math/BigDecimal", Super: "java/lang/Number", Size: 16},
		"java/math/BigInteger":                    {Name: "java/math/BigInteger", Super: "java/lang/Number", Size: 16},
		"java/math/MathContext":                   {Name: "java/math/MathContext", Super: "java/lang/Object", Size: 16},
		"java/math/RoundingMode":                  {Name: "java/math/RoundingMode", Super: "java/lang/Enum", Size: 24},
		"java/io/File":                            {Name: "java/io/File", Super: "java/lang/Object", Size: 16},
		"java/io/InputStream":                     {Name: "java/io/InputStream", Super: "java/lang/Object", Size: 16},
		"java/io/FileInputStream":                 {Name: "java/io/FileInputStream", Super: "java/io/InputStream", Size: 16},
		"java/io/OutputStream":                    {Name: "java/io/OutputStream", Super: "java/lang/Object", Size: 16},
		"java/io/FileOutputStream":                {Name: "java/io/FileOutputStream", Super: "java/io/OutputStream", Size: 16},
		"java/io/FileReader":                      {Name: "java/io/FileReader", Super: "java/io/InputStreamReader", Size: 16},
		"java/io/FileWriter":                      {Name: "java/io/FileWriter", Super: "java/io/OutputStreamWriter", Size: 16},
		"java/io/BufferedWriter":                  {Name: "java/io/BufferedWriter", Super: "java/io/Writer", Size: 16},
		"java/io/PrintWriter":                     {Name: "java/io/PrintWriter", Super: "java/io/Writer", Size: 16},
		"java/io/ByteArrayOutputStream":           {Name: "java/io/ByteArrayOutputStream", Super: "java/io/OutputStream", Size: 24, Fields: map[string]int{"countI": 16}},
		"java/io/ByteArrayInputStream":            {Name: "java/io/ByteArrayInputStream", Super: "java/io/InputStream", Size: 16},
		"java/io/DataOutputStream":                {Name: "java/io/DataOutputStream", Super: "java/io/OutputStream", Size: 16},
		"java/io/DataInputStream":                 {Name: "java/io/DataInputStream", Super: "java/io/InputStream", Size: 16},
		"java/io/IOException":                     {Name: "java/io/IOException", Super: "java/lang/Exception", Size: 24},
		"java/io/FileNotFoundException":           {Name: "java/io/FileNotFoundException", Super: "java/io/IOException", Size: 24},
		"java/io/EOFException":                    {Name: "java/io/EOFException", Super: "java/io/IOException", Size: 24},
		"java/io/UTFDataFormatException":          {Name: "java/io/UTFDataFormatException", Super: "java/io/IOException", Size: 24},
		"java/io/UnsupportedEncodingException":    {Name: "java/io/UnsupportedEncodingException", Super: "java/io/IOException", Size: 24},
		"java/lang/SecurityException":             {Name: "java/lang/SecurityException", Super: "java/lang/RuntimeException", Size: 24},
		"java/lang/UnsatisfiedLinkError":          {Name: "java/lang/UnsatisfiedLinkError", Super: "java/lang/LinkageError", Size: 24},
		"java/lang/NoSuchMethodError":             {Name: "java/lang/NoSuchMethodError", Super: "java/lang/IncompatibleClassChangeError", Size: 24},
		"java/lang/NoSuchFieldError":              {Name: "java/lang/NoSuchFieldError", Super: "java/lang/IncompatibleClassChangeError", Size: 24},
		"java/lang/IncompatibleClassChangeError":  {Name: "java/lang/IncompatibleClassChangeError", Super: "java/lang/LinkageError", Size: 24},
		"java/lang/IllegalMonitorStateException":  {Name: "java/lang/IllegalMonitorStateException", Super: "java/lang/RuntimeException", Size: 24},
		"java/lang/Thread":                        {Name: "java/lang/Thread", Super: "java/lang/Object", Size: 16},
		"java/lang/ThreadGroup":                   {Name: "java/lang/ThreadGroup", Super: "java/lang/Object", Size: 16},
		"java/lang/IllegalThreadStateException":   {Name: "java/lang/IllegalThreadStateException", Super: "java/lang/IllegalArgumentException", Size: 24},
		"java/lang/Record":                        {Name: "java/lang/Record", Super: "java/lang/Object", Size: 8},
		"java/util/Optional":                      {Name: "java/util/Optional", Super: "java/lang/Object", Size: 16},
		"java/util/OptionalInt":                   {Name: "java/util/OptionalInt", Super: "java/lang/Object", Size: 24},
		"java/util/zip/CRC32":                     {Name: "java/util/zip/CRC32", Super: "java/lang/Object", Size: 16},
		"java/util/zip/ZipException":              {Name: "java/util/zip/ZipException", Super: "java/io/IOException", Size: 24},
		"java/util/zip/DataFormatException":       {Name: "java/util/zip/DataFormatException", Super: "java/lang/Exception", Size: 24},
		"java/util/zip/ZipEntry":                  {Name: "java/util/zip/ZipEntry", Super: "java/lang/Object", Size: 16},
		"java/util/jar/JarEntry":                  {Name: "java/util/jar/JarEntry", Super: "java/util/zip/ZipEntry", Size: 16},
		"java/util/zip/ZipOutputStream":           {Name: "java/util/zip/ZipOutputStream", Super: "java/io/OutputStream", Size: 16},
		"java/util/zip/ZipInputStream":            {Name: "java/util/zip/ZipInputStream", Super: "java/io/InputStream", Size: 16},
		"java/util/jar/JarInputStream":            {Name: "java/util/jar/JarInputStream", Super: "java/util/zip/ZipInputStream", Size: 16},
		"java/util/jar/JarOutputStream":           {Name: "java/util/jar/JarOutputStream", Super: "java/util/zip/ZipOutputStream", Size: 16},
		"java/util/zip/ZipFile":                   {Name: "java/util/zip/ZipFile", Super: "java/lang/Object", Size: 16},
		"java/util/jar/JarFile":                   {Name: "java/util/jar/JarFile", Super: "java/util/zip/ZipFile", Size: 16},
		"java/util/jar/Manifest":                  {Name: "java/util/jar/Manifest", Super: "java/lang/Object", Size: 16},
		"java/util/jar/Attributes":                {Name: "java/util/jar/Attributes", Super: "java/lang/Object", Size: 16},
		"java/util/jar/Attributes$Name":           {Name: "java/util/jar/Attributes$Name", Super: "java/lang/Object", Size: 16},
		"jc/EntryEnum":                            {Name: "jc/EntryEnum", Super: "java/lang/Object", Size: 24},
		"jc/CollectionEnum":                       {Name: "jc/CollectionEnum", Super: "java/lang/Object", Size: 16},
		"java/util/zip/Deflater":                  {Name: "java/util/zip/Deflater", Super: "java/lang/Object", Size: 16},
		"java/util/zip/Inflater":                  {Name: "java/util/zip/Inflater", Super: "java/lang/Object", Size: 16},
		"java/util/zip/InflaterInputStream":       {Name: "java/util/zip/InflaterInputStream", Super: "java/io/InputStream", Size: 16},
		"java/util/zip/GZIPInputStream":           {Name: "java/util/zip/GZIPInputStream", Super: "java/util/zip/InflaterInputStream", Size: 16},
		"java/util/zip/DeflaterOutputStream":      {Name: "java/util/zip/DeflaterOutputStream", Super: "java/io/FilterOutputStream", Size: 16},
		"java/util/zip/GZIPOutputStream":          {Name: "java/util/zip/GZIPOutputStream", Super: "java/util/zip/DeflaterOutputStream", Size: 16},
		"java/util/zip/CheckedInputStream":        {Name: "java/util/zip/CheckedInputStream", Super: "java/io/FilterInputStream", Size: 16},
		"java/security/DigestInputStream":         {Name: "java/security/DigestInputStream", Super: "java/io/FilterInputStream", Size: 16},
		"java/util/zip/CheckedOutputStream":       {Name: "java/util/zip/CheckedOutputStream", Super: "java/io/FilterOutputStream", Size: 16},
		"java/util/zip/Adler32":                   {Name: "java/util/zip/Adler32", Super: "java/lang/Object", Size: 16},
		"java/util/TreeMap":                       {Name: "java/util/TreeMap", Super: "java/lang/Object", Size: 88},
		"java/util/TreeSet":                       {Name: "java/util/TreeSet", Super: "java/lang/Object", Size: 16},
		"java/util/LinkedList":                    {Name: "java/util/LinkedList", Super: "java/lang/Object", Size: 24},
		"java/util/ArrayDeque":                    {Name: "java/util/ArrayDeque", Super: "java/lang/Object", Size: 24},
		"java/util/PriorityQueue":                 {Name: "java/util/PriorityQueue", Super: "java/lang/Object", Size: 32},
		"java/util/stream/Stream":                 {Name: "java/util/stream/Stream", Super: "java/lang/Object", Size: 16},
		"java/util/stream/IntStream":              {Name: "java/util/stream/IntStream", Super: "java/lang/Object", Size: 16},
		"java/util/stream/Collector":              {Name: "java/util/stream/Collector", Super: "java/lang/Object", Size: 16},
		"java/util/stream/Collectors":             {Name: "java/util/stream/Collectors", Super: "java/lang/Object", Size: 8},
		"java/util/Date":                          {Name: "java/util/Date", Super: "java/lang/Object", Size: 16},
		"java/util/TimeZone":                      {Name: "java/util/TimeZone", Super: "java/lang/Object", Size: 16},
		"java/text/Format":                        {Name: "java/text/Format", Super: "java/lang/Object", Size: 16},
		"java/text/DateFormat":                    {Name: "java/text/DateFormat", Super: "java/text/Format", Size: 16},
		"java/text/SimpleDateFormat":              {Name: "java/text/SimpleDateFormat", Super: "java/text/DateFormat", Size: 16},
		"java/text/NumberFormat":                  {Name: "java/text/NumberFormat", Super: "java/text/Format", Size: 16},
		"java/text/DecimalFormat":                 {Name: "java/text/DecimalFormat", Super: "java/text/NumberFormat", Size: 16},
		"java/text/ChoiceFormat":                  {Name: "java/text/ChoiceFormat", Super: "java/text/NumberFormat", Size: 16},
		"java/text/MessageFormat":                 {Name: "java/text/MessageFormat", Super: "java/text/Format", Size: 16},
		"java/text/ParseException":                {Name: "java/text/ParseException", Super: "java/lang/Exception", Size: 48},
		"java/time/LocalDate":                     {Name: "java/time/LocalDate", Super: "java/lang/Object", Size: 16},
		"java/time/Period":                        {Name: "java/time/Period", Super: "java/lang/Object", Size: 24},
		"java/time/YearMonth":                     {Name: "java/time/YearMonth", Super: "java/lang/Object", Size: 16},
		"java/time/MonthDay":                      {Name: "java/time/MonthDay", Super: "java/lang/Object", Size: 16},
		"java/time/ZoneId":                        {Name: "java/time/ZoneId", Super: "java/lang/Object", Size: 24},
		"java/time/ZoneOffset":                    {Name: "java/time/ZoneOffset", Super: "java/time/ZoneId", Size: 24},
		"java/time/ZonedDateTime":                 {Name: "java/time/ZonedDateTime", Super: "java/lang/Object", Size: 32},
		"java/time/LocalTime":                     {Name: "java/time/LocalTime", Super: "java/lang/Object", Size: 16},
		"java/time/LocalDateTime":                 {Name: "java/time/LocalDateTime", Super: "java/lang/Object", Size: 24},
		"java/time/Instant":                       {Name: "java/time/Instant", Super: "java/lang/Object", Size: 24},
		"java/time/Duration":                      {Name: "java/time/Duration", Super: "java/lang/Object", Size: 24},
		"java/time/Month":                         {Name: "java/time/Month", Super: "java/lang/Enum", Size: 24},
		"java/time/DayOfWeek":                     {Name: "java/time/DayOfWeek", Super: "java/lang/Enum", Size: 24},
		"java/time/format/DateTimeFormatter":      {Name: "java/time/format/DateTimeFormatter", Super: "java/lang/Object", Size: 24},
		"java/time/DateTimeException":             {Name: "java/time/DateTimeException", Super: "java/lang/RuntimeException", Size: 24},
		"java/time/zone/ZoneRulesException":       {Name: "java/time/zone/ZoneRulesException", Super: "java/time/DateTimeException", Size: 24},
		"java/time/format/DateTimeParseException": {Name: "java/time/format/DateTimeParseException", Super: "java/time/DateTimeException", Size: 24},
		"java/util/Random":                        {Name: "java/util/Random", Super: "java/lang/Object", Size: 16},
		"java/util/Scanner":                       {Name: "java/util/Scanner", Super: "java/lang/Object", Size: 16},
		"java/util/InputMismatchException":        {Name: "java/util/InputMismatchException", Super: "java/util/NoSuchElementException", Size: 24},
		"java/util/Properties":                    {Name: "java/util/Properties", Super: "java/util/Hashtable", Size: 56},
		"java/util/ServiceLoader":                 {Name: "java/util/ServiceLoader", Super: "java/lang/Object", Size: 16},
		"java/util/ServiceConfigurationError":     {Name: "java/util/ServiceConfigurationError", Super: "java/lang/Error", Size: 24},
		"java/lang/NamedPackage":                  {Name: "java/lang/NamedPackage", Super: "java/lang/Object", Size: 8},
		"java/lang/Package":                       {Name: "java/lang/Package", Super: "java/lang/NamedPackage", Size: 16},
		"java/lang/Module":                        {Name: "java/lang/Module", Super: "java/lang/Object", Size: 16},
		"java/lang/ModuleLayer":                   {Name: "java/lang/ModuleLayer", Super: "java/lang/Object", Size: 16},
		"java/lang/ModuleLayer$Controller":        {Name: "java/lang/ModuleLayer$Controller", Super: "java/lang/Object", Size: 16},
		"java/lang/module/Configuration":          {Name: "java/lang/module/Configuration", Super: "java/lang/Object", Size: 16},
		"java/lang/module/ModuleFinder": {Name: "java/lang/module/ModuleFinder", Super: "java/lang/Object", Size: 16, IsIface: true,
			Methods: [][2]string{{"find", "(Ljava/lang/String;)Ljava/util/Optional;"}, {"findAll", "()Ljava/util/Set;"}}},
		"java/lang/module/ModuleReference":  {Name: "java/lang/module/ModuleReference", Super: "java/lang/Object", Size: 16},
		"java/lang/module/ResolvedModule":   {Name: "java/lang/module/ResolvedModule", Super: "java/lang/Object", Size: 16},
		"java/lang/module/ModuleDescriptor": {Name: "java/lang/module/ModuleDescriptor", Super: "java/lang/Object", Size: 16},
		"java/lang/module/FindException":    {Name: "java/lang/module/FindException", Super: "java/lang/RuntimeException", Size: 24},
		// ClassLoader reserves offset 8 for runtime-owned loader metadata.
		"java/lang/ClassLoader":              {Name: "java/lang/ClassLoader", Super: "java/lang/Object", Size: 16},
		"java/security/SecureClassLoader":    {Name: "java/security/SecureClassLoader", Super: "java/lang/ClassLoader", Size: 16},
		"java/net/URLClassLoader":            {Name: "java/net/URLClassLoader", Super: "java/security/SecureClassLoader", Size: 16},
		"java/security/ProtectionDomain":     {Name: "java/security/ProtectionDomain", Super: "java/lang/Object", Size: 16},
		"java/security/CodeSource":           {Name: "java/security/CodeSource", Super: "java/lang/Object", Size: 16},
		"java/security/cert/Certificate":     {Name: "java/security/cert/Certificate", Super: "java/lang/Object", Size: 16},
		"java/security/cert/X509Certificate": {Name: "java/security/cert/X509Certificate", Super: "java/security/cert/Certificate", Size: 16},
		"java/security/CodeSigner":           {Name: "java/security/CodeSigner", Super: "java/lang/Object", Size: 16},
		"java/security/Principal": {Name: "java/security/Principal", Super: "java/lang/Object", Size: 8, IsIface: true,
			Methods: [][2]string{{"getName", "()Ljava/lang/String;"}}},
		"javax/security/auth/x500/X500Principal":              {Name: "javax/security/auth/x500/X500Principal", Super: "java/lang/Object", Size: 16},
		"java/lang/module/ModuleDescriptor$Requires":          {Name: "java/lang/module/ModuleDescriptor$Requires", Super: "java/lang/Object", Size: 16},
		"java/lang/module/ModuleDescriptor$Exports":           {Name: "java/lang/module/ModuleDescriptor$Exports", Super: "java/lang/Object", Size: 16},
		"java/lang/module/ModuleDescriptor$Opens":             {Name: "java/lang/module/ModuleDescriptor$Opens", Super: "java/lang/Object", Size: 16},
		"java/lang/module/ModuleDescriptor$Provides":          {Name: "java/lang/module/ModuleDescriptor$Provides", Super: "java/lang/Object", Size: 16},
		"java/lang/module/ModuleDescriptor$Version":           {Name: "java/lang/module/ModuleDescriptor$Version", Super: "java/lang/Object", Size: 16},
		"java/lang/module/ModuleDescriptor$Modifier":          {Name: "java/lang/module/ModuleDescriptor$Modifier", Super: "java/lang/Enum", Size: 24},
		"java/lang/module/ModuleDescriptor$Requires$Modifier": {Name: "java/lang/module/ModuleDescriptor$Requires$Modifier", Super: "java/lang/Enum", Size: 24},
		"java/lang/module/ModuleDescriptor$Exports$Modifier":  {Name: "java/lang/module/ModuleDescriptor$Exports$Modifier", Super: "java/lang/Enum", Size: 24},
		"java/lang/module/ModuleDescriptor$Opens$Modifier":    {Name: "java/lang/module/ModuleDescriptor$Opens$Modifier", Super: "java/lang/Enum", Size: 24},
		"jc/ModuleFinderImpl":                                 {Name: "jc/ModuleFinderImpl", Super: "java/lang/Object", Size: 16},
		"java/net/URLStreamHandlerFactory": {Name: "java/net/URLStreamHandlerFactory", Super: "java/lang/Object", Size: 8, IsIface: true,
			Methods: [][2]string{{"createURLStreamHandler", "(Ljava/lang/String;)Ljava/net/URLStreamHandler;"}}},
		"java/util/Hashtable":                                    {Name: "java/util/Hashtable", Super: "java/lang/Object", Size: 56},
		"java/util/concurrent/Executor":                          {Name: "java/util/concurrent/Executor", Super: "java/lang/Object", Size: 16, Methods: [][2]string{{"execute", "(Ljava/lang/Runnable;)V"}}},
		"java/util/concurrent/CompletionStage":                   {Name: "java/util/concurrent/CompletionStage", Super: "java/lang/Object", Size: 16, IsIface: true},
		"java/util/concurrent/ExecutorService":                   {Name: "java/util/concurrent/ExecutorService", Super: "java/lang/Object", Size: 16},
		"java/util/concurrent/ThreadPoolExecutor":                {Name: "java/util/concurrent/ThreadPoolExecutor", Super: "java/util/concurrent/ExecutorService", Size: 24},
		"java/util/concurrent/Executors":                         {Name: "java/util/concurrent/Executors", Super: "java/lang/Object", Size: 8},
		"java/util/concurrent/Future":                            {Name: "java/util/concurrent/Future", Super: "java/lang/Object", Size: 16},
		"java/util/concurrent/FutureTask":                        {Name: "java/util/concurrent/FutureTask", Super: "java/util/concurrent/Future", Size: 16},
		"java/util/concurrent/CountDownLatch":                    {Name: "java/util/concurrent/CountDownLatch", Super: "java/lang/Object", Size: 16},
		"java/util/concurrent/CompletableFuture":                 {Name: "java/util/concurrent/CompletableFuture", Super: "java/lang/Object", Size: 16},
		"java/util/concurrent/CompletableFuture$DelayedExecutor": {Name: "java/util/concurrent/CompletableFuture$DelayedExecutor", Super: "java/lang/Object", Size: 16},
		"jc/CfTask": {Name: "jc/CfTask", Super: "java/lang/Object", Size: 16},
		"java/util/concurrent/ConcurrentLinkedQueue":                  {Name: "java/util/concurrent/ConcurrentLinkedQueue", Super: "java/lang/Object", Size: 24},
		"java/util/concurrent/locks/Lock":                             {Name: "java/util/concurrent/locks/Lock", Super: "java/lang/Object", Size: 16},
		"java/util/concurrent/locks/ReadWriteLock":                    {Name: "java/util/concurrent/locks/ReadWriteLock", Super: "java/lang/Object", Size: 16},
		"java/util/concurrent/locks/ReentrantReadWriteLock":           {Name: "java/util/concurrent/locks/ReentrantReadWriteLock", Super: "java/lang/Object", Size: 16},
		"java/util/concurrent/locks/ReentrantReadWriteLock$ReadLock":  {Name: "java/util/concurrent/locks/ReentrantReadWriteLock$ReadLock", Super: "java/lang/Object", Size: 16},
		"java/util/concurrent/locks/ReentrantReadWriteLock$WriteLock": {Name: "java/util/concurrent/locks/ReentrantReadWriteLock$WriteLock", Super: "java/lang/Object", Size: 16},
		"java/util/concurrent/Semaphore":                              {Name: "java/util/concurrent/Semaphore", Super: "java/lang/Object", Size: 16},
		"java/util/concurrent/ArrayBlockingQueue":                     {Name: "java/util/concurrent/ArrayBlockingQueue", Super: "java/util/AbstractQueue", Size: 20},
		"java/util/concurrent/LinkedBlockingQueue":                    {Name: "java/util/concurrent/LinkedBlockingQueue", Super: "java/util/AbstractQueue", Size: 20},
		"java/util/concurrent/LinkedBlockingDeque":                    {Name: "java/util/concurrent/LinkedBlockingDeque", Super: "java/util/AbstractQueue", Size: 16},
		"java/util/concurrent/PriorityBlockingQueue":                  {Name: "java/util/concurrent/PriorityBlockingQueue", Super: "java/util/AbstractQueue", Size: 16},
		"java/util/concurrent/SynchronousQueue":                       {Name: "java/util/concurrent/SynchronousQueue", Super: "java/util/AbstractQueue", Size: 16},
		"java/util/HashSet":                                           {Name: "java/util/HashSet", Super: "java/lang/Object", Size: 16},
		"java/io/RandomAccessFile":                                    {Name: "java/io/RandomAccessFile", Super: "java/lang/Object", Size: 16},
		"java/nio/channels/FileChannel":                               {Name: "java/nio/channels/FileChannel", Super: "java/lang/Object", Size: 16},
		"java/nio/MappedByteBuffer":                                   {Name: "java/nio/MappedByteBuffer", Super: "java/nio/ByteBuffer", Size: 16},
		"java/nio/channels/FileLock":                                  {Name: "java/nio/channels/FileLock", Super: "java/lang/Object", Size: 16},
		"java/nio/channels/FileChannel$MapMode":                       {Name: "java/nio/channels/FileChannel$MapMode", Super: "java/lang/Object", Size: 16},
		"java/nio/channels/OverlappingFileLockException":              {Name: "java/nio/channels/OverlappingFileLockException", Super: "java/lang/IllegalStateException", Size: 24},
		"java/util/Timer":                                             {Name: "java/util/Timer", Super: "java/lang/Object", Size: 16},
		"java/util/TimerTask":                                         {Name: "java/util/TimerTask", Super: "java/lang/Object", Size: 16},
		"sun/misc/Signal":                                             {Name: "sun/misc/Signal", Super: "java/lang/Object", Size: 24},
		"sun/misc/SignalHandler": {Name: "sun/misc/SignalHandler", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{{"handle", "(Lsun/misc/Signal;)V"}}},
		"jc/SignalDefaultHandler":                           {Name: "jc/SignalDefaultHandler", Super: "java/lang/Object", Size: 8},
		"jc/SignalTermHandler":                              {Name: "jc/SignalTermHandler", Super: "java/lang/Object", Size: 8},
		"jc/MemChannel":                                     {Name: "jc/MemChannel", Super: "java/lang/Object", Size: 16},
		"java/nio/channels/ClosedChannelException":          {Name: "java/nio/channels/ClosedChannelException", Super: "java/io/IOException", Size: 24},
		"java/nio/channels/NonWritableChannelException":     {Name: "java/nio/channels/NonWritableChannelException", Super: "java/lang/IllegalStateException", Size: 24},
		"java/nio/channels/NonReadableChannelException":     {Name: "java/nio/channels/NonReadableChannelException", Super: "java/lang/IllegalStateException", Size: 24},
		"java/nio/channels/ClosedSelectorException":         {Name: "java/nio/channels/ClosedSelectorException", Super: "java/lang/IllegalStateException", Size: 24},
		"java/nio/channels/CancelledKeyException":           {Name: "java/nio/channels/CancelledKeyException", Super: "java/lang/IllegalStateException", Size: 24},
		"java/nio/channels/IllegalSelectorException":        {Name: "java/nio/channels/IllegalSelectorException", Super: "java/lang/IllegalArgumentException", Size: 24},
		"java/nio/channels/UnresolvedAddressException":      {Name: "java/nio/channels/UnresolvedAddressException", Super: "java/lang/IllegalArgumentException", Size: 24},
		"java/nio/channels/UnsupportedAddressTypeException": {Name: "java/nio/channels/UnsupportedAddressTypeException", Super: "java/lang/IllegalArgumentException", Size: 24},
		"java/nio/channels/AlreadyConnectedException":       {Name: "java/nio/channels/AlreadyConnectedException", Super: "java/lang/IllegalStateException", Size: 24},
		"java/nio/channels/ConnectionPendingException":      {Name: "java/nio/channels/ConnectionPendingException", Super: "java/lang/IllegalStateException", Size: 24},
		"java/nio/channels/NotYetConnectedException":        {Name: "java/nio/channels/NotYetConnectedException", Super: "java/lang/IllegalStateException", Size: 24},
		"java/nio/channels/NotYetBoundException":            {Name: "java/nio/channels/NotYetBoundException", Super: "java/lang/IllegalStateException", Size: 24},
		"java/nio/channels/AlreadyBoundException":           {Name: "java/nio/channels/AlreadyBoundException", Super: "java/lang/IllegalStateException", Size: 24},
		"java/nio/channels/IllegalBlockingModeException":    {Name: "java/nio/channels/IllegalBlockingModeException", Super: "java/lang/IllegalStateException", Size: 24},
		"java/nio/channels/AsynchronousCloseException":      {Name: "java/nio/channels/AsynchronousCloseException", Super: "java/nio/channels/ClosedChannelException", Size: 24},
		"java/nio/channels/ClosedByInterruptException":      {Name: "java/nio/channels/ClosedByInterruptException", Super: "java/nio/channels/AsynchronousCloseException", Size: 24},
		"java/nio/file/FileVisitResult":                     {Name: "java/nio/file/FileVisitResult", Super: "java/lang/Object", Size: 16},
		"java/nio/file/FileSystem":                          {Name: "java/nio/file/FileSystem", Super: "java/lang/Object", Size: 24},
		"java/nio/file/FileSystems":                         {Name: "java/nio/file/FileSystems", Super: "java/lang/Object", Size: 8},
		"java/nio/file/FileStore":                           {Name: "java/nio/file/FileStore", Super: "java/lang/Object", Size: 32},
		"java/nio/file/spi/FileSystemProvider":              {Name: "java/nio/file/spi/FileSystemProvider", Super: "java/lang/Object", Size: 24},
		"jdk/nio/zipfs/ZipFileSystemProvider":               {Name: "jdk/nio/zipfs/ZipFileSystemProvider", Super: "java/nio/file/spi/FileSystemProvider", Size: 24},
		"jdk/nio/zipfs/ZipFileSystem":                       {Name: "jdk/nio/zipfs/ZipFileSystem", Super: "java/nio/file/FileSystem", Size: 24},
		"jdk/nio/zipfs/ZipPath":                             {Name: "jdk/nio/zipfs/ZipPath", Super: "java/nio/file/Path", Size: 24},
		"java/nio/file/DirectoryStream":                     {Name: "java/nio/file/DirectoryStream", Super: "java/lang/Object", Size: 16},
		"java/nio/file/DirectoryStream$Filter": {Name: "java/nio/file/DirectoryStream$Filter", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{{"accept", "(Ljava/lang/Object;)Z"}}},
		"java/nio/file/AccessMode":                          {Name: "java/nio/file/AccessMode", Super: "java/lang/Enum", Size: 24},
		"java/nio/file/FileSystemAlreadyExistsException":    {Name: "java/nio/file/FileSystemAlreadyExistsException", Super: "java/lang/RuntimeException", Size: 24},
		"java/nio/file/FileSystemNotFoundException":         {Name: "java/nio/file/FileSystemNotFoundException", Super: "java/lang/RuntimeException", Size: 24},
		"java/nio/file/ClosedFileSystemException":           {Name: "java/nio/file/ClosedFileSystemException", Super: "java/lang/IllegalStateException", Size: 24},
		"java/nio/file/ProviderMismatchException":           {Name: "java/nio/file/ProviderMismatchException", Super: "java/lang/IllegalArgumentException", Size: 24},
		"java/nio/file/ProviderNotFoundException":           {Name: "java/nio/file/ProviderNotFoundException", Super: "java/lang/RuntimeException", Size: 24},
		"java/nio/file/AccessDeniedException":               {Name: "java/nio/file/AccessDeniedException", Super: "java/nio/file/FileSystemException", Size: 24},
		"java/nio/file/LinkOption":                          {Name: "java/nio/file/LinkOption", Super: "java/lang/Enum", Size: 24},
		"java/nio/file/StandardCopyOption":                  {Name: "java/nio/file/StandardCopyOption", Super: "java/lang/Enum", Size: 24},
		"java/nio/file/StandardOpenOption":                  {Name: "java/nio/file/StandardOpenOption", Super: "java/lang/Enum", Size: 24},
		"java/nio/file/FileVisitOption":                     {Name: "java/nio/file/FileVisitOption", Super: "java/lang/Enum", Size: 24},
		"java/nio/file/CopyOption":                          {Name: "java/nio/file/CopyOption", Super: "java/lang/Object", Size: 8},
		"java/nio/file/OpenOption":                          {Name: "java/nio/file/OpenOption", Super: "java/lang/Object", Size: 8},
		"java/nio/file/WatchService":                        {Name: "java/nio/file/WatchService", Super: "java/lang/Object", Size: 16},
		"java/nio/file/WatchKey":                            {Name: "java/nio/file/WatchKey", Super: "java/lang/Object", Size: 16},
		"java/nio/file/WatchEvent":                          {Name: "java/nio/file/WatchEvent", Super: "java/lang/Object", Size: 32},
		"java/nio/file/WatchEvent$Kind":                     {Name: "java/nio/file/WatchEvent$Kind", Super: "java/lang/Object", Size: 24},
		"java/nio/file/WatchEvent$Modifier":                 {Name: "java/nio/file/WatchEvent$Modifier", Super: "java/lang/Object", Size: 8},
		"java/nio/file/StandardWatchEventKinds":             {Name: "java/nio/file/StandardWatchEventKinds", Super: "java/lang/Object", Size: 8},
		"java/nio/file/PathMatcher":                         {Name: "java/nio/file/PathMatcher", Super: "java/lang/Object", Size: 32},
		"java/nio/file/ClosedWatchServiceException":         {Name: "java/nio/file/ClosedWatchServiceException", Super: "java/lang/IllegalStateException", Size: 24},
		"java/nio/file/NoSuchFileException":                 {Name: "java/nio/file/NoSuchFileException", Super: "java/io/IOException", Size: 24},
		"java/nio/file/FileAlreadyExistsException":          {Name: "java/nio/file/FileAlreadyExistsException", Super: "java/io/IOException", Size: 24},
		"java/nio/file/DirectoryNotEmptyException":          {Name: "java/nio/file/DirectoryNotEmptyException", Super: "java/io/IOException", Size: 24},
		"java/nio/file/NotDirectoryException":               {Name: "java/nio/file/NotDirectoryException", Super: "java/io/IOException", Size: 24},
		"java/nio/file/FileSystemException":                 {Name: "java/nio/file/FileSystemException", Super: "java/io/IOException", Size: 24},
		"java/nio/file/attribute/BasicFileAttributes":       {Name: "java/nio/file/attribute/BasicFileAttributes", Super: "java/lang/Object", Size: 96},
		"java/nio/file/attribute/PosixFileAttributes":       {Name: "java/nio/file/attribute/PosixFileAttributes", Super: "java/nio/file/attribute/BasicFileAttributes", Size: 96},
		"java/nio/file/attribute/DosFileAttributes":         {Name: "java/nio/file/attribute/DosFileAttributes", Super: "java/nio/file/attribute/BasicFileAttributes", Size: 96},
		"java/nio/file/attribute/FileTime":                  {Name: "java/nio/file/attribute/FileTime", Super: "java/lang/Object", Size: 16},
		"java/nio/file/attribute/PosixFilePermission":       {Name: "java/nio/file/attribute/PosixFilePermission", Super: "java/lang/Enum", Size: 24},
		"java/nio/file/attribute/PosixFilePermissions":      {Name: "java/nio/file/attribute/PosixFilePermissions", Super: "java/lang/Object", Size: 8},
		"java/nio/file/attribute/FileAttribute":             {Name: "java/nio/file/attribute/FileAttribute", Super: "java/lang/Object", Size: 24},
		"java/nio/file/attribute/FileAttributeView":         {Name: "java/nio/file/attribute/FileAttributeView", Super: "java/lang/Object", Size: 8},
		"java/nio/file/attribute/BasicFileAttributeView":    {Name: "java/nio/file/attribute/BasicFileAttributeView", Super: "java/lang/Object", Size: 24},
		"java/nio/file/attribute/PosixFileAttributeView":    {Name: "java/nio/file/attribute/PosixFileAttributeView", Super: "java/nio/file/attribute/BasicFileAttributeView", Size: 24},
		"java/nio/file/attribute/DosFileAttributeView":      {Name: "java/nio/file/attribute/DosFileAttributeView", Super: "java/nio/file/attribute/BasicFileAttributeView", Size: 24},
		"java/nio/file/attribute/FileOwnerAttributeView":    {Name: "java/nio/file/attribute/FileOwnerAttributeView", Super: "java/nio/file/attribute/BasicFileAttributeView", Size: 24},
		"java/nio/file/attribute/UserPrincipal":             {Name: "java/nio/file/attribute/UserPrincipal", Super: "java/lang/Object", Size: 16},
		"java/nio/file/attribute/GroupPrincipal":            {Name: "java/nio/file/attribute/GroupPrincipal", Super: "java/nio/file/attribute/UserPrincipal", Size: 16},
		"java/net/URI":                                      {Name: "java/net/URI", Super: "java/lang/Object", Size: 16},
		"java/nio/file/SimpleFileVisitor":                   {Name: "java/nio/file/SimpleFileVisitor", Super: "java/lang/Object", Size: 8},
		"java/util/LinkedHashSet":                           {Name: "java/util/LinkedHashSet", Super: "java/lang/Object", Size: 16},
		"java/util/concurrent/CyclicBarrier":                {Name: "java/util/concurrent/CyclicBarrier", Super: "java/lang/Object", Size: 16},
		"java/util/concurrent/locks/ReentrantLock$Cond":     {Name: "java/util/concurrent/locks/ReentrantLock$Cond", Super: "java/lang/Object", Size: 16},
		"java/lang/reflect/Proxy":                           {Name: "java/lang/reflect/Proxy", Super: "java/lang/Object", Size: 8},
		"java/util/concurrent/atomic/AtomicInteger":         {Name: "java/util/concurrent/atomic/AtomicInteger", Super: "java/lang/Number", Size: 16},
		"java/util/concurrent/atomic/AtomicLong":            {Name: "java/util/concurrent/atomic/AtomicLong", Super: "java/lang/Number", Size: 16},
		"java/util/concurrent/atomic/AtomicBoolean":         {Name: "java/util/concurrent/atomic/AtomicBoolean", Super: "java/lang/Object", Size: 16},
		"java/util/concurrent/atomic/AtomicReference":       {Name: "java/util/concurrent/atomic/AtomicReference", Super: "java/lang/Object", Size: 16},
		"java/util/concurrent/locks/ReentrantLock":          {Name: "java/util/concurrent/locks/ReentrantLock", Super: "java/lang/Object", Size: 16},
		"java/lang/ThreadLocal":                             {Name: "java/lang/ThreadLocal", Super: "java/lang/Object", Size: 16},
		"java/util/concurrent/TimeUnit":                     {Name: "java/util/concurrent/TimeUnit", Super: "java/lang/Enum", Size: 24},
		"java/util/concurrent/Phaser":                       {Name: "java/util/concurrent/Phaser", Super: "java/lang/Object", Size: 16},
		"java/util/concurrent/Exchanger":                    {Name: "java/util/concurrent/Exchanger", Super: "java/lang/Object", Size: 16},
		"java/util/concurrent/LinkedTransferQueue":          {Name: "java/util/concurrent/LinkedTransferQueue", Super: "java/util/AbstractQueue", Size: 16},
		"java/util/concurrent/DelayQueue":                   {Name: "java/util/concurrent/DelayQueue", Super: "java/util/AbstractQueue", Size: 16},
		"java/util/concurrent/ConcurrentSkipListMap":        {Name: "java/util/concurrent/ConcurrentSkipListMap", Super: "java/util/AbstractMap", Size: 88},
		"java/util/concurrent/ConcurrentSkipListSet":        {Name: "java/util/concurrent/ConcurrentSkipListSet", Super: "java/lang/Object", Size: 16},
		"java/util/concurrent/CopyOnWriteArrayList":         {Name: "java/util/concurrent/CopyOnWriteArrayList", Super: "java/lang/Object", Size: 24},
		"java/util/concurrent/CopyOnWriteArraySet":          {Name: "java/util/concurrent/CopyOnWriteArraySet", Super: "java/lang/Object", Size: 16},
		"java/util/concurrent/ScheduledThreadPoolExecutor":  {Name: "java/util/concurrent/ScheduledThreadPoolExecutor", Super: "java/util/concurrent/ThreadPoolExecutor", Size: 16},
		"java/util/concurrent/ExecutorCompletionService":    {Name: "java/util/concurrent/ExecutorCompletionService", Super: "java/lang/Object", Size: 16},
		"java/util/concurrent/TimeoutException":             {Name: "java/util/concurrent/TimeoutException", Super: "java/lang/Exception", Size: 24},
		"java/util/concurrent/RejectedExecutionException":   {Name: "java/util/concurrent/RejectedExecutionException", Super: "java/lang/RuntimeException", Size: 24},
		"java/util/concurrent/ConcurrentHashMap":            {Name: "java/util/concurrent/ConcurrentHashMap", Super: "java/util/AbstractMap", Size: 56},
		"java/util/concurrent/ConcurrentHashMap$KeySetView": {Name: "java/util/concurrent/ConcurrentHashMap$KeySetView", Super: "java/util/AbstractSet", Size: 16},
		"java/util/concurrent/ForkJoinTask":                 {Name: "java/util/concurrent/ForkJoinTask", Super: "java/util/concurrent/Future", Size: 16},
		"java/util/concurrent/RecursiveTask":                {Name: "java/util/concurrent/RecursiveTask", Super: "java/util/concurrent/ForkJoinTask", Size: 16},
		"java/util/concurrent/RecursiveAction":              {Name: "java/util/concurrent/RecursiveAction", Super: "java/util/concurrent/ForkJoinTask", Size: 16},
		"java/util/concurrent/ForkJoinPool":                 {Name: "java/util/concurrent/ForkJoinPool", Super: "java/util/concurrent/ExecutorService", Size: 16},
		"java/util/concurrent/ForkJoinWorkerThread":         {Name: "java/util/concurrent/ForkJoinWorkerThread", Super: "java/lang/Thread", Size: 16},
		"java/util/concurrent/ForkJoinPool$ForkJoinWorkerThreadFactory": {Name: "java/util/concurrent/ForkJoinPool$ForkJoinWorkerThreadFactory", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{{"newThread", "(Ljava/util/concurrent/ForkJoinPool;)Ljava/util/concurrent/ForkJoinWorkerThread;"}}},
		"java/util/concurrent/ForkJoinPool$ManagedBlocker": {Name: "java/util/concurrent/ForkJoinPool$ManagedBlocker", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{{"block", "()Z"}, {"isReleasable", "()Z"}}},
		"java/util/AbstractMap":                                   {Name: "java/util/AbstractMap", Super: "java/lang/Object", Size: 32},
		"java/nio/charset/Charset":                                {Name: "java/nio/charset/Charset", Super: "java/lang/Object", Size: 32},
		"java/nio/charset/StandardCharsets":                       {Name: "java/nio/charset/StandardCharsets", Super: "java/lang/Object", Size: 8},
		"java/nio/charset/CharsetEncoder":                         {Name: "java/nio/charset/CharsetEncoder", Super: "java/lang/Object", Size: 16},
		"java/nio/charset/CharsetDecoder":                         {Name: "java/nio/charset/CharsetDecoder", Super: "java/lang/Object", Size: 16},
		"java/nio/CharBuffer":                                     {Name: "java/nio/CharBuffer", Super: "java/nio/Buffer", Size: 16},
		"java/nio/charset/CoderResult":                            {Name: "java/nio/charset/CoderResult", Super: "java/lang/Object", Size: 16},
		"java/nio/charset/CodingErrorAction":                      {Name: "java/nio/charset/CodingErrorAction", Super: "java/lang/Object", Size: 16},
		"java/nio/charset/spi/CharsetProvider":                    {Name: "java/nio/charset/spi/CharsetProvider", Super: "java/lang/Object", Size: 8},
		"java/nio/charset/CharacterCodingException":               {Name: "java/nio/charset/CharacterCodingException", Super: "java/io/IOException", Size: 24},
		"java/nio/charset/MalformedInputException":                {Name: "java/nio/charset/MalformedInputException", Super: "java/nio/charset/CharacterCodingException", Size: 24},
		"java/nio/charset/UnmappableCharacterException":           {Name: "java/nio/charset/UnmappableCharacterException", Super: "java/nio/charset/CharacterCodingException", Size: 24},
		"java/nio/charset/IllegalCharsetNameException":            {Name: "java/nio/charset/IllegalCharsetNameException", Super: "java/lang/IllegalArgumentException", Size: 24},
		"java/nio/charset/UnsupportedCharsetException":            {Name: "java/nio/charset/UnsupportedCharsetException", Super: "java/lang/IllegalArgumentException", Size: 24},
		"java/nio/BufferUnderflowException":                       {Name: "java/nio/BufferUnderflowException", Super: "java/lang/RuntimeException", Size: 24},
		"java/nio/BufferOverflowException":                        {Name: "java/nio/BufferOverflowException", Super: "java/lang/RuntimeException", Size: 24},
		"java/nio/ReadOnlyBufferException":                        {Name: "java/nio/ReadOnlyBufferException", Super: "java/lang/UnsupportedOperationException", Size: 24},
		"java/nio/file/Path":                                      {Name: "java/nio/file/Path", Super: "java/lang/Object", Size: 24},
		"java/nio/file/Paths":                                     {Name: "java/nio/file/Paths", Super: "java/lang/Object", Size: 8},
		"java/nio/file/Files":                                     {Name: "java/nio/file/Files", Super: "java/lang/Object", Size: 8},
		"java/nio/Buffer":                                         {Name: "java/nio/Buffer", Super: "java/lang/Object", Size: 16},
		"java/nio/ByteBuffer":                                     {Name: "java/nio/ByteBuffer", Super: "java/nio/Buffer", Size: 16},
		"java/nio/ByteOrder":                                      {Name: "java/nio/ByteOrder", Super: "java/lang/Object", Size: 16},
		"java/util/Base64":                                        {Name: "java/util/Base64", Super: "java/lang/Object", Size: 8},
		"java/util/Base64$Encoder":                                {Name: "java/util/Base64$Encoder", Super: "java/lang/Object", Size: 16},
		"java/util/Base64$Decoder":                                {Name: "java/util/Base64$Decoder", Super: "java/lang/Object", Size: 16},
		"java/net/InetAddress":                                    {Name: "java/net/InetAddress", Super: "java/lang/Object", Size: 48},
		"java/net/Inet4Address":                                   {Name: "java/net/Inet4Address", Super: "java/net/InetAddress", Size: 48},
		"java/net/Inet6Address":                                   {Name: "java/net/Inet6Address", Super: "java/net/InetAddress", Size: 48},
		"java/net/NetworkInterface":                               {Name: "java/net/NetworkInterface", Super: "java/lang/Object", Size: 32},
		"java/net/InterfaceAddress":                               {Name: "java/net/InterfaceAddress", Super: "java/lang/Object", Size: 32},
		"java/net/UnixDomainSocketAddress":                        {Name: "java/net/UnixDomainSocketAddress", Super: "java/net/SocketAddress", Size: 16},
		"java/net/StandardProtocolFamily":                         {Name: "java/net/StandardProtocolFamily", Super: "java/lang/Enum", Size: 24},
		"java/net/StandardSocketOptions":                          {Name: "java/net/StandardSocketOptions", Super: "java/lang/Object", Size: 8},
		"java/net/StdSocketOption":                                {Name: "java/net/StdSocketOption", Super: "java/lang/Object", Size: 32},
		"java/net/MulticastSocket":                                {Name: "java/net/MulticastSocket", Super: "java/net/DatagramSocket", Size: 16},
		"java/nio/channels/SocketChannel":                         {Name: "java/nio/channels/SocketChannel", Super: "java/nio/channels/SelectableChannel", Size: 16},
		"java/nio/channels/ServerSocketChannel":                   {Name: "java/nio/channels/ServerSocketChannel", Super: "java/nio/channels/SelectableChannel", Size: 16},
		"java/nio/channels/SelectableChannel":                     {Name: "java/nio/channels/SelectableChannel", Super: "java/lang/Object", Size: 16},
		"java/nio/channels/Selector":                              {Name: "java/nio/channels/Selector", Super: "java/lang/Object", Size: 16},
		"java/nio/channels/SelectionKey":                          {Name: "java/nio/channels/SelectionKey", Super: "java/lang/Object", Size: 16},
		"java/net/URISyntaxException":                             {Name: "java/net/URISyntaxException", Super: "java/lang/Exception", Size: 64},
		"java/net/URL":                                            {Name: "java/net/URL", Super: "java/lang/Object", Size: 16},
		"java/net/URLStreamHandler":                               {Name: "java/net/URLStreamHandler", Super: "java/lang/Object", Size: 16},
		"java/net/URLConnection":                                  {Name: "java/net/URLConnection", Super: "java/lang/Object", Size: 16},
		"java/net/HttpURLConnection":                              {Name: "java/net/HttpURLConnection", Super: "java/net/URLConnection", Size: 16},
		"java/net/JarURLConnection":                               {Name: "java/net/JarURLConnection", Super: "java/net/URLConnection", Size: 16},
		"sun/net/www/protocol/file/FileURLConnection":             {Name: "sun/net/www/protocol/file/FileURLConnection", Super: "java/net/URLConnection", Size: 16},
		"sun/net/www/protocol/jar/JarURLConnection":               {Name: "sun/net/www/protocol/jar/JarURLConnection", Super: "java/net/JarURLConnection", Size: 16},
		"sun/net/www/protocol/jrt/JavaRuntimeURLConnection":       {Name: "sun/net/www/protocol/jrt/JavaRuntimeURLConnection", Super: "java/net/URLConnection", Size: 16},
		"java/net/IDN":                                            {Name: "java/net/IDN", Super: "java/lang/Object", Size: 8},
		"java/net/PasswordAuthentication":                         {Name: "java/net/PasswordAuthentication", Super: "java/lang/Object", Size: 24},
		"java/net/Authenticator":                                  {Name: "java/net/Authenticator", Super: "java/lang/Object", Size: 16},
		"java/net/Authenticator$RequestorType":                    {Name: "java/net/Authenticator$RequestorType", Super: "java/lang/Enum", Size: 24},
		"java/net/CookieHandler":                                  {Name: "java/net/CookieHandler", Super: "java/lang/Object", Size: 16},
		"java/net/CookieManager":                                  {Name: "java/net/CookieManager", Super: "java/net/CookieHandler", Size: 16},
		"jc/CookieStoreImpl":                                      {Name: "jc/CookieStoreImpl", Super: "java/lang/Object", Size: 16},
		"jc/CookiePolicyImpl":                                     {Name: "jc/CookiePolicyImpl", Super: "java/lang/Object", Size: 16},
		"java/net/HttpCookie":                                     {Name: "java/net/HttpCookie", Super: "java/lang/Object", Size: 16},
		"java/net/ProxySelector":                                  {Name: "java/net/ProxySelector", Super: "java/lang/Object", Size: 16},
		"jc/ProxySelectorImpl":                                    {Name: "jc/ProxySelectorImpl", Super: "java/net/ProxySelector", Size: 24},
		"java/net/ProtocolException":                              {Name: "java/net/ProtocolException", Super: "java/io/IOException", Size: 24},
		"java/net/Proxy":                                          {Name: "java/net/Proxy", Super: "java/lang/Object", Size: 16},
		"java/net/Proxy$Type":                                     {Name: "java/net/Proxy$Type", Super: "java/lang/Enum", Size: 24},
		"java/net/SocketAddress":                                  {Name: "java/net/SocketAddress", Super: "java/lang/Object", Size: 8},
		"java/net/InetSocketAddress":                              {Name: "java/net/InetSocketAddress", Super: "java/net/SocketAddress", Size: 16},
		"java/security/Permission":                                {Name: "java/security/Permission", Super: "java/lang/Object", Size: 8},
		"java/net/UnknownHostException":                           {Name: "java/net/UnknownHostException", Super: "java/io/IOException", Size: 24},
		"java/net/MalformedURLException":                          {Name: "java/net/MalformedURLException", Super: "java/io/IOException", Size: 24},
		"java/net/Socket":                                         {Name: "java/net/Socket", Super: "java/lang/Object", Size: 16},
		"java/net/DatagramSocket":                                 {Name: "java/net/DatagramSocket", Super: "java/lang/Object", Size: 16},
		"java/net/DatagramPacket":                                 {Name: "java/net/DatagramPacket", Super: "java/lang/Object", Size: 16},
		"java/net/SocketTimeoutException":                         {Name: "java/net/SocketTimeoutException", Super: "java/io/IOException", Size: 24},
		"java/net/ServerSocket":                                   {Name: "java/net/ServerSocket", Super: "java/lang/Object", Size: 16},
		"java/net/ConnectException":                               {Name: "java/net/ConnectException", Super: "java/io/IOException", Size: 24},
		"java/net/BindException":                                  {Name: "java/net/BindException", Super: "java/io/IOException", Size: 24},
		"java/net/SocketException":                                {Name: "java/net/SocketException", Super: "java/io/IOException", Size: 24},
		"java/lang/reflect/AccessibleObject":                      {Name: "java/lang/reflect/AccessibleObject", Super: "java/lang/Object", Size: 16},
		"java/lang/reflect/Executable":                            {Name: "java/lang/reflect/Executable", Super: "java/lang/reflect/AccessibleObject", Size: 16},
		"java/lang/reflect/Method":                                {Name: "java/lang/reflect/Method", Super: "java/lang/reflect/Executable", Size: 16},
		"java/lang/reflect/Field":                                 {Name: "java/lang/reflect/Field", Super: "java/lang/reflect/AccessibleObject", Size: 16},
		"java/lang/reflect/Constructor":                           {Name: "java/lang/reflect/Constructor", Super: "java/lang/reflect/Executable", Size: 16},
		"java/lang/ReflectiveOperationException":                  {Name: "java/lang/ReflectiveOperationException", Super: "java/lang/Exception", Size: 24},
		"java/lang/ClassNotFoundException":                        {Name: "java/lang/ClassNotFoundException", Super: "java/lang/ReflectiveOperationException", Size: 24},
		"java/lang/NoSuchMethodException":                         {Name: "java/lang/NoSuchMethodException", Super: "java/lang/ReflectiveOperationException", Size: 24},
		"java/lang/NoSuchFieldException":                          {Name: "java/lang/NoSuchFieldException", Super: "java/lang/ReflectiveOperationException", Size: 24},
		"java/lang/IllegalAccessException":                        {Name: "java/lang/IllegalAccessException", Super: "java/lang/ReflectiveOperationException", Size: 24},
		"java/lang/InstantiationException":                        {Name: "java/lang/InstantiationException", Super: "java/lang/ReflectiveOperationException", Size: 24},
		"java/lang/reflect/InvocationTargetException":             {Name: "java/lang/reflect/InvocationTargetException", Super: "java/lang/ReflectiveOperationException", Size: 24},
		"java/util/concurrent/atomic/AtomicIntegerArray":          {Name: "java/util/concurrent/atomic/AtomicIntegerArray", Super: "java/lang/Object", Size: 16},
		"java/util/concurrent/atomic/AtomicLongArray":             {Name: "java/util/concurrent/atomic/AtomicLongArray", Super: "java/lang/Object", Size: 16},
		"java/util/concurrent/atomic/AtomicReferenceArray":        {Name: "java/util/concurrent/atomic/AtomicReferenceArray", Super: "java/lang/Object", Size: 16},
		"java/util/concurrent/atomic/LongAdder":                   {Name: "java/util/concurrent/atomic/LongAdder", Super: "java/lang/Number", Size: 16},
		"java/util/concurrent/atomic/DoubleAdder":                 {Name: "java/util/concurrent/atomic/DoubleAdder", Super: "java/lang/Number", Size: 16},
		"java/util/concurrent/atomic/LongAccumulator":             {Name: "java/util/concurrent/atomic/LongAccumulator", Super: "java/lang/Number", Size: 16},
		"java/util/concurrent/atomic/DoubleAccumulator":           {Name: "java/util/concurrent/atomic/DoubleAccumulator", Super: "java/lang/Number", Size: 16},
		"java/util/concurrent/atomic/AtomicMarkableReference":     {Name: "java/util/concurrent/atomic/AtomicMarkableReference", Super: "java/lang/Object", Size: 24},
		"java/util/concurrent/atomic/AtomicStampedReference":      {Name: "java/util/concurrent/atomic/AtomicStampedReference", Super: "java/lang/Object", Size: 24},
		"java/util/concurrent/atomic/AtomicIntegerFieldUpdater":   {Name: "java/util/concurrent/atomic/AtomicIntegerFieldUpdater", Super: "java/lang/Object", Size: 16},
		"java/util/concurrent/atomic/AtomicLongFieldUpdater":      {Name: "java/util/concurrent/atomic/AtomicLongFieldUpdater", Super: "java/lang/Object", Size: 16},
		"java/util/concurrent/atomic/AtomicReferenceFieldUpdater": {Name: "java/util/concurrent/atomic/AtomicReferenceFieldUpdater", Super: "java/lang/Object", Size: 16},
		"java/lang/invoke/MethodHandles":                          {Name: "java/lang/invoke/MethodHandles", Super: "java/lang/Object", Size: 8},
		"java/lang/invoke/LambdaMetafactory":                      {Name: "java/lang/invoke/LambdaMetafactory", Super: "java/lang/Object", Size: 8},
		"java/lang/invoke/MethodHandles$Lookup":                   {Name: "java/lang/invoke/MethodHandles$Lookup", Super: "java/lang/Object", Size: 16},
		"java/lang/invoke/MethodHandles$Lookup$ClassOption":       {Name: "java/lang/invoke/MethodHandles$Lookup$ClassOption", Super: "java/lang/Enum", Size: 24},
		"java/lang/invoke/MethodHandle":                           {Name: "java/lang/invoke/MethodHandle", Super: "java/lang/Object", Size: 16},
		"java/lang/invoke/MethodType":                             {Name: "java/lang/invoke/MethodType", Super: "java/lang/Object", Size: 16},
		"java/lang/invoke/CallSite":                               {Name: "java/lang/invoke/CallSite", Super: "java/lang/Object", Size: 16},
		"java/lang/invoke/ConstantCallSite":                       {Name: "java/lang/invoke/ConstantCallSite", Super: "java/lang/invoke/CallSite", Size: 16},
		"java/lang/invoke/MutableCallSite":                        {Name: "java/lang/invoke/MutableCallSite", Super: "java/lang/invoke/CallSite", Size: 16},
		"java/lang/invoke/VolatileCallSite":                       {Name: "java/lang/invoke/VolatileCallSite", Super: "java/lang/invoke/CallSite", Size: 16},
		"java/lang/invoke/WrongMethodTypeException":               {Name: "java/lang/invoke/WrongMethodTypeException", Super: "java/lang/RuntimeException", Size: 24},
		"java/lang/invoke/VarHandle":                              {Name: "java/lang/invoke/VarHandle", Super: "java/lang/Object", Size: 16},
		"java/lang/invoke/VarHandle$AccessMode":                   {Name: "java/lang/invoke/VarHandle$AccessMode", Super: "java/lang/Enum", Size: 24},
		"java/lang/invoke/MethodHandleInfo":                       {Name: "java/lang/invoke/MethodHandleInfo", Super: "java/lang/Object", Size: 16},
	} {
		builtinDefs[name] = def
	}
}

// builtinInterfaces adds the JDK interfaces whose methods must be visible to
// the itable resolver even though no class file is loaded for them.
func init() {
	for name, def := range map[string]builtinDef{
		"java/lang/reflect/InvocationHandler": {Name: "java/lang/reflect/InvocationHandler", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{{"invoke", "(Ljava/lang/Object;Ljava/lang/reflect/Method;[Ljava/lang/Object;)Ljava/lang/Object;"}}},
		"java/util/concurrent/locks/Lock": {Name: "java/util/concurrent/locks/Lock", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{{"lock", "()V"}, {"lockInterruptibly", "()V"}, {"unlock", "()V"},
				{"tryLock", "()Z"}}},
		"java/util/Enumeration": {Name: "java/util/Enumeration", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{{"hasMoreElements", "()Z"}, {"nextElement", "()Ljava/lang/Object;"}}},
		"java/nio/file/FileVisitor": {Name: "java/nio/file/FileVisitor", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{{"visitFile", "(Ljava/nio/file/Path;Ljava/nio/file/attribute/BasicFileAttributes;)Ljava/nio/file/FileVisitResult;"},
				{"preVisitDirectory", "(Ljava/nio/file/Path;Ljava/nio/file/attribute/BasicFileAttributes;)Ljava/nio/file/FileVisitResult;"},
				{"postVisitDirectory", "(Ljava/nio/file/Path;Ljava/io/IOException;)Ljava/nio/file/FileVisitResult;"},
				{"visitFileFailed", "(Ljava/nio/file/Path;Ljava/io/IOException;)Ljava/nio/file/FileVisitResult;"}}},
		"java/util/concurrent/BlockingDeque": {Name: "java/util/concurrent/BlockingDeque", Super: "java/util/concurrent/BlockingQueue", IsIface: true,
			Methods: [][2]string{{"putFirst", "(Ljava/lang/Object;)V"}, {"putLast", "(Ljava/lang/Object;)V"},
				{"takeFirst", "()Ljava/lang/Object;"}, {"takeLast", "()Ljava/lang/Object;"},
				{"offerFirst", "(Ljava/lang/Object;)Z"}, {"offerLast", "(Ljava/lang/Object;)Z"},
				{"pollFirst", "()Ljava/lang/Object;"}, {"pollLast", "()Ljava/lang/Object;"},
				{"peekFirst", "()Ljava/lang/Object;"}, {"peekLast", "()Ljava/lang/Object;"}}},
		"java/util/concurrent/BlockingQueue": {Name: "java/util/concurrent/BlockingQueue", Super: "java/util/concurrent/Queue", IsIface: true,
			Methods: [][2]string{{"put", "(Ljava/lang/Object;)V"}, {"take", "()Ljava/lang/Object;"},
				{"offer", "(Ljava/lang/Object;)Z"}, {"offer", "(Ljava/lang/Object;JLjava/util/concurrent/TimeUnit;)Z"},
				{"poll", "(JLjava/util/concurrent/TimeUnit;)Ljava/lang/Object;"},
				{"remainingCapacity", "()I"}, {"drainTo", "(Ljava/util/Collection;)I"},
				{"drainTo", "(Ljava/util/Collection;I)I"}}},
		"java/util/concurrent/locks/Condition": {Name: "java/util/concurrent/locks/Condition", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{{"await", "()V"}, {"await", "(JLjava/util/concurrent/TimeUnit;)Z"},
				{"signal", "()V"}, {"signalAll", "()V"}, {"awaitUninterruptibly", "()V"}}},
		"java/util/concurrent/locks/ReadWriteLock": {Name: "java/util/concurrent/locks/ReadWriteLock", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{{"readLock", "()Ljava/util/concurrent/locks/Lock;"},
				{"writeLock", "()Ljava/util/concurrent/locks/Lock;"}}},
		"java/util/concurrent/Callable": {Name: "java/util/concurrent/Callable", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{{"call", "()Ljava/lang/Object;"}}},
		"java/lang/Comparable": {Name: "java/lang/Comparable", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{{"compareTo", "(Ljava/lang/Object;)I"}}},
		"java/lang/Runnable": {Name: "java/lang/Runnable", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{{"run", "()V"}}},
		"java/lang/Thread$UncaughtExceptionHandler": {Name: "java/lang/Thread$UncaughtExceptionHandler", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{{"uncaughtException", "(Ljava/lang/Thread;Ljava/lang/Throwable;)V"}}},
		"java/lang/Iterable": {Name: "java/lang/Iterable", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{{"iterator", "()Ljava/util/Iterator;"}}},
		"java/lang/CharSequence": {Name: "java/lang/CharSequence", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{{"length", "()I"}, {"charAt", "(I)C"}, {"subSequence", "(II)Ljava/lang/CharSequence;"}, {"toString", "()Ljava/lang/String;"}}},
		"java/lang/Cloneable":  {Name: "java/lang/Cloneable", Super: "java/lang/Object", IsIface: true},
		"java/io/Serializable": {Name: "java/io/Serializable", Super: "java/lang/Object", IsIface: true},
		"java/util/Iterator": {Name: "java/util/Iterator", Super: "java/lang/Object", Size: 24, IsIface: true,
			Methods: [][2]string{{"hasNext", "()Z"}, {"next", "()Ljava/lang/Object;"}, {"remove", "()V"}}},
		"java/util/Collection": {Name: "java/util/Collection", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{{"size", "()I"}, {"isEmpty", "()Z"}, {"contains", "(Ljava/lang/Object;)Z"},
				{"add", "(Ljava/lang/Object;)Z"}, {"remove", "(Ljava/lang/Object;)Z"}, {"clear", "()V"},
				{"toArray", "()[Ljava/lang/Object;"}}},
		"java/util/List": {Name: "java/util/List", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{{"size", "()I"}, {"isEmpty", "()Z"}, {"contains", "(Ljava/lang/Object;)Z"},
				{"add", "(Ljava/lang/Object;)Z"}, {"remove", "(Ljava/lang/Object;)Z"}, {"clear", "()V"},
				{"toArray", "()[Ljava/lang/Object;"}, {"get", "(I)Ljava/lang/Object;"},
				{"set", "(ILjava/lang/Object;)Ljava/lang/Object;"}, {"add", "(ILjava/lang/Object;)V"},
				{"remove", "(I)Ljava/lang/Object;"}, {"indexOf", "(Ljava/lang/Object;)I"}}},
		"java/util/Map": {Name: "java/util/Map", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{{"size", "()I"}, {"isEmpty", "()Z"}, {"containsKey", "(Ljava/lang/Object;)Z"},
				{"containsValue", "(Ljava/lang/Object;)Z"}, {"get", "(Ljava/lang/Object;)Ljava/lang/Object;"},
				{"put", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;"},
				{"remove", "(Ljava/lang/Object;)Ljava/lang/Object;"}, {"clear", "()V"}}},
		"java/util/function/Function": {Name: "java/util/function/Function", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{{"apply", "(Ljava/lang/Object;)Ljava/lang/Object;"}}},
		"java/util/function/BiPredicate": {Name: "java/util/function/BiPredicate", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{{"test", "(Ljava/lang/Object;Ljava/lang/Object;)Z"}}},
		"java/util/function/BinaryOperator": {Name: "java/util/function/BinaryOperator", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{{"apply", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;"}}},
		"java/util/function/BiConsumer": {Name: "java/util/function/BiConsumer", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{{"accept", "(Ljava/lang/Object;Ljava/lang/Object;)V"}}},
		"java/util/function/BiFunction": {Name: "java/util/function/BiFunction", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{{"apply", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;"}}},
		"java/util/function/Predicate": {Name: "java/util/function/Predicate", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{{"test", "(Ljava/lang/Object;)Z"}}},
		"java/util/function/Consumer": {Name: "java/util/function/Consumer", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{{"accept", "(Ljava/lang/Object;)V"}}},
		"java/util/function/Supplier": {Name: "java/util/function/Supplier", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{{"get", "()Ljava/lang/Object;"}}},
		"java/util/function/ToIntFunction": {Name: "java/util/function/ToIntFunction", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{{"applyAsInt", "(Ljava/lang/Object;)I"}}},
		"java/util/function/ToIntBiFunction": {Name: "java/util/function/ToIntBiFunction", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{{"applyAsInt", "(Ljava/lang/Object;Ljava/lang/Object;)I"}}},
		"java/util/function/ToLongFunction": {Name: "java/util/function/ToLongFunction", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{{"applyAsLong", "(Ljava/lang/Object;)J"}}},
		"java/util/function/ToLongBiFunction": {Name: "java/util/function/ToLongBiFunction", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{{"applyAsLong", "(Ljava/lang/Object;Ljava/lang/Object;)J"}}},
		"java/util/function/ToDoubleFunction": {Name: "java/util/function/ToDoubleFunction", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{{"applyAsDouble", "(Ljava/lang/Object;)D"}}},
		"java/util/function/ToDoubleBiFunction": {Name: "java/util/function/ToDoubleBiFunction", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{{"applyAsDouble", "(Ljava/lang/Object;Ljava/lang/Object;)D"}}},
		"java/util/function/IntUnaryOperator": {Name: "java/util/function/IntUnaryOperator", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{{"applyAsInt", "(I)I"}}},
		"java/util/function/IntPredicate": {Name: "java/util/function/IntPredicate", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{{"test", "(I)Z"}}},
		"java/util/function/IntConsumer": {Name: "java/util/function/IntConsumer", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{{"accept", "(I)V"}}},
		"java/util/function/IntBinaryOperator": {Name: "java/util/function/IntBinaryOperator", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{{"applyAsInt", "(II)I"}}},
		"java/util/function/LongUnaryOperator": {Name: "java/util/function/LongUnaryOperator", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{{"applyAsLong", "(J)J"}}},
		"java/util/function/LongBinaryOperator": {Name: "java/util/function/LongBinaryOperator", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{{"applyAsLong", "(JJ)J"}}},
		"java/util/function/DoubleUnaryOperator": {Name: "java/util/function/DoubleUnaryOperator", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{{"applyAsDouble", "(D)D"}}},
		"java/util/function/DoubleBinaryOperator": {Name: "java/util/function/DoubleBinaryOperator", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{{"applyAsDouble", "(DD)D"}}},
		"java/util/function/UnaryOperator": {Name: "java/util/function/UnaryOperator", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{{"apply", "(Ljava/lang/Object;)Ljava/lang/Object;"}}},
		"java/util/Queue": {Name: "java/util/Queue", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{{"add", "(Ljava/lang/Object;)Z"}, {"offer", "(Ljava/lang/Object;)Z"},
				{"remove", "()Ljava/lang/Object;"}, {"poll", "()Ljava/lang/Object;"},
				{"element", "()Ljava/lang/Object;"}, {"peek", "()Ljava/lang/Object;"},
				{"size", "()I"}, {"isEmpty", "()Z"}}},
		"java/util/Deque": {Name: "java/util/Deque", Super: "java/util/Queue", IsIface: true,
			Methods: [][2]string{{"addFirst", "(Ljava/lang/Object;)V"}, {"addLast", "(Ljava/lang/Object;)V"},
				{"offerFirst", "(Ljava/lang/Object;)Z"}, {"offerLast", "(Ljava/lang/Object;)Z"},
				{"removeFirst", "()Ljava/lang/Object;"}, {"removeLast", "()Ljava/lang/Object;"},
				{"pollFirst", "()Ljava/lang/Object;"}, {"pollLast", "()Ljava/lang/Object;"},
				{"getFirst", "()Ljava/lang/Object;"}, {"getLast", "()Ljava/lang/Object;"},
				{"peekFirst", "()Ljava/lang/Object;"}, {"peekLast", "()Ljava/lang/Object;"},
				{"push", "(Ljava/lang/Object;)V"}, {"pop", "()Ljava/lang/Object;"},
				{"removeFirstOccurrence", "(Ljava/lang/Object;)Z"}, {"removeLastOccurrence", "(Ljava/lang/Object;)Z"}}},
		"java/net/ProtocolFamily": {Name: "java/net/ProtocolFamily", Super: "java/lang/Object", IsIface: true},
		"java/net/SocketOption": {Name: "java/net/SocketOption", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{{"name", "()Ljava/lang/String;"}, {"type", "()Ljava/lang/Class;"}}},
		"java/io/Closeable": {Name: "java/io/Closeable", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{{"close", "()V"}}},
		"java/lang/AutoCloseable": {Name: "java/lang/AutoCloseable", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{{"close", "()V"}}},
		"java/nio/channels/Channel": {Name: "java/nio/channels/Channel", Super: "java/io/Closeable", IsIface: true,
			Methods: [][2]string{{"isOpen", "()Z"}, {"close", "()V"}}},
		"java/nio/channels/ReadableByteChannel": {Name: "java/nio/channels/ReadableByteChannel", Super: "java/nio/channels/Channel", IsIface: true,
			Methods: [][2]string{{"read", "(Ljava/nio/ByteBuffer;)I"}}},
		"java/nio/channels/WritableByteChannel": {Name: "java/nio/channels/WritableByteChannel", Super: "java/nio/channels/Channel", IsIface: true,
			Methods: [][2]string{{"write", "(Ljava/nio/ByteBuffer;)I"}}},
		"java/nio/channels/ByteChannel": {Name: "java/nio/channels/ByteChannel", Super: "java/nio/channels/ReadableByteChannel", IsIface: true,
			Methods: [][2]string{{"read", "(Ljava/nio/ByteBuffer;)I"}, {"write", "(Ljava/nio/ByteBuffer;)I"}}},
		"java/nio/channels/SeekableByteChannel": {Name: "java/nio/channels/SeekableByteChannel", Super: "java/nio/channels/ByteChannel", IsIface: true,
			Methods: [][2]string{{"read", "(Ljava/nio/ByteBuffer;)I"}, {"write", "(Ljava/nio/ByteBuffer;)I"},
				{"position", "()J"}, {"position", "(J)Ljava/nio/channels/SeekableByteChannel;"},
				{"size", "()J"}, {"truncate", "(J)Ljava/nio/channels/SeekableByteChannel;"},
				{"isOpen", "()Z"}, {"close", "()V"}}},
		"java/nio/channels/NetworkChannel": {Name: "java/nio/channels/NetworkChannel", Super: "java/nio/channels/Channel", IsIface: true,
			Methods: [][2]string{{"bind", "(Ljava/net/SocketAddress;)Ljava/nio/channels/NetworkChannel;"},
				{"getLocalAddress", "()Ljava/net/SocketAddress;"},
				{"setOption", "(Ljava/net/SocketOption;Ljava/lang/Object;)Ljava/nio/channels/NetworkChannel;"},
				{"getOption", "(Ljava/net/SocketOption;)Ljava/lang/Object;"},
				{"supportedOptions", "()Ljava/util/Set;"}}},
		"java/util/Set": {Name: "java/util/Set", Super: "java/lang/Object", Size: 24, IsIface: true,
			Methods: [][2]string{{"size", "()I"}, {"isEmpty", "()Z"}, {"contains", "(Ljava/lang/Object;)Z"},
				{"add", "(Ljava/lang/Object;)Z"}, {"remove", "(Ljava/lang/Object;)Z"}, {"clear", "()V"}}},
		"java/util/concurrent/Delayed": {Name: "java/util/concurrent/Delayed", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{{"getDelay", "(Ljava/util/concurrent/TimeUnit;)J"}, {"compareTo", "(Ljava/lang/Object;)I"}}},
		"java/util/concurrent/TransferQueue": {Name: "java/util/concurrent/TransferQueue", Super: "java/util/concurrent/BlockingQueue", IsIface: true,
			Methods: [][2]string{{"transfer", "(Ljava/lang/Object;)V"}, {"tryTransfer", "(Ljava/lang/Object;)Z"},
				{"tryTransfer", "(Ljava/lang/Object;JLjava/util/concurrent/TimeUnit;)Z"}}},
		"java/util/concurrent/ScheduledFuture": {Name: "java/util/concurrent/ScheduledFuture", Super: "java/lang/Object", Size: 16, IsIface: true,
			Methods: [][2]string{{"getDelay", "(Ljava/util/concurrent/TimeUnit;)J"}, {"cancel", "(Z)Z"},
				{"isCancelled", "()Z"}, {"isDone", "()Z"}, {"get", "()Ljava/lang/Object;"},
				{"get", "(JLjava/util/concurrent/TimeUnit;)Ljava/lang/Object;"}}},
		"java/util/concurrent/ScheduledExecutorService": {Name: "java/util/concurrent/ScheduledExecutorService", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{{"schedule", "(Ljava/lang/Runnable;JLjava/util/concurrent/TimeUnit;)Ljava/util/concurrent/ScheduledFuture;"},
				{"schedule", "(Ljava/util/concurrent/Callable;JLjava/util/concurrent/TimeUnit;)Ljava/util/concurrent/ScheduledFuture;"},
				{"scheduleAtFixedRate", "(Ljava/lang/Runnable;JJLjava/util/concurrent/TimeUnit;)Ljava/util/concurrent/ScheduledFuture;"},
				{"scheduleWithFixedDelay", "(Ljava/lang/Runnable;JJLjava/util/concurrent/TimeUnit;)Ljava/util/concurrent/ScheduledFuture;"},
				{"shutdown", "()V"}, {"shutdownNow", "()Ljava/util/List;"}, {"isShutdown", "()Z"},
				{"isTerminated", "()Z"}, {"awaitTermination", "(JLjava/util/concurrent/TimeUnit;)Z"}}},
		"java/util/concurrent/CompletionService": {Name: "java/util/concurrent/CompletionService", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{{"submit", "(Ljava/util/concurrent/Callable;)Ljava/util/concurrent/Future;"},
				{"submit", "(Ljava/lang/Runnable;Ljava/lang/Object;)Ljava/util/concurrent/Future;"},
				{"take", "()Ljava/util/concurrent/Future;"},
				{"poll", "()Ljava/util/concurrent/Future;"},
				{"poll", "(JLjava/util/concurrent/TimeUnit;)Ljava/util/concurrent/Future;"}}},
		"java/net/CookiePolicy": {Name: "java/net/CookiePolicy", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{{"shouldAccept", "(Ljava/net/URI;Ljava/net/HttpCookie;)Z"}}},
		"java/net/CookieStore": {Name: "java/net/CookieStore", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{{"add", "(Ljava/net/URI;Ljava/net/HttpCookie;)V"},
				{"get", "(Ljava/net/URI;)Ljava/util/List;"}, {"getCookies", "()Ljava/util/List;"},
				{"remove", "(Ljava/net/URI;Ljava/net/HttpCookie;)Z"}, {"removeAll", "()V"}}},
		"jc/AuthenticatorHook": {Name: "jc/AuthenticatorHook", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{{"getPasswordAuthentication", "()Ljava/net/PasswordAuthentication;"}}},
		"jc/CookieHandlerHook": {Name: "jc/CookieHandlerHook", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{{"get", "(Ljava/net/URI;Ljava/util/Map;)Ljava/util/Map;"},
				{"put", "(Ljava/net/URI;Ljava/util/Map;)V"}}},
		"jc/ProxySelectorHook": {Name: "jc/ProxySelectorHook", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{{"select", "(Ljava/net/URI;)Ljava/util/List;"},
				{"connectFailed", "(Ljava/net/URI;Ljava/net/SocketAddress;Ljava/io/IOException;)V"}}},
		"java/text/CharacterIterator": {Name: "java/text/CharacterIterator", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{{"first", "()C"}, {"last", "()C"}, {"current", "()C"},
				{"next", "()C"}, {"previous", "()C"}, {"setIndex", "(I)C"},
				{"getBeginIndex", "()I"}, {"getEndIndex", "()I"}, {"getIndex", "()I"},
				{"clone", "()Ljava/lang/Object;"}}},
		"java/text/AttributedCharacterIterator": {Name: "java/text/AttributedCharacterIterator", Super: "java/text/CharacterIterator", IsIface: true,
			Methods: [][2]string{{"getRunStart", "()I"},
				{"getRunStart", "(Ljava/text/AttributedCharacterIterator$Attribute;)I"},
				{"getRunStart", "(Ljava/util/Set;)I"}, {"getRunLimit", "()I"},
				{"getRunLimit", "(Ljava/text/AttributedCharacterIterator$Attribute;)I"},
				{"getRunLimit", "(Ljava/util/Set;)I"},
				{"getAttributes", "()Ljava/util/Map;"},
				{"getAttribute", "(Ljava/text/AttributedCharacterIterator$Attribute;)Ljava/lang/Object;"},
				{"getAllAttributeKeys", "()Ljava/util/Set;"}}},
		"java/util/SortedMap": {Name: "java/util/SortedMap", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{
				{"comparator", "()Ljava/util/Comparator;"},
				{"subMap", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/util/SortedMap;"},
				{"headMap", "(Ljava/lang/Object;)Ljava/util/SortedMap;"},
				{"tailMap", "(Ljava/lang/Object;)Ljava/util/SortedMap;"},
				{"firstKey", "()Ljava/lang/Object;"},
				{"lastKey", "()Ljava/lang/Object;"},
			}},
		"java/util/NavigableMap": {Name: "java/util/NavigableMap", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{
				{"ceilingKey", "(Ljava/lang/Object;)Ljava/lang/Object;"},
				{"floorKey", "(Ljava/lang/Object;)Ljava/lang/Object;"},
				{"higherKey", "(Ljava/lang/Object;)Ljava/lang/Object;"},
				{"lowerKey", "(Ljava/lang/Object;)Ljava/lang/Object;"},
				{"ceilingEntry", "(Ljava/lang/Object;)Ljava/util/Map$Entry;"},
				{"floorEntry", "(Ljava/lang/Object;)Ljava/util/Map$Entry;"},
				{"higherEntry", "(Ljava/lang/Object;)Ljava/util/Map$Entry;"},
				{"lowerEntry", "(Ljava/lang/Object;)Ljava/util/Map$Entry;"},
				{"firstEntry", "()Ljava/util/Map$Entry;"},
				{"lastEntry", "()Ljava/util/Map$Entry;"},
				{"pollFirstEntry", "()Ljava/util/Map$Entry;"},
				{"pollLastEntry", "()Ljava/util/Map$Entry;"},
				{"descendingMap", "()Ljava/util/NavigableMap;"},
				{"navigableKeySet", "()Ljava/util/NavigableSet;"},
				{"descendingKeySet", "()Ljava/util/NavigableSet;"},
				{"subMap", "(Ljava/lang/Object;ZLjava/lang/Object;Z)Ljava/util/NavigableMap;"},
				{"headMap", "(Ljava/lang/Object;Z)Ljava/util/NavigableMap;"},
				{"tailMap", "(Ljava/lang/Object;Z)Ljava/util/NavigableMap;"},
			}},
		"java/util/SortedSet": {Name: "java/util/SortedSet", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{
				{"comparator", "()Ljava/util/Comparator;"},
				{"subSet", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/util/SortedSet;"},
				{"headSet", "(Ljava/lang/Object;)Ljava/util/SortedSet;"},
				{"tailSet", "(Ljava/lang/Object;)Ljava/util/SortedSet;"},
				{"first", "()Ljava/lang/Object;"},
				{"last", "()Ljava/lang/Object;"},
			}},
		"java/util/NavigableSet": {Name: "java/util/NavigableSet", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{
				{"lower", "(Ljava/lang/Object;)Ljava/lang/Object;"},
				{"floor", "(Ljava/lang/Object;)Ljava/lang/Object;"},
				{"ceiling", "(Ljava/lang/Object;)Ljava/lang/Object;"},
				{"higher", "(Ljava/lang/Object;)Ljava/lang/Object;"},
				{"pollFirst", "()Ljava/lang/Object;"},
				{"pollLast", "()Ljava/lang/Object;"},
				{"descendingSet", "()Ljava/util/NavigableSet;"},
				{"descendingIterator", "()Ljava/util/Iterator;"},
				{"subSet", "(Ljava/lang/Object;ZLjava/lang/Object;Z)Ljava/util/NavigableSet;"},
				{"headSet", "(Ljava/lang/Object;Z)Ljava/util/NavigableSet;"},
				{"tailSet", "(Ljava/lang/Object;Z)Ljava/util/NavigableSet;"},
			}},
		"java/util/ListIterator": {Name: "java/util/ListIterator", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{
				{"hasNext", "()Z"}, {"next", "()Ljava/lang/Object;"},
				{"hasPrevious", "()Z"}, {"previous", "()Ljava/lang/Object;"},
				{"nextIndex", "()I"}, {"previousIndex", "()I"},
				{"remove", "()V"}, {"set", "(Ljava/lang/Object;)V"},
				{"add", "(Ljava/lang/Object;)V"},
			}},
		"java/util/RandomAccess": {Name: "java/util/RandomAccess", Super: "java/lang/Object", IsIface: true},
		"java/lang/reflect/Type": {Name: "java/lang/reflect/Type", Super: "java/lang/Object", IsIface: true},
		"java/lang/reflect/ParameterizedType": {Name: "java/lang/reflect/ParameterizedType", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{
				{"getActualTypeArguments", "()[Ljava/lang/reflect/Type;"},
				{"getRawType", "()Ljava/lang/reflect/Type;"},
				{"getOwnerType", "()Ljava/lang/reflect/Type;"},
			}},
		"java/lang/reflect/GenericArrayType": {Name: "java/lang/reflect/GenericArrayType", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{{"getGenericComponentType", "()Ljava/lang/reflect/Type;"}}},
		"java/lang/reflect/TypeVariable": {Name: "java/lang/reflect/TypeVariable", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{
				{"getName", "()Ljava/lang/String;"},
				{"getBounds", "()[Ljava/lang/reflect/Type;"},
				{"getGenericDeclaration", "()Ljava/lang/reflect/GenericDeclaration;"},
			}},
		"java/lang/reflect/WildcardType": {Name: "java/lang/reflect/WildcardType", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{
				{"getUpperBounds", "()[Ljava/lang/reflect/Type;"},
				{"getLowerBounds", "()[Ljava/lang/reflect/Type;"},
			}},
		"java/lang/reflect/Member": {Name: "java/lang/reflect/Member", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{
				{"getDeclaringClass", "()Ljava/lang/Class;"},
				{"getModifiers", "()I"},
				{"isSynthetic", "()Z"},
				{"getName", "()Ljava/lang/String;"},
			}},
		"java/io/DataInput": {Name: "java/io/DataInput", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{
				{"readBoolean", "()Z"}, {"readByte", "()B"}, {"readUnsignedByte", "()I"},
				{"readShort", "()S"}, {"readUnsignedShort", "()I"}, {"readChar", "()C"},
				{"readInt", "()I"}, {"readLong", "()J"}, {"readFloat", "()F"},
				{"readDouble", "()D"}, {"readFully", "([B)V"}, {"readFully", "([BII)V"},
				{"skipBytes", "(I)I"}, {"readLine", "()Ljava/lang/String;"},
				{"readUTF", "()Ljava/lang/String;"},
			}},
		"java/io/DataOutput": {Name: "java/io/DataOutput", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{
				{"write", "(I)V"}, {"write", "([B)V"}, {"write", "([BII)V"},
				{"writeBoolean", "(Z)V"}, {"writeByte", "(I)V"}, {"writeShort", "(I)V"},
				{"writeChar", "(I)V"}, {"writeInt", "(I)V"}, {"writeLong", "(J)V"},
				{"writeFloat", "(F)V"}, {"writeDouble", "(D)V"},
				{"writeBytes", "(Ljava/lang/String;)V"}, {"writeChars", "(Ljava/lang/String;)V"},
				{"writeUTF", "(Ljava/lang/String;)V"},
			}},
		"java/io/Flushable": {Name: "java/io/Flushable", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{{"flush", "()V"}}},
		"java/util/concurrent/ConcurrentMap": {Name: "java/util/concurrent/ConcurrentMap", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{
				{"putIfAbsent", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;"},
				{"remove", "(Ljava/lang/Object;Ljava/lang/Object;)Z"},
				{"replace", "(Ljava/lang/Object;Ljava/lang/Object;)Z"},
				{"replace", "(Ljava/lang/Object;Ljava/lang/Object;Ljava/lang/Object;)Z"},
				{"replace", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;"},
			}},
		"java/util/concurrent/RunnableFuture": {Name: "java/util/concurrent/RunnableFuture", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{{"run", "()V"}}},
		"java/lang/Appendable": {Name: "java/lang/Appendable", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{
				{"append", "(Ljava/lang/CharSequence;)Ljava/lang/Appendable;"},
				{"append", "(Ljava/lang/CharSequence;II)Ljava/lang/Appendable;"},
				{"append", "(C)Ljava/lang/Appendable;"},
			}},
		"java/lang/Readable": {Name: "java/lang/Readable", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{{"read", "(Ljava/nio/CharBuffer;)I"}}},
		"java/sql/Clob": {Name: "java/sql/Clob", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{
				{"length", "()J"}, {"getSubString", "(JI)Ljava/lang/String;"},
				{"getCharacterStream", "()Ljava/io/Reader;"},
				{"getCharacterStream", "(JJ)Ljava/io/Reader;"},
				{"getAsciiStream", "()Ljava/io/InputStream;"},
				{"getUnicodeStream", "()Ljava/io/InputStream;"},
				{"getBinaryStream", "()Ljava/io/InputStream;"},
				{"getBinaryStream", "(JJ)Ljava/io/InputStream;"},
				{"position", "(Ljava/lang/String;J)J"}, {"position", "(Ljava/io/Reader;J)J"},
				{"setString", "(JLjava/lang/String;)I"},
				{"setString", "(JLjava/lang/String;II)I"},
				{"setAsciiStream", "(J)Ljava/io/OutputStream;"},
				{"setBinaryStream", "(J)Ljava/io/OutputStream;"},
				{"setCharacterStream", "(J)Ljava/io/Writer;"},
				{"truncate", "(J)V"}, {"free", "()V"},
			}},
		"java/sql/NClob": {Name: "java/sql/NClob", Super: "java/lang/Object", IsIface: true},
		"java/sql/Blob": {Name: "java/sql/Blob", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{
				{"length", "()J"}, {"getBytes", "(JI)[B"},
				{"getBinaryStream", "()Ljava/io/InputStream;"},
				{"getBinaryStream", "(JJ)Ljava/io/InputStream;"},
				{"position", "([BJ)J"}, {"position", "(Ljava/io/InputStream;J)J"},
				{"setBytes", "(J[B)I"}, {"setBytes", "(J[BII)I"},
				{"setBinaryStream", "(J)Ljava/io/OutputStream;"},
				{"truncate", "(J)V"}, {"free", "()V"},
			}},
	} {
		builtinDefs[name] = def
	}
}

var builtinDefs = map[string]builtinDef{
	"java/lang/Object":                      {Name: "java/lang/Object", Size: 8},
	"java/lang/String":                      {Name: "java/lang/String", Super: "java/lang/Object", Size: 24},
	"java/lang/StringBuilder":               {Name: "java/lang/StringBuilder", Super: "java/lang/Object", Size: 24},
	"java/lang/StringBuffer":                {Name: "java/lang/StringBuffer", Super: "java/lang/Object", Size: 24},
	"java/lang/Class":                       {Name: "java/lang/Class", Super: "java/lang/Object", Size: 8},
	"sun/misc/Unsafe":                       {Name: "sun/misc/Unsafe", Super: "java/lang/Object", Size: 8},
	"jdk/internal/misc/Unsafe":              {Name: "jdk/internal/misc/Unsafe", Super: "java/lang/Object", Size: 8},
	"java/io/PrintStream":                   {Name: "java/io/PrintStream", Super: "java/io/FilterOutputStream", Size: 16},
	"java/lang/System":                      {Name: "java/lang/System", Super: "java/lang/Object", Size: 8},
	"java/lang/Runtime":                     {Name: "java/lang/Runtime", Super: "java/lang/Object", Size: 8},
	"java/lang/Math":                        {Name: "java/lang/Math", Super: "java/lang/Object", Size: 8},
	"java/lang/Integer":                     {Name: "java/lang/Integer", Super: "java/lang/Number", Size: 16},
	"java/lang/Long":                        {Name: "java/lang/Long", Super: "java/lang/Number", Size: 16},
	"java/lang/Short":                       {Name: "java/lang/Short", Super: "java/lang/Number", Size: 16},
	"java/lang/Byte":                        {Name: "java/lang/Byte", Super: "java/lang/Number", Size: 16},
	"java/lang/Float":                       {Name: "java/lang/Float", Super: "java/lang/Number", Size: 16},
	"java/lang/Double":                      {Name: "java/lang/Double", Super: "java/lang/Number", Size: 16},
	"java/lang/Boolean":                     {Name: "java/lang/Boolean", Super: "java/lang/Object", Size: 16},
	"java/lang/Character":                   {Name: "java/lang/Character", Super: "java/lang/Object", Size: 16},
	"java/lang/Number":                      {Name: "java/lang/Number", Super: "java/lang/Object", Size: 8},
	"java/lang/Throwable":                   {Name: "java/lang/Throwable", Super: "java/lang/Object", Size: 40},
	"java/lang/Exception":                   {Name: "java/lang/Exception", Super: "java/lang/Throwable", Size: 24},
	"java/lang/Error":                       {Name: "java/lang/Error", Super: "java/lang/Throwable", Size: 24},
	"java/lang/LinkageError":                {Name: "java/lang/LinkageError", Super: "java/lang/Error", Size: 24},
	"java/lang/ClassFormatError":            {Name: "java/lang/ClassFormatError", Super: "java/lang/LinkageError", Size: 24},
	"java/lang/VirtualMachineError":         {Name: "java/lang/VirtualMachineError", Super: "java/lang/Error", Size: 24},
	"java/lang/InternalError":               {Name: "java/lang/InternalError", Super: "java/lang/VirtualMachineError", Size: 24},
	"java/lang/ExceptionInInitializerError": {Name: "java/lang/ExceptionInInitializerError", Super: "java/lang/LinkageError", Size: 24},
	"java/lang/NoClassDefFoundError":        {Name: "java/lang/NoClassDefFoundError", Super: "java/lang/LinkageError", Size: 24},
	"java/lang/RuntimeException":            {Name: "java/lang/RuntimeException", Super: "java/lang/Exception", Size: 24},
	"java/lang/StackTraceElement":           {Name: "java/lang/StackTraceElement", Super: "java/lang/Object", Size: 64},
	"int":                                   {Name: "int", Super: "java/lang/Object", Size: 8},
	"long":                                  {Name: "long", Super: "java/lang/Object", Size: 8},
	"short":                                 {Name: "short", Super: "java/lang/Object", Size: 8},
	"byte":                                  {Name: "byte", Super: "java/lang/Object", Size: 8},
	"char":                                  {Name: "char", Super: "java/lang/Object", Size: 8},
	"boolean":                               {Name: "boolean", Super: "java/lang/Object", Size: 8},
	"float":                                 {Name: "float", Super: "java/lang/Object", Size: 8},
	"double":                                {Name: "double", Super: "java/lang/Object", Size: 8},
	"void":                                  {Name: "void", Super: "java/lang/Object", Size: 8},
	"java/util/concurrent/CompletionException":   {Name: "java/util/concurrent/CompletionException", Super: "java/lang/RuntimeException", Size: 24},
	"java/util/concurrent/CancellationException": {Name: "java/util/concurrent/CancellationException", Super: "java/lang/IllegalStateException", Size: 24},
	"java/util/concurrent/ExecutionException":    {Name: "java/util/concurrent/ExecutionException", Super: "java/lang/Exception", Size: 24},
	"java/lang/MatchException":                   {Name: "java/lang/MatchException", Super: "java/lang/RuntimeException", Size: 24},
	"java/lang/NullPointerException":             {Name: "java/lang/NullPointerException", Super: "java/lang/RuntimeException", Size: 24},
	"java/lang/ArithmeticException":              {Name: "java/lang/ArithmeticException", Super: "java/lang/RuntimeException", Size: 24},
	"java/lang/ClassCastException":               {Name: "java/lang/ClassCastException", Super: "java/lang/RuntimeException", Size: 24},
	"java/lang/NegativeArraySizeException":       {Name: "java/lang/NegativeArraySizeException", Super: "java/lang/RuntimeException", Size: 24},
	"java/lang/ArrayStoreException":              {Name: "java/lang/ArrayStoreException", Super: "java/lang/RuntimeException", Size: 24},
	"java/lang/IndexOutOfBoundsException":        {Name: "java/lang/IndexOutOfBoundsException", Super: "java/lang/RuntimeException", Size: 24},
	"java/lang/ArrayIndexOutOfBoundsException":   {Name: "java/lang/ArrayIndexOutOfBoundsException", Super: "java/lang/IndexOutOfBoundsException", Size: 24},
	"java/lang/StringIndexOutOfBoundsException":  {Name: "java/lang/StringIndexOutOfBoundsException", Super: "java/lang/IndexOutOfBoundsException", Size: 24},
	"java/lang/String$CaseInsensitiveComparator": {Name: "java/lang/String$CaseInsensitiveComparator", Super: "java/lang/Object", Size: 8},
	"java/lang/IllegalArgumentException":         {Name: "java/lang/IllegalArgumentException", Super: "java/lang/RuntimeException", Size: 24},
	"java/lang/NumberFormatException":            {Name: "java/lang/NumberFormatException", Super: "java/lang/IllegalArgumentException", Size: 24},
	"java/lang/IllegalStateException":            {Name: "java/lang/IllegalStateException", Super: "java/lang/RuntimeException", Size: 24},
	"java/lang/IllegalMonitorStateException":     {Name: "java/lang/IllegalMonitorStateException", Super: "java/lang/RuntimeException", Size: 24},
	"java/lang/UnsupportedOperationException":    {Name: "java/lang/UnsupportedOperationException", Super: "java/lang/RuntimeException", Size: 24},
	"java/lang/StackOverflowError":               {Name: "java/lang/StackOverflowError", Super: "java/lang/Error", Size: 24},
	"java/lang/OutOfMemoryError":                 {Name: "java/lang/OutOfMemoryError", Super: "java/lang/Error", Size: 24},
	"java/lang/AssertionError":                   {Name: "java/lang/AssertionError", Super: "java/lang/Error", Size: 24},
	"java/lang/CloneNotSupportedException":       {Name: "java/lang/CloneNotSupportedException", Super: "java/lang/Exception", Size: 24},
	"java/lang/InterruptedException":             {Name: "java/lang/InterruptedException", Super: "java/lang/Exception", Size: 24},
}

func builtinClass(name string) (builtinDef, bool) {
	b, ok := builtinDefs[name]
	return b, ok
}

func intKey(owner, name, desc string) string { return owner + "|" + name + "|" + desc }

// staticFieldIntrinsic handles the handful of static fields the runtime owns.
var staticKinds = map[string]string{}

func staticFieldIntrinsic(owner, name string) (kind string, ok bool) {
	if k, ok := staticKinds[owner+"."+name]; ok {
		return k, true
	}
	if strings.HasPrefix(owner, "java/util/Spliterator") {
		vals := map[string]int{
			"ORDERED": 16, "DISTINCT": 1, "SORTED": 4, "SIZED": 64,
			"NONNULL": 256, "IMMUTABLE": 1024, "CONCURRENT": 4096, "SUBSIZED": 16384,
		}
		if v, ok := vals[name]; ok {
			return fmt.Sprintf("lit_%d", v), true
		}
	}
	if owner == "java/lang/String" && name == "CASE_INSENSITIVE_ORDER" {
		return "str_ci_cmp", true
	}
	if owner == "java/lang/Character" {
		vals := map[string]int{
			"MIN_RADIX": 2, "MAX_RADIX": 36, "MIN_VALUE": 0, "MAX_VALUE": 65535,
			"SIZE": 16, "BYTES": 2,
			"UNASSIGNED": 0, "UPPERCASE_LETTER": 1, "LOWERCASE_LETTER": 2,
			"TITLECASE_LETTER": 3, "MODIFIER_LETTER": 4, "OTHER_LETTER": 5,
			"NON_SPACING_MARK": 6, "ENCLOSING_MARK": 7, "COMBINING_SPACING_MARK": 8,
			"DECIMAL_DIGIT_NUMBER": 9, "LETTER_NUMBER": 10, "OTHER_NUMBER": 11,
			"SPACE_SEPARATOR": 12, "LINE_SEPARATOR": 13, "PARAGRAPH_SEPARATOR": 14,
			"CONTROL": 15, "FORMAT": 16, "PRIVATE_USE": 18, "SURROGATE": 19,
			"DASH_PUNCTUATION": 20, "START_PUNCTUATION": 21, "END_PUNCTUATION": 22,
			"CONNECTOR_PUNCTUATION": 23, "OTHER_PUNCTUATION": 24, "MATH_SYMBOL": 25,
			"CURRENCY_SYMBOL": 26, "MODIFIER_SYMBOL": 27, "OTHER_SYMBOL": 28,
			"INITIAL_QUOTE_PUNCTUATION": 29, "FINAL_QUOTE_PUNCTUATION": 30,
			"DIRECTIONALITY_UNDEFINED": -1, "DIRECTIONALITY_LEFT_TO_RIGHT": 0,
			"DIRECTIONALITY_RIGHT_TO_LEFT": 1, "DIRECTIONALITY_RIGHT_TO_LEFT_ARABIC": 2,
			"DIRECTIONALITY_EUROPEAN_NUMBER": 3, "DIRECTIONALITY_EUROPEAN_NUMBER_SEPARATOR": 4,
			"DIRECTIONALITY_EUROPEAN_NUMBER_TERMINATOR": 5, "DIRECTIONALITY_ARABIC_NUMBER": 6,
			"DIRECTIONALITY_COMMON_NUMBER_SEPARATOR": 7, "DIRECTIONALITY_NONSPACING_MARK": 8,
			"DIRECTIONALITY_BOUNDARY_NEUTRAL": 9, "DIRECTIONALITY_PARAGRAPH_SEPARATOR": 10,
			"DIRECTIONALITY_SEGMENT_SEPARATOR": 11, "DIRECTIONALITY_WHITESPACE": 12,
			"DIRECTIONALITY_OTHER_NEUTRALS": 13, "DIRECTIONALITY_LEFT_TO_RIGHT_EMBEDDING": 14,
			"DIRECTIONALITY_LEFT_TO_RIGHT_OVERRIDE": 15, "DIRECTIONALITY_RIGHT_TO_LEFT_EMBEDDING": 16,
			"DIRECTIONALITY_RIGHT_TO_LEFT_OVERRIDE": 17, "DIRECTIONALITY_POP_DIRECTIONAL_FORMAT": 18,
			"DIRECTIONALITY_LEFT_TO_RIGHT_ISOLATE": 19, "DIRECTIONALITY_RIGHT_TO_LEFT_ISOLATE": 20,
			"DIRECTIONALITY_FIRST_STRONG_ISOLATE": 21, "DIRECTIONALITY_POP_DIRECTIONAL_ISOLATE": 22,
			"MIN_HIGH_SURROGATE": 0xD800, "MAX_HIGH_SURROGATE": 0xDBFF,
			"MIN_LOW_SURROGATE": 0xDC00, "MAX_LOW_SURROGATE": 0xDFFF,
			"MIN_SURROGATE": 0xD800, "MAX_SURROGATE": 0xDFFF,
			"MIN_SUPPLEMENTARY_CODE_POINT": 0x10000, "MIN_CODE_POINT": 0,
			"MAX_CODE_POINT": 0x10FFFF,
		}
		if v, ok := vals[name]; ok {
			return fmt.Sprintf("lit_%d", v), true
		}
	}
	if owner == "java/text/Normalizer$Form" {
		// Normalizer.Form declaration order is NFD, NFC, NFKD, NFKC.
		for i, n := range []string{"NFD", "NFC", "NFKD", "NFKC"} {
			if name == n {
				return fmt.Sprintf("normform_%d", i), true
			}
		}
	}
	switch owner + "." + name {
	case "java/lang/System.out":
		return "out", true
	case "java/lang/System.in":
		return "in", true
	case "java/lang/System.err":
		return "err", true
	case "java/io/FileDescriptor.in":
		return "fd_in", true
	case "java/io/FileDescriptor.out":
		return "fd_out", true
	case "java/io/FileDescriptor.err":
		return "fd_err", true
	case "java/io/StreamTokenizer.TT_EOF":
		return "st_eof", true
	case "java/io/StreamTokenizer.TT_EOL":
		return "st_eol", true
	case "java/io/StreamTokenizer.TT_NUMBER":
		return "st_number", true
	case "java/io/StreamTokenizer.TT_WORD":
		return "st_word", true
	case "java/io/ObjectStreamConstants.TC_NULL":
		return "ser_const_112", true
	case "java/io/ObjectStreamConstants.TC_REFERENCE":
		return "ser_const_113", true
	case "java/io/ObjectStreamConstants.TC_CLASSDESC":
		return "ser_const_114", true
	case "java/io/ObjectStreamConstants.TC_OBJECT":
		return "ser_const_115", true
	case "java/io/ObjectStreamConstants.TC_STRING":
		return "ser_const_116", true
	case "java/io/ObjectStreamConstants.TC_ARRAY":
		return "ser_const_117", true
	case "java/io/ObjectStreamConstants.TC_CLASS":
		return "ser_const_118", true
	case "java/io/ObjectStreamConstants.TC_BLOCKDATA":
		return "ser_const_119", true
	case "java/io/ObjectStreamConstants.TC_ENDBLOCKDATA":
		return "ser_const_120", true
	case "java/io/ObjectStreamConstants.TC_RESET":
		return "ser_const_121", true
	case "java/io/ObjectStreamConstants.TC_BLOCKDATALONG":
		return "ser_const_122", true
	case "java/io/ObjectStreamConstants.TC_EXCEPTION":
		return "ser_const_123", true
	case "java/io/ObjectStreamConstants.TC_LONGSTRING":
		return "ser_const_124", true
	case "java/io/ObjectStreamConstants.TC_PROXYCLASSDESC":
		return "ser_const_125", true
	case "java/io/ObjectStreamConstants.TC_ENUM":
		return "ser_const_126", true
	case "java/io/ObjectStreamConstants.baseWireHandle":
		return "ser_const_8257536", true
	case "java/io/ObjectStreamConstants.SC_WRITE_METHOD":
		return "ser_const_1", true
	case "java/io/ObjectStreamConstants.SC_BLOCK_DATA":
		return "ser_const_8", true
	case "java/io/ObjectStreamConstants.SC_SERIALIZABLE":
		return "ser_const_2", true
	case "java/io/ObjectStreamConstants.SC_EXTERNALIZABLE":
		return "ser_const_4", true
	case "java/io/ObjectStreamConstants.SC_ENUM":
		return "ser_const_16", true
	case "java/io/ObjectStreamConstants.PROTOCOL_VERSION_1":
		return "ser_const_1", true
	case "java/io/ObjectStreamConstants.PROTOCOL_VERSION_2":
		return "ser_const_2", true
	case "java/io/File.separator":
		return "file_sep", true
	case "java/io/File.separatorChar":
		return "file_sep_char", true
	case "java/io/File.pathSeparator":
		return "file_pathsep", true
	case "java/io/File.pathSeparatorChar":
		return "file_pathsep_char", true
	case "java/net/Proxy.NO_PROXY":
		return "proxy_no", true
	case "java/net/Proxy$Type.DIRECT":
		return "proxy_type_0", true
	case "java/net/Proxy$Type.HTTP":
		return "proxy_type_1", true
	case "java/net/Proxy$Type.SOCKS":
		return "proxy_type_2", true
	case "java/net/Authenticator$RequestorType.SERVER":
		return "auth_type_0", true
	case "java/net/Authenticator$RequestorType.PROXY":
		return "auth_type_1", true
	case "java/net/CookiePolicy.ACCEPT_ALL":
		return "cookie_policy_0", true
	case "java/net/CookiePolicy.ACCEPT_NONE":
		return "cookie_policy_1", true
	case "java/net/CookiePolicy.ACCEPT_ORIGINAL_SERVER":
		return "cookie_policy_2", true
	case "java/lang/Integer.MAX_VALUE":
		return "int_max", true
	case "java/lang/Integer.MIN_VALUE":
		return "int_min", true
	case "java/lang/Long.MAX_VALUE":
		return "long_max", true
	case "java/lang/Long.MIN_VALUE":
		return "long_min", true
	case "java/lang/Boolean.TRUE":
		return "bool_true", true
	case "java/lang/Boolean.FALSE":
		return "bool_false", true
	case "java/util/Locale.ROOT":
		return "locale_0", true
	case "java/util/Locale.ENGLISH":
		return "locale_1", true
	case "java/util/Locale.FRENCH":
		return "locale_2", true
	case "java/util/Locale.GERMAN":
		return "locale_3", true
	case "java/util/Locale.ITALIAN":
		return "locale_4", true
	case "java/util/Locale.JAPANESE":
		return "locale_5", true
	case "java/util/Locale.KOREAN":
		return "locale_6", true
	case "java/util/Locale.CHINESE":
		return "locale_7", true
	case "java/util/Locale.US":
		return "locale_8", true
	case "java/util/Locale.UK":
		return "locale_9", true
	case "java/util/Locale.CANADA":
		return "locale_10", true
	case "java/util/Locale.CANADA_FRENCH":
		return "locale_11", true
	case "java/util/Locale.FRANCE":
		return "locale_12", true
	case "java/util/Locale.GERMANY":
		return "locale_13", true
	case "java/util/Locale.ITALY":
		return "locale_14", true
	case "java/util/Locale.JAPAN":
		return "locale_15", true
	case "java/util/Locale.KOREA":
		return "locale_16", true
	case "java/util/Locale.CHINA", "java/util/Locale.PRC", "java/util/Locale.SIMPLIFIED_CHINESE":
		return "locale_17", true
	case "java/util/Locale.TAIWAN", "java/util/Locale.TRADITIONAL_CHINESE":
		return "locale_18", true
	case "java/util/Locale$Category.DISPLAY":
		return "category_0", true
	case "java/util/Locale$Category.FORMAT":
		return "category_1", true
	case "java/util/ResourceBundle$Control.FORMAT_CLASS":
		return "rb_fmt_class", true
	case "java/util/ResourceBundle$Control.FORMAT_PROPERTIES":
		return "rb_fmt_properties", true
	case "java/util/ResourceBundle$Control.FORMAT_DEFAULT":
		return "rb_fmt_default", true
	case "java/math/BigDecimal.ZERO":
		return "bigdec_zero", true
	case "java/math/BigDecimal.ONE":
		return "bigdec_one", true
	case "java/math/BigDecimal.TEN":
		return "bigdec_ten", true
	case "java/math/BigInteger.ZERO":
		return "bigint_zero", true
	case "java/math/BigInteger.ONE":
		return "bigint_one", true
	case "java/math/BigInteger.TWO":
		return "bigint_two", true
	case "java/math/BigInteger.TEN":
		return "bigint_ten", true
	case "java/math/MathContext.DECIMAL32":
		return "mc_0", true
	case "java/math/MathContext.DECIMAL64":
		return "mc_1", true
	case "java/math/MathContext.DECIMAL128":
		return "mc_2", true
	case "java/math/MathContext.UNLIMITED":
		return "mc_3", true
	case "java/time/format/DateTimeFormatter.ISO_LOCAL_DATE", "java/time/format/DateTimeFormatter.ISO_DATE":
		return "dtf_date", true
	case "java/time/format/DateTimeFormatter.ISO_LOCAL_TIME", "java/time/format/DateTimeFormatter.ISO_TIME":
		return "dtf_time", true
	case "java/time/format/DateTimeFormatter.ISO_LOCAL_DATE_TIME", "java/time/format/DateTimeFormatter.ISO_DATE_TIME":
		return "dtf_datetime", true
	case "java/time/format/DateTimeFormatter.ISO_INSTANT":
		return "dtf_instant", true
	case "java/nio/charset/StandardCharsets.UTF_8":
		return "cs_0", true
	case "java/nio/charset/StandardCharsets.UTF_16":
		return "cs_1", true
	case "java/nio/charset/StandardCharsets.ISO_8859_1":
		return "cs_2", true
	case "java/nio/charset/StandardCharsets.US_ASCII":
		return "cs_3", true
	case "java/nio/charset/StandardCharsets.UTF_16BE":
		return "cs_4", true
	case "java/nio/charset/StandardCharsets.UTF_16LE":
		return "cs_5", true
	case "java/nio/charset/CoderResult.UNDERFLOW":
		return "cr_underflow", true
	case "java/nio/charset/CoderResult.OVERFLOW":
		return "cr_overflow", true
	case "java/nio/charset/CodingErrorAction.IGNORE":
		return "cea_0", true
	case "java/nio/charset/CodingErrorAction.REPLACE":
		return "cea_1", true
	case "java/nio/charset/CodingErrorAction.REPORT":
		return "cea_2", true
	case "java/nio/ByteOrder.BIG_ENDIAN":
		return "bo_0", true
	case "java/nio/ByteOrder.LITTLE_ENDIAN":
		return "bo_1", true
	case "java/nio/channels/FileChannel$MapMode.READ_ONLY":
		return "mapmode_0", true
	case "java/nio/channels/FileChannel$MapMode.READ_WRITE":
		return "mapmode_1", true
	case "java/nio/channels/FileChannel$MapMode.PRIVATE":
		return "mapmode_2", true
	case "sun/misc/SignalHandler.SIG_DFL":
		return "sig_dfl", true
	case "sun/misc/SignalHandler.SIG_IGN":
		return "sig_ign", true
	case "java/util/concurrent/TimeUnit.NANOSECONDS":
		return "tu_0", true
	case "java/util/concurrent/TimeUnit.MICROSECONDS":
		return "tu_1", true
	case "java/util/concurrent/TimeUnit.MILLISECONDS":
		return "tu_2", true
	case "java/util/concurrent/TimeUnit.SECONDS":
		return "tu_3", true
	case "java/util/concurrent/TimeUnit.MINUTES":
		return "tu_4", true
	case "java/util/concurrent/TimeUnit.HOURS":
		return "tu_5", true
	case "java/util/concurrent/TimeUnit.DAYS":
		return "tu_6", true
	case "java/time/Duration.ZERO":
		return "duration_zero", true
	case "java/time/Instant.EPOCH":
		return "instant_epoch", true
	case "java/math/BigDecimal.ROUND_UP":
		return "rm0", true
	case "java/math/BigDecimal.ROUND_DOWN":
		return "rm1", true
	case "java/math/BigDecimal.ROUND_CEILING":
		return "rm2", true
	case "java/math/BigDecimal.ROUND_FLOOR":
		return "rm3", true
	case "java/math/BigDecimal.ROUND_HALF_UP":
		return "rm4", true
	case "java/math/BigDecimal.ROUND_HALF_DOWN":
		return "rm5", true
	case "java/math/BigDecimal.ROUND_HALF_EVEN":
		return "rm6", true
	case "java/math/BigDecimal.ROUND_UNNECESSARY":
		return "rm7", true
	case "java/math/RoundingMode.UP":
		return "rmobj0", true
	case "java/math/RoundingMode.DOWN":
		return "rmobj1", true
	case "java/math/RoundingMode.CEILING":
		return "rmobj2", true
	case "java/math/RoundingMode.FLOOR":
		return "rmobj3", true
	case "java/math/RoundingMode.HALF_UP":
		return "rmobj4", true
	case "java/math/RoundingMode.HALF_DOWN":
		return "rmobj5", true
	case "java/math/RoundingMode.HALF_EVEN":
		return "rmobj6", true
	case "java/math/RoundingMode.UNNECESSARY":
		return "rmobj7", true
	case "java/util/logging/Level.OFF":
		return "level_0", true
	case "java/util/logging/Level.SEVERE":
		return "level_1", true
	case "java/util/logging/Level.WARNING":
		return "level_2", true
	case "java/util/logging/Level.INFO":
		return "level_3", true
	case "java/util/logging/Level.CONFIG":
		return "level_4", true
	case "java/util/logging/Level.FINE":
		return "level_5", true
	case "java/util/logging/Level.FINER":
		return "level_6", true
	case "java/util/logging/Level.FINEST":
		return "level_7", true
	case "java/util/logging/Level.ALL":
		return "level_8", true
	case "java/util/logging/Logger.global":
		return "logger_global", true
	case "java/util/logging/Logger.GLOBAL_LOGGER_NAME":
		return "logger_global_name", true
	case "java/util/logging/LogManager.LOGGING_MXBEAN_NAME":
		return "log_mxbean_name", true
	case "java/util/logging/ErrorManager.GENERIC_FAILURE":
		return "lit_0", true
	case "java/util/logging/ErrorManager.WRITE_FAILURE":
		return "lit_1", true
	case "java/util/logging/ErrorManager.FLUSH_FAILURE":
		return "lit_2", true
	case "java/util/logging/ErrorManager.CLOSE_FAILURE":
		return "lit_3", true
	case "java/util/logging/ErrorManager.OPEN_FAILURE":
		return "lit_4", true
	case "java/util/logging/ErrorManager.FORMAT_FAILURE":
		return "lit_5", true
	}
	if owner == "sun/misc/Unsafe" || owner == "jdk/internal/misc/Unsafe" {
		switch name {
		case "INVALID_FIELD_OFFSET":
			return "lit_-1", true
		case "ARRAY_BOOLEAN_BASE_OFFSET", "ARRAY_BYTE_BASE_OFFSET", "ARRAY_SHORT_BASE_OFFSET",
			"ARRAY_CHAR_BASE_OFFSET", "ARRAY_INT_BASE_OFFSET", "ARRAY_LONG_BASE_OFFSET",
			"ARRAY_FLOAT_BASE_OFFSET", "ARRAY_DOUBLE_BASE_OFFSET", "ARRAY_OBJECT_BASE_OFFSET":
			return "lit_16", true
		case "ARRAY_BOOLEAN_INDEX_SCALE", "ARRAY_BYTE_INDEX_SCALE":
			return "lit_1", true
		case "ARRAY_SHORT_INDEX_SCALE", "ARRAY_CHAR_INDEX_SCALE":
			return "lit_2", true
		case "ARRAY_INT_INDEX_SCALE", "ARRAY_FLOAT_INDEX_SCALE":
			return "lit_4", true
		case "ARRAY_LONG_INDEX_SCALE", "ARRAY_DOUBLE_INDEX_SCALE", "ARRAY_OBJECT_INDEX_SCALE":
			return "lit_8", true
		case "ADDRESS_SIZE":
			return "lit_8", true
		}
	}
	if owner == "java/util/Calendar" || owner == "java/util/GregorianCalendar" {
		vals := map[string]int{
			"ERA": 0, "YEAR": 1, "MONTH": 2, "WEEK_OF_YEAR": 3, "WEEK_OF_MONTH": 4,
			"DATE": 5, "DAY_OF_MONTH": 5, "DAY_OF_YEAR": 6, "DAY_OF_WEEK": 7,
			"DAY_OF_WEEK_IN_MONTH": 8, "AM_PM": 9, "HOUR": 10, "HOUR_OF_DAY": 11,
			"MINUTE": 12, "SECOND": 13, "MILLISECOND": 14, "ZONE_OFFSET": 15,
			"DST_OFFSET": 16, "FIELD_COUNT": 17, "SUNDAY": 1, "MONDAY": 2,
			"TUESDAY": 3, "WEDNESDAY": 4, "THURSDAY": 5, "FRIDAY": 6, "SATURDAY": 7,
			"JANUARY": 0, "FEBRUARY": 1, "MARCH": 2, "APRIL": 3, "MAY": 4, "JUNE": 5,
			"JULY": 6, "AUGUST": 7, "SEPTEMBER": 8, "OCTOBER": 9, "NOVEMBER": 10,
			"DECEMBER": 11, "AM": 0, "PM": 1, "BC": 0, "AD": 1, "ALL_STYLES": 0,
			"NARROW": 0, "SHORT": 1, "LONG": 2,
		}
		if v, ok := vals[name]; ok {
			return fmt.Sprintf("lit_%d", v), true
		}
	}
	if owner == "java/text/Collator" || owner == "java/text/RuleBasedCollator" {
		vals := map[string]int{
			"PRIMARY": 0, "SECONDARY": 1, "TERTIARY": 2, "IDENTICAL": 3,
			"NO_DECOMPOSITION": 0, "CANONICAL_DECOMPOSITION": 1, "FULL_DECOMPOSITION": 2,
		}
		if v, ok := vals[name]; ok {
			return fmt.Sprintf("lit_%d", v), true
		}
	}
	if owner == "java/text/BreakIterator" {
		vals := map[string]int{"DONE": -1, "WORD_ID": 0, "LINE_ID": 1, "SENTENCE_ID": 2, "CHARACTER_ID": 3}
		if v, ok := vals[name]; ok {
			return fmt.Sprintf("lit_%d", v), true
		}
	}
	if owner == "java/util/TimeZone" {
		vals := map[string]int{"SHORT": 0, "LONG": 1}
		if v, ok := vals[name]; ok {
			return fmt.Sprintf("lit_%d", v), true
		}
	}
	if owner == "java/lang/annotation/RetentionPolicy" {
		for i, n := range []string{"SOURCE", "CLASS", "RUNTIME"} {
			if name == n {
				return fmt.Sprintf("anno_enum_0_%d", i), true
			}
		}
	}
	if owner == "java/lang/annotation/ElementType" {
		for i, n := range []string{"TYPE", "FIELD", "METHOD", "PARAMETER", "CONSTRUCTOR",
			"LOCAL_VARIABLE", "ANNOTATION_TYPE", "PACKAGE", "TYPE_PARAMETER", "TYPE_USE",
			"MODULE", "RECORD_COMPONENT"} {
			if name == n {
				return fmt.Sprintf("anno_enum_1_%d", i), true
			}
		}
	}
	if owner == "java/text/AttributedCharacterIterator$Attribute" {
		vals := map[string]int{"LANGUAGE": 0, "READING": 1, "INPUT_METHOD_SEGMENT": 2}
		if v, ok := vals[name]; ok {
			return fmt.Sprintf("attr_%d", v), true
		}
	}
	if owner == "java/text/DateFormat$Field" {
		vals := map[string]int{
			"ERA": 10, "YEAR": 11, "MONTH": 12, "DAY_OF_MONTH": 13,
			"HOUR_OF_DAY1": 14, "HOUR_OF_DAY0": 15, "MINUTE": 16, "SECOND": 17,
			"MILLISECOND": 18, "DAY_OF_WEEK": 19, "DAY_OF_YEAR": 20,
			"DAY_OF_WEEK_IN_MONTH": 21, "WEEK_OF_YEAR": 22, "WEEK_OF_MONTH": 23,
			"AM_PM": 24, "HOUR1": 25, "HOUR0": 26, "TIME_ZONE": 27,
		}
		if v, ok := vals[name]; ok {
			return fmt.Sprintf("attr_%d", v), true
		}
	}
	if owner == "java/text/NumberFormat$Field" {
		vals := map[string]int{
			"INTEGER": 30, "FRACTION": 31, "EXPONENT": 32, "DECIMAL_SEPARATOR": 33,
			"SIGN": 34, "GROUPING_SEPARATOR": 35, "EXPONENT_SYMBOL": 36, "PERCENT": 37,
			"PERMILLE": 38, "CURRENCY": 39, "EXPONENT_SIGN": 40, "PREFIX": 41, "SUFFIX": 42,
		}
		if v, ok := vals[name]; ok {
			return fmt.Sprintf("attr_%d", v), true
		}
	}
	if owner == "java/text/MessageFormat$Field" && name == "ARGUMENT" {
		return "attr_45", true
	}
	if owner == "java/text/CharacterIterator" && name == "DONE" {
		return "lit_65535", true
	}
	if owner == "java/text/DateFormat" || owner == "java/text/SimpleDateFormat" {
		vals := map[string]int{
			"ERA_FIELD": 0, "YEAR_FIELD": 1, "MONTH_FIELD": 2, "DATE_FIELD": 3,
			"HOUR_OF_DAY1_FIELD": 4, "HOUR_OF_DAY0_FIELD": 5, "MINUTE_FIELD": 6,
			"SECOND_FIELD": 7, "MILLISECOND_FIELD": 8, "DAY_OF_WEEK_FIELD": 9,
			"DAY_OF_YEAR_FIELD": 10, "DAY_OF_WEEK_IN_MONTH_FIELD": 11,
			"WEEK_OF_YEAR_FIELD": 12, "WEEK_OF_MONTH_FIELD": 13, "AM_PM_FIELD": 14,
			"HOUR1_FIELD": 15, "HOUR0_FIELD": 16, "TIMEZONE_FIELD": 17,
			"FULL": 0, "LONG": 1, "MEDIUM": 2, "SHORT": 3, "DEFAULT": 2,
		}
		if v, ok := vals[name]; ok {
			return fmt.Sprintf("lit_%d", v), true
		}
	}
	if owner == "java/text/NumberFormat" || owner == "java/text/DecimalFormat" || owner == "java/text/ChoiceFormat" {
		vals := map[string]int{"INTEGER_FIELD": 0, "FRACTION_FIELD": 1}
		if v, ok := vals[name]; ok {
			return fmt.Sprintf("lit_%d", v), true
		}
	}
	if owner == "java/time/Month" {
		for i, n := range []string{"JANUARY", "FEBRUARY", "MARCH", "APRIL", "MAY", "JUNE",
			"JULY", "AUGUST", "SEPTEMBER", "OCTOBER", "NOVEMBER", "DECEMBER"} {
			if name == n {
				return fmt.Sprintf("month_%d", i), true
			}
		}
	}
	if owner == "java/time/DayOfWeek" {
		for i, n := range []string{"MONDAY", "TUESDAY", "WEDNESDAY", "THURSDAY", "FRIDAY",
			"SATURDAY", "SUNDAY"} {
			if name == n {
				return fmt.Sprintf("dow_%d", i), true
			}
		}
	}
	return "", false
}

var intrinsics = buildIntrinsics()

func buildIntrinsics() map[string]*Intrinsic {
	m := map[string]*Intrinsic{}
	add := func(owner, name, desc string, in *Intrinsic) {
		if in.Instance && len(in.Params) > 0 {
			in.Recv = true
		}
		m[intKey(owner, name, desc)] = in
	}
	const (
		obj = "java/lang/Object"
		str = "java/lang/String"
		sb  = "java/lang/StringBuilder"
		ps  = "java/io/PrintStream"
		sys = "java/lang/System"
		thr = "java/lang/Throwable"
	)

	// Object
	add(obj, "<init>", "()V", &Intrinsic{Sym: "", Ret: "void", Params: []string{"i64"}, Instance: true})
	add(obj, "hashCode", "()I", &Intrinsic{Sym: "jc_obj_hashCode", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add(obj, "equals", "(Ljava/lang/Object;)Z", &Intrinsic{Sym: "jc_obj_equals", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})
	add(obj, "toString", "()Ljava/lang/String;", &Intrinsic{Sym: "jc_obj_toString", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add(obj, "getClass", "()Ljava/lang/Class;", &Intrinsic{Sym: "jc_obj_class", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add(obj, "clone", "()Ljava/lang/Object;", &Intrinsic{Sym: "jc_obj_clone", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add(obj, "finalize", "()V", &Intrinsic{Sym: "jc_noop", Ret: "void", Params: []string{"i64"}, Instance: true})

	// String
	add(str, "<init>", "()V", &Intrinsic{Ret: "void", Instance: true})
	add(str, "length", "()I", &Intrinsic{Sym: "jc_str_length", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add(str, "charAt", "(I)C", &Intrinsic{Sym: "jc_str_charAt", Ret: "i32", Params: []string{"i64", "i32"}, Instance: true})
	add(str, "hashCode", "()I", &Intrinsic{Sym: "jc_str_hashCode", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add(str, "equals", "(Ljava/lang/Object;)Z", &Intrinsic{Sym: "jc_str_equals", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})
	add(str, "isEmpty", "()Z", &Intrinsic{Sym: "jc_str_isEmpty", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add(str, "toString", "()Ljava/lang/String;", &Intrinsic{Sym: "jc_str_toString", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add(str, "concat", "(Ljava/lang/String;)Ljava/lang/String;", &Intrinsic{Sym: "jc_str_concat", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true})
	add(str, "substring", "(I)Ljava/lang/String;", &Intrinsic{Sym: "jc_str_substring_from", Ret: "i64", Params: []string{"i64", "i32"}, Instance: true})
	add(str, "substring", "(II)Ljava/lang/String;", &Intrinsic{Sym: "jc_str_substring", Ret: "i64", Params: []string{"i64", "i32", "i32"}, Instance: true})
	add(str, "indexOf", "(I)I", &Intrinsic{Sym: "jc_str_indexOf_codePoint", Ret: "i32", Params: []string{"i64", "i32", "i32"}, Instance: true, Extra: []string{"i32 0"}})
	add(str, "indexOf", "(II)I", &Intrinsic{Sym: "jc_str_indexOf_codePoint", Ret: "i32", Params: []string{"i64", "i32", "i32"}, Instance: true})
	add(str, "indexOf", "(Ljava/lang/String;)I", &Intrinsic{Sym: "jc_str_indexOf_str", Ret: "i32", Params: []string{"i64", "i64", "i32"}, Instance: true, Extra: []string{"i32 0"}})
	add(str, "indexOf", "(Ljava/lang/String;I)I", &Intrinsic{Sym: "jc_str_indexOf_str", Ret: "i32", Params: []string{"i64", "i64", "i32"}, Instance: true})
	add(str, "trim", "()Ljava/lang/String;", &Intrinsic{Sym: "jc_str_trim", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add(str, "equalsIgnoreCase", "(Ljava/lang/String;)Z", &Intrinsic{Sym: "jc_str_equalsIgnoreCase", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})
	add(str, "startsWith", "(Ljava/lang/String;)Z", &Intrinsic{Sym: "jc_str_startsWith", Ret: "i32", Params: []string{"i64", "i64", "i32"}, Instance: true, Extra: []string{"i32 0"}})
	add(str, "startsWith", "(Ljava/lang/String;I)Z", &Intrinsic{Sym: "jc_str_startsWith", Ret: "i32", Params: []string{"i64", "i64", "i32"}, Instance: true})
	add(str, "endsWith", "(Ljava/lang/String;)Z", &Intrinsic{Sym: "jc_str_endsWith", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})
	add(str, "compareTo", "(Ljava/lang/String;)I", &Intrinsic{Sym: "jc_str_compareTo", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})
	add(str, "replace", "(Ljava/lang/CharSequence;Ljava/lang/CharSequence;)Ljava/lang/String;", &Intrinsic{Sym: "jc_str_replace_str", Ret: "i64", Params: []string{"i64", "i64", "i64"}, Instance: true})
	add(str, "replace", "(CC)Ljava/lang/String;", &Intrinsic{Sym: "jc_str_replace_char", Ret: "i64", Params: []string{"i64", "i32", "i32"}, Instance: true})
	add(str, "toLowerCase", "(Ljava/util/Locale;)Ljava/lang/String;", &Intrinsic{Sym: "jc_str_toLowerCase_locale", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true})
	add(str, "toUpperCase", "(Ljava/util/Locale;)Ljava/lang/String;", &Intrinsic{Sym: "jc_str_toUpperCase_locale", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true})
	add(str, "toLowerCase", "()Ljava/lang/String;", &Intrinsic{Sym: "jc_str_toLowerCase", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add(str, "toUpperCase", "()Ljava/lang/String;", &Intrinsic{Sym: "jc_str_toUpperCase", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add(str, "toCharArray", "()[C", &Intrinsic{Sym: "jc_str_toCharArray", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add(str, "<init>", "([C)V", &Intrinsic{Sym: "jc_str_init_chars", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
	add(str, "<init>", "([CII)V", &Intrinsic{Sym: "jc_str_init_chars_range", Ret: "void", Params: []string{"i64", "i64", "i32", "i32"}, Instance: true})
	add(str, "<init>", "(Ljava/lang/String;)V", &Intrinsic{Sym: "jc_str_init_str", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
	add(str, "valueOf", "([C)Ljava/lang/String;", &Intrinsic{Sym: "jc_string_from_chars", Ret: "i64", Params: []string{"i64"}})
	add(str, "valueOf", "(I)Ljava/lang/String;", &Intrinsic{Sym: "jc_int_to_string", Ret: "i64", Params: []string{"i32"}})
	add(str, "valueOf", "(J)Ljava/lang/String;", &Intrinsic{Sym: "jc_long_to_string", Ret: "i64", Params: []string{"i64"}})
	add(str, "valueOf", "(Z)Ljava/lang/String;", &Intrinsic{Sym: "jc_bool_to_string", Ret: "i64", Params: []string{"i32"}})
	add(str, "valueOf", "(C)Ljava/lang/String;", &Intrinsic{Sym: "jc_char_to_string", Ret: "i64", Params: []string{"i32"}})
	add(str, "valueOf", "(Ljava/lang/Object;)Ljava/lang/String;", &Intrinsic{Sym: "jc_obj_toString", Ret: "i64", Params: []string{"i64"}})
	add(str, "valueOf", "(F)Ljava/lang/String;", &Intrinsic{Sym: "jc_float_to_string", Ret: "i64", Params: []string{"i64"}})
	add(str, "valueOf", "(D)Ljava/lang/String;", &Intrinsic{Sym: "jc_double_to_string", Ret: "i64", Params: []string{"i64"}})

	// StringBuilder
	add(sb, "<init>", "()V", &Intrinsic{Sym: "jc_sb_init", Ret: "void", Params: []string{"i64"}, Instance: true})
	add(sb, "<init>", "(I)V", &Intrinsic{Sym: "jc_sb_init_cap", Ret: "void", Params: []string{"i64", "i32"}, Instance: true})
	add(sb, "<init>", "(Ljava/lang/String;)V", &Intrinsic{Sym: "jc_sb_init_str", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
	add(sb, "append", "(Ljava/lang/String;)Ljava/lang/StringBuilder;", &Intrinsic{Sym: "jc_sb_append_str", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Self: true})
	add(sb, "append", "(C)Ljava/lang/StringBuilder;", &Intrinsic{Sym: "jc_sb_append_char", Ret: "void", Params: []string{"i64", "i32"}, Instance: true, Self: true})
	add(sb, "append", "(I)Ljava/lang/StringBuilder;", &Intrinsic{Sym: "jc_sb_append_int", Ret: "void", Params: []string{"i64", "i32"}, Instance: true, Self: true})
	add(sb, "append", "(J)Ljava/lang/StringBuilder;", &Intrinsic{Sym: "jc_sb_append_long", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Self: true})
	add(sb, "append", "(Z)Ljava/lang/StringBuilder;", &Intrinsic{Sym: "jc_sb_append_bool", Ret: "void", Params: []string{"i64", "i32"}, Instance: true, Self: true})
	add(sb, "append", "(F)Ljava/lang/StringBuilder;", &Intrinsic{Sym: "jc_sb_append_float", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Self: true})
	add(sb, "append", "(D)Ljava/lang/StringBuilder;", &Intrinsic{Sym: "jc_sb_append_double", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Self: true})
	add(sb, "append", "(Ljava/lang/Object;)Ljava/lang/StringBuilder;", &Intrinsic{Sym: "jc_sb_append_obj", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Self: true})
	add(sb, "reverse", "()Ljava/lang/StringBuilder;", &Intrinsic{Sym: "jc_sb_reverse", Ret: "void", Params: []string{"i64"}, Instance: true, Self: true})
	add(sb, "toString", "()Ljava/lang/String;", &Intrinsic{Sym: "jc_sb_to_string", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add(sb, "length", "()I", &Intrinsic{Sym: "jc_sb_length", Ret: "i32", Params: []string{"i64"}, Instance: true})

	// PrintStream: the receiver selects stdout, stderr or a file target.
	psm := func(name, desc, sym, ret string, params ...string) {
		add(ps, name, desc, &Intrinsic{Sym: sym, Ret: ret,
			Params: append([]string{"i64"}, params...), Instance: true, Recv: true})
	}
	psm("print", "(Ljava/lang/String;)V", "jc_ps_print_str", "void", "i64")
	psm("print", "(I)V", "jc_ps_print_int", "void", "i32")
	psm("print", "(J)V", "jc_ps_print_long", "void", "i64")
	psm("print", "(C)V", "jc_ps_print_char", "void", "i32")
	psm("print", "(Z)V", "jc_ps_print_bool", "void", "i32")
	psm("print", "(F)V", "jc_ps_print_float", "void", "i64")
	psm("print", "(D)V", "jc_ps_print_double", "void", "i64")
	psm("print", "(Ljava/lang/Object;)V", "jc_ps_print_obj", "void", "i64")
	psm("println", "()V", "jc_ps_println_nl", "void")
	psm("println", "(Ljava/lang/String;)V", "jc_ps_println_str", "void", "i64")
	psm("println", "(I)V", "jc_ps_println_int", "void", "i32")
	psm("println", "(J)V", "jc_ps_println_long", "void", "i64")
	psm("println", "(C)V", "jc_ps_println_char", "void", "i32")
	psm("println", "(Z)V", "jc_ps_println_bool", "void", "i32")
	psm("println", "(F)V", "jc_ps_println_float", "void", "i64")
	psm("println", "(D)V", "jc_ps_println_double", "void", "i64")
	psm("println", "(Ljava/lang/Object;)V", "jc_ps_println_obj", "void", "i64")
	psm("printf", "(Ljava/lang/String;[Ljava/lang/Object;)Ljava/io/PrintStream;", "jc_ps_printf", "void", "i64", "i64")
	psm("format", "(Ljava/lang/String;[Ljava/lang/Object;)Ljava/io/PrintStream;", "jc_ps_printf", "void", "i64", "i64")
	psm("append", "(Ljava/lang/CharSequence;)Ljava/io/PrintStream;", "jc_ps_print_obj", "void", "i64")

	psm("flush", "()V", "jc_ps_flush", "void")
	psm("close", "()V", "jc_ps_close", "void")
	add(ps, "<init>", "(Ljava/io/OutputStream;)V", &Intrinsic{Sym: "jc_ps_init_stream", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
	add(ps, "<init>", "(Ljava/lang/String;)V", &Intrinsic{Sym: "jc_ps_init_file", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Requires: []string{"java/io/FileNotFoundException"}})
	add(ps, "<init>", "(Ljava/io/File;)V", &Intrinsic{Sym: "jc_ps_init_file_obj", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Requires: []string{"java/io/FileNotFoundException"}})

	// System
	add(sys, "currentTimeMillis", "()J", &Intrinsic{Sym: "jc_system_currentTimeMillis", Ret: "i64"})
	add(sys, "nanoTime", "()J", &Intrinsic{Sym: "jc_system_nanoTime", Ret: "i64"})
	add(sys, "exit", "(I)V", &Intrinsic{Sym: "jc_exit", Ret: "void", Params: []string{"i32"}})
	// java.lang.Runtime shutdown lifecycle
	rt := "java/lang/Runtime"
	add(rt, "getRuntime", "()Ljava/lang/Runtime;", &Intrinsic{Sym: "jc_runtime_getRuntime", Ret: "i64", Requires: []string{rt}})
	add(rt, "addShutdownHook", "(Ljava/lang/Thread;)V", &Intrinsic{Sym: "jc_runtime_addShutdownHook", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Requires: []string{"java/lang/Thread", "java/lang/Runnable"}})
	add(rt, "removeShutdownHook", "(Ljava/lang/Thread;)Z", &Intrinsic{Sym: "jc_runtime_removeShutdownHook", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true, Requires: []string{"java/lang/Thread", "java/lang/Runnable"}})
	add(rt, "halt", "(I)V", &Intrinsic{Sym: "jc_runtime_halt", Ret: "void", Params: []string{"i64", "i32"}, Instance: true})
	add(rt, "freeMemory", "()J", &Intrinsic{Sym: "jc_runtime_freeMemory", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add(rt, "totalMemory", "()J", &Intrinsic{Sym: "jc_runtime_totalMemory", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add(rt, "maxMemory", "()J", &Intrinsic{Sym: "jc_runtime_maxMemory", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add(rt, "gc", "()V", &Intrinsic{Sym: "jc_runtime_gc", Ret: "void", Params: []string{"i64"}, Instance: true})
	add(rt, "runFinalization", "()V", &Intrinsic{Sym: "jc_runtime_runFinalization", Ret: "void", Params: []string{"i64"}, Instance: true})
	add(rt, "availableProcessors", "()I", &Intrinsic{Sym: "jc_runtime_availableProcessors", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add(rt, "traceInstructions", "(Z)V", &Intrinsic{Sym: "jc_noop", Ret: "void", DropArgs: true})
	add(rt, "traceMethodCalls", "(Z)V", &Intrinsic{Sym: "jc_noop", Ret: "void", DropArgs: true})
	add(sys, "gc", "()V", &Intrinsic{Sym: "jc_system_gc", Ret: "void"})
	add(sys, "runFinalization", "()V", &Intrinsic{Sym: "jc_system_runFinalization", Ret: "void"})
	add(sys, "arraycopy", "(Ljava/lang/Object;ILjava/lang/Object;II)V", &Intrinsic{Sym: "jc_arraycopy", Ret: "void", Params: []string{"i64", "i32", "i64", "i32", "i32"}})

	// JNI native library loading.
	add(sys, "loadLibrary", "(Ljava/lang/String;)V", &Intrinsic{Sym: "jc_system_loadLibrary", Ret: "void", Params: []string{"i64"}, Requires: []string{"java/lang/UnsatisfiedLinkError"}})
	add(sys, "load", "(Ljava/lang/String;)V", &Intrinsic{Sym: "jc_system_load", Ret: "void", Params: []string{"i64"}, Requires: []string{"java/lang/UnsatisfiedLinkError"}})
	add(sys, "mapLibraryName", "(Ljava/lang/String;)Ljava/lang/String;", &Intrinsic{Sym: "jc_system_mapLibraryName", Ret: "i64", Params: []string{"i64"}})
	add(rt, "loadLibrary", "(Ljava/lang/String;)V", &Intrinsic{Sym: "jc_runtime_loadLibrary", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Requires: []string{"java/lang/UnsatisfiedLinkError"}})
	add(rt, "load", "(Ljava/lang/String;)V", &Intrinsic{Sym: "jc_runtime_load", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Requires: []string{"java/lang/UnsatisfiedLinkError"}})

	// Boxed numbers / text conversions
	add("java/lang/Integer", "parseInt", "(Ljava/lang/String;)I", &Intrinsic{Sym: "jc_string_to_int", Ret: "i32", Params: []string{"i64"}})
	add("java/lang/Integer", "parseInt", "(Ljava/lang/String;I)I", &Intrinsic{Sym: "jc_string_to_int_radix", Ret: "i32", Params: []string{"i64", "i32"}})
	add("java/lang/Integer", "toHexString", "(I)Ljava/lang/String;", &Intrinsic{Sym: "jc_int_to_hex", Ret: "i64", Params: []string{"i32"}})
	add("java/lang/Integer", "toOctalString", "(I)Ljava/lang/String;", &Intrinsic{Sym: "jc_int_to_octal", Ret: "i64", Params: []string{"i32"}})
	add("java/lang/Integer", "toBinaryString", "(I)Ljava/lang/String;", &Intrinsic{Sym: "jc_int_to_binary", Ret: "i64", Params: []string{"i32"}})
	add("java/lang/Long", "toHexString", "(J)Ljava/lang/String;", &Intrinsic{Sym: "jc_long_to_hex", Ret: "i64", Params: []string{"i64"}})
	add("java/lang/Integer", "toString", "(I)Ljava/lang/String;", &Intrinsic{Sym: "jc_int_to_string", Ret: "i64", Params: []string{"i32"}})
	add("java/lang/Long", "parseLong", "(Ljava/lang/String;)J", &Intrinsic{Sym: "jc_string_to_long", Ret: "i64", Params: []string{"i64"}})
	add("java/lang/Long", "parseLong", "(Ljava/lang/String;I)J", &Intrinsic{Sym: "jc_string_to_long_radix", Ret: "i64", Params: []string{"i64", "i32"}})
	add("java/lang/Long", "toString", "(J)Ljava/lang/String;", &Intrinsic{Sym: "jc_long_to_string", Ret: "i64", Params: []string{"i64"}})
	add("java/lang/Boolean", "toString", "(Z)Ljava/lang/String;", &Intrinsic{Sym: "jc_bool_to_string", Ret: "i64", Params: []string{"i32"}})
	add("java/lang/Character", "toString", "(C)Ljava/lang/String;", &Intrinsic{Sym: "jc_char_to_string", Ret: "i64", Params: []string{"i32"}})

	// Math
	add("java/lang/Math", "abs", "(I)I", &Intrinsic{Sym: "jc_math_abs_i", Ret: "i32", Params: []string{"i32"}})
	add("java/lang/Math", "abs", "(J)J", &Intrinsic{Sym: "jc_math_abs_l", Ret: "i64", Params: []string{"i64"}})
	add("java/lang/Math", "min", "(II)I", &Intrinsic{Sym: "jc_math_min_i", Ret: "i32", Params: []string{"i32", "i32"}})
	add("java/lang/Math", "max", "(II)I", &Intrinsic{Sym: "jc_math_max_i", Ret: "i32", Params: []string{"i32", "i32"}})
	add("java/lang/Math", "min", "(JJ)J", &Intrinsic{Sym: "jc_math_min_l", Ret: "i64", Params: []string{"i64", "i64"}})
	add("java/lang/Math", "max", "(JJ)J", &Intrinsic{Sym: "jc_math_max_l", Ret: "i64", Params: []string{"i64", "i64"}})
	for _, mathOwner := range []string{"java/lang/Math", "java/lang/StrictMath"} {
		for _, f := range []struct{ name, desc, sym string }{
			{"sqrt", "(D)D", "jc_math_sqrt"}, {"sin", "(D)D", "jc_math_sin"}, {"cos", "(D)D", "jc_math_cos"},
			{"tan", "(D)D", "jc_math_tan"}, {"asin", "(D)D", "jc_math_asin"}, {"acos", "(D)D", "jc_math_acos"},
			{"atan", "(D)D", "jc_math_atan"}, {"exp", "(D)D", "jc_math_exp"}, {"log", "(D)D", "jc_math_log"},
			{"log10", "(D)D", "jc_math_log10"}, {"log1p", "(D)D", "jc_math_log1p"}, {"expm1", "(D)D", "jc_math_expm1"},
			{"cbrt", "(D)D", "jc_math_cbrt"}, {"floor", "(D)D", "jc_math_floor"},
			{"ceil", "(D)D", "jc_math_ceil"}, {"rint", "(D)D", "jc_math_rint"},
			{"toRadians", "(D)D", "jc_math_toRadians"}, {"toDegrees", "(D)D", "jc_math_toDegrees"},
			{"pow", "(DD)D", "jc_math_pow"}, {"atan2", "(DD)D", "jc_math_atan2"},
			{"IEEEremainder", "(DD)D", "jc_math_ieeeremainder"},
			{"hypot", "(DD)D", "jc_math_hypot"}, {"copySign", "(DD)D", "jc_math_copysign"},
			{"round", "(D)J", "jc_math_round_d"},
			{"max", "(DD)D", "jc_math_max_d"}, {"min", "(DD)D", "jc_math_min_d"},
			{"max", "(FF)F", "jc_math_max_f"}, {"min", "(FF)F", "jc_math_min_f"},
			{"ulp", "(D)D", "jc_math_ulp"}, {"signum", "(D)D", "jc_math_signum"},
		} {
			params := []string{"i64"}
			if strings.Contains(f.desc, "DD") || strings.Contains(f.desc, "FF") {
				params = []string{"i64", "i64"}
			}
			add(mathOwner, f.name, f.desc, &Intrinsic{Sym: f.sym, Ret: "i64", Params: params})
		}
		add(mathOwner, "round", "(F)I", &Intrinsic{Sym: "jc_math_round_f", Ret: "i32", Params: []string{"i64"}})
		add(mathOwner, "abs", "(D)D", &Intrinsic{Sym: "jc_math_absd", Ret: "i64", Params: []string{"i64"}})
		add(mathOwner, "abs", "(F)F", &Intrinsic{Sym: "jc_math_absf", Ret: "i64", Params: []string{"i64"}})
	}
	add("java/lang/Math", "sqrt", "(D)D", &Intrinsic{Sym: "jc_math_sqrt", Ret: "i64", Params: []string{"i64"}})
	add("java/lang/Double", "isNaN", "(D)Z", &Intrinsic{Sym: "jc_double_isnan", Ret: "i32", Params: []string{"i64"}})
	add("java/lang/Double", "isInfinite", "(D)Z", &Intrinsic{Sym: "jc_double_isinfinite", Ret: "i32", Params: []string{"i64"}})
	add("java/lang/Double", "isFinite", "(D)Z", &Intrinsic{Sym: "jc_double_isfinite", Ret: "i32", Params: []string{"i64"}})
	add("java/lang/Float", "isFinite", "(F)Z", &Intrinsic{Sym: "jc_float_isfinite", Ret: "i32", Params: []string{"i64"}})
	add("java/lang/Float", "isNaN", "(F)Z", &Intrinsic{Sym: "jc_float_isnan", Ret: "i32", Params: []string{"i64"}})
	add("java/lang/Float", "isInfinite", "(F)Z", &Intrinsic{Sym: "jc_float_isinfinite", Ret: "i32", Params: []string{"i64"}})
	add("java/lang/Float", "intBitsToFloat", "(I)F", &Intrinsic{Sym: "jc_int_bits_to_float", Ret: "i64", Params: []string{"i32"}})
	add("java/lang/Float", "floatToIntBits", "(F)I", &Intrinsic{Sym: "jc_float_bits", Ret: "i32", Params: []string{"i64"}})
	add("java/lang/Float", "floatToRawIntBits", "(F)I", &Intrinsic{Sym: "jc_float_bits", Ret: "i32", Params: []string{"i64"}})
	add("java/lang/Float", "compare", "(FF)I", &Intrinsic{Sym: "jc_float_compare", Ret: "i32", Params: []string{"i64", "i64"}})
	add("java/lang/Double", "longBitsToDouble", "(J)D", &Intrinsic{Sym: "jc_double_bits", Ret: "i64", Params: []string{"i64"}})
	add("java/lang/Double", "doubleToLongBits", "(D)J", &Intrinsic{Sym: "jc_double_bits", Ret: "i64", Params: []string{"i64"}})
	add("java/lang/Double", "doubleToRawLongBits", "(D)J", &Intrinsic{Sym: "jc_double_bits", Ret: "i64", Params: []string{"i64"}})
	add("java/lang/Double", "compare", "(DD)I", &Intrinsic{Sym: "jc_double_compare", Ret: "i32", Params: []string{"i64", "i64"}})

	// Boxed primitives
	for _, b := range []struct {
		owner, valDesc, unbox string
		boxedDesc             string
	}{
		{"java/lang/Integer", "I", "intValue", "()I"},
		{"java/lang/Long", "J", "longValue", "()J"},
		{"java/lang/Short", "S", "shortValue", "()S"},
		{"java/lang/Byte", "B", "byteValue", "()B"},
		{"java/lang/Float", "F", "floatValue", "()F"},
		{"java/lang/Double", "D", "doubleValue", "()D"},
		{"java/lang/Boolean", "Z", "booleanValue", "()Z"},
		{"java/lang/Character", "C", "charValue", "()C"},
	} {
		objDesc := "L" + b.owner + ";"
		add(b.owner, "valueOf", "("+b.valDesc+")"+objDesc, &Intrinsic{Sym: "jc_box", Ret: "i64", Params: []string{"i64"}, ClassArg: true})
		add(b.owner, "<init>", "("+b.valDesc+")V", &Intrinsic{Sym: "jc_box_init", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
		add(b.owner, b.unbox, b.boxedDesc, &Intrinsic{Sym: "jc_unbox", Ret: "i64", Params: []string{"i64"}, Instance: true})
		add(b.owner, "toString", "()Ljava/lang/String;", &Intrinsic{Sym: "jc_box_to_string", Ret: "i64", Params: []string{"i64"}, Instance: true})
		add(b.owner, "hashCode", "()I", &Intrinsic{Sym: "jc_box_hashCode", Ret: "i32", Params: []string{"i64"}, Instance: true})
		add(b.owner, "equals", "(Ljava/lang/Object;)Z", &Intrinsic{Sym: "jc_box_equals", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})
		if b.owner == "java/lang/Double" || b.owner == "java/lang/Float" {
			add(b.owner, "isNaN", "()Z", &Intrinsic{Sym: "jc_box_isnan", Ret: "i32", Params: []string{"i64"}, Instance: true})
			add(b.owner, "isInfinite", "()Z", &Intrinsic{Sym: "jc_box_isinfinite", Ret: "i32", Params: []string{"i64"}, Instance: true})
		}
	}
	add("java/lang/Double", "parseDouble", "(Ljava/lang/String;)D", &Intrinsic{Sym: "jc_double_parse", Ret: "i64", Params: []string{"i64"}})
	add("java/lang/Double", "valueOf", "(Ljava/lang/String;)Ljava/lang/Double;", &Intrinsic{Sym: "jc_double_valueOf_str", Ret: "i64", Params: []string{"i64"}})
	add("java/lang/Float", "parseFloat", "(Ljava/lang/String;)F", &Intrinsic{Sym: "jc_float_parse", Ret: "i64", Params: []string{"i64"}})
	add("java/lang/Float", "valueOf", "(Ljava/lang/String;)Ljava/lang/Float;", &Intrinsic{Sym: "jc_float_valueOf_str", Ret: "i64", Params: []string{"i64"}})
	add("java/lang/Integer", "valueOf", "(Ljava/lang/String;)Ljava/lang/Integer;", &Intrinsic{Sym: "jc_int_valueOf_str", Ret: "i64", Params: []string{"i64"}})
	add("java/lang/Long", "valueOf", "(Ljava/lang/String;)Ljava/lang/Long;", &Intrinsic{Sym: "jc_long_valueOf_str", Ret: "i64", Params: []string{"i64"}})
	add("java/lang/Double", "toString", "(D)Ljava/lang/String;", &Intrinsic{Sym: "jc_double_to_string", Ret: "i64", Params: []string{"i64"}})
	// Character classification and Unicode queries.
	ch := "java/lang/Character"
	for _, cc := range []struct{ name, sym string }{
		{"isDigit", "jc_char_isDigit"}, {"isLetter", "jc_char_isLetter"},
		{"isLetterOrDigit", "jc_char_isLetterOrDigit"}, {"isWhitespace", "jc_char_isWhitespace"},
		{"isSpaceChar", "jc_char_isSpaceChar"}, {"isSpace", "jc_char_isSpace"},
		{"isUpperCase", "jc_char_isUpperCase"}, {"isLowerCase", "jc_char_isLowerCase"},
		{"isTitleCase", "jc_char_isTitleCase"}, {"isAlphabetic", "jc_char_isAlphabetic"},
		{"isIdeographic", "jc_char_isIdeographic"}, {"isDefined", "jc_char_isDefined"},
		{"isJavaIdentifierStart", "jc_char_isJavaIdentifierStart"},
		{"isJavaIdentifierPart", "jc_char_isJavaIdentifierPart"},
		{"isUnicodeIdentifierStart", "jc_char_isUnicodeIdentifierStart"},
		{"isUnicodeIdentifierPart", "jc_char_isUnicodeIdentifierPart"},
		{"isIdentifierIgnorable", "jc_char_isIdentifierIgnorable"},
		{"isISOControl", "jc_char_isISOControl"}, {"isMirrored", "jc_char_isMirrored"},
		{"isJavaLetter", "jc_char_isJavaLetter"},
		{"isJavaLetterOrDigit", "jc_char_isJavaLetterOrDigit"},
		{"isEmoji", "jc_char_isEmoji"}, {"isEmojiComponent", "jc_char_isEmojiComponent"},
		{"isEmojiModifier", "jc_char_isEmojiModifier"},
		{"isEmojiModifierBase", "jc_char_isEmojiModifierBase"},
		{"isEmojiPresentation", "jc_char_isEmojiPresentation"},
		{"isExtendedPictographic", "jc_char_isExtendedPictographic"},
	} {
		add(ch, cc.name, "(C)Z", &Intrinsic{Sym: cc.sym, Ret: "i32", Params: []string{"i32"}})
		add(ch, cc.name, "(I)Z", &Intrinsic{Sym: cc.sym, Ret: "i32", Params: []string{"i32"}})
	}
	for _, cc := range []struct{ name, sym string }{
		{"toUpperCase", "jc_char_toUpperCase"}, {"toLowerCase", "jc_char_toLowerCase"},
		{"toTitleCase", "jc_char_toTitleCase"},
	} {
		add(ch, cc.name, "(C)C", &Intrinsic{Sym: cc.sym, Ret: "i32", Params: []string{"i32"}})
		add(ch, cc.name, "(I)I", &Intrinsic{Sym: cc.sym, Ret: "i32", Params: []string{"i32"}})
	}
	for _, cc := range []struct{ name, sym string }{
		{"getType", "jc_char_getType"}, {"getNumericValue", "jc_char_getNumericValue"},
	} {
		add(ch, cc.name, "(C)I", &Intrinsic{Sym: cc.sym, Ret: "i32", Params: []string{"i32"}})
		add(ch, cc.name, "(I)I", &Intrinsic{Sym: cc.sym, Ret: "i32", Params: []string{"i32"}})
	}
	add(ch, "getDirectionality", "(C)B", &Intrinsic{Sym: "jc_char_getDirectionality", Ret: "i32", Params: []string{"i32"}})
	add(ch, "getDirectionality", "(I)B", &Intrinsic{Sym: "jc_char_getDirectionality", Ret: "i32", Params: []string{"i32"}})
	add(ch, "digit", "(CI)I", &Intrinsic{Sym: "jc_char_digit", Ret: "i32", Params: []string{"i32", "i32"}})
	add(ch, "digit", "(II)I", &Intrinsic{Sym: "jc_char_digit", Ret: "i32", Params: []string{"i32", "i32"}})
	add(ch, "forDigit", "(II)C", &Intrinsic{Sym: "jc_char_forDigit", Ret: "i32", Params: []string{"i32", "i32"}})
	add(ch, "hashCode", "(C)I", &Intrinsic{Sym: "jc_char_hashCode", Ret: "i32", Params: []string{"i32"}})
	add(ch, "toString", "(I)Ljava/lang/String;", &Intrinsic{Sym: "jc_char_toString_cp", Ret: "i64", Params: []string{"i32"}, Requires: []string{"java/lang/IllegalArgumentException"}})
	add(ch, "reverseBytes", "(C)C", &Intrinsic{Sym: "jc_char_reverseBytes", Ret: "i32", Params: []string{"i32"}})
	add(ch, "isValidCodePoint", "(I)Z", &Intrinsic{Sym: "jc_char_isValidCodePoint", Ret: "i32", Params: []string{"i32"}})
	add(ch, "isBmpCodePoint", "(I)Z", &Intrinsic{Sym: "jc_char_isBMPCodePoint", Ret: "i32", Params: []string{"i32"}})
	add(ch, "isSupplementaryCodePoint", "(I)Z", &Intrinsic{Sym: "jc_char_isSupplementaryCodePoint", Ret: "i32", Params: []string{"i32"}})
	add(ch, "isHighSurrogate", "(C)Z", &Intrinsic{Sym: "jc_char_isHighSurrogate", Ret: "i32", Params: []string{"i32"}})
	add(ch, "isLowSurrogate", "(C)Z", &Intrinsic{Sym: "jc_char_isLowSurrogate", Ret: "i32", Params: []string{"i32"}})
	add(ch, "isSurrogate", "(C)Z", &Intrinsic{Sym: "jc_char_isSurrogate", Ret: "i32", Params: []string{"i32"}})
	add(ch, "isSurrogatePair", "(CC)Z", &Intrinsic{Sym: "jc_char_isSurrogatePair", Ret: "i32", Params: []string{"i32", "i32"}})
	add(ch, "toCodePoint", "(CC)I", &Intrinsic{Sym: "jc_char_toCodePoint", Ret: "i32", Params: []string{"i32", "i32"}})
	add(ch, "charCount", "(I)I", &Intrinsic{Sym: "jc_char_charCount", Ret: "i32", Params: []string{"i32"}})
	add(ch, "highSurrogate", "(I)C", &Intrinsic{Sym: "jc_char_highSurrogate", Ret: "i32", Params: []string{"i32"}})
	add(ch, "lowSurrogate", "(I)C", &Intrinsic{Sym: "jc_char_lowSurrogate", Ret: "i32", Params: []string{"i32"}})
	add(ch, "toChars", "(I)[C", &Intrinsic{Sym: "jc_char_toChars", Ret: "i64", Params: []string{"i32"}, Requires: []string{"[C", "java/lang/IllegalArgumentException"}})
	add(ch, "toChars", "(I[CI)I", &Intrinsic{Sym: "jc_char_toChars_into", Ret: "i32", Params: []string{"i32", "i64", "i32"}, Requires: []string{"java/lang/IllegalArgumentException"}})
	add(ch, "codePointAt", "(Ljava/lang/CharSequence;I)I", &Intrinsic{Sym: "jc_char_codePointAt_seq", Ret: "i32", Params: []string{"i64", "i32"}, Requires: []string{"java/lang/StringIndexOutOfBoundsException"}})
	add(ch, "codePointBefore", "(Ljava/lang/CharSequence;I)I", &Intrinsic{Sym: "jc_char_codePointBefore_seq", Ret: "i32", Params: []string{"i64", "i32"}, Requires: []string{"java/lang/StringIndexOutOfBoundsException"}})
	add(ch, "codePointCount", "(Ljava/lang/CharSequence;II)I", &Intrinsic{Sym: "jc_char_codePointCount_seq", Ret: "i32", Params: []string{"i64", "i32", "i32"}, Requires: []string{"java/lang/StringIndexOutOfBoundsException"}})
	add(ch, "offsetByCodePoints", "(Ljava/lang/CharSequence;II)I", &Intrinsic{Sym: "jc_char_offsetByCodePoints_seq", Ret: "i32", Params: []string{"i64", "i32", "i32"}, Requires: []string{"java/lang/StringIndexOutOfBoundsException"}})
	add(ch, "codePointAt", "([CI)I", &Intrinsic{Sym: "jc_char_codePointAt_arr", Ret: "i32", Params: []string{"i64", "i32"}, Requires: []string{"java/lang/StringIndexOutOfBoundsException"}})
	add(ch, "codePointAt", "([CII)I", &Intrinsic{Sym: "jc_char_codePointAt_arr_range", Ret: "i32", Params: []string{"i64", "i32", "i32"}, Requires: []string{"java/lang/StringIndexOutOfBoundsException"}})
	add(ch, "codePointBefore", "([CI)I", &Intrinsic{Sym: "jc_char_codePointBefore_arr", Ret: "i32", Params: []string{"i64", "i32"}, Requires: []string{"java/lang/StringIndexOutOfBoundsException"}})
	add(ch, "codePointBefore", "([CII)I", &Intrinsic{Sym: "jc_char_codePointBefore_arr_range", Ret: "i32", Params: []string{"i64", "i32", "i32"}, Requires: []string{"java/lang/StringIndexOutOfBoundsException"}})
	add(ch, "codePointCount", "([CII)I", &Intrinsic{Sym: "jc_char_codePointCount_arr", Ret: "i32", Params: []string{"i64", "i32", "i32"}, Requires: []string{"java/lang/StringIndexOutOfBoundsException"}})
	add(ch, "offsetByCodePoints", "([CIIII)I", &Intrinsic{Sym: "jc_char_offsetByCodePoints_arr", Ret: "i32", Params: []string{"i64", "i32", "i32", "i32", "i32"}, Requires: []string{"java/lang/StringIndexOutOfBoundsException"}})
	add(str, "<init>", "([B)V", &Intrinsic{Sym: "jc_str_init_bytes", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
	strCharsetReq := []string{"java/nio/charset/Charset", "java/nio/charset/StandardCharsets",
		"java/io/UnsupportedEncodingException", "java/nio/charset/IllegalCharsetNameException",
		"java/nio/charset/UnsupportedCharsetException", "java/nio/CharBuffer",
		"java/nio/charset/CharsetEncoder", "java/nio/charset/CharsetDecoder",
		"java/nio/charset/CoderResult", "java/nio/charset/CodingErrorAction",
		"java/nio/charset/CharacterCodingException", "java/nio/charset/MalformedInputException",
		"java/nio/charset/UnmappableCharacterException", "java/nio/charset/spi/CharsetProvider",
		"java/nio/ByteBuffer", "java/util/TreeMap", "java/util/HashSet", "java/util/HashMap",
		"java/util/Iterator", "java/util/Set", "java/lang/Boolean", "[B"}
	add(str, "<init>", "([BLjava/lang/String;)V", &Intrinsic{Sym: "jc_str_init_bytes_charset", Ret: "void", Params: []string{"i64", "i64", "i64"}, Instance: true, Requires: strCharsetReq})
	add(str, "<init>", "([BII)V", &Intrinsic{Sym: "jc_str_init_bytes_range", Ret: "void", Params: []string{"i64", "i64", "i32", "i32"}, Instance: true, Requires: strCharsetReq})
	add(str, "<init>", "([BIILjava/lang/String;)V", &Intrinsic{Sym: "jc_str_init_bytes_range_name", Ret: "void", Params: []string{"i64", "i64", "i32", "i32", "i64"}, Instance: true, Requires: strCharsetReq})
	add("java/lang/String", "getBytes", "()[B", &Intrinsic{Sym: "jc_str_getbytes_utf8", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: []string{"[B"}})
	add("java/lang/String", "getBytes", "(Ljava/lang/String;)[B", &Intrinsic{Sym: "jc_str_getbytes_charset", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: strCharsetReq})
	add("java/lang/String", "codePointAt", "(I)I", &Intrinsic{Sym: "jc_str_codePointAt", Ret: "i32", Params: []string{"i64", "i32"}, Instance: true})
	add(str, "codePointBefore", "(I)I", &Intrinsic{Sym: "jc_str_codePointBefore", Ret: "i32", Params: []string{"i64", "i32"}, Instance: true, Requires: []string{"java/lang/StringIndexOutOfBoundsException"}})
	add(str, "codePointCount", "(II)I", &Intrinsic{Sym: "jc_str_codePointCount", Ret: "i32", Params: []string{"i64", "i32", "i32"}, Instance: true, Requires: []string{"java/lang/StringIndexOutOfBoundsException"}})
	add(str, "offsetByCodePoints", "(II)I", &Intrinsic{Sym: "jc_str_offsetByCodePoints", Ret: "i32", Params: []string{"i64", "i32", "i32"}, Instance: true, Requires: []string{"java/lang/StringIndexOutOfBoundsException"}})
	add(str, "<init>", "([III)V", &Intrinsic{Sym: "jc_str_init_codepoints", Ret: "void", Params: []string{"i64", "i64", "i32", "i32"}, Instance: true, Requires: []string{"java/lang/StringIndexOutOfBoundsException", "java/lang/IllegalArgumentException"}})
	add(str, "<init>", "(Ljava/lang/StringBuilder;)V", &Intrinsic{Sym: "jc_str_init_seq", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
	add(str, "<init>", "(Ljava/lang/StringBuffer;)V", &Intrinsic{Sym: "jc_str_init_seq", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
	add(str, "copyValueOf", "([C)Ljava/lang/String;", &Intrinsic{Sym: "jc_string_from_chars", Ret: "i64", Params: []string{"i64"}})
	add(str, "copyValueOf", "([CII)Ljava/lang/String;", &Intrinsic{Sym: "jc_string_from_chars_range", Ret: "i64", Params: []string{"i64", "i32", "i32"}})
	add(str, "getChars", "(II[CI)V", &Intrinsic{Sym: "jc_str_getChars", Ret: "void", Params: []string{"i64", "i32", "i32", "i64", "i32"}, Instance: true, Requires: []string{"java/lang/StringIndexOutOfBoundsException"}})
	add(str, "contentEquals", "(Ljava/lang/CharSequence;)Z", &Intrinsic{Sym: "jc_str_contentEquals", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})
	add(str, "contentEquals", "(Ljava/lang/StringBuffer;)Z", &Intrinsic{Sym: "jc_str_contentEquals", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})
	add(str, "compareToIgnoreCase", "(Ljava/lang/String;)I", &Intrinsic{Sym: "jc_str_compareToIgnoreCase", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})
	add(str, "regionMatches", "(ZILjava/lang/String;II)Z", &Intrinsic{Sym: "jc_str_regionMatches", Ret: "i32", Params: []string{"i64", "i32", "i32", "i64", "i32", "i32"}, Instance: true})
	add(str, "regionMatches", "(ILjava/lang/String;II)Z", &Intrinsic{Sym: "jc_str_regionMatches_nc", Ret: "i32", Params: []string{"i64", "i32", "i64", "i32", "i32"}, Instance: true})
	add("java/lang/Float", "toString", "(F)Ljava/lang/String;", &Intrinsic{Sym: "jc_float_to_string", Ret: "i64", Params: []string{"i64"}})

	// java.util.Arrays.fill / copyOf for the primitive and reference arrays we
	// can represent directly.
	for _, f := range []struct {
		desc string
		kind int
	}{
		{"([BB)V", 0}, {"([CC)V", 1}, {"([SS)V", 2}, {"([II)V", 3},
		{"([JJ)V", 4}, {"([Ljava/lang/Object;Ljava/lang/Object;)V", 5},
		{"([FF)V", 6}, {"([DD)V", 7}, {"([ZZ)V", 8},
	} {
		valType := "i64"
		if f.kind != 4 && f.kind != 5 && f.kind != 6 && f.kind != 7 {
			valType = "i32"
		}
		add("java/util/Arrays", "fill", f.desc, &Intrinsic{Sym: "jc_arrays_fill", Ret: "void",
			Params: []string{"i64", valType, "i32"}, Extra: []string{"i32 " + fmt.Sprint(f.kind)}})
	}

	// java.lang.Enum backing storage: klass, name, ordinal.
	add("java/lang/Enum", "<init>", "(Ljava/lang/String;I)V", &Intrinsic{Sym: "jc_enum_init", Ret: "void", Params: []string{"i64", "i64", "i32"}, Instance: true})
	add("java/lang/Enum", "name", "()Ljava/lang/String;", &Intrinsic{Sym: "jc_enum_name", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/lang/Enum", "ordinal", "()I", &Intrinsic{Sym: "jc_enum_ordinal", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/lang/Enum", "toString", "()Ljava/lang/String;", &Intrinsic{Sym: "jc_enum_name", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/lang/Enum", "equals", "(Ljava/lang/Object;)Z", &Intrinsic{Sym: "jc_obj_equals", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})
	add("java/lang/Enum", "compareTo", "(Ljava/lang/Enum;)I", &Intrinsic{Sym: "jc_enum_compareTo", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})
	add("java/lang/Enum", "getDeclaringClass", "()Ljava/lang/Class;", &Intrinsic{Sym: "jc_enum_getDeclaringClass", Ret: "i64", Params: []string{"i64"}, Instance: true})

	// java.util.Arrays.sort (single threaded insertion sort in the runtime).
	for _, f := range []struct{ desc, sym string }{
		{"([Ljava/lang/Object;II)V", "jc_arrays_sort_obj"},
		{"([Ljava/lang/Object;)V", "jc_arrays_sort_obj_all"},
		{"([I)V", "jc_arrays_sort_int"},
		{"([J)V", "jc_arrays_sort_long"}, {"([C)V", "jc_arrays_sort_char"},
		{"([B)V", "jc_arrays_sort_byte"}, {"([S)V", "jc_arrays_sort_short"},
		{"([F)V", "jc_arrays_sort_float"}, {"([D)V", "jc_arrays_sort_double"},
	} {
		in := &Intrinsic{Sym: f.sym, Ret: "void"}
		if f.sym == "jc_arrays_sort_obj" {
			in.Params = []string{"i64", "i32", "i32"}
			in.StaticClass = "java/lang/Comparable"
		} else if f.sym == "jc_arrays_sort_obj_all" {
			in.Params = []string{"i64"}
			in.StaticClass = "java/lang/Comparable"
		} else {
			in.Params = []string{"i64"}
		}
		add("java/util/Arrays", "sort", f.desc, in)
	}
	add("java/util/Arrays", "sort", "([Ljava/lang/Object;Ljava/util/Comparator;)V",
		&Intrinsic{Sym: "jc_arrays_sort_obj_cmp_all", Ret: "void", Params: []string{"i64", "i64"}, Requires: []string{"java/util/Comparator"}})
	add("java/util/Arrays", "sort", "([Ljava/lang/Object;IILjava/util/Comparator;)V",
		&Intrinsic{Sym: "jc_arrays_sort_obj_cmp", Ret: "void", Params: []string{"i64", "i32", "i32", "i64"}, Requires: []string{"java/util/Comparator"}})

	// W4: collection breadth, Optional, String text APIs and boxed compares.
	lst := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret, Params: params, Instance: true})
	}
	for _, owner := range []string{"java/util/ArrayList", "java/util/List", "java/util/Collection"} {
		lst(owner, "isEmpty", "()Z", "jc_list_isEmpty", "i32", "i64")
		lst(owner, "clear", "()V", "jc_list_clear", "void", "i64")
		lst(owner, "contains", "(Ljava/lang/Object;)Z", "jc_list_contains", "i32", "i64", "i64")
		lst(owner, "toString", "()Ljava/lang/String;", "jc_list_to_string", "i64", "i64")
	}
	for _, owner := range []string{"java/util/ArrayList", "java/util/List"} {
		lst(owner, "set", "(ILjava/lang/Object;)Ljava/lang/Object;", "jc_list_set", "i64", "i64", "i32", "i64")
		lst(owner, "remove", "(I)Ljava/lang/Object;", "jc_list_remove_at", "i64", "i64", "i32")
		lst(owner, "indexOf", "(Ljava/lang/Object;)I", "jc_list_index_of", "i32", "i64", "i64")
		lst(owner, "lastIndexOf", "(Ljava/lang/Object;)I", "jc_list_last_index_of", "i32", "i64", "i64")
		lst(owner, "add", "(ILjava/lang/Object;)V", "jc_list_add_at", "void", "i64", "i32", "i64")
		lst(owner, "remove", "(Ljava/lang/Object;)Z", "jc_list_remove_obj", "i32", "i64", "i64")
	}
	mp := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret, Params: params, Instance: true})
	}
	for _, owner := range []string{"java/util/HashMap", "java/util/LinkedHashMap", "java/util/IdentityHashMap", "java/util/Map"} {
		mp(owner, "containsValue", "(Ljava/lang/Object;)Z", "jc_map_contains_value", "i32", "i64", "i64")
		mp(owner, "values", "()Ljava/util/Collection;", "jc_map_values", "i64", "i64")
		mp(owner, "putAll", "(Ljava/util/Map;)V", "jc_map_put_all", "void", "i64", "i64")
		mp(owner, "getOrDefault", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;", "jc_map_get_or", "i64", "i64", "i64", "i64")
		mp(owner, "remove", "(Ljava/lang/Object;Ljava/lang/Object;)Z", "jc_map_remove_kv", "i32", "i64", "i64", "i64")
		mp(owner, "toString", "()Ljava/lang/String;", "jc_map_to_string", "i64", "i64")
	}
	lst("java/util/Set", "isEmpty", "()Z", "jc_set_isEmpty", "i32", "i64")
	lst("java/util/Set", "toString", "()Ljava/lang/String;", "jc_set_to_string", "i64", "i64")
	lst("java/util/HashMap", "isEmpty", "()Z", "jc_map_isEmpty", "i32", "i64")
	lst("java/util/Map", "isEmpty", "()Z", "jc_map_isEmpty", "i32", "i64")

	add("java/util/Collections", "sort", "(Ljava/util/List;)V", &Intrinsic{Sym: "jc_collections_sort", Ret: "void", Params: []string{"i64"}})
	add("java/util/Collections", "sort", "(Ljava/util/List;Ljava/util/Comparator;)V", &Intrinsic{Sym: "jc_collections_sort_cmp", Ret: "void", Params: []string{"i64", "i64"}, Requires: []string{"java/util/Comparator"}})
	add("java/util/Collections", "reverse", "(Ljava/util/List;)V", &Intrinsic{Sym: "jc_collections_reverse", Ret: "void", Params: []string{"i64"}})
	add("java/util/Collections", "swap", "(Ljava/util/List;II)V", &Intrinsic{Sym: "jc_collections_swap", Ret: "void", Params: []string{"i64", "i32", "i32"}})
	add("java/util/Collections", "frequency", "(Ljava/util/Collection;Ljava/lang/Object;)I", &Intrinsic{Sym: "jc_collections_frequency", Ret: "i32", Params: []string{"i64", "i64"}})
	add("java/util/Collections", "emptyList", "()Ljava/util/List;", &Intrinsic{Sym: "jc_collections_empty_list", Ret: "i64", Requires: []string{"java/util/ArrayList"}})
	add("java/util/Collections", "singletonList", "(Ljava/lang/Object;)Ljava/util/List;", &Intrinsic{Sym: "jc_collections_singleton_list", Ret: "i64", Params: []string{"i64"}, Requires: []string{"java/util/ArrayList", "java/util/Collections$UnmodifiableList"}})
	add("java/util/Collections", "unmodifiableList", "(Ljava/util/List;)Ljava/util/List;", &Intrinsic{Sym: "jc_collections_unmodifiable_list", Ret: "i64", Params: []string{"i64"}, Requires: []string{"java/util/Collections$UnmodifiableList"}})
	add("java/util/Collections", "unmodifiableMap", "(Ljava/util/Map;)Ljava/util/Map;", &Intrinsic{Sym: "jc_collections_unmodifiable_map", Ret: "i64", Params: []string{"i64"}, Requires: []string{"java/util/Collections$UnmodifiableMap", "java/util/Collections$UnmodifiableSet", "java/util/Collections$UnmodifiableCollection"}})
	add("java/util/Collections", "unmodifiableSet", "(Ljava/util/Set;)Ljava/util/Set;", &Intrinsic{Sym: "jc_collections_unmodifiable_set", Ret: "i64", Params: []string{"i64"}, Requires: []string{"java/util/Collections$UnmodifiableSet"}})
	add("java/util/Collections", "emptyMap", "()Ljava/util/Map;", &Intrinsic{Sym: "jc_collections_empty_map", Ret: "i64", Requires: []string{"java/util/HashMap"}})
	add("java/util/Collections", "emptySet", "()Ljava/util/Set;", &Intrinsic{Sym: "jc_collections_empty_set", Ret: "i64", Requires: []string{"java/util/HashMap", "java/util/Set"}})

	// Java 9+ immutable collection factories: List.of/Set.of/Map.of,
	// their varargs array overloads, Map.entry/ofEntries and copyOf forms.
	listOfReq := []string{"java/util/List", "java/util/Collection", "java/util/ArrayList",
		"java/util/Collections$UnmodifiableList"}
	setOfReq := []string{"java/util/Set", "java/util/Collection", "java/util/HashSet",
		"java/util/Collections$UnmodifiableSet", "java/util/Collections$UnmodifiableCollection"}
	mapOfReq := []string{"java/util/Map", "java/util/Map$Entry", "java/util/HashMap",
		"java/util/Collections$UnmodifiableMap", "java/util/Collections$UnmodifiableSet",
		"java/util/Collections$UnmodifiableCollection"}
	for n := 0; n <= 10; n++ {
		desc := "(" + strings.Repeat("Ljava/lang/Object;", n) + ")Ljava/util/List;"
		params := make([]string, 0, 11)
		for i := 0; i < 10; i++ {
			params = append(params, "i64")
		}
		params = append(params, "i32")
		extra := make([]string, 0, 11-n)
		for i := n; i < 10; i++ {
			extra = append(extra, "i64 0")
		}
		extra = append(extra, fmt.Sprintf("i32 %d", n))
		add("java/util/List", "of", desc, &Intrinsic{Sym: "jc_list_of", Ret: "i64", Params: params, Extra: extra, Requires: listOfReq})
	}
	add("java/util/List", "of", "([Ljava/lang/Object;)Ljava/util/List;",
		&Intrinsic{Sym: "jc_list_of_array", Ret: "i64", Params: []string{"i64"}, Requires: listOfReq})
	add("java/util/List", "copyOf", "(Ljava/util/Collection;)Ljava/util/List;",
		&Intrinsic{Sym: "jc_list_copy_of", Ret: "i64", Params: []string{"i64"}, Requires: listOfReq})
	for n := 0; n <= 10; n++ {
		desc := "(" + strings.Repeat("Ljava/lang/Object;", n) + ")Ljava/util/Set;"
		params := make([]string, 0, 11)
		for i := 0; i < 10; i++ {
			params = append(params, "i64")
		}
		params = append(params, "i32")
		extra := make([]string, 0, 11-n)
		for i := n; i < 10; i++ {
			extra = append(extra, "i64 0")
		}
		extra = append(extra, fmt.Sprintf("i32 %d", n))
		add("java/util/Set", "of", desc, &Intrinsic{Sym: "jc_set_of", Ret: "i64", Params: params, Extra: extra, Requires: setOfReq})
	}
	add("java/util/Set", "of", "([Ljava/lang/Object;)Ljava/util/Set;",
		&Intrinsic{Sym: "jc_set_of_array", Ret: "i64", Params: []string{"i64"}, Requires: setOfReq})
	add("java/util/Set", "copyOf", "(Ljava/util/Collection;)Ljava/util/Set;",
		&Intrinsic{Sym: "jc_set_copy_of", Ret: "i64", Params: []string{"i64"}, Requires: setOfReq})
	for pairs := 0; pairs <= 10; pairs++ {
		desc := "(" + strings.Repeat("Ljava/lang/Object;", pairs*2) + ")Ljava/util/Map;"
		params := make([]string, 0, 21)
		for i := 0; i < 20; i++ {
			params = append(params, "i64")
		}
		params = append(params, "i32")
		extra := make([]string, 0, 21-pairs*2)
		for i := pairs * 2; i < 20; i++ {
			extra = append(extra, "i64 0")
		}
		extra = append(extra, fmt.Sprintf("i32 %d", pairs))
		add("java/util/Map", "of", desc, &Intrinsic{Sym: "jc_map_of", Ret: "i64", Params: params, Extra: extra, Requires: mapOfReq})
	}
	add("java/util/Map", "ofEntries", "([Ljava/util/Map$Entry;)Ljava/util/Map;",
		&Intrinsic{Sym: "jc_map_of_entries", Ret: "i64", Params: []string{"i64"}, Requires: mapOfReq})
	add("java/util/Map", "entry", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/util/Map$Entry;",
		&Intrinsic{Sym: "jc_map_entry_fixed", Ret: "i64", Params: []string{"i64", "i64"}, Requires: mapOfReq})
	add("java/util/Map", "copyOf", "(Ljava/util/Map;)Ljava/util/Map;",
		&Intrinsic{Sym: "jc_map_copy_of", Ret: "i64", Params: []string{"i64"}, Requires: mapOfReq})

	optReq := []string{"java/util/NoSuchElementException", "java/util/function/Consumer", "java/util/function/Supplier"}
	add("java/util/Optional", "empty", "()Ljava/util/Optional;", &Intrinsic{Sym: "jc_optional_empty", Ret: "i64", Requires: optReq})
	add("java/util/Optional", "of", "(Ljava/lang/Object;)Ljava/util/Optional;", &Intrinsic{Sym: "jc_optional_of", Ret: "i64", Params: []string{"i64"}, Requires: optReq})
	add("java/util/Optional", "ofNullable", "(Ljava/lang/Object;)Ljava/util/Optional;", &Intrinsic{Sym: "jc_optional_of_nullable", Ret: "i64", Params: []string{"i64"}, Requires: optReq})
	lst("java/util/Optional", "isPresent", "()Z", "jc_optional_isPresent", "i32", "i64")
	lst("java/util/Optional", "isEmpty", "()Z", "jc_optional_isEmpty", "i32", "i64")
	lst("java/util/Optional", "get", "()Ljava/lang/Object;", "jc_optional_get", "i64", "i64")
	lst("java/util/Optional", "orElse", "(Ljava/lang/Object;)Ljava/lang/Object;", "jc_optional_orElse", "i64", "i64", "i64")
	lst("java/util/Optional", "orElseGet", "(Ljava/util/function/Supplier;)Ljava/lang/Object;", "jc_optional_orElseGet", "i64", "i64", "i64")
	lst("java/util/Optional", "ifPresent", "(Ljava/util/function/Consumer;)V", "jc_optional_ifPresent", "void", "i64", "i64")
	lst("java/util/Optional", "toString", "()Ljava/lang/String;", "jc_optional_toString", "i64", "i64")
	for key := range m {
		if strings.HasPrefix(key, "java/util/Optional|") && !strings.HasPrefix(key, "java/util/Optional|empty") {
			m[key].Requires = optReq
		}
	}

	// String text APIs
	lst(str, "contains", "(Ljava/lang/CharSequence;)Z", "jc_string_contains", "i32", "i64", "i64")
	lst(str, "lastIndexOf", "(I)I", "jc_str_lastIndexOf_codePoint", "i32", "i64", "i32", "i32")
	m[intKey(str, "lastIndexOf", "(I)I")].Extra = []string{"i32 2147483647"}
	add(str, "lastIndexOf", "(II)I", &Intrinsic{Sym: "jc_str_lastIndexOf_codePoint", Ret: "i32", Params: []string{"i64", "i32", "i32"}, Instance: true})
	lst(str, "lastIndexOf", "(Ljava/lang/String;)I", "jc_string_lastIndexOf_str", "i32", "i64", "i64")
	add(str, "lastIndexOf", "(Ljava/lang/String;I)I", &Intrinsic{Sym: "jc_string_lastIndexOf_str_from", Ret: "i32", Params: []string{"i64", "i64", "i32"}, Instance: true})
	lst(str, "repeat", "(I)Ljava/lang/String;", "jc_string_repeat", "i64", "i64", "i32")
	add(str, "split", "(Ljava/lang/String;)[Ljava/lang/String;", &Intrinsic{Sym: "jc_string_split", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: []string{"java/util/regex/Pattern", "java/util/regex/Matcher", "[Ljava/lang/String;"}})
	add(str, "split", "(Ljava/lang/String;I)[Ljava/lang/String;", &Intrinsic{Sym: "jc_string_split_limit", Ret: "i64", Params: []string{"i64", "i64", "i32"}, Instance: true, Requires: []string{"java/util/regex/Pattern", "java/util/regex/Matcher", "[Ljava/lang/String;"}})
	add(str, "matches", "(Ljava/lang/String;)Z", &Intrinsic{Sym: "jc_string_matches", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true, Requires: []string{"java/util/regex/Pattern", "java/util/regex/Matcher", "[Ljava/lang/String;"}})
	add(str, "chars", "()Ljava/util/stream/IntStream;", &Intrinsic{Sym: "jc_str_chars", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: []string{"java/util/stream/IntStream"}})
	add(str, "codePoints", "()Ljava/util/stream/IntStream;", &Intrinsic{Sym: "jc_str_code_points", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: []string{"java/util/stream/IntStream"}})
	add(str, "isBlank", "()Z", &Intrinsic{Sym: "jc_str_isBlank", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add(str, "strip", "()Ljava/lang/String;", &Intrinsic{Sym: "jc_str_strip", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add(str, "stripLeading", "()Ljava/lang/String;", &Intrinsic{Sym: "jc_str_strip_leading", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add(str, "stripTrailing", "()Ljava/lang/String;", &Intrinsic{Sym: "jc_str_strip_trailing", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add(str, "repeat", "(I)Ljava/lang/String;", &Intrinsic{Sym: "jc_str_repeat", Ret: "i64", Params: []string{"i64", "i32"}, Instance: true})
	add(str, "lines", "()Ljava/util/stream/Stream;", &Intrinsic{Sym: "jc_str_lines", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: []string{"java/util/stream/Stream"}})
	add(str, "replaceAll", "(Ljava/lang/String;Ljava/lang/String;)Ljava/lang/String;", &Intrinsic{Sym: "jc_string_replaceAll", Ret: "i64", Params: []string{"i64", "i64", "i64"}, Instance: true, Requires: []string{"java/util/regex/Pattern", "java/util/regex/Matcher", "[Ljava/lang/String;"}})
	add(str, "replaceFirst", "(Ljava/lang/String;Ljava/lang/String;)Ljava/lang/String;", &Intrinsic{Sym: "jc_string_replaceFirst", Ret: "i64", Params: []string{"i64", "i64", "i64"}, Instance: true, Requires: []string{"java/util/regex/Pattern", "java/util/regex/Matcher", "[Ljava/lang/String;"}})
	add(str, "join", "(Ljava/lang/CharSequence;[Ljava/lang/CharSequence;)Ljava/lang/String;", &Intrinsic{Sym: "jc_string_join_array", Ret: "i64", Params: []string{"i64", "i64"}})
	add(str, "join", "(Ljava/lang/CharSequence;Ljava/lang/Iterable;)Ljava/lang/String;", &Intrinsic{Sym: "jc_string_join_list", Ret: "i64", Params: []string{"i64", "i64"}})
	add(str, "valueOf", "([CII)Ljava/lang/String;", &Intrinsic{Sym: "jc_string_from_chars_range", Ret: "i64", Params: []string{"i64", "i32", "i32"}})

	// Boxed comparisons and parsing
	add("java/lang/Integer", "compare", "(II)I", &Intrinsic{Sym: "jc_int_compare", Ret: "i32", Params: []string{"i32", "i32"}})
	add("java/lang/Long", "compare", "(JJ)I", &Intrinsic{Sym: "jc_long_compare", Ret: "i32", Params: []string{"i64", "i64"}})
	add("java/lang/Character", "compare", "(CC)I", &Intrinsic{Sym: "jc_char_compare", Ret: "i32", Params: []string{"i32", "i32"}})
	add("java/lang/Boolean", "parseBoolean", "(Ljava/lang/String;)Z", &Intrinsic{Sym: "jc_boolean_parse", Ret: "i32", Params: []string{"i64"}})
	add("java/lang/Boolean", "valueOf", "(Ljava/lang/String;)Ljava/lang/Boolean;", &Intrinsic{Sym: "jc_boolean_valueOf", Ret: "i64", Params: []string{"i64"}})
	add("java/lang/Integer", "max", "(II)I", &Intrinsic{Sym: "jc_math_max_i", Ret: "i32", Params: []string{"i32", "i32"}})
	add("java/lang/Integer", "min", "(II)I", &Intrinsic{Sym: "jc_math_min_i", Ret: "i32", Params: []string{"i32", "i32"}})
	add("java/lang/Long", "max", "(JJ)J", &Intrinsic{Sym: "jc_math_max_l", Ret: "i64", Params: []string{"i64", "i64"}})
	add("java/lang/Long", "min", "(JJ)J", &Intrinsic{Sym: "jc_math_min_l", Ret: "i64", Params: []string{"i64", "i64"}})

	// Sorted collections: TreeMap keeps keys in order, TreeSet wraps one.
	treeReq := []string{"java/util/TreeMap", "java/util/TreeSet", "java/util/Comparator", "java/util/NoSuchElementException", "java/util/Set", "java/util/Iterator", "java/lang/IllegalArgumentException"}
	add("java/util/TreeMap", "<init>", "()V", &Intrinsic{Sym: "jc_tree_init", Ret: "void", Params: []string{"i64"}, Instance: true, Requires: treeReq})
	add("java/util/TreeMap", "<init>", "(Ljava/util/Comparator;)V", &Intrinsic{Sym: "jc_tree_init_cmp", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Requires: treeReq})
	add("java/util/TreeMap", "<init>", "(Ljava/util/Map;)V", &Intrinsic{Sym: "jc_tree_init_map", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Requires: treeReq})
	add("java/util/TreeMap", "<init>", "(Ljava/util/SortedMap;)V", &Intrinsic{Sym: "jc_tree_init_sorted", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Requires: treeReq})
	add("java/util/TreeMap", "put", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;", &Intrinsic{Sym: "jc_tree_put", Ret: "i64", Params: []string{"i64", "i64", "i64"}, Instance: true, Requires: treeReq})
	add("java/util/TreeMap", "get", "(Ljava/lang/Object;)Ljava/lang/Object;", &Intrinsic{Sym: "jc_tree_get", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true})
	add("java/util/TreeMap", "containsKey", "(Ljava/lang/Object;)Z", &Intrinsic{Sym: "jc_tree_contains", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true, Requires: treeReq})
	add("java/util/TreeMap", "remove", "(Ljava/lang/Object;)Ljava/lang/Object;", &Intrinsic{Sym: "jc_tree_remove", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: treeReq})
	add("java/util/TreeMap", "getOrDefault", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;", &Intrinsic{Sym: "jc_tree_get_or", Ret: "i64", Params: []string{"i64", "i64", "i64"}, Instance: true})
	add("java/util/TreeMap", "size", "()I", &Intrinsic{Sym: "jc_map_size", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/util/TreeMap", "isEmpty", "()Z", &Intrinsic{Sym: "jc_map_isEmpty", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/util/TreeMap", "clear", "()V", &Intrinsic{Sym: "jc_tree_clear", Ret: "void", Params: []string{"i64"}, Instance: true})
	add("java/util/TreeMap", "putAll", "(Ljava/util/Map;)V", &Intrinsic{Sym: "jc_map_put_all", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
	add("java/util/TreeMap", "keySet", "()Ljava/util/Set;", &Intrinsic{Sym: "jc_tree_keySet", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: treeReq})
	add("java/util/TreeMap", "entrySet", "()Ljava/util/Set;", &Intrinsic{Sym: "jc_tree_entrySet", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: treeReq})
	add("java/util/TreeMap", "values", "()Ljava/util/Collection;", &Intrinsic{Sym: "jc_tree_values", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: treeReq})
	add("java/util/TreeMap", "firstKey", "()Ljava/lang/Object;", &Intrinsic{Sym: "jc_tree_firstKey", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: treeReq})
	add("java/util/TreeMap", "lastKey", "()Ljava/lang/Object;", &Intrinsic{Sym: "jc_tree_lastKey", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: treeReq})
	add("java/util/TreeMap", "comparator", "()Ljava/util/Comparator;", &Intrinsic{Sym: "jc_tree_comparator", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: treeReq})
	add("java/util/TreeMap", "toString", "()Ljava/lang/String;", &Intrinsic{Sym: "jc_map_to_string", Ret: "i64", Params: []string{"i64"}, Instance: true})
	for _, treeOwner := range []string{"java/util/NavigableMap", "java/util/SortedMap"} {
		add(treeOwner, "size", "()I", &Intrinsic{Sym: "jc_map_size", Ret: "i32", Params: []string{"i64"}, Instance: true})
		add(treeOwner, "isEmpty", "()Z", &Intrinsic{Sym: "jc_map_isEmpty", Ret: "i32", Params: []string{"i64"}, Instance: true})
		add(treeOwner, "clear", "()V", &Intrinsic{Sym: "jc_map_clear", Ret: "void", Params: []string{"i64"}, Instance: true})
		add(treeOwner, "put", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;",
			&Intrinsic{Sym: "jc_tree_put", Ret: "i64", Params: []string{"i64", "i64", "i64"}, Instance: true, Requires: treeReq})
		add(treeOwner, "get", "(Ljava/lang/Object;)Ljava/lang/Object;",
			&Intrinsic{Sym: "jc_tree_get", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: treeReq})
		add(treeOwner, "containsKey", "(Ljava/lang/Object;)Z",
			&Intrinsic{Sym: "jc_tree_contains", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true, Requires: treeReq})
		add(treeOwner, "remove", "(Ljava/lang/Object;)Ljava/lang/Object;",
			&Intrinsic{Sym: "jc_tree_remove", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: treeReq})
		add(treeOwner, "firstKey", "()Ljava/lang/Object;",
			&Intrinsic{Sym: "jc_tree_firstKey", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: treeReq})
		add(treeOwner, "lastKey", "()Ljava/lang/Object;",
			&Intrinsic{Sym: "jc_tree_lastKey", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: treeReq})
		add(treeOwner, "keySet", "()Ljava/util/Set;",
			&Intrinsic{Sym: "jc_tree_keySet", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: treeReq})
		add(treeOwner, "entrySet", "()Ljava/util/Set;",
			&Intrinsic{Sym: "jc_tree_entrySet", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: treeReq})
		add(treeOwner, "values", "()Ljava/util/Collection;",
			&Intrinsic{Sym: "jc_tree_values", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: treeReq})
		add(treeOwner, "toString", "()Ljava/lang/String;",
			&Intrinsic{Sym: "jc_map_to_string", Ret: "i64", Params: []string{"i64"}, Instance: true})
	}
	for _, treeOwner := range []string{"java/util/TreeMap", "java/util/NavigableMap", "java/util/SortedMap"} {
		add(treeOwner, "putAll", "(Ljava/util/Map;)V",
			&Intrinsic{Sym: "jc_map_put_all", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
		add(treeOwner, "containsValue", "(Ljava/lang/Object;)Z",
			&Intrinsic{Sym: "jc_map_contains_value", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})
		add(treeOwner, "remove", "(Ljava/lang/Object;Ljava/lang/Object;)Z",
			&Intrinsic{Sym: "jc_map_remove_kv", Ret: "i32", Params: []string{"i64", "i64", "i64"}, Instance: true})
		add(treeOwner, "putIfAbsent", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;",
			&Intrinsic{Sym: "jc_map_putIfAbsent", Ret: "i64", Params: []string{"i64", "i64", "i64"}, Instance: true})
		add(treeOwner, "replace", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;",
			&Intrinsic{Sym: "jc_map_replace", Ret: "i64", Params: []string{"i64", "i64", "i64"}, Instance: true})
		add(treeOwner, "replace", "(Ljava/lang/Object;Ljava/lang/Object;Ljava/lang/Object;)Z",
			&Intrinsic{Sym: "jc_map_replace_kvv", Ret: "i32", Params: []string{"i64", "i64", "i64", "i64"}, Instance: true})
		add(treeOwner, "computeIfAbsent", "(Ljava/lang/Object;Ljava/util/function/Function;)Ljava/lang/Object;",
			&Intrinsic{Sym: "jc_map_computeIfAbsent", Ret: "i64", Params: []string{"i64", "i64", "i64"}, Instance: true, Requires: []string{"java/util/function/Function"}})
		add(treeOwner, "computeIfPresent", "(Ljava/lang/Object;Ljava/util/function/BiFunction;)Ljava/lang/Object;",
			&Intrinsic{Sym: "jc_map_computeIfPresent", Ret: "i64", Params: []string{"i64", "i64", "i64"}, Instance: true, Requires: []string{"java/util/function/BiFunction"}})
		add(treeOwner, "compute", "(Ljava/lang/Object;Ljava/util/function/BiFunction;)Ljava/lang/Object;",
			&Intrinsic{Sym: "jc_map_compute", Ret: "i64", Params: []string{"i64", "i64", "i64"}, Instance: true, Requires: []string{"java/util/function/BiFunction"}})
		add(treeOwner, "merge", "(Ljava/lang/Object;Ljava/lang/Object;Ljava/util/function/BiFunction;)Ljava/lang/Object;",
			&Intrinsic{Sym: "jc_map_merge", Ret: "i64", Params: []string{"i64", "i64", "i64", "i64"}, Instance: true, Requires: []string{"java/util/function/BiFunction"}})
		add(treeOwner, "forEach", "(Ljava/util/function/BiConsumer;)V",
			&Intrinsic{Sym: "jc_map_forEach", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Requires: []string{"java/util/function/BiConsumer"}})
		add(treeOwner, "replaceAll", "(Ljava/util/function/BiFunction;)V",
			&Intrinsic{Sym: "jc_map_replaceAll", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Requires: []string{"java/util/function/BiFunction"}})
	}
	for _, treeOwner := range []string{"java/util/NavigableMap", "java/util/SortedMap"} {
		add(treeOwner, "getOrDefault", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;",
			&Intrinsic{Sym: "jc_map_get_or", Ret: "i64", Params: []string{"i64", "i64", "i64"}, Instance: true})
	}
	for _, treeOwner := range []string{"java/util/TreeMap", "java/util/NavigableMap", "java/util/SortedMap"} {
		add(treeOwner, "subMap", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/util/SortedMap;",
			&Intrinsic{Sym: "jc_tree_sub_map_ii", Ret: "i64", Params: []string{"i64", "i64", "i64"}, Instance: true, Requires: treeReq})
		add(treeOwner, "subMap", "(Ljava/lang/Object;ZLjava/lang/Object;Z)Ljava/util/NavigableMap;",
			&Intrinsic{Sym: "jc_tree_sub_map", Ret: "i64", Params: []string{"i64", "i64", "i32", "i64", "i32"}, Instance: true, Requires: treeReq})
		add(treeOwner, "headMap", "(Ljava/lang/Object;)Ljava/util/SortedMap;",
			&Intrinsic{Sym: "jc_tree_head_map_i", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: treeReq})
		add(treeOwner, "headMap", "(Ljava/lang/Object;Z)Ljava/util/NavigableMap;",
			&Intrinsic{Sym: "jc_tree_head_map", Ret: "i64", Params: []string{"i64", "i64", "i32"}, Instance: true, Requires: treeReq})
		add(treeOwner, "tailMap", "(Ljava/lang/Object;)Ljava/util/SortedMap;",
			&Intrinsic{Sym: "jc_tree_tail_map_i", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: treeReq})
		add(treeOwner, "tailMap", "(Ljava/lang/Object;Z)Ljava/util/NavigableMap;",
			&Intrinsic{Sym: "jc_tree_tail_map", Ret: "i64", Params: []string{"i64", "i64", "i32"}, Instance: true, Requires: treeReq})
		add(treeOwner, "descendingMap", "()Ljava/util/NavigableMap;",
			&Intrinsic{Sym: "jc_tree_descending_map", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: treeReq})
	}

	add("java/util/TreeSet", "<init>", "()V", &Intrinsic{Sym: "jc_treeset_init", Ret: "void", Params: []string{"i64"}, Instance: true, Requires: treeReq})
	add("java/util/TreeSet", "<init>", "(Ljava/util/Comparator;)V", &Intrinsic{Sym: "jc_treeset_init_cmp", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Requires: treeReq})
	add("java/util/TreeSet", "add", "(Ljava/lang/Object;)Z", &Intrinsic{Sym: "jc_treeset_add", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true, Requires: treeReq})
	add("java/util/TreeSet", "remove", "(Ljava/lang/Object;)Z", &Intrinsic{Sym: "jc_treeset_remove", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true, Requires: treeReq})
	add("java/util/TreeSet", "contains", "(Ljava/lang/Object;)Z", &Intrinsic{Sym: "jc_treeset_contains", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true, Requires: treeReq})
	add("java/util/TreeSet", "size", "()I", &Intrinsic{Sym: "jc_treeset_size", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/util/TreeSet", "isEmpty", "()Z", &Intrinsic{Sym: "jc_treeset_isEmpty", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/util/TreeSet", "iterator", "()Ljava/util/Iterator;", &Intrinsic{Sym: "jc_treeset_iterator", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: treeReq})
	add("java/util/TreeSet", "first", "()Ljava/lang/Object;", &Intrinsic{Sym: "jc_treeset_first", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: treeReq})
	add("java/util/TreeSet", "last", "()Ljava/lang/Object;", &Intrinsic{Sym: "jc_treeset_last", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: treeReq})
	add("java/util/TreeSet", "toString", "()Ljava/lang/String;", &Intrinsic{Sym: "jc_treeset_to_string", Ret: "i64", Params: []string{"i64"}, Instance: true})

	// java.io.Reader / StringReader over a Java String.
	add("java/io/Reader", "read", "()I", &Intrinsic{Sym: "jc_reader_read1", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/io/Reader", "read", "([C)I", &Intrinsic{Sym: "jc_reader_read_arr", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})
	add("java/io/Reader", "read", "([CII)I", &Intrinsic{Sym: "jc_reader_read_arr_range", Ret: "i32", Params: []string{"i64", "i64", "i32", "i32"}, Instance: true})
	add("java/io/Reader", "skip", "(J)J", &Intrinsic{Sym: "jc_reader_skip", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true})
	add("java/io/Reader", "ready", "()Z", &Intrinsic{Sym: "jc_true", Ret: "i32", Instance: true})
	add("java/io/Reader", "close", "()V", &Intrinsic{Sym: "jc_noop", Ret: "void", Instance: true})
	add("java/io/Reader", "markSupported", "()Z", &Intrinsic{Sym: "jc_true", Ret: "i32", Instance: true})
	add("java/io/Reader", "mark", "(I)V", &Intrinsic{Sym: "jc_reader_mark", Ret: "void", Params: []string{"i64", "i32"}, Instance: true})
	add("java/io/Reader", "reset", "()V", &Intrinsic{Sym: "jc_reader_reset", Ret: "void", Params: []string{"i64"}, Instance: true})
	add("java/io/StringReader", "<init>", "(Ljava/lang/String;)V", &Intrinsic{Sym: "jc_reader_init", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
	add("java/io/BufferedReader", "<init>", "(Ljava/io/Reader;)V", &Intrinsic{Sym: "jc_reader_wrap", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
	add("java/io/BufferedReader", "<init>", "(Ljava/io/Reader;I)V", &Intrinsic{Sym: "jc_reader_wrap", Ret: "void", Params: []string{"i64", "i64", "i32"}, Instance: true})
	add("java/io/BufferedReader", "readLine", "()Ljava/lang/String;", &Intrinsic{Sym: "jc_reader_readLine", Ret: "i64", Params: []string{"i64"}, Instance: true})

	// java.io.StringWriter (used by libraries that render into memory).
	add("java/io/StringWriter", "<init>", "()V", &Intrinsic{Sym: "jc_writer_init", Ret: "void", Params: []string{"i64"}, Instance: true})
	add("java/io/StringWriter", "<init>", "(I)V", &Intrinsic{Sym: "jc_writer_init", Ret: "void", Params: []string{"i64"}, Instance: true})
	add("java/io/Writer", "write", "(Ljava/lang/String;)V", &Intrinsic{Sym: "jc_writer_write_str", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
	add("java/io/Writer", "write", "(Ljava/lang/String;II)V", &Intrinsic{Sym: "jc_writer_write_str_range", Ret: "void", Params: []string{"i64", "i64", "i32", "i32"}, Instance: true})
	add("java/io/Writer", "write", "(I)V", &Intrinsic{Sym: "jc_writer_write_char", Ret: "void", Params: []string{"i64", "i32"}, Instance: true})
	add("java/io/Writer", "write", "([CII)V", &Intrinsic{Sym: "jc_writer_write_chars", Ret: "void", Params: []string{"i64", "i64", "i32", "i32"}, Instance: true})
	add("java/io/Writer", "flush", "()V", &Intrinsic{Sym: "jc_noop", Ret: "void", Instance: true})
	add("java/io/Writer", "close", "()V", &Intrinsic{Sym: "jc_noop", Ret: "void", Instance: true})
	add("java/io/Writer", "toString", "()Ljava/lang/String;", &Intrinsic{Sym: "jc_writer_to_string", Ret: "i64", Params: []string{"i64"}, Instance: true})

	// java.util.ArrayList
	add("java/util/ArrayList", "<init>", "()V", &Intrinsic{Sym: "jc_list_init", Ret: "void", Params: []string{"i64"}, Instance: true})
	add("java/util/ArrayList", "<init>", "(I)V", &Intrinsic{Sym: "jc_list_init_cap", Ret: "void", Params: []string{"i64", "i32"}, Instance: true})
	add("java/util/ArrayList", "add", "(Ljava/lang/Object;)Z", &Intrinsic{Sym: "jc_list_add", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})
	add("java/util/ArrayList", "size", "()I", &Intrinsic{Sym: "jc_list_size", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/util/ArrayList", "get", "(I)Ljava/lang/Object;", &Intrinsic{Sym: "jc_list_get", Ret: "i64", Params: []string{"i64", "i32"}, Instance: true})
	add("java/util/ArrayList", "toArray", "([Ljava/lang/Object;)[Ljava/lang/Object;", &Intrinsic{Sym: "jc_list_to_array", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true})
	add("java/util/ArrayList", "addAll", "(Ljava/util/Collection;)Z", &Intrinsic{Sym: "jc_list_addAll", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})
	add("java/util/ArrayList", "ensureCapacity", "(I)V", &Intrinsic{Sym: "jc_list_ensure", Ret: "void", Params: []string{"i64", "i32"}, Instance: true})
	add("java/util/ArrayList", "<init>", "(Ljava/util/Collection;)V", &Intrinsic{Sym: "jc_list_init_coll", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
	add("java/util/ArrayList", "iterator", "()Ljava/util/Iterator;", &Intrinsic{Sym: "jc_list_iterator", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: []string{"java/util/Iterator", "java/util/NoSuchElementException"}})
	// Interface call sites: the only List implementation is this ArrayList.
	add("java/util/List", "add", "(Ljava/lang/Object;)Z", &Intrinsic{Sym: "jc_list_add", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})
	add("java/util/List", "size", "()I", &Intrinsic{Sym: "jc_list_size", Ret: "i32", Params: []string{"i64"}, Instance: true})

	// java.util.HashMap (linear probing-free small map, integer/string keys)
	add("java/util/HashMap", "<init>", "()V", &Intrinsic{Sym: "jc_map_init", Ret: "void", Params: []string{"i64"}, Instance: true})
	add("java/util/HashMap", "<init>", "(I)V", &Intrinsic{Sym: "jc_map_init_cap", Ret: "void", Params: []string{"i64", "i32"}, Instance: true})
	add("java/util/HashMap", "put", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;", &Intrinsic{Sym: "jc_map_put", Ret: "i64", Params: []string{"i64", "i64", "i64"}, Instance: true})
	add("java/util/HashMap", "get", "(Ljava/lang/Object;)Ljava/lang/Object;", &Intrinsic{Sym: "jc_map_get", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true})
	add("java/util/HashMap", "getOrDefault", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;", &Intrinsic{Sym: "jc_map_get_or", Ret: "i64", Params: []string{"i64", "i64", "i64"}, Instance: true})
	add("java/util/HashMap", "containsKey", "(Ljava/lang/Object;)Z", &Intrinsic{Sym: "jc_map_contains", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})
	add("java/util/HashMap", "remove", "(Ljava/lang/Object;)Ljava/lang/Object;", &Intrinsic{Sym: "jc_map_remove", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true})
	add("java/util/HashMap", "size", "()I", &Intrinsic{Sym: "jc_map_size", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/util/HashMap", "isEmpty", "()Z", &Intrinsic{Sym: "jc_map_size", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/util/HashMap", "clear", "()V", &Intrinsic{Sym: "jc_map_clear", Ret: "void", Params: []string{"i64"}, Instance: true})
	for _, mowner := range []string{"java/util/HashMap", "java/util/LinkedHashMap",
		"java/util/IdentityHashMap", "java/util/Map"} {
		add(mowner, "putIfAbsent", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;",
			&Intrinsic{Sym: "jc_map_putIfAbsent", Ret: "i64", Params: []string{"i64", "i64", "i64"}, Instance: true})
		add(mowner, "replace", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;",
			&Intrinsic{Sym: "jc_map_replace", Ret: "i64", Params: []string{"i64", "i64", "i64"}, Instance: true})
		add(mowner, "replace", "(Ljava/lang/Object;Ljava/lang/Object;Ljava/lang/Object;)Z",
			&Intrinsic{Sym: "jc_map_replace_kvv", Ret: "i32", Params: []string{"i64", "i64", "i64", "i64"}, Instance: true})
		add(mowner, "remove", "(Ljava/lang/Object;Ljava/lang/Object;)Z",
			&Intrinsic{Sym: "jc_map_remove_kv", Ret: "i32", Params: []string{"i64", "i64", "i64"}, Instance: true})
		add(mowner, "computeIfAbsent", "(Ljava/lang/Object;Ljava/util/function/Function;)Ljava/lang/Object;",
			&Intrinsic{Sym: "jc_map_computeIfAbsent", Ret: "i64", Params: []string{"i64", "i64", "i64"}, Instance: true, Requires: []string{"java/util/function/Function"}})
		add(mowner, "computeIfPresent", "(Ljava/lang/Object;Ljava/util/function/BiFunction;)Ljava/lang/Object;",
			&Intrinsic{Sym: "jc_map_computeIfPresent", Ret: "i64", Params: []string{"i64", "i64", "i64"}, Instance: true, Requires: []string{"java/util/function/BiFunction"}})
		add(mowner, "compute", "(Ljava/lang/Object;Ljava/util/function/BiFunction;)Ljava/lang/Object;",
			&Intrinsic{Sym: "jc_map_compute", Ret: "i64", Params: []string{"i64", "i64", "i64"}, Instance: true, Requires: []string{"java/util/function/BiFunction"}})
		add(mowner, "merge", "(Ljava/lang/Object;Ljava/lang/Object;Ljava/util/function/BiFunction;)Ljava/lang/Object;",
			&Intrinsic{Sym: "jc_map_merge", Ret: "i64", Params: []string{"i64", "i64", "i64", "i64"}, Instance: true, Requires: []string{"java/util/function/BiFunction"}})
		add(mowner, "forEach", "(Ljava/util/function/BiConsumer;)V",
			&Intrinsic{Sym: "jc_map_forEach", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Requires: []string{"java/util/function/BiConsumer"}})
		add(mowner, "replaceAll", "(Ljava/util/function/BiFunction;)V",
			&Intrinsic{Sym: "jc_map_replaceAll", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Requires: []string{"java/util/function/BiFunction"}})
		add(mowner, "search", "(Ljava/util/function/BiFunction;)Ljava/lang/Object;",
			&Intrinsic{Sym: "jc_map_search", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: []string{"java/util/function/BiFunction"}})
	}

	for _, mowner := range []string{"java/util/IdentityHashMap", "java/util/LinkedHashMap"} {
		add(mowner, "<init>", "()V", &Intrinsic{Sym: "jc_map_init", Ret: "void", Params: []string{"i64"}, Instance: true})
		add(mowner, "<init>", "(I)V", &Intrinsic{Sym: "jc_map_init_cap", Ret: "void", Params: []string{"i64", "i32"}, Instance: true})
		add(mowner, "put", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;", &Intrinsic{Sym: "jc_map_put", Ret: "i64", Params: []string{"i64", "i64", "i64"}, Instance: true})
		add(mowner, "get", "(Ljava/lang/Object;)Ljava/lang/Object;", &Intrinsic{Sym: "jc_map_get", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true})
		add(mowner, "containsKey", "(Ljava/lang/Object;)Z", &Intrinsic{Sym: "jc_map_contains", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})
		add(mowner, "remove", "(Ljava/lang/Object;)Ljava/lang/Object;", &Intrinsic{Sym: "jc_map_remove", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true})
		add(mowner, "size", "()I", &Intrinsic{Sym: "jc_map_size", Ret: "i32", Params: []string{"i64"}, Instance: true})
		add(mowner, "isEmpty", "()Z", &Intrinsic{Sym: "jc_map_size", Ret: "i32", Params: []string{"i64"}, Instance: true})
		add(mowner, "clear", "()V", &Intrinsic{Sym: "jc_map_clear", Ret: "void", Params: []string{"i64"}, Instance: true})
	}
	add("java/util/HashMap", "keySet", "()Ljava/util/Set;", &Intrinsic{Sym: "jc_map_keySet", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: []string{"java/util/Set", "java/util/Iterator", "java/util/NoSuchElementException"}})
	add("java/util/Set", "iterator", "()Ljava/util/Iterator;", &Intrinsic{Sym: "jc_set_iterator", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/util/Set", "size", "()I", &Intrinsic{Sym: "jc_set_size", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/util/Set", "isEmpty", "()Z", &Intrinsic{Sym: "jc_set_size", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/util/Set", "contains", "(Ljava/lang/Object;)Z", &Intrinsic{Sym: "jc_set_contains", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})
	add("java/util/Set", "add", "(Ljava/lang/Object;)Z", &Intrinsic{Sym: "jc_set_add", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})
	add("java/util/Set", "remove", "(Ljava/lang/Object;)Z", &Intrinsic{Sym: "jc_set_remove", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})
	setReq := []string{"java/util/HashSet", "java/util/LinkedHashSet", "java/util/Set",
		"java/util/HashMap", "java/util/Collection", "java/util/Iterator",
		"java/util/NoSuchElementException", "java/lang/Boolean"}
	for _, setOwner := range []string{"java/util/HashSet", "java/util/LinkedHashSet", "java/util/Set"} {
		add(setOwner, "add", "(Ljava/lang/Object;)Z", &Intrinsic{Sym: "jc_set_add", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})
		add(setOwner, "remove", "(Ljava/lang/Object;)Z", &Intrinsic{Sym: "jc_set_remove", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})
		add(setOwner, "contains", "(Ljava/lang/Object;)Z", &Intrinsic{Sym: "jc_set_contains", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})
		add(setOwner, "size", "()I", &Intrinsic{Sym: "jc_set_size", Ret: "i32", Params: []string{"i64"}, Instance: true})
		add(setOwner, "isEmpty", "()Z", &Intrinsic{Sym: "jc_set_isEmpty", Ret: "i32", Params: []string{"i64"}, Instance: true})
		add(setOwner, "clear", "()V", &Intrinsic{Sym: "jc_set_clear", Ret: "void", Params: []string{"i64"}, Instance: true})
		add(setOwner, "iterator", "()Ljava/util/Iterator;", &Intrinsic{Sym: "jc_set_iterator", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: []string{"java/util/Iterator", "java/util/NoSuchElementException"}})
		add(setOwner, "toString", "()Ljava/lang/String;", &Intrinsic{Sym: "jc_set_to_string", Ret: "i64", Params: []string{"i64"}, Instance: true})
		add(setOwner, "addAll", "(Ljava/util/Collection;)Z", &Intrinsic{Sym: "jc_set_addAll", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})
	}
	add("java/util/HashSet", "<init>", "()V", &Intrinsic{Sym: "jc_hashset_init", Ret: "void", Params: []string{"i64"}, Instance: true, Requires: setReq})
	add("java/util/LinkedHashSet", "<init>", "()V", &Intrinsic{Sym: "jc_hashset_init", Ret: "void", Params: []string{"i64"}, Instance: true, Requires: setReq})
	add("java/util/HashSet", "<init>", "(I)V", &Intrinsic{Sym: "jc_hashset_init_cap", Ret: "void", Params: []string{"i64", "i32"}, Instance: true, Requires: setReq})
	add("java/util/HashSet", "<init>", "(Ljava/util/Collection;)V", &Intrinsic{Sym: "jc_hashset_init_coll", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Requires: setReq})
	add("java/util/LinkedHashSet", "<init>", "(Ljava/util/Collection;)V", &Intrinsic{Sym: "jc_hashset_init_coll", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Requires: setReq})
	add("java/util/Collections", "newSetFromMap", "(Ljava/util/Map;)Ljava/util/Set;", &Intrinsic{Sym: "jc_collections_newSetFromMap", Ret: "i64", Params: []string{"i64"}, Requires: []string{"java/util/Set", "java/lang/Boolean"}})
	add("java/util/Iterator", "hasNext", "()Z", &Intrinsic{Sym: "jc_iter_hasNext", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/util/Iterator", "next", "()Ljava/lang/Object;", &Intrinsic{Sym: "jc_iter_next", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/util/Iterator", "remove", "()V", &Intrinsic{Sym: "jc_iter_remove", Ret: "void", Params: []string{"i64"}, Instance: true})

	// java.lang.Number conversions (boxed values back to primitives).
	add("java/lang/Number", "intValue", "()I", &Intrinsic{Sym: "jc_number_int", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/lang/Number", "longValue", "()J", &Intrinsic{Sym: "jc_number_long", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/lang/Number", "doubleValue", "()D", &Intrinsic{Sym: "jc_number_double", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/lang/Number", "floatValue", "()F", &Intrinsic{Sym: "jc_number_float", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/lang/Number", "shortValue", "()S", &Intrinsic{Sym: "jc_number_int", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/lang/Number", "byteValue", "()B", &Intrinsic{Sym: "jc_number_int", Ret: "i32", Params: []string{"i64"}, Instance: true})

	// BigInteger / BigDecimal / MathContext / RoundingMode
	add("java/math/BigInteger", "<init>", "(Ljava/lang/String;)V", &Intrinsic{Sym: "jc_bigint_init", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
	add("java/math/BigInteger", "<init>", "(Ljava/lang/String;I)V", &Intrinsic{Sym: "jc_bigint_init_radix", Ret: "void", Params: []string{"i64", "i64", "i32"}, Instance: true})
	add("java/math/BigInteger", "<init>", "([B)V", &Intrinsic{Sym: "jc_bigint_init_bytes", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Requires: []string{"[B"}})
	add("java/math/BigInteger", "<init>", "(I[B)V", &Intrinsic{Sym: "jc_bigint_init_sign_bytes", Ret: "void", Params: []string{"i64", "i32", "i64"}, Instance: true, Requires: []string{"[B"}})
	add("java/math/BigInteger", "valueOf", "(J)Ljava/math/BigInteger;", &Intrinsic{Sym: "jc_bigint_valueOf", Ret: "i64", Params: []string{"i64"}})
	add("java/math/BigInteger", "bitLength", "()I", &Intrinsic{Sym: "jc_bigint_bitLength", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/math/BigInteger", "bitCount", "()I", &Intrinsic{Sym: "jc_bigint_bitCount", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/math/BigInteger", "getLowestSetBit", "()I", &Intrinsic{Sym: "jc_bigint_getLowestSetBit", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/math/BigInteger", "intValue", "()I", &Intrinsic{Sym: "jc_bigint_intValue", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/math/BigInteger", "longValue", "()J", &Intrinsic{Sym: "jc_bigint_longValue", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/math/BigInteger", "shortValue", "()S", &Intrinsic{Sym: "jc_bigint_shortValue", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/math/BigInteger", "byteValue", "()B", &Intrinsic{Sym: "jc_bigint_byteValue", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/math/BigInteger", "doubleValue", "()D", &Intrinsic{Sym: "jc_bigint_doubleValue", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/math/BigInteger", "floatValue", "()F", &Intrinsic{Sym: "jc_bigint_floatValue", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/math/BigInteger", "toString", "()Ljava/lang/String;", &Intrinsic{Sym: "jc_bigint_toString", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/math/BigInteger", "toString", "(I)Ljava/lang/String;", &Intrinsic{Sym: "jc_bigint_toString_radix", Ret: "i64", Params: []string{"i64", "i32"}, Instance: true})
	add("java/math/BigInteger", "add", "(Ljava/math/BigInteger;)Ljava/math/BigInteger;", &Intrinsic{Sym: "jc_bigint_add", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true})
	add("java/math/BigInteger", "subtract", "(Ljava/math/BigInteger;)Ljava/math/BigInteger;", &Intrinsic{Sym: "jc_bigint_subtract", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true})
	add("java/math/BigInteger", "multiply", "(Ljava/math/BigInteger;)Ljava/math/BigInteger;", &Intrinsic{Sym: "jc_bigint_multiply", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true})
	add("java/math/BigInteger", "divide", "(Ljava/math/BigInteger;)Ljava/math/BigInteger;", &Intrinsic{Sym: "jc_bigint_divide", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: []string{"java/lang/ArithmeticException"}})
	add("java/math/BigInteger", "remainder", "(Ljava/math/BigInteger;)Ljava/math/BigInteger;", &Intrinsic{Sym: "jc_bigint_remainder", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: []string{"java/lang/ArithmeticException"}})
	add("java/math/BigInteger", "mod", "(Ljava/math/BigInteger;)Ljava/math/BigInteger;", &Intrinsic{Sym: "jc_bigint_mod", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: []string{"java/lang/ArithmeticException"}})
	add("java/math/BigInteger", "divideAndRemainder", "(Ljava/math/BigInteger;)[Ljava/math/BigInteger;", &Intrinsic{Sym: "jc_bigint_divideAndRemainder", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: []string{"java/lang/ArithmeticException", "[Ljava/math/BigInteger;"}})
	add("java/math/BigInteger", "pow", "(I)Ljava/math/BigInteger;", &Intrinsic{Sym: "jc_bigint_pow", Ret: "i64", Params: []string{"i64", "i32"}, Instance: true, Requires: []string{"java/lang/ArithmeticException"}})
	add("java/math/BigInteger", "gcd", "(Ljava/math/BigInteger;)Ljava/math/BigInteger;", &Intrinsic{Sym: "jc_bigint_gcd", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true})
	add("java/math/BigInteger", "negate", "()Ljava/math/BigInteger;", &Intrinsic{Sym: "jc_bigint_negate", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/math/BigInteger", "abs", "()Ljava/math/BigInteger;", &Intrinsic{Sym: "jc_bigint_abs", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/math/BigInteger", "signum", "()I", &Intrinsic{Sym: "jc_bigint_signum", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/math/BigInteger", "compareTo", "(Ljava/math/BigInteger;)I", &Intrinsic{Sym: "jc_bigint_compareTo", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})
	add("java/math/BigInteger", "equals", "(Ljava/lang/Object;)Z", &Intrinsic{Sym: "jc_bigint_equals", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})
	add("java/math/BigInteger", "hashCode", "()I", &Intrinsic{Sym: "jc_bigint_hashCode", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/math/BigInteger", "modPow", "(Ljava/math/BigInteger;Ljava/math/BigInteger;)Ljava/math/BigInteger;", &Intrinsic{Sym: "jc_bigint_modPow", Ret: "i64", Params: []string{"i64", "i64", "i64"}, Instance: true, Requires: []string{"java/lang/ArithmeticException"}})
	add("java/math/BigInteger", "modInverse", "(Ljava/math/BigInteger;)Ljava/math/BigInteger;", &Intrinsic{Sym: "jc_bigint_modInverse", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: []string{"java/lang/ArithmeticException"}})
	add("java/math/BigInteger", "shiftLeft", "(I)Ljava/math/BigInteger;", &Intrinsic{Sym: "jc_bigint_shiftLeft", Ret: "i64", Params: []string{"i64", "i32"}, Instance: true})
	add("java/math/BigInteger", "shiftRight", "(I)Ljava/math/BigInteger;", &Intrinsic{Sym: "jc_bigint_shiftRight", Ret: "i64", Params: []string{"i64", "i32"}, Instance: true})
	add("java/math/BigInteger", "and", "(Ljava/math/BigInteger;)Ljava/math/BigInteger;", &Intrinsic{Sym: "jc_bigint_and", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true})
	add("java/math/BigInteger", "or", "(Ljava/math/BigInteger;)Ljava/math/BigInteger;", &Intrinsic{Sym: "jc_bigint_or", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true})
	add("java/math/BigInteger", "xor", "(Ljava/math/BigInteger;)Ljava/math/BigInteger;", &Intrinsic{Sym: "jc_bigint_xor", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true})
	add("java/math/BigInteger", "not", "()Ljava/math/BigInteger;", &Intrinsic{Sym: "jc_bigint_not", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/math/BigInteger", "andNot", "(Ljava/math/BigInteger;)Ljava/math/BigInteger;", &Intrinsic{Sym: "jc_bigint_andNot", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true})
	add("java/math/BigInteger", "testBit", "(I)Z", &Intrinsic{Sym: "jc_bigint_testBit", Ret: "i32", Params: []string{"i64", "i32"}, Instance: true, Requires: []string{"java/lang/ArithmeticException"}})
	add("java/math/BigInteger", "setBit", "(I)Ljava/math/BigInteger;", &Intrinsic{Sym: "jc_bigint_setBit", Ret: "i64", Params: []string{"i64", "i32"}, Instance: true, Requires: []string{"java/lang/ArithmeticException"}})
	add("java/math/BigInteger", "clearBit", "(I)Ljava/math/BigInteger;", &Intrinsic{Sym: "jc_bigint_clearBit", Ret: "i64", Params: []string{"i64", "i32"}, Instance: true, Requires: []string{"java/lang/ArithmeticException"}})
	add("java/math/BigInteger", "flipBit", "(I)Ljava/math/BigInteger;", &Intrinsic{Sym: "jc_bigint_flipBit", Ret: "i64", Params: []string{"i64", "i32"}, Instance: true, Requires: []string{"java/lang/ArithmeticException"}})
	add("java/math/BigInteger", "toByteArray", "()[B", &Intrinsic{Sym: "jc_bigint_toByteArray", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: []string{"[B"}})
	add("java/math/BigInteger", "intValueExact", "()I", &Intrinsic{Sym: "jc_bigint_intValueExact", Ret: "i32", Params: []string{"i64"}, Instance: true, Requires: []string{"java/lang/ArithmeticException"}})
	add("java/math/BigInteger", "longValueExact", "()J", &Intrinsic{Sym: "jc_bigint_longValueExact", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: []string{"java/lang/ArithmeticException"}})
	add("java/math/BigInteger", "shortValueExact", "()S", &Intrinsic{Sym: "jc_bigint_shortValueExact", Ret: "i32", Params: []string{"i64"}, Instance: true, Requires: []string{"java/lang/ArithmeticException"}})
	add("java/math/BigInteger", "byteValueExact", "()B", &Intrinsic{Sym: "jc_bigint_byteValueExact", Ret: "i32", Params: []string{"i64"}, Instance: true, Requires: []string{"java/lang/ArithmeticException"}})
	add("java/math/BigInteger", "min", "(Ljava/math/BigInteger;Ljava/math/BigInteger;)Ljava/math/BigInteger;", &Intrinsic{Sym: "jc_bigint_min", Ret: "i64", Params: []string{"i64", "i64"}})
	add("java/math/BigInteger", "max", "(Ljava/math/BigInteger;Ljava/math/BigInteger;)Ljava/math/BigInteger;", &Intrinsic{Sym: "jc_bigint_max", Ret: "i64", Params: []string{"i64", "i64"}})

	add("java/math/BigDecimal", "<init>", "(Ljava/lang/String;)V", &Intrinsic{Sym: "jc_bigdec_init", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
	add("java/math/BigDecimal", "<init>", "(Ljava/lang/String;Ljava/math/MathContext;)V", &Intrinsic{Sym: "jc_bigdec_init_mc", Ret: "void", Params: []string{"i64", "i64", "i64"}, Instance: true})
	add("java/math/BigDecimal", "<init>", "(I)V", &Intrinsic{Sym: "jc_bigdec_set_long", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
	add("java/math/BigDecimal", "<init>", "(J)V", &Intrinsic{Sym: "jc_bigdec_set_long", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
	add("java/math/BigDecimal", "<init>", "(D)V", &Intrinsic{Sym: "jc_bigdec_init_double", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
	add("java/math/BigDecimal", "<init>", "(Ljava/math/BigInteger;)V", &Intrinsic{Sym: "jc_bigdec_init_bigint", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
	add("java/math/BigDecimal", "<init>", "(Ljava/math/BigInteger;I)V", &Intrinsic{Sym: "jc_bigdec_init_bigint_scale", Ret: "void", Params: []string{"i64", "i64", "i32"}, Instance: true})
	add("java/math/BigDecimal", "<init>", "(Ljava/math/BigInteger;ILjava/math/MathContext;)V", &Intrinsic{Sym: "jc_bigdec_init_bigint_scale_mc", Ret: "void", Params: []string{"i64", "i64", "i32", "i64"}, Instance: true})
	add("java/math/BigDecimal", "compareTo", "(Ljava/math/BigDecimal;)I", &Intrinsic{Sym: "jc_bigdec_compareTo", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})
	add("java/math/BigDecimal", "toString", "()Ljava/lang/String;", &Intrinsic{Sym: "jc_bigdec_toString", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/math/BigDecimal", "toPlainString", "()Ljava/lang/String;", &Intrinsic{Sym: "jc_bigdec_toPlainString", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/math/BigDecimal", "toEngineeringString", "()Ljava/lang/String;", &Intrinsic{Sym: "jc_bigdec_toEngineeringString", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/math/BigDecimal", "toBigInteger", "()Ljava/math/BigInteger;", &Intrinsic{Sym: "jc_bigdec_toBigInteger", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/math/BigDecimal", "toBigIntegerExact", "()Ljava/math/BigInteger;", &Intrinsic{Sym: "jc_bigdec_toBigIntegerExact", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: []string{"java/lang/ArithmeticException"}})
	add("java/math/BigDecimal", "add", "(Ljava/math/BigDecimal;)Ljava/math/BigDecimal;", &Intrinsic{Sym: "jc_bigdec_add", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true})
	add("java/math/BigDecimal", "add", "(Ljava/math/BigDecimal;Ljava/math/MathContext;)Ljava/math/BigDecimal;", &Intrinsic{Sym: "jc_bigdec_add_mc", Ret: "i64", Params: []string{"i64", "i64", "i64"}, Instance: true})
	add("java/math/BigDecimal", "subtract", "(Ljava/math/BigDecimal;)Ljava/math/BigDecimal;", &Intrinsic{Sym: "jc_bigdec_subtract", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true})
	add("java/math/BigDecimal", "subtract", "(Ljava/math/BigDecimal;Ljava/math/MathContext;)Ljava/math/BigDecimal;", &Intrinsic{Sym: "jc_bigdec_subtract_mc", Ret: "i64", Params: []string{"i64", "i64", "i64"}, Instance: true})
	add("java/math/BigDecimal", "multiply", "(Ljava/math/BigDecimal;)Ljava/math/BigDecimal;", &Intrinsic{Sym: "jc_bigdec_multiply", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true})
	add("java/math/BigDecimal", "multiply", "(Ljava/math/BigDecimal;Ljava/math/MathContext;)Ljava/math/BigDecimal;", &Intrinsic{Sym: "jc_bigdec_multiply_mc", Ret: "i64", Params: []string{"i64", "i64", "i64"}, Instance: true})
	add("java/math/BigDecimal", "negate", "()Ljava/math/BigDecimal;", &Intrinsic{Sym: "jc_bigdec_negate", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/math/BigDecimal", "negate", "(Ljava/math/MathContext;)Ljava/math/BigDecimal;", &Intrinsic{Sym: "jc_bigdec_negate_mc", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true})
	add("java/math/BigDecimal", "abs", "()Ljava/math/BigDecimal;", &Intrinsic{Sym: "jc_bigdec_abs", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/math/BigDecimal", "abs", "(Ljava/math/MathContext;)Ljava/math/BigDecimal;", &Intrinsic{Sym: "jc_bigdec_abs_mc", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true})
	add("java/math/BigDecimal", "plus", "()Ljava/math/BigDecimal;", &Intrinsic{Sym: "jc_bigdec_plus", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/math/BigDecimal", "plus", "(Ljava/math/MathContext;)Ljava/math/BigDecimal;", &Intrinsic{Sym: "jc_bigdec_plus_mc", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true})
	add("java/math/BigDecimal", "round", "(Ljava/math/MathContext;)Ljava/math/BigDecimal;", &Intrinsic{Sym: "jc_bigdec_round", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: []string{"java/lang/ArithmeticException"}})
	add("java/math/BigDecimal", "signum", "()I", &Intrinsic{Sym: "jc_bigdec_signum", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/math/BigDecimal", "scale", "()I", &Intrinsic{Sym: "jc_bigdec_scale", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/math/BigDecimal", "precision", "()I", &Intrinsic{Sym: "jc_bigdec_precision", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/math/BigDecimal", "unscaledValue", "()Ljava/math/BigInteger;", &Intrinsic{Sym: "jc_bigdec_unscaledValue", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/math/BigDecimal", "ulp", "()Ljava/math/BigDecimal;", &Intrinsic{Sym: "jc_bigdec_ulp", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/math/BigDecimal", "setScale", "(I)Ljava/math/BigDecimal;", &Intrinsic{Sym: "jc_bigdec_setScale", Ret: "i64", Params: []string{"i64", "i32"}, Instance: true, Requires: []string{"java/lang/ArithmeticException"}})
	add("java/math/BigDecimal", "setScale", "(II)Ljava/math/BigDecimal;", &Intrinsic{Sym: "jc_bigdec_setScale_mode", Ret: "i64", Params: []string{"i64", "i32", "i32"}, Instance: true, Requires: []string{"java/lang/ArithmeticException"}})
	add("java/math/BigDecimal", "setScale", "(ILjava/math/RoundingMode;)Ljava/math/BigDecimal;", &Intrinsic{Sym: "jc_bigdec_setScale_rm", Ret: "i64", Params: []string{"i64", "i32", "i64"}, Instance: true, Requires: []string{"java/lang/ArithmeticException"}})
	add("java/math/BigDecimal", "divide", "(Ljava/math/BigDecimal;II)Ljava/math/BigDecimal;", &Intrinsic{Sym: "jc_bigdec_divide", Ret: "i64", Params: []string{"i64", "i64", "i32", "i32"}, Instance: true, Requires: []string{"java/lang/ArithmeticException"}})
	add("java/math/BigDecimal", "divide", "(Ljava/math/BigDecimal;ILjava/math/RoundingMode;)Ljava/math/BigDecimal;", &Intrinsic{Sym: "jc_bigdec_divide_rm_scale", Ret: "i64", Params: []string{"i64", "i64", "i32", "i64"}, Instance: true, Requires: []string{"java/lang/ArithmeticException"}})
	add("java/math/BigDecimal", "divide", "(Ljava/math/BigDecimal;Ljava/math/RoundingMode;)Ljava/math/BigDecimal;", &Intrinsic{Sym: "jc_bigdec_divide_rm", Ret: "i64", Params: []string{"i64", "i64", "i64"}, Instance: true, Requires: []string{"java/lang/ArithmeticException"}})
	add("java/math/BigDecimal", "divide", "(Ljava/math/BigDecimal;)Ljava/math/BigDecimal;", &Intrinsic{Sym: "jc_bigdec_divide_exact", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: []string{"java/lang/ArithmeticException"}})
	add("java/math/BigDecimal", "divide", "(Ljava/math/BigDecimal;Ljava/math/MathContext;)Ljava/math/BigDecimal;", &Intrinsic{Sym: "jc_bigdec_divide_mc", Ret: "i64", Params: []string{"i64", "i64", "i64"}, Instance: true, Requires: []string{"java/lang/ArithmeticException"}})
	add("java/math/BigDecimal", "divideToIntegralValue", "(Ljava/math/BigDecimal;)Ljava/math/BigDecimal;", &Intrinsic{Sym: "jc_bigdec_divideToIntegralValue", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: []string{"java/lang/ArithmeticException"}})
	add("java/math/BigDecimal", "divideToIntegralValue", "(Ljava/math/BigDecimal;Ljava/math/MathContext;)Ljava/math/BigDecimal;", &Intrinsic{Sym: "jc_bigdec_divideToIntegralValue_mc", Ret: "i64", Params: []string{"i64", "i64", "i64"}, Instance: true, Requires: []string{"java/lang/ArithmeticException"}})
	add("java/math/BigDecimal", "remainder", "(Ljava/math/BigDecimal;)Ljava/math/BigDecimal;", &Intrinsic{Sym: "jc_bigdec_remainder", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: []string{"java/lang/ArithmeticException"}})
	add("java/math/BigDecimal", "remainder", "(Ljava/math/BigDecimal;Ljava/math/MathContext;)Ljava/math/BigDecimal;", &Intrinsic{Sym: "jc_bigdec_remainder_mc", Ret: "i64", Params: []string{"i64", "i64", "i64"}, Instance: true, Requires: []string{"java/lang/ArithmeticException"}})
	add("java/math/BigDecimal", "divideAndRemainder", "(Ljava/math/BigDecimal;)[Ljava/math/BigDecimal;", &Intrinsic{Sym: "jc_bigdec_divideAndRemainder", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: []string{"java/lang/ArithmeticException", "[Ljava/math/BigDecimal;"}})
	add("java/math/BigDecimal", "divideAndRemainder", "(Ljava/math/BigDecimal;Ljava/math/MathContext;)[Ljava/math/BigDecimal;", &Intrinsic{Sym: "jc_bigdec_divideAndRemainder_mc", Ret: "i64", Params: []string{"i64", "i64", "i64"}, Instance: true, Requires: []string{"java/lang/ArithmeticException", "[Ljava/math/BigDecimal;"}})
	add("java/math/BigDecimal", "pow", "(I)Ljava/math/BigDecimal;", &Intrinsic{Sym: "jc_bigdec_pow", Ret: "i64", Params: []string{"i64", "i32"}, Instance: true, Requires: []string{"java/lang/ArithmeticException"}})
	add("java/math/BigDecimal", "pow", "(ILjava/math/MathContext;)Ljava/math/BigDecimal;", &Intrinsic{Sym: "jc_bigdec_pow_mc", Ret: "i64", Params: []string{"i64", "i32", "i64"}, Instance: true, Requires: []string{"java/lang/ArithmeticException"}})
	add("java/math/BigDecimal", "sqrt", "(Ljava/math/MathContext;)Ljava/math/BigDecimal;", &Intrinsic{Sym: "jc_bigdec_sqrt", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: []string{"java/lang/ArithmeticException"}})
	add("java/math/BigDecimal", "movePointLeft", "(I)Ljava/math/BigDecimal;", &Intrinsic{Sym: "jc_bigdec_movePointLeft", Ret: "i64", Params: []string{"i64", "i32"}, Instance: true})
	add("java/math/BigDecimal", "movePointRight", "(I)Ljava/math/BigDecimal;", &Intrinsic{Sym: "jc_bigdec_movePointRight", Ret: "i64", Params: []string{"i64", "i32"}, Instance: true})
	add("java/math/BigDecimal", "scaleByPowerOfTen", "(I)Ljava/math/BigDecimal;", &Intrinsic{Sym: "jc_bigdec_scaleByPowerOfTen", Ret: "i64", Params: []string{"i64", "i32"}, Instance: true})
	add("java/math/BigDecimal", "stripTrailingZeros", "()Ljava/math/BigDecimal;", &Intrinsic{Sym: "jc_bigdec_stripTrailingZeros", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/math/BigDecimal", "equals", "(Ljava/lang/Object;)Z", &Intrinsic{Sym: "jc_bigdec_equals", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})
	add("java/math/BigDecimal", "hashCode", "()I", &Intrinsic{Sym: "jc_bigdec_hashCode", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/math/BigDecimal", "valueOf", "(J)Ljava/math/BigDecimal;", &Intrinsic{Sym: "jc_bigdec_valueOf", Ret: "i64", Params: []string{"i64"}})
	add("java/math/BigDecimal", "valueOf", "(JI)Ljava/math/BigDecimal;", &Intrinsic{Sym: "jc_bigdec_valueOf_scale", Ret: "i64", Params: []string{"i64", "i32"}})
	add("java/math/BigDecimal", "valueOf", "(D)Ljava/math/BigDecimal;", &Intrinsic{Sym: "jc_bigdec_valueOf_double", Ret: "i64", Params: []string{"i64"}})
	add("java/math/BigDecimal", "doubleValue", "()D", &Intrinsic{Sym: "jc_bigdec_doubleValue", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/math/BigDecimal", "floatValue", "()F", &Intrinsic{Sym: "jc_bigdec_floatValue", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/math/BigDecimal", "intValue", "()I", &Intrinsic{Sym: "jc_bigdec_intValue", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/math/BigDecimal", "longValue", "()J", &Intrinsic{Sym: "jc_bigdec_longValue", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/math/BigDecimal", "shortValue", "()S", &Intrinsic{Sym: "jc_bigdec_shortValue", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/math/BigDecimal", "byteValue", "()B", &Intrinsic{Sym: "jc_bigdec_byteValue", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/math/BigDecimal", "intValueExact", "()I", &Intrinsic{Sym: "jc_bigdec_intValueExact", Ret: "i32", Params: []string{"i64"}, Instance: true, Requires: []string{"java/lang/ArithmeticException"}})
	add("java/math/BigDecimal", "longValueExact", "()J", &Intrinsic{Sym: "jc_bigdec_longValueExact", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: []string{"java/lang/ArithmeticException"}})
	add("java/math/BigDecimal", "shortValueExact", "()S", &Intrinsic{Sym: "jc_bigdec_shortValueExact", Ret: "i32", Params: []string{"i64"}, Instance: true, Requires: []string{"java/lang/ArithmeticException"}})
	add("java/math/BigDecimal", "byteValueExact", "()B", &Intrinsic{Sym: "jc_bigdec_byteValueExact", Ret: "i32", Params: []string{"i64"}, Instance: true, Requires: []string{"java/lang/ArithmeticException"}})
	add("java/math/BigDecimal", "min", "(Ljava/math/BigDecimal;Ljava/math/BigDecimal;)Ljava/math/BigDecimal;", &Intrinsic{Sym: "jc_bigdec_min", Ret: "i64", Params: []string{"i64", "i64"}})
	add("java/math/BigDecimal", "max", "(Ljava/math/BigDecimal;Ljava/math/BigDecimal;)Ljava/math/BigDecimal;", &Intrinsic{Sym: "jc_bigdec_max", Ret: "i64", Params: []string{"i64", "i64"}})

	add("java/math/MathContext", "<init>", "(I)V", &Intrinsic{Sym: "jc_mathcontext_init_int", Ret: "void", Params: []string{"i64", "i32"}, Instance: true, Requires: []string{"java/lang/IllegalArgumentException"}})
	add("java/math/MathContext", "<init>", "(ILjava/math/RoundingMode;)V", &Intrinsic{Sym: "jc_mathcontext_init_rm", Ret: "void", Params: []string{"i64", "i32", "i64"}, Instance: true, Requires: []string{"java/lang/IllegalArgumentException", "java/math/RoundingMode"}})
	add("java/math/MathContext", "<init>", "(Ljava/lang/String;)V", &Intrinsic{Sym: "jc_mathcontext_init_str", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Requires: []string{"java/lang/IllegalArgumentException"}})
	add("java/math/MathContext", "getPrecision", "()I", &Intrinsic{Sym: "jc_mathcontext_getPrecision", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/math/MathContext", "getRoundingMode", "()Ljava/math/RoundingMode;", &Intrinsic{Sym: "jc_mathcontext_getRoundingMode", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: []string{"java/math/RoundingMode"}})
	add("java/math/MathContext", "equals", "(Ljava/lang/Object;)Z", &Intrinsic{Sym: "jc_mathcontext_equals", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})
	add("java/math/MathContext", "hashCode", "()I", &Intrinsic{Sym: "jc_mathcontext_hashCode", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/math/MathContext", "toString", "()Ljava/lang/String;", &Intrinsic{Sym: "jc_mathcontext_toString", Ret: "i64", Params: []string{"i64"}, Instance: true})

	add("java/math/RoundingMode", "valueOf", "(Ljava/lang/String;)Ljava/math/RoundingMode;", &Intrinsic{Sym: "jc_roundingmode_valueOf", Ret: "i64", Params: []string{"i64"}, Requires: []string{"java/lang/IllegalArgumentException"}})
	add("java/math/RoundingMode", "values", "()[Ljava/math/RoundingMode;", &Intrinsic{Sym: "jc_roundingmode_values", Ret: "i64", Requires: []string{"[Ljava/math/RoundingMode;"}})
	add("java/math/RoundingMode", "name", "()Ljava/lang/String;", &Intrinsic{Sym: "jc_roundingmode_name", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/math/RoundingMode", "toString", "()Ljava/lang/String;", &Intrinsic{Sym: "jc_roundingmode_toString", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/math/RoundingMode", "ordinal", "()I", &Intrinsic{Sym: "jc_roundingmode_ordinal", Ret: "i32", Params: []string{"i64"}, Instance: true})

	// Throwable
	add(thr, "<init>", "()V", &Intrinsic{Sym: "jc_throwable_init", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Extra: []string{"i64 0"}})
	add(thr, "<init>", "(Ljava/lang/String;)V", &Intrinsic{Sym: "jc_throwable_init", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
	add("java/lang/AssertionError", "<init>", "(Ljava/lang/Object;)V", &Intrinsic{Sym: "jc_throwable_init_obj", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
	add(thr, "<init>", "(Ljava/lang/String;Ljava/lang/Throwable;)V", &Intrinsic{Sym: "jc_throwable_init_cause", Ret: "void", Params: []string{"i64", "i64", "i64"}, Instance: true})
	add(thr, "<init>", "(Ljava/lang/Throwable;)V", &Intrinsic{Sym: "jc_throwable_init_cause_only", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
	add(thr, "getMessage", "()Ljava/lang/String;", &Intrinsic{Sym: "jc_throwable_getMessage", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add(thr, "getCause", "()Ljava/lang/Throwable;", &Intrinsic{Sym: "jc_throwable_getCause", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add(thr, "initCause", "(Ljava/lang/Throwable;)Ljava/lang/Throwable;", &Intrinsic{Sym: "jc_throwable_initCause", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Self: true})
	add(thr, "fillInStackTrace", "()Ljava/lang/Throwable;", &Intrinsic{Sym: "jc_throwable_fillInStackTrace", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: []string{"java/lang/StackTraceElement"}})
	add("java/lang/ExceptionInInitializerError", "getException", "()Ljava/lang/Throwable;", &Intrinsic{Sym: "jc_throwable_getCause", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/lang/ExceptionInInitializerError", "<init>", "()V", &Intrinsic{Sym: "jc_throwable_init", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Extra: []string{"i64 0"}})
	add("java/lang/ExceptionInInitializerError", "<init>", "(Ljava/lang/Throwable;)V", &Intrinsic{Sym: "jc_eie_init_cause", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
	add(thr, "printStackTrace", "()V", &Intrinsic{Sym: "jc_print_stack_trace", Ret: "void", Params: []string{"i64"}, Instance: true, Requires: []string{"java/lang/StackTraceElement"}})
	add(thr, "getStackTrace", "()[Ljava/lang/StackTraceElement;", &Intrinsic{Sym: "jc_throwable_getStackTrace", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: []string{"java/lang/StackTraceElement"}})
	add(thr, "addSuppressed", "(Ljava/lang/Throwable;)V", &Intrinsic{Sym: "jc_throwable_addSuppressed", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Requires: []string{"[Ljava/lang/Throwable;"}})
	add(thr, "getSuppressed", "()[Ljava/lang/Throwable;", &Intrinsic{Sym: "jc_throwable_getSuppressed", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: []string{"[Ljava/lang/Throwable;"}})
	add(thr, "toString", "()Ljava/lang/String;", &Intrinsic{Sym: "jc_throwable_to_string", Ret: "i64", Params: []string{"i64"}, Instance: true})
	ste := "java/lang/StackTraceElement"
	steNpe := []string{"java/lang/NullPointerException"}
	add(ste, "<init>", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;I)V", &Intrinsic{Sym: "jc_ste_init", Ret: "void", Params: []string{"i64", "i64", "i64", "i64", "i32"}, Instance: true, Requires: steNpe})
	add(ste, "<init>", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;I)V", &Intrinsic{Sym: "jc_ste_init7", Ret: "void", Params: []string{"i64", "i64", "i64", "i64", "i64", "i64", "i64", "i32"}, Instance: true, Requires: steNpe})
	add(ste, "getClassName", "()Ljava/lang/String;", &Intrinsic{Sym: "jc_ste_class", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add(ste, "getMethodName", "()Ljava/lang/String;", &Intrinsic{Sym: "jc_ste_method", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add(ste, "getFileName", "()Ljava/lang/String;", &Intrinsic{Sym: "jc_ste_file", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add(ste, "getLineNumber", "()I", &Intrinsic{Sym: "jc_ste_line", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add(ste, "getClassLoaderName", "()Ljava/lang/String;", &Intrinsic{Sym: "jc_ste_classLoaderName", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add(ste, "getModuleName", "()Ljava/lang/String;", &Intrinsic{Sym: "jc_ste_moduleName", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add(ste, "getModuleVersion", "()Ljava/lang/String;", &Intrinsic{Sym: "jc_ste_moduleVersion", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add(ste, "isNativeMethod", "()Z", &Intrinsic{Sym: "jc_ste_isNativeMethod", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add(ste, "equals", "(Ljava/lang/Object;)Z", &Intrinsic{Sym: "jc_ste_equals", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})
	add(ste, "hashCode", "()I", &Intrinsic{Sym: "jc_ste_hashCode", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add(ste, "toString", "()Ljava/lang/String;", &Intrinsic{Sym: "jc_ste_toString", Ret: "i64", Params: []string{"i64"}, Instance: true})

	// Class
	add("java/lang/Class", "getName", "()Ljava/lang/String;", &Intrinsic{Sym: "jc_class_getName", Ret: "i64", Params: []string{"ptr"}, Instance: true})
	add("java/lang/Class", "isHidden", "()Z", &Intrinsic{Sym: "jc_class_isHidden", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/lang/Class", "desiredAssertionStatus", "()Z", &Intrinsic{Sym: "jc_false", Ret: "i32", Instance: true})
	add("java/lang/Class", "isInstance", "(Ljava/lang/Object;)Z", &Intrinsic{Sym: "jc_class_isInstance", Ret: "i32", Params: []string{"ptr", "i64"}, Instance: true})
	add("java/lang/Class", "isAssignableFrom", "(Ljava/lang/Class;)Z", &Intrinsic{Sym: "jc_class_isAssignableFrom", Ret: "i32", Params: []string{"ptr", "ptr"}, Instance: true})
	// Reflection subset: Class.forName, Method/Constructor.invoke, Field get/set.
	reflReq := []string{"java/lang/reflect/Method", "java/lang/reflect/Field",
		"java/lang/reflect/Constructor", "java/lang/ReflectiveOperationException",
		"java/lang/ClassNotFoundException", "java/lang/NoSuchMethodException",
		"java/lang/NoSuchFieldException", "java/lang/IllegalAccessException",
		"java/lang/InstantiationException", "java/lang/reflect/InvocationTargetException",
		"[Ljava/lang/Class;", "java/lang/Boolean", "java/lang/Byte",
		"java/lang/Character", "java/lang/Short", "java/lang/Integer",
		"java/lang/Long", "java/lang/Float", "java/lang/Double",
		"java/lang/reflect/Parameter", "java/lang/reflect/RecordComponent",
		"[Ljava/lang/reflect/Parameter;", "[Ljava/lang/reflect/RecordComponent;",
		"[Ljava/lang/annotation/Annotation;", "[[Ljava/lang/annotation/Annotation;"}
	rf := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret,
			Params: append([]string{"i64"}, params...), Instance: true, Requires: reflReq})
	}
	rfCaller := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret,
			Params: append([]string{"i64"}, params...), Instance: true, Requires: reflReq, CallerArg: true})
	}
	add("java/lang/Class", "forName", "(Ljava/lang/String;)Ljava/lang/Class;", &Intrinsic{Sym: "jc_reflect_forName", Ret: "i64", Params: []string{"i64"}, Requires: reflReq})
	add("java/lang/Class", "forName", "(Ljava/lang/String;ZLjava/lang/ClassLoader;)Ljava/lang/Class;", &Intrinsic{Sym: "jc_reflect_forName_init", Ret: "i64", Params: []string{"i64", "i32", "i64"}, Requires: reflReq})
	rf("java/lang/Class", "getMethod", "(Ljava/lang/String;[Ljava/lang/Class;)Ljava/lang/reflect/Method;", "jc_reflect_getMethod", "i64", "i64", "i64")
	rf("java/lang/Class", "getDeclaredMethod", "(Ljava/lang/String;[Ljava/lang/Class;)Ljava/lang/reflect/Method;", "jc_reflect_getDeclaredMethod", "i64", "i64", "i64")
	rf("java/lang/Class", "getDeclaredMethods", "()[Ljava/lang/reflect/Method;", "jc_reflect_getDeclaredMethods", "i64")
	rf("java/lang/Class", "getMethods", "()[Ljava/lang/reflect/Method;", "jc_reflect_getDeclaredMethods", "i64")
	rf("java/lang/Class", "getDeclaredConstructor", "([Ljava/lang/Class;)Ljava/lang/reflect/Constructor;", "jc_reflect_getDeclaredConstructor", "i64", "i64")
	rf("java/lang/Class", "getConstructor", "([Ljava/lang/Class;)Ljava/lang/reflect/Constructor;", "jc_reflect_getDeclaredConstructor", "i64", "i64")
	rf("java/lang/Class", "getDeclaredFields", "()[Ljava/lang/reflect/Field;", "jc_reflect_getDeclaredFields", "i64")
	rf("java/lang/Class", "getFields", "()[Ljava/lang/reflect/Field;", "jc_reflect_getDeclaredFields", "i64")
	rf("java/lang/Class", "getDeclaredField", "(Ljava/lang/String;)Ljava/lang/reflect/Field;", "jc_reflect_getDeclaredField", "i64", "i64")
	rf("java/lang/Class", "getField", "(Ljava/lang/String;)Ljava/lang/reflect/Field;", "jc_reflect_getField", "i64", "i64")
	rfCaller("java/lang/Class", "newInstance", "()Ljava/lang/Object;", "jc_reflect_class_newInstance_caller", "i64")
	rf("java/lang/Class", "getSimpleName", "()Ljava/lang/String;", "jc_class_getSimpleName", "i64")
	// Inner/enclosing and nestmate metadata.
	rf("java/lang/Class", "getEnclosingClass", "()Ljava/lang/Class;", "jc_class_getEnclosingClass", "i64")
	rf("java/lang/Class", "getDeclaredClasses", "()[Ljava/lang/Class;", "jc_class_getDeclaredClasses", "i64")
	rf("java/lang/Class", "getClasses", "()[Ljava/lang/Class;", "jc_class_getClasses", "i64")
	rf("java/lang/Class", "getDeclaringClass", "()Ljava/lang/Class;", "jc_class_getDeclaringClass", "i64")
	rf("java/lang/Class", "getNestHost", "()Ljava/lang/Class;", "jc_class_getNestHost", "i64")
	rf("java/lang/Class", "getNestMembers", "()[Ljava/lang/Class;", "jc_class_getNestMembers", "i64")
	rf("java/lang/Class", "isNestmateOf", "(Ljava/lang/Class;)Z", "jc_class_isNestmateOf", "i32", "i64")
	rf("java/lang/Class", "isMemberClass", "()Z", "jc_class_isMemberClass", "i32")
	rf("java/lang/Class", "isLocalClass", "()Z", "jc_class_isLocalClass", "i32")
	rf("java/lang/Class", "isAnonymousClass", "()Z", "jc_class_isAnonymousClass", "i32")
	rf("java/lang/Class", "getModifiers", "()I", "jc_class_getModifiers", "i32")
	rf("java/lang/Class", "isSynthetic", "()Z", "jc_class_isSynthetic", "i32")
	rf("java/lang/Class", "isInterface", "()Z", "jc_class_isInterface", "i32")
	rf("java/lang/Class", "isEnum", "()Z", "jc_class_isEnum", "i32")
	rf("java/lang/Class", "getEnumConstants", "()[Ljava/lang/Object;", "jc_class_getEnumConstants", "i64")
	rf("java/lang/Class", "getSigners", "()[Ljava/lang/Object;", "jc_class_getSigners", "i64")
	rf("java/lang/Class", "isAnnotation", "()Z", "jc_class_isAnnotation", "i32")
	rf("java/lang/Class", "getEnclosingMethod", "()Ljava/lang/reflect/Method;", "jc_reflect_getEnclosingMethod", "i64")
	rf("java/lang/Class", "getEnclosingConstructor", "()Ljava/lang/reflect/Constructor;", "jc_reflect_getEnclosingConstructor", "i64")
	// Members share Executable/AccessibleObject behaviour through their superclasses.
	rf("java/lang/reflect/Member", "getName", "()Ljava/lang/String;", "jc_reflect_member_name", "i64")
	rf("java/lang/reflect/Member", "getModifiers", "()I", "jc_reflect_member_modifiers", "i32")
	rf("java/lang/reflect/Member", "isSynthetic", "()Z", "jc_reflect_member_isSynthetic", "i32")
	rf("java/lang/reflect/Member", "getDeclaringClass", "()Ljava/lang/Class;", "jc_member_class", "i64")
	rf("java/lang/reflect/Executable", "getName", "()Ljava/lang/String;", "jc_reflect_member_name", "i64")
	rf("java/lang/reflect/Executable", "getModifiers", "()I", "jc_reflect_member_modifiers", "i32")
	rf("java/lang/reflect/Executable", "getParameterTypes", "()[Ljava/lang/Class;", "jc_reflect_member_params", "i64")
	rf("java/lang/reflect/Executable", "getParameterCount", "()I", "jc_reflect_member_param_count", "i32")
	rf("java/lang/reflect/Executable", "getParameters", "()[Ljava/lang/reflect/Parameter;", "jc_reflect_member_getParameters", "i64")
	rf("java/lang/reflect/Executable", "getParameterAnnotations", "()[[Ljava/lang/annotation/Annotation;", "jc_reflect_member_getParameterAnnotations", "i64")
	rf("java/lang/reflect/Executable", "isSynthetic", "()Z", "jc_reflect_member_isSynthetic", "i32")
	rf("java/lang/reflect/Executable", "isVarArgs", "()Z", "jc_reflect_member_isVarArgs", "i32")
	rf("java/lang/reflect/AccessibleObject", "setAccessible", "(Z)V", "jc_reflect_setAccessible", "void", "i32")
	rf("java/lang/reflect/AccessibleObject", "isAccessible", "()Z", "jc_reflect_isAccessible", "i32")
	rf("java/lang/reflect/AccessibleObject", "trySetAccessible", "()Z", "jc_reflect_trySetAccessible", "i32")
	rf("java/lang/reflect/Method", "getName", "()Ljava/lang/String;", "jc_reflect_member_name", "i64")
	rf("java/lang/reflect/Method", "getModifiers", "()I", "jc_reflect_member_modifiers", "i32")
	rfCaller("java/lang/reflect/Method", "invoke", "(Ljava/lang/Object;[Ljava/lang/Object;)Ljava/lang/Object;", "jc_reflect_method_invoke_caller", "i64", "i64", "i64")
	rf("java/lang/reflect/Method", "getReturnType", "()Ljava/lang/Class;", "jc_reflect_member_type", "i64")
	for _, owner := range []string{"java/lang/reflect/Method", "java/lang/reflect/Constructor", "java/lang/reflect/Executable"} {
		rf(owner, "getExceptionTypes", "()[Ljava/lang/Class;", "jc_member_getExceptionTypes", "i64")
	}
	rf("java/lang/reflect/Method", "getParameterTypes", "()[Ljava/lang/Class;", "jc_reflect_member_params", "i64")
	rf("java/lang/reflect/Method", "getParameterCount", "()I", "jc_reflect_member_param_count", "i32")
	rf("java/lang/reflect/Method", "isBridge", "()Z", "jc_reflect_member_isBridge", "i32")
	rf("java/lang/reflect/Method", "isSynthetic", "()Z", "jc_reflect_member_isSynthetic", "i32")
	rf("java/lang/reflect/Method", "isDefault", "()Z", "jc_reflect_member_isDefault", "i32")
	rf("java/lang/reflect/Method", "isVarArgs", "()Z", "jc_reflect_member_isVarArgs", "i32")
	rf("java/lang/reflect/Method", "setAccessible", "(Z)V", "jc_reflect_setAccessible", "void", "i32")
	rf("java/lang/reflect/Constructor", "getName", "()Ljava/lang/String;", "jc_reflect_member_name", "i64")
	rf("java/lang/reflect/Constructor", "getModifiers", "()I", "jc_reflect_member_modifiers", "i32")
	rfCaller("java/lang/reflect/Constructor", "newInstance", "([Ljava/lang/Object;)Ljava/lang/Object;", "jc_reflect_constructor_newInstance_caller", "i64", "i64")
	rf("java/lang/reflect/Constructor", "getParameterTypes", "()[Ljava/lang/Class;", "jc_reflect_member_params", "i64")
	rf("java/lang/reflect/Constructor", "getParameterCount", "()I", "jc_reflect_member_param_count", "i32")
	rf("java/lang/reflect/Constructor", "isSynthetic", "()Z", "jc_reflect_member_isSynthetic", "i32")
	rf("java/lang/reflect/Constructor", "isVarArgs", "()Z", "jc_reflect_member_isVarArgs", "i32")
	rf("java/lang/reflect/Constructor", "setAccessible", "(Z)V", "jc_reflect_setAccessible", "void", "i32")
	rf("java/lang/reflect/Field", "getName", "()Ljava/lang/String;", "jc_reflect_member_name", "i64")
	rf("java/lang/reflect/Field", "getModifiers", "()I", "jc_reflect_member_modifiers", "i32")
	rf("java/lang/reflect/Field", "getType", "()Ljava/lang/Class;", "jc_reflect_member_type", "i64")
	rf("java/lang/reflect/Field", "isSynthetic", "()Z", "jc_reflect_member_isSynthetic", "i32")
	rf("java/lang/reflect/Field", "isEnumConstant", "()Z", "jc_reflect_member_isEnumConstant", "i32")
	rfCaller("java/lang/reflect/Field", "get", "(Ljava/lang/Object;)Ljava/lang/Object;", "jc_reflect_field_get_caller", "i64", "i64")
	rfCaller("java/lang/reflect/Field", "getInt", "(Ljava/lang/Object;)I", "jc_reflect_field_int_caller", "i32", "i64")
	rfCaller("java/lang/reflect/Field", "getLong", "(Ljava/lang/Object;)J", "jc_reflect_field_long_caller", "i64", "i64")
	rfCaller("java/lang/reflect/Field", "getBoolean", "(Ljava/lang/Object;)Z", "jc_reflect_field_bool_caller", "i32", "i64")
	rfCaller("java/lang/reflect/Field", "set", "(Ljava/lang/Object;Ljava/lang/Object;)V", "jc_reflect_field_set_caller", "void", "i64", "i64")
	rfCaller("java/lang/reflect/Field", "setInt", "(Ljava/lang/Object;I)V", "jc_reflect_field_set_int_caller", "void", "i64", "i32")
	rfCaller("java/lang/reflect/Field", "setLong", "(Ljava/lang/Object;J)V", "jc_reflect_field_set_long_caller", "void", "i64", "i64")
	rfCaller("java/lang/reflect/Field", "setBoolean", "(Ljava/lang/Object;Z)V", "jc_reflect_field_set_bool_caller", "void", "i64", "i32")
	rf("java/lang/reflect/Field", "setAccessible", "(Z)V", "jc_reflect_setAccessible", "void", "i32")
	pkg := func(name, desc, sym, ret string, params ...string) {
		add("java/lang/Package", name, desc, &Intrinsic{Sym: sym, Ret: ret,
			Params: append([]string{"i64"}, params...), Instance: true})
	}
	pkg("getName", "()Ljava/lang/String;", "jc_package_getName", "i64")
	pkg("getSpecificationTitle", "()Ljava/lang/String;", "jc_package_getSpecificationTitle", "i64")
	pkg("getSpecificationVersion", "()Ljava/lang/String;", "jc_package_getSpecificationVersion", "i64")
	pkg("getSpecificationVendor", "()Ljava/lang/String;", "jc_package_getSpecificationVendor", "i64")
	pkg("getImplementationTitle", "()Ljava/lang/String;", "jc_package_getImplementationTitle", "i64")
	pkg("getImplementationVersion", "()Ljava/lang/String;", "jc_package_getImplementationVersion", "i64")
	pkg("getImplementationVendor", "()Ljava/lang/String;", "jc_package_getImplementationVendor", "i64")
	pkg("isSealed", "()Z", "jc_package_isSealed", "i32")
	pkg("isSealed", "(Ljava/net/URL;)Z", "jc_package_isSealed_url", "i32", "i64")
	pkg("hashCode", "()I", "jc_package_hashCode", "i32")
	pkg("equals", "(Ljava/lang/Object;)Z", "jc_package_equals", "i32", "i64")
	pkg("toString", "()Ljava/lang/String;", "jc_package_toString", "i64")
	add("java/lang/Class", "getPackage", "()Ljava/lang/Package;", &Intrinsic{Sym: "jc_class_getPackage", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: []string{"java/lang/Package"}})
	add("java/lang/Class", "getSigners", "()[Ljava/lang/Object;", &Intrinsic{Sym: "jc_class_signers", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/lang/Class", "getProtectionDomain", "()Ljava/security/ProtectionDomain;", &Intrinsic{Sym: "jc_class_getProtectionDomain", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: []string{"java/security/ProtectionDomain", "java/security/CodeSource"}})
	signCS := func(name, desc, sym, ret string, params ...string) {
		add("java/security/CodeSource", name, desc, &Intrinsic{Sym: sym, Ret: ret,
			Params: append([]string{"i64"}, params...), Instance: true})
	}
	signCS("getLocation", "()Ljava/net/URL;", "jc_codesource_getLocation", "i64")
	signCS("getCertificates", "()[Ljava/security/cert/Certificate;", "jc_codesource_getCertificates", "i64")
	signCS("implies", "(Ljava/security/Permission;)Z", "jc_pd_implies", "i32", "i64")
	signCS("toString", "()Ljava/lang/String;", "jc_codesource_toString", "i64")
	signCS("equals", "(Ljava/lang/Object;)Z", "jc_codesource_equals", "i32", "i64")
	signPD := func(name, desc, sym, ret string, params ...string) {
		add("java/security/ProtectionDomain", name, desc, &Intrinsic{Sym: sym, Ret: ret,
			Params: append([]string{"i64"}, params...), Instance: true})
	}
	signPD("getCodeSource", "()Ljava/security/CodeSource;", "jc_pd_getCodeSource", "i64")
	signPD("implies", "(Ljava/security/Permission;)Z", "jc_pd_implies", "i32", "i64")
	signPD("toString", "()Ljava/lang/String;", "jc_pd_toString", "i64")
	signCert := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret,
			Params: append([]string{"i64"}, params...), Instance: true})
	}
	for _, owner := range []string{"java/security/cert/Certificate", "java/security/cert/X509Certificate"} {
		signCert(owner, "getType", "()Ljava/lang/String;", "jc_sign_cert_getType", "i64")
		signCert(owner, "getEncoded", "()[B", "jc_sign_cert_getEncoded", "i64")
		signCert(owner, "getSubjectDN", "()Ljava/security/Principal;", "jc_sign_cert_getSubjectDN", "i64")
		signCert(owner, "getIssuerDN", "()Ljava/security/Principal;", "jc_sign_cert_getIssuerDN", "i64")
		signCert(owner, "getSubjectX500Principal", "()Ljavax/security/auth/x500/X500Principal;", "jc_sign_cert_getSubject", "i64")
		signCert(owner, "getIssuerX500Principal", "()Ljavax/security/auth/x500/X500Principal;", "jc_sign_cert_getIssuer", "i64")
		signCert(owner, "toString", "()Ljava/lang/String;", "jc_sign_cert_toString", "i64")
		signCert(owner, "equals", "(Ljava/lang/Object;)Z", "jc_sign_cert_equals", "i32", "i64")
		signCert(owner, "hashCode", "()I", "jc_sign_cert_hashCode", "i32")
	}
	signCert("javax/security/auth/x500/X500Principal", "getName", "()Ljava/lang/String;", "jc_x500_getName", "i64")
	signCert("javax/security/auth/x500/X500Principal", "toString", "()Ljava/lang/String;", "jc_x500_toString", "i64")
	signCert("javax/security/auth/x500/X500Principal", "equals", "(Ljava/lang/Object;)Z", "jc_x500_equals", "i32", "i64")
	signCert("javax/security/auth/x500/X500Principal", "hashCode", "()I", "jc_x500_hashCode", "i32")
	add("java/security/Principal", "getName", "()Ljava/lang/String;", &Intrinsic{Sym: "jc_sign_principal_getName", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/lang/Class", "getPackageName", "()Ljava/lang/String;", &Intrinsic{Sym: "jc_class_getPackageName", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/lang/Class", "getComponentType", "()Ljava/lang/Class;", &Intrinsic{Sym: "jc_class_getComponentType", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/lang/Class", "getInterfaces", "()[Ljava/lang/Class;", &Intrinsic{Sym: "jc_class_getInterfaces", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: []string{"[Ljava/lang/Class;", "java/lang/Cloneable", "java/io/Serializable"}})
	add("java/lang/Class", "getSuperclass", "()Ljava/lang/Class;", &Intrinsic{Sym: "jc_class_getSuperclass", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/lang/Class", "isSealed", "()Z", &Intrinsic{Sym: "jc_class_isSealed", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/lang/Class", "getPermittedSubclasses", "()[Ljava/lang/Class;", &Intrinsic{Sym: "jc_class_getPermittedSubclasses", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: []string{"[Ljava/lang/Class;"}})
	add("java/lang/Class", "isArray", "()Z", &Intrinsic{Sym: "jc_class_isArray", Ret: "i32", Params: []string{"ptr"}, Instance: true})
	add("java/lang/Class", "isPrimitive", "()Z", &Intrinsic{Sym: "jc_class_isPrimitive", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/lang/Class", "getComponentType", "()Ljava/lang/Class;", &Intrinsic{Sym: "jc_class_getComponentType", Ret: "i64", Params: []string{"i64"}, Instance: true})
	arrayReq := []string{"java/lang/reflect/Array", "java/lang/Object", "java/lang/Integer",
		"java/lang/Long", "java/lang/Short", "java/lang/Byte", "java/lang/Character",
		"java/lang/Boolean", "java/lang/Float", "java/lang/Double", "[Ljava/lang/Object;"}
	add("java/lang/reflect/Array", "newInstance", "(Ljava/lang/Class;I)Ljava/lang/Object;",
		&Intrinsic{Sym: "jc_array_newInstance", Ret: "i64", Params: []string{"i64", "i32"}, Requires: arrayReq})
	add("java/lang/reflect/Array", "getLength", "(Ljava/lang/Object;)I",
		&Intrinsic{Sym: "jc_arraylength", Ret: "i32", Params: []string{"i64"}, Requires: arrayReq})
	add("java/lang/reflect/Array", "get", "(Ljava/lang/Object;I)Ljava/lang/Object;",
		&Intrinsic{Sym: "jc_array_get", Ret: "i64", Params: []string{"i64", "i32"}, Requires: arrayReq})
	add("java/lang/reflect/Array", "set", "(Ljava/lang/Object;ILjava/lang/Object;)V",
		&Intrinsic{Sym: "jc_array_set", Ret: "void", Params: []string{"i64", "i32", "i64"}, Requires: arrayReq})

	// java.lang.reflect.Array (enough for libraries that inspect array lengths)
	add("java/lang/reflect/Array", "getLength", "(Ljava/lang/Object;)I", &Intrinsic{Sym: "jc_arraylength", Ret: "i32", Params: []string{"i64"}})
	add("java/lang/reflect/Array", "get", "(Ljava/lang/Object;I)Ljava/lang/Object;", &Intrinsic{Sym: "jc_reflect_array_get", Ret: "i64", Params: []string{"i64", "i32"}})
	rf("java/lang/Class", "getConstructors", "()[Ljava/lang/reflect/Constructor;", "jc_reflect_getConstructors", "i64")
	rf("java/lang/Class", "getDeclaredConstructors", "()[Ljava/lang/reflect/Constructor;", "jc_reflect_getDeclaredConstructors", "i64")
	add("java/lang/Class", "getClassLoader", "()Ljava/lang/ClassLoader;", &Intrinsic{Sym: "jc_class_get_classloader", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: []string{"java/lang/ClassLoader"}})
	add("java/lang/reflect/Modifier", "isStatic", "(I)Z", &Intrinsic{Sym: "jc_modifier_isStatic", Ret: "i32", Params: []string{"i32"}})
	add("java/lang/reflect/Modifier", "isPublic", "(I)Z", &Intrinsic{Sym: "jc_modifier_isPublic", Ret: "i32", Params: []string{"i32"}})
	add("java/lang/reflect/Modifier", "isTransient", "(I)Z", &Intrinsic{Sym: "jc_modifier_isTransient", Ret: "i32", Params: []string{"i32"}})
	add("java/lang/reflect/Modifier", "isPrivate", "(I)Z", &Intrinsic{Sym: "jc_modifier_isPrivate", Ret: "i32", Params: []string{"i32"}})
	add("java/lang/reflect/Modifier", "isProtected", "(I)Z", &Intrinsic{Sym: "jc_modifier_isProtected", Ret: "i32", Params: []string{"i32"}})
	add("java/lang/reflect/Modifier", "isFinal", "(I)Z", &Intrinsic{Sym: "jc_modifier_isFinal", Ret: "i32", Params: []string{"i32"}})
	add("java/lang/reflect/Modifier", "isSynchronized", "(I)Z", &Intrinsic{Sym: "jc_modifier_isSynchronized", Ret: "i32", Params: []string{"i32"}})
	add("java/lang/reflect/Modifier", "isVolatile", "(I)Z", &Intrinsic{Sym: "jc_modifier_isVolatile", Ret: "i32", Params: []string{"i32"}})
	add("java/lang/reflect/Modifier", "isNative", "(I)Z", &Intrinsic{Sym: "jc_modifier_isNative", Ret: "i32", Params: []string{"i32"}})
	add("java/lang/reflect/Modifier", "isInterface", "(I)Z", &Intrinsic{Sym: "jc_modifier_isInterface", Ret: "i32", Params: []string{"i32"}})
	add("java/lang/reflect/Modifier", "isAbstract", "(I)Z", &Intrinsic{Sym: "jc_modifier_isAbstract", Ret: "i32", Params: []string{"i32"}})
	add("java/lang/reflect/Modifier", "toString", "(I)Ljava/lang/String;", &Intrinsic{Sym: "jc_modifier_toString", Ret: "i64", Params: []string{"i32"}})
	add("java/lang/reflect/AccessibleObject", "setAccessible", "(Z)V", &Intrinsic{Sym: "jc_reflect_setAccessible", Ret: "void", Params: []string{"i64", "i32"}, Instance: true})
	add("java/lang/reflect/AccessibleObject", "setAccessible", "([Ljava/lang/reflect/AccessibleObject;Z)V", &Intrinsic{Sym: "jc_reflect_setAccessible_array", Ret: "void", Params: []string{"i64", "i32"}, Requires: reflReq})
	// Runtime annotations (Class, Method, Constructor and Field).
	annoReq := []string{"java/lang/annotation/Annotation", "[Ljava/lang/annotation/Annotation;",
		"java/lang/reflect/Method", "java/lang/reflect/Field", "java/lang/reflect/Constructor"}
	ann := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret, Params: params, Instance: true, Requires: annoReq})
	}
	ann("java/lang/Class", "getAnnotation", "(Ljava/lang/Class;)Ljava/lang/annotation/Annotation;", "jc_class_getAnnotation", "i64", "i64", "i64")
	ann("java/lang/Class", "getDeclaredAnnotation", "(Ljava/lang/Class;)Ljava/lang/annotation/Annotation;", "jc_class_getDeclaredAnnotation", "i64", "i64", "i64")
	ann("java/lang/Class", "isAnnotationPresent", "(Ljava/lang/Class;)Z", "jc_class_isAnnotationPresent", "i32", "i64", "i64")
	ann("java/lang/Class", "getAnnotations", "()[Ljava/lang/annotation/Annotation;", "jc_class_getAnnotations", "i64", "i64")
	ann("java/lang/Class", "getDeclaredAnnotations", "()[Ljava/lang/annotation/Annotation;", "jc_class_getDeclaredAnnotations", "i64", "i64")
	ann("java/lang/Class", "getAnnotationsByType", "(Ljava/lang/Class;)[Ljava/lang/annotation/Annotation;", "jc_class_getAnnotationsByType", "i64", "i64", "i64")
	ann("java/lang/Class", "getDeclaredAnnotationsByType", "(Ljava/lang/Class;)[Ljava/lang/annotation/Annotation;", "jc_class_getDeclaredAnnotationsByType", "i64", "i64", "i64")
	for _, owner := range []string{"java/lang/reflect/Method", "java/lang/reflect/Constructor", "java/lang/reflect/Field"} {
		ann(owner, "getDeclaringClass", "()Ljava/lang/Class;", "jc_member_class", "i64", "i64")
		ann(owner, "getAnnotation", "(Ljava/lang/Class;)Ljava/lang/annotation/Annotation;", "jc_member_getAnnotation", "i64", "i64", "i64")
		ann(owner, "getDeclaredAnnotation", "(Ljava/lang/Class;)Ljava/lang/annotation/Annotation;", "jc_member_getDeclaredAnnotation", "i64", "i64", "i64")
		ann(owner, "isAnnotationPresent", "(Ljava/lang/Class;)Z", "jc_member_isAnnotationPresent", "i32", "i64", "i64")
		ann(owner, "getAnnotations", "()[Ljava/lang/annotation/Annotation;", "jc_member_getAnnotations", "i64", "i64")
		ann(owner, "getDeclaredAnnotations", "()[Ljava/lang/annotation/Annotation;", "jc_member_getAnnotations", "i64", "i64")
		ann(owner, "getAnnotationsByType", "(Ljava/lang/Class;)[Ljava/lang/annotation/Annotation;", "jc_member_getAnnotationsByType", "i64", "i64", "i64")
		ann(owner, "getDeclaredAnnotationsByType", "(Ljava/lang/Class;)[Ljava/lang/annotation/Annotation;", "jc_member_getDeclaredAnnotationsByType", "i64", "i64", "i64")
	}
	// TYPE_USE annotations and AnnotatedType reflection.
	typeReq := append(append([]string{}, annoReq...),
		"java/lang/reflect/AnnotatedElement", "java/lang/reflect/AnnotatedType",
		"java/lang/reflect/AnnotatedArrayType", "java/lang/reflect/AnnotatedParameterizedType",
		"java/lang/reflect/AnnotatedTypeVariable", "java/lang/reflect/AnnotatedWildcardType",
		"java/lang/reflect/Type", "java/lang/reflect/ParameterizedType",
		"java/lang/reflect/GenericArrayType", "java/lang/reflect/WildcardType",
		"java/lang/reflect/TypeVariable", "java/lang/reflect/Executable",
		"java/lang/reflect/GenericDeclaration",
		"[Ljava/lang/reflect/AnnotatedType;", "[Ljava/lang/reflect/Type;",
		"java/lang/Cloneable", "java/io/Serializable",
		"[Ljava/lang/reflect/TypeVariable;",
		"jc/AnnotatedTypeImpl", "jc/AnnotatedArrayTypeImpl", "jc/AnnotatedParameterizedTypeImpl",
		"jc/AnnotatedTypeVariableImpl", "jc/AnnotatedWildcardTypeImpl",
		"jc/ParameterizedTypeImpl", "jc/GenericArrayTypeImpl",
		"jc/WildcardTypeImpl", "jc/TypeVariableImpl",
		"int", "long", "short", "byte", "char", "boolean", "float", "double", "void",
		"java/lang/reflect/Parameter", "java/lang/reflect/RecordComponent",
		"[Ljava/lang/reflect/Parameter;", "[Ljava/lang/reflect/RecordComponent;",
		"[[Ljava/lang/annotation/Annotation;")
	annType := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret, Params: params, Instance: true, Requires: typeReq})
	}
	annType("java/lang/Class", "getTypeName", "()Ljava/lang/String;", "jc_type_getTypeName", "i64", "i64")
	annType("java/lang/Class", "getAnnotatedSuperclass", "()Ljava/lang/reflect/AnnotatedType;", "jc_class_getAnnotatedSuperclass", "i64", "i64")
	annType("java/lang/Class", "getAnnotatedInterfaces", "()[Ljava/lang/reflect/AnnotatedType;", "jc_class_getAnnotatedInterfaces", "i64", "i64")
	for _, owner := range []string{"java/lang/reflect/Field"} {
		annType(owner, "getAnnotatedType", "()Ljava/lang/reflect/AnnotatedType;", "jc_member_getAnnotatedType", "i64", "i64")
	}
	for _, owner := range []string{"java/lang/reflect/Method", "java/lang/reflect/Constructor", "java/lang/reflect/Executable"} {
		annType(owner, "getAnnotatedReturnType", "()Ljava/lang/reflect/AnnotatedType;", "jc_member_getAnnotatedReturnType", "i64", "i64")
		annType(owner, "getAnnotatedParameterTypes", "()[Ljava/lang/reflect/AnnotatedType;", "jc_member_getAnnotatedParameterTypes", "i64", "i64")
		annType(owner, "getAnnotatedReceiverType", "()Ljava/lang/reflect/AnnotatedType;", "jc_member_getAnnotatedReceiverType", "i64", "i64")
		annType(owner, "getAnnotatedExceptionTypes", "()[Ljava/lang/reflect/AnnotatedType;", "jc_member_getAnnotatedExceptionTypes", "i64", "i64")
	}
	atOwners := []string{"java/lang/reflect/AnnotatedType",
		"java/lang/reflect/AnnotatedArrayType", "java/lang/reflect/AnnotatedParameterizedType",
		"java/lang/reflect/AnnotatedTypeVariable", "java/lang/reflect/AnnotatedWildcardType"}
	for _, owner := range atOwners {
		annType(owner, "getAnnotation", "(Ljava/lang/Class;)Ljava/lang/annotation/Annotation;", "jc_annotated_type_getAnnotation", "i64", "i64", "i64")
		annType(owner, "getDeclaredAnnotation", "(Ljava/lang/Class;)Ljava/lang/annotation/Annotation;", "jc_annotated_type_getDeclaredAnnotation", "i64", "i64", "i64")
		annType(owner, "isAnnotationPresent", "(Ljava/lang/Class;)Z", "jc_annotated_type_isAnnotationPresent", "i32", "i64", "i64")
		annType(owner, "getAnnotations", "()[Ljava/lang/annotation/Annotation;", "jc_annotated_type_getAnnotations", "i64", "i64")
		annType(owner, "getDeclaredAnnotations", "()[Ljava/lang/annotation/Annotation;", "jc_annotated_type_getAnnotations", "i64", "i64")
		annType(owner, "getAnnotationsByType", "(Ljava/lang/Class;)[Ljava/lang/annotation/Annotation;", "jc_annotated_type_getAnnotationsByType", "i64", "i64", "i64")
		annType(owner, "getDeclaredAnnotationsByType", "(Ljava/lang/Class;)[Ljava/lang/annotation/Annotation;", "jc_annotated_type_getDeclaredAnnotationsByType", "i64", "i64", "i64")
	}
	annType("java/lang/reflect/AnnotatedElement", "getAnnotation", "(Ljava/lang/Class;)Ljava/lang/annotation/Annotation;", "jc_element_getAnnotation", "i64", "i64", "i64")
	annType("java/lang/reflect/AnnotatedElement", "getDeclaredAnnotation", "(Ljava/lang/Class;)Ljava/lang/annotation/Annotation;", "jc_element_getDeclaredAnnotation", "i64", "i64", "i64")
	annType("java/lang/reflect/AnnotatedElement", "isAnnotationPresent", "(Ljava/lang/Class;)Z", "jc_element_isAnnotationPresent", "i32", "i64", "i64")
	annType("java/lang/reflect/AnnotatedElement", "getAnnotations", "()[Ljava/lang/annotation/Annotation;", "jc_element_getAnnotations", "i64", "i64")
	annType("java/lang/reflect/AnnotatedElement", "getDeclaredAnnotations", "()[Ljava/lang/annotation/Annotation;", "jc_element_getDeclaredAnnotations", "i64", "i64")
	annType("java/lang/reflect/AnnotatedElement", "getAnnotationsByType", "(Ljava/lang/Class;)[Ljava/lang/annotation/Annotation;", "jc_element_getAnnotationsByType", "i64", "i64", "i64")
	annType("java/lang/reflect/AnnotatedElement", "getDeclaredAnnotationsByType", "(Ljava/lang/Class;)[Ljava/lang/annotation/Annotation;", "jc_element_getDeclaredAnnotationsByType", "i64", "i64", "i64")
	for _, owner := range []string{"java/lang/reflect/AnnotatedType", "java/lang/reflect/AnnotatedArrayType",
		"java/lang/reflect/AnnotatedParameterizedType", "java/lang/reflect/AnnotatedTypeVariable",
		"java/lang/reflect/AnnotatedWildcardType"} {
		annType(owner, "getType", "()Ljava/lang/reflect/Type;", "jc_annotated_type_getType", "i64", "i64")
	}
	annType("java/lang/reflect/AnnotatedArrayType", "getAnnotatedGenericComponentType", "()Ljava/lang/reflect/AnnotatedType;", "jc_annotated_array_getComponent", "i64", "i64")
	annType("java/lang/reflect/AnnotatedParameterizedType", "getAnnotatedActualTypeArguments", "()[Ljava/lang/reflect/AnnotatedType;", "jc_annotated_param_getArgs", "i64", "i64")
	for _, owner := range []string{"java/lang/reflect/AnnotatedType", "java/lang/reflect/AnnotatedArrayType",
		"java/lang/reflect/AnnotatedTypeVariable", "java/lang/reflect/AnnotatedWildcardType"} {
		annType(owner, "getAnnotatedOwnerType", "()Ljava/lang/reflect/AnnotatedType;", "jc_annotated_type_getOwner", "i64", "i64")
	}
	annType("java/lang/reflect/AnnotatedParameterizedType", "getAnnotatedOwnerType", "()Ljava/lang/reflect/AnnotatedType;", "jc_annotated_param_getOwner", "i64", "i64")
	annType("java/lang/reflect/AnnotatedTypeVariable", "getAnnotatedBounds", "()[Ljava/lang/reflect/AnnotatedType;", "jc_annotated_typevar_getBounds", "i64", "i64")
	annType("java/lang/reflect/AnnotatedWildcardType", "getAnnotatedLowerBounds", "()[Ljava/lang/reflect/AnnotatedType;", "jc_annotated_wildcard_getLower", "i64", "i64")
	annType("java/lang/reflect/AnnotatedWildcardType", "getAnnotatedUpperBounds", "()[Ljava/lang/reflect/AnnotatedType;", "jc_annotated_wildcard_getUpper", "i64", "i64")
	for _, owner := range []string{"java/lang/reflect/Type", "java/lang/reflect/ParameterizedType", "java/lang/reflect/GenericArrayType", "java/lang/reflect/WildcardType", "java/lang/reflect/TypeVariable"} {
		annType(owner, "getTypeName", "()Ljava/lang/String;", "jc_type_getTypeName", "i64", "i64")
		annType(owner, "toString", "()Ljava/lang/String;", "jc_type_toString", "i64", "i64")
	}
	annType("java/lang/reflect/ParameterizedType", "getActualTypeArguments", "()[Ljava/lang/reflect/Type;", "jc_parameterized_getActualTypeArguments", "i64", "i64")
	annType("java/lang/reflect/ParameterizedType", "getRawType", "()Ljava/lang/reflect/Type;", "jc_parameterized_getRawType", "i64", "i64")
	annType("java/lang/reflect/ParameterizedType", "getOwnerType", "()Ljava/lang/reflect/Type;", "jc_parameterized_getOwnerType", "i64", "i64")
	annType("java/lang/reflect/GenericArrayType", "getGenericComponentType", "()Ljava/lang/reflect/Type;", "jc_generic_array_getComponentType", "i64", "i64")
	annType("java/lang/reflect/WildcardType", "getUpperBounds", "()[Ljava/lang/reflect/Type;", "jc_wildcard_getUpperBounds", "i64", "i64")
	annType("java/lang/reflect/WildcardType", "getLowerBounds", "()[Ljava/lang/reflect/Type;", "jc_wildcard_getLowerBounds", "i64", "i64")
	annType("java/lang/reflect/TypeVariable", "getName", "()Ljava/lang/String;", "jc_typevar_getName", "i64", "i64")
	annType("java/lang/reflect/TypeVariable", "getBounds", "()[Ljava/lang/reflect/Type;", "jc_typevar_getBounds", "i64", "i64")
	annType("java/lang/reflect/TypeVariable", "getGenericDeclaration", "()Ljava/lang/reflect/GenericDeclaration;", "jc_typevar_getGenericDeclaration", "i64", "i64")
	// Record components and records.
	annType("java/lang/Class", "isRecord", "()Z", "jc_reflect_class_isRecord", "i32", "i64")
	annType("java/lang/Class", "getRecordComponents", "()[Ljava/lang/reflect/RecordComponent;", "jc_reflect_class_getRecordComponents", "i64", "i64")
	annType("java/lang/reflect/RecordComponent", "getName", "()Ljava/lang/String;", "jc_reflect_record_component_getName", "i64", "i64")
	annType("java/lang/reflect/RecordComponent", "getType", "()Ljava/lang/Class;", "jc_reflect_record_component_getType", "i64", "i64")
	annType("java/lang/reflect/RecordComponent", "getGenericSignature", "()Ljava/lang/String;", "jc_reflect_record_component_getGenericSignature", "i64", "i64")
	annType("java/lang/reflect/RecordComponent", "getGenericType", "()Ljava/lang/reflect/Type;", "jc_reflect_record_component_getGenericType", "i64", "i64")
	annType("java/lang/reflect/RecordComponent", "getAnnotatedType", "()Ljava/lang/reflect/AnnotatedType;", "jc_reflect_record_component_getAnnotatedType", "i64", "i64")
	annType("java/lang/reflect/RecordComponent", "getAccessor", "()Ljava/lang/reflect/Method;", "jc_reflect_record_component_getAccessor", "i64", "i64")
	annType("java/lang/reflect/RecordComponent", "getDeclaringRecord", "()Ljava/lang/Class;", "jc_reflect_record_component_getDeclaringRecord", "i64", "i64")
	annType("java/lang/reflect/RecordComponent", "toString", "()Ljava/lang/String;", "jc_reflect_record_component_toString", "i64", "i64")
	// Parameter metadata and names.
	annType("java/lang/reflect/Parameter", "getName", "()Ljava/lang/String;", "jc_reflect_parameter_getName", "i64", "i64")
	annType("java/lang/reflect/Parameter", "isNamePresent", "()Z", "jc_reflect_parameter_isNamePresent", "i32", "i64")
	annType("java/lang/reflect/Parameter", "getModifiers", "()I", "jc_reflect_parameter_getModifiers", "i32", "i64")
	annType("java/lang/reflect/Parameter", "isImplicit", "()Z", "jc_reflect_parameter_isImplicit", "i32", "i64")
	annType("java/lang/reflect/Parameter", "isSynthetic", "()Z", "jc_reflect_parameter_isSynthetic", "i32", "i64")
	annType("java/lang/reflect/Parameter", "isVarArgs", "()Z", "jc_reflect_parameter_isVarArgs", "i32", "i64")
	annType("java/lang/reflect/Parameter", "getDeclaringExecutable", "()Ljava/lang/reflect/Executable;", "jc_reflect_parameter_getDeclaringExecutable", "i64", "i64")
	annType("java/lang/reflect/Parameter", "getType", "()Ljava/lang/Class;", "jc_reflect_parameter_getType", "i64", "i64")
	annType("java/lang/reflect/Parameter", "getParameterizedType", "()Ljava/lang/reflect/Type;", "jc_reflect_parameter_getParameterizedType", "i64", "i64")
	annType("java/lang/reflect/Parameter", "getAnnotatedType", "()Ljava/lang/reflect/AnnotatedType;", "jc_reflect_parameter_getAnnotatedType", "i64", "i64")
	annType("java/lang/reflect/Parameter", "toString", "()Ljava/lang/String;", "jc_reflect_parameter_toString", "i64", "i64")
	annType("java/lang/reflect/Parameter", "equals", "(Ljava/lang/Object;)Z", "jc_reflect_parameter_equals", "i32", "i64", "i64")
	annType("java/lang/reflect/Parameter", "hashCode", "()I", "jc_reflect_parameter_hashCode", "i32", "i64")
	for _, owner := range []string{"java/lang/reflect/Parameter", "java/lang/reflect/RecordComponent"} {
		annType(owner, "getAnnotation", "(Ljava/lang/Class;)Ljava/lang/annotation/Annotation;", "jc_element_getAnnotation", "i64", "i64", "i64")
		annType(owner, "getDeclaredAnnotation", "(Ljava/lang/Class;)Ljava/lang/annotation/Annotation;", "jc_element_getDeclaredAnnotation", "i64", "i64", "i64")
		annType(owner, "isAnnotationPresent", "(Ljava/lang/Class;)Z", "jc_element_isAnnotationPresent", "i32", "i64", "i64")
		annType(owner, "getAnnotations", "()[Ljava/lang/annotation/Annotation;", "jc_element_getAnnotations", "i64", "i64")
		annType(owner, "getDeclaredAnnotations", "()[Ljava/lang/annotation/Annotation;", "jc_element_getDeclaredAnnotations", "i64", "i64")
		annType(owner, "getAnnotationsByType", "(Ljava/lang/Class;)[Ljava/lang/annotation/Annotation;", "jc_element_getAnnotationsByType", "i64", "i64", "i64")
		annType(owner, "getDeclaredAnnotationsByType", "(Ljava/lang/Class;)[Ljava/lang/annotation/Annotation;", "jc_element_getDeclaredAnnotationsByType", "i64", "i64", "i64")
	}
	annType("java/lang/reflect/TypeVariable", "getAnnotatedBounds", "()[Ljava/lang/reflect/AnnotatedType;", "jc_typevar_getAnnotatedBounds", "i64", "i64")
	for _, owner := range []string{"java/lang/reflect/Type", "java/lang/reflect/ParameterizedType", "java/lang/reflect/GenericArrayType", "java/lang/reflect/WildcardType", "java/lang/reflect/TypeVariable"} {
		annType(owner, "equals", "(Ljava/lang/Object;)Z", "jc_type_equals", "i32", "i64", "i64")
		annType(owner, "hashCode", "()I", "jc_type_hashCode", "i32", "i64")
	}
	// Standard generic reflection entry points backed by AnnotatedType type trees.
	annType("java/lang/Class", "getGenericSuperclass", "()Ljava/lang/reflect/Type;", "jc_class_getGenericSuperclass", "i64", "i64")
	annType("java/lang/Class", "getGenericInterfaces", "()[Ljava/lang/reflect/Type;", "jc_class_getGenericInterfaces", "i64", "i64")
	annType("java/lang/reflect/Field", "getGenericType", "()Ljava/lang/reflect/Type;", "jc_member_getGenericType", "i64", "i64")
	annType("java/lang/reflect/Method", "getGenericReturnType", "()Ljava/lang/reflect/Type;", "jc_member_getGenericReturnType", "i64", "i64")
	for _, owner := range []string{"java/lang/reflect/Method", "java/lang/reflect/Constructor", "java/lang/reflect/Executable"} {
		annType(owner, "getGenericParameterTypes", "()[Ljava/lang/reflect/Type;", "jc_member_getGenericParameterTypes", "i64", "i64")
		annType(owner, "getGenericExceptionTypes", "()[Ljava/lang/reflect/Type;", "jc_member_getGenericExceptionTypes", "i64", "i64")
		annType(owner, "getTypeParameters", "()[Ljava/lang/reflect/TypeVariable;", "jc_generic_getTypeParameters", "i64", "i64")
	}
	annType("java/lang/Class", "getTypeParameters", "()[Ljava/lang/reflect/TypeVariable;", "jc_generic_getTypeParameters", "i64", "i64")
	annType("java/lang/reflect/GenericDeclaration", "getTypeParameters", "()[Ljava/lang/reflect/TypeVariable;", "jc_generic_getTypeParameters", "i64", "i64")
	add("java/lang/reflect/Array", "set", "(Ljava/lang/Object;ILjava/lang/Object;)V", &Intrinsic{Sym: "jc_reflect_array_set", Ret: "void", Params: []string{"i64", "i32", "i64"}})
	add("java/lang/reflect/Array", "newInstance", "(Ljava/lang/Class;[I)Ljava/lang/Object;",
		&Intrinsic{Sym: "jc_array_newInstance_dims", Ret: "i64", Params: []string{"i64", "i64"}, Requires: append(append([]string{}, arrayReq...), "[I")})
	arrayPrim := []struct {
		name, suffix, desc, getSym, setSym, getRet string
		kind                                       int
	}{
		{"getBoolean", "Boolean", "Z", "jc_reflect_array_get_prim", "jc_reflect_array_set_prim", "i32", 0},
		{"getByte", "Byte", "B", "jc_reflect_array_get_prim", "jc_reflect_array_set_prim", "i32", 1},
		{"getChar", "Char", "C", "jc_reflect_array_get_prim", "jc_reflect_array_set_prim", "i32", 2},
		{"getShort", "Short", "S", "jc_reflect_array_get_prim", "jc_reflect_array_set_prim", "i32", 3},
		{"getInt", "Int", "I", "jc_reflect_array_get_prim", "jc_reflect_array_set_prim", "i32", 4},
		{"getLong", "Long", "J", "jc_reflect_array_get_prim", "jc_reflect_array_set_prim", "i64", 5},
		{"getFloat", "Float", "F", "jc_reflect_array_get_prim", "jc_reflect_array_set_prim", "i64", 6},
		{"getDouble", "Double", "D", "jc_reflect_array_get_prim", "jc_reflect_array_set_prim", "i64", 7},
	}
	for _, p := range arrayPrim {
		add("java/lang/reflect/Array", p.name, "(Ljava/lang/Object;I)"+p.desc,
			&Intrinsic{Sym: p.getSym, Ret: p.getRet, Params: []string{"i64", "i32", "i32"}, Extra: []string{fmt.Sprintf("i32 %d", p.kind)}, Requires: arrayReq})
		add("java/lang/reflect/Array", "set"+p.suffix, "(Ljava/lang/Object;I"+p.desc+")V",
			&Intrinsic{Sym: p.setSym, Ret: "void", Params: []string{"i64", "i32", "i64", "i32"}, Extra: []string{fmt.Sprintf("i32 %d", p.kind)}, Requires: arrayReq})
	}

	// java.util.regex engine in the runtime.
	splitReq := []string{"java/util/regex/Pattern", "java/util/regex/Matcher", "[Ljava/lang/String;"}
	add("java/util/regex/Pattern", "compile", "(Ljava/lang/String;)Ljava/util/regex/Pattern;", &Intrinsic{Sym: "jc_pattern_compile", Ret: "i64", Params: []string{"i64"}})
	add("java/util/regex/Pattern", "compile", "(Ljava/lang/String;I)Ljava/util/regex/Pattern;", &Intrinsic{Sym: "jc_pattern_compile_flags", Ret: "i64", Params: []string{"i64", "i32"}})
	add("java/util/regex/Pattern", "matches", "(Ljava/lang/String;Ljava/lang/CharSequence;)Z", &Intrinsic{Sym: "jc_pattern_matches", Ret: "i32", Params: []string{"i64", "i64"}})
	add("java/util/regex/Pattern", "quote", "(Ljava/lang/String;)Ljava/lang/String;", &Intrinsic{Sym: "jc_pattern_quote", Ret: "i64", Params: []string{"i64"}})
	add("java/util/regex/Pattern", "matcher", "(Ljava/lang/CharSequence;)Ljava/util/regex/Matcher;", &Intrinsic{Sym: "jc_pattern_matcher", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true})
	add("java/util/regex/Pattern", "pattern", "()Ljava/lang/String;", &Intrinsic{Sym: "jc_pattern_source", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/util/regex/Pattern", "split", "(Ljava/lang/CharSequence;)[Ljava/lang/String;", &Intrinsic{Sym: "jc_pattern_split", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: splitReq})
	add("java/util/regex/Pattern", "split", "(Ljava/lang/CharSequence;I)[Ljava/lang/String;", &Intrinsic{Sym: "jc_pattern_split_limit", Ret: "i64", Params: []string{"i64", "i64", "i32"}, Instance: true, Requires: splitReq})
	add("java/util/regex/Pattern", "flags", "()I", &Intrinsic{Sym: "jc_pattern_flags", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/util/regex/Pattern", "toString", "()Ljava/lang/String;", &Intrinsic{Sym: "jc_pattern_source", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/util/regex/Matcher", "quoteReplacement", "(Ljava/lang/String;)Ljava/lang/String;", &Intrinsic{Sym: "jc_quote_replacement", Ret: "i64", Params: []string{"i64"}})
	add("java/util/regex/Matcher", "matches", "()Z", &Intrinsic{Sym: "jc_matcher_matches", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/util/regex/Matcher", "lookingAt", "()Z", &Intrinsic{Sym: "jc_matcher_lookingAt", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/util/regex/Matcher", "find", "()Z", &Intrinsic{Sym: "jc_matcher_find", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/util/regex/Matcher", "find", "(I)Z", &Intrinsic{Sym: "jc_matcher_find_from", Ret: "i32", Params: []string{"i64", "i32"}, Instance: true})
	add("java/util/regex/Matcher", "region", "(II)Ljava/util/regex/Matcher;", &Intrinsic{Sym: "jc_matcher_region", Ret: "i64", Params: []string{"i64", "i32", "i32"}, Instance: true, Self: true})
	add("java/util/regex/Matcher", "regionStart", "()I", &Intrinsic{Sym: "jc_matcher_regionStart", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/util/regex/Matcher", "regionEnd", "()I", &Intrinsic{Sym: "jc_matcher_regionEnd", Ret: "i32", Params: []string{"i64"}, Instance: true})
	noMatchReq := []string{"java/lang/IllegalStateException"}
	add("java/util/regex/Matcher", "group", "()Ljava/lang/String;", &Intrinsic{Sym: "jc_matcher_group", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: noMatchReq})
	add("java/util/regex/Matcher", "group", "(I)Ljava/lang/String;", &Intrinsic{Sym: "jc_matcher_group_i", Ret: "i64", Params: []string{"i64", "i32"}, Instance: true, Requires: noMatchReq})
	add("java/util/regex/Matcher", "group", "(Ljava/lang/String;)Ljava/lang/String;", &Intrinsic{Sym: "jc_matcher_group_name", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: noMatchReq})
	add("java/util/regex/Matcher", "groupCount", "()I", &Intrinsic{Sym: "jc_matcher_groupCount", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/util/regex/Matcher", "start", "()I", &Intrinsic{Sym: "jc_matcher_start", Ret: "i32", Params: []string{"i64"}, Instance: true, Requires: noMatchReq})
	add("java/util/regex/Matcher", "start", "(I)I", &Intrinsic{Sym: "jc_matcher_start_i", Ret: "i32", Params: []string{"i64", "i32"}, Instance: true, Requires: noMatchReq})
	add("java/util/regex/Matcher", "start", "(Ljava/lang/String;)I", &Intrinsic{Sym: "jc_matcher_start_name", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true, Requires: noMatchReq})
	add("java/util/regex/Matcher", "end", "()I", &Intrinsic{Sym: "jc_matcher_end", Ret: "i32", Params: []string{"i64"}, Instance: true, Requires: noMatchReq})
	add("java/util/regex/Matcher", "end", "(I)I", &Intrinsic{Sym: "jc_matcher_end_i", Ret: "i32", Params: []string{"i64", "i32"}, Instance: true, Requires: noMatchReq})
	add("java/util/regex/Matcher", "end", "(Ljava/lang/String;)I", &Intrinsic{Sym: "jc_matcher_end_name", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true, Requires: noMatchReq})
	add("java/util/regex/Matcher", "pattern", "()Ljava/util/regex/Pattern;", &Intrinsic{Sym: "jc_matcher_pattern", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/util/regex/Matcher", "replaceAll", "(Ljava/lang/String;)Ljava/lang/String;", &Intrinsic{Sym: "jc_matcher_replaceAll", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true})
	add("java/util/regex/Matcher", "replaceFirst", "(Ljava/lang/String;)Ljava/lang/String;", &Intrinsic{Sym: "jc_matcher_replaceFirst", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true})
	add("java/util/regex/Matcher", "reset", "()Ljava/util/regex/Matcher;", &Intrinsic{Sym: "jc_matcher_reset", Ret: "void", Params: []string{"i64"}, Instance: true, Self: true})
	add("java/util/regex/Matcher", "reset", "(Ljava/lang/CharSequence;)Ljava/util/regex/Matcher;", &Intrinsic{Sym: "jc_matcher_reset_seq", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Self: true})
	add("java/lang/CharSequence", "length", "()I", &Intrinsic{Sym: "jc_str_length", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/lang/CharSequence", "charAt", "(I)C", &Intrinsic{Sym: "jc_str_charAt", Ret: "i32", Params: []string{"i64", "i32"}, Instance: true})

	// Records extend java.lang.Record; its constructor only marks identity.
	add("java/lang/Record", "<init>", "()V", &Intrinsic{Sym: "", Ret: "void", Params: []string{"i64"}, Instance: true})

	// java.lang.ref reference types and ReferenceQueue
	refm := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret, Params: params, Instance: true})
	}
	refm("java/lang/ref/Reference", "get", "()Ljava/lang/Object;", "jc_ref_get", "i64", "i64")
	refm("java/lang/ref/Reference", "clear", "()V", "jc_ref_clear", "void", "i64")
	refm("java/lang/ref/Reference", "isEnqueued", "()Z", "jc_ref_isEnqueued", "i32", "i64")
	refm("java/lang/ref/Reference", "enqueue", "()Z", "jc_ref_enqueue", "i32", "i64")
	add("java/lang/ref/Reference", "reachabilityFence", "(Ljava/lang/Object;)V", &Intrinsic{Sym: "jc_noop", Ret: "void", DropArgs: true})
	add("java/lang/ref/WeakReference", "<init>", "(Ljava/lang/Object;)V", &Intrinsic{Sym: "jc_ref_init_weak", Ret: "void", Params: []string{"i64", "i64", "i64"}, Instance: true, Extra: []string{"i64 0"}})
	add("java/lang/ref/WeakReference", "<init>", "(Ljava/lang/Object;Ljava/lang/ref/ReferenceQueue;)V", &Intrinsic{Sym: "jc_ref_init_weak", Ret: "void", Params: []string{"i64", "i64", "i64"}, Instance: true})
	add("java/lang/ref/SoftReference", "<init>", "(Ljava/lang/Object;)V", &Intrinsic{Sym: "jc_ref_init_soft", Ret: "void", Params: []string{"i64", "i64", "i64"}, Instance: true, Extra: []string{"i64 0"}})
	add("java/lang/ref/SoftReference", "<init>", "(Ljava/lang/Object;Ljava/lang/ref/ReferenceQueue;)V", &Intrinsic{Sym: "jc_ref_init_soft", Ret: "void", Params: []string{"i64", "i64", "i64"}, Instance: true})
	add("java/lang/ref/PhantomReference", "<init>", "(Ljava/lang/Object;Ljava/lang/ref/ReferenceQueue;)V", &Intrinsic{Sym: "jc_ref_init_phantom", Ret: "void", Params: []string{"i64", "i64", "i64"}, Instance: true})
	refm("java/lang/ref/ReferenceQueue", "<init>", "()V", "jc_refqueue_init", "void", "i64")
	refm("java/lang/ref/ReferenceQueue", "poll", "()Ljava/lang/ref/Reference;", "jc_refqueue_poll", "i64", "i64")
	refm("java/lang/ref/ReferenceQueue", "peek", "()Ljava/lang/ref/Reference;", "jc_refqueue_peek", "i64", "i64")
	refm("java/lang/ref/ReferenceQueue", "remove", "()Ljava/lang/ref/Reference;", "jc_refqueue_remove", "i64", "i64")
	refm("java/lang/ref/ReferenceQueue", "remove", "(J)Ljava/lang/ref/Reference;", "jc_refqueue_remove_timeout", "i64", "i64", "i64")
	add("java/lang/ref/Cleaner", "create", "()Ljava/lang/ref/Cleaner;",
		&Intrinsic{Sym: "jc_cleaner_create", Ret: "i64", Requires: []string{"java/lang/ref/Cleaner"}})
	add("java/lang/ref/Cleaner", "create", "(Ljava/util/concurrent/ThreadFactory;)Ljava/lang/ref/Cleaner;",
		&Intrinsic{Sym: "jc_cleaner_create_factory", Ret: "i64", Params: []string{"i64"}, Requires: []string{"java/lang/ref/Cleaner", "java/util/concurrent/ThreadFactory", "java/lang/Thread", "java/lang/Runnable", "jc/Task"}})
	refm("java/lang/ref/Cleaner", "register", "(Ljava/lang/Object;Ljava/lang/Runnable;)Ljava/lang/ref/Cleaner$Cleanable;",
		"jc_cleaner_register", "i64", "i64", "i64", "i64")
	refm("java/lang/ref/Cleaner$Cleanable", "clean", "()V", "jc_cleanable_clean", "void", "i64")

	// Object monitors
	add(obj, "wait", "()V", &Intrinsic{Sym: "jc_monitor_wait", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Extra: []string{"i64 -1"}, Requires: []string{"java/lang/IllegalMonitorStateException"}})
	add(obj, "wait", "(J)V", &Intrinsic{Sym: "jc_monitor_wait", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Requires: []string{"java/lang/IllegalMonitorStateException"}})
	add(obj, "wait", "(JI)V", &Intrinsic{Sym: "jc_monitor_wait2", Ret: "void", Params: []string{"i64", "i64", "i32"}, Instance: true, Requires: []string{"java/lang/IllegalMonitorStateException"}})
	add(obj, "notify", "()V", &Intrinsic{Sym: "jc_monitor_notify", Ret: "void", Params: []string{"i64", "i32"}, Instance: true, Extra: []string{"i32 0"}, Requires: []string{"java/lang/IllegalMonitorStateException"}})
	add(obj, "notifyAll", "()V", &Intrinsic{Sym: "jc_monitor_notify", Ret: "void", Params: []string{"i64", "i32"}, Instance: true, Extra: []string{"i32 1"}, Requires: []string{"java/lang/IllegalMonitorStateException"}})

	// java.lang.Thread
	thd := func(name, desc, sym, ret string, params ...string) {
		add("java/lang/Thread", name, desc, &Intrinsic{Sym: sym, Ret: ret,
			Params: append([]string{"i64"}, params...), Instance: true, Recv: true})
	}
	thdReq := []string{"java/lang/Thread", "java/lang/ThreadGroup", "java/lang/ClassLoader"}
	threadCtor := func(desc, sym string, params []string, extra ...string) {
		add("java/lang/Thread", "<init>", desc, &Intrinsic{Sym: sym, Ret: "void",
			Params: params, Instance: true, Extra: extra, Requires: thdReq})
	}
	threadCtor("()V", "jc_thread_init", []string{"i64"})
	threadCtor("(Ljava/lang/Runnable;)V", "jc_thread_init_r", []string{"i64", "i64"})
	threadCtor("(Ljava/lang/String;)V", "jc_thread_init_name", []string{"i64", "i64"})
	threadCtor("(Ljava/lang/Runnable;Ljava/lang/String;)V", "jc_thread_init_rn", []string{"i64", "i64", "i64"})
	threadCtor("(Ljava/lang/ThreadGroup;Ljava/lang/Runnable;Ljava/lang/String;)V", "jc_thread_init_ex", []string{"i64", "i64", "i64", "i64"})
	threadCtor("(Ljava/lang/ThreadGroup;Ljava/lang/Runnable;)V", "jc_thread_init_ex", []string{"i64", "i64", "i64", "i64"}, "i64 0")
	threadCtor("(Ljava/lang/ThreadGroup;Ljava/lang/String;)V", "jc_thread_init_group_name", []string{"i64", "i64", "i64"})
	threadCtor("(Ljava/lang/ThreadGroup;Ljava/lang/Runnable;Ljava/lang/String;J)V", "jc_thread_init_ex_stack", []string{"i64", "i64", "i64", "i64", "i64"})
	add("java/lang/Thread", "start", "()V", &Intrinsic{Sym: "jc_thread_start", Ret: "void", Params: []string{"i64"}, Instance: true, Requires: []string{"java/lang/Thread", "java/lang/Runnable", "java/lang/IllegalThreadStateException"}})
	add("java/lang/Thread", "run", "()V", &Intrinsic{Sym: "jc_noop", Ret: "void", Params: []string{"i64"}, Instance: true})
	add("java/lang/Thread", "currentThread", "()Ljava/lang/Thread;", &Intrinsic{Sym: "jc_thread_current", Ret: "i64", Requires: []string{"java/lang/Thread", "java/lang/ThreadGroup", "java/lang/ClassLoader"}})
	add("java/lang/Thread", "sleep", "(J)V", &Intrinsic{Sym: "jc_thread_sleep", Ret: "void", Params: []string{"i64"}, Requires: []string{"java/lang/InterruptedException"}})
	add("java/lang/Thread", "sleep", "(JI)V", &Intrinsic{Sym: "jc_thread_sleep2", Ret: "void", Params: []string{"i64", "i32"}, Requires: []string{"java/lang/InterruptedException"}})
	thd("join", "()V", "jc_thread_join", "void")
	thd("join", "(J)V", "jc_thread_join_ms", "void", "i64")
	thd("join", "(JI)V", "jc_thread_join_nanos", "void", "i64", "i32")
	thd("getName", "()Ljava/lang/String;", "jc_thread_getName", "i64")
	thd("toString", "()Ljava/lang/String;", "jc_thread_toString", "i64")
	thd("setName", "(Ljava/lang/String;)V", "jc_thread_setName", "void", "i64")
	thd("isAlive", "()Z", "jc_thread_isAlive", "i32")
	thd("interrupt", "()V", "jc_thread_interrupt", "void")
	thd("isInterrupted", "()Z", "jc_thread_isInterrupted", "i32")
	add("java/lang/Thread", "interrupted", "()Z", &Intrinsic{Sym: "jc_thread_interrupted_clear", Ret: "i32", Requires: []string{"java/lang/Thread"}})
	thd("getId", "()J", "jc_thread_id", "i64")
	thd("threadId", "()J", "jc_thread_id", "i64")
	add("java/lang/Thread", "yield", "()V", &Intrinsic{Sym: "jc_thread_yield", Ret: "void"})
	thd("setDaemon", "(Z)V", "jc_thread_setDaemon", "void", "i32")
	thd("isDaemon", "()Z", "jc_thread_isDaemon", "i32")
	thd("setPriority", "(I)V", "jc_thread_setPriority", "void", "i32")
	thd("getPriority", "()I", "jc_thread_priority", "i32")
	thd("getThreadGroup", "()Ljava/lang/ThreadGroup;", "jc_thread_getThreadGroup", "i64")
	thd("setContextClassLoader", "(Ljava/lang/ClassLoader;)V", "jc_thread_setContextClassLoader", "void", "i64")
	thd("getContextClassLoader", "()Ljava/lang/ClassLoader;", "jc_thread_getContextClassLoader", "i64")
	thd("setUncaughtExceptionHandler", "(Ljava/lang/Thread$UncaughtExceptionHandler;)V", "jc_thread_setUncaughtExceptionHandler", "void", "i64")
	thd("getUncaughtExceptionHandler", "()Ljava/lang/Thread$UncaughtExceptionHandler;", "jc_thread_getUncaughtExceptionHandler", "i64")
	add("java/lang/Thread", "setDefaultUncaughtExceptionHandler", "(Ljava/lang/Thread$UncaughtExceptionHandler;)V", &Intrinsic{Sym: "jc_thread_setDefaultUncaughtExceptionHandler", Ret: "void", Params: []string{"i64"}, Requires: []string{"java/lang/Thread$UncaughtExceptionHandler"}})
	add("java/lang/Thread", "getDefaultUncaughtExceptionHandler", "()Ljava/lang/Thread$UncaughtExceptionHandler;", &Intrinsic{Sym: "jc_thread_getDefaultUncaughtExceptionHandler", Ret: "i64", Requires: []string{"java/lang/Thread$UncaughtExceptionHandler"}})
	add("java/lang/Thread", "holdsLock", "(Ljava/lang/Object;)Z", &Intrinsic{Sym: "jc_thread_holds_lock", Ret: "i32", Params: []string{"i64"}, Requires: []string{"java/lang/Thread"}})
	add("java/lang/Thread", "checkAccess", "()V", &Intrinsic{Sym: "", Ret: "void", Params: []string{"i64"}, Instance: true})
	// java.lang.ThreadGroup
	tg := func(name, desc, sym, ret string, params ...string) {
		add("java/lang/ThreadGroup", name, desc, &Intrinsic{Sym: sym, Ret: ret,
			Params: append([]string{"i64"}, params...), Instance: true})
	}
	add("java/lang/ThreadGroup", "<init>", "(Ljava/lang/String;)V", &Intrinsic{Sym: "jc_threadgroup_init_name", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
	add("java/lang/ThreadGroup", "<init>", "(Ljava/lang/ThreadGroup;Ljava/lang/String;)V", &Intrinsic{Sym: "jc_threadgroup_init", Ret: "void", Params: []string{"i64", "i64", "i64"}, Instance: true})
	tg("getName", "()Ljava/lang/String;", "jc_threadgroup_getName", "i64")
	tg("getParent", "()Ljava/lang/ThreadGroup;", "jc_threadgroup_getParent", "i64")
	tg("activeCount", "()I", "jc_threadgroup_activeCount", "i32")
	add("java/lang/ThreadGroup", "enumerate", "([Ljava/lang/Thread;Z)I", &Intrinsic{Sym: "jc_threadgroup_enumerate", Ret: "i32", Params: []string{"i64", "i64", "i32"}, Instance: true})
	add("java/lang/ThreadGroup", "enumerate", "([Ljava/lang/Thread;)I", &Intrinsic{Sym: "jc_threadgroup_enumerate", Ret: "i32", Params: []string{"i64", "i64", "i32"}, Instance: true, Extra: []string{"i32 1"}})
	tg("isDaemon", "()Z", "jc_threadgroup_isDaemon", "i32")
	tg("setDaemon", "(Z)V", "jc_threadgroup_setDaemon", "void", "i32")
	tg("destroy", "()V", "jc_threadgroup_destroy", "void")
	tg("parentOf", "(Ljava/lang/ThreadGroup;)Z", "jc_threadgroup_parentOf", "i32", "i64")
	tg("getMaxPriority", "()I", "jc_threadgroup_getMaxPriority", "i32")
	tg("setMaxPriority", "(I)V", "jc_threadgroup_setMaxPriority", "void", "i32")
	tg("uncaughtException", "(Ljava/lang/Thread;Ljava/lang/Throwable;)V", "jc_threadgroup_uncaughtException", "void", "i64", "i64")
	tg("toString", "()Ljava/lang/String;", "jc_threadgroup_toString", "i64")
	tg("interrupt", "()V", "jc_threadgroup_interrupt", "void")
	tg("checkAccess", "()V", "jc_noop", "void")

	// PriorityQueue: binary heap over list-compatible storage.
	pqReq := []string{"java/util/PriorityQueue", "java/util/Comparator", "java/util/NoSuchElementException", "java/util/Iterator"}
	// Interface-typed containers dispatch on the runtime class.
	for _, owner := range []string{"java/util/Collection", "java/util/Set", "java/util/Queue",
		"java/util/SequencedCollection", "java/util/SequencedSet"} {
		add(owner, "size", "()I", &Intrinsic{Sym: "jc_coll_size", Ret: "i32", Params: []string{"i64"}, Instance: true})
		add(owner, "isEmpty", "()Z", &Intrinsic{Sym: "jc_coll_isEmpty", Ret: "i32", Params: []string{"i64"}, Instance: true})
		add(owner, "contains", "(Ljava/lang/Object;)Z", &Intrinsic{Sym: "jc_coll_contains", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})
		add(owner, "clear", "()V", &Intrinsic{Sym: "jc_coll_clear", Ret: "void", Params: []string{"i64"}, Instance: true})
		add(owner, "iterator", "()Ljava/util/Iterator;", &Intrinsic{Sym: "jc_coll_iterator", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: []string{"java/util/Iterator", "java/util/NoSuchElementException"}})
		add(owner, "toArray", "([Ljava/lang/Object;)[Ljava/lang/Object;", &Intrinsic{Sym: "jc_coll_to_array", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true})
		add(owner, "toArray", "()[Ljava/lang/Object;", &Intrinsic{Sym: "jc_coll_to_array", Ret: "i64", Params: []string{"i64", "i64"}, Extra: []string{"i64 0"}, Instance: true})
		add(owner, "toString", "()Ljava/lang/String;", &Intrinsic{Sym: "jc_coll_to_string", Ret: "i64", Params: []string{"i64"}, Instance: true})
		add(owner, "add", "(Ljava/lang/Object;)Z", &Intrinsic{Sym: "jc_coll_add", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true, Requires: []string{"java/lang/Boolean"}})
		add(owner, "offer", "(Ljava/lang/Object;)Z", &Intrinsic{Sym: "jc_coll_add", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true, Requires: []string{"java/lang/Boolean"}})
		add(owner, "remove", "(Ljava/lang/Object;)Z", &Intrinsic{Sym: "jc_coll_remove_obj", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true, Requires: []string{"java/lang/Boolean"}})
	}
	// Queue head operations dispatch between list-backed queues and heaps.
	add("java/util/Queue", "poll", "()Ljava/lang/Object;", &Intrinsic{Sym: "jc_coll_poll", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/util/Queue", "remove", "()Ljava/lang/Object;", &Intrinsic{Sym: "jc_coll_remove_head", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: []string{"java/util/NoSuchElementException"}})
	add("java/util/Queue", "peek", "()Ljava/lang/Object;", &Intrinsic{Sym: "jc_coll_peek", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/util/Queue", "element", "()Ljava/lang/Object;", &Intrinsic{Sym: "jc_coll_element", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: []string{"java/util/NoSuchElementException"}})
	add("java/util/PriorityQueue", "<init>", "()V", &Intrinsic{Sym: "jc_pq_init", Ret: "void", Params: []string{"i64"}, Instance: true, Requires: pqReq})
	add("java/util/PriorityQueue", "<init>", "(I)V", &Intrinsic{Sym: "jc_pq_init", Ret: "void", Params: []string{"i64"}, Instance: true, Requires: pqReq})
	add("java/util/PriorityQueue", "<init>", "(Ljava/util/Comparator;)V", &Intrinsic{Sym: "jc_pq_init_cmp", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Requires: pqReq})
	add("java/util/PriorityQueue", "add", "(Ljava/lang/Object;)Z", &Intrinsic{Sym: "jc_pq_add", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true, Requires: pqReq})
	add("java/util/PriorityQueue", "offer", "(Ljava/lang/Object;)Z", &Intrinsic{Sym: "jc_pq_add", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true, Requires: pqReq})
	add("java/util/PriorityQueue", "peek", "()Ljava/lang/Object;", &Intrinsic{Sym: "jc_pq_peek", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/util/PriorityQueue", "poll", "()Ljava/lang/Object;", &Intrinsic{Sym: "jc_pq_poll", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/util/PriorityQueue", "remove", "()Ljava/lang/Object;", &Intrinsic{Sym: "jc_pq_poll", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/util/PriorityQueue", "remove", "(Ljava/lang/Object;)Z", &Intrinsic{Sym: "jc_pq_remove_obj", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true, Requires: pqReq})
	add("java/util/PriorityQueue", "contains", "(Ljava/lang/Object;)Z", &Intrinsic{Sym: "jc_pq_contains", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})
	add("java/util/PriorityQueue", "size", "()I", &Intrinsic{Sym: "jc_pq_size", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/util/PriorityQueue", "isEmpty", "()Z", &Intrinsic{Sym: "jc_pq_isEmpty", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/util/PriorityQueue", "clear", "()V", &Intrinsic{Sym: "jc_pq_clear", Ret: "void", Params: []string{"i64"}, Instance: true})
	add("java/util/PriorityQueue", "iterator", "()Ljava/util/Iterator;", &Intrinsic{Sym: "jc_pq_iterator", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: pqReq})
	add("java/util/PriorityQueue", "toArray", "([Ljava/lang/Object;)[Ljava/lang/Object;", &Intrinsic{Sym: "jc_pq_to_array", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: pqReq})
	add("java/util/PriorityQueue", "toString", "()Ljava/lang/String;", &Intrinsic{Sym: "jc_pq_to_string", Ret: "i64", Params: []string{"i64"}, Instance: true})

	// java.util.stream subset (eager backing list, identity of sources).
	streamReq := []string{"java/util/stream/Stream", "java/util/stream/IntStream", "java/util/stream/Collector",
		"java/util/stream/Collectors", "java/util/function/Function", "java/util/function/Predicate",
		"java/util/function/Consumer", "java/util/function/Supplier", "java/util/function/ToIntFunction",
		"java/util/function/IntUnaryOperator", "java/util/function/IntPredicate", "java/util/function/IntConsumer",
		"java/util/Comparator", "java/util/ArrayList", "java/util/Optional", "java/util/Iterator",
		"java/util/HashMap", "java/util/Set", "java/lang/StringBuilder", "java/lang/Integer",
		"java/lang/Long", "java/lang/Boolean", "java/lang/Double"}
	for _, owner := range []string{"java/util/ArrayList", "java/util/LinkedList", "java/util/ArrayDeque",
		"java/util/TreeSet", "java/util/List", "java/util/Set", "java/util/Collection"} {
		add(owner, "stream", "()Ljava/util/stream/Stream;", &Intrinsic{Sym: "jc_stream_source", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: streamReq})
		// Parallel streams are evaluated eagerly, like the rest of this subset.
		add(owner, "parallelStream", "()Ljava/util/stream/Stream;", &Intrinsic{Sym: "jc_stream_source_parallel", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: streamReq})
	}
	add("java/util/Arrays", "stream", "([I)Ljava/util/stream/IntStream;", &Intrinsic{Sym: "jc_intstream_of_array", Ret: "i64", Params: []string{"i64"}, Requires: streamReq})
	add("java/util/Arrays", "stream", "([Ljava/lang/Object;)Ljava/util/stream/Stream;", &Intrinsic{Sym: "jc_stream_of_array", Ret: "i64", Params: []string{"i64"}, Requires: streamReq})
	streamIntr := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret, Params: params, Instance: true, Requires: streamReq})
	}
	add("java/util/stream/Stream", "of", "([Ljava/lang/Object;)Ljava/util/stream/Stream;", &Intrinsic{Sym: "jc_stream_of_array", Ret: "i64", Params: []string{"i64"}, Requires: streamReq})
	streamIntr("java/util/stream/Stream", "map", "(Ljava/util/function/Function;)Ljava/util/stream/Stream;", "jc_stream_map", "i64", "i64", "i64")
	streamIntr("java/util/stream/Stream", "filter", "(Ljava/util/function/Predicate;)Ljava/util/stream/Stream;", "jc_stream_filter", "i64", "i64", "i64")
	streamIntr("java/util/stream/Stream", "forEach", "(Ljava/util/function/Consumer;)V", "jc_stream_forEach", "void", "i64", "i64")
	add("java/util/stream/Stream", "close", "()V", &Intrinsic{Sym: "jc_noop", Ret: "void", DropArgs: true, Requires: streamReq})
	streamIntr("java/util/stream/Stream", "count", "()J", "jc_stream_count", "i64", "i64")
	streamIntr("java/util/stream/Stream", "sorted", "()Ljava/util/stream/Stream;", "jc_stream_sorted", "i64", "i64")
	streamIntr("java/util/stream/Stream", "sorted", "(Ljava/util/Comparator;)Ljava/util/stream/Stream;", "jc_stream_sorted_cmp", "i64", "i64", "i64")
	streamIntr("java/util/stream/Stream", "distinct", "()Ljava/util/stream/Stream;", "jc_stream_distinct", "i64", "i64")
	streamIntr("java/util/stream/Stream", "limit", "(J)Ljava/util/stream/Stream;", "jc_stream_limit", "i64", "i64", "i32")
	streamIntr("java/util/stream/Stream", "skip", "(J)Ljava/util/stream/Stream;", "jc_stream_skip", "i64", "i64", "i32")
	streamIntr("java/util/stream/Stream", "collect", "(Ljava/util/stream/Collector;)Ljava/lang/Object;", "jc_stream_collect", "i64", "i64", "i64")
	streamIntr("java/util/stream/Stream", "anyMatch", "(Ljava/util/function/Predicate;)Z", "jc_stream_anyMatch", "i32", "i64", "i64")
	streamIntr("java/util/stream/Stream", "allMatch", "(Ljava/util/function/Predicate;)Z", "jc_stream_allMatch", "i32", "i64", "i64")
	streamIntr("java/util/stream/Stream", "noneMatch", "(Ljava/util/function/Predicate;)Z", "jc_stream_noneMatch", "i32", "i64", "i64")
	streamIntr("java/util/stream/Stream", "findFirst", "()Ljava/util/Optional;", "jc_stream_findFirst", "i64", "i64")
	streamIntr("java/util/stream/Stream", "toArray", "()[Ljava/lang/Object;", "jc_stream_toArray", "i64", "i64")
	streamIntr("java/util/stream/Stream", "toArray", "([Ljava/lang/Object;)[Ljava/lang/Object;", "jc_stream_toArray_fill", "i64", "i64", "i64")
	streamIntr("java/util/stream/Stream", "mapToInt", "(Ljava/util/function/ToIntFunction;)Ljava/util/stream/IntStream;", "jc_stream_mapToInt", "i64", "i64", "i64")
	streamIntr("java/util/stream/Stream", "reduce", "(Ljava/lang/Object;Ljava/util/function/BinaryOperator;)Ljava/lang/Object;", "jc_stream_reduce", "i64", "i64", "i64", "i64")
	streamIntr("java/util/stream/Stream", "isParallel", "()Z", "jc_stream_isParallel", "i32", "i64")
	streamIntr("java/util/stream/IntStream", "isParallel", "()Z", "jc_stream_isParallel", "i32", "i64")
	for _, owner := range []string{"java/util/stream/Stream", "java/util/stream/IntStream"} {
		for _, name := range []string{"unordered"} {
			add(owner, name, "()Ljava/util/stream/Stream;", &Intrinsic{Sym: "", Self: true, Ret: "i64",
				Params: []string{"i64"}, Instance: true})
		}
		add(owner, "parallel", "()Ljava/util/stream/Stream;", &Intrinsic{Sym: "jc_stream_parallel", Ret: "i64", Params: []string{"i64"}, Instance: true})
		add(owner, "sequential", "()Ljava/util/stream/Stream;", &Intrinsic{Sym: "jc_stream_sequential", Ret: "i64", Params: []string{"i64"}, Instance: true})
		add(owner, "parallel", "()Ljava/util/stream/BaseStream;", &Intrinsic{Sym: "jc_stream_parallel", Ret: "i64", Params: []string{"i64"}, Instance: true})
		add(owner, "sequential", "()Ljava/util/stream/BaseStream;", &Intrinsic{Sym: "jc_stream_sequential", Ret: "i64", Params: []string{"i64"}, Instance: true})
	}
	// IntStream parallel() has a covariant IntStream return.
	add("java/util/stream/IntStream", "parallel", "()Ljava/util/stream/IntStream;", &Intrinsic{Sym: "jc_stream_parallel", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/util/stream/IntStream", "sequential", "()Ljava/util/stream/IntStream;", &Intrinsic{Sym: "jc_stream_sequential", Ret: "i64", Params: []string{"i64"}, Instance: true})
	streamIntr("java/util/stream/Stream", "reduce", "(Ljava/util/function/BinaryOperator;)Ljava/util/Optional;", "jc_stream_reduce_opt", "i64", "i64", "i64")
	streamIntr("java/util/stream/Stream", "mapToObj", "(Ljava/util/function/Function;)Ljava/util/stream/Stream;", "jc_stream_map", "i64", "i64", "i64")

	add("java/util/stream/IntStream", "range", "(II)Ljava/util/stream/IntStream;", &Intrinsic{Sym: "jc_intstream_range", Ret: "i64", Params: []string{"i32", "i32", "i32"}, Extra: []string{"i32 0"}, Requires: streamReq})
	add("java/util/stream/IntStream", "rangeClosed", "(II)Ljava/util/stream/IntStream;", &Intrinsic{Sym: "jc_intstream_range", Ret: "i64", Params: []string{"i32", "i32", "i32"}, Extra: []string{"i32 1"}, Requires: streamReq})
	add("java/util/stream/IntStream", "of", "([I)Ljava/util/stream/IntStream;", &Intrinsic{Sym: "jc_intstream_of_array", Ret: "i64", Params: []string{"i64"}, Requires: streamReq})
	streamIntr("java/util/stream/IntStream", "map", "(Ljava/util/function/IntUnaryOperator;)Ljava/util/stream/IntStream;", "jc_intstream_map", "i64", "i64", "i64")
	streamIntr("java/util/stream/IntStream", "filter", "(Ljava/util/function/IntPredicate;)Ljava/util/stream/IntStream;", "jc_stream_filter", "i64", "i64", "i64")
	streamIntr("java/util/stream/IntStream", "forEach", "(Ljava/util/function/IntConsumer;)V", "jc_stream_forEach", "void", "i64", "i64")
	streamIntr("java/util/stream/IntStream", "sorted", "()Ljava/util/stream/IntStream;", "jc_stream_sorted", "i64", "i64")
	streamIntr("java/util/stream/IntStream", "distinct", "()Ljava/util/stream/IntStream;", "jc_stream_distinct", "i64", "i64")
	streamIntr("java/util/stream/IntStream", "limit", "(J)Ljava/util/stream/IntStream;", "jc_stream_limit", "i64", "i64", "i32")
	streamIntr("java/util/stream/IntStream", "skip", "(J)Ljava/util/stream/IntStream;", "jc_stream_skip", "i64", "i64", "i32")
	streamIntr("java/util/stream/IntStream", "sum", "()I", "jc_intstream_sum", "i32", "i64")
	streamIntr("java/util/stream/IntStream", "count", "()J", "jc_stream_count", "i64", "i64")
	streamIntr("java/util/stream/IntStream", "max", "()Ljava/util/OptionalInt;", "jc_intstream_maxopt", "i64", "i64")
	streamIntr("java/util/stream/IntStream", "min", "()Ljava/util/OptionalInt;", "jc_intstream_minopt", "i64", "i64")
	add("java/util/OptionalInt", "isPresent", "()Z", &Intrinsic{Sym: "jc_optint_isPresent", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/util/OptionalInt", "isEmpty", "()Z", &Intrinsic{Sym: "jc_optint_isPresent", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/util/OptionalInt", "getAsInt", "()I", &Intrinsic{Sym: "jc_optint_get", Ret: "i32", Params: []string{"i64"}, Instance: true, Requires: []string{"java/util/NoSuchElementException"}})
	add("java/util/OptionalInt", "orElse", "(I)I", &Intrinsic{Sym: "jc_optint_orElse", Ret: "i32", Params: []string{"i64", "i32"}, Instance: true})
	streamIntr("java/util/stream/IntStream", "boxed", "()Ljava/util/stream/Stream;", "jc_intstream_boxed", "i64", "i64")
	streamIntr("java/util/stream/IntStream", "toArray", "()[I", "jc_intstream_toArray", "i64", "i64")
	streamIntr("java/util/stream/IntStream", "distinct", "()Ljava/util/stream/IntStream;", "jc_stream_distinct", "i64", "i64")
	streamIntr("java/util/stream/IntStream", "limit", "(J)Ljava/util/stream/IntStream;", "jc_stream_limit", "i64", "i64", "i32")
	streamIntr("java/util/stream/IntStream", "skip", "(J)Ljava/util/stream/IntStream;", "jc_stream_skip", "i64", "i64", "i32")

	add("java/util/stream/Collectors", "toList", "()Ljava/util/stream/Collector;", &Intrinsic{Sym: "jc_collector_toList", Ret: "i64", Requires: streamReq})
	add("java/util/stream/Collectors", "toSet", "()Ljava/util/stream/Collector;", &Intrinsic{Sym: "jc_collector_toSet", Ret: "i64", Requires: streamReq})
	add("java/util/stream/Collectors", "toUnmodifiableList", "()Ljava/util/stream/Collector;", &Intrinsic{Sym: "jc_collector_toList", Ret: "i64", Requires: streamReq})
	add("java/util/stream/Collectors", "joining", "()Ljava/util/stream/Collector;", &Intrinsic{Sym: "jc_collector_joining", Ret: "i64", Requires: streamReq})
	add("java/util/stream/Collectors", "joining", "(Ljava/lang/CharSequence;)Ljava/util/stream/Collector;", &Intrinsic{Sym: "jc_collector_joining_sep", Ret: "i64", Params: []string{"i64"}, Requires: streamReq})
	add("java/util/stream/Collectors", "joining", "(Ljava/lang/CharSequence;Ljava/lang/CharSequence;Ljava/lang/CharSequence;)Ljava/util/stream/Collector;", &Intrinsic{Sym: "jc_collector_joining3", Ret: "i64", Params: []string{"i64", "i64", "i64"}, Requires: streamReq})
	add("java/util/stream/Collectors", "counting", "()Ljava/util/stream/Collector;", &Intrinsic{Sym: "jc_collector_counting", Ret: "i64", Requires: streamReq})
	cmpReq := []string{"java/util/Comparator", "java/util/Collections$ReverseComparator", "java/util/Collections$NaturalComparator", "java/lang/Comparable"}
	add("java/util/Comparator", "reverseOrder", "()Ljava/util/Comparator;", &Intrinsic{Sym: "jc_comparator_reverse", Ret: "i64", Requires: cmpReq})
	add("java/util/Comparator", "naturalOrder", "()Ljava/util/Comparator;", &Intrinsic{Sym: "jc_comparator_natural", Ret: "i64", Requires: cmpReq})
	add("java/util/Collections", "reverseOrder", "()Ljava/util/Comparator;", &Intrinsic{Sym: "jc_comparator_reverse", Ret: "i64", Requires: cmpReq})
	add("java/util/Collections", "reverseOrder", "(Ljava/util/Comparator;)Ljava/util/Comparator;", &Intrinsic{Sym: "jc_collections_reverse_order_cmp", Ret: "i64", Params: []string{"i64"}, Requires: cmpReq})

	// java.util.Date / TimeZone and the complete java.text surface.
	textReq := []string{
		"java/util/Date", "java/text/Format", "java/text/DateFormat",
		"java/text/SimpleDateFormat", "java/text/NumberFormat", "java/text/DecimalFormat",
		"java/text/ChoiceFormat", "java/text/MessageFormat", "java/text/ParseException",
		"java/text/ParsePosition", "java/text/FieldPosition", "java/text/DecimalFormatSymbols",
		"java/text/DateFormatSymbols", "java/text/AttributedString",
		"java/text/AttributedCharacterIterator", "java/text/CharacterIterator",
		"java/text/AttributedCharacterIterator$Attribute", "java/text/Format$Field",
		"java/text/DateFormat$Field", "java/text/NumberFormat$Field",
		"java/text/MessageFormat$Field", "jc/AttributedIterator", "java/util/Locale",
		"java/util/Currency", "java/util/HashMap", "java/util/HashSet",
		"java/lang/StringBuilder", "java/lang/StringBuffer", "java/lang/Double",
		"java/lang/Long", "java/lang/Integer", "java/lang/IllegalArgumentException",
		"java/lang/ArithmeticException", "java/lang/NullPointerException",
		"java/lang/ClassCastException", "java/math/BigDecimal", "java/math/RoundingMode",
		"java/util/TimeZone", "java/util/Calendar", "java/util/GregorianCalendar",
		"[Ljava/lang/Object;", "[Ljava/lang/String;", "[D", "[Ljava/text/Format;",
		"[Ljava/util/Locale;", "[Ljava/text/AttributedCharacterIterator$Attribute;",
	}
	dfReq := textReq
	add("java/util/Date", "<init>", "()V", &Intrinsic{Sym: "jc_date_init", Ret: "void", Params: []string{"i64"}, Instance: true, Requires: dfReq})
	add("java/util/Date", "<init>", "(J)V", &Intrinsic{Sym: "jc_date_init_long", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Requires: dfReq})
	add("java/util/Date", "getTime", "()J", &Intrinsic{Sym: "jc_date_getTime", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/util/Date", "setTime", "(J)V", &Intrinsic{Sym: "jc_date_setTime", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
	add("java/util/Date", "before", "(Ljava/util/Date;)Z", &Intrinsic{Sym: "jc_date_before", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})
	add("java/util/Date", "after", "(Ljava/util/Date;)Z", &Intrinsic{Sym: "jc_date_after", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})
	add("java/util/Date", "compareTo", "(Ljava/util/Date;)I", &Intrinsic{Sym: "jc_date_compareTo", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})
	add("java/util/Date", "equals", "(Ljava/lang/Object;)Z", &Intrinsic{Sym: "jc_date_equals", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})
	add("java/util/Date", "hashCode", "()I", &Intrinsic{Sym: "jc_date_hashCode", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/util/Date", "toString", "()Ljava/lang/String;", &Intrinsic{Sym: "jc_date_toString", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/util/TimeZone", "getDefault", "()Ljava/util/TimeZone;", &Intrinsic{Sym: "jc_timezone_getDefault", Ret: "i64", Requires: dfReq})
	add("java/util/TimeZone", "getTimeZone", "(Ljava/lang/String;)Ljava/util/TimeZone;", &Intrinsic{Sym: "jc_timezone_getTimeZone", Ret: "i64", Params: []string{"i64"}, Requires: dfReq})
	add("java/util/TimeZone", "getID", "()Ljava/lang/String;", &Intrinsic{Sym: "jc_timezone_getID", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/util/TimeZone", "getOffset", "(J)I", &Intrinsic{Sym: "jc_timezone_getOffset", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})

	textInst := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret,
			Params: append([]string{"i64"}, params...), Instance: true, Requires: textReq})
	}
	textStat := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret, Params: params, Requires: textReq})
	}

	// ParsePosition / FieldPosition / ParseException
	textInst("java/text/ParsePosition", "<init>", "(I)V", "jc_parsepos_init", "void", "i32")
	textInst("java/text/ParsePosition", "getIndex", "()I", "jc_parsepos_getIndex", "i32")
	textInst("java/text/ParsePosition", "setIndex", "(I)V", "jc_parsepos_setIndex", "void", "i32")
	textInst("java/text/ParsePosition", "getErrorIndex", "()I", "jc_parsepos_getErrorIndex", "i32")
	textInst("java/text/ParsePosition", "setErrorIndex", "(I)V", "jc_parsepos_setErrorIndex", "void", "i32")
	textInst("java/text/ParsePosition", "equals", "(Ljava/lang/Object;)Z", "jc_parsepos_equals", "i32", "i64")
	textInst("java/text/ParsePosition", "hashCode", "()I", "jc_parsepos_hashCode", "i32")
	textInst("java/text/ParsePosition", "toString", "()Ljava/lang/String;", "jc_parsepos_toString", "i64")
	textInst("java/text/FieldPosition", "<init>", "(I)V", "jc_fieldpos_init_field", "void", "i32")
	textInst("java/text/FieldPosition", "<init>", "(Ljava/text/Format$Field;)V", "jc_fieldpos_init_attr", "void", "i64")
	textInst("java/text/FieldPosition", "<init>", "(Ljava/text/Format$Field;I)V", "jc_fieldpos_init_attr_field", "void", "i64", "i32")
	textInst("java/text/FieldPosition", "getFieldAttribute", "()Ljava/text/Format$Field;", "jc_fieldpos_getFieldAttribute", "i64")
	textInst("java/text/FieldPosition", "getField", "()I", "jc_fieldpos_getField", "i32")
	textInst("java/text/FieldPosition", "getBeginIndex", "()I", "jc_fieldpos_getBeginIndex", "i32")
	textInst("java/text/FieldPosition", "getEndIndex", "()I", "jc_fieldpos_getEndIndex", "i32")
	textInst("java/text/FieldPosition", "setBeginIndex", "(I)V", "jc_fieldpos_setBeginIndex", "void", "i32")
	textInst("java/text/FieldPosition", "setEndIndex", "(I)V", "jc_fieldpos_setEndIndex", "void", "i32")
	textInst("java/text/FieldPosition", "equals", "(Ljava/lang/Object;)Z", "jc_fieldpos_equals", "i32", "i64")
	textInst("java/text/FieldPosition", "hashCode", "()I", "jc_fieldpos_hashCode", "i32")
	textInst("java/text/FieldPosition", "toString", "()Ljava/lang/String;", "jc_fieldpos_toString", "i64")
	textInst("java/text/ParseException", "<init>", "(Ljava/lang/String;I)V", "jc_parseexception_init", "void", "i64", "i32")
	textInst("java/text/ParseException", "getErrorOffset", "()I", "jc_parseexception_getErrorOffset", "i32")

	// Attribute and Format.Field classes
	textInst("java/text/AttributedCharacterIterator$Attribute", "<init>", "(Ljava/lang/String;)V", "jc_attr_init", "void", "i64")
	textInst("java/text/AttributedCharacterIterator$Attribute", "getName", "()Ljava/lang/String;", "jc_attr_getName", "i64")
	textInst("java/text/AttributedCharacterIterator$Attribute", "equals", "(Ljava/lang/Object;)Z", "jc_attr_equals", "i32", "i64")
	textInst("java/text/AttributedCharacterIterator$Attribute", "hashCode", "()I", "jc_attr_hashCode", "i32")
	textInst("java/text/AttributedCharacterIterator$Attribute", "toString", "()Ljava/lang/String;", "jc_attr_toString", "i64")
	textInst("java/text/Format$Field", "<init>", "(Ljava/lang/String;)V", "jc_attr_init", "void", "i64")
	textInst("java/text/DateFormat$Field", "<init>", "(Ljava/lang/String;I)V", "jc_datefield_init", "void", "i64", "i32")
	textStat("java/text/DateFormat$Field", "ofCalendarField", "(I)Ljava/text/DateFormat$Field;", "jc_datefield_ofCalendarField", "i64", "i32")
	textInst("java/text/DateFormat$Field", "getCalendarField", "()I", "jc_datefield_getCalendarField", "i32")
	textInst("java/text/NumberFormat$Field", "<init>", "(Ljava/lang/String;)V", "jc_attr_init", "void", "i64")
	textInst("java/text/MessageFormat$Field", "<init>", "(Ljava/lang/String;)V", "jc_attr_init", "void", "i64")

	// AttributedString and AttributedCharacterIterator
	textInst("java/text/AttributedString", "<init>", "(Ljava/lang/String;)V", "jc_as_init_str", "void", "i64")
	textInst("java/text/AttributedString", "<init>", "(Ljava/lang/String;Ljava/util/Map;)V", "jc_as_init_map", "void", "i64", "i64")
	textInst("java/text/AttributedString", "<init>", "(Ljava/text/AttributedCharacterIterator;)V", "jc_as_init_iter", "void", "i64")
	textInst("java/text/AttributedString", "<init>", "(Ljava/text/AttributedCharacterIterator;II)V", "jc_as_init_iter_range", "void", "i64", "i32", "i32")
	textInst("java/text/AttributedString", "<init>", "(Ljava/text/AttributedCharacterIterator;II[Ljava/text/AttributedCharacterIterator$Attribute;)V", "jc_as_init_iter_filtered", "void", "i64", "i32", "i32", "i64")
	textInst("java/text/AttributedString", "addAttribute", "(Ljava/text/AttributedCharacterIterator$Attribute;Ljava/lang/Object;)V", "jc_as_addAttribute_all", "void", "i64", "i64")
	textInst("java/text/AttributedString", "addAttribute", "(Ljava/text/AttributedCharacterIterator$Attribute;Ljava/lang/Object;II)V", "jc_as_addAttribute_range", "void", "i64", "i64", "i32", "i32")
	textInst("java/text/AttributedString", "addAttributes", "(Ljava/util/Map;II)V", "jc_as_addAttributes", "void", "i64", "i32", "i32")
	textInst("java/text/AttributedString", "getIterator", "()Ljava/text/AttributedCharacterIterator;", "jc_as_getIterator", "i64")
	textInst("java/text/AttributedString", "getIterator", "([Ljava/text/AttributedCharacterIterator$Attribute;)Ljava/text/AttributedCharacterIterator;", "jc_as_getIterator_filter", "i64", "i64")
	textInst("java/text/AttributedString", "getIterator", "([Ljava/text/AttributedCharacterIterator$Attribute;II)Ljava/text/AttributedCharacterIterator;", "jc_as_getIterator_range", "i64", "i64", "i32", "i32")
	for _, owner := range []string{"java/text/CharacterIterator", "java/text/AttributedCharacterIterator"} {
		textInst(owner, "first", "()C", "jc_attriter_first", "i32")
		textInst(owner, "last", "()C", "jc_attriter_last", "i32")
		textInst(owner, "current", "()C", "jc_attriter_current", "i32")
		textInst(owner, "next", "()C", "jc_attriter_next", "i32")
		textInst(owner, "previous", "()C", "jc_attriter_previous", "i32")
		textInst(owner, "setIndex", "(I)C", "jc_attriter_setIndex", "i32", "i32")
		textInst(owner, "getBeginIndex", "()I", "jc_attriter_getBeginIndex", "i32")
		textInst(owner, "getEndIndex", "()I", "jc_attriter_getEndIndex", "i32")
		textInst(owner, "getIndex", "()I", "jc_attriter_getIndex", "i32")
		textInst(owner, "clone", "()Ljava/lang/Object;", "jc_attriter_clone", "i64")
	}
	aci := "java/text/AttributedCharacterIterator"
	textInst(aci, "getRunStart", "()I", "jc_attriter_getRunStart0", "i32")
	textInst(aci, "getRunStart", "(Ljava/text/AttributedCharacterIterator$Attribute;)I", "jc_attriter_getRunStartAttr", "i32", "i64")
	textInst(aci, "getRunStart", "(Ljava/util/Set;)I", "jc_attriter_getRunStartSet", "i32", "i64")
	textInst(aci, "getRunLimit", "()I", "jc_attriter_getRunLimit0", "i32")
	textInst(aci, "getRunLimit", "(Ljava/text/AttributedCharacterIterator$Attribute;)I", "jc_attriter_getRunLimitAttr", "i32", "i64")
	textInst(aci, "getRunLimit", "(Ljava/util/Set;)I", "jc_attriter_getRunLimitSet", "i32", "i64")
	textInst(aci, "getAttributes", "()Ljava/util/Map;", "jc_attriter_getAttributes", "i64")
	textInst(aci, "getAttribute", "(Ljava/text/AttributedCharacterIterator$Attribute;)Ljava/lang/Object;", "jc_attriter_getAttribute", "i64", "i64")
	textInst(aci, "getAllAttributeKeys", "()Ljava/util/Set;", "jc_attriter_getAllAttributeKeys", "i64")

	// Format base class
	add("java/text/Format", "<init>", "()V", &Intrinsic{Sym: "", Ret: "void", Params: []string{"i64"}, Instance: true})
	textInst("java/text/Format", "format", "(Ljava/lang/Object;)Ljava/lang/String;", "jc_format_obj_string", "i64", "i64")
	textInst("java/text/Format", "format", "(Ljava/lang/Object;Ljava/lang/StringBuffer;Ljava/text/FieldPosition;)Ljava/lang/StringBuffer;", "jc_format_obj_sb", "i64", "i64", "i64", "i64")
	textInst("java/text/Format", "formatToCharacterIterator", "(Ljava/lang/Object;)Ljava/text/AttributedCharacterIterator;", "jc_format_to_attr_iter", "i64", "i64")
	textInst("java/text/Format", "parseObject", "(Ljava/lang/String;Ljava/text/ParsePosition;)Ljava/lang/Object;", "jc_format_parse_object_pp", "i64", "i64", "i64")
	textInst("java/text/Format", "parseObject", "(Ljava/lang/String;)Ljava/lang/Object;", "jc_format_parse_object_str", "i64", "i64")
	textInst("java/text/Format", "clone", "()Ljava/lang/Object;", "jc_format_clone", "i64")

	// NumberFormat factories and common methods
	nfFact := func(name, desc, sym string, params []string, extra ...string) {
		add("java/text/NumberFormat", name, desc, &Intrinsic{Sym: sym, Ret: "i64", Params: params, Extra: extra, Requires: textReq})
	}
	nfNoArg := func(name string, kind int) {
		nfFact(name, "()Ljava/text/NumberFormat;", "jc_nf_get_kind", []string{"i32"}, fmt.Sprintf("i32 %d", kind))
	}
	nfLoc := func(name string, kind int) {
		nfFact(name, "(Ljava/util/Locale;)Ljava/text/NumberFormat;", "jc_nf_get_locale", []string{"i64", "i32"}, fmt.Sprintf("i32 %d", kind))
	}
	nfNoArg("getInstance", 0)
	nfLoc("getInstance", 0)
	nfNoArg("getNumberInstance", 0)
	nfLoc("getNumberInstance", 0)
	nfNoArg("getIntegerInstance", 1)
	nfLoc("getIntegerInstance", 1)
	nfNoArg("getCurrencyInstance", 2)
	nfLoc("getCurrencyInstance", 2)
	nfNoArg("getPercentInstance", 3)
	nfLoc("getPercentInstance", 3)
	textStat("java/text/NumberFormat", "getAvailableLocales", "()[Ljava/util/Locale;", "jc_locale_getAvailableLocales", "i64")
	nfCls := "java/text/NumberFormat"
	textInst(nfCls, "format", "(D)Ljava/lang/String;", "jc_nf_format_double_str", "i64", "i64")
	textInst(nfCls, "format", "(J)Ljava/lang/String;", "jc_nf_format_long_str", "i64", "i64")
	textInst(nfCls, "format", "(Ljava/lang/Object;)Ljava/lang/String;", "jc_format_obj_string", "i64", "i64")
	textInst(nfCls, "format", "(DLjava/lang/StringBuffer;Ljava/text/FieldPosition;)Ljava/lang/StringBuffer;", "jc_nf_format_double_sb", "i64", "i64", "i64", "i64")
	textInst(nfCls, "format", "(JLjava/lang/StringBuffer;Ljava/text/FieldPosition;)Ljava/lang/StringBuffer;", "jc_nf_format_long_sb", "i64", "i64", "i64", "i64")
	textInst(nfCls, "format", "(Ljava/lang/Object;Ljava/lang/StringBuffer;Ljava/text/FieldPosition;)Ljava/lang/StringBuffer;", "jc_format_obj_sb", "i64", "i64", "i64", "i64")
	textInst(nfCls, "parse", "(Ljava/lang/String;)Ljava/lang/Number;", "jc_nf_parse_str", "i64", "i64")
	textInst(nfCls, "parse", "(Ljava/lang/String;Ljava/text/ParsePosition;)Ljava/lang/Number;", "jc_nf_parse_pp", "i64", "i64", "i64")
	textInst(nfCls, "parseObject", "(Ljava/lang/String;Ljava/text/ParsePosition;)Ljava/lang/Object;", "jc_nf_parse_obj_pp", "i64", "i64", "i64")
	textInst(nfCls, "isParseIntegerOnly", "()Z", "jc_nf_isParseIntegerOnly", "i32")
	textInst(nfCls, "setParseIntegerOnly", "(Z)V", "jc_nf_setParseIntegerOnly", "void", "i32")
	textInst(nfCls, "isGroupingUsed", "()Z", "jc_nf_isGroupingUsed", "i32")
	textInst(nfCls, "setGroupingUsed", "(Z)V", "jc_nf_setGroupingUsed", "void", "i32")
	textInst(nfCls, "getMaximumIntegerDigits", "()I", "jc_nf_getMaximumIntegerDigits", "i32")
	textInst(nfCls, "setMaximumIntegerDigits", "(I)V", "jc_nf_setMaximumIntegerDigits", "void", "i32")
	textInst(nfCls, "getMinimumIntegerDigits", "()I", "jc_nf_getMinimumIntegerDigits", "i32")
	textInst(nfCls, "setMinimumIntegerDigits", "(I)V", "jc_nf_setMinimumIntegerDigits", "void", "i32")
	textInst(nfCls, "getMaximumFractionDigits", "()I", "jc_nf_getMaximumFractionDigits", "i32")
	textInst(nfCls, "setMaximumFractionDigits", "(I)V", "jc_nf_setMaximumFractionDigits", "void", "i32")
	textInst(nfCls, "getMinimumFractionDigits", "()I", "jc_nf_getMinimumFractionDigits", "i32")
	textInst(nfCls, "setMinimumFractionDigits", "(I)V", "jc_nf_setMinimumFractionDigits", "void", "i32")
	textInst(nfCls, "getCurrency", "()Ljava/util/Currency;", "jc_nf_getCurrency", "i64")
	textInst(nfCls, "setCurrency", "(Ljava/util/Currency;)V", "jc_nf_setCurrency", "void", "i64")
	textInst(nfCls, "getRoundingMode", "()Ljava/math/RoundingMode;", "jc_nf_getRoundingMode", "i64")
	textInst(nfCls, "setRoundingMode", "(Ljava/math/RoundingMode;)V", "jc_nf_setRoundingMode", "void", "i64")
	textInst(nfCls, "formatToCharacterIterator", "(Ljava/lang/Object;)Ljava/text/AttributedCharacterIterator;", "jc_nf_formatToCharacterIterator", "i64", "i64")
	textInst(nfCls, "clone", "()Ljava/lang/Object;", "jc_nf_clone", "i64")
	textInst(nfCls, "equals", "(Ljava/lang/Object;)Z", "jc_nf_equals", "i32", "i64")
	textInst(nfCls, "hashCode", "()I", "jc_nf_hashCode", "i32")

	// DecimalFormat
	dfCls := "java/text/DecimalFormat"
	textInst(dfCls, "<init>", "()V", "jc_df_init_default", "void")
	textInst(dfCls, "<init>", "(Ljava/lang/String;)V", "jc_df_init", "void", "i64")
	textInst(dfCls, "<init>", "(Ljava/lang/String;Ljava/text/DecimalFormatSymbols;)V", "jc_df_init_symbols", "void", "i64", "i64")
	textInst(dfCls, "applyPattern", "(Ljava/lang/String;)V", "jc_df_applyPattern", "void", "i64")
	textInst(dfCls, "applyLocalizedPattern", "(Ljava/lang/String;)V", "jc_df_applyLocalizedPattern", "void", "i64")
	textInst(dfCls, "toPattern", "()Ljava/lang/String;", "jc_df_toPattern", "i64")
	textInst(dfCls, "toLocalizedPattern", "()Ljava/lang/String;", "jc_df_toLocalizedPattern", "i64")
	textInst(dfCls, "getDecimalFormatSymbols", "()Ljava/text/DecimalFormatSymbols;", "jc_df_getDecimalFormatSymbols", "i64")
	textInst(dfCls, "setDecimalFormatSymbols", "(Ljava/text/DecimalFormatSymbols;)V", "jc_df_setDecimalFormatSymbols", "void", "i64")
	textInst(dfCls, "getPositivePrefix", "()Ljava/lang/String;", "jc_df_getPositivePrefix", "i64")
	textInst(dfCls, "setPositivePrefix", "(Ljava/lang/String;)V", "jc_df_setPositivePrefix", "void", "i64")
	textInst(dfCls, "getPositiveSuffix", "()Ljava/lang/String;", "jc_df_getPositiveSuffix", "i64")
	textInst(dfCls, "setPositiveSuffix", "(Ljava/lang/String;)V", "jc_df_setPositiveSuffix", "void", "i64")
	textInst(dfCls, "getNegativePrefix", "()Ljava/lang/String;", "jc_df_getNegativePrefix", "i64")
	textInst(dfCls, "setNegativePrefix", "(Ljava/lang/String;)V", "jc_df_setNegativePrefix", "void", "i64")
	textInst(dfCls, "getNegativeSuffix", "()Ljava/lang/String;", "jc_df_getNegativeSuffix", "i64")
	textInst(dfCls, "setNegativeSuffix", "(Ljava/lang/String;)V", "jc_df_setNegativeSuffix", "void", "i64")
	textInst(dfCls, "getMultiplier", "()I", "jc_df_getMultiplier", "i32")
	textInst(dfCls, "setMultiplier", "(I)V", "jc_df_setMultiplier", "void", "i32")
	textInst(dfCls, "getGroupingSize", "()I", "jc_df_getGroupingSize", "i32")
	textInst(dfCls, "setGroupingSize", "(I)V", "jc_df_setGroupingSize", "void", "i32")
	textInst(dfCls, "isDecimalSeparatorAlwaysShown", "()Z", "jc_df_isDecimalSeparatorAlwaysShown", "i32")
	textInst(dfCls, "setDecimalSeparatorAlwaysShown", "(Z)V", "jc_df_setDecimalSeparatorAlwaysShown", "void", "i32")
	textInst(dfCls, "isParseBigDecimal", "()Z", "jc_df_isParseBigDecimal", "i32")
	textInst(dfCls, "setParseBigDecimal", "(Z)V", "jc_df_setParseBigDecimal", "void", "i32")
	textInst(dfCls, "formatToCharacterIterator", "(Ljava/lang/Object;)Ljava/text/AttributedCharacterIterator;", "jc_nf_formatToCharacterIterator", "i64", "i64")

	// ChoiceFormat
	cfCls := "java/text/ChoiceFormat"
	textInst(cfCls, "<init>", "(Ljava/lang/String;)V", "jc_cf_init_pattern", "void", "i64")
	textInst(cfCls, "<init>", "([D[Ljava/lang/String;)V", "jc_cf_init_arrays", "void", "i64", "i64")
	textInst(cfCls, "applyPattern", "(Ljava/lang/String;)V", "jc_cf_applyPattern", "void", "i64")
	textInst(cfCls, "toPattern", "()Ljava/lang/String;", "jc_cf_toPattern", "i64")
	textInst(cfCls, "setChoices", "([D[Ljava/lang/String;)V", "jc_cf_setChoices", "void", "i64", "i64")
	textInst(cfCls, "getLimits", "()[D", "jc_cf_getLimits", "i64")
	textInst(cfCls, "getFormats", "()[Ljava/lang/Object;", "jc_cf_getFormats", "i64")
	textInst(cfCls, "format", "(JLjava/lang/StringBuffer;Ljava/text/FieldPosition;)Ljava/lang/StringBuffer;", "jc_cf_format_long_sb", "i64", "i64", "i64", "i64")
	textInst(cfCls, "format", "(DLjava/lang/StringBuffer;Ljava/text/FieldPosition;)Ljava/lang/StringBuffer;", "jc_cf_format_double_sb", "i64", "i64", "i64", "i64")
	textInst(cfCls, "format", "(D)Ljava/lang/String;", "jc_cf_format_double_str", "i64", "i64")
	textInst(cfCls, "format", "(J)Ljava/lang/String;", "jc_cf_format_long_str", "i64", "i64")
	textInst(cfCls, "parse", "(Ljava/lang/String;Ljava/text/ParsePosition;)Ljava/lang/Number;", "jc_cf_parse_pp", "i64", "i64", "i64")
	textInst(cfCls, "parse", "(Ljava/lang/String;)Ljava/lang/Number;", "jc_cf_parse_str", "i64", "i64")
	textStat(cfCls, "nextDouble", "(D)D", "jc_cf_nextDouble", "i64", "i64")
	textStat(cfCls, "nextDouble", "(DZ)D", "jc_cf_nextDouble_dir", "i64", "i64", "i32")
	textStat(cfCls, "previousDouble", "(D)D", "jc_cf_previousDouble", "i64", "i64")
	textInst(cfCls, "clone", "()Ljava/lang/Object;", "jc_cf_clone", "i64")
	textInst(cfCls, "equals", "(Ljava/lang/Object;)Z", "jc_cf_equals", "i32", "i64")
	textInst(cfCls, "hashCode", "()I", "jc_cf_hashCode", "i32")

	// DateFormat factories and methods
	dfFactNoArg := func(name, desc string, kind, s1, s2 int) {
		add("java/text/DateFormat", name, desc, &Intrinsic{Sym: "jc_sdf_get_noargs", Ret: "i64",
			Params: []string{"i32", "i32", "i32"}, Extra: []string{fmt.Sprintf("i32 %d", kind), fmt.Sprintf("i32 %d", s1), fmt.Sprintf("i32 %d", s2)}, Requires: textReq})
	}
	dfFactStyle := func(name, desc string, kind int) {
		add("java/text/DateFormat", name, desc, &Intrinsic{Sym: "jc_sdf_get_style", Ret: "i64",
			Params: []string{"i32", "i32"}, Extra: []string{fmt.Sprintf("i32 %d", kind)}, Requires: textReq})
	}
	dfFactStyles := func(name, desc string, kind int) {
		add("java/text/DateFormat", name, desc, &Intrinsic{Sym: "jc_sdf_get_styles", Ret: "i64",
			Params: []string{"i32", "i32", "i32"}, Extra: []string{fmt.Sprintf("i32 %d", kind)}, Requires: textReq})
	}
	dfFactLocDefault := func(name, desc string, kind int) {
		add("java/text/DateFormat", name, desc, &Intrinsic{Sym: "jc_sdf_get_locale_default", Ret: "i64",
			Params: []string{"i64", "i32"}, Extra: []string{fmt.Sprintf("i32 %d", kind)}, Requires: textReq})
	}
	dfFactLocStyle := func(name, desc string, kind int) {
		add("java/text/DateFormat", name, desc, &Intrinsic{Sym: "jc_sdf_get_locale_style", Ret: "i64",
			Params: []string{"i32", "i64", "i32"}, Extra: []string{fmt.Sprintf("i32 %d", kind)}, Requires: textReq})
	}
	dfFactLocStyles := func(name, desc string, kind int) {
		add("java/text/DateFormat", name, desc, &Intrinsic{Sym: "jc_sdf_get_locale_styles", Ret: "i64",
			Params: []string{"i32", "i32", "i64", "i32"}, Extra: []string{fmt.Sprintf("i32 %d", kind)}, Requires: textReq})
	}
	dfFactNoArg("getInstance", "()Ljava/text/DateFormat;", 3, 3, 3)
	dfFactNoArg("getDateInstance", "()Ljava/text/DateFormat;", 0, -1, 0)
	dfFactStyle("getDateInstance", "(I)Ljava/text/DateFormat;", 0)
	dfFactLocDefault("getDateInstance", "(Ljava/util/Locale;)Ljava/text/DateFormat;", 0)
	dfFactLocStyle("getDateInstance", "(ILjava/util/Locale;)Ljava/text/DateFormat;", 0)
	dfFactNoArg("getTimeInstance", "()Ljava/text/DateFormat;", 1, -1, 0)
	dfFactStyle("getTimeInstance", "(I)Ljava/text/DateFormat;", 1)
	dfFactLocDefault("getTimeInstance", "(Ljava/util/Locale;)Ljava/text/DateFormat;", 1)
	dfFactLocStyle("getTimeInstance", "(ILjava/util/Locale;)Ljava/text/DateFormat;", 1)
	dfFactNoArg("getDateTimeInstance", "()Ljava/text/DateFormat;", 2, -1, -1)
	dfFactStyles("getDateTimeInstance", "(II)Ljava/text/DateFormat;", 2)
	dfFactLocDefault("getDateTimeInstance", "(Ljava/util/Locale;)Ljava/text/DateFormat;", 2)
	dfFactLocStyles("getDateTimeInstance", "(IILjava/util/Locale;)Ljava/text/DateFormat;", 2)
	textStat("java/text/DateFormat", "getAvailableLocales", "()[Ljava/util/Locale;", "jc_locale_getAvailableLocales", "i64")
	dfmtCls := "java/text/DateFormat"
	textInst(dfmtCls, "format", "(Ljava/util/Date;)Ljava/lang/String;", "jc_sdf_format_date", "i64", "i64")
	textInst(dfmtCls, "format", "(Ljava/lang/Object;)Ljava/lang/String;", "jc_sdf_format_obj", "i64", "i64")
	textInst(dfmtCls, "format", "(Ljava/util/Date;Ljava/lang/StringBuffer;Ljava/text/FieldPosition;)Ljava/lang/StringBuffer;", "jc_sdf_format_date_sb", "i64", "i64", "i64", "i64")
	textInst(dfmtCls, "format", "(Ljava/lang/Object;Ljava/lang/StringBuffer;Ljava/text/FieldPosition;)Ljava/lang/StringBuffer;", "jc_sdf_format_obj_sb", "i64", "i64", "i64", "i64")
	textInst(dfmtCls, "parse", "(Ljava/lang/String;)Ljava/util/Date;", "jc_sdf_parse", "i64", "i64")
	textInst(dfmtCls, "parse", "(Ljava/lang/String;Ljava/text/ParsePosition;)Ljava/util/Date;", "jc_sdf_parse_pp", "i64", "i64", "i64")
	textInst(dfmtCls, "parseObject", "(Ljava/lang/String;Ljava/text/ParsePosition;)Ljava/lang/Object;", "jc_sdf_parse_obj_pp", "i64", "i64", "i64")
	textInst(dfmtCls, "setCalendar", "(Ljava/util/Calendar;)V", "jc_sdf_setCalendar", "void", "i64")
	textInst(dfmtCls, "getCalendar", "()Ljava/util/Calendar;", "jc_sdf_getCalendar", "i64")
	textInst(dfmtCls, "setNumberFormat", "(Ljava/text/NumberFormat;)V", "jc_sdf_setNumberFormat", "void", "i64")
	textInst(dfmtCls, "getNumberFormat", "()Ljava/text/NumberFormat;", "jc_sdf_getNumberFormat", "i64")
	textInst(dfmtCls, "setTimeZone", "(Ljava/util/TimeZone;)V", "jc_sdf_setTimeZone", "void", "i64")
	textInst(dfmtCls, "getTimeZone", "()Ljava/util/TimeZone;", "jc_sdf_getTimeZone", "i64")
	textInst(dfmtCls, "setLenient", "(Z)V", "jc_sdf_setLenient", "void", "i32")
	textInst(dfmtCls, "isLenient", "()Z", "jc_sdf_isLenient", "i32")
	textInst(dfmtCls, "clone", "()Ljava/lang/Object;", "jc_sdf_clone", "i64")
	textInst(dfmtCls, "equals", "(Ljava/lang/Object;)Z", "jc_sdf_equals", "i32", "i64")
	textInst(dfmtCls, "hashCode", "()I", "jc_sdf_hashCode", "i32")

	// SimpleDateFormat
	sdfCls := "java/text/SimpleDateFormat"
	textInst(sdfCls, "<init>", "()V", "jc_sdf_init_default", "void")
	textInst(sdfCls, "<init>", "(Ljava/lang/String;)V", "jc_sdf_init", "void", "i64")
	textInst(sdfCls, "<init>", "(Ljava/lang/String;Ljava/util/Locale;)V", "jc_sdf_init_locale", "void", "i64", "i64")
	textInst(sdfCls, "<init>", "(Ljava/lang/String;Ljava/text/DateFormatSymbols;)V", "jc_sdf_init_symbols", "void", "i64", "i64")
	textInst(sdfCls, "applyPattern", "(Ljava/lang/String;)V", "jc_sdf_applyPattern", "void", "i64")
	textInst(sdfCls, "applyLocalizedPattern", "(Ljava/lang/String;)V", "jc_sdf_applyLocalizedPattern", "void", "i64")
	textInst(sdfCls, "toPattern", "()Ljava/lang/String;", "jc_sdf_toPattern", "i64")
	textInst(sdfCls, "toLocalizedPattern", "()Ljava/lang/String;", "jc_sdf_toLocalizedPattern", "i64")
	textInst(sdfCls, "format", "(Ljava/util/Date;)Ljava/lang/String;", "jc_sdf_format_date", "i64", "i64")
	textInst(sdfCls, "format", "(Ljava/lang/Object;)Ljava/lang/String;", "jc_sdf_format_obj", "i64", "i64")
	textInst(sdfCls, "format", "(Ljava/util/Date;Ljava/lang/StringBuffer;Ljava/text/FieldPosition;)Ljava/lang/StringBuffer;", "jc_sdf_format_date_sb", "i64", "i64", "i64", "i64")
	textInst(sdfCls, "format", "(Ljava/lang/Object;Ljava/lang/StringBuffer;Ljava/text/FieldPosition;)Ljava/lang/StringBuffer;", "jc_sdf_format_obj_sb", "i64", "i64", "i64", "i64")
	textInst(sdfCls, "parse", "(Ljava/lang/String;)Ljava/util/Date;", "jc_sdf_parse", "i64", "i64")
	textInst(sdfCls, "parse", "(Ljava/lang/String;Ljava/text/ParsePosition;)Ljava/util/Date;", "jc_sdf_parse_pp", "i64", "i64", "i64")
	textInst(sdfCls, "parseObject", "(Ljava/lang/String;Ljava/text/ParsePosition;)Ljava/lang/Object;", "jc_sdf_parse_obj_pp", "i64", "i64", "i64")
	textInst(sdfCls, "setDateFormatSymbols", "(Ljava/text/DateFormatSymbols;)V", "jc_sdf_setDateFormatSymbols", "void", "i64")
	textInst(sdfCls, "getDateFormatSymbols", "()Ljava/text/DateFormatSymbols;", "jc_sdf_getDateFormatSymbols", "i64")
	textInst(sdfCls, "set2DigitYearStart", "(Ljava/util/Date;)V", "jc_sdf_set2DigitYearStart", "void", "i64")
	textInst(sdfCls, "get2DigitYearStart", "()Ljava/util/Date;", "jc_sdf_get2DigitYearStart", "i64")
	textInst(sdfCls, "setLenient", "(Z)V", "jc_sdf_setLenient", "void", "i32")
	textInst(sdfCls, "isLenient", "()Z", "jc_sdf_isLenient", "i32")
	textInst(sdfCls, "setTimeZone", "(Ljava/util/TimeZone;)V", "jc_sdf_setTimeZone", "void", "i64")
	textInst(sdfCls, "getTimeZone", "()Ljava/util/TimeZone;", "jc_sdf_getTimeZone", "i64")
	textInst(sdfCls, "setCalendar", "(Ljava/util/Calendar;)V", "jc_sdf_setCalendar", "void", "i64")
	textInst(sdfCls, "getCalendar", "()Ljava/util/Calendar;", "jc_sdf_getCalendar", "i64")
	textInst(sdfCls, "formatToCharacterIterator", "(Ljava/lang/Object;)Ljava/text/AttributedCharacterIterator;", "jc_sdf_formatToCharacterIterator", "i64", "i64")
	textInst(sdfCls, "clone", "()Ljava/lang/Object;", "jc_sdf_clone", "i64")
	textInst(sdfCls, "equals", "(Ljava/lang/Object;)Z", "jc_sdf_equals", "i32", "i64")
	textInst(sdfCls, "hashCode", "()I", "jc_sdf_hashCode", "i32")

	// MessageFormat
	mfCls := "java/text/MessageFormat"
	textInst(mfCls, "<init>", "(Ljava/lang/String;)V", "jc_mf_init", "void", "i64")
	textInst(mfCls, "<init>", "(Ljava/lang/String;Ljava/util/Locale;)V", "jc_mf_init_locale", "void", "i64", "i64")
	textInst(mfCls, "setLocale", "(Ljava/util/Locale;)V", "jc_mf_setLocale", "void", "i64")
	textInst(mfCls, "getLocale", "()Ljava/util/Locale;", "jc_mf_getLocale", "i64")
	textInst(mfCls, "applyPattern", "(Ljava/lang/String;)V", "jc_mf_applyPattern", "void", "i64")
	textInst(mfCls, "toPattern", "()Ljava/lang/String;", "jc_mf_toPattern", "i64")
	textInst(mfCls, "setFormatsByArgumentIndex", "([Ljava/text/Format;)V", "jc_mf_setFormatsByArgumentIndex", "void", "i64")
	textInst(mfCls, "getFormatsByArgumentIndex", "()[Ljava/text/Format;", "jc_mf_getFormatsByArgumentIndex", "i64")
	textInst(mfCls, "setFormats", "([Ljava/text/Format;)V", "jc_mf_setFormats", "void", "i64")
	textInst(mfCls, "getFormats", "()[Ljava/text/Format;", "jc_mf_getFormats", "i64")
	textInst(mfCls, "setFormatByArgumentIndex", "(ILjava/text/Format;)V", "jc_mf_setFormatByArgumentIndex", "void", "i32", "i64")
	textInst(mfCls, "setFormat", "(ILjava/text/Format;)V", "jc_mf_setFormat", "void", "i32", "i64")
	textInst(mfCls, "format", "([Ljava/lang/Object;Ljava/lang/StringBuffer;Ljava/text/FieldPosition;)Ljava/lang/StringBuffer;", "jc_mf_format_array_sb", "i64", "i64", "i64", "i64")
	textInst(mfCls, "format", "(Ljava/lang/Object;Ljava/lang/StringBuffer;Ljava/text/FieldPosition;)Ljava/lang/StringBuffer;", "jc_mf_format_obj_sb", "i64", "i64", "i64", "i64")
	textStat(mfCls, "format", "(Ljava/lang/String;[Ljava/lang/Object;)Ljava/lang/String;", "jc_mf_format_static", "i64", "i64", "i64")
	textInst(mfCls, "formatToCharacterIterator", "(Ljava/lang/Object;)Ljava/text/AttributedCharacterIterator;", "jc_mf_formatToCharacterIterator", "i64", "i64")
	textInst(mfCls, "parse", "(Ljava/lang/String;Ljava/text/ParsePosition;)[Ljava/lang/Object;", "jc_mf_parse_array_pp", "i64", "i64", "i64")
	textInst(mfCls, "parse", "(Ljava/lang/String;)[Ljava/lang/Object;", "jc_mf_parse_array_str", "i64", "i64")
	textInst(mfCls, "parseObject", "(Ljava/lang/String;Ljava/text/ParsePosition;)Ljava/lang/Object;", "jc_mf_parse_obj_pp", "i64", "i64", "i64")
	textInst(mfCls, "clone", "()Ljava/lang/Object;", "jc_mf_clone", "i64")
	textInst(mfCls, "equals", "(Ljava/lang/Object;)Z", "jc_mf_equals", "i32", "i64")
	textInst(mfCls, "hashCode", "()I", "jc_mf_hashCode", "i32")

	add("java/util/Locale", "getDefault", "()Ljava/util/Locale;", &Intrinsic{Sym: "jc_locale_getDefault", Ret: "i64", Requires: []string{"java/util/Locale"}})
	add("java/util/Locale", "getDefault", "(Ljava/util/Locale$Category;)Ljava/util/Locale;", &Intrinsic{Sym: "jc_locale_getDefault_cat", Ret: "i64", Params: []string{"i64"}, Requires: []string{"java/util/Locale"}})
	add("java/util/Locale", "setDefault", "(Ljava/util/Locale;)V", &Intrinsic{Sym: "jc_locale_setDefault", Ret: "void", Params: []string{"i64"}})
	add("java/util/Locale", "setDefault", "(Ljava/util/Locale$Category;Ljava/util/Locale;)V", &Intrinsic{Sym: "jc_locale_setDefault_cat", Ret: "void", Params: []string{"i64", "i64"}})

	// java.time subset.
	timeReq := []string{"java/time/LocalDate", "java/time/LocalTime", "java/time/LocalDateTime",
		"java/time/Instant", "java/time/Duration", "java/time/Month", "java/time/DayOfWeek",
		"java/time/format/DateTimeFormatter", "java/time/DateTimeException",
		"java/time/zone/ZoneRulesException",
		"java/time/format/DateTimeParseException"}
	tstatic := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret, Params: params, Requires: timeReq})
	}
	tinst := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret,
			Params: append([]string{"i64"}, params...), Instance: true, Requires: timeReq})
	}
	ld := func(name, desc, sym, ret string, params ...string) {
		tinst("java/time/LocalDate", name, desc, sym, ret, params...)
	}
	tstatic("java/time/LocalDate", "now", "()Ljava/time/LocalDate;", "jc_localdate_now", "i64")
	tstatic("java/time/LocalDate", "of", "(III)Ljava/time/LocalDate;", "jc_localdate_of", "i64", "i32", "i32", "i32")
	periodReq := append(append([]string{}, timeReq...), "java/time/Period")
	add("java/time/Period", "of", "(III)Ljava/time/Period;", &Intrinsic{Sym: "jc_period_of", Ret: "i64", Params: []string{"i32", "i32", "i32"}, Requires: periodReq})
	add("java/time/Period", "between", "(Ljava/time/LocalDate;Ljava/time/LocalDate;)Ljava/time/Period;",
		&Intrinsic{Sym: "jc_period_between", Ret: "i64", Params: []string{"i64", "i64"}, Requires: periodReq})
	add("java/time/Period", "ofYears", "(I)Ljava/time/Period;", &Intrinsic{Sym: "jc_period_of_years", Ret: "i64", Params: []string{"i32"}, Requires: periodReq})
	add("java/time/Period", "ofMonths", "(I)Ljava/time/Period;", &Intrinsic{Sym: "jc_period_of_months", Ret: "i64", Params: []string{"i32"}, Requires: periodReq})
	add("java/time/Period", "ofWeeks", "(I)Ljava/time/Period;", &Intrinsic{Sym: "jc_period_of_weeks", Ret: "i64", Params: []string{"i32"}, Requires: periodReq})
	add("java/time/Period", "ofDays", "(I)Ljava/time/Period;", &Intrinsic{Sym: "jc_period_of_days", Ret: "i64", Params: []string{"i32"}, Requires: periodReq})
	add("java/time/Period", "getYears", "()I", &Intrinsic{Sym: "jc_period_getYears", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/time/Period", "getMonths", "()I", &Intrinsic{Sym: "jc_period_getMonths", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/time/Period", "getDays", "()I", &Intrinsic{Sym: "jc_period_getDays", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/time/Period", "normalized", "()Ljava/time/Period;", &Intrinsic{Sym: "jc_period_normalized", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/time/Period", "plus", "(Ljava/time/temporal/TemporalAmount;)Ljava/time/Period;",
		&Intrinsic{Sym: "jc_period_plus", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true})
	add("java/time/Period", "minus", "(Ljava/time/temporal/TemporalAmount;)Ljava/time/Period;",
		&Intrinsic{Sym: "jc_period_minus", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true})
	add("java/time/Period", "multipliedBy", "(I)Ljava/time/Period;",
		&Intrinsic{Sym: "jc_period_multipliedBy", Ret: "i64", Params: []string{"i64", "i32"}, Instance: true})
	add("java/time/Period", "negated", "()Ljava/time/Period;", &Intrinsic{Sym: "jc_period_negated", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/time/Period", "isZero", "()Z", &Intrinsic{Sym: "jc_period_isZero", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/time/Period", "isNegative", "()Z", &Intrinsic{Sym: "jc_period_isNegative", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/time/Period", "toString", "()Ljava/lang/String;", &Intrinsic{Sym: "jc_period_toString", Ret: "i64", Params: []string{"i64"}, Instance: true})
	for _, desc := range []string{"(Ljava/time/temporal/TemporalAmount;)Ljava/time/LocalDate;"} {
		add("java/time/LocalDate", "plus", desc, &Intrinsic{Sym: "jc_localdate_plus_period", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: periodReq})
		add("java/time/LocalDate", "minus", desc, &Intrinsic{Sym: "jc_localdate_minus_period", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: periodReq})
	}
	staticKinds["java/time/Period.ZERO"] = "period_zero"
	add("java/time/YearMonth", "of", "(II)Ljava/time/YearMonth;", &Intrinsic{Sym: "jc_yearmonth_of", Ret: "i64", Params: []string{"i32", "i32"}, Requires: timeReq})
	add("java/time/YearMonth", "getYear", "()I", &Intrinsic{Sym: "jc_yearmonth_getYear", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/time/YearMonth", "getMonthValue", "()I", &Intrinsic{Sym: "jc_yearmonth_getMonthValue", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/time/YearMonth", "getMonth", "()Ljava/time/Month;", &Intrinsic{Sym: "jc_yearmonth_getMonth", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/time/YearMonth", "lengthOfMonth", "()I", &Intrinsic{Sym: "jc_yearmonth_lengthOfMonth", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/time/YearMonth", "isLeapYear", "()Z", &Intrinsic{Sym: "jc_yearmonth_isLeapYear", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/time/YearMonth", "atDay", "(I)Ljava/time/LocalDate;", &Intrinsic{Sym: "jc_yearmonth_atDay", Ret: "i64", Params: []string{"i64", "i32"}, Instance: true})
	add("java/time/YearMonth", "atEndOfMonth", "()Ljava/time/LocalDate;", &Intrinsic{Sym: "jc_yearmonth_atEndOfMonth", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/time/YearMonth", "plusYears", "(J)Ljava/time/YearMonth;", &Intrinsic{Sym: "jc_yearmonth_plusYears", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true})
	add("java/time/YearMonth", "plusMonths", "(J)Ljava/time/YearMonth;", &Intrinsic{Sym: "jc_yearmonth_plusMonths", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true})
	add("java/time/YearMonth", "minusYears", "(J)Ljava/time/YearMonth;", &Intrinsic{Sym: "jc_yearmonth_minusYears", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true})
	add("java/time/YearMonth", "minusMonths", "(J)Ljava/time/YearMonth;", &Intrinsic{Sym: "jc_yearmonth_minusMonths", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true})
	add("java/time/YearMonth", "isBefore", "(Ljava/time/YearMonth;)Z", &Intrinsic{Sym: "jc_yearmonth_isBefore", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})
	add("java/time/YearMonth", "isAfter", "(Ljava/time/YearMonth;)Z", &Intrinsic{Sym: "jc_yearmonth_isAfter", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})
	add("java/time/YearMonth", "compareTo", "(Ljava/time/YearMonth;)I", &Intrinsic{Sym: "jc_yearmonth_compareTo", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})
	add("java/time/YearMonth", "toString", "()Ljava/lang/String;", &Intrinsic{Sym: "jc_yearmonth_toString", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/time/MonthDay", "of", "(II)Ljava/time/MonthDay;", &Intrinsic{Sym: "jc_monthday_of", Ret: "i64", Params: []string{"i32", "i32"}, Requires: timeReq})
	add("java/time/MonthDay", "of", "(Ljava/time/Month;I)Ljava/time/MonthDay;", &Intrinsic{Sym: "jc_monthday_of_month", Ret: "i64", Params: []string{"i64", "i32"}, Requires: timeReq})
	add("java/time/YearMonth", "of", "(ILjava/time/Month;)Ljava/time/YearMonth;", &Intrinsic{Sym: "jc_yearmonth_of_month", Ret: "i64", Params: []string{"i32", "i64"}, Requires: timeReq})
	add("java/time/MonthDay", "getMonthValue", "()I", &Intrinsic{Sym: "jc_monthday_getMonthValue", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/time/MonthDay", "getDayOfMonth", "()I", &Intrinsic{Sym: "jc_monthday_getDayOfMonth", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/time/MonthDay", "getMonth", "()Ljava/time/Month;", &Intrinsic{Sym: "jc_monthday_getMonth", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/time/MonthDay", "atYear", "(I)Ljava/time/LocalDate;", &Intrinsic{Sym: "jc_monthday_atYear", Ret: "i64", Params: []string{"i64", "i32"}, Instance: true})
	add("java/time/MonthDay", "isValidYear", "(I)Z", &Intrinsic{Sym: "jc_monthday_isValidYear", Ret: "i32", Params: []string{"i64", "i32"}, Instance: true})
	add("java/time/MonthDay", "compareTo", "(Ljava/time/MonthDay;)I", &Intrinsic{Sym: "jc_monthday_compareTo", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})
	add("java/time/MonthDay", "toString", "()Ljava/lang/String;", &Intrinsic{Sym: "jc_monthday_toString", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/time/ZoneId", "of", "(Ljava/lang/String;)Ljava/time/ZoneId;", &Intrinsic{Sym: "jc_zone_id_of", Ret: "i64", Params: []string{"i64"}, Requires: timeReq})
	zoneDefaultReq := append(append([]string{}, timeReq...), "java/util/TimeZone")
	add("java/time/ZoneId", "systemDefault", "()Ljava/time/ZoneId;", &Intrinsic{Sym: "jc_zone_system_default", Ret: "i64", Requires: zoneDefaultReq})
	add("java/time/ZoneId", "getId", "()Ljava/lang/String;", &Intrinsic{Sym: "jc_zone_get_id", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/time/ZoneId", "toString", "()Ljava/lang/String;", &Intrinsic{Sym: "jc_zone_get_id", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/time/ZoneId", "equals", "(Ljava/lang/Object;)Z", &Intrinsic{Sym: "jc_zone_equal", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})
	add("java/time/ZoneOffset", "of", "(Ljava/lang/String;)Ljava/time/ZoneOffset;", &Intrinsic{Sym: "jc_zoneoffset_of", Ret: "i64", Params: []string{"i64"}, Requires: timeReq})
	add("java/time/ZoneOffset", "ofHours", "(I)Ljava/time/ZoneOffset;", &Intrinsic{Sym: "jc_zoneoffset_of_hours", Ret: "i64", Params: []string{"i32"}, Requires: timeReq})
	add("java/time/ZoneOffset", "ofHoursMinutes", "(II)Ljava/time/ZoneOffset;", &Intrinsic{Sym: "jc_zoneoffset_of_hours_minutes", Ret: "i64", Params: []string{"i32", "i32"}, Requires: timeReq})
	add("java/time/ZoneOffset", "getTotalSeconds", "()I", &Intrinsic{Sym: "jc_zone_get_offset", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/time/ZoneOffset", "getId", "()Ljava/lang/String;", &Intrinsic{Sym: "jc_zone_get_id", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/time/ZoneOffset", "toString", "()Ljava/lang/String;", &Intrinsic{Sym: "jc_zone_get_id", Ret: "i64", Params: []string{"i64"}, Instance: true})
	staticKinds["java/time/ZoneOffset.UTC"] = "zone_utc"
	add("java/time/ZonedDateTime", "of", "(Ljava/time/LocalDate;Ljava/time/LocalTime;Ljava/time/ZoneId;)Ljava/time/ZonedDateTime;",
		&Intrinsic{Sym: "jc_zoned_of_date_time", Ret: "i64", Params: []string{"i64", "i64", "i64"}, Requires: timeReq})
	add("java/time/ZonedDateTime", "of", "(Ljava/time/LocalDateTime;Ljava/time/ZoneId;)Ljava/time/ZonedDateTime;",
		&Intrinsic{Sym: "jc_zoned_of_lt", Ret: "i64", Params: []string{"i64", "i64"}, Requires: timeReq})
	add("java/time/ZonedDateTime", "ofInstant", "(Ljava/time/Instant;Ljava/time/ZoneId;)Ljava/time/ZonedDateTime;",
		&Intrinsic{Sym: "jc_zoned_of_instant", Ret: "i64", Params: []string{"i64", "i64"}, Requires: timeReq})
	add("java/time/LocalDateTime", "atZone", "(Ljava/time/ZoneId;)Ljava/time/ZonedDateTime;",
		&Intrinsic{Sym: "jc_localdatetime_at_zone", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: timeReq})
	add("java/time/Instant", "atZone", "(Ljava/time/ZoneId;)Ljava/time/ZonedDateTime;",
		&Intrinsic{Sym: "jc_zoned_of_instant", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: timeReq})
	for _, m := range []struct{ name, desc, sym, ret string }{
		{"toLocalDate", "()Ljava/time/LocalDate;", "jc_zoned_to_local_date", "i64"},
		{"toLocalTime", "()Ljava/time/LocalTime;", "jc_zoned_to_local_time", "i64"},
		{"toLocalDateTime", "()Ljava/time/LocalDateTime;", "jc_zoned_to_local_datetime", "i64"},
		{"getOffset", "()Ljava/time/ZoneOffset;", "jc_zoned_get_offset", "i64"},
		{"getZone", "()Ljava/time/ZoneId;", "jc_zoned_get_zone", "i64"},
		{"getYear", "()I", "jc_zoned_get_year", "i32"},
		{"getMonthValue", "()I", "jc_zoned_get_month", "i32"},
		{"getDayOfMonth", "()I", "jc_zoned_get_day", "i32"},
		{"getHour", "()I", "jc_zoned_get_hour", "i32"},
		{"getMinute", "()I", "jc_zoned_get_minute", "i32"},
		{"getSecond", "()I", "jc_zoned_get_second", "i32"},
		{"toInstant", "()Ljava/time/Instant;", "jc_zoned_to_instant", "i64"},
		{"toEpochSecond", "()J", "jc_zoned_to_epoch_second", "i64"},
		{"withZoneSameInstant", "(Ljava/time/ZoneId;)Ljava/time/ZonedDateTime;", "jc_zoned_with_zone_same_instant", "i64"},
		{"plusDays", "(J)Ljava/time/ZonedDateTime;", "jc_zoned_plus_days", "i64"},
		{"plusHours", "(J)Ljava/time/ZonedDateTime;", "jc_zoned_plus_hours", "i64"},
		{"plusMonths", "(J)Ljava/time/ZonedDateTime;", "jc_zoned_plus_months", "i64"},
		{"withEarlierOffsetAtOverlap", "()Ljava/time/ZonedDateTime;", "jc_zoned_with_earlier_offset", "i64"},
		{"withLaterOffsetAtOverlap", "()Ljava/time/ZonedDateTime;", "jc_zoned_with_later_offset", "i64"},
		{"toString", "()Ljava/lang/String;", "jc_zoned_toString", "i64"},
	} {
		params := []string{"i64"}
		if m.desc == "(J)Ljava/time/ZonedDateTime;" || m.desc == "(Ljava/time/ZoneId;)Ljava/time/ZonedDateTime;" {
			params = append(params, "i64")
		}
		add("java/time/ZonedDateTime", m.name, m.desc, &Intrinsic{Sym: m.sym, Ret: m.ret, Params: params, Instance: true, Requires: timeReq})
	}
	tstatic("java/time/LocalDate", "ofEpochDay", "(J)Ljava/time/LocalDate;", "jc_localdate_of_epoch", "i64", "i64")
	tstatic("java/time/LocalDate", "parse", "(Ljava/lang/CharSequence;)Ljava/time/LocalDate;", "jc_localdate_parse", "i64", "i64")
	ld("toEpochDay", "()J", "jc_localdate_toEpochDay", "i64")
	ld("getYear", "()I", "jc_localdate_getYear", "i32")
	ld("getMonthValue", "()I", "jc_localdate_getMonthValue", "i32")
	ld("getDayOfMonth", "()I", "jc_localdate_getDayOfMonth", "i32")
	ld("getDayOfYear", "()I", "jc_localdate_getDayOfYear", "i32")
	ld("getMonth", "()Ljava/time/Month;", "jc_localdate_getMonth", "i64")
	ld("getDayOfWeek", "()Ljava/time/DayOfWeek;", "jc_localdate_getDayOfWeekEnum", "i64")
	ld("lengthOfMonth", "()I", "jc_localdate_lengthOfMonth", "i32")
	ld("isLeapYear", "()Z", "jc_localdate_isLeapYear", "i32")
	ld("plusDays", "(J)Ljava/time/LocalDate;", "jc_localdate_plusDays", "i64", "i64")
	ld("plusWeeks", "(J)Ljava/time/LocalDate;", "jc_localdate_plusWeeks", "i64", "i64")
	ld("plusMonths", "(J)Ljava/time/LocalDate;", "jc_localdate_plusMonths", "i64", "i64")
	ld("plusYears", "(J)Ljava/time/LocalDate;", "jc_localdate_plusYears", "i64", "i64")
	ld("minusDays", "(J)Ljava/time/LocalDate;", "jc_localdate_minusDays", "i64", "i64")
	ld("minusWeeks", "(J)Ljava/time/LocalDate;", "jc_localdate_plusWeeks", "i64", "i64")
	ld("minusMonths", "(J)Ljava/time/LocalDate;", "jc_localdate_minusMonths", "i64", "i64")
	ld("minusYears", "(J)Ljava/time/LocalDate;", "jc_localdate_minusYears", "i64", "i64")
	ld("withYear", "(I)Ljava/time/LocalDate;", "jc_localdate_withYear", "i64", "i32")
	ld("withMonth", "(I)Ljava/time/LocalDate;", "jc_localdate_withMonth", "i64", "i32")
	ld("withDayOfMonth", "(I)Ljava/time/LocalDate;", "jc_localdate_withDayOfMonth", "i64", "i32")
	ld("isBefore", "(Ljava/time/LocalDate;)Z", "jc_localdate_isBefore", "i32", "i64")
	ld("isAfter", "(Ljava/time/LocalDate;)Z", "jc_localdate_isAfter", "i32", "i64")
	ld("isEqual", "(Ljava/time/LocalDate;)Z", "jc_localdate_isEqual", "i32", "i64")
	ld("compareTo", "(Ljava/time/LocalDate;)I", "jc_localdate_compareTo", "i32", "i64")
	ld("compareTo", "(Ljava/time/chrono/ChronoLocalDate;)I", "jc_localdate_compareTo", "i32", "i64")
	ld("isBefore", "(Ljava/time/chrono/ChronoLocalDate;)Z", "jc_localdate_isBefore", "i32", "i64")
	ld("isAfter", "(Ljava/time/chrono/ChronoLocalDate;)Z", "jc_localdate_isAfter", "i32", "i64")
	ld("isEqual", "(Ljava/time/chrono/ChronoLocalDate;)Z", "jc_localdate_isEqual", "i32", "i64")
	ld("equals", "(Ljava/lang/Object;)Z", "jc_localdate_equals", "i32", "i64")
	ld("hashCode", "()I", "jc_localdate_hashCode", "i32")
	ld("toString", "()Ljava/lang/String;", "jc_localdate_toString", "i64")
	ld("atStartOfDay", "()Ljava/time/LocalDateTime;", "jc_localdate_atStartOfDay", "i64")
	ld("atTime", "(Ljava/time/LocalTime;)Ljava/time/LocalDateTime;", "jc_localdate_atTime", "i64", "i64")
	ld("atTime", "(II)Ljava/time/LocalDateTime;", "jc_localdate_atTime_hm", "i64", "i32", "i32")
	ld("atTime", "(III)Ljava/time/LocalDateTime;", "jc_localdate_atTime_hms", "i64", "i32", "i32", "i32")
	ld("format", "(Ljava/time/format/DateTimeFormatter;)Ljava/lang/String;", "jc_localdate_format", "i64", "i64")

	lt := func(name, desc, sym, ret string, params ...string) {
		tinst("java/time/LocalTime", name, desc, sym, ret, params...)
	}
	tstatic("java/time/LocalTime", "now", "()Ljava/time/LocalTime;", "jc_localtime_now", "i64")
	tstatic("java/time/LocalTime", "of", "(II)Ljava/time/LocalTime;", "jc_localtime_of_hm", "i64", "i32", "i32")
	tstatic("java/time/LocalTime", "of", "(III)Ljava/time/LocalTime;", "jc_localtime_of_hms", "i64", "i32", "i32", "i32")
	tstatic("java/time/LocalTime", "of", "(IIII)Ljava/time/LocalTime;", "jc_localtime_of_hmsn", "i64", "i32", "i32", "i32", "i32")
	tstatic("java/time/LocalTime", "ofNanoOfDay", "(J)Ljava/time/LocalTime;", "jc_localtime_ofNanoOfDay", "i64", "i64")
	tstatic("java/time/LocalTime", "parse", "(Ljava/lang/CharSequence;)Ljava/time/LocalTime;", "jc_localtime_parse", "i64", "i64")
	lt("toNanoOfDay", "()J", "jc_localtime_toNanoOfDay", "i64")
	lt("getHour", "()I", "jc_localtime_getHour", "i32")
	lt("getMinute", "()I", "jc_localtime_getMinute", "i32")
	lt("getSecond", "()I", "jc_localtime_getSecond", "i32")
	lt("getNano", "()I", "jc_localtime_getNano", "i32")
	lt("plusHours", "(J)Ljava/time/LocalTime;", "jc_localtime_plusHours", "i64", "i64")
	lt("plusMinutes", "(J)Ljava/time/LocalTime;", "jc_localtime_plusMinutes", "i64", "i64")
	lt("plusSeconds", "(J)Ljava/time/LocalTime;", "jc_localtime_plusSeconds", "i64", "i64")
	lt("plusNanos", "(J)Ljava/time/LocalTime;", "jc_localtime_plusNanos", "i64", "i64")
	lt("minusHours", "(J)Ljava/time/LocalTime;", "jc_localtime_minusHours", "i64", "i64")
	lt("minusMinutes", "(J)Ljava/time/LocalTime;", "jc_localtime_minusMinutes", "i64", "i64")
	lt("minusSeconds", "(J)Ljava/time/LocalTime;", "jc_localtime_minusSeconds", "i64", "i64")
	lt("isBefore", "(Ljava/time/LocalTime;)Z", "jc_localtime_isBefore", "i32", "i64")
	lt("isAfter", "(Ljava/time/LocalTime;)Z", "jc_localtime_isAfter", "i32", "i64")
	lt("compareTo", "(Ljava/time/LocalTime;)I", "jc_localtime_compareTo", "i32", "i64")
	lt("equals", "(Ljava/lang/Object;)Z", "jc_localtime_equals", "i32", "i64")
	lt("hashCode", "()I", "jc_localtime_hashCode", "i32")
	lt("toString", "()Ljava/lang/String;", "jc_localtime_toString", "i64")
	lt("format", "(Ljava/time/format/DateTimeFormatter;)Ljava/lang/String;", "jc_localtime_format", "i64", "i64")

	ldt := func(name, desc, sym, ret string, params ...string) {
		tinst("java/time/LocalDateTime", name, desc, sym, ret, params...)
	}
	tstatic("java/time/LocalDateTime", "now", "()Ljava/time/LocalDateTime;", "jc_localdatetime_now", "i64")
	tstatic("java/time/LocalDateTime", "of", "(Ljava/time/LocalDate;Ljava/time/LocalTime;)Ljava/time/LocalDateTime;", "jc_localdatetime_of", "i64", "i64", "i64")
	tstatic("java/time/LocalDateTime", "of", "(IIIII)Ljava/time/LocalDateTime;", "jc_localdatetime_of_5", "i64", "i32", "i32", "i32", "i32", "i32")
	tstatic("java/time/LocalDateTime", "of", "(IIIIII)Ljava/time/LocalDateTime;", "jc_localdatetime_of_6", "i64", "i32", "i32", "i32", "i32", "i32", "i32")
	tstatic("java/time/LocalDateTime", "of", "(IIIIIII)Ljava/time/LocalDateTime;", "jc_localdatetime_of_8", "i64", "i32", "i32", "i32", "i32", "i32", "i32", "i32")
	tstatic("java/time/LocalDateTime", "parse", "(Ljava/lang/CharSequence;)Ljava/time/LocalDateTime;", "jc_localdatetime_parse", "i64", "i64")
	ldt("toLocalDate", "()Ljava/time/LocalDate;", "jc_localdatetime_toLocalDate", "i64")
	ldt("toLocalTime", "()Ljava/time/LocalTime;", "jc_localdatetime_toLocalTime", "i64")
	ldt("getYear", "()I", "jc_localdatetime_getYear", "i32")
	ldt("getMonthValue", "()I", "jc_localdatetime_getMonthValue", "i32")
	ldt("getDayOfMonth", "()I", "jc_localdatetime_getDayOfMonth", "i32")
	ldt("getDayOfWeek", "()Ljava/time/DayOfWeek;", "jc_localdatetime_getDayOfWeekEnum", "i64")
	ldt("getHour", "()I", "jc_localdatetime_getHour", "i32")
	ldt("getMinute", "()I", "jc_localdatetime_getMinute", "i32")
	ldt("getSecond", "()I", "jc_localdatetime_getSecond", "i32")
	ldt("getNano", "()I", "jc_localdatetime_getNano", "i32")
	ldt("plusDays", "(J)Ljava/time/LocalDateTime;", "jc_localdatetime_plusDays", "i64", "i64")
	ldt("plusWeeks", "(J)Ljava/time/LocalDateTime;", "jc_localdatetime_plusWeeks", "i64", "i64")
	ldt("minusDays", "(J)Ljava/time/LocalDateTime;", "jc_localdatetime_minusDays", "i64", "i64")
	ldt("plusHours", "(J)Ljava/time/LocalDateTime;", "jc_localdatetime_plusHours", "i64", "i64")
	ldt("plusMinutes", "(J)Ljava/time/LocalDateTime;", "jc_localdatetime_plusMinutes", "i64", "i64")
	ldt("plusSeconds", "(J)Ljava/time/LocalDateTime;", "jc_localdatetime_plusSeconds", "i64", "i64")
	ldt("minusHours", "(J)Ljava/time/LocalDateTime;", "jc_localdatetime_minusHours", "i64", "i64")
	ldt("isBefore", "(Ljava/time/LocalDateTime;)Z", "jc_localdatetime_isBefore", "i32", "i64")
	ldt("isAfter", "(Ljava/time/LocalDateTime;)Z", "jc_localdatetime_isAfter", "i32", "i64")
	ldt("isBefore", "(Ljava/time/chrono/ChronoLocalDateTime;)Z", "jc_localdatetime_isBefore", "i32", "i64")
	ldt("isAfter", "(Ljava/time/chrono/ChronoLocalDateTime;)Z", "jc_localdatetime_isAfter", "i32", "i64")
	ldt("compareTo", "(Ljava/time/LocalDateTime;)I", "jc_localdatetime_compareTo", "i32", "i64")
	ldt("compareTo", "(Ljava/time/chrono/ChronoLocalDateTime;)I", "jc_localdatetime_compareTo", "i32", "i64")
	ldt("equals", "(Ljava/lang/Object;)Z", "jc_localdatetime_equals", "i32", "i64")
	ldt("toString", "()Ljava/lang/String;", "jc_localdatetime_toString", "i64")
	ldt("format", "(Ljava/time/format/DateTimeFormatter;)Ljava/lang/String;", "jc_localdatetime_format", "i64", "i64")

	inst := func(name, desc, sym, ret string, params ...string) {
		tinst("java/time/Instant", name, desc, sym, ret, params...)
	}
	tstatic("java/time/Instant", "now", "()Ljava/time/Instant;", "jc_instant_now", "i64")
	tstatic("java/time/Instant", "ofEpochSecond", "(J)Ljava/time/Instant;", "jc_instant_ofEpochSecond", "i64", "i64")
	tstatic("java/time/Instant", "ofEpochSecond", "(JJ)Ljava/time/Instant;", "jc_instant_ofEpochSecondNano", "i64", "i64", "i64")
	tstatic("java/time/Instant", "ofEpochMilli", "(J)Ljava/time/Instant;", "jc_instant_ofEpochMilli", "i64", "i64")
	tstatic("java/time/Instant", "parse", "(Ljava/lang/CharSequence;)Ljava/time/Instant;", "jc_instant_parse", "i64", "i64")
	inst("getEpochSecond", "()J", "jc_instant_getEpochSecond", "i64")
	inst("getNano", "()I", "jc_instant_getNano", "i32")
	inst("toEpochMilli", "()J", "jc_instant_toEpochMilli", "i64")
	inst("plusSeconds", "(J)Ljava/time/Instant;", "jc_instant_plusSeconds", "i64", "i64")
	inst("plusMillis", "(J)Ljava/time/Instant;", "jc_instant_plusMillis", "i64", "i64")
	inst("minusSeconds", "(J)Ljava/time/Instant;", "jc_instant_minusSeconds", "i64", "i64")
	inst("minusMillis", "(J)Ljava/time/Instant;", "jc_instant_minusMillis", "i64", "i64")
	inst("isBefore", "(Ljava/time/Instant;)Z", "jc_instant_isBefore", "i32", "i64")
	inst("isAfter", "(Ljava/time/Instant;)Z", "jc_instant_isAfter", "i32", "i64")
	inst("compareTo", "(Ljava/time/Instant;)I", "jc_instant_compareTo", "i32", "i64")
	inst("equals", "(Ljava/lang/Object;)Z", "jc_instant_equals", "i32", "i64")
	inst("toString", "()Ljava/lang/String;", "jc_instant_toString", "i64")
	inst("format", "(Ljava/time/format/DateTimeFormatter;)Ljava/lang/String;", "jc_instant_format", "i64", "i64")

	dur := func(name, desc, sym, ret string, params ...string) {
		tinst("java/time/Duration", name, desc, sym, ret, params...)
	}
	tstatic("java/time/Duration", "ofSeconds", "(J)Ljava/time/Duration;", "jc_duration_ofSeconds", "i64", "i64")
	tstatic("java/time/Duration", "ofMillis", "(J)Ljava/time/Duration;", "jc_duration_ofMillis", "i64", "i64")
	tstatic("java/time/Duration", "ofMinutes", "(J)Ljava/time/Duration;", "jc_duration_ofMinutes", "i64", "i64")
	tstatic("java/time/Duration", "ofHours", "(J)Ljava/time/Duration;", "jc_duration_ofHours", "i64", "i64")
	tstatic("java/time/Duration", "ofDays", "(J)Ljava/time/Duration;", "jc_duration_ofDays", "i64", "i64")
	dur("getSeconds", "()J", "jc_duration_getSeconds", "i64")
	dur("getNano", "()I", "jc_duration_getNano", "i32")
	dur("toMillis", "()J", "jc_duration_toMillis", "i64")
	dur("toSeconds", "()J", "jc_duration_toSeconds", "i64")
	dur("plusSeconds", "(J)Ljava/time/Duration;", "jc_duration_plusSeconds", "i64", "i64")
	dur("plusMillis", "(J)Ljava/time/Duration;", "jc_duration_plusMillis", "i64", "i64")
	dur("plusMinutes", "(J)Ljava/time/Duration;", "jc_duration_plusMinutes", "i64", "i64")
	dur("plusHours", "(J)Ljava/time/Duration;", "jc_duration_plusHours", "i64", "i64")
	dur("minusSeconds", "(J)Ljava/time/Duration;", "jc_duration_minusSeconds", "i64", "i64")
	dur("minusMillis", "(J)Ljava/time/Duration;", "jc_duration_minusMillis", "i64", "i64")
	dur("isZero", "()Z", "jc_duration_isZero", "i32")
	dur("isNegative", "()Z", "jc_duration_isNegative", "i32")
	dur("compareTo", "(Ljava/time/Duration;)I", "jc_duration_compareTo", "i32", "i64")
	dur("equals", "(Ljava/lang/Object;)Z", "jc_duration_equals", "i32", "i64")
	dur("toString", "()Ljava/lang/String;", "jc_duration_toString", "i64")

	tinst("java/time/Month", "getValue", "()I", "jc_month_getValue", "i32")
	tinst("java/time/Month", "name", "()Ljava/lang/String;", "jc_month_name", "i64")
	tinst("java/time/Month", "toString", "()Ljava/lang/String;", "jc_month_name", "i64")
	tinst("java/time/Month", "compareTo", "(Ljava/time/Month;)I", "jc_month_compareTo", "i32", "i64")
	tinst("java/time/DayOfWeek", "getValue", "()I", "jc_dow_getValue", "i32")
	tinst("java/time/DayOfWeek", "name", "()Ljava/lang/String;", "jc_dow_name", "i64")
	tinst("java/time/DayOfWeek", "toString", "()Ljava/lang/String;", "jc_dow_name", "i64")
	tinst("java/time/DayOfWeek", "compareTo", "(Ljava/time/DayOfWeek;)I", "jc_dow_compareTo", "i32", "i64")

	tstatic("java/time/format/DateTimeFormatter", "ofPattern", "(Ljava/lang/String;)Ljava/time/format/DateTimeFormatter;", "jc_dtf_ofPattern", "i64", "i64")
	tinst("java/time/format/DateTimeFormatter", "format", "(Ljava/time/temporal/TemporalAccessor;)Ljava/lang/String;", "jc_dtf_format", "i64", "i64")
	tinst("java/time/format/DateTimeFormatter", "toString", "()Ljava/lang/String;", "jc_dtf_toString", "i64")

	// StringBuilder editing beyond append/toString.
	sbe := func(name, desc, sym, ret string, self bool, params ...string) {
		add(sb, name, desc, &Intrinsic{Sym: sym, Ret: ret, Params: params, Instance: true, Self: self})
	}
	sbe("insert", "(ILjava/lang/String;)Ljava/lang/StringBuilder;", "jc_sb_insert_str", "void", true, "i64", "i32", "i64")
	sbe("insert", "(IC)Ljava/lang/StringBuilder;", "jc_sb_insert_char", "void", true, "i64", "i32", "i32")
	sbe("insert", "(ILjava/lang/Object;)Ljava/lang/StringBuilder;", "jc_sb_insert_obj", "void", true, "i64", "i32", "i64")
	sbe("delete", "(II)Ljava/lang/StringBuilder;", "jc_sb_delete_range", "void", true, "i64", "i32", "i32")
	sbe("deleteCharAt", "(I)Ljava/lang/StringBuilder;", "jc_sb_delete_char_at", "void", true, "i64", "i32")
	sbe("replace", "(IILjava/lang/String;)Ljava/lang/StringBuilder;", "jc_sb_replace_range", "void", true, "i64", "i32", "i32", "i64")
	sbe("setCharAt", "(IC)V", "jc_sb_set_char_at", "void", false, "i64", "i32", "i32")
	sbe("charAt", "(I)C", "jc_sb_char_at", "i32", false, "i64", "i32")
	sbe("indexOf", "(Ljava/lang/String;)I", "jc_sb_index_of_str", "i32", false, "i64", "i64")
	sbe("substring", "(I)Ljava/lang/String;", "jc_sb_substring_from", "i64", false, "i64", "i32")
	sbe("substring", "(II)Ljava/lang/String;", "jc_sb_substring", "i64", false, "i64", "i32", "i32")
	sbe("setLength", "(I)V", "jc_sb_set_length", "void", false, "i64", "i32")
	sbe("append", "([C)Ljava/lang/StringBuilder;", "jc_sb_append_chars", "void", true, "i64", "i64")
	sbe("append", "([CII)Ljava/lang/StringBuilder;", "jc_sb_append_chars_range", "void", true, "i64", "i64", "i32", "i32")
	sbe("append", "(Ljava/lang/CharSequence;)Ljava/lang/StringBuilder;", "jc_sb_append_seq", "void", true, "i64", "i64")
	sbe("insert", "(II)Ljava/lang/StringBuilder;", "jc_sb_insert_int", "void", true, "i64", "i32", "i32")
	sbe("insert", "(IJ)Ljava/lang/StringBuilder;", "jc_sb_insert_long", "void", true, "i64", "i32", "i64")
	sbe("indexOf", "(Ljava/lang/String;I)I", "jc_sb_index_of_str_from", "i32", false, "i64", "i64", "i32")
	sbe("lastIndexOf", "(Ljava/lang/String;)I", "jc_sb_last_index_of_str", "i32", false, "i64", "i64")
	sbe("capacity", "()I", "jc_sb_capacity", "i32", false, "i64")
	sbe("ensureCapacity", "(I)V", "jc_sb_ensure_capacity", "void", false, "i64", "i32")
	sbe("codePointAt", "(I)I", "jc_sb_code_point_at", "i32", false, "i64", "i32")
	sbe("trimToSize", "()V", "jc_noop", "void", false, "i64")

	// LinkedList and ArrayDeque share the ArrayList storage layout.
	dequeReq := []string{"java/util/NoSuchElementException", "java/util/Iterator", "java/util/ArrayList"}
	deck := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret, Params: params, Instance: true, Requires: dequeReq})
	}
	// Queue call sites use the runtime dispatchers below, not list intrinsics.
	for _, owner := range []string{"java/util/LinkedList", "java/util/ArrayDeque", "java/util/Deque"} {
		add(owner, "<init>", "()V", &Intrinsic{Sym: "jc_list_init", Ret: "void", Params: []string{"i64"}, Instance: true, Requires: dequeReq})
		add(owner, "<init>", "(I)V", &Intrinsic{Sym: "jc_list_init_cap", Ret: "void", Params: []string{"i64", "i32"}, Instance: true, Requires: dequeReq})
		add(owner, "<init>", "(Ljava/util/Collection;)V", &Intrinsic{Sym: "jc_list_init", Ret: "void", Params: []string{"i64"}, Instance: true, Requires: dequeReq})
		deck(owner, "add", "(Ljava/lang/Object;)Z", "jc_list_add", "i32", "i64", "i64")
		deck(owner, "offer", "(Ljava/lang/Object;)Z", "jc_list_add", "i32", "i64", "i64")
		deck(owner, "addLast", "(Ljava/lang/Object;)V", "jc_list_add", "i32", "i64", "i64")
		deck(owner, "offerLast", "(Ljava/lang/Object;)Z", "jc_list_add", "i32", "i64", "i64")
		deck(owner, "addFirst", "(Ljava/lang/Object;)V", "jc_list_push", "void", "i64", "i64")
		deck(owner, "offerFirst", "(Ljava/lang/Object;)Z", "jc_list_push", "i32", "i64", "i64")
		deck(owner, "push", "(Ljava/lang/Object;)V", "jc_list_push", "void", "i64", "i64")
		deck(owner, "size", "()I", "jc_list_size", "i32", "i64")
		deck(owner, "isEmpty", "()Z", "jc_list_isEmpty", "i32", "i64")
		deck(owner, "clear", "()V", "jc_list_clear", "void", "i64")
		deck(owner, "contains", "(Ljava/lang/Object;)Z", "jc_list_contains", "i32", "i64", "i64")
		deck(owner, "iterator", "()Ljava/util/Iterator;", "jc_list_iterator", "i64", "i64")
		deck(owner, "toString", "()Ljava/lang/String;", "jc_list_to_string", "i64", "i64")
		deck(owner, "remove", "()Ljava/lang/Object;", "jc_list_remove_first", "i64", "i64")
		deck(owner, "remove", "(Ljava/lang/Object;)Z", "jc_list_remove_obj", "i32", "i64", "i64")
		deck(owner, "removeFirst", "()Ljava/lang/Object;", "jc_list_remove_first", "i64", "i64")
		deck(owner, "removeLast", "()Ljava/lang/Object;", "jc_list_remove_last", "i64", "i64")
		deck(owner, "poll", "()Ljava/lang/Object;", "jc_list_poll", "i64", "i64")
		deck(owner, "pollFirst", "()Ljava/lang/Object;", "jc_list_poll", "i64", "i64")
		deck(owner, "pollLast", "()Ljava/lang/Object;", "jc_list_poll_last", "i64", "i64")
		deck(owner, "pop", "()Ljava/lang/Object;", "jc_list_pop", "i64", "i64")
		deck(owner, "peek", "()Ljava/lang/Object;", "jc_list_peek_first", "i64", "i64")
		deck(owner, "peekFirst", "()Ljava/lang/Object;", "jc_list_peek_first", "i64", "i64")
		deck(owner, "peekLast", "()Ljava/lang/Object;", "jc_list_peek_last", "i64", "i64")
		deck(owner, "element", "()Ljava/lang/Object;", "jc_list_get_first", "i64", "i64")
		deck(owner, "getFirst", "()Ljava/lang/Object;", "jc_list_get_first", "i64", "i64")
		deck(owner, "getLast", "()Ljava/lang/Object;", "jc_list_get_last", "i64", "i64")
		deck(owner, "get", "(I)Ljava/lang/Object;", "jc_list_get", "i64", "i64", "i32")
		deck(owner, "set", "(ILjava/lang/Object;)Ljava/lang/Object;", "jc_list_set", "i64", "i64", "i32", "i64")
		deck(owner, "indexOf", "(Ljava/lang/Object;)I", "jc_list_index_of", "i32", "i64", "i64")
		deck(owner, "toArray", "()[Ljava/lang/Object;", "jc_list_to_array", "i64", "i64", "i64")
		deck(owner, "removeFirstOccurrence", "(Ljava/lang/Object;)Z", "jc_list_remove_obj", "i32", "i64", "i64")
	}
	add("java/util/LinkedList", "remove", "(I)Ljava/lang/Object;", &Intrinsic{Sym: "jc_list_remove_at", Ret: "i64", Params: []string{"i64", "i32"}, Instance: true})
	add("java/util/LinkedList", "add", "(ILjava/lang/Object;)V", &Intrinsic{Sym: "jc_list_add_at", Ret: "void", Params: []string{"i64", "i32", "i64"}, Instance: true})

	// Dynamic proxies.
	proxyReq := []string{"java/lang/reflect/Proxy", "java/lang/reflect/InvocationHandler",
		"java/lang/reflect/Method", "java/util/ArrayList", "java/lang/reflect/Method",
		"java/lang/IllegalArgumentException", "java/lang/NullPointerException"}
	add("java/lang/reflect/Proxy", "newProxyInstance", "(Ljava/lang/ClassLoader;[Ljava/lang/Class;Ljava/lang/reflect/InvocationHandler;)Ljava/lang/Object;", &Intrinsic{Sym: "jc_proxy_new_instance", Ret: "i64", Params: []string{"i64", "i64", "i64"}, Requires: proxyReq})
	add("java/lang/reflect/Proxy", "getProxyClass", "(Ljava/lang/ClassLoader;[Ljava/lang/Class;)Ljava/lang/Class;", &Intrinsic{Sym: "jc_proxy_get_proxy_class", Ret: "i64", Params: []string{"i64", "i64"}, Requires: proxyReq})
	add("java/lang/reflect/Proxy", "getInvocationHandler", "(Ljava/lang/Object;)Ljava/lang/reflect/InvocationHandler;", &Intrinsic{Sym: "jc_proxy_get_handler", Ret: "i64", Params: []string{"i64"}, Requires: proxyReq})
	add("java/lang/reflect/Proxy", "isProxyClass", "(Ljava/lang/Class;)Z", &Intrinsic{Sym: "jc_proxy_is_proxy", Ret: "i32", Params: []string{"i64"}, Requires: proxyReq})
	add("java/lang/reflect/InvocationHandler", "invokeDefault", "(Ljava/lang/Object;Ljava/lang/reflect/Method;[Ljava/lang/Object;)Ljava/lang/Object;", &Intrinsic{Sym: "jc_proxy_invoke_default", Ret: "i64", Params: []string{"i64", "i64", "i64"}, Requires: proxyReq})

	// Byte-array, data and buffered streams.
	dataReq := []string{"java/io/ByteArrayOutputStream", "java/io/ByteArrayInputStream",
		"java/io/DataOutputStream", "java/io/DataInputStream",
		"java/io/BufferedInputStream", "java/io/BufferedOutputStream",
		"java/io/InputStream", "java/io/OutputStream", "java/io/EOFException",
		"java/io/IOException"}
	dm := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret,
			Params: append([]string{"i64"}, params...), Instance: true, Requires: dataReq})
	}
	dm("java/io/ByteArrayOutputStream", "<init>", "()V", "jc_baos_init", "void")
	dm("java/io/ByteArrayOutputStream", "<init>", "(I)V", "jc_baos_init", "void", "i32")
	dm("java/io/ByteArrayOutputStream", "write", "(I)V", "jc_baos_write1", "void", "i32")
	add("java/io/ByteArrayOutputStream", "write", "([B)V", &Intrinsic{Sym: "jc_baos_write", Ret: "void", Params: []string{"i64", "i64", "i32", "i32"}, Instance: true, Extra: []string{"i32 0", "i32 -1"}, Requires: dataReq})
	dm("java/io/ByteArrayOutputStream", "write", "([BII)V", "jc_baos_write", "void", "i64", "i32", "i32")
	dm("java/io/ByteArrayOutputStream", "toByteArray", "()[B", "jc_baos_toByteArray", "i64")
	dm("java/io/ByteArrayOutputStream", "size", "()I", "jc_baos_size", "i32")
	dm("java/io/ByteArrayOutputStream", "reset", "()V", "jc_baos_reset", "void")
	dm("java/io/ByteArrayOutputStream", "toString", "()Ljava/lang/String;", "jc_baos_to_string", "i64")
	dm("java/io/ByteArrayOutputStream", "toString", "(Ljava/lang/String;)Ljava/lang/String;", "jc_baos_to_string", "i64", "i64")
	dm("java/io/ByteArrayOutputStream", "writeTo", "(Ljava/io/OutputStream;)V", "jc_baos_writeTo", "void", "i64")
	dm("java/io/ByteArrayOutputStream", "flush", "()V", "jc_noop", "void")
	dm("java/io/ByteArrayOutputStream", "close", "()V", "jc_noop", "void")

	add("java/io/ByteArrayInputStream", "<init>", "([B)V", &Intrinsic{Sym: "jc_bais_init", Ret: "void", Params: []string{"i64", "i64", "i32", "i32"}, Instance: true, Extra: []string{"i32 0", "i32 -1"}, Requires: dataReq})
	dm("java/io/ByteArrayInputStream", "<init>", "([BII)V", "jc_bais_init", "void", "i64", "i32", "i32")
	dm("java/io/ByteArrayInputStream", "read", "()I", "jc_is_read1", "i32")
	dm("java/io/ByteArrayInputStream", "read", "([B)I", "jc_is_read_arr_all", "i32", "i64")
	dm("java/io/ByteArrayInputStream", "read", "([BII)I", "jc_is_read_arr", "i32", "i64", "i32", "i32")
	dm("java/io/ByteArrayInputStream", "available", "()I", "jc_is_available", "i32")
	dm("java/io/ByteArrayInputStream", "skip", "(J)J", "jc_is_skip", "i64", "i64")
	dm("java/io/ByteArrayInputStream", "close", "()V", "jc_is_close", "void")

	dm("java/io/DataOutputStream", "<init>", "(Ljava/io/OutputStream;)V", "jc_dos_init", "void", "i64")
	dm("java/io/DataOutputStream", "write", "(I)V", "jc_dos_write1", "void", "i32")
	add("java/io/DataOutputStream", "write", "([B)V", &Intrinsic{Sym: "jc_dos_write", Ret: "void", Params: []string{"i64", "i64", "i32", "i32"}, Instance: true, Extra: []string{"i32 0", "i32 -1"}, Requires: dataReq})
	dm("java/io/DataOutputStream", "write", "([BII)V", "jc_dos_write", "void", "i64", "i32", "i32")
	dm("java/io/DataOutputStream", "writeBoolean", "(Z)V", "jc_dos_writeBoolean", "void", "i32")
	dm("java/io/DataOutputStream", "writeByte", "(I)V", "jc_dos_writeByte", "void", "i32")
	dm("java/io/DataOutputStream", "writeShort", "(I)V", "jc_dos_writeShort", "void", "i32")
	dm("java/io/DataOutputStream", "writeChar", "(I)V", "jc_dos_writeChar", "void", "i32")
	dm("java/io/DataOutputStream", "writeInt", "(I)V", "jc_dos_writeInt", "void", "i32")
	dm("java/io/DataOutputStream", "writeLong", "(J)V", "jc_dos_writeLong", "void", "i64")
	dm("java/io/DataOutputStream", "writeFloat", "(F)V", "jc_dos_writeFloat", "void", "i64")
	dm("java/io/DataOutputStream", "writeDouble", "(D)V", "jc_dos_writeDouble", "void", "i64")
	dm("java/io/DataOutputStream", "writeUTF", "(Ljava/lang/String;)V", "jc_dos_writeUTF", "void", "i64")
	dm("java/io/DataOutputStream", "flush", "()V", "jc_dos_flush", "void")
	dm("java/io/DataOutputStream", "size", "()I", "jc_dos_size", "i32")
	dm("java/io/DataOutputStream", "close", "()V", "jc_dos_close", "void")

	dm("java/io/DataInputStream", "<init>", "(Ljava/io/InputStream;)V", "jc_dis_init", "void", "i64")
	dm("java/io/DataInputStream", "read", "()I", "jc_dis_read1", "i32")
	dm("java/io/DataInputStream", "read", "([B)I", "jc_dis_read", "i32", "i64", "i32", "i32")
	dm("java/io/DataInputStream", "read", "([BII)I", "jc_dis_read", "i32", "i64", "i32", "i32")
	dm("java/io/DataInputStream", "readBoolean", "()Z", "jc_dis_readBoolean", "i32")
	dm("java/io/DataInputStream", "readByte", "()B", "jc_dis_readByte", "i32")
	dm("java/io/DataInputStream", "readUnsignedByte", "()I", "jc_dis_readUnsignedByte", "i32")
	dm("java/io/DataInputStream", "readShort", "()S", "jc_dis_readShort", "i32")
	dm("java/io/DataInputStream", "readUnsignedShort", "()I", "jc_dis_readUnsignedShort", "i32")
	dm("java/io/DataInputStream", "readChar", "()C", "jc_dis_readChar", "i32")
	dm("java/io/DataInputStream", "readInt", "()I", "jc_dis_readInt", "i32")
	dm("java/io/DataInputStream", "readLong", "()J", "jc_dis_readLong", "i64")
	dm("java/io/DataInputStream", "readFloat", "()F", "jc_dis_readFloat", "i64")
	dm("java/io/DataInputStream", "readDouble", "()D", "jc_dis_readDouble", "i64")
	dm("java/io/DataInputStream", "readFully", "([B)V", "jc_dis_readFully", "void", "i64")
	dm("java/io/DataInputStream", "readUTF", "()Ljava/lang/String;", "jc_dis_readUTF", "i64")
	dm("java/io/DataInputStream", "available", "()I", "jc_dis_available", "i32")
	dm("java/io/DataInputStream", "skipBytes", "(I)I", "jc_dis_skipBytes", "i64", "i64")
	dm("java/io/DataInputStream", "close", "()V", "jc_dis_close", "void")

	dm("java/io/BufferedInputStream", "<init>", "(Ljava/io/InputStream;)V", "jc_buffered_in_init", "void", "i64")
	dm("java/io/BufferedInputStream", "<init>", "(Ljava/io/InputStream;I)V", "jc_buffered_in_init", "void", "i64", "i32")
	dm("java/io/BufferedInputStream", "read", "()I", "jc_is_read1", "i32")
	dm("java/io/BufferedInputStream", "read", "([B)I", "jc_is_read_arr_all", "i32", "i64")
	dm("java/io/BufferedInputStream", "read", "([BII)I", "jc_is_read_arr", "i32", "i64", "i32", "i32")
	dm("java/io/BufferedInputStream", "available", "()I", "jc_is_available", "i32")
	dm("java/io/BufferedInputStream", "skip", "(J)J", "jc_is_skip", "i64", "i64")
	dm("java/io/BufferedInputStream", "close", "()V", "jc_is_close", "void")
	dm("java/io/BufferedOutputStream", "<init>", "(Ljava/io/OutputStream;)V", "jc_buffered_out_init", "void", "i64")
	dm("java/io/BufferedOutputStream", "<init>", "(Ljava/io/OutputStream;I)V", "jc_buffered_out_init", "void", "i64", "i32")
	dm("java/io/BufferedOutputStream", "write", "(I)V", "jc_os_write1", "void", "i32")
	add("java/io/BufferedOutputStream", "write", "([B)V", &Intrinsic{Sym: "jc_os_write_arr", Ret: "void", Params: []string{"i64", "i64", "i32", "i32"}, Instance: true, Extra: []string{"i32 0", "i32 -1"}, Requires: dataReq})
	dm("java/io/BufferedOutputStream", "write", "([BII)V", "jc_os_write_arr", "void", "i64", "i32", "i32")
	dm("java/io/BufferedOutputStream", "flush", "()V", "jc_os_flush", "void")
	dm("java/io/BufferedOutputStream", "close", "()V", "jc_os_close", "void")

	// Blocking queues.
	qReq := []string{"java/util/concurrent/BlockingQueue", "java/util/concurrent/TimeUnit",
		"java/util/Collection", "java/util/Iterator", "java/util/AbstractQueue", "java/util/Queue"}
	bq := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret,
			Params: append([]string{"i64"}, params...), Instance: true, Requires: qReq})
	}
	for _, owner := range []string{"java/util/concurrent/ArrayBlockingQueue", "java/util/concurrent/LinkedBlockingQueue",
		"java/util/concurrent/BlockingQueue", "java/util/concurrent/Queue"} {
		if owner != "java/util/concurrent/BlockingQueue" && owner != "java/util/concurrent/Queue" {
			bq(owner, "<init>", "(I)V", "jc_bq_init", "void", "i32")
			bq(owner, "<init>", "(IZ)V", "jc_bq_init", "void", "i32")
			add(owner, "<init>", "()V", &Intrinsic{Sym: "jc_bq_init", Ret: "void",
				Params: []string{"i64", "i32"}, Extra: []string{"i32 0"}, Instance: true, Requires: qReq})
		}
		bq(owner, "put", "(Ljava/lang/Object;)V", "jc_bq_put", "void", "i64")
		bq(owner, "offer", "(Ljava/lang/Object;)Z", "jc_bq_offer", "i32", "i64")
		bq(owner, "offer", "(Ljava/lang/Object;JLjava/util/concurrent/TimeUnit;)Z", "jc_bq_offer_timeout", "i32", "i64", "i64", "i64")
		bq(owner, "take", "()Ljava/lang/Object;", "jc_bq_take", "i64")
		bq(owner, "poll", "()Ljava/lang/Object;", "jc_bq_poll", "i64")
		bq(owner, "poll", "(JLjava/util/concurrent/TimeUnit;)Ljava/lang/Object;", "jc_bq_poll_timeout", "i64", "i64", "i64")
		bq(owner, "peek", "()Ljava/lang/Object;", "jc_bq_peek", "i64")
		bq(owner, "size", "()I", "jc_bq_size", "i32")
		bq(owner, "remainingCapacity", "()I", "jc_bq_remaining", "i32")
		bq(owner, "isEmpty", "()Z", "jc_bq_isEmpty", "i32")
		bq(owner, "clear", "()V", "jc_bq_clear", "void")
		bq(owner, "contains", "(Ljava/lang/Object;)Z", "jc_bq_contains", "i32", "i64")
		bq(owner, "remove", "(Ljava/lang/Object;)Z", "jc_bq_remove", "i32", "i64")
	}
	for _, owner := range []string{"java/util/concurrent/ArrayBlockingQueue", "java/util/concurrent/LinkedBlockingQueue", "java/util/concurrent/BlockingQueue"} {
		add(owner, "drainTo", "(Ljava/util/Collection;)I", &Intrinsic{Sym: "jc_bq_drainTo", Ret: "i32", Params: []string{"i64", "i64", "i32"}, Extra: []string{"i32 2147483647"}, Instance: true, Requires: qReq})
		bq(owner, "drainTo", "(Ljava/util/Collection;I)I", "jc_bq_drainTo", "i32", "i64", "i32")
	}

	// PriorityBlockingQueue and SynchronousQueue.
	cpReq := []string{"java/util/concurrent/PriorityBlockingQueue", "java/util/concurrent/SynchronousQueue",
		"java/util/Comparator", "java/lang/Comparable", "java/util/AbstractQueue", "java/util/Queue"}
	pbq := func(name, desc, sym, ret string, params ...string) {
		add("java/util/concurrent/PriorityBlockingQueue", name, desc, &Intrinsic{Sym: sym, Ret: ret,
			Params: append([]string{"i64"}, params...), Instance: true, Requires: cpReq})
	}
	add("java/util/concurrent/PriorityBlockingQueue", "<init>", "()V", &Intrinsic{Sym: "jc_pbq_init", Ret: "void",
		Params: []string{"i64"}, Instance: true, Requires: cpReq})
	pbq("<init>", "(I)V", "jc_pbq_init_cap", "void", "i32")
	pbq("<init>", "(ILjava/util/Comparator;)V", "jc_pbq_init_cap_cmp", "void", "i32", "i64")
	pbq("add", "(Ljava/lang/Object;)Z", "jc_pbq_add", "i32", "i64")
	pbq("offer", "(Ljava/lang/Object;)Z", "jc_pbq_add", "i32", "i64")
	pbq("put", "(Ljava/lang/Object;)V", "jc_pbq_add", "void", "i64")
	pbq("take", "()Ljava/lang/Object;", "jc_pbq_take", "i64")
	pbq("poll", "()Ljava/lang/Object;", "jc_pbq_poll", "i64")
	pbq("peek", "()Ljava/lang/Object;", "jc_pbq_peek", "i64")
	pbq("size", "()I", "jc_pbq_size", "i32")
	pbq("isEmpty", "()Z", "jc_pbq_isEmpty", "i32")
	pbq("comparator", "()Ljava/util/Comparator;", "jc_pbq_comparator", "i64")
	pbq("clear", "()V", "jc_pbq_clear", "void")
	pbq("contains", "(Ljava/lang/Object;)Z", "jc_pbq_contains", "i32", "i64")
	pbq("remove", "(Ljava/lang/Object;)Z", "jc_pbq_remove", "i32", "i64")
	sq := func(name, desc, sym, ret string, params ...string) {
		add("java/util/concurrent/SynchronousQueue", name, desc, &Intrinsic{Sym: sym, Ret: ret,
			Params: append([]string{"i64"}, params...), Instance: true, Requires: cpReq})
	}
	add("java/util/concurrent/SynchronousQueue", "<init>", "()V", &Intrinsic{Sym: "jc_sq_init", Ret: "void",
		Params: []string{"i64"}, Instance: true, Requires: cpReq})
	add("java/util/concurrent/SynchronousQueue", "<init>", "(Z)V", &Intrinsic{Sym: "jc_sq_init", Ret: "void",
		Params: []string{"i64", "i32"}, Extra: []string{"i32 0"}, Instance: true, Requires: cpReq})
	sq("put", "(Ljava/lang/Object;)V", "jc_sq_put", "void", "i64")
	sq("take", "()Ljava/lang/Object;", "jc_sq_take", "i64")
	sq("offer", "(Ljava/lang/Object;)Z", "jc_sq_offer", "i32", "i64")
	sq("poll", "()Ljava/lang/Object;", "jc_sq_poll", "i64")
	sq("peek", "()Ljava/lang/Object;", "jc_sq_peek", "i64")
	sq("size", "()I", "jc_sq_size", "i32")
	sq("isEmpty", "()Z", "jc_sq_isEmpty", "i32")
	sq("clear", "()V", "jc_sq_clear", "void")

	// LinkedBlockingDeque.
	dqReq := []string{"java/util/concurrent/BlockingDeque", "java/util/Deque",
		"java/util/Collection", "java/util/Iterator", "java/util/AbstractQueue", "java/util/Queue"}
	dq := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret,
			Params: append([]string{"i64"}, params...), Instance: true, Requires: dqReq})
	}
	add("java/util/concurrent/LinkedBlockingDeque", "<init>", "()V", &Intrinsic{Sym: "jc_dq_init", Ret: "void",
		Params: []string{"i64", "i32"}, Extra: []string{"i32 0"}, Instance: true, Requires: dqReq})
	dq("java/util/concurrent/LinkedBlockingDeque", "<init>", "(I)V", "jc_dq_init", "void", "i32")
	// Not the shared java/util/Deque: ArrayDeque/LinkedList use a different layout.
	for _, owner := range []string{"java/util/concurrent/LinkedBlockingDeque", "java/util/concurrent/BlockingDeque"} {
		dq(owner, "putFirst", "(Ljava/lang/Object;)V", "jc_dq_putFirst", "void", "i64")
		dq(owner, "putLast", "(Ljava/lang/Object;)V", "jc_dq_putLast", "void", "i64")
		dq(owner, "addFirst", "(Ljava/lang/Object;)V", "jc_dq_putFirst", "void", "i64")
		dq(owner, "addLast", "(Ljava/lang/Object;)V", "jc_dq_putLast", "void", "i64")
		dq(owner, "offerFirst", "(Ljava/lang/Object;)Z", "jc_dq_offerFirst", "i32", "i64")
		dq(owner, "offerLast", "(Ljava/lang/Object;)Z", "jc_dq_offerLast", "i32", "i64")
		dq(owner, "takeFirst", "()Ljava/lang/Object;", "jc_dq_takeFirst", "i64")
		dq(owner, "takeLast", "()Ljava/lang/Object;", "jc_dq_takeLast", "i64")
		dq(owner, "pollFirst", "()Ljava/lang/Object;", "jc_dq_pollFirst", "i64")
		dq(owner, "pollLast", "()Ljava/lang/Object;", "jc_dq_pollLast", "i64")
		dq(owner, "peekFirst", "()Ljava/lang/Object;", "jc_dq_peekFirst", "i64")
		dq(owner, "peekLast", "()Ljava/lang/Object;", "jc_dq_peekLast", "i64")
		dq(owner, "size", "()I", "jc_dq_size", "i32")
		dq(owner, "isEmpty", "()Z", "jc_dq_isEmpty", "i32")
		dq(owner, "remainingCapacity", "()I", "jc_dq_remaining", "i32")
		dq(owner, "clear", "()V", "jc_dq_clear", "void")
		dq(owner, "contains", "(Ljava/lang/Object;)Z", "jc_dq_contains", "i32", "i64")
	}

	// Semaphore, CyclicBarrier and Lock.newCondition.
	syncReq := []string{"java/util/concurrent/Semaphore", "java/util/concurrent/CyclicBarrier",
		"java/util/concurrent/locks/Condition", "java/util/concurrent/TimeUnit",
		"java/lang/Runnable", "java/util/concurrent/locks/ReentrantLock",
		"java/util/concurrent/locks/ReentrantLock$Cond"}
	sm := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret,
			Params: append([]string{"i64"}, params...), Instance: true, Requires: syncReq})
	}
	sm("java/util/concurrent/Semaphore", "<init>", "(I)V", "jc_sem_init", "void", "i32")
	sm("java/util/concurrent/Semaphore", "<init>", "(IZ)V", "jc_sem_init", "void", "i32")
	sm("java/util/concurrent/Semaphore", "acquire", "()V", "jc_sem_acquire", "void")
	sm("java/util/concurrent/Semaphore", "acquire", "(I)V", "jc_sem_acquire_n", "void", "i32")
	sm("java/util/concurrent/Semaphore", "tryAcquire", "()Z", "jc_sem_tryAcquire", "i32")
	sm("java/util/concurrent/Semaphore", "tryAcquire", "(JLjava/util/concurrent/TimeUnit;)Z", "jc_sem_tryAcquire_timeout", "i32", "i64", "i64")
	sm("java/util/concurrent/Semaphore", "release", "()V", "jc_sem_release", "void")
	sm("java/util/concurrent/Semaphore", "release", "(I)V", "jc_sem_release_n", "void", "i32")
	sm("java/util/concurrent/Semaphore", "availablePermits", "()I", "jc_sem_available", "i32")
	sm("java/util/concurrent/Semaphore", "drainPermits", "()I", "jc_sem_drain", "i32")
	sm("java/util/concurrent/CyclicBarrier", "<init>", "(I)V", "jc_barrier_init", "void", "i32")
	sm("java/util/concurrent/CyclicBarrier", "<init>", "(ILjava/lang/Runnable;)V", "jc_barrier_init_action", "void", "i32", "i64")
	sm("java/util/concurrent/CyclicBarrier", "await", "()I", "jc_barrier_await", "i32")
	sm("java/util/concurrent/CyclicBarrier", "getParties", "()I", "jc_barrier_parties", "i32")
	sm("java/util/concurrent/CyclicBarrier", "getNumberWaiting", "()I", "jc_barrier_waiting", "i32")
	sm("java/util/concurrent/CyclicBarrier", "reset", "()V", "jc_barrier_reset", "void")
	add("java/util/concurrent/locks/ReentrantLock", "newCondition", "()Ljava/util/concurrent/locks/Condition;", &Intrinsic{Sym: "jc_condition_new", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: syncReq})
	for _, owner := range []string{"java/util/concurrent/locks/Condition", "java/util/concurrent/locks/ReentrantLock$Cond"} {
		sm(owner, "await", "()V", "jc_condition_await", "void")
		sm(owner, "awaitUninterruptibly", "()V", "jc_condition_await", "void")
		sm(owner, "await", "(JLjava/util/concurrent/TimeUnit;)Z", "jc_condition_await_timeout", "i32", "i64", "i64")
		sm(owner, "signal", "()V", "jc_condition_signal", "void")
		sm(owner, "signalAll", "()V", "jc_condition_signalAll", "void")
	}

	// Comparator.comparing/comparingInt/thenComparing*/reversed and null helpers.
	cmpCmpReq := []string{"java/util/Comparator", "java/util/function/Function",
		"java/util/function/ToIntFunction"}
	cmpOnlyReq := []string{"java/util/Comparator"}
	add("java/util/Comparator", "comparing", "(Ljava/util/function/Function;)Ljava/util/Comparator;",
		&Intrinsic{Sym: "jc_comparator_comparing", Ret: "i64", Params: []string{"i64"}, Requires: cmpCmpReq})
	add("java/util/Comparator", "comparing", "(Ljava/util/function/Function;Ljava/util/Comparator;)Ljava/util/Comparator;",
		&Intrinsic{Sym: "jc_comparator_comparing_cmp", Ret: "i64", Params: []string{"i64", "i64"}, Requires: cmpCmpReq})
	add("java/util/Comparator", "comparingInt", "(Ljava/util/function/ToIntFunction;)Ljava/util/Comparator;",
		&Intrinsic{Sym: "jc_comparator_comparing_int", Ret: "i64", Params: []string{"i64"}, Requires: cmpCmpReq})
	add("java/util/Comparator", "thenComparing", "(Ljava/util/Comparator;)Ljava/util/Comparator;",
		&Intrinsic{Sym: "jc_comparator_then_comparing_comparator", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: cmpOnlyReq})
	add("java/util/Comparator", "thenComparing", "(Ljava/util/function/Function;)Ljava/util/Comparator;",
		&Intrinsic{Sym: "jc_comparator_then_comparing", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: cmpCmpReq})
	add("java/util/Comparator", "thenComparing", "(Ljava/util/function/Function;Ljava/util/Comparator;)Ljava/util/Comparator;",
		&Intrinsic{Sym: "jc_comparator_then_comparing_cmp", Ret: "i64", Params: []string{"i64", "i64", "i64"}, Instance: true, Requires: cmpCmpReq})
	add("java/util/Comparator", "thenComparingInt", "(Ljava/util/function/ToIntFunction;)Ljava/util/Comparator;",
		&Intrinsic{Sym: "jc_comparator_then_comparing_int", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: cmpCmpReq})
	add("java/util/Comparator", "reversed", "()Ljava/util/Comparator;",
		&Intrinsic{Sym: "jc_comparator_reversed_cmp", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: cmpCmpReq})
	add("java/util/Comparator", "nullsFirst", "(Ljava/util/Comparator;)Ljava/util/Comparator;",
		&Intrinsic{Sym: "jc_comparator_nulls_first", Ret: "i64", Params: []string{"i64"}, Requires: cmpOnlyReq})
	add("java/util/Comparator", "nullsLast", "(Ljava/util/Comparator;)Ljava/util/Comparator;",
		&Intrinsic{Sym: "jc_comparator_nulls_last", Ret: "i64", Params: []string{"i64"}, Requires: cmpOnlyReq})

	// java.util.zip checksums.
	for _, cs := range []struct{ owner, init, update1, updateArr, value string }{
		{"java/util/zip/CRC32", "jc_crc32_init", "jc_crc32_update1", "jc_crc32_update_arr", "jc_crc32_value"},
		{"java/util/zip/Adler32", "jc_adler32_init", "jc_adler32_update1", "jc_adler32_update_arr", "jc_adler32_value"},
	} {
		add(cs.owner, "<init>", "()V", &Intrinsic{Sym: cs.init, Ret: "void", Params: []string{"i64"}, Instance: true})
		add(cs.owner, "reset", "()V", &Intrinsic{Sym: cs.init, Ret: "void", Params: []string{"i64"}, Instance: true})
		add(cs.owner, "update", "(I)V", &Intrinsic{Sym: cs.update1, Ret: "void", Params: []string{"i64", "i32"}, Instance: true})
		add(cs.owner, "update", "([B)V", &Intrinsic{Sym: cs.updateArr, Ret: "void", Params: []string{"i64", "i64", "i32", "i32"}, Extra: []string{"i32 0", "i32 -1"}, Instance: true})
		add(cs.owner, "update", "([BII)V", &Intrinsic{Sym: cs.updateArr, Ret: "void", Params: []string{"i64", "i64", "i32", "i32"}, Instance: true})
		add(cs.owner, "getValue", "()J", &Intrinsic{Sym: cs.value, Ret: "i64", Params: []string{"i64"}, Instance: true})
	}
	add("java/util/zip/Checksum", "update", "(I)V", &Intrinsic{Sym: "jc_checksum_update1", Ret: "void", Params: []string{"i64", "i32"}, Instance: true})
	add("java/util/zip/Checksum", "update", "([BII)V", &Intrinsic{Sym: "jc_checksum_update_arr", Ret: "void", Params: []string{"i64", "i64", "i32", "i32"}, Instance: true})
	add("java/util/zip/Checksum", "update", "([B)V", &Intrinsic{Sym: "jc_checksum_update_arr", Ret: "void", Params: []string{"i64", "i64", "i32", "i32"}, Extra: []string{"i32 0", "i32 -1"}, Instance: true})
	add("java/util/zip/Checksum", "getValue", "()J", &Intrinsic{Sym: "jc_checksum_value", Ret: "i64", Params: []string{"i64"}, Instance: true})

	// java.util.zip Deflater/Inflater and stream wrappers.
	zipReq := []string{"java/util/zip/Deflater", "java/util/zip/Inflater",
		"java/util/zip/InflaterInputStream", "java/util/zip/GZIPInputStream",
		"java/util/zip/Checksum", "java/io/InputStream", "java/io/OutputStream",
		"java/io/FilterInputStream", "java/io/FilterOutputStream", "java/io/IOException"}
	add("java/util/zip/Deflater", "<init>", "()V", &Intrinsic{Sym: "jc_deflater_init", Ret: "void", Params: []string{"i64"}, Instance: true, Requires: zipReq})
	add("java/util/zip/Deflater", "<init>", "(I)V", &Intrinsic{Sym: "jc_deflater_init_level", Ret: "void", Params: []string{"i64", "i32"}, Instance: true, Requires: zipReq})
	add("java/util/zip/Deflater", "<init>", "(IZ)V", &Intrinsic{Sym: "jc_deflater_init_level_nowrap", Ret: "void", Params: []string{"i64", "i32", "i32"}, Instance: true, Requires: zipReq})
	add("java/util/zip/Deflater", "setInput", "([B)V", &Intrinsic{Sym: "jc_deflater_set_input", Ret: "void", Params: []string{"i64", "i64", "i32", "i32"}, Extra: []string{"i32 0", "i32 -1"}, Instance: true, Requires: zipReq})
	add("java/util/zip/Deflater", "setInput", "([BII)V", &Intrinsic{Sym: "jc_deflater_set_input", Ret: "void", Params: []string{"i64", "i64", "i32", "i32"}, Instance: true, Requires: zipReq})
	add("java/util/zip/Deflater", "setDictionary", "([B)V", &Intrinsic{Sym: "jc_deflater_set_dictionary", Ret: "void", Params: []string{"i64", "i64", "i32", "i32"}, Extra: []string{"i32 0", "i32 -1"}, Instance: true, Requires: zipReq})
	add("java/util/zip/Deflater", "setDictionary", "([BII)V", &Intrinsic{Sym: "jc_deflater_set_dictionary", Ret: "void", Params: []string{"i64", "i64", "i32", "i32"}, Instance: true, Requires: zipReq})
	add("java/util/zip/Deflater", "setLevel", "(I)V", &Intrinsic{Sym: "jc_deflater_set_level", Ret: "void", Params: []string{"i64", "i32"}, Instance: true})
	add("java/util/zip/Deflater", "setStrategy", "(I)V", &Intrinsic{Sym: "jc_deflater_set_strategy", Ret: "void", Params: []string{"i64", "i32"}, Instance: true})
	add("java/util/zip/Deflater", "deflate", "([B)I", &Intrinsic{Sym: "jc_deflater_deflate", Ret: "i32", Params: []string{"i64", "i64", "i32", "i32"}, Extra: []string{"i32 0", "i32 -1"}, Instance: true, Requires: zipReq})
	add("java/util/zip/Deflater", "deflate", "([BII)I", &Intrinsic{Sym: "jc_deflater_deflate", Ret: "i32", Params: []string{"i64", "i64", "i32", "i32"}, Instance: true, Requires: zipReq})
	add("java/util/zip/Deflater", "deflate", "([BIII)I", &Intrinsic{Sym: "jc_deflater_deflate_flush", Ret: "i32", Params: []string{"i64", "i64", "i32", "i32", "i32"}, Instance: true, Requires: zipReq})
	add("java/util/zip/Deflater", "flush", "()V", &Intrinsic{Sym: "jc_deflater_flush", Ret: "void", Params: []string{"i64"}, Instance: true})
	add("java/util/zip/Deflater", "finish", "()V", &Intrinsic{Sym: "jc_deflater_finish", Ret: "void", Params: []string{"i64"}, Instance: true})
	add("java/util/zip/Deflater", "finished", "()Z", &Intrinsic{Sym: "jc_deflater_finished", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/util/zip/Deflater", "needsInput", "()Z", &Intrinsic{Sym: "jc_deflater_needs_input", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/util/zip/Deflater", "getTotalOut", "()I", &Intrinsic{Sym: "jc_deflater_getTotalOut", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/util/zip/Deflater", "getTotalOut", "()J", &Intrinsic{Sym: "jc_deflater_total_out", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/util/zip/Deflater", "getTotalIn", "()I", &Intrinsic{Sym: "jc_deflater_getTotalIn", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/util/zip/Deflater", "getTotalIn", "()J", &Intrinsic{Sym: "jc_deflater_total_in", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/util/zip/Deflater", "getBytesWritten", "()J", &Intrinsic{Sym: "jc_deflater_total_out", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/util/zip/Deflater", "getBytesRead", "()J", &Intrinsic{Sym: "jc_deflater_total_in", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/util/zip/Deflater", "getAdler", "()I", &Intrinsic{Sym: "jc_deflater_get_adler", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/util/zip/Deflater", "reset", "()V", &Intrinsic{Sym: "jc_deflater_reset", Ret: "void", Params: []string{"i64"}, Instance: true})
	add("java/util/zip/Deflater", "end", "()V", &Intrinsic{Sym: "jc_deflater_end", Ret: "void", Params: []string{"i64"}, Instance: true})
	add("java/util/zip/Inflater", "<init>", "()V", &Intrinsic{Sym: "jc_inflater_init", Ret: "void", Params: []string{"i64"}, Instance: true, Requires: zipReq})
	add("java/util/zip/Inflater", "<init>", "(Z)V", &Intrinsic{Sym: "jc_inflater_init_nowrap", Ret: "void", Params: []string{"i64", "i32"}, Instance: true, Requires: zipReq})
	add("java/util/zip/Inflater", "setInput", "([B)V", &Intrinsic{Sym: "jc_inflater_set_input", Ret: "void", Params: []string{"i64", "i64", "i32", "i32"}, Extra: []string{"i32 0", "i32 -1"}, Instance: true, Requires: zipReq})
	add("java/util/zip/Inflater", "setInput", "([BII)V", &Intrinsic{Sym: "jc_inflater_set_input", Ret: "void", Params: []string{"i64", "i64", "i32", "i32"}, Instance: true, Requires: zipReq})
	add("java/util/zip/Inflater", "setDictionary", "([B)V", &Intrinsic{Sym: "jc_inflater_set_dictionary", Ret: "void", Params: []string{"i64", "i64", "i32", "i32"}, Extra: []string{"i32 0", "i32 -1"}, Instance: true, Requires: zipReq})
	add("java/util/zip/Inflater", "setDictionary", "([BII)V", &Intrinsic{Sym: "jc_inflater_set_dictionary", Ret: "void", Params: []string{"i64", "i64", "i32", "i32"}, Instance: true, Requires: zipReq})
	add("java/util/zip/Inflater", "inflate", "([B)I", &Intrinsic{Sym: "jc_inflater_inflate", Ret: "i32", Params: []string{"i64", "i64", "i32", "i32"}, Extra: []string{"i32 0", "i32 -1"}, Instance: true, Requires: zipReq})
	add("java/util/zip/Inflater", "inflate", "([BII)I", &Intrinsic{Sym: "jc_inflater_inflate", Ret: "i32", Params: []string{"i64", "i64", "i32", "i32"}, Instance: true, Requires: zipReq})
	add("java/util/zip/Inflater", "finished", "()Z", &Intrinsic{Sym: "jc_inflater_finished", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/util/zip/Inflater", "needsInput", "()Z", &Intrinsic{Sym: "jc_inflater_needs_input", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/util/zip/Inflater", "getTotalOut", "()I", &Intrinsic{Sym: "jc_inflater_getTotalOut", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/util/zip/Inflater", "getTotalOut", "()J", &Intrinsic{Sym: "jc_inflater_total_out", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/util/zip/Inflater", "getTotalIn", "()I", &Intrinsic{Sym: "jc_inflater_getTotalIn", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/util/zip/Inflater", "getTotalIn", "()J", &Intrinsic{Sym: "jc_inflater_total_in", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/util/zip/Inflater", "needsDictionary", "()Z", &Intrinsic{Sym: "jc_inflater_needs_dictionary", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/util/zip/Inflater", "getBytesWritten", "()J", &Intrinsic{Sym: "jc_inflater_total_out", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/util/zip/Inflater", "getBytesRead", "()J", &Intrinsic{Sym: "jc_inflater_total_in", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/util/zip/Inflater", "getAdler", "()I", &Intrinsic{Sym: "jc_inflater_get_adler", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/util/zip/Inflater", "getRemaining", "()I", &Intrinsic{Sym: "jc_inflater_remaining", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/util/zip/Inflater", "reset", "()V", &Intrinsic{Sym: "jc_inflater_reset", Ret: "void", Params: []string{"i64"}, Instance: true})
	add("java/util/zip/Inflater", "end", "()V", &Intrinsic{Sym: "jc_inflater_end", Ret: "void", Params: []string{"i64"}, Instance: true})
	add("java/util/zip/InflaterInputStream", "<init>", "(Ljava/io/InputStream;)V", &Intrinsic{Sym: "jc_inflater_stream_init", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: zipReq})
	add("java/util/zip/GZIPInputStream", "<init>", "(Ljava/io/InputStream;)V", &Intrinsic{Sym: "jc_gzip_stream_init", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true, Requires: zipReq})
	add("java/util/zip/GZIPInputStream", "<init>", "(Ljava/io/InputStream;I)V", &Intrinsic{Sym: "jc_gzip_stream_init_buf", Ret: "i32", Params: []string{"i64", "i64", "i32"}, Instance: true, Requires: zipReq})
	for _, owner := range []string{"java/util/zip/InflaterInputStream", "java/util/zip/GZIPInputStream"} {
		add(owner, "read", "()I", &Intrinsic{Sym: "jc_inflater_stream_read1", Ret: "i32", Params: []string{"i64"}, Instance: true})
		add(owner, "read", "([B)I", &Intrinsic{Sym: "jc_inflater_stream_read", Ret: "i32", Params: []string{"i64", "i64", "i32", "i32"}, Extra: []string{"i32 0", "i32 -1"}, Instance: true})
		add(owner, "read", "([BII)I", &Intrinsic{Sym: "jc_inflater_stream_read", Ret: "i32", Params: []string{"i64", "i64", "i32", "i32"}, Instance: true})
		add(owner, "available", "()I", &Intrinsic{Sym: "jc_is_available", Ret: "i32", Params: []string{"i64"}, Instance: true})
		add(owner, "skip", "(J)J", &Intrinsic{Sym: "jc_is_skip", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true})
		add(owner, "close", "()V", &Intrinsic{Sym: "jc_inflater_stream_close", Ret: "void", Params: []string{"i64"}, Instance: true})
	}

	// java.util.zip GZIPOutputStream / Checked streams.
	gzReq := append(append([]string{}, zipReq...), "java/util/zip/GZIPOutputStream",
		"java/util/zip/DeflaterOutputStream", "java/io/FilterOutputStream")
	add("java/util/zip/GZIPOutputStream", "<init>", "(Ljava/io/OutputStream;)V", &Intrinsic{Sym: "jc_gzipout_init", Ret: "void", Params: []string{"i64", "i64", "i32"}, Extra: []string{"i32 512"}, Instance: true, Requires: gzReq})
	add("java/util/zip/GZIPOutputStream", "<init>", "(Ljava/io/OutputStream;I)V", &Intrinsic{Sym: "jc_gzipout_init", Ret: "void", Params: []string{"i64", "i64", "i32"}, Instance: true, Requires: gzReq})
	add("java/util/zip/GZIPOutputStream", "<init>", "(Ljava/io/OutputStream;IZ)V", &Intrinsic{Sym: "jc_gzipout_init_sync", Ret: "void", Params: []string{"i64", "i64", "i32", "i32"}, Instance: true, Requires: gzReq})
	add("java/util/zip/GZIPOutputStream", "<init>", "(Ljava/io/OutputStream;Z)V", &Intrinsic{Sym: "jc_gzipout_init_bool", Ret: "void", Params: []string{"i64", "i64", "i32"}, Instance: true, Requires: gzReq})
	add("java/util/zip/DeflaterOutputStream", "<init>", "(Ljava/io/OutputStream;)V", &Intrinsic{Sym: "jc_deflaterout_init", Ret: "void", Params: []string{"i64", "i64", "i32"}, Extra: []string{"i32 0"}, Instance: true, Requires: gzReq})
	add("java/util/zip/DeflaterOutputStream", "<init>", "(Ljava/io/OutputStream;Z)V", &Intrinsic{Sym: "jc_deflaterout_init", Ret: "void", Params: []string{"i64", "i64", "i32"}, Instance: true, Requires: gzReq})
	add("java/util/zip/DeflaterOutputStream", "<init>", "(Ljava/io/OutputStream;Ljava/util/zip/Deflater;)V", &Intrinsic{Sym: "jc_deflaterout_init_def", Ret: "void", Params: []string{"i64", "i64", "i64", "i32"}, Extra: []string{"i32 0"}, Instance: true, Requires: gzReq})
	add("java/util/zip/DeflaterOutputStream", "<init>", "(Ljava/io/OutputStream;Ljava/util/zip/Deflater;Z)V", &Intrinsic{Sym: "jc_deflaterout_init_def", Ret: "void", Params: []string{"i64", "i64", "i64", "i32"}, Instance: true, Requires: gzReq})
	add("java/util/zip/DeflaterOutputStream", "<init>", "(Ljava/io/OutputStream;Ljava/util/zip/Deflater;I)V", &Intrinsic{Sym: "jc_deflaterout_init_def_size", Ret: "void", Params: []string{"i64", "i64", "i64", "i32", "i32"}, Extra: []string{"i32 0"}, Instance: true, Requires: gzReq})
	add("java/util/zip/DeflaterOutputStream", "<init>", "(Ljava/io/OutputStream;Ljava/util/zip/Deflater;IZ)V", &Intrinsic{Sym: "jc_deflaterout_init_def_size", Ret: "void", Params: []string{"i64", "i64", "i64", "i32", "i32"}, Instance: true, Requires: gzReq})
	for _, owner := range []string{"java/util/zip/GZIPOutputStream", "java/util/zip/DeflaterOutputStream"} {
		add(owner, "write", "(I)V", &Intrinsic{Sym: "jc_gzipout_write1", Ret: "void", Params: []string{"i64", "i32"}, Instance: true})
		add(owner, "write", "([B)V", &Intrinsic{Sym: "jc_gzipout_write_arr", Ret: "void", Params: []string{"i64", "i64", "i32", "i32"}, Extra: []string{"i32 0", "i32 -1"}, Instance: true})
		add(owner, "write", "([BII)V", &Intrinsic{Sym: "jc_gzipout_write_arr", Ret: "void", Params: []string{"i64", "i64", "i32", "i32"}, Instance: true})
		add(owner, "setLevel", "(I)V", &Intrinsic{Sym: "jc_gzipout_set_level", Ret: "void", Params: []string{"i64", "i32"}, Instance: true})
		add(owner, "finish", "()V", &Intrinsic{Sym: "jc_gzipout_finish", Ret: "void", Params: []string{"i64"}, Instance: true})
		add(owner, "flush", "()V", &Intrinsic{Sym: "jc_gzipout_flush", Ret: "void", Params: []string{"i64"}, Instance: true})
		add(owner, "close", "()V", &Intrinsic{Sym: "jc_gzipout_close", Ret: "void", Params: []string{"i64"}, Instance: true})
	}
	add("java/util/zip/CheckedInputStream", "<init>", "(Ljava/io/InputStream;Ljava/util/zip/Checksum;)V", &Intrinsic{Sym: "jc_checked_in_init", Ret: "void", Params: []string{"i64", "i64", "i64"}, Instance: true, Requires: zipReq})
	add("java/util/zip/CheckedInputStream", "read", "()I", &Intrinsic{Sym: "jc_checked_in_read1", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/util/zip/CheckedInputStream", "read", "([B)I", &Intrinsic{Sym: "jc_checked_in_read_arr", Ret: "i32", Params: []string{"i64", "i64", "i32", "i32"}, Extra: []string{"i32 0", "i32 -1"}, Instance: true})
	add("java/util/zip/CheckedInputStream", "read", "([BII)I", &Intrinsic{Sym: "jc_checked_in_read_arr", Ret: "i32", Params: []string{"i64", "i64", "i32", "i32"}, Instance: true})
	add("java/util/zip/CheckedInputStream", "skip", "(J)J", &Intrinsic{Sym: "jc_checked_in_skip", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true})
	add("java/util/zip/CheckedInputStream", "available", "()I", &Intrinsic{Sym: "jc_checked_in_available", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/util/zip/CheckedInputStream", "getChecksum", "()Ljava/util/zip/Checksum;", &Intrinsic{Sym: "jc_checked_in_getChecksum", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/util/zip/CheckedInputStream", "close", "()V", &Intrinsic{Sym: "jc_checked_in_close", Ret: "void", Params: []string{"i64"}, Instance: true})
	dgReq := []string{"java/security/DigestInputStream", "java/io/InputStream", "java/security/MessageDigest", "java/lang/IllegalArgumentException", "java/lang/NullPointerException"}
	add("java/security/DigestInputStream", "<init>", "(Ljava/io/InputStream;Ljava/security/MessageDigest;)V", &Intrinsic{Sym: "jc_digest_in_init", Ret: "void", Params: []string{"i64", "i64", "i64"}, Instance: true, Requires: dgReq})
	add("java/security/DigestInputStream", "read", "()I", &Intrinsic{Sym: "jc_digest_in_read1", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/security/DigestInputStream", "read", "([B)I", &Intrinsic{Sym: "jc_digest_in_read_arr", Ret: "i32", Params: []string{"i64", "i64", "i32", "i32"}, Extra: []string{"i32 0", "i32 -1"}, Instance: true})
	add("java/security/DigestInputStream", "read", "([BII)I", &Intrinsic{Sym: "jc_digest_in_read_arr", Ret: "i32", Params: []string{"i64", "i64", "i32", "i32"}, Instance: true})
	add("java/security/DigestInputStream", "skip", "(J)J", &Intrinsic{Sym: "jc_digest_in_skip", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true})
	add("java/security/DigestInputStream", "available", "()I", &Intrinsic{Sym: "jc_digest_in_available", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/security/DigestInputStream", "close", "()V", &Intrinsic{Sym: "jc_digest_in_close", Ret: "void", Params: []string{"i64"}, Instance: true})
	add("java/security/DigestInputStream", "getMessageDigest", "()Ljava/security/MessageDigest;", &Intrinsic{Sym: "jc_digest_in_getMessageDigest", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/security/DigestInputStream", "setMessageDigest", "(Ljava/security/MessageDigest;)V", &Intrinsic{Sym: "jc_digest_in_setMessageDigest", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
	add("java/security/DigestInputStream", "on", "(Z)V", &Intrinsic{Sym: "jc_digest_in_on", Ret: "void", Params: []string{"i64", "i32"}, Instance: true})
	add("java/util/zip/CheckedOutputStream", "<init>", "(Ljava/io/OutputStream;Ljava/util/zip/Checksum;)V", &Intrinsic{Sym: "jc_checked_out_init", Ret: "void", Params: []string{"i64", "i64", "i64"}, Instance: true, Requires: zipReq})
	add("java/util/zip/CheckedOutputStream", "write", "(I)V", &Intrinsic{Sym: "jc_checked_out_write1", Ret: "void", Params: []string{"i64", "i32"}, Instance: true})
	add("java/util/zip/CheckedOutputStream", "write", "([B)V", &Intrinsic{Sym: "jc_checked_out_write_arr", Ret: "void", Params: []string{"i64", "i64", "i32", "i32"}, Extra: []string{"i32 0", "i32 -1"}, Instance: true})
	add("java/util/zip/CheckedOutputStream", "write", "([BII)V", &Intrinsic{Sym: "jc_checked_out_write_arr", Ret: "void", Params: []string{"i64", "i64", "i32", "i32"}, Instance: true})
	add("java/util/zip/CheckedOutputStream", "getChecksum", "()Ljava/util/zip/Checksum;", &Intrinsic{Sym: "jc_checked_out_getChecksum", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/util/zip/CheckedOutputStream", "flush", "()V", &Intrinsic{Sym: "jc_checked_out_flush", Ret: "void", Params: []string{"i64"}, Instance: true})
	add("java/util/zip/CheckedOutputStream", "close", "()V", &Intrinsic{Sym: "jc_checked_out_close", Ret: "void", Params: []string{"i64"}, Instance: true})
	for _, owner := range []string{"java/io/FilterInputStream", "java/io/FilterOutputStream"} {
		if owner == "java/io/FilterInputStream" {
			add(owner, "read", "()I", &Intrinsic{Sym: "jc_is_read1", Ret: "i32", Params: []string{"i64"}, Instance: true})
			add(owner, "read", "([B)I", &Intrinsic{Sym: "jc_is_read_arr_all", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})
			add(owner, "read", "([BII)I", &Intrinsic{Sym: "jc_is_read_arr", Ret: "i32", Params: []string{"i64", "i64", "i32", "i32"}, Instance: true})
			add(owner, "skip", "(J)J", &Intrinsic{Sym: "jc_is_skip", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true})
			add(owner, "available", "()I", &Intrinsic{Sym: "jc_is_available", Ret: "i32", Params: []string{"i64"}, Instance: true})
			add(owner, "close", "()V", &Intrinsic{Sym: "jc_is_close", Ret: "void", Params: []string{"i64"}, Instance: true})
		} else {
			add(owner, "write", "(I)V", &Intrinsic{Sym: "jc_os_write1", Ret: "void", Params: []string{"i64", "i32"}, Instance: true})
			add(owner, "write", "([B)V", &Intrinsic{Sym: "jc_os_write_arr", Ret: "void", Params: []string{"i64", "i64", "i32", "i32"}, Extra: []string{"i32 0", "i32 -1"}, Instance: true})
			add(owner, "write", "([BII)V", &Intrinsic{Sym: "jc_os_write_arr", Ret: "void", Params: []string{"i64", "i64", "i32", "i32"}, Instance: true})
			add(owner, "flush", "()V", &Intrinsic{Sym: "jc_os_flush", Ret: "void", Params: []string{"i64"}, Instance: true})
			add(owner, "close", "()V", &Intrinsic{Sym: "jc_os_close", Ret: "void", Params: []string{"i64"}, Instance: true})
		}
	}

	// ZIP archives.
	zipArcReq := append(append([]string{}, zipReq...), "java/util/zip/ZipEntry",
		"java/util/zip/ZipOutputStream", "java/util/zip/ZipInputStream",
		"java/util/jar/JarEntry", "java/util/jar/JarInputStream", "java/util/jar/JarOutputStream",
		"java/util/jar/Manifest", "java/util/jar/Attributes",
		"java/io/ByteArrayOutputStream", "java/io/OutputStream")
	add("java/util/zip/ZipEntry", "<init>", "(Ljava/lang/String;)V", &Intrinsic{Sym: "jc_zent_init", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Requires: zipArcReq})
	add("java/util/zip/ZipEntry", "<init>", "(Ljava/util/zip/ZipEntry;)V", &Intrinsic{Sym: "jc_zent_init_copy", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Requires: zipArcReq})
	add("java/util/jar/JarEntry", "<init>", "(Ljava/lang/String;)V", &Intrinsic{Sym: "jc_zent_init", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Requires: zipArcReq})
	add("java/util/jar/JarEntry", "<init>", "(Ljava/util/zip/ZipEntry;)V", &Intrinsic{Sym: "jc_zent_init_copy", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Requires: zipArcReq})
	add("java/util/jar/JarEntry", "<init>", "(Ljava/util/jar/JarEntry;)V", &Intrinsic{Sym: "jc_zent_init_copy", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Requires: zipArcReq})
	for _, ze := range []string{"java/util/zip/ZipEntry", "java/util/jar/JarEntry"} {
		add(ze, "getName", "()Ljava/lang/String;", &Intrinsic{Sym: "jc_zent_getName", Ret: "i64", Params: []string{"i64"}, Instance: true})
		add(ze, "getSize", "()J", &Intrinsic{Sym: "jc_zent_getSize", Ret: "i64", Params: []string{"i64"}, Instance: true})
		add(ze, "getCompressedSize", "()J", &Intrinsic{Sym: "jc_zent_getCompressedSize", Ret: "i64", Params: []string{"i64"}, Instance: true})
		add(ze, "getCrc", "()J", &Intrinsic{Sym: "jc_zent_getCrc", Ret: "i64", Params: []string{"i64"}, Instance: true})
		add(ze, "getTime", "()J", &Intrinsic{Sym: "jc_zent_getTime", Ret: "i64", Params: []string{"i64"}, Instance: true})
		add(ze, "getMethod", "()I", &Intrinsic{Sym: "jc_zent_getMethod", Ret: "i32", Params: []string{"i64"}, Instance: true})
		add(ze, "isDirectory", "()Z", &Intrinsic{Sym: "jc_zent_isDirectory", Ret: "i32", Params: []string{"i64"}, Instance: true})
		add(ze, "setMethod", "(I)V", &Intrinsic{Sym: "jc_zent_setMethod", Ret: "void", Params: []string{"i64", "i32"}, Instance: true})
		add(ze, "setTime", "(J)V", &Intrinsic{Sym: "jc_zent_setTime", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
		add(ze, "setSize", "(J)V", &Intrinsic{Sym: "jc_zent_setSize", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
		add(ze, "setCrc", "(J)V", &Intrinsic{Sym: "jc_zent_setCrc", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
		add(ze, "setCompressedSize", "(J)V", &Intrinsic{Sym: "jc_zent_setCompressedSize", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
		add(ze, "setComment", "(Ljava/lang/String;)V", &Intrinsic{Sym: "jc_zent_setComment", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
		add(ze, "getComment", "()Ljava/lang/String;", &Intrinsic{Sym: "jc_zent_getComment", Ret: "i64", Params: []string{"i64"}, Instance: true})
		add(ze, "setExtra", "([B)V", &Intrinsic{Sym: "jc_zent_setExtra", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
		add(ze, "getExtra", "()[B", &Intrinsic{Sym: "jc_zent_getExtra", Ret: "i64", Params: []string{"i64"}, Instance: true})
	}
	add("java/util/jar/JarEntry", "getAttributes", "()Ljava/util/jar/Attributes;", &Intrinsic{Sym: "jc_zent_getAttributes", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: []string{"java/util/jar/Attributes"}})
	add("java/util/jar/JarEntry", "getCertificates", "()[Ljava/security/cert/Certificate;", &Intrinsic{Sym: "jc_zent_getCertificates", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: []string{"java/security/cert/Certificate"}})
	add("java/util/jar/JarEntry", "getCodeSigners", "()[Ljava/security/CodeSigner;", &Intrinsic{Sym: "jc_zent_getCodeSigners", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: []string{"java/security/CodeSigner"}})
	add("java/util/zip/ZipOutputStream", "<init>", "(Ljava/io/OutputStream;)V", &Intrinsic{Sym: "jc_zipout_init", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Requires: zipArcReq})
	add("java/util/jar/JarOutputStream", "<init>", "(Ljava/io/OutputStream;)V", &Intrinsic{Sym: "jc_jarout_init", Ret: "void", Params: []string{"i64", "i64", "i64"}, Extra: []string{"i64 0"}, Instance: true, Requires: zipArcReq})
	add("java/util/jar/JarOutputStream", "<init>", "(Ljava/io/OutputStream;Ljava/util/jar/Manifest;)V", &Intrinsic{Sym: "jc_jarout_init", Ret: "void", Params: []string{"i64", "i64", "i64"}, Instance: true, Requires: zipArcReq})
	for _, zo := range []string{"java/util/zip/ZipOutputStream", "java/util/jar/JarOutputStream"} {
		putSym := "jc_zipout_putNextEntry"
		if zo == "java/util/jar/JarOutputStream" {
			putSym = "jc_jarout_putNextEntry"
		}
		add(zo, "putNextEntry", "(Ljava/util/zip/ZipEntry;)V", &Intrinsic{Sym: putSym, Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
		add(zo, "write", "(I)V", &Intrinsic{Sym: "jc_zipout_write1", Ret: "void", Params: []string{"i64", "i32"}, Instance: true})
		add(zo, "write", "([B)V", &Intrinsic{Sym: "jc_zipout_write_arr", Ret: "void", Params: []string{"i64", "i64", "i32", "i32"}, Extra: []string{"i32 0", "i32 -1"}, Instance: true})
		add(zo, "write", "([BII)V", &Intrinsic{Sym: "jc_zipout_write_arr", Ret: "void", Params: []string{"i64", "i64", "i32", "i32"}, Instance: true})
		add(zo, "closeEntry", "()V", &Intrinsic{Sym: "jc_zipout_closeEntry", Ret: "void", Params: []string{"i64"}, Instance: true})
		add(zo, "finish", "()V", &Intrinsic{Sym: "jc_zipout_finish", Ret: "void", Params: []string{"i64"}, Instance: true})
		add(zo, "flush", "()V", &Intrinsic{Sym: "jc_zipout_flush", Ret: "void", Params: []string{"i64"}, Instance: true})
		add(zo, "close", "()V", &Intrinsic{Sym: "jc_zipout_close", Ret: "void", Params: []string{"i64"}, Instance: true})
		add(zo, "setLevel", "(I)V", &Intrinsic{Sym: "jc_zipout_set_level", Ret: "void", Params: []string{"i64", "i32"}, Instance: true})
		add(zo, "setMethod", "(I)V", &Intrinsic{Sym: "jc_zipout_set_method", Ret: "void", Params: []string{"i64", "i32"}, Instance: true})
		add(zo, "setComment", "(Ljava/lang/String;)V", &Intrinsic{Sym: "jc_zipout_setComment", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
	}
	add("java/util/zip/ZipInputStream", "<init>", "(Ljava/io/InputStream;)V", &Intrinsic{Sym: "jc_zipin_init", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: zipArcReq})
	add("java/util/jar/JarInputStream", "<init>", "(Ljava/io/InputStream;)V", &Intrinsic{Sym: "jc_jarin_init", Ret: "i64", Params: []string{"i64", "i64", "i32"}, Extra: []string{"i32 0"}, Instance: true, Requires: zipArcReq})
	add("java/util/jar/JarInputStream", "<init>", "(Ljava/io/InputStream;Z)V", &Intrinsic{Sym: "jc_jarin_init", Ret: "i64", Params: []string{"i64", "i64", "i32"}, Instance: true, Requires: zipArcReq})
	for _, zi := range []string{"java/util/zip/ZipInputStream", "java/util/jar/JarInputStream"} {
		if zi == "java/util/zip/ZipInputStream" {
			add(zi, "getNextEntry", "()Ljava/util/zip/ZipEntry;", &Intrinsic{Sym: "jc_zipin_getNextEntry", Ret: "i64", Params: []string{"i64"}, Instance: true})
		} else {
			add(zi, "getNextEntry", "()Ljava/util/jar/JarEntry;", &Intrinsic{Sym: "jc_jarin_getNextEntry", Ret: "i64", Params: []string{"i64"}, Instance: true})
			add(zi, "getNextEntry", "()Ljava/util/zip/ZipEntry;", &Intrinsic{Sym: "jc_jarin_getNextEntry", Ret: "i64", Params: []string{"i64"}, Instance: true})
			add(zi, "getNextJarEntry", "()Ljava/util/jar/JarEntry;", &Intrinsic{Sym: "jc_jarin_getNextEntry", Ret: "i64", Params: []string{"i64"}, Instance: true})
			add(zi, "getManifest", "()Ljava/util/jar/Manifest;", &Intrinsic{Sym: "jc_jarin_getManifest", Ret: "i64", Params: []string{"i64"}, Instance: true})
		}
		add(zi, "read", "()I", &Intrinsic{Sym: "jc_zipin_read1", Ret: "i32", Params: []string{"i64"}, Instance: true})
		add(zi, "read", "([B)I", &Intrinsic{Sym: "jc_zipin_read_arr", Ret: "i32", Params: []string{"i64", "i64", "i32", "i32"}, Extra: []string{"i32 0", "i32 -1"}, Instance: true})
		add(zi, "read", "([BII)I", &Intrinsic{Sym: "jc_zipin_read_arr", Ret: "i32", Params: []string{"i64", "i64", "i32", "i32"}, Instance: true})
		add(zi, "skip", "(J)J", &Intrinsic{Sym: "jc_is_skip", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true})
		add(zi, "available", "()I", &Intrinsic{Sym: "jc_is_available", Ret: "i32", Params: []string{"i64"}, Instance: true})
		add(zi, "closeEntry", "()V", &Intrinsic{Sym: "jc_zipin_closeEntry", Ret: "void", Params: []string{"i64"}, Instance: true})
		add(zi, "close", "()V", &Intrinsic{Sym: "jc_zipin_close", Ret: "void", Params: []string{"i64"}, Instance: true})
	}

	// java.util.zip.ZipFile / JarFile.
	zipFileReq := append(append([]string{}, zipArcReq...), "java/util/zip/ZipFile",
		"java/util/jar/JarFile", "jc/EntryEnum", "java/util/Enumeration", "java/util/ArrayList",
		"java/io/File", "java/io/FileNotFoundException", "java/util/NoSuchElementException")
	for _, zf := range []string{"java/util/zip/ZipFile", "java/util/jar/JarFile"} {
		initSym, initFileSym := "jc_zipfile_init", "jc_zipfile_init_file"
		if zf == "java/util/jar/JarFile" {
			initSym, initFileSym = "jc_jarfile_init", "jc_jarfile_init_file"
		}
		add(zf, "<init>", "(Ljava/lang/String;)V", &Intrinsic{Sym: initSym, Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Requires: zipFileReq})
		add(zf, "<init>", "(Ljava/io/File;)V", &Intrinsic{Sym: initFileSym, Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Requires: zipFileReq})
		add(zf, "size", "()I", &Intrinsic{Sym: "jc_zipfile_size", Ret: "i32", Params: []string{"i64"}, Instance: true})
		add(zf, "getName", "()Ljava/lang/String;", &Intrinsic{Sym: "jc_zipfile_getName", Ret: "i64", Params: []string{"i64"}, Instance: true})
		add(zf, "getEntry", "(Ljava/lang/String;)Ljava/util/zip/ZipEntry;", &Intrinsic{Sym: "jc_zipfile_getEntry", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true})
		add(zf, "getInputStream", "(Ljava/util/zip/ZipEntry;)Ljava/io/InputStream;", &Intrinsic{Sym: "jc_zipfile_getInputStream", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true})
		add(zf, "entries", "()Ljava/util/Enumeration;", &Intrinsic{Sym: "jc_zipfile_entries", Ret: "i64", Params: []string{"i64"}, Instance: true})
		add(zf, "getComment", "()Ljava/lang/String;", &Intrinsic{Sym: "jc_zipfile_getComment", Ret: "i64", Params: []string{"i64"}, Instance: true})
		add(zf, "close", "()V", &Intrinsic{Sym: "jc_zipfile_close", Ret: "void", Params: []string{"i64"}, Instance: true})
	}
	add("java/util/zip/ZipFile", "<init>", "(Ljava/io/File;I)V", &Intrinsic{Sym: "jc_zipfile_init_file_mode", Ret: "void", Params: []string{"i64", "i64", "i32"}, Instance: true, Requires: zipFileReq})
	add("java/util/zip/ZipFile", "<init>", "(Ljava/io/File;ILjava/nio/charset/Charset;)V", &Intrinsic{Sym: "jc_zipfile_init_file_mode_cs", Ret: "void", Params: []string{"i64", "i64", "i32", "i64"}, Instance: true, Requires: append(append([]string{}, zipFileReq...), "java/nio/charset/Charset")})
	add("java/util/zip/ZipFile", "<init>", "(Ljava/io/File;Ljava/nio/charset/Charset;)V", &Intrinsic{Sym: "jc_zipfile_init_file_cs", Ret: "void", Params: []string{"i64", "i64", "i64"}, Instance: true, Requires: append(append([]string{}, zipFileReq...), "java/nio/charset/Charset")})
	add("java/util/zip/ZipFile", "<init>", "(Ljava/lang/String;Ljava/nio/charset/Charset;)V", &Intrinsic{Sym: "jc_zipfile_init_name_cs", Ret: "void", Params: []string{"i64", "i64", "i64"}, Instance: true, Requires: append(append([]string{}, zipFileReq...), "java/nio/charset/Charset")})
	add("java/util/jar/JarFile", "<init>", "(Ljava/lang/String;Z)V", &Intrinsic{Sym: "jc_jarfile_init_name_flag", Ret: "void", Params: []string{"i64", "i64", "i32"}, Instance: true, Requires: zipFileReq})
	add("java/util/jar/JarFile", "<init>", "(Ljava/io/File;Z)V", &Intrinsic{Sym: "jc_jarfile_init_file_flag", Ret: "void", Params: []string{"i64", "i64", "i32"}, Instance: true, Requires: zipFileReq})
	add("java/util/jar/JarFile", "<init>", "(Ljava/io/File;ZI)V", &Intrinsic{Sym: "jc_jarfile_init_file_flag_mode", Ret: "void", Params: []string{"i64", "i64", "i32", "i32"}, Instance: true, Requires: zipFileReq})
	add("java/util/jar/JarFile", "<init>", "(Ljava/lang/String;Ljava/nio/charset/Charset;)V", &Intrinsic{Sym: "jc_jarfile_init_name_cs", Ret: "void", Params: []string{"i64", "i64", "i64"}, Instance: true, Requires: append(append([]string{}, zipFileReq...), "java/nio/charset/Charset")})
	add("java/util/jar/JarFile", "getJarEntry", "(Ljava/lang/String;)Ljava/util/jar/JarEntry;", &Intrinsic{Sym: "jc_jarfile_getJarEntry", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: zipFileReq})
	add("java/util/jar/JarFile", "getManifest", "()Ljava/util/jar/Manifest;", &Intrinsic{Sym: "jc_jarfile_getManifest", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: zipFileReq})
	add("java/util/Enumeration", "hasMoreElements", "()Z", &Intrinsic{Sym: "jc_enum_hasMore", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/util/Enumeration", "nextElement", "()Ljava/lang/Object;", &Intrinsic{Sym: "jc_enum_next", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: []string{"java/util/NoSuchElementException"}})

	// java.util.jar Manifest/Attributes.
	jarReq := []string{"java/util/jar/Manifest", "java/util/jar/Attributes", "java/util/jar/Attributes$Name",
		"java/io/InputStream", "java/io/OutputStream", "java/io/IOException", "java/util/HashMap", "java/util/Map",
		"java/util/Set", "java/util/Collection", "java/util/Map$Entry", "java/util/Iterator", "java/lang/Boolean"}
	add("java/util/jar/Manifest", "<init>", "()V", &Intrinsic{Sym: "jc_manifest_init", Ret: "void", Params: []string{"i64"}, Instance: true, Requires: jarReq})
	add("java/util/jar/Manifest", "<init>", "(Ljava/io/InputStream;)V", &Intrinsic{Sym: "jc_manifest_init_stream", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Requires: jarReq})
	add("java/util/jar/Manifest", "<init>", "(Ljava/util/jar/Manifest;)V", &Intrinsic{Sym: "jc_manifest_init_manifest", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Requires: jarReq})
	add("java/util/jar/Manifest", "getMainAttributes", "()Ljava/util/jar/Attributes;", &Intrinsic{Sym: "jc_manifest_getMainAttributes", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/util/jar/Manifest", "getEntries", "()Ljava/util/Map;", &Intrinsic{Sym: "jc_manifest_getEntries", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/util/jar/Manifest", "write", "(Ljava/io/OutputStream;)V", &Intrinsic{Sym: "jc_manifest_write", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Requires: jarReq})
	add("java/util/jar/Manifest", "read", "(Ljava/io/InputStream;)V", &Intrinsic{Sym: "jc_manifest_read", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Requires: jarReq})
	add("java/util/jar/Manifest", "clear", "()V", &Intrinsic{Sym: "jc_manifest_clear", Ret: "void", Params: []string{"i64"}, Instance: true})
	add("java/util/jar/Manifest", "getAttributes", "(Ljava/lang/String;)Ljava/util/jar/Attributes;", &Intrinsic{Sym: "jc_manifest_getAttributes", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true})
	add("java/util/jar/Manifest", "clone", "()Ljava/lang/Object;", &Intrinsic{Sym: "jc_manifest_clone", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/util/jar/Manifest", "equals", "(Ljava/lang/Object;)Z", &Intrinsic{Sym: "jc_manifest_equals", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})
	add("java/util/jar/Manifest", "hashCode", "()I", &Intrinsic{Sym: "jc_manifest_hashCode", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/util/jar/Attributes", "<init>", "()V", &Intrinsic{Sym: "jc_jattrs_init", Ret: "void", Params: []string{"i64"}, Instance: true})
	add("java/util/jar/Attributes", "<init>", "(I)V", &Intrinsic{Sym: "jc_jattrs_init_cap", Ret: "void", Params: []string{"i64", "i32"}, Instance: true})
	add("java/util/jar/Attributes", "<init>", "(Ljava/util/jar/Attributes;)V", &Intrinsic{Sym: "jc_jattrs_init_copy", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
	add("java/util/jar/Attributes", "getValue", "(Ljava/lang/String;)Ljava/lang/String;", &Intrinsic{Sym: "jc_jattrs_getValue_str", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true})
	add("java/util/jar/Attributes", "getValue", "(Ljava/util/jar/Attributes$Name;)Ljava/lang/String;", &Intrinsic{Sym: "jc_jattrs_getValue", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true})
	add("java/util/jar/Attributes", "put", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;", &Intrinsic{Sym: "jc_jattrs_put", Ret: "i64", Params: []string{"i64", "i64", "i64"}, Instance: true})
	add("java/util/jar/Attributes", "putValue", "(Ljava/lang/String;Ljava/lang/String;)Ljava/lang/String;", &Intrinsic{Sym: "jc_jattrs_putValue", Ret: "i64", Params: []string{"i64", "i64", "i64"}, Instance: true})
	add("java/util/jar/Attributes", "get", "(Ljava/lang/Object;)Ljava/lang/Object;", &Intrinsic{Sym: "jc_jattrs_get", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true})
	add("java/util/jar/Attributes", "containsKey", "(Ljava/lang/Object;)Z", &Intrinsic{Sym: "jc_jattrs_containsKey", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})
	add("java/util/jar/Attributes", "remove", "(Ljava/lang/Object;)Ljava/lang/Object;", &Intrinsic{Sym: "jc_jattrs_remove", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true})
	add("java/util/jar/Attributes", "size", "()I", &Intrinsic{Sym: "jc_jattrs_size", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/util/jar/Attributes", "isEmpty", "()Z", &Intrinsic{Sym: "jc_jattrs_isEmpty", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/util/jar/Attributes", "clear", "()V", &Intrinsic{Sym: "jc_jattrs_clear", Ret: "void", Params: []string{"i64"}, Instance: true})
	add("java/util/jar/Attributes", "toString", "()Ljava/lang/String;", &Intrinsic{Sym: "jc_jattrs_toString", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/util/jar/Attributes", "containsValue", "(Ljava/lang/Object;)Z", &Intrinsic{Sym: "jc_jattrs_containsValue", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})
	add("java/util/jar/Attributes", "putAll", "(Ljava/util/Map;)V", &Intrinsic{Sym: "jc_jattrs_putAll", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
	add("java/util/jar/Attributes", "keySet", "()Ljava/util/Set;", &Intrinsic{Sym: "jc_jattrs_keySet", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/util/jar/Attributes", "values", "()Ljava/util/Collection;", &Intrinsic{Sym: "jc_jattrs_values", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/util/jar/Attributes", "entrySet", "()Ljava/util/Set;", &Intrinsic{Sym: "jc_jattrs_entrySet", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/util/jar/Attributes", "equals", "(Ljava/lang/Object;)Z", &Intrinsic{Sym: "jc_jattrs_equals", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})
	add("java/util/jar/Attributes", "hashCode", "()I", &Intrinsic{Sym: "jc_jattrs_hashCode", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/util/jar/Attributes", "clone", "()Ljava/lang/Object;", &Intrinsic{Sym: "jc_jattrs_clone", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/util/jar/Attributes$Name", "<init>", "(Ljava/lang/String;)V", &Intrinsic{Sym: "jc_jattr_name_init", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
	add("java/util/jar/Attributes$Name", "toString", "()Ljava/lang/String;", &Intrinsic{Sym: "jc_jattr_name_toString", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/util/jar/Attributes$Name", "equals", "(Ljava/lang/Object;)Z", &Intrinsic{Sym: "jc_jattr_name_equals", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})
	add("java/util/jar/Attributes$Name", "hashCode", "()I", &Intrinsic{Sym: "jc_jattr_name_hashCode", Ret: "i32", Params: []string{"i64"}, Instance: true})
	for i, nm := range []string{"MANIFEST_VERSION", "MAIN_CLASS", "SIGNATURE_VERSION", "CLASS_PATH",
		"IMPLEMENTATION_TITLE", "IMPLEMENTATION_VERSION", "IMPLEMENTATION_VENDOR",
		"SPECIFICATION_TITLE", "SPECIFICATION_VERSION", "SPECIFICATION_VENDOR", "SEALED",
		"CONTENT_TYPE", "CREATED_BY", "BUILT_BY", "AUTOMATIC_MODULE_NAME", "MULTI_RELEASE",
		"EXTENSION_LIST", "EXTENSION_NAME", "EXTENSION_INSTALLATION",
		"IMPLEMENTATION_VENDOR_ID", "IMPLEMENTATION_URL"} {
		staticKinds["java/util/jar/Attributes$Name."+nm] = fmt.Sprintf("an_%d", i)
	}

	// java.util.Random and java.util.Scanner.
	rndReq := []string{"java/util/Random", "java/util/Scanner", "java/util/InputMismatchException",
		"java/util/NoSuchElementException", "java/io/InputStream", "java/io/File",
		"java/io/FileInputStream", "java/lang/IllegalArgumentException"}
	rm := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret,
			Params: append([]string{"i64"}, params...), Instance: true, Requires: rndReq})
	}
	add("java/util/Random", "<init>", "()V", &Intrinsic{Sym: "jc_random_init", Ret: "void", Params: []string{"i64"}, Instance: true, Requires: rndReq})
	add("java/util/Random", "<init>", "(J)V", &Intrinsic{Sym: "jc_random_init_seed", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Requires: rndReq})
	rm("java/util/Random", "setSeed", "(J)V", "jc_random_setSeed", "void", "i64")
	rm("java/util/Random", "nextInt", "()I", "jc_random_nextInt", "i32")
	rm("java/util/Random", "nextInt", "(I)I", "jc_random_nextIntBound", "i32", "i32")
	rm("java/util/Random", "nextLong", "()J", "jc_random_nextLong", "i64")
	rm("java/util/Random", "nextBoolean", "()Z", "jc_random_nextBoolean", "i32")
	rm("java/util/Random", "nextDouble", "()D", "jc_random_nextDouble", "i64")
	rm("java/util/Random", "nextFloat", "()F", "jc_random_nextFloat", "i64")
	add("java/lang/Math", "random", "()D", &Intrinsic{Sym: "jc_math_random", Ret: "i64", Requires: rndReq})
	add("java/lang/StrictMath", "random", "()D", &Intrinsic{Sym: "jc_math_random", Ret: "i64", Requires: rndReq})

	add("java/util/Scanner", "<init>", "(Ljava/lang/String;)V", &Intrinsic{Sym: "jc_scanner_init_string", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Requires: rndReq})
	add("java/util/Scanner", "<init>", "(Ljava/io/InputStream;)V", &Intrinsic{Sym: "jc_scanner_init_stream", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Requires: rndReq})
	add("java/util/Scanner", "<init>", "(Ljava/io/File;)V", &Intrinsic{Sym: "jc_scanner_init_file", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Requires: rndReq})
	add("java/util/Scanner", "useDelimiter", "(Ljava/lang/String;)Ljava/util/Scanner;", &Intrinsic{Sym: "jc_scanner_useDelimiter", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Self: true, Requires: rndReq})
	rm("java/util/Scanner", "hasNext", "()Z", "jc_scanner_hasNext", "i32")
	rm("java/util/Scanner", "hasNextLine", "()Z", "jc_scanner_hasNextLine", "i32")
	rm("java/util/Scanner", "next", "()Ljava/lang/String;", "jc_scanner_next", "i64")
	rm("java/util/Scanner", "nextLine", "()Ljava/lang/String;", "jc_scanner_nextLine", "i64")
	rm("java/util/Scanner", "nextInt", "()I", "jc_scanner_nextInt", "i32")
	rm("java/util/Scanner", "nextLong", "()J", "jc_scanner_nextLong", "i64")
	rm("java/util/Scanner", "nextDouble", "()D", "jc_scanner_nextDouble", "i64")
	rm("java/util/Scanner", "nextFloat", "()F", "jc_scanner_nextFloat", "i64")
	rm("java/util/Scanner", "nextBoolean", "()Z", "jc_scanner_nextBoolean", "i32")
	rm("java/util/Scanner", "close", "()V", "jc_scanner_close", "void")

	// java.nio charsets, filesystem semantics, attributes, watch and ByteBuffer.
	nioReq := []string{"java/nio/charset/Charset", "java/nio/charset/StandardCharsets",
		"java/nio/file/Path", "java/nio/file/Paths", "java/nio/file/Files",
		"java/nio/file/FileSystem", "java/nio/file/FileSystems", "java/nio/file/FileStore",
		"java/nio/file/LinkOption", "java/nio/file/StandardCopyOption", "java/nio/file/StandardOpenOption",
		"java/nio/file/FileVisitOption", "java/nio/file/CopyOption", "java/nio/file/OpenOption",
		"java/nio/file/WatchService", "java/nio/file/WatchKey", "java/nio/file/WatchEvent",
		"java/nio/file/WatchEvent$Kind", "java/nio/file/WatchEvent$Modifier",
		"java/nio/file/StandardWatchEventKinds", "java/nio/file/PathMatcher",
		"java/nio/file/ClosedWatchServiceException", "java/nio/file/NoSuchFileException",
		"java/nio/file/FileAlreadyExistsException", "java/nio/file/DirectoryNotEmptyException",
		"java/nio/file/NotDirectoryException", "java/nio/file/FileSystemException",
		"java/nio/file/FileSystemAlreadyExistsException", "java/nio/file/FileSystemNotFoundException",
		"java/nio/file/ClosedFileSystemException", "java/nio/file/ProviderMismatchException",
		"java/nio/file/ProviderNotFoundException", "java/nio/file/AccessDeniedException",
		"java/nio/file/AccessMode", "java/nio/file/DirectoryStream",
		"java/nio/file/DirectoryStream$Filter",
		"java/nio/file/spi/FileSystemProvider",
		"jdk/nio/zipfs/ZipFileSystem", "jdk/nio/zipfs/ZipPath",
		"jdk/nio/zipfs/ZipFileSystemProvider",
		"java/nio/channels/SeekableByteChannel", "java/nio/channels/ReadableByteChannel",
		"java/nio/channels/WritableByteChannel", "java/nio/channels/ByteChannel",
		"java/nio/channels/Channel", "jc/MemChannel",
		"java/nio/file/FileVisitResult",
		"java/nio/file/attribute/BasicFileAttributes", "java/nio/file/attribute/PosixFileAttributes",
		"java/nio/file/attribute/DosFileAttributes", "java/nio/file/attribute/FileTime",
		"java/nio/file/attribute/PosixFilePermission", "java/nio/file/attribute/PosixFilePermissions",
		"java/nio/file/attribute/FileAttribute", "java/nio/file/attribute/FileAttributeView",
		"java/nio/file/attribute/BasicFileAttributeView", "java/nio/file/attribute/PosixFileAttributeView",
		"java/nio/file/attribute/DosFileAttributeView", "java/nio/file/attribute/FileOwnerAttributeView",
		"java/nio/file/attribute/UserPrincipal", "java/nio/file/attribute/GroupPrincipal",
		"java/net/URI", "java/util/LinkedHashSet", "java/util/HashSet", "java/util/Set",
		"java/util/List", "java/util/Collection", "java/util/Map", "java/util/Map$Entry",
		"java/util/Iterator", "java/util/HashMap", "java/util/ArrayList",
		"java/lang/Boolean", "java/lang/Integer", "java/lang/Long",
		"java/lang/Iterable", "java/util/stream/Stream",
		"java/util/regex/Pattern", "java/util/regex/Matcher", "java/util/regex/PatternSyntaxException", "java/nio/file/Watchable",
		"java/nio/ByteBuffer", "java/nio/ByteOrder", "java/util/Base64",
		"java/util/Base64$Encoder", "java/util/Base64$Decoder", "java/util/ArrayList",
		"java/io/BufferedReader", "java/io/BufferedWriter", "java/io/File",
		"java/io/IOException", "java/io/PrintWriter", "java/net/URI",
		"java/net/URISyntaxException", "java/net/URL"}
	nstatic := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret, Params: params, Requires: nioReq})
	}
	ninst := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret,
			Params: append([]string{"i64"}, params...), Instance: true, Requires: nioReq})
	}
	csReq := []string{"java/nio/charset/Charset", "java/nio/charset/StandardCharsets",
		"java/nio/charset/CharsetEncoder", "java/nio/charset/CharsetDecoder",
		"java/nio/CharBuffer", "java/nio/charset/CoderResult",
		"java/nio/charset/CodingErrorAction", "java/nio/charset/CharacterCodingException",
		"java/nio/charset/MalformedInputException", "java/nio/charset/UnmappableCharacterException",
		"java/nio/charset/IllegalCharsetNameException", "java/nio/charset/UnsupportedCharsetException",
		"java/nio/charset/spi/CharsetProvider", "java/util/TreeMap", "java/util/HashSet",
		"java/util/HashMap", "java/util/Iterator", "java/util/Set", "java/lang/Boolean", "java/nio/ByteBuffer",
		"java/nio/Buffer", "java/nio/BufferUnderflowException", "java/nio/BufferOverflowException",
		"java/nio/ReadOnlyBufferException"}
	cs := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret,
			Params: append([]string{"i64"}, params...), Instance: true, Requires: csReq})
	}
	css := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret, Params: params, Requires: csReq})
	}
	cs("java/nio/charset/Charset", "name", "()Ljava/lang/String;", "jc_charset_name", "i64")
	cs("java/nio/charset/Charset", "aliases", "()Ljava/util/Set;", "jc_charset_aliases", "i64")
	cs("java/nio/charset/Charset", "displayName", "()Ljava/lang/String;", "jc_charset_name", "i64")
	cs("java/nio/charset/Charset", "displayName", "(Ljava/util/Locale;)Ljava/lang/String;", "jc_charset_name", "i64", "i64")
	cs("java/nio/charset/Charset", "isRegistered", "()Z", "jc_charset_isRegistered", "i32")
	cs("java/nio/charset/Charset", "contains", "(Ljava/nio/charset/Charset;)Z", "jc_charset_contains", "i32", "i64")
	cs("java/nio/charset/Charset", "newDecoder", "()Ljava/nio/charset/CharsetDecoder;", "jc_charset_newDecoder", "i64")
	cs("java/nio/charset/Charset", "newEncoder", "()Ljava/nio/charset/CharsetEncoder;", "jc_charset_newEncoder", "i64")
	cs("java/nio/charset/Charset", "canEncode", "()Z", "jc_charset_canEncode", "i32")
	cs("java/nio/charset/Charset", "decode", "(Ljava/nio/ByteBuffer;)Ljava/nio/CharBuffer;", "jc_charset_decode_bb", "i64", "i64")
	cs("java/nio/charset/Charset", "encode", "(Ljava/nio/CharBuffer;)Ljava/nio/ByteBuffer;", "jc_charset_encode_cb", "i64", "i64")
	cs("java/nio/charset/Charset", "encode", "(Ljava/lang/String;)Ljava/nio/ByteBuffer;", "jc_charset_encode_str", "i64", "i64")
	cs("java/nio/charset/Charset", "compareTo", "(Ljava/nio/charset/Charset;)I", "jc_charset_compareTo", "i32", "i64")
	cs("java/nio/charset/Charset", "hashCode", "()I", "jc_charset_hashCode", "i32")
	cs("java/nio/charset/Charset", "equals", "(Ljava/lang/Object;)Z", "jc_charset_equals", "i32", "i64")
	cs("java/nio/charset/Charset", "toString", "()Ljava/lang/String;", "jc_charset_name", "i64")
	cs("java/nio/charset/Charset", "<init>", "(Ljava/lang/String;[Ljava/lang/String;)V", "jc_charset_init", "void", "i64", "i64")
	css("java/nio/charset/Charset", "forName", "(Ljava/lang/String;)Ljava/nio/charset/Charset;", "jc_charset_forName", "i64", "i64")
	css("java/nio/charset/Charset", "forName", "(Ljava/lang/String;Ljava/nio/charset/Charset;)Ljava/nio/charset/Charset;", "jc_charset_forName_or", "i64", "i64", "i64")
	css("java/nio/charset/Charset", "isSupported", "(Ljava/lang/String;)Z", "jc_charset_isSupported", "i32", "i64")
	css("java/nio/charset/Charset", "availableCharsets", "()Ljava/util/SortedMap;", "jc_charset_available", "i64")
	css("java/nio/charset/Charset", "defaultCharset", "()Ljava/nio/charset/Charset;", "jc_charset_default", "i64")
	cs("java/lang/String", "getBytes", "(Ljava/nio/charset/Charset;)[B", "jc_str_getbytes_cs", "i64", "i64")
	cs("java/lang/String", "<init>", "([BLjava/nio/charset/Charset;)V", "jc_str_init_bytes_cs", "void", "i64", "i64")
	cs("java/lang/String", "<init>", "([BIILjava/nio/charset/Charset;)V", "jc_str_init_bytes_range_cs", "void", "i64", "i32", "i32", "i64")

	// CharsetEncoder / CharsetDecoder
	cs("java/nio/charset/CharsetEncoder", "<init>", "(Ljava/nio/charset/Charset;FF)V", "jc_encoder_init", "void", "i64", "i64", "i64")
	cs("java/nio/charset/CharsetEncoder", "<init>", "(Ljava/nio/charset/Charset;FF[B)V", "jc_encoder_init_repl", "void", "i64", "i64", "i64", "i64")
	cs("java/nio/charset/CharsetEncoder", "charset", "()Ljava/nio/charset/Charset;", "jc_encoder_charset", "i64")
	cs("java/nio/charset/CharsetEncoder", "replacement", "()[B", "jc_encoder_replacement", "i64")
	cs("java/nio/charset/CharsetEncoder", "replaceWith", "([B)Ljava/nio/charset/CharsetEncoder;", "jc_encoder_replaceWith", "i64", "i64")
	cs("java/nio/charset/CharsetEncoder", "isLegalReplacement", "([B)Z", "jc_encoder_isLegalReplacement", "i32", "i64")
	cs("java/nio/charset/CharsetEncoder", "malformedInputAction", "()Ljava/nio/charset/CodingErrorAction;", "jc_encoder_malformedAction", "i64")
	cs("java/nio/charset/CharsetEncoder", "onMalformedInput", "(Ljava/nio/charset/CodingErrorAction;)Ljava/nio/charset/CharsetEncoder;", "jc_encoder_onMalformed", "i64", "i64")
	cs("java/nio/charset/CharsetEncoder", "unmappableCharacterAction", "()Ljava/nio/charset/CodingErrorAction;", "jc_encoder_unmappableAction", "i64")
	cs("java/nio/charset/CharsetEncoder", "onUnmappableCharacter", "(Ljava/nio/charset/CodingErrorAction;)Ljava/nio/charset/CharsetEncoder;", "jc_encoder_onUnmappable", "i64", "i64")
	cs("java/nio/charset/CharsetEncoder", "averageBytesPerChar", "()F", "jc_encoder_avg", "i64")
	cs("java/nio/charset/CharsetEncoder", "maxBytesPerChar", "()F", "jc_encoder_max", "i64")
	cs("java/nio/charset/CharsetEncoder", "encode", "(Ljava/nio/CharBuffer;Ljava/nio/ByteBuffer;Z)Ljava/nio/charset/CoderResult;", "jc_encoder_encode_loop", "i64", "i64", "i64", "i32")
	cs("java/nio/charset/CharsetEncoder", "flush", "(Ljava/nio/ByteBuffer;)Ljava/nio/charset/CoderResult;", "jc_encoder_flush", "i64", "i64")
	cs("java/nio/charset/CharsetEncoder", "reset", "()Ljava/nio/charset/CharsetEncoder;", "jc_encoder_reset", "i64")
	cs("java/nio/charset/CharsetEncoder", "encode", "(Ljava/nio/CharBuffer;)Ljava/nio/ByteBuffer;", "jc_encoder_encode", "i64", "i64")
	cs("java/nio/charset/CharsetEncoder", "canEncode", "(C)Z", "jc_encoder_canEncode_char", "i32", "i32")
	cs("java/nio/charset/CharsetEncoder", "canEncode", "(Ljava/lang/CharSequence;)Z", "jc_encoder_canEncode_seq", "i32", "i64")
	cs("java/nio/charset/CharsetEncoder", "implOnMalformedInput", "(Ljava/nio/charset/CodingErrorAction;)V", "jc_noop", "void", "i64")
	cs("java/nio/charset/CharsetEncoder", "implOnUnmappableCharacter", "(Ljava/nio/charset/CodingErrorAction;)V", "jc_noop", "void", "i64")
	cs("java/nio/charset/CharsetEncoder", "implReset", "()V", "jc_noop", "void")
	cs("java/nio/charset/CharsetDecoder", "<init>", "(Ljava/nio/charset/Charset;FF)V", "jc_decoder_init", "void", "i64", "i64", "i64")
	cs("java/nio/charset/CharsetDecoder", "charset", "()Ljava/nio/charset/Charset;", "jc_decoder_charset", "i64")
	cs("java/nio/charset/CharsetDecoder", "replacement", "()Ljava/lang/String;", "jc_decoder_replacement", "i64")
	cs("java/nio/charset/CharsetDecoder", "replaceWith", "(Ljava/lang/String;)Ljava/nio/charset/CharsetDecoder;", "jc_decoder_replaceWith", "i64", "i64")
	cs("java/nio/charset/CharsetDecoder", "malformedInputAction", "()Ljava/nio/charset/CodingErrorAction;", "jc_decoder_malformedAction", "i64")
	cs("java/nio/charset/CharsetDecoder", "onMalformedInput", "(Ljava/nio/charset/CodingErrorAction;)Ljava/nio/charset/CharsetDecoder;", "jc_decoder_onMalformed", "i64", "i64")
	cs("java/nio/charset/CharsetDecoder", "unmappableCharacterAction", "()Ljava/nio/charset/CodingErrorAction;", "jc_decoder_unmappableAction", "i64")
	cs("java/nio/charset/CharsetDecoder", "onUnmappableCharacter", "(Ljava/nio/charset/CodingErrorAction;)Ljava/nio/charset/CharsetDecoder;", "jc_decoder_onUnmappable", "i64", "i64")
	cs("java/nio/charset/CharsetDecoder", "averageCharsPerByte", "()F", "jc_decoder_avg", "i64")
	cs("java/nio/charset/CharsetDecoder", "maxCharsPerByte", "()F", "jc_decoder_max", "i64")
	cs("java/nio/charset/CharsetDecoder", "decode", "(Ljava/nio/ByteBuffer;Ljava/nio/CharBuffer;Z)Ljava/nio/charset/CoderResult;", "jc_decoder_decode_loop", "i64", "i64", "i64", "i32")
	cs("java/nio/charset/CharsetDecoder", "flush", "(Ljava/nio/CharBuffer;)Ljava/nio/charset/CoderResult;", "jc_decoder_flush", "i64", "i64")
	cs("java/nio/charset/CharsetDecoder", "reset", "()Ljava/nio/charset/CharsetDecoder;", "jc_decoder_reset", "i64")
	cs("java/nio/charset/CharsetDecoder", "decode", "(Ljava/nio/ByteBuffer;)Ljava/nio/CharBuffer;", "jc_decoder_decode", "i64", "i64")
	cs("java/nio/charset/CharsetDecoder", "isAutoDetecting", "()Z", "jc_decoder_isAutoDetecting", "i32")
	cs("java/nio/charset/CharsetDecoder", "isCharsetDetected", "()Z", "jc_decoder_isCharsetDetected", "i32")
	cs("java/nio/charset/CharsetDecoder", "detectedCharset", "()Ljava/nio/charset/Charset;", "jc_decoder_detectedCharset", "i64")
	cs("java/nio/charset/CharsetDecoder", "implOnMalformedInput", "(Ljava/nio/charset/CodingErrorAction;)V", "jc_noop", "void", "i64")
	cs("java/nio/charset/CharsetDecoder", "implOnUnmappableCharacter", "(Ljava/nio/charset/CodingErrorAction;)V", "jc_noop", "void", "i64")
	cs("java/nio/charset/CharsetDecoder", "implReset", "()V", "jc_noop", "void")

	// CharBuffer
	cb := func(name, desc, sym, ret string, params ...string) {
		cs("java/nio/CharBuffer", name, desc, sym, ret, params...)
	}
	css("java/nio/CharBuffer", "allocate", "(I)Ljava/nio/CharBuffer;", "jc_cb_allocate", "i64", "i32")
	css("java/nio/CharBuffer", "wrap", "([C)Ljava/nio/CharBuffer;", "jc_cb_wrap_chars", "i64", "i64")
	css("java/nio/CharBuffer", "wrap", "([CII)Ljava/nio/CharBuffer;", "jc_cb_wrap_chars_range", "i64", "i64", "i32", "i32")
	css("java/nio/CharBuffer", "wrap", "(Ljava/lang/CharSequence;)Ljava/nio/CharBuffer;", "jc_cb_wrap_seq", "i64", "i64")
	css("java/nio/CharBuffer", "wrap", "(Ljava/lang/CharSequence;II)Ljava/nio/CharBuffer;", "jc_cb_wrap_seq_range", "i64", "i64", "i32", "i32")
	cb("array", "()[C", "jc_cb_array", "i64")
	cb("arrayOffset", "()I", "jc_cb_arrayOffset", "i32")
	cb("capacity", "()I", "jc_cb_capacity", "i32")
	cb("position", "()I", "jc_cb_position", "i32")
	cb("limit", "()I", "jc_cb_limit", "i32")
	cb("remaining", "()I", "jc_cb_remaining", "i32")
	cb("hasRemaining", "()Z", "jc_cb_hasRemaining", "i32")
	cb("position", "(I)Ljava/nio/CharBuffer;", "jc_cb_position_set", "i64", "i32")
	cb("limit", "(I)Ljava/nio/CharBuffer;", "jc_cb_limit_set", "i64", "i32")
	cb("flip", "()Ljava/nio/CharBuffer;", "jc_cb_flip", "i64")
	cb("clear", "()Ljava/nio/CharBuffer;", "jc_cb_clear", "i64")
	cb("rewind", "()Ljava/nio/CharBuffer;", "jc_cb_rewind", "i64")
	cs("java/nio/Buffer", "capacity", "()I", "jc_buffer_capacity", "i32")
	cs("java/nio/Buffer", "position", "()I", "jc_buffer_position", "i32")
	cs("java/nio/Buffer", "limit", "()I", "jc_buffer_limit", "i32")
	cs("java/nio/Buffer", "remaining", "()I", "jc_buffer_remaining", "i32")
	cs("java/nio/Buffer", "hasRemaining", "()Z", "jc_buffer_hasRemaining", "i32")
	cs("java/nio/Buffer", "isDirect", "()Z", "jc_buffer_isDirect", "i32")
	cs("java/nio/Buffer", "flip", "()Ljava/nio/Buffer;", "jc_buffer_flip", "i64")
	cs("java/nio/Buffer", "clear", "()Ljava/nio/Buffer;", "jc_buffer_clear", "i64")
	cs("java/nio/Buffer", "rewind", "()Ljava/nio/Buffer;", "jc_buffer_rewind", "i64")
	cs("java/nio/Buffer", "position", "(I)Ljava/nio/Buffer;", "jc_buffer_position_set", "i64", "i32")
	cs("java/nio/Buffer", "limit", "(I)Ljava/nio/Buffer;", "jc_buffer_limit_set", "i64", "i32")
	cb("get", "()C", "jc_cb_get", "i32")
	cb("get", "(I)C", "jc_cb_get_at", "i32", "i32")
	cb("put", "(C)Ljava/nio/CharBuffer;", "jc_cb_put", "i64", "i32")
	cb("put", "(IC)Ljava/nio/CharBuffer;", "jc_cb_put_at", "i64", "i32", "i32")
	cb("get", "([CII)Ljava/nio/CharBuffer;", "jc_cb_get_arr", "i64", "i64", "i32", "i32")
	cb("get", "([C)Ljava/nio/CharBuffer;", "jc_cb_get_arr_all", "i64", "i64")
	cb("put", "([CII)Ljava/nio/CharBuffer;", "jc_cb_put_arr", "i64", "i64", "i32", "i32")
	cb("put", "([C)Ljava/nio/CharBuffer;", "jc_cb_put_arr_all", "i64", "i64")
	cb("put", "(Ljava/lang/String;II)Ljava/nio/CharBuffer;", "jc_cb_put_str", "i64", "i64", "i32", "i32")
	cb("put", "(Ljava/lang/String;)Ljava/nio/CharBuffer;", "jc_cb_put_str_all", "i64", "i64")
	cb("toString", "()Ljava/lang/String;", "jc_cb_toString", "i64")
	cb("length", "()I", "jc_cb_length", "i32")
	cb("charAt", "(I)C", "jc_cb_charAt", "i32", "i32")
	cb("isEmpty", "()Z", "jc_cb_isEmpty", "i32")
	cb("subSequence", "(II)Ljava/nio/CharBuffer;", "jc_cb_subSequence", "i64", "i32", "i32")

	// CoderResult / CodingErrorAction
	cr := func(name, desc, sym, ret string, params ...string) {
		cs("java/nio/charset/CoderResult", name, desc, sym, ret, params...)
	}
	cr("isUnderflow", "()Z", "jc_coder_result_isUnderflow", "i32")
	cr("isOverflow", "()Z", "jc_coder_result_isOverflow", "i32")
	cr("isError", "()Z", "jc_coder_result_isError", "i32")
	cr("isMalformed", "()Z", "jc_coder_result_isMalformed", "i32")
	cr("isUnmappable", "()Z", "jc_coder_result_isUnmappable", "i32")
	cr("length", "()I", "jc_coder_result_length", "i32")
	cr("toString", "()Ljava/lang/String;", "jc_coder_result_toString", "i64")
	cr("throwException", "()V", "jc_coder_result_throwException", "void")
	css("java/nio/charset/CoderResult", "malformedForLength", "(I)Ljava/nio/charset/CoderResult;", "jc_coder_result_malformed", "i64", "i32")
	css("java/nio/charset/CoderResult", "unmappableForLength", "(I)Ljava/nio/charset/CoderResult;", "jc_coder_result_unmappable", "i64", "i32")
	cs("java/nio/charset/CodingErrorAction", "toString", "()Ljava/lang/String;", "jc_coding_action_toString", "i64")
	cs("java/nio/charset/spi/CharsetProvider", "<init>", "()V", "jc_noop", "void")
	cs("java/nio/charset/spi/CharsetProvider", "charsets", "()Ljava/util/Iterator;", "jc_provider_charsets", "i64")
	cs("java/nio/charset/spi/CharsetProvider", "charsetForName", "(Ljava/lang/String;)Ljava/nio/charset/Charset;", "jc_provider_charsetForName", "i64", "i64")

	// Path creation and path semantics.
	nstatic("java/nio/file/Paths", "get", "(Ljava/lang/String;[Ljava/lang/String;)Ljava/nio/file/Path;", "jc_paths_get", "i64", "i64", "i64")
	nstatic("java/nio/file/Paths", "get", "(Ljava/net/URI;)Ljava/nio/file/Path;", "jc_paths_get_uri", "i64", "i64")
	nstatic("java/nio/file/Path", "of", "(Ljava/lang/String;[Ljava/lang/String;)Ljava/nio/file/Path;", "jc_paths_get", "i64", "i64", "i64")
	nstatic("java/nio/file/Path", "of", "(Ljava/net/URI;)Ljava/nio/file/Path;", "jc_paths_get_uri", "i64", "i64")
	ninst("java/nio/file/Path", "toString", "()Ljava/lang/String;", "jc_path_toString", "i64")
	ninst("java/nio/file/Path", "getFileSystem", "()Ljava/nio/file/FileSystem;", "jc_path_getFileSystem", "i64")
	ninst("java/nio/file/Path", "isAbsolute", "()Z", "jc_path_isAbsolute", "i32")
	ninst("java/nio/file/Path", "getRoot", "()Ljava/nio/file/Path;", "jc_path_getRoot", "i64")
	ninst("java/nio/file/Path", "getFileName", "()Ljava/nio/file/Path;", "jc_path_getFileName", "i64")
	ninst("java/nio/file/Path", "getParent", "()Ljava/nio/file/Path;", "jc_path_getParent", "i64")
	ninst("java/nio/file/Path", "getNameCount", "()I", "jc_path_getNameCount", "i32")
	ninst("java/nio/file/Path", "getName", "(I)Ljava/nio/file/Path;", "jc_path_getName", "i64", "i32")
	ninst("java/nio/file/Path", "subpath", "(II)Ljava/nio/file/Path;", "jc_path_subpath", "i64", "i32", "i32")
	ninst("java/nio/file/Path", "normalize", "()Ljava/nio/file/Path;", "jc_path_normalize", "i64")
	ninst("java/nio/file/Path", "resolve", "(Ljava/nio/file/Path;)Ljava/nio/file/Path;", "jc_path_resolve_path", "i64", "i64")
	ninst("java/nio/file/Path", "resolve", "(Ljava/lang/String;)Ljava/nio/file/Path;", "jc_path_resolve_str", "i64", "i64")
	ninst("java/nio/file/Path", "resolveSibling", "(Ljava/nio/file/Path;)Ljava/nio/file/Path;", "jc_path_resolveSibling_path", "i64", "i64")
	ninst("java/nio/file/Path", "resolveSibling", "(Ljava/lang/String;)Ljava/nio/file/Path;", "jc_path_resolveSibling_str", "i64", "i64")
	ninst("java/nio/file/Path", "relativize", "(Ljava/nio/file/Path;)Ljava/nio/file/Path;", "jc_path_relativize", "i64", "i64")
	ninst("java/nio/file/Path", "toUri", "()Ljava/net/URI;", "jc_path_toUri", "i64")
	ninst("java/nio/file/Path", "toAbsolutePath", "()Ljava/nio/file/Path;", "jc_path_toAbsolutePath", "i64")
	ninst("java/nio/file/Path", "toRealPath", "([Ljava/nio/file/LinkOption;)Ljava/nio/file/Path;", "jc_path_toRealPath", "i64", "i64")
	add("java/nio/file/Path", "toRealPath", "()Ljava/nio/file/Path;", &Intrinsic{Sym: "jc_path_toRealPath", Ret: "i64", Params: []string{"i64", "i64"}, Extra: []string{"i64 0"}, Instance: true, Requires: nioReq})
	ninst("java/nio/file/Path", "toFile", "()Ljava/io/File;", "jc_path_toFile", "i64")
	ninst("java/nio/file/Path", "startsWith", "(Ljava/nio/file/Path;)Z", "jc_path_startsWith_path", "i32", "i64")
	ninst("java/nio/file/Path", "startsWith", "(Ljava/lang/String;)Z", "jc_path_startsWith_str", "i32", "i64")
	ninst("java/nio/file/Path", "endsWith", "(Ljava/nio/file/Path;)Z", "jc_path_endsWith_path", "i32", "i64")
	ninst("java/nio/file/Path", "endsWith", "(Ljava/lang/String;)Z", "jc_path_endsWith_str", "i32", "i64")
	ninst("java/nio/file/Path", "equals", "(Ljava/lang/Object;)Z", "jc_path_equals", "i32", "i64")
	ninst("java/nio/file/Path", "hashCode", "()I", "jc_path_hashCode", "i32")
	ninst("java/nio/file/Path", "compareTo", "(Ljava/nio/file/Path;)I", "jc_path_compareTo", "i32", "i64")
	ninst("java/nio/file/Path", "compareTo", "(Ljava/lang/Object;)I", "jc_path_compareTo", "i32", "i64")
	ninst("java/nio/file/Path", "iterator", "()Ljava/util/Iterator;", "jc_path_iterator", "i64")
	ninst("java/nio/file/Path", "register", "(Ljava/nio/file/WatchService;[Ljava/nio/file/WatchEvent$Kind;[Ljava/nio/file/WatchEvent$Modifier;)Ljava/nio/file/WatchKey;", "jc_path_register", "i64", "i64", "i64", "i64")
	add("java/nio/file/Path", "register", "(Ljava/nio/file/WatchService;[Ljava/nio/file/WatchEvent$Kind;)Ljava/nio/file/WatchKey;", &Intrinsic{Sym: "jc_path_register", Ret: "i64", Params: []string{"i64", "i64", "i64", "i64"}, Extra: []string{"i64 0"}, Instance: true, Requires: nioReq})
	add("java/io/File", "toPath", "()Ljava/nio/file/Path;", &Intrinsic{Sym: "jc_file_toPath", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: nioReq})
	add("java/io/File", "toURI", "()Ljava/net/URI;", &Intrinsic{Sym: "jc_file_toUri", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: nioReq})
	add("java/io/File", "isAbsolute", "()Z", &Intrinsic{Sym: "jc_file_isAbsolute", Ret: "i32", Params: []string{"i64"}, Instance: true, Requires: nioReq})

	// FileSystem / FileSystems / PathMatcher.
	nstatic("java/nio/file/FileSystems", "getDefault", "()Ljava/nio/file/FileSystem;", "jc_filesystem_default", "i64")
	nstatic("java/nio/file/FileSystems", "getFileSystem", "(Ljava/net/URI;)Ljava/nio/file/FileSystem;", "jc_filesystems_getFileSystem", "i64", "i64")
	nstatic("java/nio/file/FileSystems", "newFileSystem", "(Ljava/net/URI;Ljava/util/Map;)Ljava/nio/file/FileSystem;", "jc_filesystems_newFileSystem_uri", "i64", "i64", "i64")
	nstatic("java/nio/file/FileSystems", "newFileSystem", "(Ljava/net/URI;Ljava/util/Map;Ljava/lang/ClassLoader;)Ljava/nio/file/FileSystem;", "jc_filesystems_newFileSystem_uri_cl", "i64", "i64", "i64", "i64")
	nstatic("java/nio/file/FileSystems", "newFileSystem", "(Ljava/nio/file/Path;Ljava/util/Map;)Ljava/nio/file/FileSystem;", "jc_filesystems_newFileSystem_path", "i64", "i64", "i64")
	nstatic("java/nio/file/FileSystems", "newFileSystem", "(Ljava/nio/file/Path;Ljava/util/Map;Ljava/lang/ClassLoader;)Ljava/nio/file/FileSystem;", "jc_filesystems_newFileSystem_path_cl", "i64", "i64", "i64", "i64")
	nstatic("java/nio/file/FileSystems", "newFileSystem", "(Ljava/nio/file/Path;)Ljava/nio/file/FileSystem;", "jc_filesystems_newFileSystem_path0", "i64", "i64")
	nstatic("java/nio/file/FileSystems", "newFileSystem", "(Ljava/nio/file/Path;Ljava/lang/ClassLoader;)Ljava/nio/file/FileSystem;", "jc_filesystems_newFileSystem_path_cl0", "i64", "i64", "i64")
	ninst("java/nio/file/FileSystem", "provider", "()Ljava/nio/file/spi/FileSystemProvider;", "jc_filesystem_provider", "i64")
	ninst("java/nio/file/FileSystem", "getSeparator", "()Ljava/lang/String;", "jc_filesystem_getSeparator", "i64")
	ninst("java/nio/file/FileSystem", "getPath", "(Ljava/lang/String;[Ljava/lang/String;)Ljava/nio/file/Path;", "jc_filesystem_getPath", "i64", "i64", "i64")
	ninst("java/nio/file/FileSystem", "getPathMatcher", "(Ljava/lang/String;)Ljava/nio/file/PathMatcher;", "jc_filesystem_getPathMatcher", "i64", "i64")
	ninst("java/nio/file/FileSystem", "newWatchService", "()Ljava/nio/file/WatchService;", "jc_filesystem_newWatchService", "i64")
	ninst("java/nio/file/FileSystem", "isOpen", "()Z", "jc_filesystem_isOpen", "i32")
	ninst("java/nio/file/FileSystem", "isReadOnly", "()Z", "jc_filesystem_isReadOnly", "i32")
	ninst("java/nio/file/FileSystem", "close", "()V", "jc_filesystem_close", "void")
	ninst("java/nio/file/FileSystem", "supportedFileAttributeViews", "()Ljava/util/Set;", "jc_filesystem_supportedViews", "i64")
	ninst("java/nio/file/FileSystem", "getRootDirectories", "()Ljava/lang/Iterable;", "jc_filesystem_getRootDirectories", "i64")
	ninst("java/nio/file/FileSystem", "getFileStores", "()Ljava/lang/Iterable;", "jc_filesystem_getFileStores", "i64")
	ninst("java/nio/file/FileSystem", "getUserPrincipalLookupService", "()Ljava/nio/file/attribute/UserPrincipalLookupService;", "jc_filesystem_getUserPrincipalLookupService", "i64")
	ninst("java/nio/file/PathMatcher", "matches", "(Ljava/nio/file/Path;)Z", "jc_pathmatcher_matches", "i32", "i64")

	// FileSystemProvider API.
	nstatic("java/nio/file/spi/FileSystemProvider", "installedProviders", "()Ljava/util/List;", "jc_fsp_installed", "i64")
	ninst("java/nio/file/spi/FileSystemProvider", "getScheme", "()Ljava/lang/String;", "jc_fsp_getScheme", "i64")
	ninst("java/nio/file/spi/FileSystemProvider", "newFileSystem", "(Ljava/net/URI;Ljava/util/Map;)Ljava/nio/file/FileSystem;", "jc_fsp_newFileSystem_uri", "i64", "i64", "i64")
	ninst("java/nio/file/spi/FileSystemProvider", "newFileSystem", "(Ljava/nio/file/Path;Ljava/util/Map;)Ljava/nio/file/FileSystem;", "jc_fsp_newFileSystem_path", "i64", "i64", "i64")
	ninst("java/nio/file/spi/FileSystemProvider", "getFileSystem", "(Ljava/net/URI;)Ljava/nio/file/FileSystem;", "jc_fsp_getFileSystem", "i64", "i64")
	ninst("java/nio/file/spi/FileSystemProvider", "getPath", "(Ljava/net/URI;)Ljava/nio/file/Path;", "jc_fsp_getPath", "i64", "i64")
	ninst("java/nio/file/spi/FileSystemProvider", "newInputStream", "(Ljava/nio/file/Path;[Ljava/nio/file/OpenOption;)Ljava/io/InputStream;", "jc_fsp_newInputStream", "i64", "i64", "i64")
	ninst("java/nio/file/spi/FileSystemProvider", "newOutputStream", "(Ljava/nio/file/Path;[Ljava/nio/file/OpenOption;)Ljava/io/OutputStream;", "jc_fsp_newOutputStream", "i64", "i64", "i64")
	ninst("java/nio/file/spi/FileSystemProvider", "newByteChannel", "(Ljava/nio/file/Path;Ljava/util/Set;[Ljava/nio/file/attribute/FileAttribute;)Ljava/nio/channels/SeekableByteChannel;", "jc_fsp_newByteChannel", "i64", "i64", "i64", "i64")
	ninst("java/nio/file/spi/FileSystemProvider", "newDirectoryStream", "(Ljava/nio/file/Path;Ljava/nio/file/DirectoryStream$Filter;)Ljava/nio/file/DirectoryStream;", "jc_fsp_newDirectoryStream", "i64", "i64", "i64")
	ninst("java/nio/file/spi/FileSystemProvider", "createDirectory", "(Ljava/nio/file/Path;[Ljava/nio/file/attribute/FileAttribute;)V", "jc_fsp_createDirectory", "i64", "i64", "i64")
	ninst("java/nio/file/spi/FileSystemProvider", "createSymbolicLink", "(Ljava/nio/file/Path;Ljava/nio/file/Path;[Ljava/nio/file/attribute/FileAttribute;)V", "jc_fsp_createSymbolicLink", "i64", "i64", "i64", "i64")
	ninst("java/nio/file/spi/FileSystemProvider", "createLink", "(Ljava/nio/file/Path;Ljava/nio/file/Path;)V", "jc_fsp_createLink", "i64", "i64", "i64")
	ninst("java/nio/file/spi/FileSystemProvider", "delete", "(Ljava/nio/file/Path;)V", "jc_fsp_delete", "void", "i64")
	ninst("java/nio/file/spi/FileSystemProvider", "deleteIfExists", "(Ljava/nio/file/Path;)Z", "jc_fsp_deleteIfExists", "i32", "i64")
	ninst("java/nio/file/spi/FileSystemProvider", "readSymbolicLink", "(Ljava/nio/file/Path;)Ljava/nio/file/Path;", "jc_fsp_readSymbolicLink", "i64", "i64")
	ninst("java/nio/file/spi/FileSystemProvider", "copy", "(Ljava/nio/file/Path;Ljava/nio/file/Path;[Ljava/nio/file/CopyOption;)V", "jc_fsp_copy", "void", "i64", "i64", "i64")
	ninst("java/nio/file/spi/FileSystemProvider", "move", "(Ljava/nio/file/Path;Ljava/nio/file/Path;[Ljava/nio/file/CopyOption;)V", "jc_fsp_move", "void", "i64", "i64", "i64")
	ninst("java/nio/file/spi/FileSystemProvider", "isSameFile", "(Ljava/nio/file/Path;Ljava/nio/file/Path;)Z", "jc_fsp_isSameFile", "i32", "i64", "i64")
	ninst("java/nio/file/spi/FileSystemProvider", "isHidden", "(Ljava/nio/file/Path;)Z", "jc_fsp_isHidden", "i32", "i64")
	ninst("java/nio/file/spi/FileSystemProvider", "getFileStore", "(Ljava/nio/file/Path;)Ljava/nio/file/FileStore;", "jc_fsp_getFileStore", "i64", "i64")
	ninst("java/nio/file/spi/FileSystemProvider", "checkAccess", "(Ljava/nio/file/Path;[Ljava/nio/file/AccessMode;)V", "jc_fsp_checkAccess", "void", "i64", "i64")
	ninst("java/nio/file/spi/FileSystemProvider", "getFileAttributeView", "(Ljava/nio/file/Path;Ljava/lang/Class;[Ljava/nio/file/LinkOption;)Ljava/nio/file/attribute/FileAttributeView;", "jc_fsp_getFileAttributeView", "i64", "i64", "i64", "i64")
	ninst("java/nio/file/spi/FileSystemProvider", "readAttributes", "(Ljava/nio/file/Path;Ljava/lang/Class;[Ljava/nio/file/LinkOption;)Ljava/nio/file/attribute/BasicFileAttributes;", "jc_fsp_readAttributes_type", "i64", "i64", "i64", "i64")
	ninst("java/nio/file/spi/FileSystemProvider", "readAttributes", "(Ljava/nio/file/Path;Ljava/lang/String;[Ljava/nio/file/LinkOption;)Ljava/util/Map;", "jc_fsp_readAttributes_str", "i64", "i64", "i64", "i64")
	ninst("java/nio/file/spi/FileSystemProvider", "setAttribute", "(Ljava/nio/file/Path;Ljava/lang/String;Ljava/lang/Object;[Ljava/nio/file/LinkOption;)V", "jc_fsp_setAttribute", "i64", "i64", "i64", "i64", "i64")
	ninst("java/nio/file/spi/FileSystemProvider", "exists", "(Ljava/nio/file/Path;[Ljava/nio/file/LinkOption;)Z", "jc_fsp_exists", "i32", "i64", "i64")

	// DirectoryStream and FileStore.
	ninst("java/nio/file/DirectoryStream", "iterator", "()Ljava/util/Iterator;", "jc_directory_stream_iterator", "i64")
	ninst("java/nio/file/DirectoryStream", "close", "()V", "jc_directory_stream_close", "void")
	ninst("java/nio/file/FileStore", "name", "()Ljava/lang/String;", "jc_filestore_name", "i64")
	ninst("java/nio/file/FileStore", "type", "()Ljava/lang/String;", "jc_filestore_type", "i64")
	ninst("java/nio/file/FileStore", "isReadOnly", "()Z", "jc_filestore_isReadOnly", "i32")

	// Static option and watch event constants.
	for owner, fields := range map[string]map[string]string{
		"java/nio/file/LinkOption":              {"NOFOLLOW_LINKS": "0"},
		"java/nio/file/StandardCopyOption":      {"REPLACE_EXISTING": "1", "COPY_ATTRIBUTES": "2", "ATOMIC_MOVE": "3"},
		"java/nio/file/StandardOpenOption":      {"READ": "4", "WRITE": "5", "APPEND": "6", "TRUNCATE_EXISTING": "7", "CREATE": "8", "CREATE_NEW": "9", "DELETE_ON_CLOSE": "10", "SPARSE": "11", "SYNC": "12", "DSYNC": "13"},
		"java/nio/file/FileVisitOption":         {"FOLLOW_LINKS": "14"},
		"java/nio/file/StandardWatchEventKinds": {"OVERFLOW": "15", "ENTRY_CREATE": "16", "ENTRY_DELETE": "17", "ENTRY_MODIFY": "18"},
		"java/nio/file/attribute/PosixFilePermission": {
			"OWNER_READ": "19", "OWNER_WRITE": "20", "OWNER_EXECUTE": "21",
			"GROUP_READ": "22", "GROUP_WRITE": "23", "GROUP_EXECUTE": "24",
			"OTHERS_READ": "25", "OTHERS_WRITE": "26", "OTHERS_EXECUTE": "27",
		},
		"java/nio/file/AccessMode": {"READ": "28", "WRITE": "29", "EXECUTE": "30"},
	} {
		for field, id := range fields {
			staticKinds[owner+"."+field] = "fsenum_" + id
		}
	}
	fsEnumMethods := []struct {
		owner, item, group string
	}{
		{"java/nio/file/LinkOption", "Ljava/nio/file/LinkOption;", "0"},
		{"java/nio/file/StandardCopyOption", "Ljava/nio/file/StandardCopyOption;", "1"},
		{"java/nio/file/StandardOpenOption", "Ljava/nio/file/StandardOpenOption;", "2"},
		{"java/nio/file/FileVisitOption", "Ljava/nio/file/FileVisitOption;", "3"},
		{"java/nio/file/attribute/PosixFilePermission", "Ljava/nio/file/attribute/PosixFilePermission;", "4"},
		{"java/nio/file/AccessMode", "Ljava/nio/file/AccessMode;", "5"},
	}
	for _, em := range fsEnumMethods {
		add(em.owner, "values", "()["+em.item, &Intrinsic{Sym: "jc_fs_enum_values", Ret: "i64", Params: []string{"i32"}, Extra: []string{"i32 " + em.group}, Requires: nioReq})
		add(em.owner, "valueOf", "(Ljava/lang/String;)"+em.item, &Intrinsic{Sym: "jc_fs_enum_valueOf", Ret: "i64", Params: []string{"i64", "i32"}, Extra: []string{"i32 " + em.group}, Requires: nioReq})
	}

	rafReq := []string{"java/io/RandomAccessFile", "java/nio/channels/FileChannel", "java/io/File",
		"java/io/FileNotFoundException", "java/io/EOFException", "java/io/IOException",
		"java/nio/ByteBuffer", "java/nio/MappedByteBuffer", "java/nio/channels/FileLock",
		"java/nio/channels/FileChannel$MapMode", "java/nio/channels/OverlappingFileLockException",
		"java/nio/channels/NonWritableChannelException",
		"java/lang/IllegalArgumentException", "java/lang/IllegalStateException",
		"java/nio/ReadOnlyBufferException"}
	add("java/io/RandomAccessFile", "<init>", "(Ljava/lang/String;Ljava/lang/String;)V",
		&Intrinsic{Sym: "jc_raf_init", Ret: "void", Params: []string{"i64", "i64", "i64"}, Instance: true, Requires: rafReq})
	add("java/io/RandomAccessFile", "<init>", "(Ljava/io/File;Ljava/lang/String;)V",
		&Intrinsic{Sym: "jc_raf_init_file", Ret: "void", Params: []string{"i64", "i64", "i64"}, Instance: true, Requires: rafReq})
	add("java/io/RandomAccessFile", "read", "()I", &Intrinsic{Sym: "jc_raf_read", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/io/RandomAccessFile", "read", "([B)I", &Intrinsic{Sym: "jc_raf_read_arr", Ret: "i32", Params: []string{"i64", "i64", "i32", "i32"}, Extra: []string{"i32 0", "i32 -1"}, Instance: true})
	add("java/io/RandomAccessFile", "read", "([BII)I", &Intrinsic{Sym: "jc_raf_read_arr", Ret: "i32", Params: []string{"i64", "i64", "i32", "i32"}, Instance: true})
	add("java/io/RandomAccessFile", "readFully", "([B)V", &Intrinsic{Sym: "jc_raf_read_fully", Ret: "void", Params: []string{"i64", "i64", "i32", "i32"}, Extra: []string{"i32 0", "i32 -1"}, Instance: true})
	add("java/io/RandomAccessFile", "readFully", "([BII)V", &Intrinsic{Sym: "jc_raf_read_fully", Ret: "void", Params: []string{"i64", "i64", "i32", "i32"}, Instance: true})
	add("java/io/RandomAccessFile", "write", "(I)V", &Intrinsic{Sym: "jc_raf_write1", Ret: "void", Params: []string{"i64", "i32"}, Instance: true})
	add("java/io/RandomAccessFile", "write", "([B)V", &Intrinsic{Sym: "jc_raf_write_arr", Ret: "void", Params: []string{"i64", "i64", "i32", "i32"}, Extra: []string{"i32 0", "i32 -1"}, Instance: true})
	add("java/io/RandomAccessFile", "write", "([BII)V", &Intrinsic{Sym: "jc_raf_write_arr", Ret: "void", Params: []string{"i64", "i64", "i32", "i32"}, Instance: true})
	add("java/io/RandomAccessFile", "seek", "(J)V", &Intrinsic{Sym: "jc_raf_seek", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
	add("java/io/RandomAccessFile", "getFilePointer", "()J", &Intrinsic{Sym: "jc_raf_pos", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/io/RandomAccessFile", "length", "()J", &Intrinsic{Sym: "jc_raf_length", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/io/RandomAccessFile", "setLength", "(J)V", &Intrinsic{Sym: "jc_raf_set_length", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
	add("java/io/RandomAccessFile", "close", "()V", &Intrinsic{Sym: "jc_raf_close", Ret: "void", Params: []string{"i64"}, Instance: true})
	add("java/io/RandomAccessFile", "getChannel", "()Ljava/nio/channels/FileChannel;", &Intrinsic{Sym: "jc_raf_getChannel", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: rafReq})
	add("java/nio/channels/FileChannel", "read", "(Ljava/nio/ByteBuffer;)I", &Intrinsic{Sym: "jc_fc_read", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true, Requires: rafReq})
	add("java/nio/channels/FileChannel", "write", "(Ljava/nio/ByteBuffer;)I", &Intrinsic{Sym: "jc_fc_write", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true, Requires: rafReq})
	add("java/nio/channels/FileChannel", "read", "(Ljava/nio/ByteBuffer;J)I", &Intrinsic{Sym: "jc_fc_read_at", Ret: "i32", Params: []string{"i64", "i64", "i64"}, Instance: true, Requires: rafReq})
	add("java/nio/channels/FileChannel", "write", "(Ljava/nio/ByteBuffer;J)I", &Intrinsic{Sym: "jc_fc_write_at", Ret: "i32", Params: []string{"i64", "i64", "i64"}, Instance: true, Requires: rafReq})
	add("java/nio/channels/FileChannel", "size", "()J", &Intrinsic{Sym: "jc_fc_size", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/nio/channels/FileChannel", "position", "()J", &Intrinsic{Sym: "jc_fc_position", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/nio/channels/FileChannel", "position", "(J)Ljava/nio/channels/FileChannel;", &Intrinsic{Sym: "jc_fc_position_set", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true})
	add("java/nio/channels/FileChannel", "truncate", "(J)Ljava/nio/channels/FileChannel;", &Intrinsic{Sym: "jc_fc_truncate", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true})
	add("java/nio/channels/FileChannel", "force", "()V", &Intrinsic{Sym: "jc_fc_force", Ret: "void", Params: []string{"i64", "i32"}, Instance: true, Extra: []string{"i32 0"}})
	add("java/nio/channels/FileChannel", "force", "(Z)V", &Intrinsic{Sym: "jc_fc_force", Ret: "void", Params: []string{"i64", "i32"}, Instance: true})
	add("java/nio/channels/FileChannel", "close", "()V", &Intrinsic{Sym: "jc_fc_close", Ret: "void", Params: []string{"i64"}, Instance: true})
	add("java/nio/channels/FileChannel", "isOpen", "()Z", &Intrinsic{Sym: "jc_fc_isOpen", Ret: "i32", Params: []string{"i64"}, Instance: true})
	fcOpenReq := append(append([]string{}, rafReq...), "java/nio/file/Path", "java/nio/file/OpenOption",
		"java/nio/file/StandardOpenOption", "java/nio/file/NoSuchFileException",
		"java/nio/file/FileAlreadyExistsException", "java/lang/UnsupportedOperationException",
		"java/lang/IllegalArgumentException")
	add("java/nio/channels/FileChannel", "open", "(Ljava/nio/file/Path;[Ljava/nio/file/OpenOption;)Ljava/nio/channels/FileChannel;",
		&Intrinsic{Sym: "jc_fc_open", Ret: "i64", Params: []string{"i64", "i64", "i64"}, Extra: []string{"i64 0"}, Requires: fcOpenReq})
	add("java/nio/channels/FileChannel", "open", "(Ljava/nio/file/Path;Ljava/util/Set;[Ljava/nio/file/attribute/FileAttribute;)Ljava/nio/channels/FileChannel;",
		&Intrinsic{Sym: "jc_fc_open", Ret: "i64", Params: []string{"i64", "i64", "i64"}, Requires: fcOpenReq})
	add("java/nio/channels/FileChannel", "map", "(Ljava/nio/channels/FileChannel$MapMode;JJ)Ljava/nio/MappedByteBuffer;",
		&Intrinsic{Sym: "jc_fc_map", Ret: "i64", Params: []string{"i64", "i64", "i64", "i64"}, Instance: true, Requires: rafReq})
	add("java/nio/channels/FileChannel", "lock", "()Ljava/nio/channels/FileLock;",
		&Intrinsic{Sym: "jc_fc_lock", Ret: "i64", Params: []string{"i64", "i64", "i64", "i32", "i32"}, Extra: []string{"i64 0", "i64 9223372036854775807", "i32 0", "i32 0"}, Instance: true, Requires: rafReq})
	add("java/nio/channels/FileChannel", "lock", "(JJZ)Ljava/nio/channels/FileLock;",
		&Intrinsic{Sym: "jc_fc_lock", Ret: "i64", Params: []string{"i64", "i64", "i64", "i32", "i32"}, Extra: []string{"i32 0"}, Instance: true, Requires: rafReq})
	add("java/nio/channels/FileChannel", "tryLock", "()Ljava/nio/channels/FileLock;",
		&Intrinsic{Sym: "jc_fc_lock", Ret: "i64", Params: []string{"i64", "i64", "i64", "i32", "i32"}, Extra: []string{"i64 0", "i64 9223372036854775807", "i32 0", "i32 1"}, Instance: true, Requires: rafReq})
	add("java/nio/channels/FileChannel", "tryLock", "(JJZ)Ljava/nio/channels/FileLock;",
		&Intrinsic{Sym: "jc_fc_lock", Ret: "i64", Params: []string{"i64", "i64", "i64", "i32", "i32"}, Extra: []string{"i32 1"}, Instance: true, Requires: rafReq})
	add("java/nio/channels/FileLock", "release", "()V", &Intrinsic{Sym: "jc_filelock_release", Ret: "void", Params: []string{"i64"}, Instance: true, Requires: rafReq})
	add("java/nio/channels/FileLock", "isValid", "()Z", &Intrinsic{Sym: "jc_filelock_isValid", Ret: "i32", Params: []string{"i64"}, Instance: true, Requires: rafReq})
	add("java/nio/channels/FileLock", "isShared", "()Z", &Intrinsic{Sym: "jc_filelock_isShared", Ret: "i32", Params: []string{"i64"}, Instance: true, Requires: rafReq})
	add("java/nio/channels/FileLock", "isExclusive", "()Z", &Intrinsic{Sym: "jc_filelock_isExclusive", Ret: "i32", Params: []string{"i64"}, Instance: true, Requires: rafReq})
	add("java/nio/channels/FileLock", "position", "()J", &Intrinsic{Sym: "jc_filelock_position", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: rafReq})
	add("java/nio/channels/FileLock", "size", "()J", &Intrinsic{Sym: "jc_filelock_size", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: rafReq})
	add("java/nio/channels/FileLock", "channel", "()Ljava/nio/channels/FileChannel;", &Intrinsic{Sym: "jc_filelock_channel", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: rafReq})
	add("java/nio/channels/FileChannel$MapMode", "name", "()Ljava/lang/String;", &Intrinsic{Sym: "jc_mapmode_name", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: rafReq})
	add("java/nio/channels/FileChannel$MapMode", "toString", "()Ljava/lang/String;", &Intrinsic{Sym: "jc_mapmode_name", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: rafReq})

	// java.util.Timer / TimerTask and sun.misc.Signal.
	timerReq := []string{"java/util/Timer", "java/util/TimerTask", "java/util/Date",
		"java/lang/IllegalArgumentException", "java/lang/IllegalStateException"}
	add("java/util/Timer", "<init>", "()V", &Intrinsic{Sym: "jc_jtimer_init", Ret: "void", Params: []string{"i64", "i32"}, Extra: []string{"i32 0"}, Instance: true, Requires: timerReq})
	add("java/util/Timer", "<init>", "(Z)V", &Intrinsic{Sym: "jc_jtimer_init", Ret: "void", Params: []string{"i64", "i32"}, Instance: true, Requires: timerReq})
	add("java/util/Timer", "<init>", "(Ljava/lang/String;)V", &Intrinsic{Sym: "jc_jtimer_init", Ret: "void", Params: []string{"i64", "i32"}, Extra: []string{"i32 0"}, Instance: true, Requires: timerReq})
	add("java/util/Timer", "<init>", "(Ljava/lang/String;Z)V", &Intrinsic{Sym: "jc_jtimer_init", Ret: "void", Params: []string{"i64", "i32"}, Instance: true, Requires: timerReq})
	// schedule(TimerTask, long delay)
	add("java/util/Timer", "schedule", "(Ljava/util/TimerTask;J)V",
		&Intrinsic{Sym: "jc_jtimer_schedule", Ret: "void", Params: []string{"i64", "i64", "i64", "i64", "i32"},
			Extra: []string{"i64 0", "i32 0"}, Instance: true, Requires: timerReq})
	add("java/util/Timer", "schedule", "(Ljava/util/TimerTask;JJ)V",
		&Intrinsic{Sym: "jc_jtimer_schedule", Ret: "void", Params: []string{"i64", "i64", "i64", "i64", "i32"},
			Extra: []string{"i32 0"}, Instance: true, Requires: timerReq})
	add("java/util/Timer", "scheduleAtFixedRate", "(Ljava/util/TimerTask;JJ)V",
		&Intrinsic{Sym: "jc_jtimer_schedule", Ret: "void", Params: []string{"i64", "i64", "i64", "i64", "i32"},
			Extra: []string{"i32 1"}, Instance: true, Requires: timerReq})
	add("java/util/Timer", "schedule", "(Ljava/util/TimerTask;Ljava/util/Date;)V",
		&Intrinsic{Sym: "jc_jtimer_schedule_at", Ret: "void", Params: []string{"i64", "i64", "i64", "i64", "i32"},
			Extra: []string{"i64 0", "i32 0"}, Instance: true, Requires: timerReq})
	add("java/util/Timer", "schedule", "(Ljava/util/TimerTask;Ljava/util/Date;J)V",
		&Intrinsic{Sym: "jc_jtimer_schedule_at", Ret: "void", Params: []string{"i64", "i64", "i64", "i64", "i32"},
			Extra: []string{"i32 0"}, Instance: true, Requires: timerReq})
	add("java/util/Timer", "scheduleAtFixedRate", "(Ljava/util/TimerTask;Ljava/util/Date;J)V",
		&Intrinsic{Sym: "jc_jtimer_schedule_at", Ret: "void", Params: []string{"i64", "i64", "i64", "i64", "i32"},
			Extra: []string{"i32 1"}, Instance: true, Requires: timerReq})
	add("java/util/Timer", "cancel", "()V", &Intrinsic{Sym: "jc_jtimer_cancel", Ret: "void", Params: []string{"i64"}, Instance: true, Requires: timerReq})
	add("java/util/Timer", "purge", "()I", &Intrinsic{Sym: "jc_jtimer_purge", Ret: "i32", Params: []string{"i64"}, Instance: true, Requires: timerReq})
	add("java/util/TimerTask", "<init>", "()V", &Intrinsic{Sym: "jc_timertask_init", Ret: "void", Params: []string{"i64"}, Instance: true, Requires: timerReq})
	add("java/util/TimerTask", "cancel", "()Z", &Intrinsic{Sym: "jc_timertask_cancel", Ret: "i32", Params: []string{"i64"}, Instance: true, Requires: timerReq})
	add("java/util/TimerTask", "scheduledExecutionTime", "()J", &Intrinsic{Sym: "jc_timertask_scheduledExecutionTime", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: timerReq})

	sigReq := []string{"sun/misc/Signal", "sun/misc/SignalHandler", "jc/SignalDefaultHandler",
		"jc/SignalTermHandler", "java/lang/IllegalArgumentException"}
	add("sun/misc/Signal", "<init>", "(Ljava/lang/String;)V", &Intrinsic{Sym: "jc_sun_signal_new_name", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Requires: sigReq})
	add("sun/misc/Signal", "<init>", "(I)V", &Intrinsic{Sym: "jc_sun_signal_new_number", Ret: "void", Params: []string{"i64", "i32"}, Instance: true, Requires: sigReq})
	add("sun/misc/Signal", "getName", "()Ljava/lang/String;", &Intrinsic{Sym: "jc_sun_signal_getName", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: sigReq})
	add("sun/misc/Signal", "getNumber", "()I", &Intrinsic{Sym: "jc_sun_signal_getNumber", Ret: "i32", Params: []string{"i64"}, Instance: true, Requires: sigReq})
	add("sun/misc/Signal", "toString", "()Ljava/lang/String;", &Intrinsic{Sym: "jc_sun_signal_toString", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: sigReq})
	add("sun/misc/Signal", "handle", "(Lsun/misc/Signal;Lsun/misc/SignalHandler;)Lsun/misc/SignalHandler;", &Intrinsic{Sym: "jc_sun_signal_handle", Ret: "i64", Params: []string{"i64", "i64"}, Requires: sigReq})
	add("sun/misc/Signal", "raise", "(Lsun/misc/Signal;)V", &Intrinsic{Sym: "jc_sun_signal_raise", Ret: "void", Params: []string{"i64"}, Requires: sigReq})
	add("sun/misc/Signal", "equals", "(Ljava/lang/Object;)Z", &Intrinsic{Sym: "jc_sun_signal_equals", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true, Requires: sigReq})
	add("sun/misc/Signal", "hashCode", "()I", &Intrinsic{Sym: "jc_sun_signal_hashCode", Ret: "i32", Params: []string{"i64"}, Instance: true, Requires: sigReq})
	add("jc/SignalDefaultHandler", "handle", "(Lsun/misc/Signal;)V", &Intrinsic{Sym: "jc_sun_signal_default_handle", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Requires: sigReq})
	add("jc/SignalTermHandler", "handle", "(Lsun/misc/Signal;)V", &Intrinsic{Sym: "jc_sun_signal_term_handle", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Requires: sigReq})
	for _, owner := range []string{"java/nio/channels/SeekableByteChannel", "java/nio/channels/ReadableByteChannel"} {
		add(owner, "read", "(Ljava/nio/ByteBuffer;)I", &Intrinsic{Sym: "jc_sbc_read", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true, Requires: nioReq})
	}
	for _, owner := range []string{"java/nio/channels/SeekableByteChannel", "java/nio/channels/WritableByteChannel"} {
		add(owner, "write", "(Ljava/nio/ByteBuffer;)I", &Intrinsic{Sym: "jc_sbc_write", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true, Requires: nioReq})
	}
	add("java/nio/channels/SeekableByteChannel", "position", "()J", &Intrinsic{Sym: "jc_sbc_position", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: nioReq})
	add("java/nio/channels/SeekableByteChannel", "position", "(J)Ljava/nio/channels/SeekableByteChannel;", &Intrinsic{Sym: "jc_sbc_position_set", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: nioReq})
	add("java/nio/channels/SeekableByteChannel", "size", "()J", &Intrinsic{Sym: "jc_sbc_size", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: nioReq})
	add("java/nio/channels/SeekableByteChannel", "truncate", "(J)Ljava/nio/channels/SeekableByteChannel;", &Intrinsic{Sym: "jc_sbc_truncate", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: nioReq})
	for _, owner := range []string{"java/nio/channels/SeekableByteChannel", "java/nio/channels/Channel"} {
		add(owner, "isOpen", "()Z", &Intrinsic{Sym: "jc_sbc_isOpen", Ret: "i32", Params: []string{"i64"}, Instance: true, Requires: nioReq})
		add(owner, "close", "()V", &Intrinsic{Sym: "jc_sbc_close", Ret: "void", Params: []string{"i64"}, Instance: true, Requires: nioReq})
	}
	nstatic("java/nio/file/Files", "lines", "(Ljava/nio/file/Path;)Ljava/util/stream/Stream;", "jc_files_lines", "i64", "i64")
	nstatic("java/nio/file/Files", "lines", "(Ljava/nio/file/Path;Ljava/nio/charset/Charset;)Ljava/util/stream/Stream;", "jc_files_lines_cs", "i64", "i64", "i64")
	nstatic("java/nio/file/Files", "list", "(Ljava/nio/file/Path;)Ljava/util/stream/Stream;", "jc_files_list", "i64", "i64")
	nstatic("java/nio/file/Files", "newDirectoryStream", "(Ljava/nio/file/Path;)Ljava/nio/file/DirectoryStream;", "jc_files_newDirectoryStream", "i64", "i64")
	nstatic("java/nio/file/Files", "newDirectoryStream", "(Ljava/nio/file/Path;Ljava/lang/String;)Ljava/nio/file/DirectoryStream;", "jc_files_newDirectoryStream_glob", "i64", "i64", "i64")
	nstatic("java/nio/file/Files", "newDirectoryStream", "(Ljava/nio/file/Path;Ljava/nio/file/DirectoryStream$Filter;)Ljava/nio/file/DirectoryStream;", "jc_files_newDirectoryStream_filter", "i64", "i64", "i64")
	nstatic("java/nio/file/Files", "newByteChannel", "(Ljava/nio/file/Path;Ljava/util/Set;[Ljava/nio/file/attribute/FileAttribute;)Ljava/nio/channels/SeekableByteChannel;", "jc_files_newByteChannel", "i64", "i64", "i64", "i64")
	nstatic("java/nio/file/Files", "newByteChannel", "(Ljava/nio/file/Path;[Ljava/nio/file/OpenOption;)Ljava/nio/channels/SeekableByteChannel;", "jc_sbc_open", "i64", "i64", "i64")
	nstatic("java/nio/file/Files", "walk", "(Ljava/nio/file/Path;[Ljava/nio/file/FileVisitOption;)Ljava/util/stream/Stream;", "jc_files_walk", "i64", "i64", "i64")
	nstatic("java/nio/file/Files", "walk", "(Ljava/nio/file/Path;I[Ljava/nio/file/FileVisitOption;)Ljava/util/stream/Stream;", "jc_files_walk_depth", "i64", "i64", "i32", "i64")
	nstatic("java/nio/file/Files", "find", "(Ljava/nio/file/Path;ILjava/util/function/BiPredicate;)Ljava/util/stream/Stream;", "jc_files_find", "i64", "i64", "i32", "i64")
	nstatic("java/nio/file/Files", "find", "(Ljava/nio/file/Path;ILjava/util/function/BiPredicate;[Ljava/nio/file/FileVisitOption;)Ljava/util/stream/Stream;", "jc_files_find_opts", "i64", "i64", "i32", "i64", "i64")
	streambuf := append(append([]string{}, nioReq...), "java/io/FileInputStream", "java/io/FileOutputStream")
	add("java/nio/file/Files", "newInputStream", "(Ljava/nio/file/Path;[Ljava/nio/file/OpenOption;)Ljava/io/InputStream;",
		&Intrinsic{Sym: "jc_files_newInputStream", Ret: "i64", Params: []string{"i64", "i64"}, Requires: streambuf})
	add("java/nio/file/Files", "newOutputStream", "(Ljava/nio/file/Path;[Ljava/nio/file/OpenOption;)Ljava/io/OutputStream;",
		&Intrinsic{Sym: "jc_files_newOutputStream", Ret: "i64", Params: []string{"i64", "i64"}, Requires: streambuf})
	nstatic("java/nio/file/Files", "walkFileTree", "(Ljava/nio/file/Path;Ljava/nio/file/FileVisitor;)Ljava/nio/file/Path;",
		"jc_files_walkFileTree", "i64", "i64", "i64")
	nstatic("java/nio/file/Files", "walkFileTree", "(Ljava/nio/file/Path;Ljava/util/Set;ILjava/nio/file/FileVisitor;)Ljava/nio/file/Path;",
		"jc_files_walkFileTree_opts", "i64", "i64", "i64", "i32", "i64")
	nstatic("java/nio/file/Files", "readAllBytes", "(Ljava/nio/file/Path;)[B", "jc_files_readAllBytes", "i64", "i64")
	nstatic("java/nio/file/Files", "write", "(Ljava/nio/file/Path;[B[Ljava/nio/file/OpenOption;)Ljava/nio/file/Path;", "jc_files_write", "i64", "i64", "i64", "i64")
	nstatic("java/nio/file/Files", "exists", "(Ljava/nio/file/Path;[Ljava/nio/file/LinkOption;)Z", "jc_files_exists", "i32", "i64", "i64")
	nstatic("java/nio/file/Files", "notExists", "(Ljava/nio/file/Path;[Ljava/nio/file/LinkOption;)Z", "jc_files_notExists", "i32", "i64", "i64")
	nstatic("java/nio/file/Files", "isDirectory", "(Ljava/nio/file/Path;[Ljava/nio/file/LinkOption;)Z", "jc_files_isDirectory", "i32", "i64", "i64")
	nstatic("java/nio/file/Files", "isRegularFile", "(Ljava/nio/file/Path;[Ljava/nio/file/LinkOption;)Z", "jc_files_isRegularFile", "i32", "i64", "i64")
	nstatic("java/nio/file/Files", "isSymbolicLink", "(Ljava/nio/file/Path;)Z", "jc_files_isSymbolicLink", "i32", "i64")
	nstatic("java/nio/file/Files", "isHidden", "(Ljava/nio/file/Path;)Z", "jc_files_isHidden", "i32", "i64")
	nstatic("java/nio/file/Files", "isReadable", "(Ljava/nio/file/Path;)Z", "jc_files_isReadable", "i32", "i64")
	nstatic("java/nio/file/Files", "isWritable", "(Ljava/nio/file/Path;)Z", "jc_files_isWritable", "i32", "i64")
	nstatic("java/nio/file/Files", "isExecutable", "(Ljava/nio/file/Path;)Z", "jc_files_isExecutable", "i32", "i64")
	nstatic("java/nio/file/Files", "size", "(Ljava/nio/file/Path;)J", "jc_files_size", "i64", "i64")
	nstatic("java/nio/file/Files", "getLastModifiedTime", "(Ljava/nio/file/Path;[Ljava/nio/file/LinkOption;)Ljava/nio/file/attribute/FileTime;", "jc_files_getLastModifiedTime", "i64", "i64", "i64")
	nstatic("java/nio/file/Files", "setLastModifiedTime", "(Ljava/nio/file/Path;Ljava/nio/file/attribute/FileTime;)Ljava/nio/file/Path;", "jc_files_setLastModifiedTime", "i64", "i64", "i64")
	nstatic("java/nio/file/Files", "createDirectories", "(Ljava/nio/file/Path;[Ljava/nio/file/attribute/FileAttribute;)Ljava/nio/file/Path;", "jc_files_createDirectories", "i64", "i64", "i64")
	nstatic("java/nio/file/Files", "createDirectory", "(Ljava/nio/file/Path;[Ljava/nio/file/attribute/FileAttribute;)Ljava/nio/file/Path;", "jc_files_createDirectory", "i64", "i64", "i64")
	nstatic("java/nio/file/Files", "createFile", "(Ljava/nio/file/Path;[Ljava/nio/file/attribute/FileAttribute;)Ljava/nio/file/Path;", "jc_files_createFile", "i64", "i64", "i64")
	nstatic("java/nio/file/Files", "createSymbolicLink", "(Ljava/nio/file/Path;Ljava/nio/file/Path;[Ljava/nio/file/attribute/FileAttribute;)Ljava/nio/file/Path;", "jc_files_createSymbolicLink", "i64", "i64", "i64", "i64")
	nstatic("java/nio/file/Files", "createLink", "(Ljava/nio/file/Path;Ljava/nio/file/Path;)Ljava/nio/file/Path;", "jc_files_createLink", "i64", "i64", "i64")
	nstatic("java/nio/file/Files", "readSymbolicLink", "(Ljava/nio/file/Path;)Ljava/nio/file/Path;", "jc_files_readSymbolicLink", "i64", "i64")
	nstatic("java/nio/file/Files", "delete", "(Ljava/nio/file/Path;)V", "jc_files_delete", "void", "i64")
	nstatic("java/nio/file/Files", "deleteIfExists", "(Ljava/nio/file/Path;)Z", "jc_files_deleteIfExists", "i32", "i64")
	nstatic("java/nio/file/Files", "copy", "(Ljava/nio/file/Path;Ljava/nio/file/Path;[Ljava/nio/file/CopyOption;)Ljava/nio/file/Path;", "jc_files_copy", "i64", "i64", "i64", "i64")
	nstatic("java/nio/file/Files", "createTempFile", "(Ljava/lang/String;Ljava/lang/String;[Ljava/nio/file/attribute/FileAttribute;)Ljava/nio/file/Path;", "jc_files_createTempFile_default", "i64", "i64", "i64", "i64")
	nstatic("java/nio/file/Files", "createTempFile", "(Ljava/nio/file/Path;Ljava/lang/String;Ljava/lang/String;[Ljava/nio/file/attribute/FileAttribute;)Ljava/nio/file/Path;", "jc_files_createTempFile", "i64", "i64", "i64", "i64", "i64")
	streamCopyReq := append(append([]string{}, streambuf...), "java/io/InputStream", "java/io/OutputStream")
	add("java/nio/file/Files", "copy", "(Ljava/io/InputStream;Ljava/nio/file/Path;[Ljava/nio/file/CopyOption;)J", &Intrinsic{Sym: "jc_files_copy_in_stream", Ret: "i64", Params: []string{"i64", "i64", "i64"}, Requires: streamCopyReq})
	add("java/nio/file/Files", "copy", "(Ljava/nio/file/Path;Ljava/io/OutputStream;)J", &Intrinsic{Sym: "jc_files_copy_out_stream", Ret: "i64", Params: []string{"i64", "i64"}, Requires: streamCopyReq})
	nstatic("java/nio/file/Files", "move", "(Ljava/nio/file/Path;Ljava/nio/file/Path;[Ljava/nio/file/CopyOption;)Ljava/nio/file/Path;", "jc_files_move", "i64", "i64", "i64", "i64")
	nstatic("java/nio/file/Files", "isSameFile", "(Ljava/nio/file/Path;Ljava/nio/file/Path;)Z", "jc_files_isSameFile", "i32", "i64", "i64")
	nstatic("java/nio/file/Files", "readAllLines", "(Ljava/nio/file/Path;)Ljava/util/List;", "jc_files_readAllLines", "i64", "i64")
	nstatic("java/nio/file/Files", "readAllLines", "(Ljava/nio/file/Path;Ljava/nio/charset/Charset;)Ljava/util/List;", "jc_files_readAllLines_cs", "i64", "i64", "i64")
	nstatic("java/nio/file/Files", "newBufferedReader", "(Ljava/nio/file/Path;)Ljava/io/BufferedReader;", "jc_files_newBufferedReader", "i64", "i64")
	nstatic("java/nio/file/Files", "newBufferedReader", "(Ljava/nio/file/Path;Ljava/nio/charset/Charset;)Ljava/io/BufferedReader;", "jc_files_newBufferedReader_cs", "i64", "i64", "i64")
	nstatic("java/nio/file/Files", "newBufferedWriter", "(Ljava/nio/file/Path;[Ljava/nio/file/OpenOption;)Ljava/io/BufferedWriter;", "jc_files_newBufferedWriter", "i64", "i64", "i64")
	nstatic("java/nio/file/Files", "readAttributes", "(Ljava/nio/file/Path;Ljava/lang/Class;[Ljava/nio/file/LinkOption;)Ljava/nio/file/attribute/BasicFileAttributes;", "jc_files_readAttributes", "i64", "i64", "i64", "i64")
	nstatic("java/nio/file/Files", "readAttributes", "(Ljava/nio/file/Path;Ljava/lang/String;[Ljava/nio/file/LinkOption;)Ljava/util/Map;", "jc_files_readAttributesMap", "i64", "i64", "i64", "i64")
	nstatic("java/nio/file/Files", "getAttribute", "(Ljava/nio/file/Path;Ljava/lang/String;[Ljava/nio/file/LinkOption;)Ljava/lang/Object;", "jc_files_getAttribute", "i64", "i64", "i64", "i64")
	nstatic("java/nio/file/Files", "setAttribute", "(Ljava/nio/file/Path;Ljava/lang/String;Ljava/lang/Object;[Ljava/nio/file/LinkOption;)Ljava/nio/file/Path;", "jc_files_setAttribute", "i64", "i64", "i64", "i64", "i64")
	nstatic("java/nio/file/Files", "getFileAttributeView", "(Ljava/nio/file/Path;Ljava/lang/Class;[Ljava/nio/file/LinkOption;)Ljava/nio/file/attribute/FileAttributeView;", "jc_files_getFileAttributeView", "i64", "i64", "i64", "i64")
	nstatic("java/nio/file/Files", "getPosixFilePermissions", "(Ljava/nio/file/Path;[Ljava/nio/file/LinkOption;)Ljava/util/Set;", "jc_files_getPosixFilePermissions", "i64", "i64", "i64")
	nstatic("java/nio/file/Files", "setPosixFilePermissions", "(Ljava/nio/file/Path;Ljava/util/Set;)Ljava/nio/file/Path;", "jc_files_setPosixFilePermissions", "i64", "i64", "i64")
	nstatic("java/nio/file/Files", "getOwner", "(Ljava/nio/file/Path;[Ljava/nio/file/LinkOption;)Ljava/nio/file/attribute/UserPrincipal;", "jc_files_getOwner", "i64", "i64", "i64")
	nstatic("java/nio/file/Files", "setOwner", "(Ljava/nio/file/Path;Ljava/nio/file/attribute/UserPrincipal;)Ljava/nio/file/Path;", "jc_files_setOwner", "i64", "i64", "i64")

	// BasicFileAttributes / PosixFileAttributes / DosFileAttributes.
	bfa := func(name, desc, sym, ret string) {
		ninst("java/nio/file/attribute/BasicFileAttributes", name, desc, sym, ret)
	}
	bfa("size", "()J", "jc_attrs_size", "i64")
	bfa("isDirectory", "()Z", "jc_attrs_isDirectory", "i32")
	bfa("isRegularFile", "()Z", "jc_attrs_isRegularFile", "i32")
	bfa("isSymbolicLink", "()Z", "jc_attrs_isSymbolicLink", "i32")
	bfa("isOther", "()Z", "jc_attrs_isOther", "i32")
	bfa("lastModifiedTime", "()Ljava/nio/file/attribute/FileTime;", "jc_attrs_lastModifiedTime", "i64")
	bfa("lastAccessTime", "()Ljava/nio/file/attribute/FileTime;", "jc_attrs_lastAccessTime", "i64")
	bfa("creationTime", "()Ljava/nio/file/attribute/FileTime;", "jc_attrs_creationTime", "i64")
	bfa("fileKey", "()Ljava/lang/Object;", "jc_attrs_fileKey", "i64")
	ninst("java/nio/file/attribute/PosixFileAttributes", "permissions", "()Ljava/util/Set;", "jc_attrs_permissions", "i64")
	ninst("java/nio/file/attribute/PosixFileAttributes", "owner", "()Ljava/nio/file/attribute/UserPrincipal;", "jc_attrs_owner", "i64")
	ninst("java/nio/file/attribute/PosixFileAttributes", "group", "()Ljava/nio/file/attribute/GroupPrincipal;", "jc_attrs_group", "i64")
	ninst("java/nio/file/attribute/DosFileAttributes", "isReadOnly", "()Z", "jc_attrs_dos_isReadOnly", "i32")
	ninst("java/nio/file/attribute/DosFileAttributes", "isHidden", "()Z", "jc_attrs_dos_isHidden", "i32")
	ninst("java/nio/file/attribute/DosFileAttributes", "isArchive", "()Z", "jc_attrs_dos_isArchive", "i32")
	ninst("java/nio/file/attribute/DosFileAttributes", "isSystem", "()Z", "jc_attrs_dos_isSystem", "i32")

	// FileTime.
	nstatic("java/nio/file/attribute/FileTime", "from", "(JLjava/util/concurrent/TimeUnit;)Ljava/nio/file/attribute/FileTime;", "jc_filetime_from", "i64", "i64", "i64")
	nstatic("java/nio/file/attribute/FileTime", "fromMillis", "(J)Ljava/nio/file/attribute/FileTime;", "jc_filetime_fromMillis", "i64", "i64")
	nstatic("java/nio/file/attribute/FileTime", "from", "(Ljava/time/Instant;)Ljava/nio/file/attribute/FileTime;", "jc_filetime_fromInstant", "i64", "i64")
	ninst("java/nio/file/attribute/FileTime", "toMillis", "()J", "jc_filetime_toMillis", "i64")
	ninst("java/nio/file/attribute/FileTime", "to", "(Ljava/util/concurrent/TimeUnit;)J", "jc_filetime_to", "i64", "i64")
	ninst("java/nio/file/attribute/FileTime", "toInstant", "()Ljava/time/Instant;", "jc_filetime_toInstant", "i64")
	ninst("java/nio/file/attribute/FileTime", "equals", "(Ljava/lang/Object;)Z", "jc_filetime_equals", "i32", "i64")
	ninst("java/nio/file/attribute/FileTime", "hashCode", "()I", "jc_filetime_hashCode", "i32")
	ninst("java/nio/file/attribute/FileTime", "compareTo", "(Ljava/nio/file/attribute/FileTime;)I", "jc_filetime_compareTo", "i32", "i64")
	ninst("java/nio/file/attribute/FileTime", "compareTo", "(Ljava/lang/Object;)I", "jc_filetime_compareTo", "i32", "i64")
	ninst("java/nio/file/attribute/FileTime", "toString", "()Ljava/lang/String;", "jc_filetime_toString", "i64")

	// PosixFilePermissions / FileAttribute / principals.
	nstatic("java/nio/file/attribute/PosixFilePermissions", "fromString", "(Ljava/lang/String;)Ljava/util/Set;", "jc_posixperms_fromString", "i64", "i64")
	nstatic("java/nio/file/attribute/PosixFilePermissions", "toString", "(Ljava/util/Set;)Ljava/lang/String;", "jc_posixperms_toString", "i64", "i64")
	nstatic("java/nio/file/attribute/PosixFilePermissions", "asFileAttribute", "(Ljava/util/Set;)Ljava/nio/file/attribute/FileAttribute;", "jc_posixperms_asFileAttribute", "i64", "i64")
	ninst("java/nio/file/attribute/FileAttribute", "name", "()Ljava/lang/String;", "jc_fileattr_name", "i64")
	ninst("java/nio/file/attribute/FileAttribute", "value", "()Ljava/lang/Object;", "jc_fileattr_value", "i64")
	ninst("java/nio/file/attribute/UserPrincipal", "getName", "()Ljava/lang/String;", "jc_principal_getName", "i64")
	ninst("java/nio/file/attribute/UserPrincipal", "toString", "()Ljava/lang/String;", "jc_principal_toString", "i64")
	ninst("java/nio/file/attribute/UserPrincipal", "equals", "(Ljava/lang/Object;)Z", "jc_principal_equals", "i32", "i64")
	ninst("java/nio/file/attribute/UserPrincipal", "hashCode", "()I", "jc_principal_hashCode", "i32")

	// File attribute views.
	ninst("java/nio/file/attribute/BasicFileAttributeView", "name", "()Ljava/lang/String;", "jc_fs_view_name", "i64")
	ninst("java/nio/file/attribute/BasicFileAttributeView", "readAttributes", "()Ljava/nio/file/attribute/BasicFileAttributes;", "jc_fs_view_read", "i64")
	ninst("java/nio/file/attribute/BasicFileAttributeView", "setTimes", "(Ljava/nio/file/attribute/FileTime;Ljava/nio/file/attribute/FileTime;Ljava/nio/file/attribute/FileTime;)V", "jc_fs_view_setTimes", "void", "i64", "i64", "i64")
	ninst("java/nio/file/attribute/PosixFileAttributeView", "name", "()Ljava/lang/String;", "jc_fs_view_name", "i64")
	ninst("java/nio/file/attribute/PosixFileAttributeView", "readAttributes", "()Ljava/nio/file/attribute/PosixFileAttributes;", "jc_fs_view_read", "i64")
	ninst("java/nio/file/attribute/PosixFileAttributeView", "setPermissions", "(Ljava/util/Set;)V", "jc_fs_view_setPermissions", "void", "i64")
	ninst("java/nio/file/attribute/PosixFileAttributeView", "setGroup", "(Ljava/nio/file/attribute/GroupPrincipal;)V", "jc_fs_view_setGroup", "void", "i64")
	ninst("java/nio/file/attribute/PosixFileAttributeView", "getOwner", "()Ljava/nio/file/attribute/UserPrincipal;", "jc_fs_view_getOwner", "i64")
	ninst("java/nio/file/attribute/PosixFileAttributeView", "setOwner", "(Ljava/nio/file/attribute/UserPrincipal;)V", "jc_fs_view_setOwner", "void", "i64")
	ninst("java/nio/file/attribute/FileOwnerAttributeView", "name", "()Ljava/lang/String;", "jc_fs_view_name", "i64")
	ninst("java/nio/file/attribute/FileOwnerAttributeView", "getOwner", "()Ljava/nio/file/attribute/UserPrincipal;", "jc_fs_view_getOwner", "i64")
	ninst("java/nio/file/attribute/FileOwnerAttributeView", "setOwner", "(Ljava/nio/file/attribute/UserPrincipal;)V", "jc_fs_view_setOwner", "void", "i64")
	ninst("java/nio/file/attribute/DosFileAttributeView", "name", "()Ljava/lang/String;", "jc_fs_view_name", "i64")
	ninst("java/nio/file/attribute/DosFileAttributeView", "readAttributes", "()Ljava/nio/file/attribute/DosFileAttributes;", "jc_fs_view_read", "i64")
	add("java/nio/file/attribute/DosFileAttributeView", "setReadOnly", "(Z)V",
		&Intrinsic{Sym: "jc_fs_view_setDos", Ret: "void", Params: []string{"i64", "i32", "i32"}, Extra: []string{"i32 0"}, Instance: true, Requires: nioReq})
	add("java/nio/file/attribute/DosFileAttributeView", "setHidden", "(Z)V",
		&Intrinsic{Sym: "jc_fs_view_setDos", Ret: "void", Params: []string{"i64", "i32", "i32"}, Extra: []string{"i32 1"}, Instance: true, Requires: nioReq})
	add("java/nio/file/attribute/DosFileAttributeView", "setSystem", "(Z)V",
		&Intrinsic{Sym: "jc_fs_view_setDos", Ret: "void", Params: []string{"i64", "i32", "i32"}, Extra: []string{"i32 2"}, Instance: true, Requires: nioReq})
	add("java/nio/file/attribute/DosFileAttributeView", "setArchive", "(Z)V",
		&Intrinsic{Sym: "jc_fs_view_setDos", Ret: "void", Params: []string{"i64", "i32", "i32"}, Extra: []string{"i32 3"}, Instance: true, Requires: nioReq})

	// Watch service, watch keys and events.
	ninst("java/nio/file/WatchService", "close", "()V", "jc_watchservice_close", "void")
	ninst("java/nio/file/WatchService", "poll", "()Ljava/nio/file/WatchKey;", "jc_watchservice_poll", "i64")
	ninst("java/nio/file/WatchService", "poll", "(JLjava/util/concurrent/TimeUnit;)Ljava/nio/file/WatchKey;", "jc_watchservice_poll_timeout", "i64", "i64", "i64")
	ninst("java/nio/file/WatchService", "take", "()Ljava/nio/file/WatchKey;", "jc_watchservice_take", "i64")
	ninst("java/nio/file/WatchKey", "isValid", "()Z", "jc_watchkey_isValid", "i32")
	ninst("java/nio/file/WatchKey", "pollEvents", "()Ljava/util/List;", "jc_watchkey_pollEvents", "i64")
	ninst("java/nio/file/WatchKey", "reset", "()Z", "jc_watchkey_reset", "i32")
	ninst("java/nio/file/WatchKey", "cancel", "()V", "jc_watchkey_cancel", "void")
	ninst("java/nio/file/WatchKey", "watchable", "()Ljava/nio/file/Watchable;", "jc_watchkey_watchable", "i64")
	ninst("java/nio/file/WatchEvent", "kind", "()Ljava/nio/file/WatchEvent$Kind;", "jc_watchevent_kind", "i64")
	ninst("java/nio/file/WatchEvent", "count", "()I", "jc_watchevent_count", "i32")
	ninst("java/nio/file/WatchEvent", "context", "()Ljava/lang/Object;", "jc_watchevent_context", "i64")
	ninst("java/nio/file/WatchEvent$Kind", "name", "()Ljava/lang/String;", "jc_enum_name", "i64")
	ninst("java/nio/file/WatchEvent$Kind", "toString", "()Ljava/lang/String;", "jc_enum_name", "i64")
	for _, fvr := range []struct{ name, kind string }{
		{"CONTINUE", "0"}, {"TERMINATE", "1"}, {"SKIP_SUBTREE", "2"}, {"SKIP_SIBLINGS", "3"},
	} {
		staticKinds["java/nio/file/FileVisitResult."+fvr.name] = "fvr_" + fvr.kind
	}
	nstatic("java/nio/file/Files", "newBufferedWriter", "(Ljava/nio/file/Path;Ljava/nio/charset/Charset;[Ljava/nio/file/OpenOption;)Ljava/io/BufferedWriter;", "jc_files_newBufferedWriter_cs", "i64", "i64", "i64", "i64")

	bb := func(name, desc, sym, ret string, params ...string) {
		ninst("java/nio/ByteBuffer", name, desc, sym, ret, params...)
	}
	nstatic("java/nio/ByteBuffer", "allocate", "(I)Ljava/nio/ByteBuffer;", "jc_bb_allocate", "i64", "i32")
	nstatic("java/nio/ByteBuffer", "allocateDirect", "(I)Ljava/nio/ByteBuffer;", "jc_bb_allocate_direct", "i64", "i32")
	nstatic("java/nio/ByteBuffer", "wrap", "([B)Ljava/nio/ByteBuffer;", "jc_bb_wrap", "i64", "i64")
	nstatic("java/nio/ByteBuffer", "wrap", "([BII)Ljava/nio/ByteBuffer;", "jc_bb_wrap_range", "i64", "i64", "i32", "i32")
	bb("array", "()[B", "jc_bb_array", "i64")
	bb("arrayOffset", "()I", "jc_bb_arrayOffset", "i32")
	bb("isDirect", "()Z", "jc_bb_isDirect", "i32")
	bb("hasArray", "()Z", "jc_bb_hasArray", "i32")
	bb("capacity", "()I", "jc_bb_capacity", "i32")
	bb("position", "()I", "jc_bb_position", "i32")
	bb("limit", "()I", "jc_bb_limit", "i32")
	bb("remaining", "()I", "jc_bb_remaining", "i32")
	bb("hasRemaining", "()Z", "jc_bb_hasRemaining", "i32")
	bb("position", "(I)Ljava/nio/ByteBuffer;", "jc_bb_position_set", "i64", "i32")
	bb("limit", "(I)Ljava/nio/ByteBuffer;", "jc_bb_limit_set", "i64", "i32")
	bb("flip", "()Ljava/nio/ByteBuffer;", "jc_bb_flip", "i64")
	bb("clear", "()Ljava/nio/ByteBuffer;", "jc_bb_clear", "i64")
	bb("rewind", "()Ljava/nio/ByteBuffer;", "jc_bb_rewind", "i64")
	bb("compact", "()Ljava/nio/ByteBuffer;", "jc_bb_compact", "i64")
	bb("order", "(Ljava/nio/ByteOrder;)Ljava/nio/ByteBuffer;", "jc_bb_order", "i64", "i64")
	add("java/nio/ByteOrder", "nativeOrder", "()Ljava/nio/ByteOrder;",
		&Intrinsic{Sym: "jc_byteorder_native", Ret: "i64", Requires: nioReq})
	add("java/nio/ByteOrder", "toString", "()Ljava/lang/String;",
		&Intrinsic{Sym: "jc_byteorder_toString", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: nioReq})
	// Java 8 declares flip/clear/rewind/position/limit as returning Buffer.
	for _, m := range []struct{ name, desc, sym string }{
		{"flip", "()Ljava/nio/Buffer;", "jc_bb_flip"},
		{"clear", "()Ljava/nio/Buffer;", "jc_bb_clear"},
		{"rewind", "()Ljava/nio/Buffer;", "jc_bb_rewind"},
		{"compact", "()Ljava/nio/Buffer;", "jc_bb_compact"},
		{"position", "(I)Ljava/nio/Buffer;", "jc_bb_position_set"},
		{"limit", "(I)Ljava/nio/Buffer;", "jc_bb_limit_set"},
	} {
		ps := []string{"i64"}
		if m.desc[0] == '(' && m.desc[1] != ')' {
			ps = []string{"i64", "i32"}
		}
		add("java/nio/ByteBuffer", m.name, m.desc, &Intrinsic{Sym: m.sym, Ret: "i64", Params: ps, Instance: true, Requires: nioReq})
	}
	bb("get", "()B", "jc_bb_get", "i32")
	bb("get", "(I)B", "jc_bb_get_index", "i32", "i32")
	add("java/nio/ByteBuffer", "get", "([B)Ljava/nio/ByteBuffer;", &Intrinsic{Sym: "jc_bb_get_bytes", Ret: "i64", Params: []string{"i64", "i64", "i32", "i32"}, Instance: true, Extra: []string{"i32 0", "i32 -1"}, Requires: nioReq})
	bb("get", "([BII)Ljava/nio/ByteBuffer;", "jc_bb_get_bytes", "i64", "i64", "i32", "i32")
	bb("put", "(B)Ljava/nio/ByteBuffer;", "jc_bb_put_byte", "i64", "i32")
	bb("put", "(IB)Ljava/nio/ByteBuffer;", "jc_bb_put_index", "i64", "i32", "i32")
	add("java/nio/ByteBuffer", "put", "([B)Ljava/nio/ByteBuffer;", &Intrinsic{Sym: "jc_bb_put_bytes", Ret: "i64", Params: []string{"i64", "i64", "i32", "i32"}, Instance: true, Extra: []string{"i32 0", "i32 -1"}, Requires: nioReq})
	bb("put", "([BII)Ljava/nio/ByteBuffer;", "jc_bb_put_bytes", "i64", "i64", "i32", "i32")
	bb("put", "(Ljava/nio/ByteBuffer;)Ljava/nio/ByteBuffer;", "jc_bb_put_buffer", "i64", "i64")
	bb("getChar", "()C", "jc_bb_getChar", "i32")
	bb("getChar", "(I)C", "jc_bb_getChar_at", "i32", "i32")
	bb("getShort", "()S", "jc_bb_getShort", "i32")
	bb("getShort", "(I)S", "jc_bb_getShort_at", "i32", "i32")
	bb("getInt", "()I", "jc_bb_getInt", "i32")
	bb("getInt", "(I)I", "jc_bb_getInt_at", "i32", "i32")
	bb("getLong", "()J", "jc_bb_getLong", "i64")
	bb("getLong", "(I)J", "jc_bb_getLong_at", "i64", "i32")
	bb("getFloat", "()F", "jc_bb_getFloat", "i64")
	bb("getFloat", "(I)F", "jc_bb_getFloat_at", "i64", "i32")
	bb("getDouble", "()D", "jc_bb_getDouble", "i64")
	bb("getDouble", "(I)D", "jc_bb_getDouble_at", "i64", "i32")
	bb("putChar", "(C)Ljava/nio/ByteBuffer;", "jc_bb_putChar", "i64", "i32")
	bb("putChar", "(IC)Ljava/nio/ByteBuffer;", "jc_bb_putChar_at", "i64", "i32", "i32")
	bb("putShort", "(S)Ljava/nio/ByteBuffer;", "jc_bb_putShort", "i64", "i32")
	bb("putShort", "(IS)Ljava/nio/ByteBuffer;", "jc_bb_putShort_at", "i64", "i32", "i32")
	bb("putInt", "(I)Ljava/nio/ByteBuffer;", "jc_bb_putInt", "i64", "i32")
	bb("putInt", "(II)Ljava/nio/ByteBuffer;", "jc_bb_putInt_at", "i64", "i32", "i32")
	bb("putLong", "(J)Ljava/nio/ByteBuffer;", "jc_bb_putLong", "i64", "i64")
	bb("putLong", "(IJ)Ljava/nio/ByteBuffer;", "jc_bb_putLong_at", "i64", "i32", "i64")
	bb("putFloat", "(F)Ljava/nio/ByteBuffer;", "jc_bb_putFloat", "i64", "i64")
	bb("putFloat", "(IF)Ljava/nio/ByteBuffer;", "jc_bb_putFloat_at", "i64", "i32", "i64")
	bb("putDouble", "(D)Ljava/nio/ByteBuffer;", "jc_bb_putDouble", "i64", "i64")
	bb("putDouble", "(ID)Ljava/nio/ByteBuffer;", "jc_bb_putDouble_at", "i64", "i32", "i64")
	// MappedByteBuffer methods.
	mb := func(name, desc, sym, ret string, params ...string) {
		ninst("java/nio/MappedByteBuffer", name, desc, sym, ret, params...)
	}
	mb("load", "()Ljava/nio/MappedByteBuffer;", "jc_bb_mapped_load", "i64")
	add("java/nio/MappedByteBuffer", "force", "()Ljava/nio/MappedByteBuffer;",
		&Intrinsic{Sym: "jc_bb_mapped_force_all", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: nioReq})
	add("java/nio/MappedByteBuffer", "force", "(II)Ljava/nio/MappedByteBuffer;",
		&Intrinsic{Sym: "jc_bb_mapped_force", Ret: "i64", Params: []string{"i64", "i32", "i32"}, Instance: true, Requires: nioReq})
	mb("isLoaded", "()Z", "jc_bb_mapped_isLoaded", "i32")
	mb("isReadOnly", "()Z", "jc_bb_mapped_isReadOnly", "i32")
	add("java/nio/ByteBuffer", "isReadOnly", "()Z", &Intrinsic{Sym: "jc_bb_isReadOnly", Ret: "i32", Params: []string{"i64"}, Instance: true, Requires: nioReq})

	add("java/util/Base64", "getEncoder", "()Ljava/util/Base64$Encoder;", &Intrinsic{Sym: "jc_base64_encoder", Ret: "i64", Params: []string{"i32"}, Extra: []string{"i32 0"}, Requires: nioReq})
	add("java/util/Base64", "getUrlEncoder", "()Ljava/util/Base64$Encoder;", &Intrinsic{Sym: "jc_base64_encoder", Ret: "i64", Params: []string{"i32"}, Extra: []string{"i32 1"}, Requires: nioReq})
	add("java/util/Base64", "getDecoder", "()Ljava/util/Base64$Decoder;", &Intrinsic{Sym: "jc_base64_decoder", Ret: "i64", Params: []string{"i32"}, Extra: []string{"i32 0"}, Requires: nioReq})
	add("java/util/Base64", "getUrlDecoder", "()Ljava/util/Base64$Decoder;", &Intrinsic{Sym: "jc_base64_decoder", Ret: "i64", Params: []string{"i32"}, Extra: []string{"i32 1"}, Requires: nioReq})
	ninst("java/util/Base64$Encoder", "encodeToString", "([B)Ljava/lang/String;", "jc_base64_encodeString", "i64", "i64")
	ninst("java/util/Base64$Encoder", "encode", "([B)[B", "jc_base64_encode", "i64", "i64")
	ninst("java/util/Base64$Encoder", "withoutPadding", "()Ljava/util/Base64$Encoder;", "jc_noop", "void")
	ninst("java/util/Base64$Decoder", "decode", "(Ljava/lang/String;)[B", "jc_base64_decode", "i64", "i64")

	// CompletableFuture / CompletionStage, read/write locks and ConcurrentLinkedQueue.
	cfReq := []string{"java/util/concurrent/CompletableFuture", "java/util/concurrent/CompletionStage",
		"java/util/concurrent/Future", "java/util/concurrent/Executor",
		"java/util/function/Supplier", "java/util/function/Function",
		"java/util/function/Consumer", "java/util/function/BiFunction",
		"java/util/function/BiConsumer", "java/lang/Runnable",
		"java/util/concurrent/TimeUnit", "java/util/concurrent/TimeoutException",
		"java/util/concurrent/CancellationException",
		"java/util/concurrent/CompletableFuture$DelayedExecutor",
		"java/util/concurrent/ExecutionException", "java/util/concurrent/CompletionException",
		"jc/CfTask",
		"java/util/concurrent/locks/Lock", "java/util/concurrent/locks/ReadWriteLock",
		"java/util/concurrent/locks/ReentrantReadWriteLock",
		"java/util/concurrent/locks/ReentrantReadWriteLock$ReadLock",
		"java/util/concurrent/locks/ReentrantReadWriteLock$WriteLock",
		"java/util/concurrent/ConcurrentLinkedQueue", "java/util/Iterator"}
	cfOwner := "java/util/concurrent/CompletableFuture"
	csOwner := "java/util/concurrent/CompletionStage"
	cfOwners := []string{cfOwner, csOwner}
	cfinst := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret, Params: params, Instance: true, Requires: cfReq})
	}
	// CompletableFuture static factories, combinators and timeout helpers.
	add(cfOwner, "supplyAsync", "(Ljava/util/function/Supplier;)Ljava/util/concurrent/CompletableFuture;",
		&Intrinsic{Sym: "jc_cf_supply_async", Ret: "i64", Params: []string{"i64", "i64", "i32"},
			Extra: []string{"i64 0", "i32 0"}, Requires: cfReq})
	add(cfOwner, "supplyAsync", "(Ljava/util/function/Supplier;Ljava/util/concurrent/Executor;)Ljava/util/concurrent/CompletableFuture;",
		&Intrinsic{Sym: "jc_cf_supply_async", Ret: "i64", Params: []string{"i64", "i64", "i32"},
			Extra: []string{"i32 1"}, Requires: cfReq})
	add(cfOwner, "runAsync", "(Ljava/lang/Runnable;)Ljava/util/concurrent/CompletableFuture;",
		&Intrinsic{Sym: "jc_cf_run_async", Ret: "i64", Params: []string{"i64", "i64", "i32"},
			Extra: []string{"i64 0", "i32 0"}, Requires: cfReq})
	add(cfOwner, "runAsync", "(Ljava/lang/Runnable;Ljava/util/concurrent/Executor;)Ljava/util/concurrent/CompletableFuture;",
		&Intrinsic{Sym: "jc_cf_run_async", Ret: "i64", Params: []string{"i64", "i64", "i32"},
			Extra: []string{"i32 1"}, Requires: cfReq})
	add(cfOwner, "completedFuture", "(Ljava/lang/Object;)Ljava/util/concurrent/CompletableFuture;",
		&Intrinsic{Sym: "jc_cf_completed", Ret: "i64", Params: []string{"i64"}, Requires: cfReq})
	add(cfOwner, "completedStage", "(Ljava/lang/Object;)Ljava/util/concurrent/CompletionStage;",
		&Intrinsic{Sym: "jc_cf_completed", Ret: "i64", Params: []string{"i64"}, Requires: cfReq})
	add(cfOwner, "failedFuture", "(Ljava/lang/Throwable;)Ljava/util/concurrent/CompletableFuture;",
		&Intrinsic{Sym: "jc_cf_failed", Ret: "i64", Params: []string{"i64"}, Requires: cfReq})
	add(cfOwner, "failedStage", "(Ljava/lang/Throwable;)Ljava/util/concurrent/CompletionStage;",
		&Intrinsic{Sym: "jc_cf_failed", Ret: "i64", Params: []string{"i64"}, Requires: cfReq})
	add(cfOwner, "allOf", "([Ljava/util/concurrent/CompletableFuture;)Ljava/util/concurrent/CompletableFuture;",
		&Intrinsic{Sym: "jc_cf_allOf", Ret: "i64", Params: []string{"i64"}, Requires: cfReq})
	add(cfOwner, "anyOf", "([Ljava/util/concurrent/CompletableFuture;)Ljava/util/concurrent/CompletableFuture;",
		&Intrinsic{Sym: "jc_cf_anyOf", Ret: "i64", Params: []string{"i64"}, Requires: cfReq})
	add(cfOwner, "delayedExecutor", "(JLjava/util/concurrent/TimeUnit;)Ljava/util/concurrent/Executor;",
		&Intrinsic{Sym: "jc_cf_delayed_executor", Ret: "i64", Params: []string{"i64", "i64", "i64"},
			Extra: []string{"i64 0"}, Requires: cfReq})
	add(cfOwner, "delayedExecutor", "(JLjava/util/concurrent/TimeUnit;Ljava/util/concurrent/Executor;)Ljava/util/concurrent/Executor;",
		&Intrinsic{Sym: "jc_cf_delayed_executor", Ret: "i64", Params: []string{"i64", "i64", "i64"}, Requires: cfReq})
	// CompletableFuture instance completion, cancellation and inspection.
	cfinst(cfOwner, "<init>", "()V", "jc_cf_init", "void", "i64")
	cfinst(cfOwner, "complete", "(Ljava/lang/Object;)Z", "jc_cf_complete", "i32", "i64", "i64")
	cfinst(cfOwner, "completeExceptionally", "(Ljava/lang/Throwable;)Z", "jc_cf_completeExceptionally", "i32", "i64", "i64")
	add(cfOwner, "completeAsync", "(Ljava/util/function/Supplier;)Ljava/util/concurrent/CompletableFuture;",
		&Intrinsic{Sym: "jc_cf_complete_async", Ret: "i64", Params: []string{"i64", "i64", "i64", "i32"},
			Extra: []string{"i64 0", "i32 0"}, Instance: true, Requires: cfReq})
	add(cfOwner, "completeAsync", "(Ljava/util/function/Supplier;Ljava/util/concurrent/Executor;)Ljava/util/concurrent/CompletableFuture;",
		&Intrinsic{Sym: "jc_cf_complete_async", Ret: "i64", Params: []string{"i64", "i64", "i64", "i32"},
			Extra: []string{"i32 1"}, Instance: true, Requires: cfReq})
	cfinst(cfOwner, "cancel", "(Z)Z", "jc_cf_cancel", "i32", "i64", "i32")
	cfinst(cfOwner, "isCancelled", "()Z", "jc_cf_isCancelled", "i32", "i64")
	cfinst(cfOwner, "isDone", "()Z", "jc_cf_isDone", "i32", "i64")
	cfinst(cfOwner, "isCompletedExceptionally", "()Z", "jc_cf_completedExceptionally", "i32", "i64")
	cfinst(cfOwner, "join", "()Ljava/lang/Object;", "jc_cf_join", "i64", "i64")
	cfinst(cfOwner, "get", "()Ljava/lang/Object;", "jc_cf_get", "i64", "i64")
	cfinst(cfOwner, "get", "(JLjava/util/concurrent/TimeUnit;)Ljava/lang/Object;", "jc_future_get_unit", "i64", "i64", "i64", "i64")
	cfinst(cfOwner, "getNow", "(Ljava/lang/Object;)Ljava/lang/Object;", "jc_cf_getNow", "i64", "i64", "i64")
	cfinst(cfOwner, "completeOnTimeout", "(Ljava/lang/Object;JLjava/util/concurrent/TimeUnit;)Ljava/util/concurrent/CompletableFuture;", "jc_cf_completeOnTimeout", "i64", "i64", "i64", "i64", "i64")
	cfinst(cfOwner, "orTimeout", "(JLjava/util/concurrent/TimeUnit;)Ljava/util/concurrent/CompletableFuture;", "jc_cf_orTimeout", "i64", "i64", "i64", "i64")
	cfinst(cfOwner, "obtrudeValue", "(Ljava/lang/Object;)V", "jc_cf_obtrudeValue", "void", "i64", "i64")
	cfinst(cfOwner, "obtrudeException", "(Ljava/lang/Throwable;)V", "jc_cf_obtrudeException", "void", "i64", "i64")
	cfinst(cfOwner, "copy", "()Ljava/util/concurrent/CompletableFuture;", "jc_cf_copy", "i64", "i64")
	cfinst(cfOwner, "minimalCompletionStage", "()Ljava/util/concurrent/CompletionStage;", "jc_cf_copy", "i64", "i64")
	for _, owner := range cfOwners {
		add(owner, "toCompletableFuture", "()Ljava/util/concurrent/CompletableFuture;",
			&Intrinsic{Sym: "", Ret: "i64", Params: []string{"i64"}, Instance: true, Self: true, Requires: cfReq})
	}
	// Unary synchronous stages.
	stagePair := func(name, param, sym string, rparams ...string) {
		params := append([]string{"i64"}, rparams...)
		for _, owner := range cfOwners {
			desc := "(" + param + ")L" + owner + ";"
			cfinst(owner, name, desc, sym, "i64", params...)
		}
	}
	stagePair("thenApply", "Ljava/util/function/Function;", "jc_cf_thenApply", "i64")
	stagePair("thenAccept", "Ljava/util/function/Consumer;", "jc_cf_thenAccept", "i64")
	stagePair("thenRun", "Ljava/lang/Runnable;", "jc_cf_thenRun", "i64")
	stagePair("thenCompose", "Ljava/util/function/Function;", "jc_cf_thenCompose", "i64")
	stagePair("exceptionally", "Ljava/util/function/Function;", "jc_cf_exceptionally", "i64")
	stagePair("handle", "Ljava/util/function/BiFunction;", "jc_cf_handle", "i64")
	stagePair("whenComplete", "Ljava/util/function/BiConsumer;", "jc_cf_whenComplete", "i64")
	// Unary async stages (default async and explicit executor overloads).
	stageAsyncPair := func(name, param, sym string) {
		for _, owner := range cfOwners {
			ret := "L" + owner + ";"
			m[intKey(owner, name, "("+param+")"+ret)] = &Intrinsic{Sym: sym, Ret: "i64",
				Params: []string{"i64", "i64", "i64", "i32"}, Extra: []string{"i64 0", "i32 0"},
				Instance: true, Recv: true, Requires: cfReq}
			m[intKey(owner, name, "("+param+"Ljava/util/concurrent/Executor;)"+ret)] = &Intrinsic{Sym: sym, Ret: "i64",
				Params: []string{"i64", "i64", "i64", "i32"}, Extra: []string{"i32 1"},
				Instance: true, Recv: true, Requires: cfReq}
		}
	}
	stageAsyncPair("thenApplyAsync", "Ljava/util/function/Function;", "jc_cf_thenApply_async")
	stageAsyncPair("thenAcceptAsync", "Ljava/util/function/Consumer;", "jc_cf_thenAccept_async")
	stageAsyncPair("thenRunAsync", "Ljava/lang/Runnable;", "jc_cf_thenRun_async")
	stageAsyncPair("thenComposeAsync", "Ljava/util/function/Function;", "jc_cf_thenCompose_async")
	stageAsyncPair("exceptionallyAsync", "Ljava/util/function/Function;", "jc_cf_exceptionally_async")
	stageAsyncPair("handleAsync", "Ljava/util/function/BiFunction;", "jc_cf_handle_async")
	stageAsyncPair("whenCompleteAsync", "Ljava/util/function/BiConsumer;", "jc_cf_whenComplete_async")
	// Binary synchronous stages.
	binaryPair := func(name, args, sym string) {
		for _, owner := range cfOwners {
			desc := "(" + args + ")L" + owner + ";"
			cfinst(owner, name, desc, sym, "i64", "i64", "i64", "i64")
			m[intKey(owner, name, desc)].Params = []string{"i64", "i64", "i64"}
		}
	}
	binaryPair("thenCombine", "Ljava/util/concurrent/CompletionStage;Ljava/util/function/BiFunction;", "jc_cf_thenCombine")
	binaryPair("thenAcceptBoth", "Ljava/util/concurrent/CompletionStage;Ljava/util/function/BiConsumer;", "jc_cf_thenAcceptBoth")
	binaryPair("runAfterBoth", "Ljava/util/concurrent/CompletionStage;Ljava/lang/Runnable;", "jc_cf_runAfterBoth")
	binaryPair("applyToEither", "Ljava/util/concurrent/CompletionStage;Ljava/util/function/Function;", "jc_cf_applyToEither")
	binaryPair("acceptEither", "Ljava/util/concurrent/CompletionStage;Ljava/util/function/Consumer;", "jc_cf_acceptEither")
	binaryPair("runAfterEither", "Ljava/util/concurrent/CompletionStage;Ljava/lang/Runnable;", "jc_cf_runAfterEither")
	// Binary async stages.
	binaryAsyncPair := func(name, args, sym string) {
		for _, owner := range cfOwners {
			ret := "L" + owner + ";"
			m[intKey(owner, name, "("+args+")"+ret)] = &Intrinsic{Sym: sym, Ret: "i64",
				Params: []string{"i64", "i64", "i64", "i64", "i32"}, Extra: []string{"i64 0", "i32 0"},
				Instance: true, Recv: true, Requires: cfReq}
			m[intKey(owner, name, "("+args+"Ljava/util/concurrent/Executor;)"+ret)] = &Intrinsic{Sym: sym, Ret: "i64",
				Params: []string{"i64", "i64", "i64", "i64", "i32"}, Extra: []string{"i32 1"},
				Instance: true, Recv: true, Requires: cfReq}
		}
	}
	binaryAsyncPair("thenCombineAsync", "Ljava/util/concurrent/CompletionStage;Ljava/util/function/BiFunction;", "jc_cf_thenCombine_async")
	binaryAsyncPair("thenAcceptBothAsync", "Ljava/util/concurrent/CompletionStage;Ljava/util/function/BiConsumer;", "jc_cf_thenAcceptBoth_async")
	binaryAsyncPair("runAfterBothAsync", "Ljava/util/concurrent/CompletionStage;Ljava/lang/Runnable;", "jc_cf_runAfterBoth_async")
	binaryAsyncPair("applyToEitherAsync", "Ljava/util/concurrent/CompletionStage;Ljava/util/function/Function;", "jc_cf_applyToEither_async")
	binaryAsyncPair("acceptEitherAsync", "Ljava/util/concurrent/CompletionStage;Ljava/util/function/Consumer;", "jc_cf_acceptEither_async")
	binaryAsyncPair("runAfterEitherAsync", "Ljava/util/concurrent/CompletionStage;Ljava/lang/Runnable;", "jc_cf_runAfterEither_async")

	add("java/util/concurrent/locks/ReentrantReadWriteLock", "<init>", "()V", &Intrinsic{Sym: "jc_rwlock_init", Ret: "void", Params: []string{"i64"}, Instance: true, Requires: cfReq})
	add("java/util/concurrent/locks/ReentrantReadWriteLock", "<init>", "(Z)V", &Intrinsic{Sym: "jc_rwlock_init", Ret: "void", Params: []string{"i64", "i32"}, Instance: true, Requires: cfReq})
	for _, owner := range []string{"java/util/concurrent/locks/ReentrantReadWriteLock", "java/util/concurrent/locks/ReadWriteLock"} {
		add(owner, "readLock", "()Ljava/util/concurrent/locks/Lock;", &Intrinsic{Sym: "jc_rwlock_readLock", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: cfReq})
		add(owner, "writeLock", "()Ljava/util/concurrent/locks/Lock;", &Intrinsic{Sym: "jc_rwlock_writeLock", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: cfReq})
	}
	for _, owner := range []string{"java/util/concurrent/locks/Lock", "java/util/concurrent/locks/ReentrantReadWriteLock$ReadLock", "java/util/concurrent/locks/ReentrantReadWriteLock$WriteLock"} {
		add(owner, "lock", "()V", &Intrinsic{Sym: "jc_lock_lock", Ret: "void", Params: []string{"i64"}, Instance: true, Requires: cfReq})
		add(owner, "lockInterruptibly", "()V", &Intrinsic{Sym: "jc_lock_lock", Ret: "void", Params: []string{"i64"}, Instance: true, Requires: cfReq})
		add(owner, "unlock", "()V", &Intrinsic{Sym: "jc_lock_unlock", Ret: "void", Params: []string{"i64"}, Instance: true, Requires: cfReq})
		add(owner, "tryLock", "()Z", &Intrinsic{Sym: "jc_lock_tryLock", Ret: "i32", Params: []string{"i64"}, Instance: true, Requires: cfReq})
	}
	add("java/util/concurrent/ConcurrentLinkedQueue", "<init>", "()V", &Intrinsic{Sym: "jc_list_init", Ret: "void", Params: []string{"i64"}, Instance: true, Requires: cfReq})
	add("java/util/concurrent/ConcurrentLinkedQueue", "<init>", "(Ljava/util/Collection;)V", &Intrinsic{Sym: "jc_list_init", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Requires: cfReq})
	clq := func(name, desc, sym, ret string, params ...string) {
		add("java/util/concurrent/ConcurrentLinkedQueue", name, desc, &Intrinsic{Sym: sym, Ret: ret,
			Params: append([]string{"i64"}, params...), Instance: true, Requires: cfReq})
	}
	clq("add", "(Ljava/lang/Object;)Z", "jc_clq_add", "i32", "i64")
	clq("offer", "(Ljava/lang/Object;)Z", "jc_clq_add", "i32", "i64")
	clq("poll", "()Ljava/lang/Object;", "jc_clq_poll", "i64")
	clq("peek", "()Ljava/lang/Object;", "jc_clq_peek", "i64")
	clq("size", "()I", "jc_clq_size", "i32")
	clq("isEmpty", "()Z", "jc_clq_isEmpty", "i32")
	clq("contains", "(Ljava/lang/Object;)Z", "jc_clq_contains", "i32", "i64")
	clq("remove", "(Ljava/lang/Object;)Z", "jc_clq_remove_obj", "i32", "i64")
	clq("clear", "()V", "jc_clq_clear", "void")
	clq("iterator", "()Ljava/util/Iterator;", "jc_clq_iterator", "i64")
	clq("toString", "()Ljava/lang/String;", "jc_clq_to_string", "i64")

	// InetAddress, URL, proxies and the HTTP client.
	httpReq := []string{"java/net/InetAddress", "java/net/Inet4Address", "java/net/Inet6Address",
		"java/net/URL", "java/net/URI", "java/net/URISyntaxException", "java/net/URLConnection",
		"java/net/HttpURLConnection", "java/net/JarURLConnection",
		"sun/net/www/protocol/file/FileURLConnection",
		"sun/net/www/protocol/jar/JarURLConnection",
		"sun/net/www/protocol/jrt/JavaRuntimeURLConnection",
		"java/net/UnknownHostException",
		"java/net/MalformedURLException", "java/net/ProtocolException",
		"java/net/Proxy", "java/net/Proxy$Type", "java/net/SocketAddress",
		"java/net/InetSocketAddress", "java/io/IOException", "java/io/FileNotFoundException",
		"java/io/InputStream", "java/io/OutputStream", "java/util/HashMap",
		"java/util/ArrayList", "java/util/List", "java/net/ConnectException",
		"java/util/jar/JarFile", "java/util/jar/JarEntry", "java/util/zip/ZipEntry",
		"java/util/jar/Manifest", "java/util/jar/Attributes", "java/util/jar/Attributes$Name",
		"java/security/cert/Certificate", "java/util/Enumeration",
		"java/net/IDN", "java/net/PasswordAuthentication", "java/net/Authenticator",
		"java/net/Authenticator$RequestorType", "java/net/CookieHandler", "java/net/CookieManager",
		"java/net/HttpCookie", "java/net/CookieStore", "java/net/CookiePolicy",
		"jc/CookieStoreImpl", "jc/CookiePolicyImpl", "jc/CookieHandlerHook",
		"jc/AuthenticatorHook", "java/net/ProxySelector", "jc/ProxySelectorImpl",
		"jc/ProxySelectorHook", "java/net/NetworkInterface", "java/net/InterfaceAddress",
		"jc/EntryEnum", "java/lang/IllegalArgumentException"}
	http := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret,
			Params: append([]string{"i64"}, params...), Instance: true, Requires: httpReq})
	}
	hstatic := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret, Params: params, Requires: httpReq})
	}
	hstatic("java/net/InetAddress", "getByName", "(Ljava/lang/String;)Ljava/net/InetAddress;", "jc_inet_getByName", "i64", "i64")
	hstatic("java/net/InetAddress", "getLocalHost", "()Ljava/net/InetAddress;", "jc_inet_getLocalHost", "i64")
	http("java/net/InetAddress", "getHostAddress", "()Ljava/lang/String;", "jc_inet_getHostAddress", "i64")
	http("java/net/InetAddress", "getHostName", "()Ljava/lang/String;", "jc_inet_getHostName", "i64")
	http("java/net/InetAddress", "isLoopbackAddress", "()Z", "jc_inet_isLoopback", "i32")
	http("java/net/InetAddress", "toString", "()Ljava/lang/String;", "jc_inet_toString", "i64")
	add("java/net/Socket", "<init>", "(Ljava/net/InetAddress;I)V", &Intrinsic{Sym: "jc_socket_init_inet", Ret: "void", Params: []string{"i64", "i64", "i32"}, Instance: true, Requires: append(append([]string{}, httpReq...), "java/net/Socket")})
	add("java/net/URL", "<init>", "(Ljava/lang/String;)V", &Intrinsic{Sym: "jc_url_init", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Requires: httpReq})
	add("java/net/URL", "<init>", "(Ljava/net/URL;Ljava/lang/String;)V", &Intrinsic{Sym: "jc_url_init_ctx", Ret: "void", Params: []string{"i64", "i64", "i64"}, Instance: true, Requires: httpReq})
	add("java/net/URL", "<init>", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)V", &Intrinsic{Sym: "jc_url_init_parts3", Ret: "void", Params: []string{"i64", "i64", "i64", "i64"}, Instance: true, Requires: httpReq})
	add("java/net/URL", "<init>", "(Ljava/lang/String;Ljava/lang/String;ILjava/lang/String;)V", &Intrinsic{Sym: "jc_url_init_parts", Ret: "void", Params: []string{"i64", "i64", "i64", "i32", "i64"}, Instance: true, Requires: httpReq})
	http("java/net/URL", "getProtocol", "()Ljava/lang/String;", "jc_url_getProtocol", "i64")
	http("java/net/URL", "getHost", "()Ljava/lang/String;", "jc_url_getHost", "i64")
	http("java/net/URL", "getFile", "()Ljava/lang/String;", "jc_url_getFile", "i64")
	http("java/net/URL", "getPath", "()Ljava/lang/String;", "jc_url_getPath", "i64")
	http("java/net/URL", "getQuery", "()Ljava/lang/String;", "jc_url_getQuery", "i64")
	http("java/net/URL", "getRef", "()Ljava/lang/String;", "jc_url_getRef", "i64")
	http("java/net/URL", "getAuthority", "()Ljava/lang/String;", "jc_url_getAuthority", "i64")
	http("java/net/URL", "getPort", "()I", "jc_url_getPort", "i32")
	http("java/net/URL", "getDefaultPort", "()I", "jc_url_getDefaultPort", "i32")
	http("java/net/URL", "toString", "()Ljava/lang/String;", "jc_url_toString", "i64")
	http("java/net/URL", "sameFile", "(Ljava/net/URL;)Z", "jc_url_sameFile", "i32", "i64")
	http("java/net/URL", "equals", "(Ljava/lang/Object;)Z", "jc_url_equals", "i32", "i64")
	http("java/net/URL", "hashCode", "()I", "jc_url_hashCode", "i32")
	http("java/net/URL", "openConnection", "()Ljava/net/URLConnection;", "jc_url_openConnection", "i64")
	http("java/net/URL", "openConnection", "(Ljava/net/Proxy;)Ljava/net/URLConnection;", "jc_url_openConnectionProxy", "i64", "i64")
	http("java/net/URL", "openStream", "()Ljava/io/InputStream;", "jc_url_openStream", "i64")
	http("java/net/URL", "getContent", "()Ljava/lang/Object;", "jc_url_getContent", "i64")

	// java.net.Proxy / InetSocketAddress / Proxy.Type
	add("java/net/Proxy", "<init>", "(Ljava/net/Proxy$Type;Ljava/net/SocketAddress;)V", &Intrinsic{Sym: "jc_proxy_init", Ret: "void", Params: []string{"i64", "i64", "i64"}, Instance: true, Requires: httpReq})
	http("java/net/Proxy", "type", "()Ljava/net/Proxy$Type;", "jc_proxy_getType", "i64")
	http("java/net/Proxy", "address", "()Ljava/net/SocketAddress;", "jc_proxy_address", "i64")
	http("java/net/Proxy", "toString", "()Ljava/lang/String;", "jc_proxy_toString", "i64")
	add("java/net/InetSocketAddress", "<init>", "(Ljava/lang/String;I)V", &Intrinsic{Sym: "jc_isaddr_init_host", Ret: "void", Params: []string{"i64", "i64", "i32"}, Instance: true, Requires: httpReq})
	add("java/net/InetSocketAddress", "<init>", "(Ljava/net/InetAddress;I)V", &Intrinsic{Sym: "jc_isaddr_init_inet", Ret: "void", Params: []string{"i64", "i64", "i32"}, Instance: true, Requires: httpReq})
	add("java/net/InetSocketAddress", "<init>", "(I)V", &Intrinsic{Sym: "jc_isaddr_init_port", Ret: "void", Params: []string{"i64", "i32"}, Instance: true, Requires: httpReq})
	http("java/net/InetSocketAddress", "getHostString", "()Ljava/lang/String;", "jc_isaddr_getHostString", "i64")
	http("java/net/InetSocketAddress", "getHostName", "()Ljava/lang/String;", "jc_isaddr_getHostName", "i64")
	http("java/net/InetSocketAddress", "getPort", "()I", "jc_isaddr_getPort", "i32")
	http("java/net/InetSocketAddress", "getAddress", "()Ljava/net/InetAddress;", "jc_isaddr_getAddress", "i64")
	http("java/net/InetSocketAddress", "isUnresolved", "()Z", "jc_isaddr_isUnresolved", "i32")
	http("java/net/InetSocketAddress", "toString", "()Ljava/lang/String;", "jc_isaddr_toString", "i64")

	// URLConnection / HttpURLConnection
	http("java/net/URLConnection", "getInputStream", "()Ljava/io/InputStream;", "jc_conn_getInputStream", "i64")
	http("java/net/URLConnection", "getOutputStream", "()Ljava/io/OutputStream;", "jc_conn_getOutputStream", "i64")
	http("java/net/URLConnection", "getContent", "()Ljava/lang/Object;", "jc_conn_getContent", "i64")
	http("java/net/URLConnection", "getContent", "([Ljava/lang/Class;)Ljava/lang/Object;", "jc_conn_getContentClass", "i64", "i64")
	http("java/net/URLConnection", "getPermission", "()Ljava/security/Permission;", "jc_conn_getPermission", "i64")
	http("java/net/URLConnection", "connect", "()V", "jc_conn_connect", "void")
	http("java/net/URLConnection", "disconnect", "()V", "jc_conn_disconnect", "void")
	http("java/net/HttpURLConnection", "getInputStream", "()Ljava/io/InputStream;", "jc_conn_getInputStream", "i64")
	http("java/net/HttpURLConnection", "getOutputStream", "()Ljava/io/OutputStream;", "jc_conn_getOutputStream", "i64")
	http("java/net/HttpURLConnection", "getErrorStream", "()Ljava/io/InputStream;", "jc_conn_getErrorStream", "i64")
	http("java/net/URLConnection", "getErrorStream", "()Ljava/io/InputStream;", "jc_conn_getErrorStream", "i64")
	http("java/net/HttpURLConnection", "disconnect", "()V", "jc_conn_disconnect", "void")
	http("java/net/URLConnection", "getURL", "()Ljava/net/URL;", "jc_conn_getURL", "i64")
	http("java/net/URLConnection", "getDoInput", "()Z", "jc_conn_getDoInput", "i32")
	http("java/net/URLConnection", "setDoInput", "(Z)V", "jc_conn_setDoInput", "void", "i32")
	http("java/net/URLConnection", "getDoOutput", "()Z", "jc_conn_getDoOutput", "i32")
	http("java/net/URLConnection", "setDoOutput", "(Z)V", "jc_conn_setDoOutput", "void", "i32")
	http("java/net/URLConnection", "getAllowUserInteraction", "()Z", "jc_conn_getAllowUserInteraction", "i32")
	http("java/net/URLConnection", "setAllowUserInteraction", "(Z)V", "jc_conn_setAllowUserInteraction", "void", "i32")
	http("java/net/URLConnection", "getUseCaches", "()Z", "jc_conn_getUseCaches", "i32")
	http("java/net/URLConnection", "setUseCaches", "(Z)V", "jc_conn_setUseCaches", "void", "i32")
	hstatic("java/net/URLConnection", "setDefaultUseCaches", "(Z)V", "jc_http_setDefaultUseCaches", "void", "i32")
	hstatic("java/net/URLConnection", "getDefaultUseCaches", "()Z", "jc_http_getDefaultUseCaches", "i32")
	hstatic("java/net/URLConnection", "setDefaultAllowUserInteraction", "(Z)V", "jc_http_setDefaultAllowUserInteraction", "void", "i32")
	hstatic("java/net/URLConnection", "getDefaultAllowUserInteraction", "()Z", "jc_http_getDefaultAllowUserInteraction", "i32")
	http("java/net/URLConnection", "getIfModifiedSince", "()J", "jc_conn_getIfModifiedSince", "i64")
	http("java/net/URLConnection", "setIfModifiedSince", "(J)V", "jc_conn_setIfModifiedSince", "void", "i64")
	http("java/net/URLConnection", "setConnectTimeout", "(I)V", "jc_conn_setConnectTimeout", "void", "i32")
	http("java/net/URLConnection", "getConnectTimeout", "()I", "jc_conn_getConnectTimeout", "i32")
	http("java/net/URLConnection", "setReadTimeout", "(I)V", "jc_conn_setReadTimeout", "void", "i32")
	http("java/net/URLConnection", "getReadTimeout", "()I", "jc_conn_getReadTimeout", "i32")
	http("java/net/URLConnection", "setRequestProperty", "(Ljava/lang/String;Ljava/lang/String;)V", "jc_conn_setRequestProperty", "void", "i64", "i64")
	http("java/net/URLConnection", "addRequestProperty", "(Ljava/lang/String;Ljava/lang/String;)V", "jc_conn_addRequestProperty", "void", "i64", "i64")
	http("java/net/URLConnection", "getRequestProperty", "(Ljava/lang/String;)Ljava/lang/String;", "jc_conn_getRequestProperty", "i64", "i64")
	http("java/net/URLConnection", "getRequestProperties", "()Ljava/util/Map;", "jc_conn_getRequestProperties", "i64")
	http("java/net/URLConnection", "getContentLength", "()I", "jc_conn_getContentLength", "i32")
	http("java/net/URLConnection", "getContentLengthLong", "()J", "jc_conn_getContentLengthLong", "i64")
	http("java/net/URLConnection", "getContentType", "()Ljava/lang/String;", "jc_conn_getContentType", "i64")
	http("java/net/URLConnection", "getContentEncoding", "()Ljava/lang/String;", "jc_conn_getContentEncoding", "i64")
	http("java/net/URLConnection", "getExpiration", "()J", "jc_conn_getExpiration", "i64")
	http("java/net/URLConnection", "getDate", "()J", "jc_conn_getDate", "i64")
	http("java/net/URLConnection", "getLastModified", "()J", "jc_conn_getLastModified", "i64")
	http("java/net/URLConnection", "getHeaderFields", "()Ljava/util/Map;", "jc_conn_getHeaderFields", "i64")
	http("java/net/URLConnection", "getHeaderField", "(Ljava/lang/String;)Ljava/lang/String;", "jc_conn_getHeaderField", "i64", "i64")
	http("java/net/URLConnection", "getHeaderField", "(I)Ljava/lang/String;", "jc_conn_getHeaderFieldAt", "i64", "i32")
	http("java/net/URLConnection", "getHeaderFieldKey", "(I)Ljava/lang/String;", "jc_conn_getHeaderFieldKey", "i64", "i32")
	http("java/net/URLConnection", "getHeaderFieldInt", "(Ljava/lang/String;I)I", "jc_conn_getHeaderFieldInt", "i32", "i64", "i32")
	http("java/net/URLConnection", "getHeaderFieldLong", "(Ljava/lang/String;J)J", "jc_conn_getHeaderFieldLong", "i64", "i64", "i64")
	http("java/net/URLConnection", "getHeaderFieldDate", "(Ljava/lang/String;J)J", "jc_conn_getHeaderFieldDate", "i64", "i64", "i64")
	http("java/net/HttpURLConnection", "setRequestMethod", "(Ljava/lang/String;)V", "jc_conn_setRequestMethod", "void", "i64")
	http("java/net/HttpURLConnection", "getRequestMethod", "()Ljava/lang/String;", "jc_conn_getRequestMethod", "i64")
	http("java/net/HttpURLConnection", "setDoOutput", "(Z)V", "jc_conn_setDoOutput", "void", "i32")
	http("java/net/HttpURLConnection", "setDoInput", "(Z)V", "jc_conn_setDoInput", "void", "i32")
	http("java/net/HttpURLConnection", "setRequestProperty", "(Ljava/lang/String;Ljava/lang/String;)V", "jc_conn_setRequestProperty", "void", "i64", "i64")
	http("java/net/HttpURLConnection", "addRequestProperty", "(Ljava/lang/String;Ljava/lang/String;)V", "jc_conn_addRequestProperty", "void", "i64", "i64")
	http("java/net/HttpURLConnection", "getResponseCode", "()I", "jc_conn_getResponseCode", "i32")
	http("java/net/HttpURLConnection", "getResponseMessage", "()Ljava/lang/String;", "jc_conn_getResponseMessage", "i64")
	http("java/net/HttpURLConnection", "getHeaderField", "(Ljava/lang/String;)Ljava/lang/String;", "jc_conn_getHeaderField", "i64", "i64")
	http("java/net/HttpURLConnection", "getHeaderFieldInt", "(Ljava/lang/String;I)I", "jc_conn_getHeaderFieldInt", "i32", "i64", "i32")
	http("java/net/HttpURLConnection", "getContentLength", "()I", "jc_conn_getContentLength", "i32")
	http("java/net/HttpURLConnection", "getContentLengthLong", "()J", "jc_conn_getContentLengthLong", "i64")
	http("java/net/HttpURLConnection", "getInstanceFollowRedirects", "()Z", "jc_conn_getFollowRedirects", "i32")
	http("java/net/HttpURLConnection", "setInstanceFollowRedirects", "(Z)V", "jc_conn_setFollowRedirects", "void", "i32")
	hstatic("java/net/HttpURLConnection", "setFollowRedirects", "(Z)V", "jc_http_setFollowRedirects", "void", "i32")
	hstatic("java/net/HttpURLConnection", "getFollowRedirects", "()Z", "jc_http_getFollowRedirects", "i32")
	http("java/net/HttpURLConnection", "setFixedLengthStreamingMode", "(I)V", "jc_conn_setFixedLength", "void", "i32")
	http("java/net/HttpURLConnection", "setFixedLengthStreamingMode", "(J)V", "jc_conn_setFixedLengthLong", "void", "i64")
	http("java/net/HttpURLConnection", "setChunkedStreamingMode", "(I)V", "jc_conn_setChunkedStreamingMode", "void", "i32")
	http("java/net/HttpURLConnection", "usingProxy", "()Z", "jc_conn_usingProxy", "i32")

	// java.net.URI full surface.
	uriReq := []string{"java/net/URI", "java/net/URISyntaxException", "java/net/URL",
		"java/net/MalformedURLException", "java/lang/IllegalArgumentException"}
	uri := func(name, desc, sym, ret string, params ...string) {
		add("java/net/URI", name, desc, &Intrinsic{Sym: sym, Ret: ret,
			Params: append([]string{"i64"}, params...), Instance: true, Requires: uriReq})
	}
	add("java/net/URI", "<init>", "(Ljava/lang/String;)V", &Intrinsic{Sym: "jc_uri_init", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Requires: uriReq})
	add("java/net/URI", "<init>", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)V", &Intrinsic{Sym: "jc_uri_init3", Ret: "void", Params: []string{"i64", "i64", "i64", "i64"}, Instance: true, Requires: uriReq})
	add("java/net/URI", "<init>", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;ILjava/lang/String;Ljava/lang/String;Ljava/lang/String;)V", &Intrinsic{Sym: "jc_uri_init7", Ret: "void", Params: []string{"i64", "i64", "i64", "i64", "i32", "i64", "i64", "i64"}, Instance: true, Requires: uriReq})
	add("java/net/URI", "<init>", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)V", &Intrinsic{Sym: "jc_uri_init4", Ret: "void", Params: []string{"i64", "i64", "i64", "i64", "i64"}, Instance: true, Requires: uriReq})
	add("java/net/URI", "<init>", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)V", &Intrinsic{Sym: "jc_uri_init5", Ret: "void", Params: []string{"i64", "i64", "i64", "i64", "i64", "i64"}, Instance: true, Requires: uriReq})
	add("java/net/URI", "create", "(Ljava/lang/String;)Ljava/net/URI;", &Intrinsic{Sym: "jc_uri_create", Ret: "i64", Params: []string{"i64"}, Requires: uriReq})
	uri("getScheme", "()Ljava/lang/String;", "jc_uri_getScheme", "i64")
	uri("getRawSchemeSpecificPart", "()Ljava/lang/String;", "jc_uri_getRawSchemeSpecificPart", "i64")
	uri("getSchemeSpecificPart", "()Ljava/lang/String;", "jc_uri_getSchemeSpecificPart", "i64")
	uri("getRawAuthority", "()Ljava/lang/String;", "jc_uri_getRawAuthority", "i64")
	uri("getAuthority", "()Ljava/lang/String;", "jc_uri_getAuthority", "i64")
	uri("getRawUserInfo", "()Ljava/lang/String;", "jc_uri_getRawUserInfo", "i64")
	uri("getUserInfo", "()Ljava/lang/String;", "jc_uri_getUserInfo", "i64")
	uri("getHost", "()Ljava/lang/String;", "jc_uri_getHost", "i64")
	uri("getPort", "()I", "jc_uri_getPort", "i32")
	uri("getRawPath", "()Ljava/lang/String;", "jc_uri_getRawPath", "i64")
	uri("getPath", "()Ljava/lang/String;", "jc_uri_getPath", "i64")
	uri("getRawQuery", "()Ljava/lang/String;", "jc_uri_getRawQuery", "i64")
	uri("getQuery", "()Ljava/lang/String;", "jc_uri_getQuery", "i64")
	uri("getRawFragment", "()Ljava/lang/String;", "jc_uri_getRawFragment", "i64")
	uri("getFragment", "()Ljava/lang/String;", "jc_uri_getFragment", "i64")
	uri("isAbsolute", "()Z", "jc_uri_isAbsolute", "i32")
	uri("isOpaque", "()Z", "jc_uri_isOpaque", "i32")
	uri("normalize", "()Ljava/net/URI;", "jc_uri_normalize", "i64")
	uri("resolve", "(Ljava/net/URI;)Ljava/net/URI;", "jc_uri_resolve_uri", "i64", "i64")
	uri("resolve", "(Ljava/lang/String;)Ljava/net/URI;", "jc_uri_resolve_str", "i64", "i64")
	uri("relativize", "(Ljava/net/URI;)Ljava/net/URI;", "jc_uri_relativize", "i64", "i64")
	uri("parseServerAuthority", "()Ljava/net/URI;", "jc_uri_parseServerAuthority", "i64")
	uri("toURL", "()Ljava/net/URL;", "jc_uri_toURL", "i64")
	uri("toString", "()Ljava/lang/String;", "jc_uri_toString", "i64")
	uri("toASCIIString", "()Ljava/lang/String;", "jc_uri_toASCIIString", "i64")
	uri("equals", "(Ljava/lang/Object;)Z", "jc_uri_equals", "i32", "i64")
	uri("hashCode", "()I", "jc_uri_hashCode", "i32")
	uri("compareTo", "(Ljava/net/URI;)I", "jc_uri_compareTo", "i32", "i64")

	// URISyntaxException
	useReq := []string{"java/net/URISyntaxException"}
	add("java/net/URISyntaxException", "<init>", "(Ljava/lang/String;Ljava/lang/String;I)V", &Intrinsic{Sym: "jc_urise_init", Ret: "void", Params: []string{"i64", "i64", "i64", "i32"}, Instance: true, Requires: useReq})
	add("java/net/URISyntaxException", "<init>", "(Ljava/lang/String;Ljava/lang/String;)V", &Intrinsic{Sym: "jc_urise_init", Ret: "void", Params: []string{"i64", "i64", "i64"}, Extra: []string{"i32 -1"}, Instance: true, Requires: useReq})
	add("java/net/URISyntaxException", "<init>", "(Ljava/lang/String;)V", &Intrinsic{Sym: "jc_urise_init_reason", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Requires: useReq})
	add("java/net/URISyntaxException", "getInput", "()Ljava/lang/String;", &Intrinsic{Sym: "jc_urise_getInput", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/net/URISyntaxException", "getReason", "()Ljava/lang/String;", &Intrinsic{Sym: "jc_urise_getReason", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/net/URISyntaxException", "getIndex", "()I", &Intrinsic{Sym: "jc_urise_getIndex", Ret: "i32", Params: []string{"i64"}, Instance: true})

	// Additional URL surface and handler constructors.
	http("java/net/URL", "getUserInfo", "()Ljava/lang/String;", "jc_url_getUserInfo", "i64")
	http("java/net/URL", "toExternalForm", "()Ljava/lang/String;", "jc_url_toExternalForm", "i64")
	http("java/net/URL", "toURI", "()Ljava/net/URI;", "jc_url_toURI", "i64")
	http("java/net/URL", "getContent", "([Ljava/lang/Class;)Ljava/lang/Object;", "jc_url_getContentClass", "i64", "i64")

	// Full InetAddress/IPv6 surface.
	http("java/net/InetAddress", "getAddress", "()[B", "jc_inet_getAddress", "i64")
	http("java/net/InetAddress", "getCanonicalHostName", "()Ljava/lang/String;", "jc_inet_getCanonicalHostName", "i64")
	http("java/net/InetAddress", "isAnyLocalAddress", "()Z", "jc_inet_isAnyLocalAddress", "i32")
	http("java/net/InetAddress", "isLinkLocalAddress", "()Z", "jc_inet_isLinkLocalAddress", "i32")
	http("java/net/InetAddress", "isSiteLocalAddress", "()Z", "jc_inet_isSiteLocalAddress", "i32")
	http("java/net/InetAddress", "isMulticastAddress", "()Z", "jc_inet_isMulticastAddress", "i32")
	http("java/net/InetAddress", "isReachable", "(I)Z", "jc_inet_isReachable", "i32", "i32")
	http("java/net/InetAddress", "equals", "(Ljava/lang/Object;)Z", "jc_inet_equals", "i32", "i64")
	http("java/net/InetAddress", "hashCode", "()I", "jc_inet_hashCode", "i32")
	hstatic("java/net/InetAddress", "getByAddress", "([B)Ljava/net/InetAddress;", "jc_inet_getByAddress", "i64", "i64")
	hstatic("java/net/InetAddress", "getByAddress", "(Ljava/lang/String;[B)Ljava/net/InetAddress;", "jc_inet_getByAddress_host", "i64", "i64", "i64")
	hstatic("java/net/InetAddress", "getAllByName", "(Ljava/lang/String;)[Ljava/net/InetAddress;", "jc_inet_getAllByName", "i64", "i64")
	hstatic("java/net/InetAddress", "getLoopbackAddress", "()Ljava/net/InetAddress;", "jc_inet_getLoopbackAddress", "i64")
	hstatic("java/net/InetSocketAddress", "createUnresolved", "(Ljava/lang/String;I)Ljava/net/InetSocketAddress;", "jc_isaddr_createUnresolved", "i64", "i64", "i32")

	// URLConnection subclasses: file/jar/jrt accessors.
	http("java/net/JarURLConnection", "getJarFile", "()Ljava/util/jar/JarFile;", "jc_conn_getJarFile", "i64")
	http("java/net/JarURLConnection", "getJarFileURL", "()Ljava/net/URL;", "jc_conn_getJarFileURL", "i64")
	http("java/net/JarURLConnection", "getEntryName", "()Ljava/lang/String;", "jc_conn_getEntryName", "i64")
	http("java/net/JarURLConnection", "getJarEntry", "()Ljava/util/jar/JarEntry;", "jc_conn_getJarEntry", "i64")
	http("java/net/JarURLConnection", "getManifest", "()Ljava/util/jar/Manifest;", "jc_conn_getManifest", "i64")
	http("java/net/JarURLConnection", "getCertificates", "()[Ljava/security/cert/Certificate;", "jc_conn_getCertificates", "i64")

	// IDN.
	idnReq := []string{"java/net/IDN"}
	add("java/net/IDN", "toASCII", "(Ljava/lang/String;)Ljava/lang/String;", &Intrinsic{Sym: "jc_idn_toASCII", Ret: "i64", Params: []string{"i64"}, Requires: idnReq})
	add("java/net/IDN", "toASCII", "(Ljava/lang/String;I)Ljava/lang/String;", &Intrinsic{Sym: "jc_idn_toASCII_flag", Ret: "i64", Params: []string{"i64", "i32"}, Requires: idnReq})
	add("java/net/IDN", "toUnicode", "(Ljava/lang/String;)Ljava/lang/String;", &Intrinsic{Sym: "jc_idn_toUnicode", Ret: "i64", Params: []string{"i64"}, Requires: idnReq})
	add("java/net/IDN", "toUnicode", "(Ljava/lang/String;I)Ljava/lang/String;", &Intrinsic{Sym: "jc_idn_toUnicode_flag", Ret: "i64", Params: []string{"i64", "i32"}, Requires: idnReq})

	// Authenticator / PasswordAuthentication.
	authReq := []string{"java/net/Authenticator", "java/net/Authenticator$RequestorType",
		"java/net/PasswordAuthentication", "java/net/URL", "java/net/InetAddress",
		"jc/AuthenticatorHook", "java/lang/IllegalStateException"}
	add("java/net/Authenticator", "<init>", "()V", &Intrinsic{Sym: "jc_noop", Ret: "void", Instance: true, Requires: authReq})
	hstatic("java/net/Authenticator", "getDefault", "()Ljava/net/Authenticator;", "jc_authenticator_getDefault", "i64")
	hstatic("java/net/Authenticator", "setDefault", "(Ljava/net/Authenticator;)V", "jc_authenticator_setDefault", "void", "i64")
	add("java/net/Authenticator", "requestPasswordAuthentication", "(Ljava/lang/String;Ljava/net/InetAddress;ILjava/lang/String;Ljava/lang/String;Ljava/lang/String;)Ljava/net/PasswordAuthentication;", &Intrinsic{Sym: "jc_auth_req6", Ret: "i64", Params: []string{"i64", "i64", "i32", "i64", "i64", "i64"}, Requires: authReq})
	add("java/net/Authenticator", "requestPasswordAuthentication", "(Ljava/net/InetAddress;ILjava/lang/String;Ljava/lang/String;Ljava/lang/String;)Ljava/net/PasswordAuthentication;", &Intrinsic{Sym: "jc_auth_req5", Ret: "i64", Params: []string{"i64", "i32", "i64", "i64", "i64"}, Requires: authReq})
	add("java/net/Authenticator", "requestPasswordAuthentication", "(Ljava/net/Authenticator;Ljava/lang/String;Ljava/net/InetAddress;ILjava/lang/String;Ljava/lang/String;Ljava/lang/String;)Ljava/net/PasswordAuthentication;", &Intrinsic{Sym: "jc_auth_req7", Ret: "i64", Params: []string{"i64", "i64", "i64", "i32", "i64", "i64", "i64"}, Requires: authReq})
	add("java/net/Authenticator", "requestPasswordAuthentication", "(Ljava/lang/String;Ljava/net/InetAddress;ILjava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/net/URL;Ljava/net/Authenticator$RequestorType;)Ljava/net/PasswordAuthentication;", &Intrinsic{Sym: "jc_auth_req8", Ret: "i64", Params: []string{"i64", "i64", "i32", "i64", "i64", "i64", "i64", "i64"}, Requires: authReq})
	add("java/net/Authenticator", "getPasswordAuthentication", "()Ljava/net/PasswordAuthentication;", &Intrinsic{Sym: "jc_authenticator_getPasswordAuthentication", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: authReq})
	add("java/net/Authenticator", "getRequestingHost", "()Ljava/lang/String;", &Intrinsic{Sym: "jc_authenticator_getRequestingHost", Ret: "i64", Instance: true, Requires: authReq})
	add("java/net/Authenticator", "getRequestingSite", "()Ljava/net/InetAddress;", &Intrinsic{Sym: "jc_authenticator_getRequestingSite", Ret: "i64", Instance: true, Requires: authReq})
	add("java/net/Authenticator", "getRequestingProtocol", "()Ljava/lang/String;", &Intrinsic{Sym: "jc_authenticator_getRequestingProtocol", Ret: "i64", Instance: true, Requires: authReq})
	add("java/net/Authenticator", "getRequestingPrompt", "()Ljava/lang/String;", &Intrinsic{Sym: "jc_authenticator_getRequestingPrompt", Ret: "i64", Instance: true, Requires: authReq})
	add("java/net/Authenticator", "getRequestingScheme", "()Ljava/lang/String;", &Intrinsic{Sym: "jc_authenticator_getRequestingScheme", Ret: "i64", Instance: true, Requires: authReq})
	add("java/net/Authenticator", "getRequestingURL", "()Ljava/net/URL;", &Intrinsic{Sym: "jc_authenticator_getRequestingURL", Ret: "i64", Instance: true, Requires: authReq})
	add("java/net/Authenticator", "getRequestorType", "()Ljava/net/Authenticator$RequestorType;", &Intrinsic{Sym: "jc_authenticator_getRequestorType", Ret: "i64", Instance: true, Requires: authReq})
	add("java/net/Authenticator", "getRequestingPort", "()I", &Intrinsic{Sym: "jc_authenticator_getRequestingPort", Ret: "i32", Instance: true, Requires: authReq})
	add("java/net/PasswordAuthentication", "<init>", "(Ljava/lang/String;[C)V", &Intrinsic{Sym: "jc_pwauth_init", Ret: "void", Params: []string{"i64", "i64", "i64"}, Instance: true, Requires: authReq})
	add("java/net/PasswordAuthentication", "getUserName", "()Ljava/lang/String;", &Intrinsic{Sym: "jc_pwauth_getUserName", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: authReq})
	add("java/net/PasswordAuthentication", "getPassword", "()[C", &Intrinsic{Sym: "jc_pwauth_getPassword", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: authReq})

	// CookieHandler / CookieManager / CookieStore / CookiePolicy / HttpCookie.
	cookieReq := []string{"java/net/CookieHandler", "java/net/CookieManager", "java/net/HttpCookie",
		"java/net/CookieStore", "java/net/CookiePolicy", "jc/CookieStoreImpl", "jc/CookiePolicyImpl",
		"jc/CookieHandlerHook", "java/net/URI", "java/util/HashMap", "java/util/ArrayList",
		"java/util/List", "java/util/Map"}
	add("java/net/CookieHandler", "<init>", "()V", &Intrinsic{Sym: "jc_noop", Ret: "void", Instance: true, Requires: cookieReq})
	hstatic("java/net/CookieHandler", "getDefault", "()Ljava/net/CookieHandler;", "jc_cookiehandler_getDefault", "i64")
	hstatic("java/net/CookieHandler", "setDefault", "(Ljava/net/CookieHandler;)V", "jc_cookiehandler_setDefault", "void", "i64")
	add("java/net/CookieHandler", "get", "(Ljava/net/URI;Ljava/util/Map;)Ljava/util/Map;", &Intrinsic{Sym: "jc_cookiehandler_get", Ret: "i64", Params: []string{"i64", "i64", "i64"}, Instance: true, Requires: cookieReq})
	add("java/net/CookieHandler", "put", "(Ljava/net/URI;Ljava/util/Map;)V", &Intrinsic{Sym: "jc_cookiehandler_put", Ret: "void", Params: []string{"i64", "i64", "i64"}, Instance: true, Requires: cookieReq})
	add("java/net/CookieManager", "<init>", "()V", &Intrinsic{Sym: "jc_cookiemanager_init", Ret: "void", Params: []string{"i64"}, Instance: true, Requires: cookieReq})
	add("java/net/CookieManager", "<init>", "(Ljava/net/CookieStore;Ljava/net/CookiePolicy;)V", &Intrinsic{Sym: "jc_cookiemanager_init2", Ret: "void", Params: []string{"i64", "i64", "i64"}, Instance: true, Requires: cookieReq})
	add("java/net/CookieManager", "getCookieStore", "()Ljava/net/CookieStore;", &Intrinsic{Sym: "jc_cookiemanager_getCookieStore", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: cookieReq})
	add("java/net/CookieManager", "setCookieStore", "(Ljava/net/CookieStore;)V", &Intrinsic{Sym: "jc_cookiemanager_setCookieStore", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Requires: cookieReq})
	add("java/net/CookieManager", "getCookiePolicy", "()Ljava/net/CookiePolicy;", &Intrinsic{Sym: "jc_cookiemanager_getCookiePolicy", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: cookieReq})
	add("java/net/CookieManager", "setCookiePolicy", "(Ljava/net/CookiePolicy;)V", &Intrinsic{Sym: "jc_cookiemanager_setCookiePolicy", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Requires: cookieReq})
	add("java/net/CookieStore", "add", "(Ljava/net/URI;Ljava/net/HttpCookie;)V", &Intrinsic{Sym: "jc_cookiestore_add", Ret: "void", Params: []string{"i64", "i64", "i64"}, Instance: true, Requires: cookieReq})
	add("java/net/CookieStore", "get", "(Ljava/net/URI;)Ljava/util/List;", &Intrinsic{Sym: "jc_cookiestore_get", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: cookieReq})
	add("java/net/CookieStore", "getCookies", "()Ljava/util/List;", &Intrinsic{Sym: "jc_cookiestore_getCookies", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: cookieReq})
	add("java/net/CookieStore", "remove", "(Ljava/net/URI;Ljava/net/HttpCookie;)Z", &Intrinsic{Sym: "jc_cookiestore_remove", Ret: "i32", Params: []string{"i64", "i64", "i64"}, Instance: true, Requires: cookieReq})
	add("java/net/CookieStore", "removeAll", "()V", &Intrinsic{Sym: "jc_cookiestore_removeAll", Ret: "void", Params: []string{"i64"}, Instance: true, Requires: cookieReq})
	add("java/net/CookiePolicy", "shouldAccept", "(Ljava/net/URI;Ljava/net/HttpCookie;)Z", &Intrinsic{Sym: "jc_cookie_policy_accept", Ret: "i32", Params: []string{"i64", "i64", "i64"}, Instance: true, Requires: cookieReq})
	hc := func(name, desc, sym, ret string, params ...string) {
		add("java/net/HttpCookie", name, desc, &Intrinsic{Sym: sym, Ret: ret,
			Params: append([]string{"i64"}, params...), Instance: true, Requires: cookieReq})
	}
	add("java/net/HttpCookie", "<init>", "(Ljava/lang/String;Ljava/lang/String;)V", &Intrinsic{Sym: "jc_httpcookie_init", Ret: "void", Params: []string{"i64", "i64", "i64"}, Instance: true, Requires: cookieReq})
	hstatic("java/net/HttpCookie", "parse", "(Ljava/lang/String;)Ljava/util/List;", "jc_httpcookie_parse", "i64", "i64")
	hc("getName", "()Ljava/lang/String;", "jc_httpcookie_getName", "i64")
	hc("getValue", "()Ljava/lang/String;", "jc_httpcookie_getValue", "i64")
	hc("getComment", "()Ljava/lang/String;", "jc_httpcookie_getComment", "i64")
	hc("setComment", "(Ljava/lang/String;)V", "jc_httpcookie_setComment", "void", "i64")
	hc("getCommentURL", "()Ljava/lang/String;", "jc_httpcookie_getCommentURL", "i64")
	hc("setCommentURL", "(Ljava/lang/String;)V", "jc_httpcookie_setCommentURL", "void", "i64")
	hc("getDomain", "()Ljava/lang/String;", "jc_httpcookie_getDomain", "i64")
	hc("setDomain", "(Ljava/lang/String;)V", "jc_httpcookie_setDomain", "void", "i64")
	hc("getMaxAge", "()J", "jc_httpcookie_getMaxAge", "i64")
	hc("setMaxAge", "(J)V", "jc_httpcookie_setMaxAge", "void", "i64")
	hc("getPath", "()Ljava/lang/String;", "jc_httpcookie_getPath", "i64")
	hc("setPath", "(Ljava/lang/String;)V", "jc_httpcookie_setPath", "void", "i64")
	hc("getPortlist", "()Ljava/lang/String;", "jc_httpcookie_getPortlist", "i64")
	hc("setPortlist", "(Ljava/lang/String;)V", "jc_httpcookie_setPortlist", "void", "i64")
	hc("getSecure", "()Z", "jc_httpcookie_getSecure", "i32")
	hc("setSecure", "(Z)V", "jc_httpcookie_setSecure", "void", "i32")
	hc("getVersion", "()I", "jc_httpcookie_getVersion", "i32")
	hc("setVersion", "(I)V", "jc_httpcookie_setVersion", "void", "i32")
	hc("isHttpOnly", "()Z", "jc_httpcookie_isHttpOnly", "i32")
	hc("setHttpOnly", "(Z)V", "jc_httpcookie_setHttpOnly", "void", "i32")
	hc("hasExpired", "()Z", "jc_httpcookie_hasExpired", "i32")
	hc("getAttribute", "(Ljava/lang/String;)Ljava/lang/String;", "jc_httpcookie_getAttribute", "i64", "i64")
	hc("setAttribute", "(Ljava/lang/String;Ljava/lang/String;)V", "jc_httpcookie_setAttribute", "void", "i64", "i64")
	hc("toString", "()Ljava/lang/String;", "jc_httpcookie_toString", "i64")
	hc("equals", "(Ljava/lang/Object;)Z", "jc_httpcookie_equals", "i32", "i64")
	hc("hashCode", "()I", "jc_httpcookie_hashCode", "i32")

	// ProxySelector.
	psReq := []string{"java/net/ProxySelector", "jc/ProxySelectorImpl", "jc/ProxySelectorHook",
		"java/net/Proxy", "java/net/Proxy$Type", "java/net/InetSocketAddress", "java/net/URI",
		"java/net/SocketAddress", "java/io/IOException", "java/util/ArrayList", "java/util/List"}
	add("java/net/ProxySelector", "<init>", "()V", &Intrinsic{Sym: "jc_noop", Ret: "void", Instance: true, Requires: psReq})
	hstatic("java/net/ProxySelector", "getDefault", "()Ljava/net/ProxySelector;", "jc_proxyselector_getDefault", "i64")
	hstatic("java/net/ProxySelector", "setDefault", "(Ljava/net/ProxySelector;)V", "jc_proxyselector_setDefault", "void", "i64")
	hstatic("java/net/ProxySelector", "of", "(Ljava/net/InetSocketAddress;)Ljava/net/ProxySelector;", "jc_proxyselector_of", "i64", "i64")
	add("java/net/ProxySelector", "select", "(Ljava/net/URI;)Ljava/util/List;", &Intrinsic{Sym: "jc_proxyselector_select", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: psReq})
	add("java/net/ProxySelector", "connectFailed", "(Ljava/net/URI;Ljava/net/SocketAddress;Ljava/io/IOException;)V", &Intrinsic{Sym: "jc_proxyselector_connectFailed", Ret: "void", Params: []string{"i64", "i64", "i64", "i64"}, Instance: true, Requires: psReq})

	// File URI conversions.
	add("java/io/File", "toURI", "()Ljava/net/URI;", &Intrinsic{Sym: "jc_file_toURI", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: []string{"java/net/URI", "java/net/URISyntaxException"}})
	add("java/io/File", "toURL", "()Ljava/net/URL;", &Intrinsic{Sym: "jc_file_toURL", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: []string{"java/net/URL", "java/net/URI", "java/net/URISyntaxException"}})

	// Atomics, locks, ThreadLocal, TimeUnit and ConcurrentHashMap.
	conc2Req := []string{"java/util/concurrent/atomic/AtomicInteger",
		"java/util/concurrent/atomic/AtomicLong", "java/util/concurrent/atomic/AtomicBoolean",
		"java/util/concurrent/atomic/AtomicReference", "java/util/concurrent/locks/ReentrantLock",
		"java/lang/ThreadLocal", "java/util/concurrent/TimeUnit",
		"java/util/concurrent/ConcurrentHashMap", "java/util/AbstractMap",
		"java/util/function/Supplier", "java/util/Set", "java/util/Iterator",
		"java/util/function/IntUnaryOperator", "java/util/function/IntBinaryOperator",
		"java/util/function/LongUnaryOperator", "java/util/function/LongBinaryOperator",
		"java/lang/UnsupportedOperationException"}
	atom := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret,
			Params: append([]string{"i64"}, params...), Instance: true, Requires: conc2Req})
	}
	atomExtra := func(owner, name, desc, sym, ret string, params []string, extra ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret,
			Params: append([]string{"i64"}, params...), Instance: true,
			Extra: extra, Requires: conc2Req})
	}
	const (
		atomicInt  = "java/util/concurrent/atomic/AtomicInteger"
		atomicLong = "java/util/concurrent/atomic/AtomicLong"
	)
	// AtomicInteger.
	add(atomicInt, "<init>", "()V", &Intrinsic{Sym: "jc_noop", Ret: "void", Instance: true})
	atom(atomicInt, "<init>", "(I)V", "jc_atomic_int_set", "void", "i64")
	atom(atomicInt, "get", "()I", "jc_atomic_int_get", "i32")
	atom(atomicInt, "getPlain", "()I", "jc_atomic_int_get_plain", "i32")
	atom(atomicInt, "getOpaque", "()I", "jc_atomic_int_get_plain", "i32")
	atom(atomicInt, "getAcquire", "()I", "jc_atomic_int_get_acquire", "i32")
	atom(atomicInt, "set", "(I)V", "jc_atomic_int_set", "void", "i64")
	atom(atomicInt, "setPlain", "(I)V", "jc_atomic_int_set_plain", "void", "i64")
	atom(atomicInt, "setOpaque", "(I)V", "jc_atomic_int_set_plain", "void", "i64")
	atom(atomicInt, "setRelease", "(I)V", "jc_atomic_int_set_release", "void", "i64")
	atom(atomicInt, "lazySet", "(I)V", "jc_atomic_int_set_release", "void", "i64")
	atom(atomicInt, "getAndSet", "(I)I", "jc_atomic_int_getAndSet", "i32", "i64")
	atom(atomicInt, "compareAndSet", "(II)Z", "jc_atomic_int_compareAndSet", "i32", "i64", "i64")
	for _, nm := range []string{"weakCompareAndSet", "weakCompareAndSetPlain",
		"weakCompareAndSetVolatile", "weakCompareAndSetAcquire", "weakCompareAndSetRelease"} {
		atom(atomicInt, nm, "(II)Z", "jc_atomic_int_compareAndSet", "i32", "i64", "i64")
	}
	for _, nm := range []string{"compareAndExchange", "compareAndExchangeAcquire", "compareAndExchangeRelease"} {
		atom(atomicInt, nm, "(II)I", "jc_atomic_int_compareAndExchange", "i32", "i64", "i64")
	}
	atomExtra(atomicInt, "getAndIncrement", "()I", "jc_atomic_int_add", "i32",
		[]string{"i64", "i32"}, "i64 1", "i32 0")
	atomExtra(atomicInt, "getAndDecrement", "()I", "jc_atomic_int_add", "i32",
		[]string{"i64", "i32"}, "i64 -1", "i32 0")
	atomExtra(atomicInt, "incrementAndGet", "()I", "jc_atomic_int_add", "i32",
		[]string{"i64", "i32"}, "i64 1", "i32 1")
	atomExtra(atomicInt, "decrementAndGet", "()I", "jc_atomic_int_add", "i32",
		[]string{"i64", "i32"}, "i64 -1", "i32 1")
	atomExtra(atomicInt, "getAndAdd", "(I)I", "jc_atomic_int_add", "i32",
		[]string{"i64", "i32"}, "i32 0")
	atomExtra(atomicInt, "addAndGet", "(I)I", "jc_atomic_int_add", "i32",
		[]string{"i64", "i32"}, "i32 1")
	atomExtra(atomicInt, "getAndUpdate", "(Ljava/util/function/IntUnaryOperator;)I",
		"jc_atomic_update", "i32", []string{"i64", "i32", "i32"}, "i32 0", "i32 0")
	atomExtra(atomicInt, "updateAndGet", "(Ljava/util/function/IntUnaryOperator;)I",
		"jc_atomic_update", "i32", []string{"i64", "i32", "i32"}, "i32 0", "i32 1")
	atomExtra(atomicInt, "getAndAccumulate", "(ILjava/util/function/IntBinaryOperator;)I",
		"jc_atomic_accumulate", "i32", []string{"i64", "i64", "i32", "i32"}, "i32 0", "i32 0")
	atomExtra(atomicInt, "accumulateAndGet", "(ILjava/util/function/IntBinaryOperator;)I",
		"jc_atomic_accumulate", "i32", []string{"i64", "i64", "i32", "i32"}, "i32 0", "i32 1")
	atom(atomicInt, "toString", "()Ljava/lang/String;", "jc_atomic_int_toString", "i64")
	atom(atomicInt, "intValue", "()I", "jc_atomic_int_get", "i32")
	atom(atomicInt, "longValue", "()J", "jc_atomic_int_longValue", "i64")
	atom(atomicInt, "floatValue", "()F", "jc_atomic_int_floatValue", "i64")
	atom(atomicInt, "doubleValue", "()D", "jc_atomic_int_doubleValue", "i64")
	// AtomicLong.
	add(atomicLong, "<init>", "()V", &Intrinsic{Sym: "jc_noop", Ret: "void", Instance: true})
	atom(atomicLong, "<init>", "(J)V", "jc_atomic_set", "void", "i64")
	atom(atomicLong, "get", "()J", "jc_atomic_get", "i64")
	atom(atomicLong, "getPlain", "()J", "jc_atomic_get_plain", "i64")
	atom(atomicLong, "getOpaque", "()J", "jc_atomic_get_plain", "i64")
	atom(atomicLong, "getAcquire", "()J", "jc_atomic_get_acquire", "i64")
	atom(atomicLong, "set", "(J)V", "jc_atomic_set", "void", "i64")
	atom(atomicLong, "setPlain", "(J)V", "jc_atomic_set_plain", "void", "i64")
	atom(atomicLong, "setOpaque", "(J)V", "jc_atomic_set_plain", "void", "i64")
	atom(atomicLong, "setRelease", "(J)V", "jc_atomic_set_release", "void", "i64")
	atom(atomicLong, "lazySet", "(J)V", "jc_atomic_set_release", "void", "i64")
	atom(atomicLong, "getAndSet", "(J)J", "jc_atomic_getAndSet", "i64", "i64")
	atom(atomicLong, "compareAndSet", "(JJ)Z", "jc_atomic_compareAndSet", "i32", "i64", "i64")
	for _, nm := range []string{"weakCompareAndSet", "weakCompareAndSetPlain",
		"weakCompareAndSetVolatile", "weakCompareAndSetAcquire", "weakCompareAndSetRelease"} {
		atom(atomicLong, nm, "(JJ)Z", "jc_atomic_compareAndSet", "i32", "i64", "i64")
	}
	for _, nm := range []string{"compareAndExchange", "compareAndExchangeAcquire", "compareAndExchangeRelease"} {
		atom(atomicLong, nm, "(JJ)J", "jc_atomic_compareAndExchange", "i64", "i64", "i64")
	}
	atom(atomicLong, "getAndAdd", "(J)J", "jc_atomic_getAndAdd", "i64", "i64")
	atom(atomicLong, "addAndGet", "(J)J", "jc_atomic_addAndGet", "i64", "i64")
	atom(atomicLong, "incrementAndGet", "()J", "jc_atomic_incrementAndGet", "i64")
	atom(atomicLong, "getAndIncrement", "()J", "jc_atomic_getAndIncrement", "i64")
	atom(atomicLong, "decrementAndGet", "()J", "jc_atomic_decrementAndGet", "i64")
	atomExtra(atomicLong, "getAndDecrement", "()J", "jc_atomic_getAndAdd", "i64",
		[]string{"i64"}, "i64 -1")
	atomExtra(atomicLong, "getAndUpdate", "(Ljava/util/function/LongUnaryOperator;)J",
		"jc_atomic_update", "i64", []string{"i64", "i32", "i32"}, "i32 1", "i32 0")
	atomExtra(atomicLong, "updateAndGet", "(Ljava/util/function/LongUnaryOperator;)J",
		"jc_atomic_update", "i64", []string{"i64", "i32", "i32"}, "i32 1", "i32 1")
	atomExtra(atomicLong, "getAndAccumulate", "(JLjava/util/function/LongBinaryOperator;)J",
		"jc_atomic_accumulate", "i64", []string{"i64", "i64", "i32", "i32"}, "i32 1", "i32 0")
	atomExtra(atomicLong, "accumulateAndGet", "(JLjava/util/function/LongBinaryOperator;)J",
		"jc_atomic_accumulate", "i64", []string{"i64", "i64", "i32", "i32"}, "i32 1", "i32 1")
	atom(atomicLong, "toString", "()Ljava/lang/String;", "jc_atomic_long_toString", "i64")
	atom(atomicLong, "intValue", "()I", "jc_atomic_get", "i32")
	atom(atomicLong, "longValue", "()J", "jc_atomic_get", "i64")
	atom(atomicLong, "floatValue", "()F", "jc_atomic_long_floatValue", "i64")
	atom(atomicLong, "doubleValue", "()D", "jc_atomic_long_doubleValue", "i64")
	for _, owner := range []string{"java/util/concurrent/atomic/AtomicBoolean", "java/util/concurrent/atomic/AtomicReference"} {
		add(owner, "<init>", "()V", &Intrinsic{Sym: "jc_noop", Ret: "void", Instance: true})
		add(owner, "<init>", "(Z)V", &Intrinsic{Sym: "jc_atomic_set", Ret: "void", Params: []string{"i64", "i32"}, Instance: true, Requires: conc2Req})
		add(owner, "<init>", "(Ljava/lang/Object;)V", &Intrinsic{Sym: "jc_atomic_set", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Requires: conc2Req})
		atom(owner, "get", "()Z", "jc_atomic_get", "i32")
		atom(owner, "get", "()Ljava/lang/Object;", "jc_atomic_get", "i64")
		atom(owner, "set", "(Z)V", "jc_atomic_set", "void", "i32")
		atom(owner, "set", "(Ljava/lang/Object;)V", "jc_atomic_set", "void", "i64")
		atom(owner, "lazySet", "(Ljava/lang/Object;)V", "jc_atomic_set", "void", "i64")
		atom(owner, "getAndSet", "(Z)Z", "jc_atomic_getAndSet", "i32", "i32")
		atom(owner, "getAndSet", "(Ljava/lang/Object;)Ljava/lang/Object;", "jc_atomic_getAndSet", "i64", "i64")
		atom(owner, "compareAndSet", "(ZZ)Z", "jc_atomic_compareAndSet", "i32", "i32", "i32")
		atom(owner, "compareAndSet", "(Ljava/lang/Object;Ljava/lang/Object;)Z", "jc_atomic_compareAndSet", "i32", "i64", "i64")
	}
	// Atomic adders, accumulators, reference pairs, field updaters and VarHandles.
	atomicReq := []string{"java/lang/Number", "java/lang/Boolean", "java/lang/Byte",
		"java/lang/Character", "java/lang/Short", "java/lang/Integer", "java/lang/Long",
		"java/lang/Float", "java/lang/Double", "java/lang/String",
		"java/util/concurrent/atomic/LongAdder", "java/util/concurrent/atomic/DoubleAdder",
		"java/util/concurrent/atomic/LongAccumulator", "java/util/concurrent/atomic/DoubleAccumulator",
		"java/util/concurrent/atomic/AtomicMarkableReference", "java/util/concurrent/atomic/AtomicStampedReference",
		"java/util/concurrent/atomic/AtomicIntegerFieldUpdater", "java/util/concurrent/atomic/AtomicLongFieldUpdater",
		"java/util/concurrent/atomic/AtomicReferenceFieldUpdater",
		"java/util/function/IntUnaryOperator", "java/util/function/IntBinaryOperator",
		"java/util/function/LongUnaryOperator", "java/util/function/LongBinaryOperator",
		"java/util/function/DoubleUnaryOperator", "java/util/function/DoubleBinaryOperator",
		"java/util/function/UnaryOperator", "java/util/function/BinaryOperator",
		"java/lang/invoke/VarHandle", "java/lang/invoke/MethodHandles", "java/lang/invoke/MethodHandles$Lookup",
		"java/lang/invoke/VarHandle$AccessMode",
		"java/lang/invoke/WrongMethodTypeException", "java/lang/ClassCastException",
		"java/lang/NullPointerException", "java/lang/ArrayIndexOutOfBoundsException",
		"java/lang/UnsupportedOperationException", "java/lang/NoSuchFieldException",
		"java/lang/IllegalAccessException", "java/lang/IllegalArgumentException"}
	adder := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret,
			Params: append([]string{"i64"}, params...), Instance: true, Requires: atomicReq})
	}
	add("java/util/concurrent/atomic/LongAdder", "<init>", "()V", &Intrinsic{Sym: "jc_noop", Ret: "void", Instance: true, Requires: atomicReq})
	adder("java/util/concurrent/atomic/LongAdder", "add", "(J)V", "jc_longadder_add", "void", "i64")
	adder("java/util/concurrent/atomic/LongAdder", "increment", "()V", "jc_longadder_increment", "void")
	adder("java/util/concurrent/atomic/LongAdder", "decrement", "()V", "jc_longadder_decrement", "void")
	adder("java/util/concurrent/atomic/LongAdder", "sum", "()J", "jc_longadder_sum", "i64")
	adder("java/util/concurrent/atomic/LongAdder", "reset", "()V", "jc_longadder_reset", "void")
	adder("java/util/concurrent/atomic/LongAdder", "sumThenReset", "()J", "jc_longadder_sumThenReset", "i64")
	adder("java/util/concurrent/atomic/LongAdder", "intValue", "()I", "jc_longadder_intValue", "i32")
	adder("java/util/concurrent/atomic/LongAdder", "longValue", "()J", "jc_longadder_longValue", "i64")
	adder("java/util/concurrent/atomic/LongAdder", "floatValue", "()F", "jc_longadder_floatValue", "i64")
	adder("java/util/concurrent/atomic/LongAdder", "doubleValue", "()D", "jc_longadder_doubleValue", "i64")
	adder("java/util/concurrent/atomic/LongAdder", "toString", "()Ljava/lang/String;", "jc_longadder_toString", "i64")
	add("java/util/concurrent/atomic/DoubleAdder", "<init>", "()V", &Intrinsic{Sym: "jc_noop", Ret: "void", Instance: true, Requires: atomicReq})
	adder("java/util/concurrent/atomic/DoubleAdder", "add", "(D)V", "jc_doubleadder_add", "void", "i64")
	adder("java/util/concurrent/atomic/DoubleAdder", "sum", "()D", "jc_doubleadder_sum", "i64")
	adder("java/util/concurrent/atomic/DoubleAdder", "reset", "()V", "jc_doubleadder_reset", "void")
	adder("java/util/concurrent/atomic/DoubleAdder", "sumThenReset", "()D", "jc_doubleadder_sumThenReset", "i64")
	adder("java/util/concurrent/atomic/DoubleAdder", "doubleValue", "()D", "jc_doubleadder_doubleValue", "i64")
	adder("java/util/concurrent/atomic/DoubleAdder", "floatValue", "()F", "jc_doubleadder_floatValue", "i64")
	adder("java/util/concurrent/atomic/DoubleAdder", "longValue", "()J", "jc_doubleadder_longValue", "i64")
	adder("java/util/concurrent/atomic/DoubleAdder", "intValue", "()I", "jc_doubleadder_intValue", "i32")
	adder("java/util/concurrent/atomic/DoubleAdder", "toString", "()Ljava/lang/String;", "jc_doubleadder_toString", "i64")
	add("java/util/concurrent/atomic/LongAccumulator", "<init>", "(Ljava/util/function/LongBinaryOperator;J)V",
		&Intrinsic{Sym: "jc_longaccum_init", Ret: "void", Params: []string{"i64", "i64", "i64"}, Instance: true, Requires: atomicReq})
	adder("java/util/concurrent/atomic/LongAccumulator", "accumulate", "(J)V", "jc_longaccum_accumulate", "void", "i64")
	adder("java/util/concurrent/atomic/LongAccumulator", "get", "()J", "jc_longaccum_get", "i64")
	adder("java/util/concurrent/atomic/LongAccumulator", "reset", "()V", "jc_longaccum_reset", "void")
	adder("java/util/concurrent/atomic/LongAccumulator", "getThenReset", "()J", "jc_longaccum_getThenReset", "i64")
	adder("java/util/concurrent/atomic/LongAccumulator", "intValue", "()I", "jc_longaccum_intValue", "i32")
	adder("java/util/concurrent/atomic/LongAccumulator", "longValue", "()J", "jc_longaccum_longValue", "i64")
	adder("java/util/concurrent/atomic/LongAccumulator", "floatValue", "()F", "jc_longaccum_floatValue", "i64")
	adder("java/util/concurrent/atomic/LongAccumulator", "doubleValue", "()D", "jc_longaccum_doubleValue", "i64")
	adder("java/util/concurrent/atomic/LongAccumulator", "toString", "()Ljava/lang/String;", "jc_longaccum_toString", "i64")
	add("java/util/concurrent/atomic/DoubleAccumulator", "<init>", "(Ljava/util/function/DoubleBinaryOperator;D)V",
		&Intrinsic{Sym: "jc_doubleaccum_init", Ret: "void", Params: []string{"i64", "i64", "i64"}, Instance: true, Requires: atomicReq})
	adder("java/util/concurrent/atomic/DoubleAccumulator", "accumulate", "(D)V", "jc_doubleaccum_accumulate", "void", "i64")
	adder("java/util/concurrent/atomic/DoubleAccumulator", "get", "()D", "jc_doubleaccum_get", "i64")
	adder("java/util/concurrent/atomic/DoubleAccumulator", "reset", "()V", "jc_doubleaccum_reset", "void")
	adder("java/util/concurrent/atomic/DoubleAccumulator", "getThenReset", "()D", "jc_doubleaccum_getThenReset", "i64")
	adder("java/util/concurrent/atomic/DoubleAccumulator", "doubleValue", "()D", "jc_doubleaccum_doubleValue", "i64")
	adder("java/util/concurrent/atomic/DoubleAccumulator", "floatValue", "()F", "jc_doubleaccum_floatValue", "i64")
	adder("java/util/concurrent/atomic/DoubleAccumulator", "longValue", "()J", "jc_doubleaccum_longValue", "i64")
	adder("java/util/concurrent/atomic/DoubleAccumulator", "intValue", "()I", "jc_doubleaccum_intValue", "i32")
	adder("java/util/concurrent/atomic/DoubleAccumulator", "toString", "()Ljava/lang/String;", "jc_doubleaccum_toString", "i64")
	// AtomicMarkableReference / AtomicStampedReference.
	add("java/util/concurrent/atomic/AtomicMarkableReference", "<init>", "(Ljava/lang/Object;Z)V",
		&Intrinsic{Sym: "jc_refpair_init", Ret: "void", Params: []string{"i64", "i64", "i32"}, Instance: true, Requires: atomicReq})
	add("java/util/concurrent/atomic/AtomicStampedReference", "<init>", "(Ljava/lang/Object;I)V",
		&Intrinsic{Sym: "jc_refpair_init_stamp", Ret: "void", Params: []string{"i64", "i64", "i32"}, Instance: true, Requires: atomicReq})
	for _, owner := range []string{"java/util/concurrent/atomic/AtomicMarkableReference", "java/util/concurrent/atomic/AtomicStampedReference"} {
		adder(owner, "getReference", "()Ljava/lang/Object;", "jc_refpair_getRef", "i64")
		adder(owner, "set", "(Ljava/lang/Object;Z)V", "jc_refpair_set", "void", "i64", "i32")
		adder(owner, "set", "(Ljava/lang/Object;I)V", "jc_refpair_set_stamp", "void", "i64", "i32")
		adder(owner, "lazySet", "(Ljava/lang/Object;Z)V", "jc_refpair_set", "void", "i64", "i32")
		adder(owner, "lazySet", "(Ljava/lang/Object;I)V", "jc_refpair_set_stamp", "void", "i64", "i32")
		adder(owner, "compareAndSet", "(Ljava/lang/Object;Ljava/lang/Object;ZZ)Z", "jc_refpair_cas", "i32", "i64", "i64", "i32", "i32")
		adder(owner, "compareAndSet", "(Ljava/lang/Object;Ljava/lang/Object;II)Z", "jc_refpair_cas_stamp", "i32", "i64", "i64", "i32", "i32")
		adder(owner, "weakCompareAndSet", "(Ljava/lang/Object;Ljava/lang/Object;ZZ)Z", "jc_refpair_cas", "i32", "i64", "i64", "i32", "i32")
		adder(owner, "weakCompareAndSet", "(Ljava/lang/Object;Ljava/lang/Object;II)Z", "jc_refpair_cas_stamp", "i32", "i64", "i64", "i32", "i32")
		adder(owner, "attemptMark", "(Ljava/lang/Object;Z)Z", "jc_refpair_attemptMark", "i32", "i64", "i32")
		adder(owner, "attemptStamp", "(Ljava/lang/Object;I)Z", "jc_refpair_attemptStamp", "i32", "i64", "i32")
	}
	adder("java/util/concurrent/atomic/AtomicMarkableReference", "get", "([Z)Ljava/lang/Object;", "jc_refpair_getRefMark", "i64", "i64")
	adder("java/util/concurrent/atomic/AtomicMarkableReference", "isMarked", "()Z", "jc_refpair_isMarked", "i32")
	adder("java/util/concurrent/atomic/AtomicStampedReference", "get", "([I)Ljava/lang/Object;", "jc_refpair_getRefStamp", "i64", "i64")
	adder("java/util/concurrent/atomic/AtomicStampedReference", "getStamp", "()I", "jc_refpair_getStamp", "i32")
	// Atomic*FieldUpdater.
	add("java/util/concurrent/atomic/AtomicIntegerFieldUpdater", "<init>", "()V", &Intrinsic{Sym: "jc_noop", Ret: "void", Instance: true, Requires: atomicReq})
	add("java/util/concurrent/atomic/AtomicLongFieldUpdater", "<init>", "()V", &Intrinsic{Sym: "jc_noop", Ret: "void", Instance: true, Requires: atomicReq})
	add("java/util/concurrent/atomic/AtomicReferenceFieldUpdater", "<init>", "()V", &Intrinsic{Sym: "jc_noop", Ret: "void", Instance: true, Requires: atomicReq})
	add("java/util/concurrent/atomic/AtomicIntegerFieldUpdater", "newUpdater", "(Ljava/lang/Class;Ljava/lang/String;)Ljava/util/concurrent/atomic/AtomicIntegerFieldUpdater;",
		&Intrinsic{Sym: "jc_fieldupd_new_int", Ret: "i64", Params: []string{"i64", "i64"}, Requires: atomicReq})
	add("java/util/concurrent/atomic/AtomicLongFieldUpdater", "newUpdater", "(Ljava/lang/Class;Ljava/lang/String;)Ljava/util/concurrent/atomic/AtomicLongFieldUpdater;",
		&Intrinsic{Sym: "jc_fieldupd_new_long", Ret: "i64", Params: []string{"i64", "i64"}, Requires: atomicReq})
	add("java/util/concurrent/atomic/AtomicReferenceFieldUpdater", "newUpdater", "(Ljava/lang/Class;Ljava/lang/Class;Ljava/lang/String;)Ljava/util/concurrent/atomic/AtomicReferenceFieldUpdater;",
		&Intrinsic{Sym: "jc_fieldupd_new_ref", Ret: "i64", Params: []string{"i64", "i64", "i64"}, Requires: atomicReq})
	for _, owner := range []string{"java/util/concurrent/atomic/AtomicIntegerFieldUpdater", "java/util/concurrent/atomic/AtomicLongFieldUpdater"} {
		valType := "I"
		if owner == "java/util/concurrent/atomic/AtomicLongFieldUpdater" {
			valType = "J"
		}
		adder(owner, "get", "(Ljava/lang/Object;)"+valType, "jc_fieldupd_get", "i64", "i64")
		adder(owner, "set", "(Ljava/lang/Object;"+valType+")V", "jc_fieldupd_set", "void", "i64", "i64")
		adder(owner, "lazySet", "(Ljava/lang/Object;"+valType+")V", "jc_fieldupd_set", "void", "i64", "i64")
		adder(owner, "compareAndSet", "(Ljava/lang/Object;"+valType+valType+")Z", "jc_fieldupd_cas", "i32", "i64", "i64", "i64")
		adder(owner, "weakCompareAndSet", "(Ljava/lang/Object;"+valType+valType+")Z", "jc_fieldupd_cas", "i32", "i64", "i64", "i64")
		adder(owner, "getAndSet", "(Ljava/lang/Object;"+valType+")"+valType, "jc_fieldupd_getAndSet", "i64", "i64", "i64")
		adder(owner, "getAndAdd", "(Ljava/lang/Object;"+valType+")"+valType, "jc_fieldupd_getAndAdd", "i64", "i64", "i64")
		adder(owner, "addAndGet", "(Ljava/lang/Object;"+valType+")"+valType, "jc_fieldupd_addAndGet", "i64", "i64", "i64")
		adder(owner, "incrementAndGet", "(Ljava/lang/Object;)"+valType, "jc_fieldupd_incrementAndGet", "i64", "i64")
		adder(owner, "getAndIncrement", "(Ljava/lang/Object;)"+valType, "jc_fieldupd_getAndIncrement", "i64", "i64")
		adder(owner, "decrementAndGet", "(Ljava/lang/Object;)"+valType, "jc_fieldupd_decrementAndGet", "i64", "i64")
		adder(owner, "getAndDecrement", "(Ljava/lang/Object;)"+valType, "jc_fieldupd_getAndDecrement", "i64", "i64")
		if valType == "I" {
			adder(owner, "getAndUpdate", "(Ljava/lang/Object;Ljava/util/function/IntUnaryOperator;)I", "jc_fieldupd_getAndUpdate_int", "i64", "i64", "i64")
			adder(owner, "updateAndGet", "(Ljava/lang/Object;Ljava/util/function/IntUnaryOperator;)I", "jc_fieldupd_updateAndGet_int", "i64", "i64", "i64")
			adder(owner, "getAndAccumulate", "(Ljava/lang/Object;ILjava/util/function/IntBinaryOperator;)I", "jc_fieldupd_getAndAccumulate_int", "i64", "i64", "i64", "i64")
			adder(owner, "accumulateAndGet", "(Ljava/lang/Object;ILjava/util/function/IntBinaryOperator;)I", "jc_fieldupd_accumulateAndGet_int", "i64", "i64", "i64", "i64")
		} else {
			adder(owner, "getAndUpdate", "(Ljava/lang/Object;Ljava/util/function/LongUnaryOperator;)J", "jc_fieldupd_getAndUpdate_long", "i64", "i64", "i64")
			adder(owner, "updateAndGet", "(Ljava/lang/Object;Ljava/util/function/LongUnaryOperator;)J", "jc_fieldupd_updateAndGet_long", "i64", "i64", "i64")
			adder(owner, "getAndAccumulate", "(Ljava/lang/Object;JLjava/util/function/LongBinaryOperator;)J", "jc_fieldupd_getAndAccumulate_long", "i64", "i64", "i64", "i64")
			adder(owner, "accumulateAndGet", "(Ljava/lang/Object;JLjava/util/function/LongBinaryOperator;)J", "jc_fieldupd_accumulateAndGet_long", "i64", "i64", "i64", "i64")
		}
	}
	refup := "java/util/concurrent/atomic/AtomicReferenceFieldUpdater"
	adder(refup, "get", "(Ljava/lang/Object;)Ljava/lang/Object;", "jc_fieldupd_get", "i64", "i64")
	adder(refup, "set", "(Ljava/lang/Object;Ljava/lang/Object;)V", "jc_fieldupd_set", "void", "i64", "i64")
	adder(refup, "lazySet", "(Ljava/lang/Object;Ljava/lang/Object;)V", "jc_fieldupd_set", "void", "i64", "i64")
	adder(refup, "compareAndSet", "(Ljava/lang/Object;Ljava/lang/Object;Ljava/lang/Object;)Z", "jc_fieldupd_cas", "i32", "i64", "i64", "i64")
	adder(refup, "weakCompareAndSet", "(Ljava/lang/Object;Ljava/lang/Object;Ljava/lang/Object;)Z", "jc_fieldupd_cas", "i32", "i64", "i64", "i64")
	adder(refup, "getAndSet", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;", "jc_fieldupd_getAndSet", "i64", "i64", "i64")
	adder(refup, "getAndUpdate", "(Ljava/lang/Object;Ljava/util/function/UnaryOperator;)Ljava/lang/Object;", "jc_fieldupd_getAndUpdate_ref", "i64", "i64", "i64")
	adder(refup, "updateAndGet", "(Ljava/lang/Object;Ljava/util/function/UnaryOperator;)Ljava/lang/Object;", "jc_fieldupd_updateAndGet_ref", "i64", "i64", "i64")
	adder(refup, "getAndAccumulate", "(Ljava/lang/Object;Ljava/lang/Object;Ljava/util/function/BinaryOperator;)Ljava/lang/Object;", "jc_fieldupd_getAndAccumulate_ref", "i64", "i64", "i64", "i64")
	adder(refup, "accumulateAndGet", "(Ljava/lang/Object;Ljava/lang/Object;Ljava/util/function/BinaryOperator;)Ljava/lang/Object;", "jc_fieldupd_accumulateAndGet_ref", "i64", "i64", "i64", "i64")
	// AtomicIntegerArray / AtomicLongArray / AtomicReferenceArray.
	aarrayReq := append(append([]string{}, atomicReq...), "[I", "[J", "[Ljava/lang/Object;")
	aarr := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret,
			Params: append([]string{"i64"}, params...), Instance: true, Requires: aarrayReq})
	}
	aarrExtra := func(owner, name, desc, sym, ret string, params []string, extra ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret, Params: params,
			Instance: true, Extra: extra, Requires: aarrayReq})
	}
	for _, spec := range []struct {
		owner string
		kind  int
		val   string
		arr   string
	}{
		{"java/util/concurrent/atomic/AtomicIntegerArray", 0, "I", "[I"},
		{"java/util/concurrent/atomic/AtomicLongArray", 1, "J", "[J"},
		{"java/util/concurrent/atomic/AtomicReferenceArray", 2, "Ljava/lang/Object;", "[Ljava/lang/Object;"},
	} {
		owner, kind, val, arrDesc := spec.owner, fmt.Sprint(spec.kind), spec.val, spec.arr
		add(owner, "<init>", "(I)V", &Intrinsic{Sym: "jc_aarray_init_len", Ret: "void",
			Params: []string{"i64", "i32", "i32"}, Instance: true, Extra: []string{"i32 " + kind}, Requires: aarrayReq})
		add(owner, "<init>", "("+arrDesc+")V", &Intrinsic{Sym: "jc_aarray_init_copy", Ret: "void",
			Params: []string{"i64", "i64", "i32"}, Instance: true, Extra: []string{"i32 " + kind}, Requires: aarrayReq})
		aarr(owner, "length", "()I", "jc_aarray_length", "i32")
		for _, nm := range []string{"get", "getPlain", "getOpaque", "getAcquire"} {
			aarrExtra(owner, nm, "(I)"+val, "jc_aarray_get", "i64",
				[]string{"i64", "i32", "i32"}, "i32 "+kind)
		}
		for _, nm := range []string{"set", "lazySet", "setPlain", "setOpaque", "setRelease"} {
			aarrExtra(owner, nm, "(I"+val+")V", "jc_aarray_set", "void",
				[]string{"i64", "i32", "i64", "i32"}, "i32 "+kind)
		}
		aarrExtra(owner, "getAndSet", "(I"+val+")"+val, "jc_aarray_getAndSet", "i64",
			[]string{"i64", "i32", "i64", "i32"}, "i32 "+kind)
		for _, nm := range []string{"compareAndSet", "weakCompareAndSet", "weakCompareAndSetPlain",
			"weakCompareAndSetVolatile", "weakCompareAndSetAcquire", "weakCompareAndSetRelease"} {
			aarrExtra(owner, nm, "(I"+val+val+")Z", "jc_aarray_cas", "i32",
				[]string{"i64", "i32", "i64", "i64", "i32"}, "i32 "+kind)
		}
		for _, nm := range []string{"compareAndExchange", "compareAndExchangeAcquire", "compareAndExchangeRelease"} {
			aarrExtra(owner, nm, "(I"+val+val+")"+val, "jc_aarray_compareExchange", "i64",
				[]string{"i64", "i32", "i64", "i64", "i32"}, "i32 "+kind)
		}
		if spec.kind != 2 {
			aarrExtra(owner, "getAndAdd", "(I"+val+")"+val, "jc_aarray_add", "i64",
				[]string{"i64", "i32", "i64", "i32", "i32"}, "i32 "+kind, "i32 0")
			aarrExtra(owner, "addAndGet", "(I"+val+")"+val, "jc_aarray_add", "i64",
				[]string{"i64", "i32", "i64", "i32", "i32"}, "i32 "+kind, "i32 1")
			for _, nm := range []string{"getAndIncrement", "getAndDecrement"} {
				delta := "1"
				if nm == "getAndDecrement" {
					delta = "-1"
				}
				aarrExtra(owner, nm, "(I)"+val, "jc_aarray_add", "i64",
					[]string{"i64", "i32", "i64", "i32", "i32"}, "i64 "+delta, "i32 "+kind, "i32 0")
			}
			for _, nm := range []string{"incrementAndGet", "decrementAndGet"} {
				delta := "1"
				if nm == "decrementAndGet" {
					delta = "-1"
				}
				aarrExtra(owner, nm, "(I)"+val, "jc_aarray_add", "i64",
					[]string{"i64", "i32", "i64", "i32", "i32"}, "i64 "+delta, "i32 "+kind, "i32 1")
			}
		}
		unary := "(ILjava/util/function/IntUnaryOperator;)" + val
		if spec.kind == 1 {
			unary = "(ILjava/util/function/LongUnaryOperator;)" + val
		} else if spec.kind == 2 {
			unary = "(ILjava/util/function/UnaryOperator;)" + val
		}
		for i, nm := range []string{"getAndUpdate", "updateAndGet"} {
			aarrExtra(owner, nm, unary, "jc_aarray_update", "i64",
				[]string{"i64", "i32", "i64", "i32", "i32"}, "i32 "+kind, fmt.Sprintf("i32 %d", i))
		}
		binary := "(IILjava/util/function/IntBinaryOperator;)" + val
		if spec.kind == 1 {
			binary = "(IJLjava/util/function/LongBinaryOperator;)" + val
		} else if spec.kind == 2 {
			binary = "(ILjava/lang/Object;Ljava/util/function/BinaryOperator;)" + val
		}
		for i, nm := range []string{"getAndAccumulate", "accumulateAndGet"} {
			aarrExtra(owner, nm, binary, "jc_aarray_accumulate", "i64",
				[]string{"i64", "i32", "i64", "i64", "i32", "i32"}, "i32 "+kind, fmt.Sprintf("i32 %d", i))
		}
		aarrExtra(owner, "toString", "()Ljava/lang/String;", "jc_aarray_toString", "i64",
			[]string{"i64", "i32"}, "i32 "+kind)
	}
	// MethodHandles.Lookup and VarHandle factories.
	add("java/lang/invoke/MethodHandles", "lookup", "()Ljava/lang/invoke/MethodHandles$Lookup;",
		&Intrinsic{Sym: "jc_mh_lookup", Ret: "i64", CallerArg: true, Requires: mhRuntimeClasses})
	add("java/lang/invoke/MethodHandles", "publicLookup", "()Ljava/lang/invoke/MethodHandles$Lookup;",
		&Intrinsic{Sym: "jc_mh_public_lookup", Ret: "i64", Requires: mhRuntimeClasses})
	add("java/lang/invoke/MethodHandles", "classData", "(Ljava/lang/invoke/MethodHandles$Lookup;Ljava/lang/String;Ljava/lang/Class;)Ljava/lang/Object;",
		&Intrinsic{Sym: "jc_mh_class_data", Ret: "i64", Params: []string{"i64", "i64", "i64"}, Requires: mhRuntimeClasses})
	add("java/lang/invoke/MethodHandles", "classDataAt", "(Ljava/lang/invoke/MethodHandles$Lookup;Ljava/lang/String;Ljava/lang/Class;I)Ljava/lang/Object;",
		&Intrinsic{Sym: "jc_mh_class_data_at", Ret: "i64", Params: []string{"i64", "i64", "i64", "i32"}, Requires: mhRuntimeClasses})
	add("java/lang/invoke/MethodHandles", "privateLookupIn", "(Ljava/lang/Class;Ljava/lang/invoke/MethodHandles$Lookup;)Ljava/lang/invoke/MethodHandles$Lookup;",
		&Intrinsic{Sym: "jc_mh_private_lookup_in", Ret: "i64", Params: []string{"i64", "i64"}, Requires: mhRuntimeClasses})
	add("java/lang/invoke/MethodHandles", "arrayElementVarHandle", "(Ljava/lang/Class;)Ljava/lang/invoke/VarHandle;",
		&Intrinsic{Sym: "jc_varhandle_new_array", Ret: "i64", Params: []string{"i64"}, Requires: atomicReq})
	add("java/lang/invoke/MethodHandles", "byteArrayViewVarHandle", "(Ljava/lang/Class;Ljava/nio/ByteOrder;)Ljava/lang/invoke/VarHandle;",
		&Intrinsic{Sym: "jc_varhandle_new_byte_array_view", Ret: "i64", Params: []string{"i64", "i64"}, Requires: append(append([]string{}, atomicReq...), "java/nio/ByteOrder")})
	add("java/lang/invoke/MethodHandles", "byteBufferViewVarHandle", "(Ljava/lang/Class;Ljava/nio/ByteOrder;)Ljava/lang/invoke/VarHandle;",
		&Intrinsic{Sym: "jc_varhandle_new_byte_buffer_view", Ret: "i64", Params: []string{"i64", "i64"}, Requires: append(append([]string{}, atomicReq...), "java/nio/ByteOrder", "java/nio/ByteBuffer")})
	vhAdapterReq := append(append([]string{}, atomicReq...),
		"java/lang/invoke/MethodHandle", "java/lang/invoke/MethodType", "java/util/List",
		"java/lang/IllegalStateException", "java/lang/RuntimeException",
		"java/lang/Error", "java/lang/Throwable")
	add("java/lang/invoke/MethodHandles", "filterValue", "(Ljava/lang/invoke/VarHandle;Ljava/lang/invoke/MethodHandle;Ljava/lang/invoke/MethodHandle;)Ljava/lang/invoke/VarHandle;",
		&Intrinsic{Sym: "jc_varhandle_new_filter_value", Ret: "i64", Params: []string{"i64", "i64", "i64"}, Requires: vhAdapterReq})
	add("java/lang/invoke/MethodHandles", "filterCoordinates", "(Ljava/lang/invoke/VarHandle;I[Ljava/lang/invoke/MethodHandle;)Ljava/lang/invoke/VarHandle;",
		&Intrinsic{Sym: "jc_varhandle_new_filter_coordinates", Ret: "i64", Params: []string{"i64", "i32", "i64"}, Requires: vhAdapterReq})
	add("java/lang/invoke/MethodHandles", "insertCoordinates", "(Ljava/lang/invoke/VarHandle;I[Ljava/lang/Object;)Ljava/lang/invoke/VarHandle;",
		&Intrinsic{Sym: "jc_varhandle_new_insert_coordinates", Ret: "i64", Params: []string{"i64", "i32", "i64"}, Requires: vhAdapterReq})
	add("java/lang/invoke/MethodHandles", "permuteCoordinates", "(Ljava/lang/invoke/VarHandle;Ljava/util/List;[I)Ljava/lang/invoke/VarHandle;",
		&Intrinsic{Sym: "jc_varhandle_new_permute_coordinates", Ret: "i64", Params: []string{"i64", "i64", "i64"}, Requires: vhAdapterReq})
	add("java/lang/invoke/MethodHandles", "collectCoordinates", "(Ljava/lang/invoke/VarHandle;ILjava/lang/invoke/MethodHandle;)Ljava/lang/invoke/VarHandle;",
		&Intrinsic{Sym: "jc_varhandle_new_collect_coordinates", Ret: "i64", Params: []string{"i64", "i32", "i64"}, Requires: vhAdapterReq})
	add("java/lang/invoke/MethodHandles", "dropCoordinates", "(Ljava/lang/invoke/VarHandle;I[Ljava/lang/Class;)Ljava/lang/invoke/VarHandle;",
		&Intrinsic{Sym: "jc_varhandle_new_drop_coordinates", Ret: "i64", Params: []string{"i64", "i32", "i64"}, Requires: vhAdapterReq})
	add("java/lang/invoke/MethodHandles$Lookup", "findVarHandle", "(Ljava/lang/Class;Ljava/lang/String;Ljava/lang/Class;)Ljava/lang/invoke/VarHandle;",
		&Intrinsic{Sym: "jc_varhandle_new_field", Ret: "i64", Params: []string{"i64", "i64", "i64", "i64", "i32"}, Instance: true, Extra: []string{"i32 0"}, Requires: atomicReq})
	add("java/lang/invoke/MethodHandles$Lookup", "findStaticVarHandle", "(Ljava/lang/Class;Ljava/lang/String;Ljava/lang/Class;)Ljava/lang/invoke/VarHandle;",
		&Intrinsic{Sym: "jc_varhandle_new_field", Ret: "i64", Params: []string{"i64", "i64", "i64", "i64", "i32"}, Instance: true, Extra: []string{"i32 1"}, Requires: atomicReq})
	add("java/lang/invoke/MethodHandles$Lookup", "in", "(Ljava/lang/Class;)Ljava/lang/invoke/MethodHandles$Lookup;",
		&Intrinsic{Sym: "jc_mh_lookup_in", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: mhRuntimeClasses})
	vhMetaReq := append([]string{}, atomicReq...)
	vhMetaReq = append(vhMetaReq, "java/lang/Class", "java/util/List", "java/util/ArrayList",
		"java/lang/invoke/MethodType", "java/lang/invoke/MethodHandle", "int")
	add("java/lang/invoke/VarHandle", "hasInvokeExactBehavior", "()Z",
		&Intrinsic{Sym: "jc_varhandle_has_exact", Ret: "i32", Params: []string{"i64"}, Instance: true, Requires: atomicReq})
	add("java/lang/invoke/VarHandle", "withInvokeExactBehavior", "()Ljava/lang/invoke/VarHandle;",
		&Intrinsic{Sym: "jc_varhandle_with_exact", Ret: "i64", Params: []string{"i64", "i32"}, Instance: true, Extra: []string{"i32 1"}, Requires: atomicReq})
	add("java/lang/invoke/VarHandle", "withInvokeBehavior", "()Ljava/lang/invoke/VarHandle;",
		&Intrinsic{Sym: "jc_varhandle_with_exact", Ret: "i64", Params: []string{"i64", "i32"}, Instance: true, Extra: []string{"i32 0"}, Requires: atomicReq})
	add("java/lang/invoke/VarHandle", "varType", "()Ljava/lang/Class;",
		&Intrinsic{Sym: "jc_varhandle_var_type", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: vhMetaReq})
	add("java/lang/invoke/VarHandle", "coordinateTypes", "()Ljava/util/List;",
		&Intrinsic{Sym: "jc_varhandle_coordinate_types", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: vhMetaReq})
	add("java/lang/invoke/VarHandle", "toString", "()Ljava/lang/String;",
		&Intrinsic{Sym: "jc_varhandle_to_string", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: vhMetaReq})
	add("java/lang/invoke/VarHandle", "isAccessModeSupported", "(Ljava/lang/invoke/VarHandle$AccessMode;)Z",
		&Intrinsic{Sym: "jc_varhandle_is_supported", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true, Requires: vhMetaReq})
	add("java/lang/invoke/VarHandle", "accessModeType", "(Ljava/lang/invoke/VarHandle$AccessMode;)Ljava/lang/invoke/MethodType;",
		&Intrinsic{Sym: "jc_varhandle_access_mode_type", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: vhMetaReq})
	add("java/lang/invoke/VarHandle", "toMethodHandle", "(Ljava/lang/invoke/VarHandle$AccessMode;)Ljava/lang/invoke/MethodHandle;",
		&Intrinsic{Sym: "jc_varhandle_to_method_handle", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: vhMetaReq})
	for _, nm := range []string{"fullFence", "acquireFence", "releaseFence", "loadLoadFence", "storeStoreFence"} {
		add("java/lang/invoke/VarHandle", nm, "()V",
			&Intrinsic{Sym: "jc_varhandle_fence", Ret: "void", Requires: atomicReq})
	}
	amNames := []string{
		"GET", "SET", "GET_VOLATILE", "SET_VOLATILE",
		"GET_ACQUIRE", "SET_RELEASE", "GET_OPAQUE", "SET_OPAQUE",
		"COMPARE_AND_SET", "COMPARE_AND_EXCHANGE",
		"COMPARE_AND_EXCHANGE_ACQUIRE", "COMPARE_AND_EXCHANGE_RELEASE",
		"WEAK_COMPARE_AND_SET_PLAIN", "WEAK_COMPARE_AND_SET",
		"WEAK_COMPARE_AND_SET_ACQUIRE", "WEAK_COMPARE_AND_SET_RELEASE",
		"GET_AND_SET", "GET_AND_SET_ACQUIRE", "GET_AND_SET_RELEASE",
		"GET_AND_ADD", "GET_AND_ADD_ACQUIRE", "GET_AND_ADD_RELEASE",
		"GET_AND_BITWISE_OR", "GET_AND_BITWISE_OR_RELEASE", "GET_AND_BITWISE_OR_ACQUIRE",
		"GET_AND_BITWISE_AND", "GET_AND_BITWISE_AND_RELEASE", "GET_AND_BITWISE_AND_ACQUIRE",
		"GET_AND_BITWISE_XOR", "GET_AND_BITWISE_XOR_RELEASE", "GET_AND_BITWISE_XOR_ACQUIRE",
	}
	for i, nm := range amNames {
		staticKinds["java/lang/invoke/VarHandle$AccessMode."+nm] = fmt.Sprintf("varhandle_am_%d", i)
	}
	for i, nm := range []string{"NESTMATE", "STRONG"} {
		staticKinds["java/lang/invoke/MethodHandles$Lookup$ClassOption."+nm] = fmt.Sprintf("classoption_%d", i)
	}
	add("java/lang/invoke/MethodHandles$Lookup$ClassOption", "values", "()[Ljava/lang/invoke/MethodHandles$Lookup$ClassOption;",
		&Intrinsic{Sym: "jc_lookup_class_option_values", Ret: "i64",
			Requires: []string{"java/lang/invoke/MethodHandles$Lookup$ClassOption", "[Ljava/lang/invoke/MethodHandles$Lookup$ClassOption;"}})
	add("java/lang/invoke/MethodHandles$Lookup$ClassOption", "valueOf", "(Ljava/lang/String;)Ljava/lang/invoke/MethodHandles$Lookup$ClassOption;",
		&Intrinsic{Sym: "jc_lookup_class_option_valueOf", Ret: "i64", Params: []string{"i64"},
			Requires: []string{"java/lang/invoke/MethodHandles$Lookup$ClassOption", "java/lang/IllegalArgumentException"}})
	for i, nm := range []string{"REF_getField", "REF_getStatic", "REF_putField",
		"REF_putStatic", "REF_invokeVirtual", "REF_invokeStatic",
		"REF_invokeSpecial", "REF_newInvokeSpecial", "REF_invokeInterface"} {
		staticKinds["java/lang/invoke/MethodHandleInfo."+nm] = fmt.Sprintf("lit_%d", i+1)
	}
	add("java/lang/invoke/VarHandle$AccessMode", "values", "()[Ljava/lang/invoke/VarHandle$AccessMode;",
		&Intrinsic{Sym: "jc_varhandle_access_mode_values", Ret: "i64",
			Requires: []string{"java/lang/invoke/VarHandle$AccessMode", "[Ljava/lang/invoke/VarHandle$AccessMode;"}})
	add("java/lang/invoke/VarHandle$AccessMode", "valueOf", "(Ljava/lang/String;)Ljava/lang/invoke/VarHandle$AccessMode;",
		&Intrinsic{Sym: "jc_varhandle_access_mode_valueOf", Ret: "i64", Params: []string{"i64"},
			Requires: []string{"java/lang/invoke/VarHandle$AccessMode", "java/lang/IllegalArgumentException"}})

	// MethodHandles.Lookup modes and member lookup.
	mhLookup := func(name, desc, sym string, params ...string) {
		add("java/lang/invoke/MethodHandles$Lookup", name, desc, &Intrinsic{Sym: sym, Ret: "i64",
			Params: append([]string{"i64"}, params...), Instance: true, Requires: mhRuntimeClasses})
	}
	add("java/lang/invoke/MethodHandles$Lookup", "lookupModes", "()I",
		&Intrinsic{Sym: "jc_mh_lookup_modes", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: mhRuntimeClasses})
	add("java/lang/invoke/MethodHandles$Lookup", "lookupClass", "()Ljava/lang/Class;",
		&Intrinsic{Sym: "jc_mh_lookup_class", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: mhRuntimeClasses})
	add("java/lang/invoke/MethodHandles$Lookup", "previousLookupClass", "()Ljava/lang/Class;",
		&Intrinsic{Sym: "jc_mh_lookup_prev_class", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: mhRuntimeClasses})
	add("java/lang/invoke/MethodHandles$Lookup", "hasPrivateAccess", "()Z",
		&Intrinsic{Sym: "jc_mh_lookup_has_private", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: mhRuntimeClasses})
	add("java/lang/invoke/MethodHandles$Lookup", "hasFullPrivilegeAccess", "()Z",
		&Intrinsic{Sym: "jc_mh_lookup_has_full", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: mhRuntimeClasses})
	add("java/lang/invoke/MethodHandles$Lookup", "toString", "()Ljava/lang/String;",
		&Intrinsic{Sym: "jc_mh_lookup_toString", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: mhRuntimeClasses})
	mhLookup("dropLookupMode", "(I)Ljava/lang/invoke/MethodHandles$Lookup;", "jc_mh_lookup_drop", "i32")
	mhLookup("findStatic", "(Ljava/lang/Class;Ljava/lang/String;Ljava/lang/invoke/MethodType;)Ljava/lang/invoke/MethodHandle;", "jc_mh_lookup_find_static", "i64", "i64", "i64")
	mhLookup("findVirtual", "(Ljava/lang/Class;Ljava/lang/String;Ljava/lang/invoke/MethodType;)Ljava/lang/invoke/MethodHandle;", "jc_mh_lookup_find_virtual", "i64", "i64", "i64")
	mhLookup("findSpecial", "(Ljava/lang/Class;Ljava/lang/String;Ljava/lang/invoke/MethodType;Ljava/lang/Class;)Ljava/lang/invoke/MethodHandle;", "jc_mh_lookup_find_special", "i64", "i64", "i64", "i64")
	mhLookup("findConstructor", "(Ljava/lang/Class;Ljava/lang/invoke/MethodType;)Ljava/lang/invoke/MethodHandle;", "jc_mh_lookup_find_ctor", "i64", "i64")
	mhLookup("findGetter", "(Ljava/lang/Class;Ljava/lang/String;Ljava/lang/Class;)Ljava/lang/invoke/MethodHandle;", "jc_mh_lookup_find_getter", "i64", "i64", "i64")
	mhLookup("findSetter", "(Ljava/lang/Class;Ljava/lang/String;Ljava/lang/Class;)Ljava/lang/invoke/MethodHandle;", "jc_mh_lookup_find_setter", "i64", "i64", "i64")
	mhLookup("findStaticGetter", "(Ljava/lang/Class;Ljava/lang/String;Ljava/lang/Class;)Ljava/lang/invoke/MethodHandle;", "jc_mh_lookup_find_static_getter", "i64", "i64", "i64")
	mhLookup("findStaticSetter", "(Ljava/lang/Class;Ljava/lang/String;Ljava/lang/Class;)Ljava/lang/invoke/MethodHandle;", "jc_mh_lookup_find_static_setter", "i64", "i64", "i64")
	mhLookup("bind", "(Ljava/lang/Object;Ljava/lang/String;Ljava/lang/invoke/MethodType;)Ljava/lang/invoke/MethodHandle;", "jc_mh_lookup_bind", "i64", "i64", "i64")
	mhLookup("findClass", "(Ljava/lang/String;)Ljava/lang/Class;", "jc_mh_lookup_find_class", "i64")
	mhLookup("defineClass", "([B)Ljava/lang/Class;", "jc_mh_lookup_define_class", "i64")
	add("java/lang/invoke/MethodHandles$Lookup", "defineHiddenClass", "([BZ[Ljava/lang/invoke/MethodHandles$Lookup$ClassOption;)Ljava/lang/invoke/MethodHandles$Lookup;",
		&Intrinsic{Sym: "jc_mh_lookup_define_hidden_class", Ret: "i64", Params: []string{"i64", "i64", "i32", "i64"}, Instance: true,
			Requires: append(append([]string{}, mhRuntimeClasses...), "java/lang/invoke/MethodHandles$Lookup$ClassOption")})
	add("java/lang/invoke/MethodHandles$Lookup", "defineHiddenClassWithClassData", "([BLjava/lang/Object;Z[Ljava/lang/invoke/MethodHandles$Lookup$ClassOption;)Ljava/lang/invoke/MethodHandles$Lookup;",
		&Intrinsic{Sym: "jc_mh_lookup_define_hidden_class_with_data", Ret: "i64", Params: []string{"i64", "i64", "i64", "i32", "i64"}, Instance: true,
			Requires: append(append([]string{}, mhRuntimeClasses...), "java/lang/invoke/MethodHandles$Lookup$ClassOption")})
	mhLookup("accessClass", "(Ljava/lang/Class;)Ljava/lang/Class;", "jc_mh_lookup_access_class", "i64")
	mhLookup("ensureInitialized", "(Ljava/lang/Class;)Ljava/lang/Class;", "jc_mh_lookup_ensure_initialized", "i64")
	mhLookup("unreflect", "(Ljava/lang/reflect/Method;)Ljava/lang/invoke/MethodHandle;", "jc_mh_lookup_unreflect", "i64")
	mhLookup("unreflectSpecial", "(Ljava/lang/reflect/Method;Ljava/lang/Class;)Ljava/lang/invoke/MethodHandle;", "jc_mh_lookup_unreflect_special", "i64", "i64")
	mhLookup("unreflectConstructor", "(Ljava/lang/reflect/Constructor;)Ljava/lang/invoke/MethodHandle;", "jc_mh_lookup_unreflect_ctor", "i64")
	mhLookup("unreflectGetter", "(Ljava/lang/reflect/Field;)Ljava/lang/invoke/MethodHandle;", "jc_mh_lookup_unreflect_getter", "i64")
	mhLookup("unreflectSetter", "(Ljava/lang/reflect/Field;)Ljava/lang/invoke/MethodHandle;", "jc_mh_lookup_unreflect_setter", "i64")
	mhLookup("unreflectVarHandle", "(Ljava/lang/reflect/Field;)Ljava/lang/invoke/VarHandle;", "jc_mh_lookup_unreflect_varhandle", "i64")
	mhLookup("revealDirect", "(Ljava/lang/invoke/MethodHandle;)Ljava/lang/invoke/MethodHandleInfo;", "jc_mh_lookup_reveal_direct", "i64")

	// MethodHandles static factories and combinators.
	mhStatic := func(name, desc, sym string, params ...string) {
		add("java/lang/invoke/MethodHandles", name, desc, &Intrinsic{Sym: sym, Ret: "i64",
			Params: params, Requires: mhRuntimeClasses})
	}
	mhStatic("arrayElementGetter", "(Ljava/lang/Class;)Ljava/lang/invoke/MethodHandle;", "jc_mh_array_getter", "i64")
	mhStatic("arrayElementSetter", "(Ljava/lang/Class;)Ljava/lang/invoke/MethodHandle;", "jc_mh_array_setter", "i64")
	mhStatic("arrayLength", "(Ljava/lang/Class;)Ljava/lang/invoke/MethodHandle;", "jc_mh_array_length", "i64")
	mhStatic("arrayConstructor", "(Ljava/lang/Class;)Ljava/lang/invoke/MethodHandle;", "jc_mh_array_constructor", "i64")
	mhStatic("constant", "(Ljava/lang/Class;Ljava/lang/Object;)Ljava/lang/invoke/MethodHandle;", "jc_mh_constant", "i64", "i64")
	mhStatic("identity", "(Ljava/lang/Class;)Ljava/lang/invoke/MethodHandle;", "jc_mh_identity", "i64")
	mhStatic("zero", "(Ljava/lang/Class;)Ljava/lang/invoke/MethodHandle;", "jc_mh_zero", "i64")
	mhStatic("empty", "(Ljava/lang/invoke/MethodType;)Ljava/lang/invoke/MethodHandle;", "jc_mh_empty", "i64")
	mhStatic("insertArguments", "(Ljava/lang/invoke/MethodHandle;I[Ljava/lang/Object;)Ljava/lang/invoke/MethodHandle;", "jc_mh_insert_arguments", "i64", "i32", "i64")
	mhStatic("filterArguments", "(Ljava/lang/invoke/MethodHandle;I[Ljava/lang/invoke/MethodHandle;)Ljava/lang/invoke/MethodHandle;", "jc_mh_feather_arguments", "i64", "i32", "i64")
	mhStatic("collectArguments", "(Ljava/lang/invoke/MethodHandle;ILjava/lang/invoke/MethodHandle;)Ljava/lang/invoke/MethodHandle;", "jc_mh_collect_arguments", "i64", "i32", "i64")
	mhStatic("filterReturnValue", "(Ljava/lang/invoke/MethodHandle;Ljava/lang/invoke/MethodHandle;)Ljava/lang/invoke/MethodHandle;", "jc_mh_filter_return_value", "i64", "i64")
	mhStatic("foldArguments", "(Ljava/lang/invoke/MethodHandle;Ljava/lang/invoke/MethodHandle;)Ljava/lang/invoke/MethodHandle;", "jc_mh_fold_arguments_default", "i64", "i64")
	mhStatic("foldArguments", "(Ljava/lang/invoke/MethodHandle;ILjava/lang/invoke/MethodHandle;)Ljava/lang/invoke/MethodHandle;", "jc_mh_fold_arguments", "i64", "i32", "i64")
	mhStatic("guardWithTest", "(Ljava/lang/invoke/MethodHandle;Ljava/lang/invoke/MethodHandle;Ljava/lang/invoke/MethodHandle;)Ljava/lang/invoke/MethodHandle;", "jc_mh_guard_with_test", "i64", "i64", "i64")
	mhStatic("dropArguments", "(Ljava/lang/invoke/MethodHandle;I[Ljava/lang/Class;)Ljava/lang/invoke/MethodHandle;", "jc_mh_drop_arguments", "i64", "i32", "i64")
	mhStatic("dropArguments", "(Ljava/lang/invoke/MethodHandle;ILjava/util/List;)Ljava/lang/invoke/MethodHandle;", "jc_mh_drop_arguments_list", "i64", "i32", "i64")
	mhStatic("explicitCastArguments", "(Ljava/lang/invoke/MethodHandle;Ljava/lang/invoke/MethodType;)Ljava/lang/invoke/MethodHandle;", "jc_mh_explicit_cast", "i64", "i64")
	mhStatic("spreadInvoker", "(Ljava/lang/invoke/MethodType;I)Ljava/lang/invoke/MethodHandle;", "jc_mh_spread_invoker", "i64", "i32")
	mhStatic("exactInvoker", "(Ljava/lang/invoke/MethodType;)Ljava/lang/invoke/MethodHandle;", "jc_mh_exact_invoker", "i64")
	mhStatic("invoker", "(Ljava/lang/invoke/MethodType;)Ljava/lang/invoke/MethodHandle;", "jc_mh_invoker", "i64")
	mhStatic("dropReturn", "(Ljava/lang/invoke/MethodHandle;)Ljava/lang/invoke/MethodHandle;", "jc_mh_drop_return", "i64")
	mhStatic("dropArgumentsToMatch", "(Ljava/lang/invoke/MethodHandle;ILjava/util/List;I)Ljava/lang/invoke/MethodHandle;", "jc_mh_drop_arguments_to_match_list", "i64", "i32", "i64", "i32")
	mhStatic("permuteArguments", "(Ljava/lang/invoke/MethodHandle;Ljava/lang/invoke/MethodType;[I)Ljava/lang/invoke/MethodHandle;", "jc_mh_permute_arguments", "i64", "i64", "i64")
	mhStatic("catchException", "(Ljava/lang/invoke/MethodHandle;Ljava/lang/Class;Ljava/lang/invoke/MethodHandle;)Ljava/lang/invoke/MethodHandle;", "jc_mh_catch_exception", "i64", "i64", "i64")
	mhStatic("throwException", "(Ljava/lang/Class;Ljava/lang/Class;)Ljava/lang/invoke/MethodHandle;", "jc_mh_throw_exception", "i64", "i64")
	mhStatic("tableSwitch", "(Ljava/lang/invoke/MethodHandle;[Ljava/lang/invoke/MethodHandle;)Ljava/lang/invoke/MethodHandle;", "jc_mh_table_switch", "i64", "i64")
	mhStatic("loop", "([[Ljava/lang/invoke/MethodHandle;)Ljava/lang/invoke/MethodHandle;", "jc_mh_loop", "i64")
	mhStatic("whileLoop", "(Ljava/lang/invoke/MethodHandle;Ljava/lang/invoke/MethodHandle;Ljava/lang/invoke/MethodHandle;)Ljava/lang/invoke/MethodHandle;", "jc_mh_while_loop", "i64", "i64", "i64")
	mhStatic("doWhileLoop", "(Ljava/lang/invoke/MethodHandle;Ljava/lang/invoke/MethodHandle;Ljava/lang/invoke/MethodHandle;)Ljava/lang/invoke/MethodHandle;", "jc_mh_do_while_loop", "i64", "i64", "i64")
	mhStatic("countedLoop", "(Ljava/lang/invoke/MethodHandle;Ljava/lang/invoke/MethodHandle;Ljava/lang/invoke/MethodHandle;)Ljava/lang/invoke/MethodHandle;", "jc_mh_counted_loop3", "i64", "i64", "i64")
	mhStatic("countedLoop", "(Ljava/lang/invoke/MethodHandle;Ljava/lang/invoke/MethodHandle;Ljava/lang/invoke/MethodHandle;Ljava/lang/invoke/MethodHandle;)Ljava/lang/invoke/MethodHandle;", "jc_mh_counted_loop4", "i64", "i64", "i64", "i64")
	mhStatic("iteratedLoop", "(Ljava/lang/invoke/MethodHandle;Ljava/lang/invoke/MethodHandle;Ljava/lang/invoke/MethodHandle;)Ljava/lang/invoke/MethodHandle;", "jc_mh_iterated_loop", "i64", "i64", "i64")
	mhStatic("tryFinally", "(Ljava/lang/invoke/MethodHandle;Ljava/lang/invoke/MethodHandle;)Ljava/lang/invoke/MethodHandle;", "jc_mh_try_finally", "i64", "i64")
	mhStatic("reflectAs", "(Ljava/lang/Class;Ljava/lang/invoke/MethodHandle;)Ljava/lang/reflect/Member;", "jc_mh_reflect_as", "i64", "i64")
	add("java/lang/invoke/MethodHandles", "varHandleInvoker", "(Ljava/lang/invoke/VarHandle$AccessMode;Ljava/lang/invoke/MethodType;)Ljava/lang/invoke/MethodHandle;",
		&Intrinsic{Sym: "jc_mh_varhandle_invoker", Ret: "i64", Params: []string{"i64", "i64", "i32"}, Extra: []string{"i32 0"}, Requires: mhRuntimeClasses})
	add("java/lang/invoke/MethodHandles", "varHandleExactInvoker", "(Ljava/lang/invoke/VarHandle$AccessMode;Ljava/lang/invoke/MethodType;)Ljava/lang/invoke/MethodHandle;",
		&Intrinsic{Sym: "jc_mh_varhandle_invoker", Ret: "i64", Params: []string{"i64", "i64", "i32"}, Extra: []string{"i32 1"}, Requires: mhRuntimeClasses})

	// MethodHandle adapters and inspection.
	mhHandle := func(name, desc, sym string, params ...string) {
		add("java/lang/invoke/MethodHandle", name, desc, &Intrinsic{Sym: sym, Ret: "i64",
			Params: append([]string{"i64"}, params...), Instance: true, Requires: mhRuntimeClasses})
	}
	add("java/lang/invoke/MethodHandle", "type", "()Ljava/lang/invoke/MethodType;",
		&Intrinsic{Sym: "jc_mh_type", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: mhRuntimeClasses})
	add("java/lang/invoke/MethodHandle", "invokeWithArguments", "([Ljava/lang/Object;)Ljava/lang/Object;",
		&Intrinsic{Sym: "jc_mh_invoke_array", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: mhRuntimeClasses})
	add("java/lang/invoke/MethodHandle", "invokeWithArguments", "(Ljava/util/List;)Ljava/lang/Object;",
		&Intrinsic{Sym: "jc_mh_invoke_list", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: mhRuntimeClasses})
	mhHandle("asType", "(Ljava/lang/invoke/MethodType;)Ljava/lang/invoke/MethodHandle;", "jc_mh_as_type", "i64")
	mhHandle("asSpreader", "(Ljava/lang/Class;I)Ljava/lang/invoke/MethodHandle;", "jc_mh_as_spreader", "i64", "i32")
	mhHandle("asSpreader", "(ILjava/lang/Class;I)Ljava/lang/invoke/MethodHandle;", "jc_mh_as_spreader_pos", "i32", "i64", "i32")
	mhHandle("asCollector", "(Ljava/lang/Class;I)Ljava/lang/invoke/MethodHandle;", "jc_mh_as_collector", "i64", "i32")
	mhHandle("asCollector", "(ILjava/lang/Class;I)Ljava/lang/invoke/MethodHandle;", "jc_mh_as_collector_pos", "i32", "i64", "i32")
	mhHandle("asVarargsCollector", "(Ljava/lang/Class;)Ljava/lang/invoke/MethodHandle;", "jc_mh_as_varargs_collector", "i64")
	add("java/lang/invoke/MethodHandle", "isVarargsCollector", "()Z",
		&Intrinsic{Sym: "jc_mh_is_varargs_collector", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: mhRuntimeClasses})
	add("java/lang/invoke/MethodHandle", "asFixedArity", "()Ljava/lang/invoke/MethodHandle;",
		&Intrinsic{Sym: "jc_mh_as_fixed_arity", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: mhRuntimeClasses})
	mhHandle("bindTo", "(Ljava/lang/Object;)Ljava/lang/invoke/MethodHandle;", "jc_mh_bind_to", "i64")
	add("java/lang/invoke/MethodHandle", "toString", "()Ljava/lang/String;",
		&Intrinsic{Sym: "jc_mh_toString", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: mhRuntimeClasses})

	// MethodHandleInfo inspection.
	mhInfo := func(name, desc, sym, ret string, params ...string) {
		add("java/lang/invoke/MethodHandleInfo", name, desc, &Intrinsic{Sym: sym, Ret: ret,
			Params: append([]string{"i64"}, params...), Instance: true, Requires: mhRuntimeClasses})
	}
	mhInfo("getReferenceKind", "()I", "jc_mh_info_reference_kind", "i32")
	mhInfo("getDeclaringClass", "()Ljava/lang/Class;", "jc_mh_info_declaring_class", "i64")
	mhInfo("getName", "()Ljava/lang/String;", "jc_mh_info_name", "i64")
	mhInfo("getMethodType", "()Ljava/lang/invoke/MethodType;", "jc_mh_info_method_type", "i64")
	mhInfo("getModifiers", "()I", "jc_mh_info_modifiers", "i32")
	mhInfo("reflectAs", "(Ljava/lang/Class;Ljava/lang/invoke/MethodHandles$Lookup;)Ljava/lang/reflect/Member;", "jc_mh_info_reflect_as", "i64", "i64", "i64")
	mhInfo("toString", "()Ljava/lang/String;", "jc_mh_info_to_string", "i64")
	mhInfo("isVarArgs", "()Z", "jc_mh_info_is_var_args", "i32")
	add("java/lang/invoke/MethodHandleInfo", "referenceKindToString", "(I)Ljava/lang/String;",
		&Intrinsic{Sym: "jc_mh_reference_kind_to_string", Ret: "i64", Params: []string{"i32"}, Requires: mhRuntimeClasses})
	add("java/lang/invoke/MethodHandleInfo", "toString", "(ILjava/lang/Class;Ljava/lang/String;Ljava/lang/invoke/MethodType;)Ljava/lang/String;",
		&Intrinsic{Sym: "jc_mh_info_to_string_parts", Ret: "i64", Params: []string{"i32", "i64", "i64", "i64"}, Requires: mhRuntimeClasses})

	// MethodType.
	mhMTStatic := func(name, desc, sym string, params ...string) {
		add("java/lang/invoke/MethodType", name, desc, &Intrinsic{Sym: sym, Ret: "i64",
			Params: params, Requires: mhRuntimeClasses})
	}
	mhMTStatic("methodType", "(Ljava/lang/Class;)Ljava/lang/invoke/MethodType;", "jc_mt_of1", "i64")
	mhMTStatic("methodType", "(Ljava/lang/Class;Ljava/lang/Class;)Ljava/lang/invoke/MethodType;", "jc_mt_of2", "i64", "i64")
	mhMTStatic("methodType", "(Ljava/lang/Class;Ljava/lang/Class;[Ljava/lang/Class;)Ljava/lang/invoke/MethodType;", "jc_mt_of2_var", "i64", "i64", "i64")
	mhMTStatic("methodType", "(Ljava/lang/Class;[Ljava/lang/Class;)Ljava/lang/invoke/MethodType;", "jc_mt_of_array", "i64", "i64")
	mhMTStatic("methodType", "(Ljava/lang/Class;Ljava/util/List;)Ljava/lang/invoke/MethodType;", "jc_mt_of_list", "i64", "i64")
	mhMTStatic("methodType", "(Ljava/lang/Class;Ljava/lang/invoke/MethodType;)Ljava/lang/invoke/MethodType;", "jc_mt_of_mt", "i64", "i64")
	mhMTStatic("genericMethodType", "(I)Ljava/lang/invoke/MethodType;", "jc_mt_generic_n", "i32")
	mhMTStatic("genericMethodType", "(IZ)Ljava/lang/invoke/MethodType;", "jc_mt_generic_n_last", "i32", "i32")
	mhMTStatic("fromMethodDescriptorString", "(Ljava/lang/String;Ljava/lang/ClassLoader;)Ljava/lang/invoke/MethodType;", "jc_mt_from_desc", "i64", "i64")
	mhMT := func(name, desc, sym string, params ...string) {
		add("java/lang/invoke/MethodType", name, desc, &Intrinsic{Sym: sym, Ret: "i64",
			Params: append([]string{"i64"}, params...), Instance: true, Requires: mhRuntimeClasses})
	}
	mhMT("toMethodDescriptorString", "()Ljava/lang/String;", "jc_mt_to_desc")
	mhMT("descriptorString", "()Ljava/lang/String;", "jc_mt_descriptor")
	mhMT("parameterCount", "()I", "jc_mt_param_count")
	mhMT("parameterType", "(I)Ljava/lang/Class;", "jc_mt_param_type", "i32")
	mhMT("parameterArray", "()[Ljava/lang/Class;", "jc_mt_param_array")
	mhMT("parameterList", "()Ljava/util/List;", "jc_mt_param_list")
	mhMT("returnType", "()Ljava/lang/Class;", "jc_mt_return_type")
	mhMT("lastParameterType", "()Ljava/lang/Class;", "jc_mt_last_param_type")
	mhMT("hasPrimitives", "()Z", "jc_mt_has_primitives")
	mhMT("hasWrappers", "()Z", "jc_mt_has_wrappers")
	mhMT("changeReturnType", "(Ljava/lang/Class;)Ljava/lang/invoke/MethodType;", "jc_mt_change_return", "i64")
	mhMT("changeParameterType", "(ILjava/lang/Class;)Ljava/lang/invoke/MethodType;", "jc_mt_change_param", "i32", "i64")
	mhMT("insertParameterTypes", "(I[Ljava/lang/Class;)Ljava/lang/invoke/MethodType;", "jc_mt_insert_params", "i32", "i64")
	mhMT("insertParameterTypes", "(ILjava/util/List;)Ljava/lang/invoke/MethodType;", "jc_mt_insert_params_list", "i32", "i64")
	mhMT("appendParameterTypes", "([Ljava/lang/Class;)Ljava/lang/invoke/MethodType;", "jc_mt_append_params", "i64")
	mhMT("appendParameterTypes", "(Ljava/util/List;)Ljava/lang/invoke/MethodType;", "jc_mt_append_params_list", "i64")
	mhMT("dropParameterTypes", "(II)Ljava/lang/invoke/MethodType;", "jc_mt_drop_params", "i32", "i32")
	mhMT("generic", "()Ljava/lang/invoke/MethodType;", "jc_mt_generic")
	mhMT("wrap", "()Ljava/lang/invoke/MethodType;", "jc_mt_wrap")
	mhMT("unwrap", "()Ljava/lang/invoke/MethodType;", "jc_mt_unwrap")
	mhMT("erase", "()Ljava/lang/invoke/MethodType;", "jc_mt_erase")
	mhMT("equals", "(Ljava/lang/Object;)Z", "jc_mt_equals", "i64")
	mhMT("hashCode", "()I", "jc_mt_hashCode")
	mhMT("toString", "()Ljava/lang/String;", "jc_mt_toString")

	// LambdaMetafactory explicit invokestatic call sites.
	add("java/lang/invoke/LambdaMetafactory", "metafactory",
		"(Ljava/lang/invoke/MethodHandles$Lookup;Ljava/lang/String;Ljava/lang/invoke/MethodType;Ljava/lang/invoke/MethodType;Ljava/lang/invoke/MethodHandle;Ljava/lang/invoke/MethodType;)Ljava/lang/invoke/CallSite;",
		&Intrinsic{Sym: "jc_lambda_metafactory", Ret: "i64",
			Params:   []string{"i64", "i64", "i64", "i64", "i64", "i64"},
			Requires: append([]string{"java/lang/invoke/LambdaMetafactory"}, mhRuntimeClasses...)})

	// CallSite and its concrete subclasses.
	mhCS := func(owner, name, desc, sym string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: "i64",
			Params: append([]string{"i64"}, params...), Instance: true, Requires: mhRuntimeClasses})
	}
	mhCS("java/lang/invoke/CallSite", "type", "()Ljava/lang/invoke/MethodType;", "jc_callsite_type")
	mhCS("java/lang/invoke/CallSite", "getTarget", "()Ljava/lang/invoke/MethodHandle;", "jc_callsite_get_target")
	mhCS("java/lang/invoke/CallSite", "setTarget", "(Ljava/lang/invoke/MethodHandle;)V", "jc_callsite_set_target", "i64")
	mhCS("java/lang/invoke/CallSite", "dynamicInvoker", "()Ljava/lang/invoke/MethodHandle;", "jc_callsite_dynamic_invoker")
	mhCS("java/lang/invoke/ConstantCallSite", "<init>", "(Ljava/lang/invoke/MethodHandle;)V", "jc_callsite_init_const", "i64")
	mhCS("java/lang/invoke/ConstantCallSite", "<init>", "(Ljava/lang/invoke/MethodType;Ljava/lang/invoke/MethodHandle;)V", "jc_callsite_init_const_type", "i64", "i64")
	mhCS("java/lang/invoke/MutableCallSite", "<init>", "(Ljava/lang/invoke/MethodType;)V", "jc_callsite_init_mutable_type", "i64")
	mhCS("java/lang/invoke/MutableCallSite", "<init>", "(Ljava/lang/invoke/MethodHandle;)V", "jc_callsite_init_mutable_target", "i64")
	mhCS("java/lang/invoke/VolatileCallSite", "<init>", "(Ljava/lang/invoke/MethodType;)V", "jc_callsite_init_volatile_type", "i64")
	mhCS("java/lang/invoke/VolatileCallSite", "<init>", "(Ljava/lang/invoke/MethodHandle;)V", "jc_callsite_init_volatile_target", "i64")
	add("java/lang/invoke/MutableCallSite", "syncAll", "([Ljava/lang/invoke/MethodHandle;)V",
		&Intrinsic{Sym: "jc_callsite_sync_all", Ret: "void", Params: []string{"i64"}, Requires: mhRuntimeClasses})

	add("java/util/concurrent/locks/ReentrantLock", "<init>", "()V", &Intrinsic{Sym: "jc_lock_init", Ret: "void", Params: []string{"i64"}, Instance: true, Requires: conc2Req})
	add("java/util/concurrent/locks/ReentrantLock", "<init>", "(Z)V", &Intrinsic{Sym: "jc_lock_init", Ret: "void", Params: []string{"i64", "i32"}, Instance: true, Requires: conc2Req})
	add("java/util/concurrent/locks/ReentrantLock", "lock", "()V", &Intrinsic{Sym: "jc_lock_lock", Ret: "void", Params: []string{"i64"}, Instance: true, Requires: conc2Req})
	add("java/util/concurrent/locks/ReentrantLock", "lockInterruptibly", "()V", &Intrinsic{Sym: "jc_lock_lock", Ret: "void", Params: []string{"i64"}, Instance: true, Requires: conc2Req})
	add("java/util/concurrent/locks/ReentrantLock", "unlock", "()V", &Intrinsic{Sym: "jc_lock_unlock", Ret: "void", Params: []string{"i64"}, Instance: true, Requires: conc2Req})
	add("java/util/concurrent/locks/ReentrantLock", "tryLock", "()Z", &Intrinsic{Sym: "jc_lock_tryLock", Ret: "i32", Params: []string{"i64"}, Instance: true, Requires: conc2Req})
	add("java/util/concurrent/locks/ReentrantLock", "isHeldByCurrentThread", "()Z", &Intrinsic{Sym: "jc_lock_isHeldByCurrent", Ret: "i32", Params: []string{"i64"}, Instance: true, Requires: conc2Req})
	add("java/lang/ThreadLocal", "<init>", "()V", &Intrinsic{Sym: "jc_tls_init", Ret: "void", Params: []string{"i64"}, Instance: true, Requires: conc2Req})
	add("java/lang/ThreadLocal", "withInitial", "(Ljava/util/function/Supplier;)Ljava/lang/ThreadLocal;", &Intrinsic{Sym: "jc_tls_with", Ret: "i64", Params: []string{"i64"}, Requires: conc2Req})
	add("java/lang/ThreadLocal", "get", "()Ljava/lang/Object;", &Intrinsic{Sym: "jc_tls_get", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: conc2Req})
	add("java/lang/ThreadLocal", "set", "(Ljava/lang/Object;)V", &Intrinsic{Sym: "jc_tls_set", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Requires: conc2Req})
	add("java/lang/ThreadLocal", "remove", "()V", &Intrinsic{Sym: "jc_tls_remove", Ret: "void", Params: []string{"i64"}, Instance: true, Requires: conc2Req})
	add("java/util/concurrent/TimeUnit", "toMillis", "(J)J", &Intrinsic{Sym: "jc_timeunit_toMillis", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: conc2Req})
	atom("java/util/concurrent/Future", "get", "(JLjava/util/concurrent/TimeUnit;)Ljava/lang/Object;", "jc_future_get_unit", "i64", "i64", "i64")
	atom("java/util/concurrent/FutureTask", "get", "(JLjava/util/concurrent/TimeUnit;)Ljava/lang/Object;", "jc_future_get_unit", "i64", "i64", "i64")
	atom("java/util/concurrent/CountDownLatch", "await", "(JLjava/util/concurrent/TimeUnit;)Z", "jc_latch_await_unit", "i32", "i64", "i64")
	chm := func(name, desc, sym, ret string, params ...string) {
		add("java/util/concurrent/ConcurrentHashMap", name, desc, &Intrinsic{Sym: sym, Ret: ret,
			Params: append([]string{"i64"}, params...), Instance: true, Requires: conc2Req})
	}
	add("java/util/concurrent/ConcurrentHashMap", "<init>", "()V", &Intrinsic{Sym: "jc_map_init", Ret: "void", Params: []string{"i64"}, Instance: true, Requires: conc2Req})
	add("java/util/concurrent/ConcurrentHashMap", "<init>", "(I)V", &Intrinsic{Sym: "jc_map_init_cap", Ret: "void", Params: []string{"i64", "i32"}, Instance: true, Requires: conc2Req})
	add("java/util/concurrent/ConcurrentHashMap", "newKeySet", "()Ljava/util/concurrent/ConcurrentHashMap$KeySetView;", &Intrinsic{Sym: "jc_chm_newKeySet", Ret: "i64", Requires: append(append([]string{}, conc2Req...), "java/util/concurrent/ConcurrentHashMap$KeySetView", "java/util/Set")})
	chm("put", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;", "jc_chm_put", "i64", "i64", "i64")
	chm("get", "(Ljava/lang/Object;)Ljava/lang/Object;", "jc_chm_get", "i64", "i64")
	chm("putIfAbsent", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;", "jc_chm_putIfAbsent", "i64", "i64", "i64")
	chm("remove", "(Ljava/lang/Object;)Ljava/lang/Object;", "jc_chm_remove", "i64", "i64")
	chm("containsKey", "(Ljava/lang/Object;)Z", "jc_chm_contains", "i32", "i64")
	chm("size", "()I", "jc_chm_size", "i32")
	chm("isEmpty", "()Z", "jc_chm_isEmpty", "i32")
	chm("clear", "()V", "jc_chm_clear", "void")
	chm("keySet", "()Ljava/util/Set;", "jc_chm_keySet", "i64")
	chm("entrySet", "()Ljava/util/Set;", "jc_chm_entrySet", "i64")
	chm("values", "()Ljava/util/Collection;", "jc_chm_values", "i64")
	chm("toString", "()Ljava/lang/String;", "jc_map_to_string", "i64")
	chm("forEach", "(Ljava/util/function/BiConsumer;)V", "jc_map_forEach", "void", "i64")
	chm("replaceAll", "(Ljava/util/function/BiFunction;)V", "jc_map_replaceAll", "void", "i64")
	chm("search", "(Ljava/util/function/BiFunction;)Ljava/lang/Object;", "jc_map_search", "i64", "i64")
	add("java/util/concurrent/ConcurrentHashMap", "search", "(JLjava/util/function/BiFunction;)Ljava/lang/Object;",
		&Intrinsic{Sym: "jc_map_search_threshold", Ret: "i64", Params: []string{"i64", "i64", "i64"}, Instance: true, Requires: []string{"java/util/function/BiFunction"}})
	chm("putAll", "(Ljava/util/Map;)V", "jc_map_put_all", "void", "i64")
	chm("containsValue", "(Ljava/lang/Object;)Z", "jc_map_contains_value", "i32", "i64")
	chm("equals", "(Ljava/lang/Object;)Z", "jc_map_equals", "i32", "i64")
	chm("hashCode", "()I", "jc_map_hashCode", "i32")
	chm("getOrDefault", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;", "jc_chm_getOrDefault", "i64", "i64", "i64")
	chm("replace", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;", "jc_chm_replace_kv", "i64", "i64", "i64")
	chm("replace", "(Ljava/lang/Object;Ljava/lang/Object;Ljava/lang/Object;)Z", "jc_chm_replace_kvv", "i32", "i64", "i64", "i64")
	chm("remove", "(Ljava/lang/Object;Ljava/lang/Object;)Z", "jc_chm_remove_kv", "i32", "i64", "i64")
	chm("computeIfAbsent", "(Ljava/lang/Object;Ljava/util/function/Function;)Ljava/lang/Object;", "jc_chm_computeIfAbsent", "i64", "i64", "i64")
	chm("computeIfPresent", "(Ljava/lang/Object;Ljava/util/function/BiFunction;)Ljava/lang/Object;", "jc_chm_computeIfPresent", "i64", "i64", "i64")
	chm("compute", "(Ljava/lang/Object;Ljava/util/function/BiFunction;)Ljava/lang/Object;", "jc_chm_compute", "i64", "i64", "i64")
	chm("merge", "(Ljava/lang/Object;Ljava/lang/Object;Ljava/util/function/BiFunction;)Ljava/lang/Object;", "jc_chm_merge", "i64", "i64", "i64", "i64")
	// ConcurrentHashMap bulk operations.
	chmBulkReq := append(append([]string{}, conc2Req...),
		"java/util/function/Function", "java/util/function/BiFunction",
		"java/util/function/BiConsumer", "java/util/function/Consumer",
		"java/util/function/ToIntFunction", "java/util/function/ToIntBiFunction",
		"java/util/function/ToLongFunction", "java/util/function/ToLongBiFunction",
		"java/util/function/ToDoubleFunction", "java/util/function/ToDoubleBiFunction",
		"java/util/function/IntBinaryOperator", "java/util/function/LongBinaryOperator",
		"java/util/function/DoubleBinaryOperator", "java/util/Map$Entry")
	chmb := func(name, desc, sym, ret string, params ...string) {
		add("java/util/concurrent/ConcurrentHashMap", name, desc, &Intrinsic{Sym: sym, Ret: ret,
			Params: append([]string{"i64"}, params...), Instance: true, Requires: chmBulkReq})
	}
	chmb("forEach", "(JLjava/util/function/BiConsumer;)V", "jc_chm_forEach", "void", "i64", "i64")
	chmb("forEach", "(JLjava/util/function/BiFunction;Ljava/util/function/Consumer;)V", "jc_chm_forEachTransform", "void", "i64", "i64", "i64")
	chmb("forEachKey", "(JLjava/util/function/Consumer;)V", "jc_chm_forEachKey", "void", "i64", "i64")
	chmb("forEachKey", "(JLjava/util/function/Function;Ljava/util/function/Consumer;)V", "jc_chm_forEachKeyTransform", "void", "i64", "i64", "i64")
	chmb("forEachValue", "(JLjava/util/function/Consumer;)V", "jc_chm_forEachValue", "void", "i64", "i64")
	chmb("forEachValue", "(JLjava/util/function/Function;Ljava/util/function/Consumer;)V", "jc_chm_forEachValueTransform", "void", "i64", "i64", "i64")
	chmb("forEachEntry", "(JLjava/util/function/Consumer;)V", "jc_chm_forEachEntry", "void", "i64", "i64")
	chmb("forEachEntry", "(JLjava/util/function/Function;Ljava/util/function/Consumer;)V", "jc_chm_forEachEntryTransform", "void", "i64", "i64", "i64")
	chmb("search", "(JLjava/util/function/BiFunction;)Ljava/lang/Object;", "jc_chm_search", "i64", "i64", "i64")
	chmb("searchKeys", "(JLjava/util/function/Function;)Ljava/lang/Object;", "jc_chm_searchKeys", "i64", "i64", "i64")
	chmb("searchValues", "(JLjava/util/function/Function;)Ljava/lang/Object;", "jc_chm_searchValues", "i64", "i64", "i64")
	chmb("searchEntries", "(JLjava/util/function/Function;)Ljava/lang/Object;", "jc_chm_searchEntries", "i64", "i64", "i64")
	chmb("reduce", "(JLjava/util/function/BiFunction;Ljava/util/function/BiFunction;)Ljava/lang/Object;", "jc_chm_reduce", "i64", "i64", "i64", "i64")
	chmb("reduceKeys", "(JLjava/util/function/Function;Ljava/util/function/BiFunction;)Ljava/lang/Object;", "jc_chm_reduceKeys", "i64", "i64", "i64", "i64")
	chmb("reduceKeys", "(JLjava/util/function/BiFunction;)Ljava/lang/Object;", "jc_chm_reduceKeysDirect", "i64", "i64", "i64")
	chmb("reduceValues", "(JLjava/util/function/Function;Ljava/util/function/BiFunction;)Ljava/lang/Object;", "jc_chm_reduceValues", "i64", "i64", "i64", "i64")
	chmb("reduceValues", "(JLjava/util/function/BiFunction;)Ljava/lang/Object;", "jc_chm_reduceValuesDirect", "i64", "i64", "i64")
	chmb("reduceEntries", "(JLjava/util/function/Function;Ljava/util/function/BiFunction;)Ljava/lang/Object;", "jc_chm_reduceEntries", "i64", "i64", "i64", "i64")
	chmb("reduceEntries", "(JLjava/util/function/BiFunction;)Ljava/util/Map$Entry;", "jc_chm_reduceEntriesDirect", "i64", "i64", "i64")
	chmb("reduceToInt", "(JLjava/util/function/ToIntBiFunction;ILjava/util/function/IntBinaryOperator;)I", "jc_chm_reduceToIntPairs", "i32", "i64", "i64", "i32", "i64")
	chmb("reduceKeysToInt", "(JLjava/util/function/ToIntFunction;ILjava/util/function/IntBinaryOperator;)I", "jc_chm_reduceToIntKeys", "i32", "i64", "i64", "i32", "i64")
	chmb("reduceValuesToInt", "(JLjava/util/function/ToIntFunction;ILjava/util/function/IntBinaryOperator;)I", "jc_chm_reduceToIntValues", "i32", "i64", "i64", "i32", "i64")
	chmb("reduceEntriesToInt", "(JLjava/util/function/ToIntFunction;ILjava/util/function/IntBinaryOperator;)I", "jc_chm_reduceToIntEntries", "i32", "i64", "i64", "i32", "i64")
	chmb("reduceToLong", "(JLjava/util/function/ToLongBiFunction;JLjava/util/function/LongBinaryOperator;)J", "jc_chm_reduceToLongPairs", "i64", "i64", "i64", "i64", "i64")
	chmb("reduceKeysToLong", "(JLjava/util/function/ToLongFunction;JLjava/util/function/LongBinaryOperator;)J", "jc_chm_reduceToLongKeys", "i64", "i64", "i64", "i64", "i64")
	chmb("reduceValuesToLong", "(JLjava/util/function/ToLongFunction;JLjava/util/function/LongBinaryOperator;)J", "jc_chm_reduceToLongValues", "i64", "i64", "i64", "i64", "i64")
	chmb("reduceEntriesToLong", "(JLjava/util/function/ToLongFunction;JLjava/util/function/LongBinaryOperator;)J", "jc_chm_reduceToLongEntries", "i64", "i64", "i64", "i64", "i64")
	chmb("reduceToDouble", "(JLjava/util/function/ToDoubleBiFunction;DLjava/util/function/DoubleBinaryOperator;)D", "jc_chm_reduceToDoublePairs", "i64", "i64", "i64", "i64", "i64")
	chmb("reduceKeysToDouble", "(JLjava/util/function/ToDoubleFunction;DLjava/util/function/DoubleBinaryOperator;)D", "jc_chm_reduceToDoubleKeys", "i64", "i64", "i64", "i64", "i64")
	chmb("reduceValuesToDouble", "(JLjava/util/function/ToDoubleFunction;DLjava/util/function/DoubleBinaryOperator;)D", "jc_chm_reduceToDoubleValues", "i64", "i64", "i64", "i64", "i64")
	chmb("reduceEntriesToDouble", "(JLjava/util/function/ToDoubleFunction;DLjava/util/function/DoubleBinaryOperator;)D", "jc_chm_reduceToDoubleEntries", "i64", "i64", "i64", "i64", "i64")

	// ForkJoinPool / ForkJoinTask.
	fjReq := []string{"java/util/concurrent/ForkJoinPool", "java/util/concurrent/ForkJoinTask",
		"java/util/concurrent/RecursiveTask", "java/util/concurrent/RecursiveAction",
		"java/util/concurrent/CancellationException", "java/util/concurrent/TimeUnit",
		"java/util/concurrent/Future", "java/util/List"}
	fj := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret,
			Params: append([]string{"i64"}, params...), Instance: true, Requires: fjReq})
	}
	add("java/util/concurrent/ForkJoinTask", "<init>", "()V", &Intrinsic{Sym: "jc_noop", Ret: "void", Params: []string{"i64"}, Instance: true, Requires: fjReq})
	add("java/util/concurrent/RecursiveTask", "<init>", "()V", &Intrinsic{Sym: "jc_noop", Ret: "void", Params: []string{"i64"}, Instance: true, Requires: fjReq})
	add("java/util/concurrent/RecursiveAction", "<init>", "()V", &Intrinsic{Sym: "jc_noop", Ret: "void", Params: []string{"i64"}, Instance: true, Requires: fjReq})
	for _, owner := range []string{"java/util/concurrent/ForkJoinTask", "java/util/concurrent/RecursiveTask", "java/util/concurrent/RecursiveAction"} {
		fj(owner, "fork", "()Ljava/util/concurrent/ForkJoinTask;", "jc_fj_fork", "i64")
		fj(owner, "join", "()Ljava/lang/Object;", "jc_fj_join", "i64")
		fj(owner, "invoke", "()Ljava/lang/Object;", "jc_fj_invoke", "i64")
		fj(owner, "quietlyJoin", "()V", "jc_fj_quietlyJoin", "void")
		fj(owner, "get", "()Ljava/lang/Object;", "jc_future_get", "i64")
		fj(owner, "get", "(JLjava/util/concurrent/TimeUnit;)Ljava/lang/Object;", "jc_future_get_unit", "i64", "i64", "i64")
		fj(owner, "isDone", "()Z", "jc_future_isDone", "i32")
		fj(owner, "isCancelled", "()Z", "jc_future_isCancelled", "i32")
		fj(owner, "cancel", "(Z)Z", "jc_future_cancel", "i32", "i32")
		fj(owner, "isCompletedNormally", "()Z", "jc_fj_isCompletedNormally", "i32")
		fj(owner, "isCompletedAbnormally", "()Z", "jc_fj_isCompletedAbnormally", "i32")
		fj(owner, "getException", "()Ljava/lang/Throwable;", "jc_fj_getException", "i64")
		fj(owner, "complete", "(Ljava/lang/Object;)V", "jc_fj_complete", "void", "i64")
		fj(owner, "quietlyComplete", "()V", "jc_fj_quietlyComplete", "void")
	}
	add("java/util/concurrent/ForkJoinTask", "invokeAll", "([Ljava/util/concurrent/ForkJoinTask;)V",
		&Intrinsic{Sym: "jc_fj_invokeAll_arr", Ret: "void", Params: []string{"i64"}, Requires: append(append([]string{}, fjReq...), "[Ljava/util/concurrent/ForkJoinTask;")})
	add("java/util/concurrent/ForkJoinTask", "invokeAll", "(Ljava/util/concurrent/ForkJoinTask;Ljava/util/concurrent/ForkJoinTask;)V",
		&Intrinsic{Sym: "jc_fj_invokeAll_2", Ret: "void", Params: []string{"i64", "i64"}, Requires: fjReq})
	add("java/util/concurrent/ForkJoinPool", "commonPool", "()Ljava/util/concurrent/ForkJoinPool;",
		&Intrinsic{Sym: "jc_fj_commonPool", Ret: "i64", Requires: fjReq})
	add("java/util/concurrent/ForkJoinPool", "<init>", "()V", &Intrinsic{Sym: "jc_fj_pool_init", Ret: "void", Params: []string{"i64", "i32"}, Extra: []string{"i32 0"}, Instance: true, Requires: fjReq})
	add("java/util/concurrent/ForkJoinPool", "<init>", "(I)V", &Intrinsic{Sym: "jc_fj_pool_init", Ret: "void", Params: []string{"i64", "i32"}, Instance: true, Requires: fjReq})
	add("java/util/concurrent/ForkJoinPool", "<init>", "(ILjava/util/concurrent/ForkJoinPool$ForkJoinWorkerThreadFactory;Ljava/lang/Thread$UncaughtExceptionHandler;Z)V",
		&Intrinsic{Sym: "jc_fj_pool_init_full", Ret: "void", Params: []string{"i64", "i32", "i64", "i64", "i32"}, Instance: true, Requires: fjReq})
	add("java/util/concurrent/ForkJoinPool", "<init>", "(ILjava/util/concurrent/ForkJoinPool$ForkJoinWorkerThreadFactory;Ljava/lang/Thread$UncaughtExceptionHandler;ZILjava/util/function/Predicate;IJLjava/util/concurrent/TimeUnit;)V",
		&Intrinsic{Sym: "jc_fj_pool_init_full9", Ret: "void", Params: []string{"i64", "i32", "i64", "i64", "i32", "i32", "i64", "i32", "i64", "i64"}, Instance: true, Requires: append(append([]string{}, fjReq...), "java/util/function/Predicate")})
	fj("java/util/concurrent/ForkJoinPool", "invoke", "(Ljava/util/concurrent/ForkJoinTask;)Ljava/lang/Object;", "jc_fj_pool_invoke", "i64", "i64")
	fj("java/util/concurrent/ForkJoinPool", "submit", "(Ljava/util/concurrent/ForkJoinTask;)Ljava/util/concurrent/ForkJoinTask;", "jc_fj_pool_submit", "i64", "i64")
	fj("java/util/concurrent/ForkJoinPool", "submit", "(Ljava/util/concurrent/Callable;)Ljava/util/concurrent/ForkJoinTask;", "jc_fj_pool_submit_callable", "i64", "i64")
	fj("java/util/concurrent/ForkJoinPool", "submit", "(Ljava/lang/Runnable;)Ljava/util/concurrent/ForkJoinTask;", "jc_fj_pool_submit_runnable", "i64", "i64")
	fj("java/util/concurrent/ForkJoinPool", "submit", "(Ljava/lang/Runnable;Ljava/lang/Object;)Ljava/util/concurrent/ForkJoinTask;", "jc_fj_pool_submit_runnable_result", "i64", "i64", "i64")
	fj("java/util/concurrent/ForkJoinPool", "execute", "(Ljava/lang/Runnable;)V", "jc_exec_execute", "void", "i64")
	fj("java/util/concurrent/ForkJoinPool", "execute", "(Ljava/util/concurrent/ForkJoinTask;)V", "jc_fj_pool_execute", "void", "i64")
	fj("java/util/concurrent/ForkJoinPool", "getParallelism", "()I", "jc_fj_pool_parallelism", "i32")
	fj("java/util/concurrent/ForkJoinPool", "getPoolSize", "()I", "jc_fj_pool_size", "i32")
	fj("java/util/concurrent/ForkJoinPool", "getActiveThreadCount", "()I", "jc_fj_pool_active", "i32")
	fj("java/util/concurrent/ForkJoinPool", "getRunningThreadCount", "()I", "jc_fj_pool_active", "i32")
	fj("java/util/concurrent/ForkJoinPool", "getQueuedTaskCount", "()J", "jc_fj_pool_queued", "i64")
	fj("java/util/concurrent/ForkJoinPool", "getStealCount", "()J", "jc_fj_pool_steal", "i64")
	fj("java/util/concurrent/ForkJoinPool", "isQuiescent", "()Z", "jc_fj_pool_quiescent", "i32")
	fj("java/util/concurrent/ForkJoinPool", "awaitQuiescence", "(JLjava/util/concurrent/TimeUnit;)Z", "jc_fj_pool_awaitQuiescence", "i32", "i64", "i64")
	fj("java/util/concurrent/ForkJoinPool", "awaitTermination", "(JLjava/util/concurrent/TimeUnit;)Z", "jc_exec_awaitTermination", "i32", "i64", "i64")
	fj("java/util/concurrent/ForkJoinPool", "shutdown", "()V", "jc_exec_shutdown", "void")
	fj("java/util/concurrent/ForkJoinPool", "shutdownNow", "()Ljava/util/List;", "jc_exec_shutdown_now_list", "i64")
	fj("java/util/concurrent/ForkJoinPool", "isShutdown", "()Z", "jc_exec_isShutdown", "i32")
	fj("java/util/concurrent/ForkJoinPool", "isTerminated", "()Z", "jc_exec_isTerminated", "i32")
	fj("java/util/concurrent/ForkJoinPool", "close", "()V", "jc_exec_shutdown", "void")
	fj("java/util/concurrent/ForkJoinPool", "toString", "()Ljava/lang/String;", "jc_fj_pool_toString", "i64")

	// java.net datagrams.
	udpReq := []string{"java/net/DatagramSocket", "java/net/DatagramPacket", "java/net/InetAddress",
		"java/net/Inet4Address", "java/net/Inet6Address",
		"java/net/SocketException", "java/net/SocketTimeoutException", "java/io/IOException"}
	udp := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret,
			Params: append([]string{"i64"}, params...), Instance: true, Requires: udpReq})
	}
	add("java/net/DatagramSocket", "<init>", "()V", &Intrinsic{Sym: "jc_dgram_init", Ret: "void",
		Params: []string{"i64", "i32"}, Extra: []string{"i32 0"}, Instance: true, Requires: udpReq})
	add("java/net/DatagramSocket", "<init>", "(I)V", &Intrinsic{Sym: "jc_dgram_init", Ret: "void",
		Params: []string{"i64", "i32"}, Instance: true, Requires: udpReq})
	udp("java/net/DatagramSocket", "send", "(Ljava/net/DatagramPacket;)V", "jc_dgram_send", "void", "i64")
	udp("java/net/DatagramSocket", "receive", "(Ljava/net/DatagramPacket;)V", "jc_dgram_receive", "void", "i64")
	udp("java/net/DatagramSocket", "close", "()V", "jc_dgram_close", "void")
	udp("java/net/DatagramSocket", "getLocalPort", "()I", "jc_dgram_getLocalPort", "i32")
	udp("java/net/DatagramSocket", "setSoTimeout", "(I)V", "jc_dgram_setSoTimeout", "void", "i32")
	add("java/net/DatagramPacket", "<init>", "([BI)V", &Intrinsic{Sym: "jc_packet_init", Ret: "void",
		Params: []string{"i64", "i64", "i32"}, Instance: true, Requires: udpReq})
	add("java/net/DatagramPacket", "<init>", "([BII)V", &Intrinsic{Sym: "jc_packet_init_off", Ret: "void",
		Params: []string{"i64", "i64", "i32", "i32"}, Instance: true, Requires: udpReq})
	add("java/net/DatagramPacket", "<init>", "([BILjava/net/InetAddress;I)V", &Intrinsic{Sym: "jc_packet_init_addr", Ret: "void",
		Params: []string{"i64", "i64", "i32", "i64", "i32"}, Instance: true, Requires: udpReq})
	add("java/net/DatagramPacket", "<init>", "([BIILjava/net/InetAddress;I)V", &Intrinsic{Sym: "jc_packet_init_addr_off", Ret: "void",
		Params: []string{"i64", "i64", "i32", "i32", "i64", "i32"}, Instance: true, Requires: udpReq})
	udp("java/net/DatagramPacket", "getData", "()[B", "jc_packet_getData", "i64")
	udp("java/net/DatagramPacket", "getLength", "()I", "jc_packet_getLength", "i32")
	udp("java/net/DatagramPacket", "getOffset", "()I", "jc_packet_getOffset", "i32")
	udp("java/net/DatagramPacket", "getAddress", "()Ljava/net/InetAddress;", "jc_packet_getAddress", "i64")
	udp("java/net/DatagramPacket", "getPort", "()I", "jc_packet_getPort", "i32")
	udp("java/net/DatagramPacket", "setData", "([B)V", "jc_packet_setData", "void", "i64")
	udp("java/net/DatagramPacket", "setLength", "(I)V", "jc_packet_setLength", "void", "i32")
	udp("java/net/DatagramPacket", "setPort", "(I)V", "jc_packet_setPort", "void", "i32")
	udp("java/net/DatagramPacket", "setAddress", "(Ljava/net/InetAddress;)V", "jc_packet_setAddress", "void", "i64")

	// java.net: TCP sockets and server sockets.
	netReq := []string{"java/net/Socket", "java/net/ServerSocket", "java/io/InputStream",
		"java/io/OutputStream", "java/io/PrintWriter", "java/io/IOException",
		"java/net/ConnectException", "java/net/BindException", "java/net/SocketException",
		"java/net/InetAddress", "java/net/Inet4Address", "java/net/Inet6Address"}
	netm := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret,
			Params: append([]string{"i64"}, params...), Instance: true, Requires: netReq})
	}
	add("java/net/Socket", "<init>", "(Ljava/lang/String;I)V", &Intrinsic{Sym: "jc_socket_init_host", Ret: "void", Params: []string{"i64", "i64", "i32"}, Instance: true, Requires: netReq})
	add("java/net/Socket", "<init>", "()V", &Intrinsic{Sym: "jc_socket_init_empty", Ret: "void", Params: []string{"i64"}, Instance: true})
	netm("java/net/Socket", "getInputStream", "()Ljava/io/InputStream;", "jc_socket_getInputStream", "i64")
	netm("java/net/Socket", "getOutputStream", "()Ljava/io/OutputStream;", "jc_socket_getOutputStream", "i64")
	netm("java/net/Socket", "getPort", "()I", "jc_socket_getPort", "i32")
	netm("java/net/Socket", "getLocalPort", "()I", "jc_socket_getLocalPort", "i32")
	netm("java/net/Socket", "close", "()V", "jc_socket_close", "void")
	netm("java/net/Socket", "isClosed", "()Z", "jc_socket_isClosed", "i32")
	netm("java/net/Socket", "setSoTimeout", "(I)V", "jc_socket_setSoTimeout", "void", "i32")
	netm("java/net/Socket", "shutdownOutput", "()V", "jc_socket_shutdownOutput", "void")
	netm("java/net/Socket", "shutdownInput", "()V", "jc_socket_shutdownInput", "void")
	add("java/net/ServerSocket", "<init>", "(I)V", &Intrinsic{Sym: "jc_serversocket_init", Ret: "void", Params: []string{"i64", "i32", "i32"}, Instance: true, Extra: []string{"i32 64"}, Requires: netReq})
	add("java/net/ServerSocket", "<init>", "(II)V", &Intrinsic{Sym: "jc_serversocket_init", Ret: "void", Params: []string{"i64", "i32", "i32"}, Instance: true, Requires: netReq})
	netm("java/net/ServerSocket", "accept", "()Ljava/net/Socket;", "jc_serversocket_accept", "i64")
	netm("java/net/ServerSocket", "getLocalPort", "()I", "jc_serversocket_getLocalPort", "i32")
	netm("java/net/ServerSocket", "close", "()V", "jc_serversocket_close", "void")
	netm("java/net/ServerSocket", "isClosed", "()Z", "jc_serversocket_isClosed", "i32")
	netm("java/net/ServerSocket", "setSoTimeout", "(I)V", "jc_serversocket_setSoTimeout", "void", "i32")
	netm("java/net/ServerSocket", "setReuseAddress", "(Z)V", "jc_serversocket_setReuseAddress", "void", "i32")
	add("java/io/PrintWriter", "<init>", "(Ljava/io/OutputStream;)V", &Intrinsic{Sym: "jc_writer_stream_init", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Requires: netReq})
	add("java/io/PrintWriter", "<init>", "(Ljava/io/OutputStream;Z)V", &Intrinsic{Sym: "jc_writer_stream_init", Ret: "void", Params: []string{"i64", "i64", "i32"}, Instance: true, Requires: netReq})

	// Extended java.net surface: socket options, IPv6, multicast, Unix domains.
	sockReq := []string{"java/net/Socket", "java/net/ServerSocket", "java/net/DatagramSocket",
		"java/net/MulticastSocket", "java/net/DatagramPacket", "java/net/InetAddress",
		"java/net/Inet4Address", "java/net/Inet6Address", "java/net/InetSocketAddress",
		"java/net/NetworkInterface", "java/net/InterfaceAddress", "java/net/SocketAddress",
		"java/net/UnixDomainSocketAddress", "java/net/StandardProtocolFamily",
		"java/net/StandardSocketOptions", "java/net/StdSocketOption", "java/net/SocketOption",
		"java/net/ProtocolFamily", "java/net/SocketException", "java/net/BindException",
		"java/net/ConnectException", "java/net/SocketTimeoutException", "java/net/UnknownHostException",
		"java/io/IOException", "java/io/InputStream", "java/io/OutputStream", "java/io/PrintWriter",
		"java/util/ArrayList", "java/util/HashMap", "java/util/HashSet", "java/util/Set", "java/util/Enumeration",
		"jc/EntryEnum", "java/lang/Boolean", "java/lang/Integer", "java/lang/UnsupportedOperationException",
		"java/lang/IllegalArgumentException", "[B", "[Ljava/net/InetAddress;"}
	sinst := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret,
			Params: append([]string{"i64"}, params...), Instance: true, Requires: sockReq})
	}
	sstatic := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret, Params: params, Requires: sockReq})
	}

	// InetAddress / Inet4Address / Inet6Address.
	sstatic("java/net/InetAddress", "getByName", "(Ljava/lang/String;)Ljava/net/InetAddress;", "jc_inet_getByName", "i64", "i64")
	sstatic("java/net/InetAddress", "getAllByName", "(Ljava/lang/String;)[Ljava/net/InetAddress;", "jc_inet_getAllByName", "i64", "i64")
	sstatic("java/net/InetAddress", "getLocalHost", "()Ljava/net/InetAddress;", "jc_inet_getLocalHost", "i64")
	sstatic("java/net/InetAddress", "getLoopbackAddress", "()Ljava/net/InetAddress;", "jc_inet_getLoopbackAddress", "i64")
	sstatic("java/net/InetAddress", "getByAddress", "(Ljava/lang/String;[B)Ljava/net/InetAddress;", "jc_inet_getByAddress", "i64", "i64", "i64")
	sstatic("java/net/InetAddress", "getByAddress", "([B)Ljava/net/InetAddress;", "jc_inet_getByAddress_arr", "i64", "i64")
	sstatic("java/net/Inet6Address", "getByAddress", "(Ljava/lang/String;[B)Ljava/net/Inet6Address;", "jc_inet_getByAddress", "i64", "i64", "i64")
	sstatic("java/net/Inet6Address", "getByAddress", "(Ljava/lang/String;[BI)Ljava/net/Inet6Address;", "jc_inet_getByAddress6", "i64", "i64", "i64", "i32")
	sstatic("java/net/Inet6Address", "getByAddress", "(Ljava/lang/String;[BLjava/net/NetworkInterface;)Ljava/net/Inet6Address;", "jc_inet_getByAddress_nif", "i64", "i64", "i64", "i64")
	for _, m := range []struct {
		name, desc, sym, ret string
		params               []string
	}{
		{"getHostAddress", "()Ljava/lang/String;", "jc_inet_getHostAddress", "i64", nil},
		{"getHostName", "()Ljava/lang/String;", "jc_inet_getHostName", "i64", nil},
		{"getCanonicalHostName", "()Ljava/lang/String;", "jc_inet_getHostName", "i64", nil},
		{"toString", "()Ljava/lang/String;", "jc_inet_toString", "i64", nil},
		{"getAddress", "()[B", "jc_inet_getAddress", "i64", nil},
		{"isLoopbackAddress", "()Z", "jc_inet_isLoopback", "i32", nil},
		{"isMulticastAddress", "()Z", "jc_inet_isMulticast", "i32", nil},
		{"isAnyLocalAddress", "()Z", "jc_inet_isAnyLocal", "i32", nil},
		{"isLinkLocalAddress", "()Z", "jc_inet_isLinkLocal", "i32", nil},
		{"isSiteLocalAddress", "()Z", "jc_inet_isSiteLocal", "i32", nil},
		{"isMCGlobal", "()Z", "jc_inet_isMCGlobal", "i32", nil},
		{"isMCNodeLocal", "()Z", "jc_inet_isMCNodeLocal", "i32", nil},
		{"isMCLinkLocal", "()Z", "jc_inet_isMCLinkLocal", "i32", nil},
		{"isMCSiteLocal", "()Z", "jc_inet_isMCSiteLocal", "i32", nil},
		{"isMCOrgLocal", "()Z", "jc_inet_isMCOrgLocal", "i32", nil},
		{"equals", "(Ljava/lang/Object;)Z", "jc_inet_equals", "i32", []string{"i64"}},
		{"hashCode", "()I", "jc_inet_hashCode", "i32", nil},
	} {
		sinst("java/net/InetAddress", m.name, m.desc, m.sym, m.ret, m.params...)
	}
	sinst("java/net/Inet6Address", "getScopeId", "()I", "jc_inet_getScopeId", "i32")
	sinst("java/net/Inet6Address", "getScopedInterface", "()Ljava/net/NetworkInterface;", "jc_inet_getScopedInterface", "i64")

	// NetworkInterface / InterfaceAddress.
	sstatic("java/net/NetworkInterface", "getByName", "(Ljava/lang/String;)Ljava/net/NetworkInterface;", "jc_ni_getByName", "i64", "i64")
	sstatic("java/net/NetworkInterface", "getByIndex", "(I)Ljava/net/NetworkInterface;", "jc_ni_getByIndex", "i64", "i32")
	sstatic("java/net/NetworkInterface", "getByInetAddress", "(Ljava/net/InetAddress;)Ljava/net/NetworkInterface;", "jc_ni_getByInetAddress", "i64", "i64")
	sstatic("java/net/NetworkInterface", "getNetworkInterfaces", "()Ljava/util/Enumeration;", "jc_ni_getNetworkInterfaces", "i64")
	for _, m := range []struct {
		name, desc, sym, ret string
		params               []string
	}{
		{"getName", "()Ljava/lang/String;", "jc_ni_getName", "i64", nil},
		{"getDisplayName", "()Ljava/lang/String;", "jc_ni_getDisplayName", "i64", nil},
		{"getIndex", "()I", "jc_ni_getIndex", "i32", nil},
		{"getInetAddresses", "()Ljava/util/Enumeration;", "jc_ni_getInetAddresses", "i64", nil},
		{"getInterfaceAddresses", "()Ljava/util/List;", "jc_ni_getInterfaceAddresses", "i64", nil},
		{"getSubInterfaces", "()Ljava/util/Enumeration;", "jc_ni_getSubInterfaces", "i64", nil},
		{"getParent", "()Ljava/net/NetworkInterface;", "jc_ni_getParent", "i64", nil},
		{"isUp", "()Z", "jc_ni_isUp", "i32", nil},
		{"isLoopback", "()Z", "jc_ni_isLoopback", "i32", nil},
		{"isPointToPoint", "()Z", "jc_ni_isPointToPoint", "i32", nil},
		{"supportsMulticast", "()Z", "jc_ni_supportsMulticast", "i32", nil},
		{"getMTU", "()I", "jc_ni_getMTU", "i32", nil},
		{"getHardwareAddress", "()[B", "jc_ni_getHardwareAddress", "i64", nil},
		{"isVirtual", "()Z", "jc_ni_isVirtual", "i32", nil},
		{"equals", "(Ljava/lang/Object;)Z", "jc_ni_equals", "i32", []string{"i64"}},
		{"hashCode", "()I", "jc_ni_hashCode", "i32", nil},
		{"toString", "()Ljava/lang/String;", "jc_ni_toString", "i64", nil},
	} {
		sinst("java/net/NetworkInterface", m.name, m.desc, m.sym, m.ret, m.params...)
	}
	sinst("java/net/InterfaceAddress", "getAddress", "()Ljava/net/InetAddress;", "jc_ifaddr_getAddress", "i64")
	sinst("java/net/InterfaceAddress", "getBroadcast", "()Ljava/net/InetAddress;", "jc_ifaddr_getBroadcast", "i64")
	sinst("java/net/InterfaceAddress", "getNetworkPrefixLength", "()S", "jc_ifaddr_getNetworkPrefixLength", "i32")
	sinst("java/net/InterfaceAddress", "equals", "(Ljava/lang/Object;)Z", "jc_ifaddr_equals", "i32", "i64")
	sinst("java/net/InterfaceAddress", "hashCode", "()I", "jc_ifaddr_hashCode", "i32")
	sinst("java/net/InterfaceAddress", "toString", "()Ljava/lang/String;", "jc_ifaddr_toString", "i64")

	// UnixDomainSocketAddress, ProtocolFamily, socket options.
	sstatic("java/net/UnixDomainSocketAddress", "of", "(Ljava/lang/String;)Ljava/net/UnixDomainSocketAddress;", "jc_unixaddr_of_string", "i64", "i64")
	sstatic("java/net/UnixDomainSocketAddress", "of", "(Ljava/nio/file/Path;)Ljava/net/UnixDomainSocketAddress;", "jc_unixaddr_of_path", "i64", "i64")
	sinst("java/net/UnixDomainSocketAddress", "getPath", "()Ljava/nio/file/Path;", "jc_unixaddr_getPath", "i64")
	sinst("java/net/UnixDomainSocketAddress", "toString", "()Ljava/lang/String;", "jc_unixaddr_toString", "i64")
	sinst("java/net/UnixDomainSocketAddress", "equals", "(Ljava/lang/Object;)Z", "jc_unixaddr_equals", "i32", "i64")
	sinst("java/net/UnixDomainSocketAddress", "hashCode", "()I", "jc_unixaddr_hashCode", "i32")
	sinst("java/net/SocketOption", "name", "()Ljava/lang/String;", "jc_sockopt_name", "i64")
	sinst("java/net/SocketOption", "type", "()Ljava/lang/Class;", "jc_sockopt_type", "i64")
	sinst("java/net/StdSocketOption", "name", "()Ljava/lang/String;", "jc_sockopt_name", "i64")
	sinst("java/net/StdSocketOption", "type", "()Ljava/lang/Class;", "jc_sockopt_type", "i64")
	for i, name := range []string{"SO_BROADCAST", "SO_KEEPALIVE", "SO_SNDBUF", "SO_RCVBUF",
		"SO_REUSEADDR", "SO_REUSEPORT", "SO_LINGER", "IP_TOS", "IP_MULTICAST_IF",
		"IP_MULTICAST_TTL", "IP_MULTICAST_LOOP", "TCP_NODELAY"} {
		staticKinds["java/net/StandardSocketOptions."+name] = fmt.Sprintf("sso_%d", i)
	}
	for i, name := range []string{"INET", "INET6", "UNIX"} {
		staticKinds["java/net/StandardProtocolFamily."+name] = fmt.Sprintf("pf_%d", i)
	}

	// Socket options and extended Socket API.
	add("java/net/Socket", "<init>", "(Ljava/lang/String;ILjava/net/InetAddress;I)V", &Intrinsic{Sym: "jc_socket_init_host_local", Ret: "void", Params: []string{"i64", "i64", "i32", "i64", "i32"}, Instance: true, Requires: sockReq})
	add("java/net/Socket", "<init>", "(Ljava/net/InetAddress;ILjava/net/InetAddress;I)V", &Intrinsic{Sym: "jc_socket_init_inet_local", Ret: "void", Params: []string{"i64", "i64", "i32", "i64", "i32"}, Instance: true, Requires: sockReq})
	add("java/net/Socket", "connect", "(Ljava/net/SocketAddress;)V", &Intrinsic{Sym: "jc_socket_connect", Ret: "void", Params: []string{"i64", "i64", "i32"}, Extra: []string{"i32 0"}, Instance: true, Requires: sockReq})
	sinst("java/net/Socket", "connect", "(Ljava/net/SocketAddress;I)V", "jc_socket_connect", "void", "i64", "i32")
	sinst("java/net/Socket", "bind", "(Ljava/net/SocketAddress;)V", "jc_socket_bind", "void", "i64")
	sinst("java/net/Socket", "getInetAddress", "()Ljava/net/InetAddress;", "jc_socket_getInetAddress", "i64")
	sinst("java/net/Socket", "getLocalAddress", "()Ljava/net/InetAddress;", "jc_socket_getLocalAddress", "i64")
	sinst("java/net/Socket", "getRemoteSocketAddress", "()Ljava/net/SocketAddress;", "jc_socket_getRemoteSocketAddress", "i64")
	sinst("java/net/Socket", "getLocalSocketAddress", "()Ljava/net/SocketAddress;", "jc_socket_getLocalSocketAddress", "i64")
	sinst("java/net/Socket", "isConnected", "()Z", "jc_socket_isConnected", "i32")
	sinst("java/net/Socket", "isBound", "()Z", "jc_socket_isBound", "i32")
	sinst("java/net/Socket", "isInputShutdown", "()Z", "jc_socket_isInputShutdown", "i32")
	sinst("java/net/Socket", "isOutputShutdown", "()Z", "jc_socket_isOutputShutdown", "i32")
	sinst("java/net/Socket", "getSoTimeout", "()I", "jc_socket_getSoTimeout", "i32")
	sinst("java/net/Socket", "setTcpNoDelay", "(Z)V", "jc_socket_setTcpNoDelay", "void", "i32")
	sinst("java/net/Socket", "getTcpNoDelay", "()Z", "jc_socket_getTcpNoDelay", "i32")
	sinst("java/net/Socket", "setReuseAddress", "(Z)V", "jc_socket_setReuseAddress", "void", "i32")
	sinst("java/net/Socket", "getReuseAddress", "()Z", "jc_socket_getReuseAddress", "i32")
	sinst("java/net/Socket", "setKeepAlive", "(Z)V", "jc_socket_setKeepAlive", "void", "i32")
	sinst("java/net/Socket", "getKeepAlive", "()Z", "jc_socket_getKeepAlive", "i32")
	sinst("java/net/Socket", "setSendBufferSize", "(I)V", "jc_socket_setSendBufferSize", "void", "i32")
	sinst("java/net/Socket", "getSendBufferSize", "()I", "jc_socket_getSendBufferSize", "i32")
	sinst("java/net/Socket", "setReceiveBufferSize", "(I)V", "jc_socket_setReceiveBufferSize", "void", "i32")
	sinst("java/net/Socket", "getReceiveBufferSize", "()I", "jc_socket_getReceiveBufferSize", "i32")
	sinst("java/net/Socket", "setOOBInline", "(Z)V", "jc_socket_setOOBInline", "void", "i32")
	sinst("java/net/Socket", "getOOBInline", "()Z", "jc_socket_getOOBInline", "i32")
	sinst("java/net/Socket", "setTrafficClass", "(I)V", "jc_socket_setTrafficClass", "void", "i32")
	sinst("java/net/Socket", "getTrafficClass", "()I", "jc_socket_getTrafficClass", "i32")
	sinst("java/net/Socket", "setSoLinger", "(ZI)V", "jc_socket_setSoLinger", "void", "i32", "i32")
	sinst("java/net/Socket", "getSoLinger", "()I", "jc_socket_getSoLinger", "i32")
	sinst("java/net/Socket", "sendUrgentData", "(I)V", "jc_socket_sendUrgentData", "void", "i32")
	sinst("java/net/Socket", "setPerformancePreferences", "(III)V", "jc_noop", "void", "i32", "i32", "i32")
	sinst("java/net/Socket", "setOption", "(Ljava/net/SocketOption;Ljava/lang/Object;)Ljava/net/Socket;", "jc_socket_setOption", "i64", "i64", "i64")
	sinst("java/net/Socket", "getOption", "(Ljava/net/SocketOption;)Ljava/lang/Object;", "jc_socket_getOption", "i64", "i64")
	sinst("java/net/Socket", "supportedOptions", "()Ljava/util/Set;", "jc_socket_supportedOptions", "i64")

	// ServerSocket constructors and options.
	add("java/net/ServerSocket", "<init>", "()V", &Intrinsic{Sym: "jc_serversocket_init_empty", Ret: "void", Params: []string{"i64"}, Instance: true, Requires: sockReq})
	add("java/net/ServerSocket", "<init>", "(IILjava/net/InetAddress;)V", &Intrinsic{Sym: "jc_serversocket_init_addr", Ret: "void", Params: []string{"i64", "i32", "i32", "i64"}, Instance: true, Requires: sockReq})
	add("java/net/ServerSocket", "bind", "(Ljava/net/SocketAddress;)V", &Intrinsic{Sym: "jc_serversocket_bind", Ret: "void", Params: []string{"i64", "i64", "i32"}, Extra: []string{"i32 64"}, Instance: true, Requires: sockReq})
	sinst("java/net/ServerSocket", "bind", "(Ljava/net/SocketAddress;I)V", "jc_serversocket_bind", "void", "i64", "i32")
	sinst("java/net/ServerSocket", "getInetAddress", "()Ljava/net/InetAddress;", "jc_serversocket_getInetAddress", "i64")
	sinst("java/net/ServerSocket", "getLocalSocketAddress", "()Ljava/net/SocketAddress;", "jc_serversocket_getLocalSocketAddress", "i64")
	sinst("java/net/ServerSocket", "isBound", "()Z", "jc_serversocket_isBound", "i32")
	sinst("java/net/ServerSocket", "getSoTimeout", "()I", "jc_serversocket_getSoTimeout", "i32")
	sinst("java/net/ServerSocket", "getReuseAddress", "()Z", "jc_serversocket_getReuseAddress", "i32")
	sinst("java/net/ServerSocket", "setReceiveBufferSize", "(I)V", "jc_serversocket_setReceiveBufferSize", "void", "i32")
	sinst("java/net/ServerSocket", "getReceiveBufferSize", "()I", "jc_serversocket_getReceiveBufferSize", "i32")
	sinst("java/net/ServerSocket", "setPerformancePreferences", "(III)V", "jc_noop", "void", "i32", "i32", "i32")
	sinst("java/net/ServerSocket", "setOption", "(Ljava/net/SocketOption;Ljava/lang/Object;)Ljava/net/ServerSocket;", "jc_serversocket_setOption", "i64", "i64", "i64")
	sinst("java/net/ServerSocket", "getOption", "(Ljava/net/SocketOption;)Ljava/lang/Object;", "jc_serversocket_getOption", "i64", "i64")
	sinst("java/net/ServerSocket", "supportedOptions", "()Ljava/util/Set;", "jc_serversocket_supportedOptions", "i64")

	// DatagramSocket / MulticastSocket extended surface.
	add("java/net/DatagramSocket", "<init>", "(ILjava/net/InetAddress;)V", &Intrinsic{Sym: "jc_dgram_init_addr", Ret: "void", Params: []string{"i64", "i32", "i64"}, Instance: true, Requires: sockReq})
	add("java/net/DatagramSocket", "<init>", "(Ljava/net/SocketAddress;)V", &Intrinsic{Sym: "jc_dgram_init_sockaddr", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Requires: sockReq})
	sinst("java/net/DatagramSocket", "getLocalAddress", "()Ljava/net/InetAddress;", "jc_dgram_getLocalAddress", "i64")
	sinst("java/net/DatagramSocket", "getLocalSocketAddress", "()Ljava/net/SocketAddress;", "jc_dgram_getLocalSocketAddress", "i64")
	sinst("java/net/DatagramSocket", "getRemoteSocketAddress", "()Ljava/net/SocketAddress;", "jc_dgram_getRemoteSocketAddress", "i64")
	sinst("java/net/DatagramSocket", "getInetAddress", "()Ljava/net/InetAddress;", "jc_dgram_getInetAddress", "i64")
	sinst("java/net/DatagramSocket", "getPort", "()I", "jc_dgram_getPort", "i32")
	sinst("java/net/DatagramSocket", "isClosed", "()Z", "jc_dgram_isClosed", "i32")
	sinst("java/net/DatagramSocket", "isBound", "()Z", "jc_dgram_isBound", "i32")
	sinst("java/net/DatagramSocket", "isConnected", "()Z", "jc_dgram_isConnected", "i32")
	sinst("java/net/DatagramSocket", "getSoTimeout", "()I", "jc_dgram_getSoTimeout", "i32")
	sinst("java/net/DatagramSocket", "setReuseAddress", "(Z)V", "jc_dgram_setReuseAddress", "void", "i32")
	sinst("java/net/DatagramSocket", "getReuseAddress", "()Z", "jc_dgram_getReuseAddress", "i32")
	sinst("java/net/DatagramSocket", "setBroadcast", "(Z)V", "jc_dgram_setBroadcast", "void", "i32")
	sinst("java/net/DatagramSocket", "getBroadcast", "()Z", "jc_dgram_getBroadcast", "i32")
	sinst("java/net/DatagramSocket", "setSendBufferSize", "(I)V", "jc_dgram_setSendBufferSize", "void", "i32")
	sinst("java/net/DatagramSocket", "getSendBufferSize", "()I", "jc_dgram_getSendBufferSize", "i32")
	sinst("java/net/DatagramSocket", "setReceiveBufferSize", "(I)V", "jc_dgram_setReceiveBufferSize", "void", "i32")
	sinst("java/net/DatagramSocket", "getReceiveBufferSize", "()I", "jc_dgram_getReceiveBufferSize", "i32")
	sinst("java/net/DatagramSocket", "setTrafficClass", "(I)V", "jc_dgram_setTrafficClass", "void", "i32")
	sinst("java/net/DatagramSocket", "getTrafficClass", "()I", "jc_dgram_getTrafficClass", "i32")
	sinst("java/net/DatagramSocket", "connect", "(Ljava/net/InetAddress;I)V", "jc_dgram_connect_inet", "void", "i64", "i32")
	sinst("java/net/DatagramSocket", "connect", "(Ljava/net/SocketAddress;)V", "jc_dgram_connect_sockaddr", "void", "i64")
	sinst("java/net/DatagramSocket", "disconnect", "()V", "jc_dgram_disconnect", "void")
	sinst("java/net/DatagramSocket", "setOption", "(Ljava/net/SocketOption;Ljava/lang/Object;)Ljava/net/DatagramSocket;", "jc_dgram_setOption", "i64", "i64", "i64")
	sinst("java/net/DatagramSocket", "getOption", "(Ljava/net/SocketOption;)Ljava/lang/Object;", "jc_dgram_getOption", "i64", "i64")
	sinst("java/net/DatagramSocket", "supportedOptions", "()Ljava/util/Set;", "jc_dgram_supportedOptions", "i64")
	sinst("java/net/DatagramSocket", "joinGroup", "(Ljava/net/SocketAddress;Ljava/net/NetworkInterface;)V", "jc_dgram_joinGroup", "void", "i64", "i64")
	sinst("java/net/DatagramSocket", "leaveGroup", "(Ljava/net/SocketAddress;Ljava/net/NetworkInterface;)V", "jc_dgram_leaveGroup", "void", "i64", "i64")
	add("java/net/MulticastSocket", "<init>", "()V", &Intrinsic{Sym: "jc_dgram_init", Ret: "void", Params: []string{"i64", "i32"}, Extra: []string{"i32 0"}, Instance: true, Requires: sockReq})
	add("java/net/MulticastSocket", "<init>", "(I)V", &Intrinsic{Sym: "jc_dgram_init", Ret: "void", Params: []string{"i64", "i32"}, Instance: true, Requires: sockReq})
	add("java/net/MulticastSocket", "<init>", "(Ljava/net/SocketAddress;)V", &Intrinsic{Sym: "jc_dgram_init_sockaddr", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Requires: sockReq})
	sinst("java/net/MulticastSocket", "setTTL", "(B)V", "jc_dgram_setTimeToLive", "void", "i32")
	sinst("java/net/MulticastSocket", "setTimeToLive", "(I)V", "jc_dgram_setTimeToLive", "void", "i32")
	sinst("java/net/MulticastSocket", "getTTL", "()B", "jc_dgram_getTimeToLive", "i32")
	sinst("java/net/MulticastSocket", "getTimeToLive", "()I", "jc_dgram_getTimeToLive", "i32")
	sinst("java/net/MulticastSocket", "joinGroup", "(Ljava/net/InetAddress;)V", "jc_dgram_joinGroup_inet", "void", "i64")
	sinst("java/net/MulticastSocket", "leaveGroup", "(Ljava/net/InetAddress;)V", "jc_dgram_leaveGroup_inet", "void", "i64")
	sinst("java/net/MulticastSocket", "setInterface", "(Ljava/net/InetAddress;)V", "jc_dgram_setInterface", "void", "i64")
	sinst("java/net/MulticastSocket", "getInterface", "()Ljava/net/InetAddress;", "jc_dgram_getInterface", "i64")
	sinst("java/net/MulticastSocket", "setNetworkInterface", "(Ljava/net/NetworkInterface;)V", "jc_dgram_setNetworkInterface", "void", "i64")
	sinst("java/net/MulticastSocket", "getNetworkInterface", "()Ljava/net/NetworkInterface;", "jc_dgram_getNetworkInterface", "i64")
	sinst("java/net/MulticastSocket", "setLoopbackMode", "(Z)V", "jc_dgram_setLoopbackMode", "void", "i32")
	sinst("java/net/MulticastSocket", "getLoopbackMode", "()Z", "jc_dgram_getLoopbackMode", "i32")
	sinst("java/net/MulticastSocket", "send", "(Ljava/net/DatagramPacket;B)V", "jc_dgram_send_ttl", "void", "i64", "i32")

	// java.nio.channels.SocketChannel / ServerSocketChannel (including UNIX).
	chanReq := append(append([]string{}, sockReq...), "java/nio/channels/SocketChannel",
		"java/nio/channels/ServerSocketChannel", "java/nio/channels/Channel",
		"java/nio/channels/NetworkChannel", "java/nio/channels/ReadableByteChannel",
		"java/nio/channels/WritableByteChannel", "java/nio/channels/ByteChannel",
		"java/nio/channels/SelectableChannel", "java/nio/ByteBuffer",
		"java/io/Closeable", "java/lang/AutoCloseable")
	cinst := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret,
			Params: append([]string{"i64"}, params...), Instance: true, Requires: chanReq})
	}
	cstatic := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret, Params: params, Requires: chanReq})
	}
	cstatic("java/nio/channels/SocketChannel", "open", "()Ljava/nio/channels/SocketChannel;", "jc_socketchannel_open", "i64")
	add("java/nio/channels/SocketChannel", "open", "()Ljava/nio/channels/SocketChannel;", &Intrinsic{Sym: "jc_socketchannel_open", Ret: "i64", Params: []string{"i64"}, Extra: []string{"i64 0"}, Requires: chanReq})
	cstatic("java/nio/channels/SocketChannel", "open", "(Ljava/net/ProtocolFamily;)Ljava/nio/channels/SocketChannel;", "jc_socketchannel_open", "i64", "i64")
	cstatic("java/nio/channels/SocketChannel", "open", "(Ljava/net/SocketAddress;)Ljava/nio/channels/SocketChannel;", "jc_socketchannel_open_addr", "i64", "i64")
	cstatic("java/nio/channels/ServerSocketChannel", "open", "()Ljava/nio/channels/ServerSocketChannel;", "jc_serversocketchannel_open", "i64")
	add("java/nio/channels/ServerSocketChannel", "open", "()Ljava/nio/channels/ServerSocketChannel;", &Intrinsic{Sym: "jc_serversocketchannel_open", Ret: "i64", Params: []string{"i64"}, Extra: []string{"i64 0"}, Requires: chanReq})
	cstatic("java/nio/channels/ServerSocketChannel", "open", "(Ljava/net/ProtocolFamily;)Ljava/nio/channels/ServerSocketChannel;", "jc_serversocketchannel_open", "i64", "i64")
	for _, owner := range []string{"java/nio/channels/SocketChannel", "java/nio/channels/ServerSocketChannel"} {
		ret := "i64"
		for _, m := range []struct {
			name, desc, sym, ret string
			params               []string
		}{
			{"isOpen", "()Z", "jc_chan_isOpen", "i32", nil},
			{"close", "()V", "jc_chan_close", "void", nil},
			{"isBlocking", "()Z", "jc_chan_isBlocking", "i32", nil},
			{"configureBlocking", "(Z)Ljava/nio/channels/SelectableChannel;", "jc_chan_configureBlocking", "i64", []string{"i32"}},
			{"getLocalAddress", "()Ljava/net/SocketAddress;", "jc_chan_getLocalAddress", "i64", nil},
			{"setOption", "(Ljava/net/SocketOption;Ljava/lang/Object;)Ljava/nio/channels/NetworkChannel;", "jc_chan_setOption", "i64", []string{"i64", "i64"}},
			{"getOption", "(Ljava/net/SocketOption;)Ljava/lang/Object;", "jc_chan_getOption", "i64", []string{"i64"}},
			{"supportedOptions", "()Ljava/util/Set;", "jc_chan_supportedOptions", "i64", nil},
		} {
			cinst(owner, m.name, m.desc, m.sym, m.ret, m.params...)
		}
		_ = ret
	}
	// Covariant channel-specific options/bind/connect return types.
	cinst("java/nio/channels/SocketChannel", "bind", "(Ljava/net/SocketAddress;)Ljava/nio/channels/SocketChannel;", "jc_socketchannel_bind", "i64", "i64")
	cinst("java/nio/channels/SocketChannel", "connect", "(Ljava/net/SocketAddress;)Z", "jc_socketchannel_connect", "i32", "i64")
	cinst("java/nio/channels/SocketChannel", "isConnected", "()Z", "jc_socketchannel_isConnected", "i32")
	cinst("java/nio/channels/SocketChannel", "isConnectionPending", "()Z", "jc_socketchannel_isConnectionPending", "i32")
	cinst("java/nio/channels/SocketChannel", "finishConnect", "()Z", "jc_socketchannel_finishConnect", "i32")
	cinst("java/nio/channels/SocketChannel", "read", "(Ljava/nio/ByteBuffer;)I", "jc_chan_read", "i32", "i64")
	cinst("java/nio/channels/SocketChannel", "write", "(Ljava/nio/ByteBuffer;)I", "jc_chan_write", "i32", "i64")
	cinst("java/nio/channels/SocketChannel", "getRemoteAddress", "()Ljava/net/SocketAddress;", "jc_chan_getRemoteAddress", "i64")
	cinst("java/nio/channels/SocketChannel", "shutdownInput", "()Ljava/nio/channels/SocketChannel;", "jc_socketchannel_shutdownInput", "i64")
	cinst("java/nio/channels/SocketChannel", "shutdownOutput", "()Ljava/nio/channels/SocketChannel;", "jc_socketchannel_shutdownOutput", "i64")
	cinst("java/nio/channels/SocketChannel", "socket", "()Ljava/net/Socket;", "jc_socketchannel_socket", "i64")
	cinst("java/nio/channels/SocketChannel", "validOps", "()I", "jc_chan_validOps", "i32")
	cinst("java/nio/channels/SocketChannel", "setOption", "(Ljava/net/SocketOption;Ljava/lang/Object;)Ljava/nio/channels/SocketChannel;", "jc_chan_setOption", "i64", "i64", "i64")
	add("java/nio/channels/ServerSocketChannel", "bind", "(Ljava/net/SocketAddress;)Ljava/nio/channels/ServerSocketChannel;", &Intrinsic{Sym: "jc_serversocketchannel_bind", Ret: "i64", Params: []string{"i64", "i64", "i32"}, Extra: []string{"i32 0"}, Instance: true, Requires: chanReq})
	cinst("java/nio/channels/ServerSocketChannel", "bind", "(Ljava/net/SocketAddress;I)Ljava/nio/channels/ServerSocketChannel;", "jc_serversocketchannel_bind", "i64", "i64", "i32")
	cinst("java/nio/channels/ServerSocketChannel", "accept", "()Ljava/nio/channels/SocketChannel;", "jc_serversocketchannel_accept", "i64")
	cinst("java/nio/channels/ServerSocketChannel", "socket", "()Ljava/net/ServerSocket;", "jc_serversocketchannel_socket", "i64")
	cinst("java/nio/channels/ServerSocketChannel", "validOps", "()I", "jc_chan_validOps", "i32")
	cinst("java/nio/channels/ServerSocketChannel", "setOption", "(Ljava/net/SocketOption;Ljava/lang/Object;)Ljava/nio/channels/ServerSocketChannel;", "jc_chan_setOption", "i64", "i64", "i64")
	// Interface-typed channel calls.
	cinst("java/nio/channels/Channel", "isOpen", "()Z", "jc_chan_isOpen", "i32")
	cinst("java/nio/channels/Channel", "close", "()V", "jc_chan_close", "void")
	cinst("java/nio/channels/ReadableByteChannel", "read", "(Ljava/nio/ByteBuffer;)I", "jc_chan_read", "i32", "i64")
	cinst("java/nio/channels/WritableByteChannel", "write", "(Ljava/nio/ByteBuffer;)I", "jc_chan_write", "i32", "i64")
	cinst("java/nio/channels/ByteChannel", "read", "(Ljava/nio/ByteBuffer;)I", "jc_chan_read", "i32", "i64")
	cinst("java/nio/channels/ByteChannel", "write", "(Ljava/nio/ByteBuffer;)I", "jc_chan_write", "i32", "i64")
	cinst("java/nio/channels/NetworkChannel", "bind", "(Ljava/net/SocketAddress;)Ljava/nio/channels/NetworkChannel;", "jc_socketchannel_bind", "i64", "i64")

	// java.nio.channels.Selector / SelectionKey and selectable channel registration.
	selReq := append(append([]string{}, chanReq...), "java/nio/channels/Selector",
		"java/nio/channels/SelectionKey", "java/nio/channels/ClosedSelectorException",
		"java/nio/channels/CancelledKeyException", "java/nio/channels/IllegalSelectorException",
		"java/nio/channels/IllegalBlockingModeException", "java/nio/channels/ClosedChannelException",
		"java/nio/channels/AlreadyConnectedException", "java/nio/channels/ConnectionPendingException",
		"java/nio/channels/NotYetConnectedException", "java/nio/channels/NotYetBoundException",
		"java/nio/channels/AlreadyBoundException", "java/nio/channels/NonReadableChannelException",
		"java/nio/channels/UnresolvedAddressException", "java/nio/channels/UnsupportedAddressTypeException",
		"java/nio/channels/AsynchronousCloseException", "java/nio/channels/ClosedByInterruptException",
		"java/util/LinkedHashSet", "java/util/HashSet", "java/util/Set", "java/util/Collection",
		"java/util/Iterator", "java/lang/Iterable")
	ssel := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret, Params: params, Requires: selReq})
	}
	sin := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret,
			Params: append([]string{"i64"}, params...), Instance: true, Requires: selReq})
	}
	staticKinds["java/nio/channels/SelectionKey.OP_READ"] = "lit_1"
	staticKinds["java/nio/channels/SelectionKey.OP_WRITE"] = "lit_4"
	staticKinds["java/nio/channels/SelectionKey.OP_CONNECT"] = "lit_8"
	staticKinds["java/nio/channels/SelectionKey.OP_ACCEPT"] = "lit_16"
	ssel("java/nio/channels/Selector", "open", "()Ljava/nio/channels/Selector;", "jc_selector_open", "i64")
	sin("java/nio/channels/Selector", "isOpen", "()Z", "jc_selector_isOpen", "i32")
	sin("java/nio/channels/Selector", "keys", "()Ljava/util/Set;", "jc_selector_keys", "i64")
	sin("java/nio/channels/Selector", "selectedKeys", "()Ljava/util/Set;", "jc_selector_selectedKeys", "i64")
	sin("java/nio/channels/Selector", "selectNow", "()I", "jc_selector_selectNow", "i32")
	sin("java/nio/channels/Selector", "select", "()I", "jc_selector_select", "i32")
	sin("java/nio/channels/Selector", "select", "(J)I", "jc_selector_select_timeout", "i32", "i64")
	sin("java/nio/channels/Selector", "wakeup", "()Ljava/nio/channels/Selector;", "jc_selector_wakeup", "i64")
	sin("java/nio/channels/Selector", "close", "()V", "jc_selector_close", "void")
	sin("java/nio/channels/SelectionKey", "channel", "()Ljava/nio/channels/SelectableChannel;", "jc_key_channel", "i64")
	sin("java/nio/channels/SelectionKey", "selector", "()Ljava/nio/channels/Selector;", "jc_key_selector", "i64")
	sin("java/nio/channels/SelectionKey", "isValid", "()Z", "jc_key_isValid", "i32")
	sin("java/nio/channels/SelectionKey", "cancel", "()V", "jc_key_cancel", "void")
	sin("java/nio/channels/SelectionKey", "interestOps", "()I", "jc_key_interestOps", "i32")
	sin("java/nio/channels/SelectionKey", "interestOps", "(I)Ljava/nio/channels/SelectionKey;", "jc_key_interestOps_set", "i64", "i32")
	sin("java/nio/channels/SelectionKey", "interestOpsOr", "(I)I", "jc_key_interestOpsOr", "i32", "i32")
	sin("java/nio/channels/SelectionKey", "interestOpsAnd", "(I)I", "jc_key_interestOpsAnd", "i32", "i32")
	sin("java/nio/channels/SelectionKey", "readyOps", "()I", "jc_key_readyOps", "i32")
	sin("java/nio/channels/SelectionKey", "isReadable", "()Z", "jc_key_isReadable", "i32")
	sin("java/nio/channels/SelectionKey", "isWritable", "()Z", "jc_key_isWritable", "i32")
	sin("java/nio/channels/SelectionKey", "isConnectable", "()Z", "jc_key_isConnectable", "i32")
	sin("java/nio/channels/SelectionKey", "isAcceptable", "()Z", "jc_key_isAcceptable", "i32")
	sin("java/nio/channels/SelectionKey", "attach", "(Ljava/lang/Object;)Ljava/lang/Object;", "jc_key_attach", "i64", "i64")
	sin("java/nio/channels/SelectionKey", "attachment", "()Ljava/lang/Object;", "jc_key_attachment", "i64")
	for _, owner := range []string{"java/nio/channels/SelectableChannel", "java/nio/channels/SocketChannel", "java/nio/channels/ServerSocketChannel"} {
		add(owner, "register", "(Ljava/nio/channels/Selector;I)Ljava/nio/channels/SelectionKey;",
			&Intrinsic{Sym: "jc_chan_register", Ret: "i64",
				Params: []string{"i64", "i64", "i32", "i64", "i32"},
				Extra:  []string{"i64 0", "i32 0"}, Instance: true, Requires: selReq})
		add(owner, "register", "(Ljava/nio/channels/Selector;ILjava/lang/Object;)Ljava/nio/channels/SelectionKey;",
			&Intrinsic{Sym: "jc_chan_register", Ret: "i64",
				Params: []string{"i64", "i64", "i32", "i64", "i32"},
				Extra:  []string{"i32 1"}, Instance: true, Requires: selReq})
		sin(owner, "isRegistered", "()Z", "jc_chan_isRegistered", "i32")
		sin(owner, "keyFor", "(Ljava/nio/channels/Selector;)Ljava/nio/channels/SelectionKey;", "jc_chan_keyFor", "i64", "i64")
		sin(owner, "validOps", "()I", "jc_chan_validOps", "i32")
		sin(owner, "configureBlocking", "(Z)Ljava/nio/channels/SelectableChannel;", "jc_chan_configureBlocking", "i64", "i32")
		sin(owner, "isBlocking", "()Z", "jc_chan_isBlocking", "i32")
		sin(owner, "isOpen", "()Z", "jc_chan_isOpen", "i32")
		sin(owner, "close", "()V", "jc_chan_close", "void")
	}

	// java.util.concurrent subset: executors, futures and a latch.
	concReq := []string{"java/util/concurrent/Executor", "java/util/concurrent/ExecutorService",
		"java/util/concurrent/ThreadPoolExecutor", "java/util/concurrent/Executors",
		"java/util/concurrent/Future", "java/util/concurrent/FutureTask",
		"java/util/concurrent/CountDownLatch", "java/util/concurrent/Callable",
		"java/lang/Runnable"}
	add("java/util/concurrent/Callable", "call", "()Ljava/lang/Object;", &Intrinsic{Sym: "jc_noop", Ret: "void", Instance: true})
	add("java/util/concurrent/Executors", "newFixedThreadPool", "(I)Ljava/util/concurrent/ExecutorService;", &Intrinsic{Sym: "jc_exec_new_fixed", Ret: "i64", Params: []string{"i32"}, Requires: concReq})
	add("java/util/concurrent/Executors", "newSingleThreadExecutor", "()Ljava/util/concurrent/ExecutorService;", &Intrinsic{Sym: "jc_exec_new_single", Ret: "i64", Requires: concReq})
	add("java/util/concurrent/Executors", "newCachedThreadPool", "()Ljava/util/concurrent/ExecutorService;", &Intrinsic{Sym: "jc_exec_new_cached", Ret: "i64", Requires: concReq})
	add("java/util/concurrent/Executors", "newWorkStealingPool", "()Ljava/util/concurrent/ExecutorService;", &Intrinsic{Sym: "jc_exec_new_work_stealing", Ret: "i64", Requires: concReq})
	for _, owner := range []string{"java/util/concurrent/Executor", "java/util/concurrent/ExecutorService", "java/util/concurrent/ThreadPoolExecutor"} {
		add(owner, "execute", "(Ljava/lang/Runnable;)V", &Intrinsic{Sym: "jc_exec_execute", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Requires: concReq})
		add(owner, "submit", "(Ljava/util/concurrent/Callable;)Ljava/util/concurrent/Future;", &Intrinsic{Sym: "jc_exec_submit", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: concReq})
		add(owner, "submit", "(Ljava/lang/Runnable;)Ljava/util/concurrent/Future;", &Intrinsic{Sym: "jc_exec_submit_runnable", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: concReq})
		add(owner, "shutdown", "()V", &Intrinsic{Sym: "jc_exec_shutdown", Ret: "void", Params: []string{"i64"}, Instance: true, Requires: concReq})
		add(owner, "shutdownNow", "()Ljava/util/List;", &Intrinsic{Sym: "jc_exec_shutdown_now_list", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: concReq})
		add(owner, "isShutdown", "()Z", &Intrinsic{Sym: "jc_exec_isShutdown", Ret: "i32", Params: []string{"i64"}, Instance: true, Requires: concReq})
	}
	for _, owner := range []string{"java/util/concurrent/Future", "java/util/concurrent/FutureTask"} {
		add(owner, "get", "()Ljava/lang/Object;", &Intrinsic{Sym: "jc_future_get", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: concReq})
		add(owner, "isDone", "()Z", &Intrinsic{Sym: "jc_future_isDone", Ret: "i32", Params: []string{"i64"}, Instance: true, Requires: concReq})
		add(owner, "cancel", "(Z)Z", &Intrinsic{Sym: "jc_future_cancel", Ret: "i32", Params: []string{"i64", "i32"}, Instance: true, Requires: concReq})
	}
	add("java/util/concurrent/CountDownLatch", "<init>", "(I)V", &Intrinsic{Sym: "jc_latch_new", Ret: "void", Params: []string{"i64", "i32"}, Instance: true, Requires: concReq})
	add("java/util/concurrent/CountDownLatch", "countDown", "()V", &Intrinsic{Sym: "jc_latch_countDown", Ret: "void", Params: []string{"i64"}, Instance: true, Requires: concReq})
	add("java/util/concurrent/CountDownLatch", "await", "()V", &Intrinsic{Sym: "jc_latch_await", Ret: "void", Params: []string{"i64"}, Instance: true, Requires: concReq})
	add("java/util/concurrent/CountDownLatch", "getCount", "()J", &Intrinsic{Sym: "jc_latch_getCount", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: concReq})

	// Classpath resources, Properties and ServiceLoader.
	resReq := []string{"java/lang/ClassLoader", "java/util/Properties", "java/util/ServiceLoader",
		"java/io/InputStream", "java/util/Set", "java/util/Iterator", "java/util/ArrayList"}
	propReq := []string{"java/util/Properties", "java/util/Hashtable", "java/io/InputStream",
		"java/util/Set", "java/util/Iterator"}
	rfp := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret,
			Params: append([]string{"i64"}, params...), Instance: true, Requires: propReq})
	}
	add("java/lang/Class", "getResourceAsStream", "(Ljava/lang/String;)Ljava/io/InputStream;", &Intrinsic{Sym: "jc_class_resource_stream", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: append(append([]string{}, resReq...), "java/net/URL", "java/net/URLClassLoader")})
	add("java/lang/Class", "getResource", "(Ljava/lang/String;)Ljava/net/URL;", &Intrinsic{Sym: "jc_class_getResource", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: append(append([]string{}, resReq...), "java/net/URL", "java/net/URLClassLoader")})

	// ClassLoader hierarchy, custom loaders and URLClassLoader.
	clReq := []string{"java/lang/ClassLoader", "java/security/SecureClassLoader",
		"java/net/URLClassLoader", "java/net/URL", "java/lang/Package", "[Ljava/lang/Package;", "java/lang/ClassNotFoundException",
		"java/lang/ClassFormatError", "java/lang/NoClassDefFoundError", "java/lang/LinkageError",
		"java/lang/SecurityException", "java/io/InputStream", "java/util/Enumeration",
		"jc/EntryEnum", "java/util/ArrayList", "java/net/URLStreamHandler"}
	cl := func(name, desc, sym, ret string, params ...string) {
		add("java/lang/ClassLoader", name, desc, &Intrinsic{Sym: sym, Ret: ret,
			Params: append([]string{"i64"}, params...), Instance: true, Requires: clReq})
	}
	clv := func(name, desc, sym, virt, ret string, params ...string) {
		add("java/lang/ClassLoader", name, desc, &Intrinsic{Sym: sym, VirtualSym: virt, Ret: ret,
			Params: append([]string{"i64"}, params...), Instance: true, Requires: clReq})
	}
	cls := func(name, desc, sym, ret string, params ...string) {
		add("java/lang/ClassLoader", name, desc, &Intrinsic{Sym: sym, Ret: ret, Params: params, Requires: clReq})
	}
	add("java/lang/ClassLoader", "<init>", "()V", &Intrinsic{Sym: "jc_classloader_init", Ret: "void", Params: []string{"i64"}, Instance: true, Requires: clReq})
	add("java/lang/ClassLoader", "<init>", "(Ljava/lang/ClassLoader;)V", &Intrinsic{Sym: "jc_classloader_init_parent", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Requires: clReq})
	add("java/lang/ClassLoader", "<init>", "(Ljava/lang/String;Ljava/lang/ClassLoader;)V", &Intrinsic{Sym: "jc_classloader_init_name", Ret: "void", Params: []string{"i64", "i64", "i64"}, Instance: true, Requires: clReq})
	cl("getParent", "()Ljava/lang/ClassLoader;", "jc_classloader_getParent", "i64")
	clv("getName", "()Ljava/lang/String;", "jc_classloader_getName", "jc_classloader_v_getName", "i64")
	clv("loadClass", "(Ljava/lang/String;)Ljava/lang/Class;", "jc_classloader_loadClass", "jc_classloader_v_loadClass", "i64", "i64")
	clv("loadClass", "(Ljava/lang/String;Z)Ljava/lang/Class;", "jc_classloader_loadClass2", "jc_classloader_v_loadClass2", "i64", "i64", "i32")
	cl("findLoadedClass", "(Ljava/lang/String;)Ljava/lang/Class;", "jc_classloader_findLoadedClass", "i64", "i64")
	clv("findClass", "(Ljava/lang/String;)Ljava/lang/Class;", "jc_classloader_findClass", "jc_classloader_v_findClass", "i64", "i64")
	cl("defineClass", "(Ljava/lang/String;[BII)Ljava/lang/Class;", "jc_classloader_defineClass", "i64", "i64", "i64", "i32", "i32")
	cl("defineClass", "(Ljava/lang/String;[BIILjava/security/ProtectionDomain;)Ljava/lang/Class;", "jc_classloader_defineClass_pd", "i64", "i64", "i64", "i32", "i32", "i64")
	cl("resolveClass", "(Ljava/lang/Class;)V", "", "void", "i64")
	clv("getResource", "(Ljava/lang/String;)Ljava/net/URL;", "jc_classloader_getResource", "jc_classloader_v_getResource", "i64", "i64")
	clv("getResourceAsStream", "(Ljava/lang/String;)Ljava/io/InputStream;", "jc_classloader_getResourceAsStream", "jc_classloader_v_getResourceAsStream", "i64", "i64")
	clv("getResources", "(Ljava/lang/String;)Ljava/util/Enumeration;", "jc_classloader_getResources", "jc_classloader_v_getResources", "i64", "i64")
	clv("findResource", "(Ljava/lang/String;)Ljava/net/URL;", "jc_classloader_findResource", "jc_classloader_v_findResource", "i64", "i64")
	clv("findResources", "(Ljava/lang/String;)Ljava/util/Enumeration;", "jc_classloader_findResources", "jc_classloader_v_findResources", "i64", "i64")
	add("java/lang/ClassLoader", "registerAsParallelCapable", "()Z", &Intrinsic{Sym: "jc_classloader_registerAsParallelCapable", Ret: "i32", CallerArg: true, Requires: clReq})
	cl("isRegisteredAsParallelCapable", "()Z", "jc_classloader_isParallelCapable", "i32")
	cl("definePackage", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/net/URL;)Ljava/lang/Package;", "jc_classloader_definePackage", "i64", "i64", "i64", "i64", "i64", "i64", "i64", "i64", "i64")
	cl("getPackage", "(Ljava/lang/String;)Ljava/lang/Package;", "jc_classloader_getDefinedPackage", "i64", "i64")
	cl("getDefinedPackage", "(Ljava/lang/String;)Ljava/lang/Package;", "jc_classloader_getDefinedPackage", "i64", "i64")
	cl("getDefinedPackages", "()[Ljava/lang/Package;", "jc_classloader_getDefinedPackages", "i64")
	cl("setSigners", "(Ljava/lang/Class;[Ljava/lang/Object;)V", "jc_classloader_setSigners", "void", "i64", "i64")
	add("java/lang/ClassLoader", "getPackages", "()[Ljava/lang/Package;", &Intrinsic{Sym: "jc_classloader_getDefinedPackages", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: clReq})
	cls("getSystemClassLoader", "()Ljava/lang/ClassLoader;", "jc_classloader_getSystem", "i64")
	cls("getPlatformClassLoader", "()Ljava/lang/ClassLoader;", "jc_classloader_getPlatform", "i64")
	cls("getSystemResource", "(Ljava/lang/String;)Ljava/net/URL;", "jc_classloader_getSystemResource", "i64", "i64")
	cls("getSystemResourceAsStream", "(Ljava/lang/String;)Ljava/io/InputStream;", "jc_classloader_getSystemResourceAsStream", "i64", "i64")
	cls("getSystemResources", "(Ljava/lang/String;)Ljava/util/Enumeration;", "jc_classloader_getSystemResources", "i64", "i64")
	// URLClassLoader constructors and accessors.
	urlCl := func(name, desc, sym, ret string, params ...string) {
		add("java/net/URLClassLoader", name, desc, &Intrinsic{Sym: sym, Ret: ret,
			Params: params, Instance: true, Requires: clReq})
	}
	urlCl("<init>", "([Ljava/net/URL;)V", "jc_urlclassloader_init", "void", "i64", "i64")
	urlCl("<init>", "([Ljava/net/URL;Ljava/lang/ClassLoader;)V", "jc_urlclassloader_init_parent", "void", "i64", "i64", "i64")
	urlCl("<init>", "([Ljava/net/URL;Ljava/lang/ClassLoader;Ljava/net/URLStreamHandlerFactory;)V", "jc_urlclassloader_init_factory", "void", "i64", "i64", "i64", "i64")
	urlCl("<init>", "(Ljava/lang/String;[Ljava/net/URL;Ljava/lang/ClassLoader;)V", "jc_urlclassloader_init_name", "void", "i64", "i64", "i64", "i64")
	urlCl("<init>", "(Ljava/lang/String;[Ljava/net/URL;Ljava/lang/ClassLoader;Ljava/net/URLStreamHandlerFactory;)V", "jc_urlclassloader_init_name_factory", "void", "i64", "i64", "i64", "i64", "i64")
	urlCl("getURLs", "()[Ljava/net/URL;", "jc_urlclassloader_getURLs", "i64", "i64")
	urlCl("close", "()V", "jc_urlclassloader_close", "void", "i64")
	add("java/net/URLClassLoader", "newInstance", "([Ljava/net/URL;)Ljava/net/URLClassLoader;", &Intrinsic{Sym: "jc_urlclassloader_newInstance", Ret: "i64", Params: []string{"i64"}, Requires: append(append([]string{}, clReq...), "[Ljava/net/URL;")})
	add("java/net/URLClassLoader", "newInstance", "([Ljava/net/URL;Ljava/lang/ClassLoader;)Ljava/net/URLClassLoader;", &Intrinsic{Sym: "jc_urlclassloader_newInstance_parent", Ret: "i64", Params: []string{"i64", "i64"}, Requires: append(append([]string{}, clReq...), "[Ljava/net/URL;")})
	rfp("java/util/Properties", "<init>", "()V", "jc_props_init", "void")
	rfp("java/util/Properties", "<init>", "(Ljava/util/Properties;)V", "jc_props_init_defaults", "void", "i64")
	rfp("java/util/Properties", "load", "(Ljava/io/InputStream;)V", "jc_props_load_stream", "void", "i64")
	add("java/util/Properties", "store", "(Ljava/io/OutputStream;Ljava/lang/String;)V",
		&Intrinsic{Sym: "jc_props_store_stream", Ret: "void", Params: []string{"i64", "i64", "i64"}, Instance: true, Requires: []string{"java/io/OutputStream"}})
	rfp("java/util/Properties", "getProperty", "(Ljava/lang/String;)Ljava/lang/String;", "jc_props_get", "i64", "i64")
	rfp("java/util/Properties", "getProperty", "(Ljava/lang/String;Ljava/lang/String;)Ljava/lang/String;", "jc_props_get_or", "i64", "i64", "i64")
	rfp("java/util/Properties", "setProperty", "(Ljava/lang/String;Ljava/lang/String;)Ljava/lang/Object;", "jc_props_set", "i64", "i64", "i64")
	rfp("java/util/Properties", "stringPropertyNames", "()Ljava/util/Set;", "jc_props_names", "i64")
	rfp("java/util/Properties", "size", "()I", "jc_props_size", "i32")
	rfp("java/util/Properties", "putAll", "(Ljava/util/Map;)V", "jc_map_put_all", "void", "i64")
	rfp("java/util/Properties", "isEmpty", "()Z", "jc_map_isEmpty", "i32")
	rfp("java/util/Properties", "containsKey", "(Ljava/lang/Object;)Z", "jc_map_contains", "i32", "i64")
	rfp("java/util/Properties", "get", "(Ljava/lang/Object;)Ljava/lang/Object;", "jc_map_get", "i64", "i64")
	rfp("java/util/Properties", "put", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;", "jc_map_put", "i64", "i64", "i64")
	rfp("java/util/Properties", "clear", "()V", "jc_map_clear", "void")
	rfp("java/util/Properties", "toString", "()Ljava/lang/String;", "jc_map_to_string", "i64")
	// Providers are instantiated through the reflection table, so the reflect
	// classes must be present even if the program uses no reflection API.
	serviceReq := append(append([]string{}, resReq...), "java/lang/reflect/Method",
		"java/lang/reflect/Field", "java/lang/reflect/Constructor",
		"java/lang/ReflectiveOperationException", "java/lang/InstantiationException",
		"java/util/ServiceConfigurationError")
	add("java/util/ServiceLoader", "load", "(Ljava/lang/Class;)Ljava/util/ServiceLoader;", &Intrinsic{Sym: "jc_service_load_caller", Ret: "i64", Params: []string{"i64"}, Requires: serviceReq, CallerArg: true})
	add("java/util/ServiceLoader", "load", "(Ljava/lang/Class;Ljava/lang/ClassLoader;)Ljava/util/ServiceLoader;", &Intrinsic{Sym: "jc_service_load_loader_caller", Ret: "i64", Params: []string{"i64", "i64"}, Requires: serviceReq, CallerArg: true})
	add("java/util/ServiceLoader", "load", "(Ljava/lang/ModuleLayer;Ljava/lang/Class;)Ljava/util/ServiceLoader;", &Intrinsic{Sym: "jc_service_load_layer_caller", Ret: "i64", Params: []string{"i64", "i64"}, Requires: append(append([]string{}, serviceReq...), "java/lang/ModuleLayer"), CallerArg: true})
	add("java/util/ServiceLoader", "load", "(Ljava/lang/ModuleLayer;Ljava/lang/Class;Ljava/lang/ClassLoader;)Ljava/util/ServiceLoader;", &Intrinsic{Sym: "jc_service_load_layer_loader_caller", Ret: "i64", Params: []string{"i64", "i64", "i64"}, Requires: append(append([]string{}, serviceReq...), "java/lang/ModuleLayer"), CallerArg: true})
	add("java/util/ServiceLoader", "loadInstalled", "(Ljava/lang/Class;)Ljava/util/ServiceLoader;", &Intrinsic{Sym: "jc_service_load_caller", Ret: "i64", Params: []string{"i64"}, Requires: serviceReq, CallerArg: true})
	add("java/util/ServiceLoader", "findFirst", "()Ljava/util/Optional;", &Intrinsic{Sym: "jc_service_findFirst", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: append(append([]string{}, serviceReq...), "java/util/Optional")})
	add("java/util/ServiceLoader", "reload", "()V", &Intrinsic{Sym: "jc_service_reload", Ret: "void", Params: []string{"i64"}, Instance: true, Requires: serviceReq})
	rfp("java/util/ServiceLoader", "iterator", "()Ljava/util/Iterator;", "jc_service_iterator", "i64")

	// JPMS modules, layers and descriptors.
	modReq := []string{
		"java/lang/Module", "java/lang/module/ModuleDescriptor",
		"java/lang/module/ModuleDescriptor$Requires", "java/lang/module/ModuleDescriptor$Exports",
		"java/lang/module/ModuleDescriptor$Opens", "java/lang/module/ModuleDescriptor$Provides",
		"java/lang/module/ModuleDescriptor$Version",
		"java/lang/module/ModuleDescriptor$Modifier",
		"java/lang/module/ModuleDescriptor$Requires$Modifier",
		"java/lang/module/ModuleDescriptor$Exports$Modifier",
		"java/lang/module/ModuleDescriptor$Opens$Modifier",
		"java/lang/ModuleLayer", "java/lang/ModuleLayer$Controller",
		"java/lang/module/Configuration", "java/lang/module/ResolvedModule",
		"java/lang/module/ModuleReference", "java/lang/module/ModuleFinder",
		"jc/ModuleFinderImpl", "java/lang/ClassLoader", "java/lang/Class",
		"java/lang/String", "java/util/ArrayList", "java/util/HashSet",
		"java/util/HashMap", "java/util/Set", "java/util/List",
		"java/util/Optional", "java/lang/IllegalArgumentException",
		"java/lang/Boolean", "java/lang/Integer", "java/lang/Long",
		"java/lang/StringBuilder", "java/lang/Iterable", "java/util/Collection",
		"java/util/Iterator", "java/util/Map", "java/util/Map$Entry",
		"java/util/NoSuchElementException",
		"java/net/URL", "java/net/URLClassLoader", "[Ljava/net/URL;",
		"[Ljava/lang/module/ModuleFinder;", "[Ljava/nio/file/Path;",
		"[Ljava/lang/Object;", "[Ljava/lang/String;",
	}
	modInst := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret,
			Params: append([]string{"i64"}, params...), Instance: true, Requires: modReq})
	}
	add("java/lang/Class", "getModule", "()Ljava/lang/Module;", &Intrinsic{Sym: "jc_class_getModule", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: modReq})
	add("java/lang/ClassLoader", "getUnnamedModule", "()Ljava/lang/Module;", &Intrinsic{Sym: "jc_classloader_getUnnamedModule", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: modReq})
	modInst("java/lang/Module", "isUnnamed", "()Z", "jc_module_isUnnamed", "i32")
	modInst("java/lang/Module", "isNamed", "()Z", "jc_module_isNamed", "i32")
	modInst("java/lang/Module", "getName", "()Ljava/lang/String;", "jc_module_getName", "i64")
	modInst("java/lang/Module", "getClassLoader", "()Ljava/lang/ClassLoader;", "jc_module_getClassLoader", "i64")
	modInst("java/lang/Module", "getDescriptor", "()Ljava/lang/module/ModuleDescriptor;", "jc_module_getDescriptor", "i64")
	modInst("java/lang/Module", "getLayer", "()Ljava/lang/ModuleLayer;", "jc_module_getLayer", "i64")
	modInst("java/lang/Module", "canRead", "(Ljava/lang/Module;)Z", "jc_module_canRead", "i32", "i64")
	modInst("java/lang/Module", "canUse", "(Ljava/lang/Class;)Z", "jc_module_canUse", "i32", "i64")
	modInst("java/lang/Module", "isExported", "(Ljava/lang/String;)Z", "jc_module_isExported1", "i32", "i64")
	modInst("java/lang/Module", "isExported", "(Ljava/lang/String;Ljava/lang/Module;)Z", "jc_module_isExported2", "i32", "i64", "i64")
	modInst("java/lang/Module", "isOpen", "(Ljava/lang/String;)Z", "jc_module_isOpen1", "i32", "i64")
	modInst("java/lang/Module", "isOpen", "(Ljava/lang/String;Ljava/lang/Module;)Z", "jc_module_isOpen2", "i32", "i64", "i64")
	modInst("java/lang/Module", "getPackages", "()Ljava/util/Set;", "jc_module_getPackages", "i64")
	modInst("java/lang/Module", "getResourceAsStream", "(Ljava/lang/String;)Ljava/io/InputStream;", "jc_module_getResourceAsStream", "i64", "i64")
	modInst("java/lang/Module", "toString", "()Ljava/lang/String;", "jc_module_toString", "i64")
	modInst("java/lang/Module", "equals", "(Ljava/lang/Object;)Z", "jc_module_equals", "i32", "i64")
	modInst("java/lang/Module", "hashCode", "()I", "jc_module_hashCode", "i32")
	modInst("java/lang/Module", "addReads", "(Ljava/lang/Module;)Ljava/lang/Module;", "jc_module_addReads", "i64", "i64")
	modInst("java/lang/Module", "addExports", "(Ljava/lang/String;Ljava/lang/Module;)Ljava/lang/Module;", "jc_module_addExports", "i64", "i64", "i64")
	modInst("java/lang/Module", "addOpens", "(Ljava/lang/String;Ljava/lang/Module;)Ljava/lang/Module;", "jc_module_addOpens", "i64", "i64", "i64")
	modInst("java/lang/Module", "addUses", "(Ljava/lang/Class;)Ljava/lang/Module;", "jc_module_addUses", "i64", "i64")
	add("java/lang/Module", "getAnnotation", "(Ljava/lang/Class;)Ljava/lang/annotation/Annotation;", &Intrinsic{Sym: "jc_null_obj", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: modReq})
	add("java/lang/Module", "isAnnotationPresent", "(Ljava/lang/Class;)Z", &Intrinsic{Sym: "jc_false", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true, Requires: modReq})

	modInst("java/lang/module/ModuleDescriptor", "name", "()Ljava/lang/String;", "jc_md_name", "i64")
	modInst("java/lang/module/ModuleDescriptor", "modifiers", "()Ljava/util/Set;", "jc_md_modifiers", "i64")
	modInst("java/lang/module/ModuleDescriptor", "isOpen", "()Z", "jc_md_isOpen", "i32")
	modInst("java/lang/module/ModuleDescriptor", "isAutomatic", "()Z", "jc_md_isAutomatic", "i32")
	modInst("java/lang/module/ModuleDescriptor", "requires", "()Ljava/util/Set;", "jc_md_requires", "i64")
	modInst("java/lang/module/ModuleDescriptor", "exports", "()Ljava/util/Set;", "jc_md_exports", "i64")
	modInst("java/lang/module/ModuleDescriptor", "opens", "()Ljava/util/Set;", "jc_md_opens", "i64")
	modInst("java/lang/module/ModuleDescriptor", "uses", "()Ljava/util/Set;", "jc_md_uses", "i64")
	modInst("java/lang/module/ModuleDescriptor", "provides", "()Ljava/util/Set;", "jc_md_provides", "i64")
	modInst("java/lang/module/ModuleDescriptor", "version", "()Ljava/util/Optional;", "jc_md_version", "i64")
	modInst("java/lang/module/ModuleDescriptor", "rawVersion", "()Ljava/util/Optional;", "jc_md_rawVersion", "i64")
	modInst("java/lang/module/ModuleDescriptor", "mainClass", "()Ljava/util/Optional;", "jc_md_mainClass", "i64")
	modInst("java/lang/module/ModuleDescriptor", "packages", "()Ljava/util/Set;", "jc_md_packages", "i64")
	modInst("java/lang/module/ModuleDescriptor", "toNameAndVersion", "()Ljava/lang/String;", "jc_md_toNameAndVersion", "i64")
	modInst("java/lang/module/ModuleDescriptor", "toString", "()Ljava/lang/String;", "jc_md_toString", "i64")
	modInst("java/lang/module/ModuleDescriptor", "equals", "(Ljava/lang/Object;)Z", "jc_md_equals", "i32", "i64")
	modInst("java/lang/module/ModuleDescriptor", "hashCode", "()I", "jc_md_hashCode", "i32")
	modInst("java/lang/module/ModuleDescriptor", "compareTo", "(Ljava/lang/module/ModuleDescriptor;)I", "jc_md_compareTo", "i32", "i64")
	modInst("java/lang/module/ModuleDescriptor", "compareTo", "(Ljava/lang/Object;)I", "jc_md_compareTo", "i32", "i64")
	add("java/lang/module/ModuleDescriptor", "newModule", "(Ljava/lang/String;)Ljava/lang/module/ModuleDescriptor$Builder;", &Intrinsic{Sym: "jc_unsupported_obj", Ret: "i64", Params: []string{"i64"}, Requires: modReq})
	add("java/lang/module/ModuleDescriptor", "newModule", "(Ljava/lang/String;Ljava/util/Set;)Ljava/lang/module/ModuleDescriptor$Builder;", &Intrinsic{Sym: "jc_unsupported_obj", Ret: "i64", Params: []string{"i64", "i64"}, Requires: modReq})
	add("java/lang/module/ModuleDescriptor", "newOpenModule", "(Ljava/lang/String;)Ljava/lang/module/ModuleDescriptor$Builder;", &Intrinsic{Sym: "jc_unsupported_obj", Ret: "i64", Params: []string{"i64"}, Requires: modReq})
	add("java/lang/module/ModuleDescriptor", "newAutomaticModule", "(Ljava/lang/String;)Ljava/lang/module/ModuleDescriptor$Builder;", &Intrinsic{Sym: "jc_unsupported_obj", Ret: "i64", Params: []string{"i64"}, Requires: modReq})
	add("java/lang/module/ModuleDescriptor", "read", "(Ljava/io/InputStream;)Ljava/lang/module/ModuleDescriptor;", &Intrinsic{Sym: "jc_unsupported_obj", Ret: "i64", Params: []string{"i64"}, Requires: append(append([]string{}, modReq...), "java/io/InputStream")})

	modInst("java/lang/module/ModuleDescriptor$Requires", "name", "()Ljava/lang/String;", "jc_mdr_name", "i64")
	modInst("java/lang/module/ModuleDescriptor$Requires", "modifiers", "()Ljava/util/Set;", "jc_mdr_modifiers", "i64")
	modInst("java/lang/module/ModuleDescriptor$Requires", "compiledVersion", "()Ljava/util/Optional;", "jc_mdr_compiledVersion", "i64")
	modInst("java/lang/module/ModuleDescriptor$Requires", "rawCompiledVersion", "()Ljava/util/Optional;", "jc_mdr_rawCompiledVersion", "i64")
	modInst("java/lang/module/ModuleDescriptor$Requires", "toString", "()Ljava/lang/String;", "jc_mdr_toString", "i64")
	modInst("java/lang/module/ModuleDescriptor$Requires", "equals", "(Ljava/lang/Object;)Z", "jc_mdr_equals", "i32", "i64")
	modInst("java/lang/module/ModuleDescriptor$Requires", "hashCode", "()I", "jc_mdr_hashCode", "i32")
	modInst("java/lang/module/ModuleDescriptor$Requires", "compareTo", "(Ljava/lang/module/ModuleDescriptor$Requires;)I", "jc_mdr_compareTo", "i32", "i64")
	modInst("java/lang/module/ModuleDescriptor$Requires", "compareTo", "(Ljava/lang/Object;)I", "jc_mdr_compareTo", "i32", "i64")

	for _, group := range []struct{ cls, prefix string }{
		{"java/lang/module/ModuleDescriptor$Exports", "mde"},
		{"java/lang/module/ModuleDescriptor$Opens", "mdo"},
	} {
		modInst(group.cls, "source", "()Ljava/lang/String;", "jc_"+group.prefix+"_source", "i64")
		modInst(group.cls, "targets", "()Ljava/util/Set;", "jc_"+group.prefix+"_targets", "i64")
		modInst(group.cls, "isQualified", "()Z", "jc_"+group.prefix+"_isQualified", "i32")
		modInst(group.cls, "modifiers", "()Ljava/util/Set;", "jc_"+group.prefix+"_modifiers", "i64")
		modInst(group.cls, "toString", "()Ljava/lang/String;", "jc_"+group.prefix+"_toString", "i64")
		modInst(group.cls, "equals", "(Ljava/lang/Object;)Z", "jc_"+group.prefix+"_equals", "i32", "i64")
		modInst(group.cls, "hashCode", "()I", "jc_"+group.prefix+"_hashCode", "i32")
		modInst(group.cls, "compareTo", "(Ljava/lang/Object;)I", "jc_"+group.prefix+"_compareTo", "i32", "i64")
		modInst(group.cls, "compareTo", "(L"+group.cls+";)I", "jc_"+group.prefix+"_compareTo", "i32", "i64")
	}
	modInst("java/lang/module/ModuleDescriptor$Provides", "service", "()Ljava/lang/String;", "jc_mdp_service", "i64")
	modInst("java/lang/module/ModuleDescriptor$Provides", "providers", "()Ljava/util/List;", "jc_mdp_providers", "i64")
	modInst("java/lang/module/ModuleDescriptor$Provides", "toString", "()Ljava/lang/String;", "jc_mdp_toString", "i64")
	modInst("java/lang/module/ModuleDescriptor$Provides", "equals", "(Ljava/lang/Object;)Z", "jc_mdp_equals", "i32", "i64")
	modInst("java/lang/module/ModuleDescriptor$Provides", "hashCode", "()I", "jc_mdp_hashCode", "i32")
	modInst("java/lang/module/ModuleDescriptor$Provides", "compareTo", "(Ljava/lang/module/ModuleDescriptor$Provides;)I", "jc_mdp_compareTo", "i32", "i64")
	modInst("java/lang/module/ModuleDescriptor$Provides", "compareTo", "(Ljava/lang/Object;)I", "jc_mdp_compareTo", "i32", "i64")

	add("java/lang/module/ModuleDescriptor$Version", "parse", "(Ljava/lang/String;)Ljava/lang/module/ModuleDescriptor$Version;", &Intrinsic{Sym: "jc_mdver_parse", Ret: "i64", Params: []string{"i64"}, Requires: modReq})
	modInst("java/lang/module/ModuleDescriptor$Version", "toString", "()Ljava/lang/String;", "jc_mdver_toString", "i64")
	modInst("java/lang/module/ModuleDescriptor$Version", "equals", "(Ljava/lang/Object;)Z", "jc_mdver_equals", "i32", "i64")
	modInst("java/lang/module/ModuleDescriptor$Version", "hashCode", "()I", "jc_mdver_hashCode", "i32")
	modInst("java/lang/module/ModuleDescriptor$Version", "compareTo", "(Ljava/lang/module/ModuleDescriptor$Version;)I", "jc_mdver_compareTo", "i32", "i64")
	modInst("java/lang/module/ModuleDescriptor$Version", "compareTo", "(Ljava/lang/Object;)I", "jc_mdver_compareTo", "i32", "i64")

	for _, e := range []struct{ cls, kind, names string }{
		{"java/lang/module/ModuleDescriptor$Modifier", "0", "OPEN,AUTOMATIC,SYNTHETIC,MANDATED"},
		{"java/lang/module/ModuleDescriptor$Requires$Modifier", "1", "TRANSITIVE,STATIC,SYNTHETIC,MANDATED"},
		{"java/lang/module/ModuleDescriptor$Exports$Modifier", "2", "SYNTHETIC,MANDATED"},
		{"java/lang/module/ModuleDescriptor$Opens$Modifier", "3", "SYNTHETIC,MANDATED"},
	} {
		prefixes := []string{"mdmod_", "mdreq_", "mdexp_", "mdopen_"}
		for i, n := range strings.Split(e.names, ",") {
			staticKinds[e.cls+"."+n] = prefixes[atoiSimple(e.kind)] + fmt.Sprint(i)
		}
	}

	add("java/lang/ModuleLayer", "boot", "()Ljava/lang/ModuleLayer;", &Intrinsic{Sym: "jc_layer_boot", Ret: "i64", Requires: modReq})
	add("java/lang/ModuleLayer", "empty", "()Ljava/lang/ModuleLayer;", &Intrinsic{Sym: "jc_layer_empty", Ret: "i64", Requires: modReq})
	modInst("java/lang/ModuleLayer", "configuration", "()Ljava/lang/module/Configuration;", "jc_layer_configuration", "i64")
	modInst("java/lang/ModuleLayer", "parents", "()Ljava/util/List;", "jc_layer_parents", "i64")
	modInst("java/lang/ModuleLayer", "modules", "()Ljava/util/Set;", "jc_layer_modules", "i64")
	modInst("java/lang/ModuleLayer", "findModule", "(Ljava/lang/String;)Ljava/util/Optional;", "jc_layer_findModule", "i64", "i64")
	modInst("java/lang/ModuleLayer", "findLoader", "(Ljava/lang/String;)Ljava/lang/ClassLoader;", "jc_layer_findLoader", "i64", "i64")
	modInst("java/lang/ModuleLayer", "toString", "()Ljava/lang/String;", "jc_layer_toString", "i64")
	modInst("java/lang/ModuleLayer", "defineModulesWithOneLoader", "(Ljava/lang/module/Configuration;Ljava/lang/ClassLoader;)Ljava/lang/ModuleLayer;", "jc_layer_define_one", "i64", "i64", "i64")
	modInst("java/lang/ModuleLayer", "defineModulesWithManyLoaders", "(Ljava/lang/module/Configuration;Ljava/lang/ClassLoader;)Ljava/lang/ModuleLayer;", "jc_layer_define_many", "i64", "i64", "i64")
	add("java/lang/ModuleLayer", "defineModulesWithOneLoader", "(Ljava/lang/module/Configuration;Ljava/util/List;Ljava/lang/ClassLoader;)Ljava/lang/ModuleLayer$Controller;", &Intrinsic{Sym: "jc_layer_define_one_static", Ret: "i64", Params: []string{"i64", "i64", "i64"}, Requires: modReq})
	add("java/lang/ModuleLayer", "defineModulesWithManyLoaders", "(Ljava/lang/module/Configuration;Ljava/util/List;Ljava/lang/ClassLoader;)Ljava/lang/ModuleLayer$Controller;", &Intrinsic{Sym: "jc_layer_define_many_static", Ret: "i64", Params: []string{"i64", "i64", "i64"}, Requires: modReq})
	modInst("java/lang/ModuleLayer$Controller", "layer", "()Ljava/lang/ModuleLayer;", "jc_layer_controller_layer", "i64")
	modInst("java/lang/ModuleLayer$Controller", "addReads", "(Ljava/lang/Module;Ljava/lang/Module;)Ljava/lang/ModuleLayer$Controller;", "jc_layer_controller_addReads", "i64", "i64", "i64")
	modInst("java/lang/ModuleLayer$Controller", "addExports", "(Ljava/lang/Module;Ljava/lang/String;Ljava/lang/Module;)Ljava/lang/ModuleLayer$Controller;", "jc_layer_controller_addExports", "i64", "i64", "i64", "i64")
	modInst("java/lang/ModuleLayer$Controller", "addOpens", "(Ljava/lang/Module;Ljava/lang/String;Ljava/lang/Module;)Ljava/lang/ModuleLayer$Controller;", "jc_layer_controller_addOpens", "i64", "i64", "i64", "i64")

	add("java/lang/module/Configuration", "empty", "()Ljava/lang/module/Configuration;", &Intrinsic{Sym: "jc_config_empty", Ret: "i64", Requires: modReq})
	add("java/lang/module/Configuration", "resolve", "(Ljava/lang/module/ModuleFinder;Ljava/util/List;Ljava/lang/module/ModuleFinder;Ljava/util/Collection;)Ljava/lang/module/Configuration;", &Intrinsic{Sym: "jc_config_resolve4", Ret: "i64", Params: []string{"i64", "i64", "i64", "i64"}, Requires: modReq})
	add("java/lang/module/Configuration", "resolveAndBind", "(Ljava/lang/module/ModuleFinder;Ljava/util/List;Ljava/lang/module/ModuleFinder;Ljava/util/Collection;)Ljava/lang/module/Configuration;", &Intrinsic{Sym: "jc_config_resolve_and_bind4", Ret: "i64", Params: []string{"i64", "i64", "i64", "i64"}, Requires: modReq})
	modInst("java/lang/module/Configuration", "resolve", "(Ljava/lang/module/ModuleFinder;Ljava/lang/module/ModuleFinder;Ljava/util/Collection;)Ljava/lang/module/Configuration;", "jc_config_resolve3", "i64", "i64", "i64")
	modInst("java/lang/module/Configuration", "resolveAndBind", "(Ljava/lang/module/ModuleFinder;Ljava/lang/module/ModuleFinder;Ljava/util/Collection;)Ljava/lang/module/Configuration;", "jc_config_resolve_and_bind3", "i64", "i64", "i64")
	modInst("java/lang/module/Configuration", "parents", "()Ljava/util/List;", "jc_config_parents", "i64")
	modInst("java/lang/module/Configuration", "modules", "()Ljava/util/Set;", "jc_config_modules", "i64")
	modInst("java/lang/module/Configuration", "findModule", "(Ljava/lang/String;)Ljava/util/Optional;", "jc_config_findModule", "i64", "i64")
	modInst("java/lang/module/Configuration", "toString", "()Ljava/lang/String;", "jc_config_toString", "i64")

	modInst("java/lang/module/ResolvedModule", "configuration", "()Ljava/lang/module/Configuration;", "jc_rm_configuration", "i64")
	modInst("java/lang/module/ResolvedModule", "reference", "()Ljava/lang/module/ModuleReference;", "jc_rm_reference", "i64")
	modInst("java/lang/module/ResolvedModule", "name", "()Ljava/lang/String;", "jc_rm_name", "i64")
	modInst("java/lang/module/ResolvedModule", "reads", "()Ljava/util/Set;", "jc_rm_reads", "i64")
	modInst("java/lang/module/ResolvedModule", "toString", "()Ljava/lang/String;", "jc_rm_toString", "i64")
	modInst("java/lang/module/ResolvedModule", "equals", "(Ljava/lang/Object;)Z", "jc_rm_equals", "i32", "i64")
	modInst("java/lang/module/ResolvedModule", "hashCode", "()I", "jc_rm_hashCode", "i32")
	modInst("java/lang/module/ModuleReference", "descriptor", "()Ljava/lang/module/ModuleDescriptor;", "jc_mref_descriptor", "i64")
	modInst("java/lang/module/ModuleReference", "location", "()Ljava/util/Optional;", "jc_mref_location", "i64")
	modInst("java/lang/module/ModuleReference", "toString", "()Ljava/lang/String;", "jc_mref_toString", "i64")

	add("java/lang/module/ModuleFinder", "ofSystem", "()Ljava/lang/module/ModuleFinder;", &Intrinsic{Sym: "jc_mf_ofSystem", Ret: "i64", Requires: modReq})
	add("java/lang/module/ModuleFinder", "of", "([Ljava/nio/file/Path;)Ljava/lang/module/ModuleFinder;", &Intrinsic{Sym: "jc_mf_of", Ret: "i64", Params: []string{"i64"}, Requires: modReq})
	add("java/lang/module/ModuleFinder", "of", "([Ljava/lang/String;)Ljava/lang/module/ModuleFinder;", &Intrinsic{Sym: "jc_module_finder_of_strings", Ret: "i64", Params: []string{"i64"}, Requires: modReq})
	add("java/lang/module/ModuleFinder", "compose", "([Ljava/lang/module/ModuleFinder;)Ljava/lang/module/ModuleFinder;", &Intrinsic{Sym: "jc_mf_compose", Ret: "i64", Params: []string{"i64"}, Requires: modReq})
	add("java/lang/module/ModuleFinder", "find", "(Ljava/lang/String;)Ljava/util/Optional;", &Intrinsic{Sym: "jc_mf_find", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: modReq})
	add("java/lang/module/ModuleFinder", "findAll", "()Ljava/util/Set;", &Intrinsic{Sym: "jc_mf_findAll", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: modReq})
	add("jc/ModuleFinderImpl", "find", "(Ljava/lang/String;)Ljava/util/Optional;", &Intrinsic{Sym: "jc_mf_find", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: modReq})
	add("jc/ModuleFinderImpl", "findAll", "()Ljava/util/Set;", &Intrinsic{Sym: "jc_mf_findAll", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: modReq})

	// java.util.Arrays helpers and Collections min/max.
	for _, e := range []struct{ desc, sym string }{
		{"([Ljava/lang/Object;)Ljava/lang/String;", "jc_arrays_to_string_obj"},
		{"([I)Ljava/lang/String;", "jc_arrays_to_string_int"},
		{"([J)Ljava/lang/String;", "jc_arrays_to_string_long"},
		{"([C)Ljava/lang/String;", "jc_arrays_to_string_char"},
		{"([B)Ljava/lang/String;", "jc_arrays_to_string_byte"},
		{"([S)Ljava/lang/String;", "jc_arrays_to_string_short"},
		{"([Z)Ljava/lang/String;", "jc_arrays_to_string_boolean"},
		{"([D)Ljava/lang/String;", "jc_arrays_to_string_double"},
		{"([F)Ljava/lang/String;", "jc_arrays_to_string_float"},
	} {
		add("java/util/Arrays", "toString", e.desc, &Intrinsic{Sym: e.sym, Ret: "i64", Params: []string{"i64"}, Requires: []string{"java/lang/StringBuilder"}})
	}
	add("java/util/Arrays", "asList", "([Ljava/lang/Object;)Ljava/util/List;", &Intrinsic{Sym: "jc_arrays_as_list", Ret: "i64", Params: []string{"i64"}, Requires: []string{"java/util/ArrayList"}})
	for _, e := range []struct{ desc string }{
		{"([Ljava/lang/Object;I)[Ljava/lang/Object;"},
		{"([II)[I"},
		{"([JI)[J"},
		{"([CI)[C"},
		{"([BI)[B"},
		{"([SI)[S"},
		{"([ZI)[Z"},
		{"([DI)[D"},
		{"([FI)[F"},
	} {
		add("java/util/Arrays", "copyOf", e.desc, &Intrinsic{Sym: "jc_arrays_copy_of", Ret: "i64", Params: []string{"i64", "i32"}})
	}
	for _, e := range []struct{ desc string }{
		{"([Ljava/lang/Object;II)[Ljava/lang/Object;"},
		{"([III)[I"},
		{"([JII)[J"},
		{"([CII)[C"},
		{"([BII)[B"},
	} {
		add("java/util/Arrays", "copyOfRange", e.desc, &Intrinsic{Sym: "jc_arrays_copy_of_range", Ret: "i64", Params: []string{"i64", "i32", "i32"}})
	}
	minmaxReq := []string{"java/util/Comparator"}
	add("java/util/Collections", "min", "(Ljava/util/Collection;)Ljava/lang/Object;", &Intrinsic{Sym: "jc_collections_min", Ret: "i64", Params: []string{"i64"}, Requires: minmaxReq})
	add("java/util/Collections", "max", "(Ljava/util/Collection;)Ljava/lang/Object;", &Intrinsic{Sym: "jc_collections_max", Ret: "i64", Params: []string{"i64"}, Requires: minmaxReq})
	add("java/util/Collections", "min", "(Ljava/util/Collection;Ljava/util/Comparator;)Ljava/lang/Object;", &Intrinsic{Sym: "jc_collections_min_cmp", Ret: "i64", Params: []string{"i64", "i64"}, Requires: minmaxReq})
	add("java/util/Collections", "max", "(Ljava/util/Collection;Ljava/util/Comparator;)Ljava/lang/Object;", &Intrinsic{Sym: "jc_collections_max_cmp", Ret: "i64", Params: []string{"i64", "i64"}, Requires: minmaxReq})

	// Math and Integer/Long exact arithmetic.
	for _, mowner := range []string{"java/lang/Math", "java/lang/StrictMath"} {
		add(mowner, "floorMod", "(II)I", &Intrinsic{Sym: "jc_math_floorMod_i", Ret: "i32", Params: []string{"i32", "i32"}})
		add(mowner, "floorMod", "(JJ)J", &Intrinsic{Sym: "jc_math_floorMod_l", Ret: "i64", Params: []string{"i64", "i64"}})
		add(mowner, "floorDiv", "(II)I", &Intrinsic{Sym: "jc_math_floorDiv_i", Ret: "i32", Params: []string{"i32", "i32"}})
		add(mowner, "addExact", "(II)I", &Intrinsic{Sym: "jc_math_addExact_i", Ret: "i32", Params: []string{"i32", "i32"}, Requires: []string{"java/lang/ArithmeticException"}})
		add(mowner, "multiplyExact", "(II)I", &Intrinsic{Sym: "jc_math_multiplyExact_i", Ret: "i32", Params: []string{"i32", "i32"}, Requires: []string{"java/lang/ArithmeticException"}})
		add(mowner, "toIntExact", "(J)I", &Intrinsic{Sym: "jc_math_toIntExact", Ret: "i32", Params: []string{"i64"}, Requires: []string{"java/lang/ArithmeticException"}})
	}
	add("java/lang/Integer", "sum", "(II)I", &Intrinsic{Sym: "jc_math_sum_i", Ret: "i32", Params: []string{"i32", "i32"}})
	add("java/lang/Long", "sum", "(JJ)J", &Intrinsic{Sym: "jc_math_sum_l", Ret: "i64", Params: []string{"i64", "i64"}})
	add("java/lang/Long", "hashCode", "(J)I", &Intrinsic{Sym: "jc_long_hashCode", Ret: "i32", Params: []string{"i64"}})

	// java.util.Objects
	add("java/util/Objects", "requireNonNull", "(Ljava/lang/Object;)Ljava/lang/Object;", &Intrinsic{Sym: "jc_require_nonnull", Ret: "i64", Params: []string{"i64"}})
	add("java/util/Objects", "requireNonNull", "(Ljava/lang/Object;Ljava/lang/String;)Ljava/lang/Object;", &Intrinsic{Sym: "jc_require_nonnull", Ret: "i64", Params: []string{"i64", "i64"}})
	add("java/util/Objects", "isNull", "(Ljava/lang/Object;)Z", &Intrinsic{Sym: "jc_obj_isnull", Ret: "i32", Params: []string{"i64"}})
	add("java/util/Objects", "nonNull", "(Ljava/lang/Object;)Z", &Intrinsic{Sym: "jc_obj_nonnull", Ret: "i32", Params: []string{"i64"}})
	add("java/util/Objects", "equals", "(Ljava/lang/Object;Ljava/lang/Object;)Z", &Intrinsic{Sym: "jc_obj_equals", Ret: "i32", Params: []string{"i64", "i64"}})
	add("java/util/Objects", "hash", "([Ljava/lang/Object;)I", &Intrinsic{Sym: "jc_objects_hash", Ret: "i32", Params: []string{"i64"}, Requires: []string{"[Ljava/lang/Object;"}})

	// java.io.File
	add("java/io/File", "<init>", "(Ljava/lang/String;)V", &Intrinsic{Sym: "jc_file_init_str", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
	add("java/io/File", "<init>", "(Ljava/lang/String;Ljava/lang/String;)V", &Intrinsic{Sym: "jc_file_init_parent_str", Ret: "void", Params: []string{"i64", "i64", "i64"}, Instance: true})
	add("java/io/File", "<init>", "(Ljava/io/File;Ljava/lang/String;)V", &Intrinsic{Sym: "jc_file_init_parent", Ret: "void", Params: []string{"i64", "i64", "i64"}, Instance: true})
	add("java/io/File", "getName", "()Ljava/lang/String;", &Intrinsic{Sym: "jc_file_getName", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/io/File", "getPath", "()Ljava/lang/String;", &Intrinsic{Sym: "jc_file_getPath", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/io/File", "toString", "()Ljava/lang/String;", &Intrinsic{Sym: "jc_file_toString", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/io/File", "getAbsolutePath", "()Ljava/lang/String;", &Intrinsic{Sym: "jc_file_getAbsolutePath", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/io/File", "getCanonicalPath", "()Ljava/lang/String;", &Intrinsic{Sym: "jc_file_getCanonicalPath", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: []string{"java/io/IOException"}})
	add("java/io/File", "getParent", "()Ljava/lang/String;", &Intrinsic{Sym: "jc_file_getParent", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/io/File", "getParentFile", "()Ljava/io/File;", &Intrinsic{Sym: "jc_file_getParentFile", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/io/File", "getAbsoluteFile", "()Ljava/io/File;", &Intrinsic{Sym: "jc_file_getAbsoluteFile", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/io/File", "getCanonicalFile", "()Ljava/io/File;", &Intrinsic{Sym: "jc_file_getCanonicalFile", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: []string{"java/io/IOException"}})
	add("java/io/File", "exists", "()Z", &Intrinsic{Sym: "jc_file_exists", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/io/File", "isFile", "()Z", &Intrinsic{Sym: "jc_file_isFile", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/io/File", "isDirectory", "()Z", &Intrinsic{Sym: "jc_file_isDirectory", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/io/File", "isHidden", "()Z", &Intrinsic{Sym: "jc_file_isHidden", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/io/File", "canRead", "()Z", &Intrinsic{Sym: "jc_file_canRead", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/io/File", "canWrite", "()Z", &Intrinsic{Sym: "jc_file_canWrite", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/io/File", "canExecute", "()Z", &Intrinsic{Sym: "jc_file_canExecute", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/io/File", "length", "()J", &Intrinsic{Sym: "jc_file_length", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/io/File", "lastModified", "()J", &Intrinsic{Sym: "jc_file_lastModified", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/io/File", "setLastModified", "(J)Z", &Intrinsic{Sym: "jc_file_setLastModified", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})
	add("java/io/File", "mkdir", "()Z", &Intrinsic{Sym: "jc_file_mkdir", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/io/File", "mkdirs", "()Z", &Intrinsic{Sym: "jc_file_mkdirs", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/io/File", "delete", "()Z", &Intrinsic{Sym: "jc_file_delete", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/io/File", "createNewFile", "()Z", &Intrinsic{Sym: "jc_file_createNewFile", Ret: "i32", Params: []string{"i64"}, Instance: true, Requires: []string{"java/io/IOException"}})
	add("java/io/File", "deleteOnExit", "()V", &Intrinsic{Sym: "jc_file_deleteOnExit", Ret: "void", Params: []string{"i64"}, Instance: true})
	add("java/io/File", "createTempFile", "(Ljava/lang/String;Ljava/lang/String;)Ljava/io/File;", &Intrinsic{Sym: "jc_file_createTempFile", Ret: "i64", Params: []string{"i64", "i64"}, Requires: []string{"java/io/IOException", "java/lang/IllegalArgumentException", "java/lang/NullPointerException"}})
	add("java/io/File", "createTempFile", "(Ljava/lang/String;Ljava/lang/String;Ljava/io/File;)Ljava/io/File;", &Intrinsic{Sym: "jc_file_createTempFile_dir", Ret: "i64", Params: []string{"i64", "i64", "i64"}, Requires: []string{"java/io/IOException", "java/lang/IllegalArgumentException", "java/lang/NullPointerException"}})
	add("java/io/File", "list", "()[Ljava/lang/String;", &Intrinsic{Sym: "jc_file_list", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: []string{"[Ljava/lang/String;"}})
	add("java/io/File", "listFiles", "()[Ljava/io/File;", &Intrinsic{Sym: "jc_file_listFiles", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: []string{"[Ljava/io/File;"}})
	add("java/io/File", "<init>", "(Ljava/net/URI;)V", &Intrinsic{Sym: "jc_file_init_uri", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Requires: []string{"java/net/URI", "java/lang/IllegalArgumentException"}})
	add("java/io/File", "setReadable", "(Z)Z", &Intrinsic{Sym: "jc_file_setReadable", Ret: "i32", Params: []string{"i64", "i32", "i32"}, Extra: []string{"i32 1"}, Instance: true})
	add("java/io/File", "setReadable", "(ZZ)Z", &Intrinsic{Sym: "jc_file_setReadable", Ret: "i32", Params: []string{"i64", "i32", "i32"}, Instance: true})
	add("java/io/File", "setWritable", "(Z)Z", &Intrinsic{Sym: "jc_file_setWritable", Ret: "i32", Params: []string{"i64", "i32", "i32"}, Extra: []string{"i32 1"}, Instance: true})
	add("java/io/File", "setWritable", "(ZZ)Z", &Intrinsic{Sym: "jc_file_setWritable", Ret: "i32", Params: []string{"i64", "i32", "i32"}, Instance: true})
	add("java/io/File", "setExecutable", "(Z)Z", &Intrinsic{Sym: "jc_file_setExecutable", Ret: "i32", Params: []string{"i64", "i32", "i32"}, Extra: []string{"i32 1"}, Instance: true})
	add("java/io/File", "setExecutable", "(ZZ)Z", &Intrinsic{Sym: "jc_file_setExecutable", Ret: "i32", Params: []string{"i64", "i32", "i32"}, Instance: true})
	add("java/io/File", "equals", "(Ljava/lang/Object;)Z", &Intrinsic{Sym: "jc_obj_equals", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})
	add("java/io/File", "hashCode", "()I", &Intrinsic{Sym: "jc_obj_hashCode", Ret: "i32", Params: []string{"i64"}, Instance: true})

	// Byte streams
	add("java/io/InputStream", "read", "()I", &Intrinsic{Sym: "jc_is_read1", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/io/InputStream", "read", "([B)I", &Intrinsic{Sym: "jc_is_read_arr_all", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})
	add("java/io/InputStream", "read", "([BII)I", &Intrinsic{Sym: "jc_is_read_arr", Ret: "i32", Params: []string{"i64", "i64", "i32", "i32"}, Instance: true})
	add("java/io/InputStream", "skip", "(J)J", &Intrinsic{Sym: "jc_is_skip", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true})
	add("java/io/InputStream", "available", "()I", &Intrinsic{Sym: "jc_is_available", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/io/InputStream", "close", "()V", &Intrinsic{Sym: "jc_is_close", Ret: "void", Params: []string{"i64"}, Instance: true})
	add("java/io/InputStream", "markSupported", "()Z", &Intrinsic{Sym: "jc_false", Ret: "i32", Instance: true})
	add("java/io/FileInputStream", "<init>", "(Ljava/lang/String;)V", &Intrinsic{Sym: "jc_is_init_file", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Requires: []string{"java/io/FileNotFoundException"}})
	add("java/io/FileInputStream", "<init>", "(Ljava/io/File;)V", &Intrinsic{Sym: "jc_is_init_file_obj", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Requires: []string{"java/io/FileNotFoundException"}})
	add("java/io/FileInputStream", "read", "()I", &Intrinsic{Sym: "jc_is_read1", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/io/FileInputStream", "read", "([B)I", &Intrinsic{Sym: "jc_is_read_arr_all", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})
	add("java/io/FileInputStream", "read", "([BII)I", &Intrinsic{Sym: "jc_is_read_arr", Ret: "i32", Params: []string{"i64", "i64", "i32", "i32"}, Instance: true})
	add("java/io/FileInputStream", "skip", "(J)J", &Intrinsic{Sym: "jc_is_skip", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true})
	add("java/io/FileInputStream", "available", "()I", &Intrinsic{Sym: "jc_is_available", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/io/FileInputStream", "close", "()V", &Intrinsic{Sym: "jc_is_close", Ret: "void", Params: []string{"i64"}, Instance: true})
	add("java/io/OutputStream", "write", "(I)V", &Intrinsic{Sym: "jc_os_write1", Ret: "void", Params: []string{"i64", "i32"}, Instance: true})
	add("java/io/OutputStream", "write", "([B)V", &Intrinsic{Sym: "jc_os_write_arr", Ret: "void", Params: []string{"i64", "i64", "i32", "i32"}, Instance: true, Extra: []string{"i32 0", "i32 -1"}})
	add("java/io/OutputStream", "write", "([BII)V", &Intrinsic{Sym: "jc_os_write_arr", Ret: "void", Params: []string{"i64", "i64", "i32", "i32"}, Instance: true})
	add("java/io/OutputStream", "flush", "()V", &Intrinsic{Sym: "jc_os_flush", Ret: "void", Params: []string{"i64"}, Instance: true})
	add("java/io/OutputStream", "close", "()V", &Intrinsic{Sym: "jc_os_close", Ret: "void", Params: []string{"i64"}, Instance: true})
	add("java/io/FileOutputStream", "<init>", "(Ljava/lang/String;)V", &Intrinsic{Sym: "jc_os_init_file", Ret: "void", Params: []string{"i64", "i64", "i32"}, Instance: true, Extra: []string{"i32 0"}, Requires: []string{"java/io/FileNotFoundException"}})
	add("java/io/FileOutputStream", "<init>", "(Ljava/lang/String;Z)V", &Intrinsic{Sym: "jc_os_init_file", Ret: "void", Params: []string{"i64", "i64", "i32"}, Instance: true, Requires: []string{"java/io/FileNotFoundException"}})
	add("java/io/FileOutputStream", "<init>", "(Ljava/io/File;)V", &Intrinsic{Sym: "jc_os_init_file_obj", Ret: "void", Params: []string{"i64", "i64", "i32"}, Instance: true, Extra: []string{"i32 0"}, Requires: []string{"java/io/FileNotFoundException"}})
	add("java/io/FileOutputStream", "<init>", "(Ljava/io/File;Z)V", &Intrinsic{Sym: "jc_os_init_file_obj", Ret: "void", Params: []string{"i64", "i64", "i32"}, Instance: true, Requires: []string{"java/io/FileNotFoundException"}})
	add("java/io/FileOutputStream", "write", "(I)V", &Intrinsic{Sym: "jc_os_write1", Ret: "void", Params: []string{"i64", "i32"}, Instance: true})
	add("java/io/FileOutputStream", "write", "([B)V", &Intrinsic{Sym: "jc_os_write_arr", Ret: "void", Params: []string{"i64", "i64", "i32", "i32"}, Instance: true, Extra: []string{"i32 0", "i32 -1"}})
	add("java/io/FileOutputStream", "write", "([BII)V", &Intrinsic{Sym: "jc_os_write_arr", Ret: "void", Params: []string{"i64", "i64", "i32", "i32"}, Instance: true})
	add("java/io/FileOutputStream", "flush", "()V", &Intrinsic{Sym: "jc_os_flush", Ret: "void", Params: []string{"i64"}, Instance: true})
	add("java/io/FileOutputStream", "close", "()V", &Intrinsic{Sym: "jc_os_close", Ret: "void", Params: []string{"i64"}, Instance: true})

	// Character readers and writers over files
	rwCharsetReq := []string{"java/io/FileNotFoundException", "java/io/UnsupportedEncodingException",
		"java/nio/charset/Charset", "java/nio/charset/StandardCharsets"}
	add("java/io/FileReader", "<init>", "(Ljava/lang/String;)V", &Intrinsic{Sym: "jc_reader_open_file", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Requires: rwCharsetReq})
	add("java/io/FileReader", "<init>", "(Ljava/io/File;)V", &Intrinsic{Sym: "jc_reader_open_file_obj", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Requires: rwCharsetReq})
	add("java/io/FileReader", "<init>", "(Ljava/lang/String;Ljava/nio/charset/Charset;)V", &Intrinsic{Sym: "jc_reader_open_file_cs", Ret: "void", Params: []string{"i64", "i64", "i64"}, Instance: true, Requires: rwCharsetReq})
	add("java/io/FileReader", "<init>", "(Ljava/io/File;Ljava/nio/charset/Charset;)V", &Intrinsic{Sym: "jc_reader_open_file_obj_cs", Ret: "void", Params: []string{"i64", "i64", "i64"}, Instance: true, Requires: rwCharsetReq})
	add("java/io/InputStreamReader", "<init>", "(Ljava/io/InputStream;)V", &Intrinsic{Sym: "jc_reader_wrap_stream", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
	add("java/io/InputStreamReader", "<init>", "(Ljava/io/InputStream;Ljava/lang/String;)V", &Intrinsic{Sym: "jc_reader_wrap_stream_name", Ret: "void", Params: []string{"i64", "i64", "i64"}, Instance: true, Requires: rwCharsetReq})
	add("java/io/InputStreamReader", "<init>", "(Ljava/io/InputStream;Ljava/nio/charset/Charset;)V", &Intrinsic{Sym: "jc_reader_wrap_stream_cs", Ret: "void", Params: []string{"i64", "i64", "i64"}, Instance: true, Requires: rwCharsetReq})
	add("java/io/Reader", "close", "()V", &Intrinsic{Sym: "jc_reader_close", Ret: "void", Params: []string{"i64"}, Instance: true})
	add("java/io/BufferedReader", "close", "()V", &Intrinsic{Sym: "jc_reader_close", Ret: "void", Params: []string{"i64"}, Instance: true})
	add("java/io/FileReader", "close", "()V", &Intrinsic{Sym: "jc_reader_close", Ret: "void", Params: []string{"i64"}, Instance: true})
	add("java/io/FileWriter", "<init>", "(Ljava/lang/String;)V", &Intrinsic{Sym: "jc_writer_file_init", Ret: "void", Params: []string{"i64", "i64", "i32"}, Instance: true, Extra: []string{"i32 0"}, Requires: []string{"java/io/FileNotFoundException"}})
	add("java/io/FileWriter", "<init>", "(Ljava/lang/String;Z)V", &Intrinsic{Sym: "jc_writer_file_init", Ret: "void", Params: []string{"i64", "i64", "i32"}, Instance: true, Requires: []string{"java/io/FileNotFoundException"}})
	add("java/io/FileWriter", "<init>", "(Ljava/io/File;)V", &Intrinsic{Sym: "jc_writer_file_init_obj", Ret: "void", Params: []string{"i64", "i64", "i32"}, Instance: true, Extra: []string{"i32 0"}, Requires: []string{"java/io/FileNotFoundException"}})
	add("java/io/FileWriter", "<init>", "(Ljava/io/File;Z)V", &Intrinsic{Sym: "jc_writer_file_init_obj", Ret: "void", Params: []string{"i64", "i64", "i32"}, Instance: true, Requires: []string{"java/io/FileNotFoundException"}})
	add("java/io/FileWriter", "<init>", "(Ljava/lang/String;Ljava/nio/charset/Charset;)V", &Intrinsic{Sym: "jc_writer_file_init_cs0", Ret: "void", Params: []string{"i64", "i64", "i64"}, Instance: true, Requires: rwCharsetReq})
	add("java/io/FileWriter", "<init>", "(Ljava/io/File;Ljava/nio/charset/Charset;)V", &Intrinsic{Sym: "jc_writer_file_init_obj_cs0", Ret: "void", Params: []string{"i64", "i64", "i64"}, Instance: true, Requires: rwCharsetReq})
	add("java/io/OutputStreamWriter", "<init>", "(Ljava/io/OutputStream;)V", &Intrinsic{Sym: "jc_writer_stream_init", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
	add("java/io/OutputStreamWriter", "<init>", "(Ljava/io/OutputStream;Ljava/lang/String;)V", &Intrinsic{Sym: "jc_writer_stream_init_name", Ret: "void", Params: []string{"i64", "i64", "i64"}, Instance: true, Requires: rwCharsetReq})
	add("java/io/OutputStreamWriter", "<init>", "(Ljava/io/OutputStream;Ljava/nio/charset/Charset;)V", &Intrinsic{Sym: "jc_writer_stream_init_cs", Ret: "void", Params: []string{"i64", "i64", "i64"}, Instance: true, Requires: rwCharsetReq})
	add("java/io/OutputStreamWriter", "write", "(Ljava/lang/String;)V", &Intrinsic{Sym: "jc_writer_write_str", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
	add("java/io/OutputStreamWriter", "write", "(Ljava/lang/String;II)V", &Intrinsic{Sym: "jc_writer_write_str_range", Ret: "void", Params: []string{"i64", "i64", "i32", "i32"}, Instance: true})
	add("java/io/OutputStreamWriter", "write", "(I)V", &Intrinsic{Sym: "jc_writer_write_char", Ret: "void", Params: []string{"i64", "i32"}, Instance: true})
	add("java/io/OutputStreamWriter", "write", "([CII)V", &Intrinsic{Sym: "jc_writer_write_chars", Ret: "void", Params: []string{"i64", "i64", "i32", "i32"}, Instance: true})
	add("java/io/OutputStreamWriter", "flush", "()V", &Intrinsic{Sym: "jc_writer_flush", Ret: "void", Params: []string{"i64"}, Instance: true})
	add("java/io/OutputStreamWriter", "close", "()V", &Intrinsic{Sym: "jc_writer_close", Ret: "void", Params: []string{"i64"}, Instance: true})
	add("java/io/Writer", "write", "(Ljava/lang/String;)V", &Intrinsic{Sym: "jc_writer_write_str", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
	add("java/io/Writer", "write", "(Ljava/lang/String;II)V", &Intrinsic{Sym: "jc_writer_write_str_range", Ret: "void", Params: []string{"i64", "i64", "i32", "i32"}, Instance: true})
	add("java/io/Writer", "write", "([C)V", &Intrinsic{Sym: "jc_writer_write_chars", Ret: "void", Params: []string{"i64", "i64", "i32", "i32"}, Instance: true, Extra: []string{"i32 0", "i32 -1"}})
	add("java/io/Writer", "write", "([CII)V", &Intrinsic{Sym: "jc_writer_write_chars", Ret: "void", Params: []string{"i64", "i64", "i32", "i32"}, Instance: true})
	add("java/io/BufferedWriter", "<init>", "(Ljava/io/Writer;)V", &Intrinsic{Sym: "jc_writer_wrap", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
	add("java/io/BufferedWriter", "write", "(Ljava/lang/String;)V", &Intrinsic{Sym: "jc_writer_write_str", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
	add("java/io/BufferedWriter", "write", "(Ljava/lang/String;II)V", &Intrinsic{Sym: "jc_writer_write_str_range", Ret: "void", Params: []string{"i64", "i64", "i32", "i32"}, Instance: true})
	add("java/io/BufferedWriter", "write", "(I)V", &Intrinsic{Sym: "jc_writer_write_char", Ret: "void", Params: []string{"i64", "i32"}, Instance: true})
	add("java/io/BufferedWriter", "newLine", "()V", &Intrinsic{Sym: "jc_writer_write_char", Ret: "void", Params: []string{"i64", "i32"}, Instance: true, Extra: []string{"i32 10"}})
	add("java/io/BufferedWriter", "write", "([CII)V", &Intrinsic{Sym: "jc_writer_write_chars", Ret: "void", Params: []string{"i64", "i64", "i32", "i32"}, Instance: true})
	add("java/io/BufferedWriter", "flush", "()V", &Intrinsic{Sym: "jc_writer_flush", Ret: "void", Params: []string{"i64"}, Instance: true})
	add("java/io/BufferedWriter", "close", "()V", &Intrinsic{Sym: "jc_writer_close", Ret: "void", Params: []string{"i64"}, Instance: true})
	add("java/io/Writer", "write", "(C)V", &Intrinsic{Sym: "jc_writer_write_char", Ret: "void", Params: []string{"i64", "i32"}, Instance: true})
	add("java/io/Writer", "flush", "()V", &Intrinsic{Sym: "jc_writer_flush", Ret: "void", Params: []string{"i64"}, Instance: true})
	add("java/io/Writer", "close", "()V", &Intrinsic{Sym: "jc_writer_close", Ret: "void", Params: []string{"i64"}, Instance: true})

	// PrintWriter shares the PrintStream implementations through Writer
	// receivers, so the same receiver-aware runtime entry points apply.
	pwm := func(name, desc, sym, ret string, params ...string) {
		add("java/io/PrintWriter", name, desc, &Intrinsic{Sym: sym, Ret: ret,
			Params: append([]string{"i64"}, params...), Instance: true, Recv: true})
	}
	pwm("print", "(Ljava/lang/String;)V", "jc_pw_print_str", "void", "i64")
	pwm("print", "(Ljava/lang/Object;)V", "jc_pw_print_object", "void", "i64")
	pwm("print", "(I)V", "jc_pw_print_int", "void", "i32")
	pwm("print", "(J)V", "jc_pw_print_long", "void", "i64")
	pwm("print", "(C)V", "jc_pw_print_char", "void", "i32")
	pwm("print", "(Z)V", "jc_pw_print_bool", "void", "i32")
	pwm("print", "(D)V", "jc_pw_print_double", "void", "i64")
	pwm("print", "(F)V", "jc_pw_print_float", "void", "i64")
	pwm("println", "()V", "jc_pw_println_nl", "void")
	pwm("println", "(Ljava/lang/String;)V", "jc_pw_println_str", "void", "i64")
	pwm("println", "(Ljava/lang/Object;)V", "jc_pw_println_object", "void", "i64")
	pwm("println", "(I)V", "jc_pw_println_int", "void", "i32")
	pwm("println", "(J)V", "jc_pw_println_long", "void", "i64")
	pwm("println", "(C)V", "jc_pw_println_char", "void", "i32")
	pwm("println", "(Z)V", "jc_pw_println_bool", "void", "i32")
	pwm("println", "(D)V", "jc_pw_println_double", "void", "i64")
	pwm("println", "(F)V", "jc_pw_println_float", "void", "i64")
	pwm("printf", "(Ljava/lang/String;[Ljava/lang/Object;)Ljava/io/PrintWriter;", "jc_pw_printf", "void", "i64", "i64")
	pwm("format", "(Ljava/lang/String;[Ljava/lang/Object;)Ljava/io/PrintWriter;", "jc_pw_printf", "void", "i64", "i64")
	pwm("write", "(Ljava/lang/String;)V", "jc_pw_print_str", "void", "i64")
	pwm("flush", "()V", "jc_pw_flush", "void")
	pwm("close", "()V", "jc_pw_close", "void")
	add("java/io/PrintWriter", "<init>", "(Ljava/io/Writer;)V", &Intrinsic{Sym: "jc_writer_wrap", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
	add("java/io/PrintWriter", "<init>", "(Ljava/lang/String;)V", &Intrinsic{Sym: "jc_writer_file_init", Ret: "void", Params: []string{"i64", "i64", "i32"}, Instance: true, Extra: []string{"i32 0"}, Requires: []string{"java/io/FileNotFoundException"}})
	add("java/io/PrintWriter", "<init>", "(Ljava/io/File;)V", &Intrinsic{Sym: "jc_writer_file_init_obj", Ret: "void", Params: []string{"i64", "i64", "i32"}, Instance: true, Extra: []string{"i32 0"}, Requires: []string{"java/io/FileNotFoundException"}})

	// ------------------------------------------------ W3 java.io breadth
	io := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret,
			Params: append([]string{"i64"}, params...), Instance: true})
	}
	ioSelf := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret,
			Params: append([]string{"i64"}, params...), Instance: true, Self: true})
	}

	// PrintStream additions and complete surface.
	ioSelf("java/io/PrintStream", "printf", "(Ljava/util/Locale;Ljava/lang/String;[Ljava/lang/Object;)Ljava/io/PrintStream;", "jc_ps_printf_locale", "void", "i64", "i64", "i64")
	ioSelf("java/io/PrintStream", "format", "(Ljava/util/Locale;Ljava/lang/String;[Ljava/lang/Object;)Ljava/io/PrintStream;", "jc_ps_printf_locale", "void", "i64", "i64", "i64")
	ioSelf("java/io/PrintStream", "append", "(Ljava/lang/CharSequence;II)Ljava/io/PrintStream;", "jc_ps_append_range", "void", "i64", "i32", "i32")
	ioSelf("java/io/PrintStream", "append", "(C)Ljava/io/PrintStream;", "jc_ps_print_char", "void", "i32")
	io("java/io/PrintStream", "print", "([C)V", "jc_ps_print_chars", "void", "i64")
	io("java/io/PrintStream", "println", "([C)V", "jc_ps_println_chars", "void", "i64")
	io("java/io/PrintStream", "write", "(I)V", "jc_os_write1", "void", "i32")
	add("java/io/PrintStream", "write", "([B)V", &Intrinsic{Sym: "jc_os_write_arr", Ret: "void", Params: []string{"i64", "i64", "i32", "i32"}, Instance: true, Extra: []string{"i32 0", "i32 -1"}})
	io("java/io/PrintStream", "write", "([BII)V", "jc_os_write_arr", "void", "i64", "i32", "i32")
	io("java/io/PrintStream", "writeBytes", "([B)V", "jc_ps_writeBytes", "void", "i64")
	io("java/io/PrintStream", "checkError", "()Z", "jc_ps_checkError_r", "i32")
	io("java/io/PrintStream", "charset", "()Ljava/nio/charset/Charset;", "jc_ps_charset", "i64")
	io("java/io/PrintStream", "<init>", "(Ljava/io/OutputStream;Z)V", "jc_ps_init_stream_flush", "void", "i64", "i32")
	io("java/io/PrintStream", "<init>", "(Ljava/io/OutputStream;ZLjava/lang/String;)V", "jc_ps_init_stream_flush_cs", "void", "i64", "i32", "i64")
	io("java/io/PrintStream", "<init>", "(Ljava/io/OutputStream;ZLjava/nio/charset/Charset;)V", "jc_ps_init_stream_flush_cs", "void", "i64", "i32", "i64")
	io("java/io/PrintStream", "<init>", "(Ljava/lang/String;Ljava/lang/String;)V", "jc_ps_init_file_cs", "void", "i64", "i64")
	io("java/io/PrintStream", "<init>", "(Ljava/lang/String;Ljava/nio/charset/Charset;)V", "jc_ps_init_file_cs", "void", "i64", "i64")
	io("java/io/PrintStream", "<init>", "(Ljava/io/File;Ljava/lang/String;)V", "jc_ps_init_file_obj_cs", "void", "i64", "i64")
	io("java/io/PrintStream", "<init>", "(Ljava/io/File;Ljava/nio/charset/Charset;)V", "jc_ps_init_file_obj_cs", "void", "i64", "i64")

	// PrintWriter additions.
	ioSelf("java/io/PrintWriter", "printf", "(Ljava/util/Locale;Ljava/lang/String;[Ljava/lang/Object;)Ljava/io/PrintWriter;", "jc_pw_printf_locale", "void", "i64", "i64", "i64")
	ioSelf("java/io/PrintWriter", "format", "(Ljava/util/Locale;Ljava/lang/String;[Ljava/lang/Object;)Ljava/io/PrintWriter;", "jc_pw_printf_locale", "void", "i64", "i64", "i64")
	ioSelf("java/io/PrintWriter", "append", "(Ljava/lang/CharSequence;)Ljava/io/PrintWriter;", "jc_pw_append_seq", "void", "i64")
	ioSelf("java/io/PrintWriter", "append", "(Ljava/lang/CharSequence;II)Ljava/io/PrintWriter;", "jc_pw_append_range", "void", "i64", "i32", "i32")
	ioSelf("java/io/PrintWriter", "append", "(C)Ljava/io/PrintWriter;", "jc_pw_print_char", "void", "i32")
	io("java/io/PrintWriter", "print", "([C)V", "jc_pw_print_chars", "void", "i64")
	io("java/io/PrintWriter", "println", "([C)V", "jc_pw_println_chars", "void", "i64")
	io("java/io/PrintWriter", "write", "(I)V", "jc_writer_write_char", "void", "i32")
	io("java/io/PrintWriter", "write", "(Ljava/lang/String;)V", "jc_writer_write_str", "void", "i64")
	io("java/io/PrintWriter", "write", "(Ljava/lang/String;II)V", "jc_writer_write_str_range", "void", "i64", "i32", "i32")
	io("java/io/PrintWriter", "write", "([C)V", "jc_writer_write_chars", "void", "i64", "i32", "i32")
	io("java/io/PrintWriter", "write", "([CII)V", "jc_writer_write_chars", "void", "i64", "i32", "i32")
	io("java/io/PrintWriter", "checkError", "()Z", "jc_pw_checkError_r", "i32")
	io("java/io/PrintWriter", "<init>", "(Ljava/io/Writer;Z)V", "jc_writer_wrap_flush", "void", "i64", "i32")
	io("java/io/PrintWriter", "<init>", "(Ljava/io/OutputStream;Z)V", "jc_writer_stream_init_flush", "void", "i64", "i32")
	io("java/io/PrintWriter", "<init>", "(Ljava/io/OutputStream;ZLjava/nio/charset/Charset;)V", "jc_writer_stream_init_flush_cs", "void", "i64", "i32", "i64")
	io("java/io/PrintWriter", "<init>", "(Ljava/lang/String;Ljava/lang/String;)V", "jc_writer_file_init_cs0", "void", "i64", "i64")
	io("java/io/PrintWriter", "<init>", "(Ljava/lang/String;Ljava/nio/charset/Charset;)V", "jc_writer_file_init_cs0", "void", "i64", "i64")
	io("java/io/PrintWriter", "<init>", "(Ljava/io/File;Ljava/lang/String;)V", "jc_writer_file_init_obj_cs0", "void", "i64", "i64")
	io("java/io/PrintWriter", "<init>", "(Ljava/io/File;Ljava/nio/charset/Charset;)V", "jc_writer_file_init_obj_cs0", "void", "i64", "i64")
	// PrintWriter.write(char[]) helper needs the -1 length handled by runtime.
	m[intKey("java/io/PrintWriter", "write", "([C)V")].Extra = []string{"i32 0", "i32 -1"}

	// Reader and Writer base APIs.
	io("java/io/Reader", "ready", "()Z", "jc_reader_ready", "i32")
	io("java/io/Reader", "markSupported", "()Z", "jc_reader_markSupported", "i32")
	io("java/io/Reader", "mark", "(I)V", "jc_reader_mark", "void", "i32")
	io("java/io/Reader", "reset", "()V", "jc_reader_reset", "void")
	io("java/io/Reader", "close", "()V", "jc_reader_close", "void")
	io("java/io/Reader", "transferTo", "(Ljava/io/Writer;)J", "jc_reader_transferTo", "i64", "i64")
	add("java/io/Reader", "nullReader", "()Ljava/io/Reader;", &Intrinsic{Sym: "jc_reader_null", Ret: "i64"})
	io("java/io/Writer", "write", "([C)V", "jc_writer_write_chars", "void", "i64", "i32", "i32")
	m[intKey("java/io/Writer", "write", "([C)V")].Extra = []string{"i32 0", "i32 -1"}
	ioSelf("java/io/Writer", "append", "(Ljava/lang/CharSequence;)Ljava/io/Writer;", "jc_writer_append_seq", "void", "i64")
	ioSelf("java/io/Writer", "append", "(Ljava/lang/CharSequence;II)Ljava/io/Writer;", "jc_writer_append_seq_range", "void", "i64", "i32", "i32")
	ioSelf("java/io/Writer", "append", "(C)Ljava/io/Writer;", "jc_writer_append_char", "void", "i32")

	// InputStream / OutputStream helpers.
	io("java/io/InputStream", "markSupported", "()Z", "jc_is_markSupported", "i32")
	io("java/io/InputStream", "mark", "(I)V", "jc_is_mark", "void", "i32")
	io("java/io/InputStream", "reset", "()V", "jc_is_reset", "void")
	io("java/io/InputStream", "readAllBytes", "()[B", "jc_is_read_all_bytes", "i64")
	io("java/io/InputStream", "readNBytes", "(I)[B", "jc_is_read_nbytes", "i64", "i32")
	io("java/io/InputStream", "readNBytes", "([BII)I", "jc_is_read_nbytes_arr", "i32", "i64", "i32", "i32")
	io("java/io/InputStream", "skipNBytes", "(J)V", "jc_is_skipNBytes", "void", "i64")
	io("java/io/InputStream", "transferTo", "(Ljava/io/OutputStream;)J", "jc_is_transferTo", "i64", "i64")

	// Filter streams.
	io("java/io/FilterInputStream", "<init>", "(Ljava/io/InputStream;)V", "jc_filter_in_init", "void", "i64")
	io("java/io/FilterOutputStream", "<init>", "(Ljava/io/OutputStream;)V", "jc_filter_out_init", "void", "i64")
	io("java/io/FilterReader", "<init>", "(Ljava/io/Reader;)V", "jc_filter_reader_init", "void", "i64")
	io("java/io/FilterWriter", "<init>", "(Ljava/io/Writer;)V", "jc_writer_wrap", "void", "i64")
	io("java/io/BufferedInputStream", "<init>", "(Ljava/io/InputStream;)V", "jc_buffered_in_init", "void", "i64")
	io("java/io/BufferedInputStream", "<init>", "(Ljava/io/InputStream;I)V", "jc_buffered_in_init", "void", "i64", "i32")
	io("java/io/BufferedOutputStream", "<init>", "(Ljava/io/OutputStream;)V", "jc_buffered_out_init", "void", "i64")
	io("java/io/BufferedOutputStream", "<init>", "(Ljava/io/OutputStream;I)V", "jc_buffered_out_init", "void", "i64", "i32")
	io("java/io/BufferedInputStream", "markSupported", "()Z", "jc_is_markSupported", "i32")
	io("java/io/BufferedInputStream", "mark", "(I)V", "jc_is_mark", "void", "i32")
	io("java/io/BufferedInputStream", "reset", "()V", "jc_is_reset", "void")

	// Pushback streams/readers.
	io("java/io/PushbackInputStream", "<init>", "(Ljava/io/InputStream;)V", "jc_pushback_in_init", "void", "i64", "i32")
	m[intKey("java/io/PushbackInputStream", "<init>", "(Ljava/io/InputStream;)V")].Extra = []string{"i32 1"}
	io("java/io/PushbackInputStream", "<init>", "(Ljava/io/InputStream;I)V", "jc_pushback_in_init", "void", "i64", "i32")
	io("java/io/PushbackInputStream", "unread", "(I)V", "jc_pushback_in_unread1", "void", "i32")
	io("java/io/PushbackInputStream", "unread", "([B)V", "jc_pushback_in_unread_arr", "void", "i64", "i32", "i32")
	m[intKey("java/io/PushbackInputStream", "unread", "([B)V")].Extra = []string{"i32 0", "i32 -1"}
	io("java/io/PushbackInputStream", "unread", "([BII)V", "jc_pushback_in_unread_arr", "void", "i64", "i32", "i32")
	io("java/io/PushbackReader", "<init>", "(Ljava/io/Reader;)V", "jc_pushback_reader_init", "void", "i64", "i32")
	m[intKey("java/io/PushbackReader", "<init>", "(Ljava/io/Reader;)V")].Extra = []string{"i32 1"}
	io("java/io/PushbackReader", "<init>", "(Ljava/io/Reader;I)V", "jc_pushback_reader_init", "void", "i64", "i32")
	io("java/io/PushbackReader", "unread", "(I)V", "jc_pushback_reader_unread1", "void", "i32")
	io("java/io/PushbackReader", "unread", "([C)V", "jc_pushback_reader_unread_chars", "void", "i64", "i32", "i32")
	m[intKey("java/io/PushbackReader", "unread", "([C)V")].Extra = []string{"i32 0", "i32 -1"}
	io("java/io/PushbackReader", "unread", "([CII)V", "jc_pushback_reader_unread_chars", "void", "i64", "i32", "i32")

	// SequenceInputStream.
	io("java/io/SequenceInputStream", "<init>", "(Ljava/io/InputStream;Ljava/io/InputStream;)V", "jc_sequence_in_init2", "void", "i64", "i64")
	io("java/io/SequenceInputStream", "<init>", "(Ljava/util/Enumeration;)V", "jc_sequence_in_init_enum", "void", "i64")

	// Piped byte streams.
	io("java/io/PipedInputStream", "<init>", "()V", "jc_piped_in_init", "void", "i32")
	m[intKey("java/io/PipedInputStream", "<init>", "()V")].Extra = []string{"i32 1024"}
	io("java/io/PipedInputStream", "<init>", "(I)V", "jc_piped_in_init", "void", "i32")
	io("java/io/PipedInputStream", "<init>", "(Ljava/io/PipedOutputStream;)V", "jc_piped_in_init_out", "void", "i64", "i32")
	m[intKey("java/io/PipedInputStream", "<init>", "(Ljava/io/PipedOutputStream;)V")].Extra = []string{"i32 1024"}
	io("java/io/PipedInputStream", "<init>", "(Ljava/io/PipedOutputStream;I)V", "jc_piped_in_init_out", "void", "i64", "i32")
	io("java/io/PipedInputStream", "connect", "(Ljava/io/PipedOutputStream;)V", "jc_piped_in_connect", "void", "i64")
	io("java/io/PipedOutputStream", "<init>", "()V", "jc_piped_out_init", "void")
	io("java/io/PipedOutputStream", "<init>", "(Ljava/io/PipedInputStream;)V", "jc_piped_out_init_in", "void", "i64")
	io("java/io/PipedOutputStream", "connect", "(Ljava/io/PipedInputStream;)V", "jc_piped_out_connect", "void", "i64")

	// Piped character streams.
	io("java/io/PipedReader", "<init>", "()V", "jc_piped_reader_init", "void", "i32")
	m[intKey("java/io/PipedReader", "<init>", "()V")].Extra = []string{"i32 1024"}
	io("java/io/PipedReader", "<init>", "(I)V", "jc_piped_reader_init", "void", "i32")
	io("java/io/PipedReader", "<init>", "(Ljava/io/PipedWriter;)V", "jc_piped_reader_init_writer", "void", "i64", "i32")
	m[intKey("java/io/PipedReader", "<init>", "(Ljava/io/PipedWriter;)V")].Extra = []string{"i32 1024"}
	io("java/io/PipedReader", "<init>", "(Ljava/io/PipedWriter;I)V", "jc_piped_reader_init_writer", "void", "i64", "i32")
	io("java/io/PipedReader", "connect", "(Ljava/io/PipedWriter;)V", "jc_piped_reader_connect", "void", "i64")
	io("java/io/PipedReader", "ready", "()Z", "jc_piped_reader_ready", "i32")
	io("java/io/PipedWriter", "<init>", "()V", "jc_piped_writer_init", "void")
	io("java/io/PipedWriter", "<init>", "(Ljava/io/PipedReader;)V", "jc_piped_writer_init_reader", "void", "i64")
	io("java/io/PipedWriter", "connect", "(Ljava/io/PipedReader;)V", "jc_piped_writer_connect", "void", "i64")

	// LineNumberReader.
	io("java/io/LineNumberReader", "<init>", "(Ljava/io/Reader;)V", "jc_reader_wrap", "void", "i64")
	io("java/io/LineNumberReader", "<init>", "(Ljava/io/Reader;I)V", "jc_reader_wrap_size", "void", "i64", "i32")
	io("java/io/LineNumberReader", "getLineNumber", "()I", "jc_line_reader_getLineNumber", "i32")
	io("java/io/LineNumberReader", "setLineNumber", "(I)V", "jc_line_reader_setLineNumber", "void", "i32")
	io("java/io/BufferedReader", "<init>", "(Ljava/io/Reader;)V", "jc_reader_wrap", "void", "i64")
	io("java/io/BufferedReader", "<init>", "(Ljava/io/Reader;I)V", "jc_reader_wrap_size", "void", "i64", "i32")
	io("java/io/BufferedReader", "lines", "()Ljava/util/stream/Stream;", "jc_reader_lines", "i64")
	m[intKey("java/io/BufferedReader", "lines", "()Ljava/util/stream/Stream;")].Requires = []string{"java/util/stream/Stream"}

	// BufferedWriter / StringWriter / OutputStreamWriter.
	io("java/io/BufferedWriter", "<init>", "(Ljava/io/Writer;)V", "jc_writer_wrap", "void", "i64")
	io("java/io/BufferedWriter", "<init>", "(Ljava/io/Writer;I)V", "jc_writer_wrap_size", "void", "i64", "i32")
	io("java/io/BufferedWriter", "newLine", "()V", "jc_writer_newLine", "void")
	ioSelf("java/io/StringWriter", "append", "(Ljava/lang/CharSequence;)Ljava/io/StringWriter;", "jc_writer_append_seq", "void", "i64")
	ioSelf("java/io/StringWriter", "append", "(Ljava/lang/CharSequence;II)Ljava/io/StringWriter;", "jc_writer_append_seq_range", "void", "i64", "i32", "i32")
	ioSelf("java/io/StringWriter", "append", "(C)Ljava/io/StringWriter;", "jc_writer_append_char", "void", "i32")
	io("java/io/StringWriter", "getBuffer", "()Ljava/lang/StringBuffer;", "jc_stringwriter_getBuffer", "i64")
	io("java/io/OutputStreamWriter", "<init>", "(Ljava/io/OutputStream;)V", "jc_writer_stream_init", "void", "i64")
	io("java/io/OutputStreamWriter", "<init>", "(Ljava/io/OutputStream;Ljava/lang/String;)V", "jc_writer_stream_init_charset", "void", "i64", "i64")
	io("java/io/OutputStreamWriter", "<init>", "(Ljava/io/OutputStream;Ljava/nio/charset/Charset;)V", "jc_writer_stream_init_charset", "void", "i64", "i64")
	io("java/io/OutputStreamWriter", "getEncoding", "()Ljava/lang/String;", "jc_reader_encoding", "i64")

	// InputStreamReader / FileReader / FileWriter.
	io("java/io/InputStreamReader", "<init>", "(Ljava/io/InputStream;Ljava/nio/charset/Charset;)V", "jc_reader_wrap_stream_charset", "void", "i64", "i64")
	io("java/io/InputStreamReader", "getEncoding", "()Ljava/lang/String;", "jc_reader_encoding", "i64")
	io("java/io/InputStreamReader", "<init>", "(Ljava/io/InputStream;Ljava/lang/String;)V", "jc_reader_wrap_stream_charset", "void", "i64", "i64")
	io("java/io/FileReader", "<init>", "(Ljava/io/FileDescriptor;)V", "jc_reader_open_fd", "void", "i64")
	io("java/io/FileReader", "<init>", "(Ljava/lang/String;Ljava/nio/charset/Charset;)V", "jc_reader_open_file_cs", "void", "i64", "i64")
	io("java/io/FileReader", "<init>", "(Ljava/io/File;Ljava/nio/charset/Charset;)V", "jc_reader_open_file_obj_cs", "void", "i64", "i64")
	io("java/io/FileWriter", "<init>", "(Ljava/io/FileDescriptor;)V", "jc_writer_fd_init", "void", "i64", "i32")
	m[intKey("java/io/FileWriter", "<init>", "(Ljava/io/FileDescriptor;)V")].Extra = []string{"i32 0"}
	io("java/io/FileWriter", "<init>", "(Ljava/lang/String;Ljava/nio/charset/Charset;)V", "jc_writer_file_init_cs0", "void", "i64", "i64")
	io("java/io/FileWriter", "<init>", "(Ljava/lang/String;Ljava/nio/charset/Charset;Z)V", "jc_writer_file_init_cs", "void", "i64", "i64", "i32")
	io("java/io/FileWriter", "<init>", "(Ljava/io/File;Ljava/nio/charset/Charset;)V", "jc_writer_file_init_obj_cs0", "void", "i64", "i64")
	io("java/io/FileWriter", "<init>", "(Ljava/io/File;Ljava/nio/charset/Charset;Z)V", "jc_writer_file_init_obj_cs", "void", "i64", "i64", "i32")

	// FileDescriptor and descriptor-based file streams.
	add("java/io/FileDescriptor", "<init>", "()V", &Intrinsic{Sym: "jc_fd_init", Ret: "void", Params: []string{"i64"}, Instance: true})
	io("java/io/FileDescriptor", "valid", "()Z", "jc_fd_valid", "i32")
	io("java/io/FileDescriptor", "sync", "()V", "jc_fd_sync", "void")
	io("java/io/FileInputStream", "<init>", "(Ljava/io/FileDescriptor;)V", "jc_is_init_fd", "void", "i64")
	io("java/io/FileInputStream", "getFD", "()Ljava/io/FileDescriptor;", "jc_is_getFD", "i64")
	io("java/io/FileOutputStream", "<init>", "(Ljava/io/FileDescriptor;)V", "jc_os_init_fd", "void", "i64")
	io("java/io/FileOutputStream", "getFD", "()Ljava/io/FileDescriptor;", "jc_os_getFD", "i64")

	// StreamTokenizer.
	io("java/io/StreamTokenizer", "<init>", "(Ljava/io/InputStream;)V", "jc_st_init_stream", "void", "i64")
	io("java/io/StreamTokenizer", "<init>", "(Ljava/io/Reader;)V", "jc_st_init_reader", "void", "i64")
	io("java/io/StreamTokenizer", "resetSyntax", "()V", "jc_st_resetSyntax", "void")
	io("java/io/StreamTokenizer", "wordChars", "(II)V", "jc_st_wordChars", "void", "i32", "i32")
	io("java/io/StreamTokenizer", "whitespaceChars", "(II)V", "jc_st_whitespaceChars", "void", "i32", "i32")
	io("java/io/StreamTokenizer", "ordinaryChars", "(II)V", "jc_st_ordinaryChars", "void", "i32", "i32")
	io("java/io/StreamTokenizer", "ordinaryChar", "(I)V", "jc_st_ordinaryChar", "void", "i32")
	io("java/io/StreamTokenizer", "commentChar", "(I)V", "jc_st_commentChar", "void", "i32")
	io("java/io/StreamTokenizer", "quoteChar", "(I)V", "jc_st_quoteChar", "void", "i32")
	io("java/io/StreamTokenizer", "parseNumbers", "()V", "jc_st_parseNumbers", "void")
	io("java/io/StreamTokenizer", "eolIsSignificant", "(Z)V", "jc_st_eolIsSignificant", "void", "i32")
	io("java/io/StreamTokenizer", "slashStarComments", "(Z)V", "jc_st_slashStarComments", "void", "i32")
	io("java/io/StreamTokenizer", "slashSlashComments", "(Z)V", "jc_st_slashSlashComments", "void", "i32")
	io("java/io/StreamTokenizer", "lowerCaseMode", "(Z)V", "jc_st_lowerCaseMode", "void", "i32")
	io("java/io/StreamTokenizer", "nextToken", "()I", "jc_st_nextToken", "i32")
	io("java/io/StreamTokenizer", "pushBack", "()V", "jc_st_pushBack", "void")
	io("java/io/StreamTokenizer", "lineno", "()I", "jc_st_lineno", "i32")
	io("java/io/StreamTokenizer", "toString", "()Ljava/lang/String;", "jc_st_toString", "i64")

	// System.console and Console APIs.
	add("java/lang/System", "console", "()Ljava/io/Console;", &Intrinsic{Sym: "jc_system_console", Ret: "i64",
		Requires: []string{"java/io/Console", "java/io/InputStream", "java/io/InputStreamReader", "java/io/PrintWriter", "java/io/PrintStream"}})
	io("java/io/Console", "writer", "()Ljava/io/PrintWriter;", "jc_console_writer", "i64")
	io("java/io/Console", "reader", "()Ljava/io/Reader;", "jc_console_reader", "i64")
	ioSelf("java/io/Console", "format", "(Ljava/lang/String;[Ljava/lang/Object;)Ljava/io/Console;", "jc_console_format", "i64", "i64", "i64")
	ioSelf("java/io/Console", "printf", "(Ljava/lang/String;[Ljava/lang/Object;)Ljava/io/Console;", "jc_console_printf", "i64", "i64", "i64")
	io("java/io/Console", "readLine", "()Ljava/lang/String;", "jc_console_readLine", "i64")
	io("java/io/Console", "readLine", "(Ljava/lang/String;[Ljava/lang/Object;)Ljava/lang/String;", "jc_console_readLine_prompt", "i64", "i64", "i64")
	io("java/io/Console", "readPassword", "()[C", "jc_console_readPassword", "i64")
	io("java/io/Console", "readPassword", "(Ljava/lang/String;[Ljava/lang/Object;)[C", "jc_console_readPassword_prompt", "i64", "i64", "i64")
	io("java/io/Console", "flush", "()V", "jc_console_flush", "void")
	io("java/io/Console", "charset", "()Ljava/nio/charset/Charset;", "jc_console_charset", "i64")

	// Object serialization: ObjectOutputStream, ObjectInputStream,
	// ObjectStreamClass and ObjectStreamField.
	serReq := []string{
		"java/io/ObjectOutputStream", "java/io/ObjectInputStream",
		"java/io/ObjectStreamClass", "java/io/ObjectStreamField",
		"java/io/ObjectStreamException", "java/io/NotSerializableException",
		"java/io/InvalidClassException", "java/io/StreamCorruptedException",
		"java/io/OptionalDataException", "java/io/WriteAbortedException",
		"java/io/InvalidObjectException", "java/io/NotActiveException",
		"java/io/IOException", "java/io/EOFException", "java/io/UTFDataFormatException",
		"java/io/ObjectInput", "java/io/ObjectOutput",
		"java/io/ObjectInputFilter", "java/io/ObjectInputFilter$FilterInfo",
		"java/io/ObjectInputFilter$Status", "java/io/ObjectInputFilter$Config",
		"jc/SerFilterInfo", "jc/SerFilterImpl", "java/lang/Enum", "java/lang/Class",
		"java/util/ArrayList", "java/util/LinkedList", "java/util/HashMap",
		"java/util/LinkedHashMap", "java/util/IdentityHashMap",
		"java/util/HashSet", "java/util/LinkedHashSet",
		"java/math/BigInteger", "java/math/BigDecimal", "java/lang/Number",
		"java/util/Date", "[Ljava/io/ObjectStreamField;", "java/lang/Boolean",
		"java/io/ObjectOutputStream$PutField", "java/io/ObjectInputStream$GetField",
		"java/util/UUID", "java/util/Properties", "java/util/Hashtable",
		"java/util/TreeMap", "java/util/TreeSet", "java/util/EnumSet",
		"java/util/EnumSet$SerializationProxy",
		"java/util/Collections$UnmodifiableCollection", "java/util/Collections$UnmodifiableSet",
		"java/util/Collections$UnmodifiableList", "java/util/Collections$UnmodifiableRandomAccessList",
		"java/util/Collections$UnmodifiableMap", "java/util/Collections$UnmodifiableSortedSet",
		"java/util/Collections$UnmodifiableNavigableSet", "java/util/Collections$UnmodifiableSortedMap",
		"java/util/Collections$UnmodifiableNavigableMap",
		"java/util/Collections$SingletonList", "java/util/Collections$SingletonSet",
		"java/util/Collections$SingletonMap", "java/util/Collections$CopiesList",
		"java/util/Collections$EmptyList", "java/util/Collections$EmptySet",
		"java/util/Collections$EmptyMap", "java/util/Collections$ReverseComparator",
		"int", "long", "short", "byte", "char", "boolean", "float", "double", "void",
	}
	for i, n := range []string{"UNDECIDED", "ALLOWED", "REJECTED"} {
		staticKinds["java/io/ObjectInputFilter$Status."+n] = fmt.Sprintf("ser_status_%d", i)
	}
	ser := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret,
			Params: append([]string{"i64"}, params...), Instance: true, Requires: serReq})
	}
	oser := "java/io/ObjectOutputStream"
	ser(oser, "<init>", "(Ljava/io/OutputStream;)V", "jc_ser_write_init", "void", "i64")
	ser(oser, "<init>", "()V", "jc_ser_write_init_null", "void")
	ser(oser, "writeObject", "(Ljava/lang/Object;)V", "jc_ser_write_object", "void", "i64")
	ser(oser, "writeUnshared", "(Ljava/lang/Object;)V", "jc_ser_write_unshared", "void", "i64")
	ser(oser, "defaultWriteObject", "()V", "jc_ser_write_default", "void")
	ser(oser, "putFields", "()Ljava/io/ObjectOutputStream$PutField;", "jc_ser_write_putFields", "i64")
	ser(oser, "writeFields", "()V", "jc_ser_write_writeFields", "void")
	pf := "java/io/ObjectOutputStream$PutField"
	ser(pf, "put", "(Ljava/lang/String;Z)V", "jc_ser_putfield_put_bool", "void", "i64", "i32")
	ser(pf, "put", "(Ljava/lang/String;B)V", "jc_ser_putfield_put_byte", "void", "i64", "i32")
	ser(pf, "put", "(Ljava/lang/String;C)V", "jc_ser_putfield_put_char", "void", "i64", "i32")
	ser(pf, "put", "(Ljava/lang/String;S)V", "jc_ser_putfield_put_short", "void", "i64", "i32")
	ser(pf, "put", "(Ljava/lang/String;I)V", "jc_ser_putfield_put_int", "void", "i64", "i32")
	ser(pf, "put", "(Ljava/lang/String;J)V", "jc_ser_putfield_put_long", "void", "i64", "i64")
	ser(pf, "put", "(Ljava/lang/String;F)V", "jc_ser_putfield_put_float", "void", "i64", "i64")
	ser(pf, "put", "(Ljava/lang/String;D)V", "jc_ser_putfield_put_double", "void", "i64", "i64")
	ser(pf, "put", "(Ljava/lang/String;Ljava/lang/Object;)V", "jc_ser_putfield_put_obj", "void", "i64", "i64")
	ser(pf, "write", "(Ljava/io/ObjectOutput;)V", "jc_ser_putfield_write", "void", "i64")
	ser(oser, "writeBoolean", "(Z)V", "jc_ser_write_boolean", "void", "i32")
	ser(oser, "writeByte", "(I)V", "jc_ser_write_byte", "void", "i32")
	ser(oser, "writeShort", "(I)V", "jc_ser_write_short", "void", "i32")
	ser(oser, "writeChar", "(I)V", "jc_ser_write_char", "void", "i32")
	ser(oser, "writeInt", "(I)V", "jc_ser_write_int", "void", "i32")
	ser(oser, "writeLong", "(J)V", "jc_ser_write_long", "void", "i64")
	ser(oser, "writeFloat", "(F)V", "jc_ser_write_float", "void", "i64")
	ser(oser, "writeDouble", "(D)V", "jc_ser_write_double", "void", "i64")
	ser(oser, "writeUTF", "(Ljava/lang/String;)V", "jc_ser_write_utf", "void", "i64")
	ser(oser, "writeBytes", "(Ljava/lang/String;)V", "jc_ser_write_bytes", "void", "i64")
	ser(oser, "writeChars", "(Ljava/lang/String;)V", "jc_ser_write_chars", "void", "i64")
	ser(oser, "flush", "()V", "jc_ser_write_flush", "void")
	ser(oser, "close", "()V", "jc_ser_write_close", "void")
	ser(oser, "reset", "()V", "jc_ser_write_reset", "void")
	ser(oser, "useProtocolVersion", "(I)V", "jc_ser_write_protocol", "void", "i32")
	ser(oser, "enableReplaceObject", "(Z)Z", "jc_ser_write_replace_enable", "i32", "i32")
	ser(oser, "annotateClass", "(Ljava/lang/Class;)V", "jc_ser_write_annotateClass_default", "void", "i64")
	ser(oser, "annotateProxyClass", "(Ljava/lang/Class;)V", "jc_ser_write_annotateClass_default", "void", "i64")
	iser := "java/io/ObjectInputStream"
	ser(iser, "<init>", "(Ljava/io/InputStream;)V", "jc_ser_read_init", "void", "i64")
	ser(iser, "<init>", "()V", "jc_ser_read_init_null", "void")
	ser(iser, "readObject", "()Ljava/lang/Object;", "jc_ser_read_object", "i64")
	ser(iser, "readUnshared", "()Ljava/lang/Object;", "jc_ser_read_unshared", "i64")
	ser(iser, "defaultReadObject", "()V", "jc_ser_read_default", "void")
	ser(iser, "readFields", "()Ljava/io/ObjectInputStream$GetField;", "jc_ser_read_readFields", "i64")
	gf := "java/io/ObjectInputStream$GetField"
	ser(gf, "getObjectStreamClass", "()Ljava/io/ObjectStreamClass;", "jc_ser_getfield_getObjectStreamClass", "i64")
	ser(gf, "defaulted", "(Ljava/lang/String;)Z", "jc_ser_getfield_defaulted", "i32", "i64")
	ser(gf, "get", "(Ljava/lang/String;Z)Z", "jc_ser_getfield_get_bool", "i32", "i64", "i32")
	ser(gf, "get", "(Ljava/lang/String;B)B", "jc_ser_getfield_get_byte", "i32", "i64", "i32")
	ser(gf, "get", "(Ljava/lang/String;C)C", "jc_ser_getfield_get_char", "i32", "i64", "i32")
	ser(gf, "get", "(Ljava/lang/String;S)S", "jc_ser_getfield_get_short", "i32", "i64", "i32")
	ser(gf, "get", "(Ljava/lang/String;I)I", "jc_ser_getfield_get_int", "i32", "i64", "i32")
	ser(gf, "get", "(Ljava/lang/String;J)J", "jc_ser_getfield_get_long", "i64", "i64", "i64")
	ser(gf, "get", "(Ljava/lang/String;F)F", "jc_ser_getfield_get_float", "i64", "i64", "i64")
	ser(gf, "get", "(Ljava/lang/String;D)D", "jc_ser_getfield_get_double", "i64", "i64", "i64")
	ser(gf, "get", "(Ljava/lang/String;Ljava/lang/Object;)Ljava/lang/Object;", "jc_ser_getfield_get_obj", "i64", "i64", "i64")
	ser(iser, "readBoolean", "()Z", "jc_ser_read_boolean", "i32")
	ser(iser, "readByte", "()B", "jc_ser_read_byte", "i32")
	ser(iser, "readUnsignedByte", "()I", "jc_ser_read_unsigned_byte", "i32")
	ser(iser, "readShort", "()S", "jc_ser_read_short", "i32")
	ser(iser, "readUnsignedShort", "()I", "jc_ser_read_unsigned_short", "i32")
	ser(iser, "readChar", "()C", "jc_ser_read_char", "i32")
	ser(iser, "readInt", "()I", "jc_ser_read_int", "i32")
	ser(iser, "readLong", "()J", "jc_ser_read_long", "i64")
	ser(iser, "readFloat", "()F", "jc_ser_read_float", "i64")
	ser(iser, "readDouble", "()D", "jc_ser_read_double", "i64")
	ser(iser, "readUTF", "()Ljava/lang/String;", "jc_ser_read_utf", "i64")
	ser(iser, "readFully", "([B)V", "jc_ser_read_fully", "void", "i64")
	ser(iser, "readFully", "([BII)V", "jc_ser_read_fully_range", "void", "i64", "i32", "i32")
	ser(iser, "skipBytes", "(I)I", "jc_ser_read_skip", "i32", "i32")
	ser(iser, "available", "()I", "jc_ser_read_available", "i32")
	ser(iser, "close", "()V", "jc_ser_read_close", "void")
	ser(iser, "enableResolveObject", "(Z)Z", "jc_ser_read_replace_enable", "i32", "i32")
	ser(iser, "resolveClass", "(Ljava/io/ObjectStreamClass;)Ljava/lang/Class;", "jc_ser_read_resolveClass_default", "i64", "i64")
	ser(iser, "setObjectInputFilter", "(Ljava/io/ObjectInputFilter;)V", "jc_ser_read_set_filter", "void", "i64")
	ser(iser, "getObjectInputFilter", "()Ljava/io/ObjectInputFilter;", "jc_ser_read_get_filter", "i64")
	osc := "java/io/ObjectStreamClass"
	add(osc, "lookup", "(Ljava/lang/Class;)Ljava/io/ObjectStreamClass;", &Intrinsic{Sym: "jc_ser_class_lookup", Ret: "i64", Params: []string{"i64", "i32"}, Extra: []string{"i32 0"}, Requires: serReq})
	add(osc, "lookupAny", "(Ljava/lang/Class;)Ljava/io/ObjectStreamClass;", &Intrinsic{Sym: "jc_ser_class_lookup", Ret: "i64", Params: []string{"i64", "i32"}, Extra: []string{"i32 1"}, Requires: serReq})
	ser(osc, "getName", "()Ljava/lang/String;", "jc_ser_class_getName", "i64")
	ser(osc, "getSerialVersionUID", "()J", "jc_ser_class_getSerialVersionUID", "i64")
	ser(osc, "getFields", "()[Ljava/io/ObjectStreamField;", "jc_ser_class_getFields", "i64")
	ser(osc, "getField", "(Ljava/lang/String;)Ljava/io/ObjectStreamField;", "jc_ser_class_getField", "i64", "i64")
	ser(osc, "forClass", "()Ljava/lang/Class;", "jc_ser_class_forClass", "i64")
	ser(osc, "toString", "()Ljava/lang/String;", "jc_ser_class_toString", "i64")
	osf := "java/io/ObjectStreamField"
	ser(osf, "<init>", "(Ljava/lang/String;Ljava/lang/Class;)V", "jc_ser_field_init", "void", "i64", "i64")
	ser(osf, "<init>", "(Ljava/lang/String;Ljava/lang/Class;Z)V", "jc_ser_field_init_unshared", "void", "i64", "i64", "i32")
	ser(osf, "getName", "()Ljava/lang/String;", "jc_ser_field_getName", "i64")
	ser(osf, "getTypeCode", "()C", "jc_ser_field_getTypeCode", "i32")
	ser(osf, "getTypeString", "()Ljava/lang/String;", "jc_ser_field_getTypeString", "i64")
	ser(osf, "getType", "()Ljava/lang/Class;", "jc_ser_field_getType", "i64")
	ser(osf, "isPrimitive", "()Z", "jc_ser_field_isPrimitive", "i32")
	ser(osf, "getOffset", "()I", "jc_ser_field_getOffset", "i32")
	ser(osf, "isUnshared", "()Z", "jc_ser_field_isUnshared", "i32")
	ser(osf, "toString", "()Ljava/lang/String;", "jc_ser_field_toString", "i64")
	fi := "jc/SerFilterInfo"
	ser(fi, "serialClass", "()Ljava/lang/Class;", "jc_ser_filter_info_serialClass", "i64")
	ser(fi, "arrayLength", "()J", "jc_ser_filter_info_arrayLength", "i64")
	ser(fi, "depth", "()J", "jc_ser_filter_info_depth", "i64")
	ser(fi, "references", "()J", "jc_ser_filter_info_references", "i64")
	ser(fi, "streamBytes", "()J", "jc_ser_filter_info_streamBytes", "i64")
	fim := "jc/SerFilterImpl"
	ser(fim, "checkInput", "(Ljava/io/ObjectInputFilter$FilterInfo;)Ljava/io/ObjectInputFilter$Status;", "jc_ser_filter_impl_checkInput", "i64", "i64")
	st := "java/io/ObjectInputFilter$Status"
	ser(st, "name", "()Ljava/lang/String;", "jc_enum_name", "i64")
	ser(st, "toString", "()Ljava/lang/String;", "jc_enum_name", "i64")
	ser(st, "ordinal", "()I", "jc_enum_ordinal", "i32")
	ser(st, "compareTo", "(Ljava/lang/Enum;)I", "jc_enum_compareTo", "i32", "i64")
	add(st, "values", "()[Ljava/io/ObjectInputFilter$Status;", &Intrinsic{Sym: "jc_ser_filter_status_values", Ret: "i64", Requires: serReq})
	add(st, "valueOf", "(Ljava/lang/String;)Ljava/io/ObjectInputFilter$Status;", &Intrinsic{Sym: "jc_ser_filter_status_valueOf", Ret: "i64", Params: []string{"i64"}, Requires: serReq})
	cfg := "java/io/ObjectInputFilter$Config"
	add(cfg, "getSerialFilter", "()Ljava/io/ObjectInputFilter;", &Intrinsic{Sym: "jc_ser_filter_get_global", Ret: "i64", Requires: serReq})
	add(cfg, "setSerialFilter", "(Ljava/io/ObjectInputFilter;)V", &Intrinsic{Sym: "jc_ser_filter_set_global", Ret: "void", Params: []string{"i64"}, Requires: serReq})
	add(cfg, "createFilter", "(Ljava/lang/String;)Ljava/io/ObjectInputFilter;", &Intrinsic{Sym: "jc_ser_filter_create", Ret: "i64", Params: []string{"i64"}, Requires: serReq})
	// Externalizable hook interfaces mirror the stream methods.
	for _, iface := range []string{"java/io/ObjectOutput", "java/io/ObjectInput"} {
		ser(iface, "writeObject", "(Ljava/lang/Object;)V", "jc_ser_write_object", "void", "i64")
		ser(iface, "writeUnshared", "(Ljava/lang/Object;)V", "jc_ser_write_unshared", "void", "i64")
		ser(iface, "writeBoolean", "(Z)V", "jc_ser_write_boolean", "void", "i32")
		ser(iface, "writeByte", "(I)V", "jc_ser_write_byte", "void", "i32")
		ser(iface, "writeShort", "(I)V", "jc_ser_write_short", "void", "i32")
		ser(iface, "writeChar", "(I)V", "jc_ser_write_char", "void", "i32")
		ser(iface, "writeInt", "(I)V", "jc_ser_write_int", "void", "i32")
		ser(iface, "writeLong", "(J)V", "jc_ser_write_long", "void", "i64")
		ser(iface, "writeFloat", "(F)V", "jc_ser_write_float", "void", "i64")
		ser(iface, "writeDouble", "(D)V", "jc_ser_write_double", "void", "i64")
		ser(iface, "writeUTF", "(Ljava/lang/String;)V", "jc_ser_write_utf", "void", "i64")
		ser(iface, "writeBytes", "(Ljava/lang/String;)V", "jc_ser_write_bytes", "void", "i64")
		ser(iface, "writeChars", "(Ljava/lang/String;)V", "jc_ser_write_chars", "void", "i64")
		ser(iface, "flush", "()V", "jc_ser_write_flush", "void")
		ser(iface, "readObject", "()Ljava/lang/Object;", "jc_ser_read_object", "i64")
		ser(iface, "readUnshared", "()Ljava/lang/Object;", "jc_ser_read_unshared", "i64")
		ser(iface, "readBoolean", "()Z", "jc_ser_read_boolean", "i32")
		ser(iface, "readByte", "()B", "jc_ser_read_byte", "i32")
		ser(iface, "readUnsignedByte", "()I", "jc_ser_read_unsigned_byte", "i32")
		ser(iface, "readShort", "()S", "jc_ser_read_short", "i32")
		ser(iface, "readUnsignedShort", "()I", "jc_ser_read_unsigned_short", "i32")
		ser(iface, "readChar", "()C", "jc_ser_read_char", "i32")
		ser(iface, "readInt", "()I", "jc_ser_read_int", "i32")
		ser(iface, "readLong", "()J", "jc_ser_read_long", "i64")
		ser(iface, "readFloat", "()F", "jc_ser_read_float", "i64")
		ser(iface, "readDouble", "()D", "jc_ser_read_double", "i64")
		ser(iface, "readUTF", "()Ljava/lang/String;", "jc_ser_read_utf", "i64")
		ser(iface, "readFully", "([B)V", "jc_ser_read_fully", "void", "i64")
		ser(iface, "readFully", "([BII)V", "jc_ser_read_fully_range", "void", "i64", "i32", "i32")
		ser(iface, "skipBytes", "(I)I", "jc_ser_read_skip", "i32", "i32")
		ser(iface, "available", "()I", "jc_ser_read_available", "i32")
		ser(iface, "close", "()V", "jc_ser_read_close", "void")
	}

	// Text formatting and system properties
	add(str, "format", "(Ljava/lang/String;[Ljava/lang/Object;)Ljava/lang/String;", &Intrinsic{Sym: "jc_format", Ret: "i64", Params: []string{"i64", "i64"}})
	add(str, "format", "(Ljava/util/Locale;Ljava/lang/String;[Ljava/lang/Object;)Ljava/lang/String;", &Intrinsic{Sym: "jc_format_locale", Ret: "i64", Params: []string{"i64", "i64", "i64"}})
	add(sys, "getProperty", "(Ljava/lang/String;)Ljava/lang/String;", &Intrinsic{Sym: "jc_system_getProperty", Ret: "i64", Params: []string{"i64"}})
	add(sys, "getProperty", "(Ljava/lang/String;Ljava/lang/String;)Ljava/lang/String;", &Intrinsic{Sym: "jc_system_getPropertyOr", Ret: "i64", Params: []string{"i64", "i64"}})
	add(sys, "setProperty", "(Ljava/lang/String;Ljava/lang/String;)Ljava/lang/String;", &Intrinsic{Sym: "jc_system_setProperty", Ret: "i64", Params: []string{"i64", "i64"}})
	add(sys, "clearProperty", "(Ljava/lang/String;)Ljava/lang/String;", &Intrinsic{Sym: "jc_system_clearProperty", Ret: "i64", Params: []string{"i64"}})
	add(sys, "getProperties", "()Ljava/util/Properties;", &Intrinsic{Sym: "jc_system_getProperties", Ret: "i64", Requires: []string{"java/util/Properties"}})
	add(sys, "getenv", "(Ljava/lang/String;)Ljava/lang/String;", &Intrinsic{Sym: "jc_system_getenv", Ret: "i64", Params: []string{"i64"}})

	// printf/format/append return the receiver so chained calls keep working.
	for _, key := range []string{
		"java/io/PrintStream|printf|(Ljava/lang/String;[Ljava/lang/Object;)Ljava/io/PrintStream;",
		"java/io/PrintStream|format|(Ljava/lang/String;[Ljava/lang/Object;)Ljava/io/PrintStream;",
		"java/io/PrintStream|append|(Ljava/lang/CharSequence;)Ljava/io/PrintStream;",
		"java/io/PrintWriter|printf|(Ljava/lang/String;[Ljava/lang/Object;)Ljava/io/PrintWriter;",
		"java/io/PrintWriter|format|(Ljava/lang/String;[Ljava/lang/Object;)Ljava/io/PrintWriter;",
	} {
		m[key].Self = true
	}

	// W2: full concurrency utility surface.
	{
		// TimeUnit conversions beyond toMillis.
		tuReq := []string{"java/util/concurrent/TimeUnit"}
		tuM := func(name, desc, sym string, params ...string) {
			add("java/util/concurrent/TimeUnit", name, desc, &Intrinsic{Sym: sym, Ret: "i64",
				Params: append([]string{"i64"}, params...), Instance: true, Requires: tuReq})
		}
		tuM("convert", "(JLjava/util/concurrent/TimeUnit;)J", "jc_timeunit_convert", "i64", "i64")
		tuM("toNanos", "(J)J", "jc_timeunit_toNanos", "i64")
		tuM("toMicros", "(J)J", "jc_timeunit_toMicros", "i64")
		tuM("toMillis", "(J)J", "jc_timeunit_toMillis", "i64")
		tuM("toSeconds", "(J)J", "jc_timeunit_toSeconds", "i64")
		tuM("toMinutes", "(J)J", "jc_timeunit_toMinutes", "i64")
		tuM("toHours", "(J)J", "jc_timeunit_toHours", "i64")
		tuM("toDays", "(J)J", "jc_timeunit_toDays", "i64")
		tuM("name", "()Ljava/lang/String;", "jc_timeunit_name", "i64")
		add("java/util/concurrent/TimeUnit", "toString", "()Ljava/lang/String;", &Intrinsic{Sym: "jc_timeunit_toString", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: tuReq})
		add("java/util/concurrent/TimeUnit", "ordinal", "()I", &Intrinsic{Sym: "jc_timeunit_ordinal", Ret: "i32", Params: []string{"i64"}, Instance: true, Requires: tuReq})
		add("java/util/concurrent/TimeUnit", "sleep", "(J)V", &Intrinsic{Sym: "jc_timeunit_sleep",
			Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Requires: tuReq})

		// Phaser.
		phReq := []string{"java/util/concurrent/Phaser", "java/util/concurrent/TimeUnit", "java/util/concurrent/TimeoutException"}
		phm := func(name, desc, sym, ret string, params ...string) {
			add("java/util/concurrent/Phaser", name, desc, &Intrinsic{Sym: sym, Ret: ret,
				Params: append([]string{"i64"}, params...), Instance: true, Requires: phReq})
		}
		add("java/util/concurrent/Phaser", "<init>", "()V", &Intrinsic{Sym: "jc_phaser_init", Ret: "void",
			Params: []string{"i64", "i32"}, Extra: []string{"i32 0"}, Instance: true, Requires: phReq})
		add("java/util/concurrent/Phaser", "<init>", "(I)V", &Intrinsic{Sym: "jc_phaser_init", Ret: "void",
			Params: []string{"i64", "i32"}, Instance: true, Requires: phReq})
		add("java/util/concurrent/Phaser", "<init>", "(Ljava/util/concurrent/Phaser;)V",
			&Intrinsic{Sym: "jc_phaser_init_parent", Ret: "void", Params: []string{"i64", "i64", "i32"},
				Extra: []string{"i32 0"}, Instance: true, Requires: phReq})
		add("java/util/concurrent/Phaser", "<init>", "(Ljava/util/concurrent/Phaser;I)V",
			&Intrinsic{Sym: "jc_phaser_init_parent", Ret: "void", Params: []string{"i64", "i64", "i32"},
				Instance: true, Requires: phReq})
		phm("register", "()I", "jc_phaser_register", "i32")
		phm("bulkRegister", "(I)I", "jc_phaser_bulkRegister", "i32", "i32")
		phm("arrive", "()I", "jc_phaser_arrive", "i32")
		phm("arriveAndDeregister", "()I", "jc_phaser_arriveAndDeregister", "i32")
		phm("arriveAndAwaitAdvance", "()I", "jc_phaser_arriveAndAwaitAdvance", "i32")
		phm("awaitAdvance", "(I)I", "jc_phaser_awaitAdvance", "i32", "i32")
		phm("awaitAdvanceInterruptibly", "(I)I", "jc_phaser_awaitAdvanceInterruptibly", "i32", "i32")
		phm("awaitAdvanceInterruptibly", "(IJLjava/util/concurrent/TimeUnit;)I",
			"jc_phaser_awaitAdvanceInterruptibly_timeout", "i32", "i32", "i64", "i64")
		phm("getPhase", "()I", "jc_phaser_getPhase", "i32")
		phm("getRegisteredParties", "()I", "jc_phaser_getRegisteredParties", "i32")
		phm("getArrivedParties", "()I", "jc_phaser_getArrivedParties", "i32")
		phm("getUnarrivedParties", "()I", "jc_phaser_getUnarrivedParties", "i32")
		phm("forceTermination", "()V", "jc_phaser_forceTermination", "void")
		phm("isTerminated", "()Z", "jc_phaser_isTerminated", "i32")
		phm("getParent", "()Ljava/util/concurrent/Phaser;", "jc_phaser_getParent", "i64")
		phm("toString", "()Ljava/lang/String;", "jc_phaser_toString", "i64")

		// Exchanger.
		exReq := []string{"java/util/concurrent/Exchanger", "java/util/concurrent/TimeUnit",
			"java/util/concurrent/TimeoutException"}
		add("java/util/concurrent/Exchanger", "<init>", "()V", &Intrinsic{Sym: "jc_exchanger_init",
			Ret: "void", Params: []string{"i64"}, Instance: true, Requires: exReq})
		add("java/util/concurrent/Exchanger", "exchange", "(Ljava/lang/Object;)Ljava/lang/Object;",
			&Intrinsic{Sym: "jc_exchanger_exchange", Ret: "i64", Params: []string{"i64", "i64"},
				Instance: true, Requires: exReq})
		add("java/util/concurrent/Exchanger", "exchange", "(Ljava/lang/Object;JLjava/util/concurrent/TimeUnit;)Ljava/lang/Object;",
			&Intrinsic{Sym: "jc_exchanger_exchange_timeout", Ret: "i64",
				Params: []string{"i64", "i64", "i64", "i64"}, Instance: true, Requires: exReq})

		// LinkedTransferQueue / TransferQueue.
		ltqReq := []string{"java/util/concurrent/LinkedTransferQueue",
			"java/util/concurrent/TransferQueue", "java/util/concurrent/BlockingQueue",
			"java/util/concurrent/TimeUnit", "java/util/Queue", "java/util/Collection",
			"java/util/Iterator", "java/util/AbstractQueue", "java/util/ArrayList"}
		ltqm := func(owner, name, desc, sym, ret string, params ...string) {
			add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret,
				Params: append([]string{"i64"}, params...), Instance: true, Requires: ltqReq})
		}
		ltqm("java/util/concurrent/LinkedTransferQueue", "<init>", "()V", "jc_ltq_init", "void")
		ltqm("java/util/concurrent/LinkedTransferQueue", "<init>", "(Ljava/util/Collection;)V", "jc_ltq_init_coll", "void", "i64")
		ltqm("java/util/concurrent/LinkedTransferQueue", "hasWaitingConsumer", "()Z", "jc_ltq_hasWaitingConsumer", "i32")
		ltqm("java/util/concurrent/LinkedTransferQueue", "getWaitingConsumerCount", "()I", "jc_ltq_waitingConsumerCount", "i32")
		add("java/util/concurrent/LinkedTransferQueue", "toArray", "()[Ljava/lang/Object;",
			&Intrinsic{Sym: "jc_coll_to_array", Ret: "i64", Params: []string{"i64", "i64"},
				Extra: []string{"i64 0"}, Instance: true, Requires: ltqReq})
		ltqm("java/util/concurrent/LinkedTransferQueue", "toArray", "([Ljava/lang/Object;)[Ljava/lang/Object;", "jc_coll_to_array", "i64", "i64")
		for _, owner := range []string{"java/util/concurrent/LinkedTransferQueue", "java/util/concurrent/TransferQueue"} {
			ltqm(owner, "add", "(Ljava/lang/Object;)Z", "jc_ltq_add", "i32", "i64")
			ltqm(owner, "offer", "(Ljava/lang/Object;)Z", "jc_ltq_offer", "i32", "i64")
			ltqm(owner, "offer", "(Ljava/lang/Object;JLjava/util/concurrent/TimeUnit;)Z", "jc_ltq_offer_timeout", "i32", "i64", "i64", "i64")
			ltqm(owner, "put", "(Ljava/lang/Object;)V", "jc_ltq_put", "void", "i64")
			ltqm(owner, "transfer", "(Ljava/lang/Object;)V", "jc_ltq_transfer", "void", "i64")
			ltqm(owner, "tryTransfer", "(Ljava/lang/Object;)Z", "jc_ltq_tryTransfer", "i32", "i64")
			ltqm(owner, "tryTransfer", "(Ljava/lang/Object;JLjava/util/concurrent/TimeUnit;)Z", "jc_ltq_tryTransfer_timeout", "i32", "i64", "i64", "i64")
			ltqm(owner, "take", "()Ljava/lang/Object;", "jc_ltq_take", "i64")
			ltqm(owner, "poll", "()Ljava/lang/Object;", "jc_ltq_poll", "i64")
			ltqm(owner, "poll", "(JLjava/util/concurrent/TimeUnit;)Ljava/lang/Object;", "jc_ltq_poll_timeout", "i64", "i64", "i64")
			ltqm(owner, "peek", "()Ljava/lang/Object;", "jc_ltq_peek", "i64")
			ltqm(owner, "size", "()I", "jc_ltq_size", "i32")
			ltqm(owner, "isEmpty", "()Z", "jc_ltq_isEmpty", "i32")
			ltqm(owner, "remainingCapacity", "()I", "jc_ltq_remaining", "i32")
			ltqm(owner, "contains", "(Ljava/lang/Object;)Z", "jc_ltq_contains", "i32", "i64")
			ltqm(owner, "remove", "(Ljava/lang/Object;)Z", "jc_ltq_remove", "i32", "i64")
			ltqm(owner, "clear", "()V", "jc_ltq_clear", "void")
			ltqm(owner, "iterator", "()Ljava/util/Iterator;", "jc_ltq_iterator", "i64")
			ltqm(owner, "toString", "()Ljava/lang/String;", "jc_ltq_to_string", "i64")
			add(owner, "drainTo", "(Ljava/util/Collection;)I",
				&Intrinsic{Sym: "jc_ltq_drainTo", Ret: "i32", Params: []string{"i64", "i64", "i32"},
					Extra: []string{"i32 2147483647"}, Instance: true, Requires: ltqReq})
			ltqm(owner, "drainTo", "(Ljava/util/Collection;I)I", "jc_ltq_drainTo", "i32", "i64", "i32")
		}

		// DelayQueue.
		delReq := []string{"java/util/concurrent/DelayQueue", "java/util/concurrent/Delayed",
			"java/util/concurrent/BlockingQueue", "java/util/concurrent/TimeUnit",
			"java/util/Queue", "java/util/Collection", "java/util/Iterator", "java/util/ArrayList"}
		delm := func(name, desc, sym, ret string, params ...string) {
			add("java/util/concurrent/DelayQueue", name, desc, &Intrinsic{Sym: sym, Ret: ret,
				Params: append([]string{"i64"}, params...), Instance: true, Requires: delReq})
		}
		delm("<init>", "()V", "jc_delay_init", "void")
		delm("<init>", "(Ljava/util/Collection;)V", "jc_delay_init_coll", "void", "i64")
		delm("add", "(Ljava/lang/Object;)Z", "jc_delay_add", "i32", "i64")
		delm("offer", "(Ljava/lang/Object;)Z", "jc_delay_offer", "i32", "i64")
		delm("offer", "(Ljava/lang/Object;JLjava/util/concurrent/TimeUnit;)Z", "jc_delay_offer_timeout", "i32", "i64", "i64", "i64")
		delm("put", "(Ljava/lang/Object;)V", "jc_delay_put", "void", "i64")
		delm("take", "()Ljava/lang/Object;", "jc_delay_take", "i64")
		delm("poll", "()Ljava/lang/Object;", "jc_delay_poll", "i64")
		delm("poll", "(JLjava/util/concurrent/TimeUnit;)Ljava/lang/Object;", "jc_delay_poll_timeout", "i64", "i64", "i64")
		delm("peek", "()Ljava/lang/Object;", "jc_delay_peek", "i64")
		delm("size", "()I", "jc_delay_size", "i32")
		delm("isEmpty", "()Z", "jc_delay_isEmpty", "i32")
		delm("remainingCapacity", "()I", "jc_delay_remaining", "i32")
		delm("contains", "(Ljava/lang/Object;)Z", "jc_delay_contains", "i32", "i64")
		delm("remove", "(Ljava/lang/Object;)Z", "jc_delay_remove", "i32", "i64")
		delm("clear", "()V", "jc_delay_clear", "void")
		delm("iterator", "()Ljava/util/Iterator;", "jc_delay_iterator", "i64")
		delm("toString", "()Ljava/lang/String;", "jc_delay_to_string", "i64")
		add("java/util/concurrent/DelayQueue", "drainTo", "(Ljava/util/Collection;)I",
			&Intrinsic{Sym: "jc_delay_drainTo", Ret: "i32", Params: []string{"i64", "i64", "i32"},
				Extra: []string{"i32 2147483647"}, Instance: true, Requires: delReq})
		delm("drainTo", "(Ljava/util/Collection;I)I", "jc_delay_drainTo", "i32", "i64", "i32")
		add("java/util/concurrent/DelayQueue", "toArray", "()[Ljava/lang/Object;",
			&Intrinsic{Sym: "jc_coll_to_array", Ret: "i64", Params: []string{"i64", "i64"},
				Extra: []string{"i64 0"}, Instance: true, Requires: delReq})
		delm("toArray", "([Ljava/lang/Object;)[Ljava/lang/Object;", "jc_coll_to_array", "i64", "i64")
		// DelayQueue's public E extends Delayed, so bytecode method references use Delayed.
		delm("add", "(Ljava/util/concurrent/Delayed;)Z", "jc_delay_add", "i32", "i64")
		delm("offer", "(Ljava/util/concurrent/Delayed;)Z", "jc_delay_offer", "i32", "i64")
		delm("offer", "(Ljava/util/concurrent/Delayed;JLjava/util/concurrent/TimeUnit;)Z", "jc_delay_offer_timeout", "i32", "i64", "i64", "i64")
		delm("put", "(Ljava/util/concurrent/Delayed;)V", "jc_delay_put", "void", "i64")
		delm("take", "()Ljava/util/concurrent/Delayed;", "jc_delay_take", "i64")
		delm("poll", "()Ljava/util/concurrent/Delayed;", "jc_delay_poll", "i64")
		delm("poll", "(JLjava/util/concurrent/TimeUnit;)Ljava/util/concurrent/Delayed;", "jc_delay_poll_timeout", "i64", "i64", "i64")
		delm("peek", "()Ljava/util/concurrent/Delayed;", "jc_delay_peek", "i64")
		delm("contains", "(Ljava/lang/Object;)Z", "jc_delay_contains", "i32", "i64")
		delm("remove", "(Ljava/lang/Object;)Z", "jc_delay_remove", "i32", "i64")

		// ConcurrentSkipListMap.
		skipReq := []string{"java/util/concurrent/ConcurrentSkipListMap",
			"java/util/Comparator", "java/util/Map$Entry", "java/util/Set",
			"java/util/Iterator", "java/util/ArrayList", "java/util/function/BiConsumer",
			"java/util/function/BiFunction", "java/util/function/Function"}
		skm := func(name, desc, sym, ret string, params ...string) {
			add("java/util/concurrent/ConcurrentSkipListMap", name, desc, &Intrinsic{Sym: sym, Ret: ret,
				Params: append([]string{"i64"}, params...), Instance: true, Requires: skipReq})
		}
		add("java/util/concurrent/ConcurrentSkipListMap", "<init>", "()V",
			&Intrinsic{Sym: "jc_skipmap_init", Ret: "void", Params: []string{"i64"}, Instance: true, Requires: skipReq})
		add("java/util/concurrent/ConcurrentSkipListMap", "<init>", "(Ljava/util/Comparator;)V",
			&Intrinsic{Sym: "jc_skipmap_init_cmp", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Requires: skipReq})
		skm("put", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;", "jc_skipmap_put", "i64", "i64", "i64")
		skm("get", "(Ljava/lang/Object;)Ljava/lang/Object;", "jc_skipmap_get", "i64", "i64")
		skm("getOrDefault", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;", "jc_skipmap_get_or", "i64", "i64", "i64")
		skm("putIfAbsent", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;", "jc_skipmap_putIfAbsent", "i64", "i64", "i64")
		skm("remove", "(Ljava/lang/Object;)Ljava/lang/Object;", "jc_skipmap_remove", "i64", "i64")
		skm("remove", "(Ljava/lang/Object;Ljava/lang/Object;)Z", "jc_skipmap_remove_kv", "i32", "i64", "i64")
		skm("containsKey", "(Ljava/lang/Object;)Z", "jc_skipmap_contains", "i32", "i64")
		skm("containsValue", "(Ljava/lang/Object;)Z", "jc_skipmap_contains_value", "i32", "i64")
		skm("replace", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;", "jc_skipmap_replace", "i64", "i64", "i64")
		skm("replace", "(Ljava/lang/Object;Ljava/lang/Object;Ljava/lang/Object;)Z", "jc_skipmap_replace_kvv", "i32", "i64", "i64", "i64")
		skm("size", "()I", "jc_skipmap_size", "i32")
		skm("isEmpty", "()Z", "jc_skipmap_isEmpty", "i32")
		skm("clear", "()V", "jc_skipmap_clear", "void")
		skm("comparator", "()Ljava/util/Comparator;", "jc_skipmap_comparator", "i64")
		skm("firstKey", "()Ljava/lang/Object;", "jc_skipmap_firstKey", "i64")
		skm("lastKey", "()Ljava/lang/Object;", "jc_skipmap_lastKey", "i64")
		skm("ceilingKey", "(Ljava/lang/Object;)Ljava/lang/Object;", "jc_skipmap_ceilingKey", "i64", "i64")
		skm("floorKey", "(Ljava/lang/Object;)Ljava/lang/Object;", "jc_skipmap_floorKey", "i64", "i64")
		skm("higherKey", "(Ljava/lang/Object;)Ljava/lang/Object;", "jc_skipmap_higherKey", "i64", "i64")
		skm("lowerKey", "(Ljava/lang/Object;)Ljava/lang/Object;", "jc_skipmap_lowerKey", "i64", "i64")
		skm("firstEntry", "()Ljava/util/Map$Entry;", "jc_skipmap_firstEntry", "i64")
		skm("lastEntry", "()Ljava/util/Map$Entry;", "jc_skipmap_lastEntry", "i64")
		skm("ceilingEntry", "(Ljava/lang/Object;)Ljava/util/Map$Entry;", "jc_skipmap_ceilingEntry", "i64", "i64")
		skm("floorEntry", "(Ljava/lang/Object;)Ljava/util/Map$Entry;", "jc_skipmap_floorEntry", "i64", "i64")
		skm("higherEntry", "(Ljava/lang/Object;)Ljava/util/Map$Entry;", "jc_skipmap_higherEntry", "i64", "i64")
		skm("lowerEntry", "(Ljava/lang/Object;)Ljava/util/Map$Entry;", "jc_skipmap_lowerEntry", "i64", "i64")
		skm("pollFirstEntry", "()Ljava/util/Map$Entry;", "jc_skipmap_pollFirstEntry", "i64")
		skm("pollLastEntry", "()Ljava/util/Map$Entry;", "jc_skipmap_pollLastEntry", "i64")
		skm("keySet", "()Ljava/util/Set;", "jc_skipmap_keySet", "i64")
		skm("keySet", "()Ljava/util/NavigableSet;", "jc_skipmap_keySet", "i64")
		skm("navigableKeySet", "()Ljava/util/NavigableSet;", "jc_skipmap_keySet", "i64")
		skm("entrySet", "()Ljava/util/Set;", "jc_skipmap_entrySet", "i64")
		skm("values", "()Ljava/util/Collection;", "jc_skipmap_values", "i64")
		skm("toString", "()Ljava/lang/String;", "jc_skipmap_to_string", "i64")
		skm("putAll", "(Ljava/util/Map;)V", "jc_skipmap_putAll", "void", "i64")
		skm("forEach", "(Ljava/util/function/BiConsumer;)V", "jc_skipmap_forEach", "void", "i64")
		skm("replaceAll", "(Ljava/util/function/BiFunction;)V", "jc_skipmap_replaceAll", "void", "i64")
		skm("computeIfAbsent", "(Ljava/lang/Object;Ljava/util/function/Function;)Ljava/lang/Object;", "jc_skipmap_computeIfAbsent", "i64", "i64", "i64")
		skm("computeIfPresent", "(Ljava/lang/Object;Ljava/util/function/BiFunction;)Ljava/lang/Object;", "jc_skipmap_computeIfPresent", "i64", "i64", "i64")
		skm("compute", "(Ljava/lang/Object;Ljava/util/function/BiFunction;)Ljava/lang/Object;", "jc_skipmap_compute", "i64", "i64", "i64")
		skm("merge", "(Ljava/lang/Object;Ljava/lang/Object;Ljava/util/function/BiFunction;)Ljava/lang/Object;", "jc_skipmap_merge", "i64", "i64", "i64", "i64")
		skm("descendingMap", "()Ljava/util/concurrent/ConcurrentNavigableMap;", "jc_skipmap_descendingMap", "i64")
		skm("descendingKeySet", "()Ljava/util/NavigableSet;", "jc_skipmap_descendingKeySet", "i64")
		skm("headMap", "(Ljava/lang/Object;)Ljava/util/NavigableMap;", "jc_skipmap_headMap", "i64", "i64", "i32")
		// overloads need explicit defaults:
		add("java/util/concurrent/ConcurrentSkipListMap", "headMap", "(Ljava/lang/Object;)Ljava/util/NavigableMap;",
			&Intrinsic{Sym: "jc_skipmap_headMap", Ret: "i64", Params: []string{"i64", "i64", "i32"},
				Extra: []string{"i32 0"}, Instance: true, Requires: skipReq})
		skm("headMap", "(Ljava/lang/Object;Z)Ljava/util/NavigableMap;", "jc_skipmap_headMap", "i64", "i64", "i32")
		add("java/util/concurrent/ConcurrentSkipListMap", "tailMap", "(Ljava/lang/Object;)Ljava/util/NavigableMap;",
			&Intrinsic{Sym: "jc_skipmap_tailMap", Ret: "i64", Params: []string{"i64", "i64", "i32"},
				Extra: []string{"i32 1"}, Instance: true, Requires: skipReq})
		skm("tailMap", "(Ljava/lang/Object;Z)Ljava/util/NavigableMap;", "jc_skipmap_tailMap", "i64", "i64", "i32")
		skm("subMap", "(Ljava/lang/Object;ZLjava/lang/Object;Z)Ljava/util/NavigableMap;", "jc_skipmap_subMap", "i64", "i64", "i32", "i64", "i32")
		skm("subMap", "(Ljava/lang/Object;ZLjava/lang/Object;Z)Ljava/util/concurrent/ConcurrentNavigableMap;", "jc_skipmap_subMap", "i64", "i64", "i32", "i64", "i32")
		skm("headMap", "(Ljava/lang/Object;)Ljava/util/concurrent/ConcurrentNavigableMap;", "jc_skipmap_headMap", "i64", "i64", "i32")
		add("java/util/concurrent/ConcurrentSkipListMap", "headMap", "(Ljava/lang/Object;)Ljava/util/concurrent/ConcurrentNavigableMap;",
			&Intrinsic{Sym: "jc_skipmap_headMap", Ret: "i64", Params: []string{"i64", "i64", "i32"},
				Extra: []string{"i32 0"}, Instance: true, Requires: skipReq})
		skm("headMap", "(Ljava/lang/Object;Z)Ljava/util/concurrent/ConcurrentNavigableMap;", "jc_skipmap_headMap", "i64", "i64", "i32")
		add("java/util/concurrent/ConcurrentSkipListMap", "tailMap", "(Ljava/lang/Object;)Ljava/util/concurrent/ConcurrentNavigableMap;",
			&Intrinsic{Sym: "jc_skipmap_tailMap", Ret: "i64", Params: []string{"i64", "i64", "i32"},
				Extra: []string{"i32 1"}, Instance: true, Requires: skipReq})
		skm("tailMap", "(Ljava/lang/Object;Z)Ljava/util/concurrent/ConcurrentNavigableMap;", "jc_skipmap_tailMap", "i64", "i64", "i32")
		// Sorted/NavigableMap interface call sites: core operations are shared with TreeMap
		// via the tree runtime; navigation bounds dispatch through these helpers.
		for _, owner := range []string{"java/util/SortedMap", "java/util/NavigableMap"} {
			for _, e := range []struct {
				name, desc, sym, ret string
				params               []string
			}{
				{"comparator", "()Ljava/util/Comparator;", "jc_skipmap_comparator", "i64", nil},
				{"ceilingKey", "(Ljava/lang/Object;)Ljava/lang/Object;", "jc_skipmap_ceilingKey", "i64", []string{"i64"}},
				{"floorKey", "(Ljava/lang/Object;)Ljava/lang/Object;", "jc_skipmap_floorKey", "i64", []string{"i64"}},
				{"higherKey", "(Ljava/lang/Object;)Ljava/lang/Object;", "jc_skipmap_higherKey", "i64", []string{"i64"}},
				{"lowerKey", "(Ljava/lang/Object;)Ljava/lang/Object;", "jc_skipmap_lowerKey", "i64", []string{"i64"}},
			} {
				add(owner, e.name, e.desc, &Intrinsic{Sym: e.sym, Ret: e.ret,
					Params: append([]string{"i64"}, e.params...), Instance: true, Requires: skipReq})
			}
		}
		for _, owner := range []string{"java/util/concurrent/ConcurrentMap"} {
			for _, e := range []struct {
				name, desc, sym, ret string
				params               []string
			}{
				{"put", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;", "jc_map_put", "i64", []string{"i64", "i64"}},
				{"get", "(Ljava/lang/Object;)Ljava/lang/Object;", "jc_map_get", "i64", []string{"i64"}},
				{"putIfAbsent", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;", "jc_map_putIfAbsent", "i64", []string{"i64", "i64"}},
				{"remove", "(Ljava/lang/Object;)Ljava/lang/Object;", "jc_map_remove", "i64", []string{"i64"}},
				{"remove", "(Ljava/lang/Object;Ljava/lang/Object;)Z", "jc_map_remove_kv", "i32", []string{"i64", "i64"}},
				{"containsKey", "(Ljava/lang/Object;)Z", "jc_map_contains", "i32", []string{"i64"}},
				{"size", "()I", "jc_map_size", "i32", nil},
				{"isEmpty", "()Z", "jc_map_isEmpty", "i32", nil},
				{"clear", "()V", "jc_map_clear", "void", nil},
				{"getOrDefault", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;", "jc_map_get_or", "i64", []string{"i64", "i64"}},
				{"putAll", "(Ljava/util/Map;)V", "jc_map_put_all", "void", []string{"i64"}},
				{"containsValue", "(Ljava/lang/Object;)Z", "jc_map_contains_value", "i32", []string{"i64"}},
				{"replace", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;", "jc_map_replace", "i64", []string{"i64", "i64"}},
				{"replace", "(Ljava/lang/Object;Ljava/lang/Object;Ljava/lang/Object;)Z", "jc_map_replace_kvv", "i32", []string{"i64", "i64", "i64"}},
				{"computeIfAbsent", "(Ljava/lang/Object;Ljava/util/function/Function;)Ljava/lang/Object;", "jc_map_computeIfAbsent", "i64", []string{"i64", "i64"}},
				{"computeIfPresent", "(Ljava/lang/Object;Ljava/util/function/BiFunction;)Ljava/lang/Object;", "jc_map_computeIfPresent", "i64", []string{"i64", "i64"}},
				{"compute", "(Ljava/lang/Object;Ljava/util/function/BiFunction;)Ljava/lang/Object;", "jc_map_compute", "i64", []string{"i64", "i64"}},
				{"merge", "(Ljava/lang/Object;Ljava/lang/Object;Ljava/util/function/BiFunction;)Ljava/lang/Object;", "jc_map_merge", "i64", []string{"i64", "i64", "i64"}},
				{"forEach", "(Ljava/util/function/BiConsumer;)V", "jc_map_forEach", "void", []string{"i64"}},
				{"replaceAll", "(Ljava/util/function/BiFunction;)V", "jc_map_replaceAll", "void", []string{"i64"}},
				{"toString", "()Ljava/lang/String;", "jc_map_to_string", "i64", nil},
				{"equals", "(Ljava/lang/Object;)Z", "jc_map_equals", "i32", []string{"i64"}},
				{"hashCode", "()I", "jc_map_hashCode", "i32", nil},
			} {
				add(owner, e.name, e.desc, &Intrinsic{Sym: e.sym, Ret: e.ret,
					Params: append([]string{"i64"}, e.params...), Instance: true, Requires: skipReq})
			}
		}
		// Map view methods work for all native map implementations.
		for _, owner := range []string{"java/util/Map", "java/util/concurrent/ConcurrentMap",
			"java/util/SortedMap", "java/util/NavigableMap"} {
			add(owner, "keySet", "()Ljava/util/Set;", &Intrinsic{Sym: "jc_map_keySet", Ret: "i64", Params: []string{"i64"}, Instance: true})
			add(owner, "entrySet", "()Ljava/util/Set;", &Intrinsic{Sym: "jc_map_entrySet", Ret: "i64", Params: []string{"i64"}, Instance: true})
			add(owner, "values", "()Ljava/util/Collection;", &Intrinsic{Sym: "jc_map_values", Ret: "i64", Params: []string{"i64"}, Instance: true})
		}

		// ConcurrentSkipListSet.
		sksReq := []string{"java/util/concurrent/ConcurrentSkipListSet",
			"java/util/concurrent/ConcurrentSkipListMap", "java/util/Comparator",
			"java/util/Collection", "java/util/Set", "java/util/Iterator",
			"java/util/ArrayList"}
		sksm := func(name, desc, sym, ret string, params ...string) {
			add("java/util/concurrent/ConcurrentSkipListSet", name, desc, &Intrinsic{Sym: sym, Ret: ret,
				Params: append([]string{"i64"}, params...), Instance: true, Requires: sksReq})
		}
		sksm("<init>", "()V", "jc_skipset_init", "void")
		sksm("<init>", "(Ljava/util/Comparator;)V", "jc_skipset_init_cmp", "void", "i64")
		sksm("<init>", "(Ljava/util/Collection;)V", "jc_skipset_init_coll", "void", "i64")
		sksm("add", "(Ljava/lang/Object;)Z", "jc_skipset_add", "i32", "i64")
		sksm("remove", "(Ljava/lang/Object;)Z", "jc_skipset_remove", "i32", "i64")
		sksm("contains", "(Ljava/lang/Object;)Z", "jc_skipset_contains", "i32", "i64")
		sksm("size", "()I", "jc_skipset_size", "i32")
		sksm("isEmpty", "()Z", "jc_skipset_isEmpty", "i32")
		sksm("clear", "()V", "jc_skipset_clear", "void")
		sksm("comparator", "()Ljava/util/Comparator;", "jc_skipset_comparator", "i64")
		sksm("first", "()Ljava/lang/Object;", "jc_skipset_first", "i64")
		sksm("last", "()Ljava/lang/Object;", "jc_skipset_last", "i64")
		sksm("ceiling", "(Ljava/lang/Object;)Ljava/lang/Object;", "jc_skipset_ceiling", "i64", "i64")
		sksm("floor", "(Ljava/lang/Object;)Ljava/lang/Object;", "jc_skipset_floor", "i64", "i64")
		sksm("higher", "(Ljava/lang/Object;)Ljava/lang/Object;", "jc_skipset_higher", "i64", "i64")
		sksm("lower", "(Ljava/lang/Object;)Ljava/lang/Object;", "jc_skipset_lower", "i64", "i64")
		sksm("pollFirst", "()Ljava/lang/Object;", "jc_skipset_pollFirst", "i64")
		sksm("pollLast", "()Ljava/lang/Object;", "jc_skipset_pollLast", "i64")
		sksm("iterator", "()Ljava/util/Iterator;", "jc_skipset_iterator", "i64")
		sksm("descendingIterator", "()Ljava/util/Iterator;", "jc_skipset_descendingIterator", "i64")
		sksm("toArray", "()[Ljava/lang/Object;", "jc_skipset_to_array", "i64", "i64")
		add("java/util/concurrent/ConcurrentSkipListSet", "toArray", "()[Ljava/lang/Object;",
			&Intrinsic{Sym: "jc_skipset_to_array", Ret: "i64", Params: []string{"i64", "i64"},
				Extra: []string{"i64 0"}, Instance: true, Requires: sksReq})
		sksm("toArray", "([Ljava/lang/Object;)[Ljava/lang/Object;", "jc_skipset_to_array", "i64", "i64")
		sksm("toString", "()Ljava/lang/String;", "jc_skipset_to_string", "i64")

		// CopyOnWriteArrayList.
		cowReq := []string{"java/util/concurrent/CopyOnWriteArrayList",
			"java/util/List", "java/util/Collection", "java/util/Iterator",
			"java/util/ArrayList"}
		cowm := func(name, desc, sym, ret string, params ...string) {
			add("java/util/concurrent/CopyOnWriteArrayList", name, desc, &Intrinsic{Sym: sym, Ret: ret,
				Params: append([]string{"i64"}, params...), Instance: true, Requires: cowReq})
		}
		cowm("<init>", "()V", "jc_cow_list_init", "void")
		cowm("<init>", "(Ljava/util/Collection;)V", "jc_cow_list_init_coll", "void", "i64")
		cowm("<init>", "([Ljava/lang/Object;)V", "jc_cow_list_init_array", "void", "i64")
		cowm("add", "(Ljava/lang/Object;)Z", "jc_cow_list_add", "i32", "i64")
		cowm("add", "(ILjava/lang/Object;)V", "jc_cow_list_add_at", "void", "i32", "i64")
		cowm("addIfAbsent", "(Ljava/lang/Object;)Z", "jc_cow_list_add_if_absent", "i32", "i64")
		cowm("addAll", "(Ljava/util/Collection;)Z", "jc_cow_list_addAll", "i32", "i64")
		cowm("addAll", "(ILjava/util/Collection;)Z", "jc_cow_list_addAll_at", "i32", "i32", "i64")
		cowm("addAllAbsent", "(Ljava/util/Collection;)I", "jc_cow_list_addAllAbsent", "i32", "i64")
		cowm("set", "(ILjava/lang/Object;)Ljava/lang/Object;", "jc_cow_list_set", "i64", "i32", "i64")
		cowm("get", "(I)Ljava/lang/Object;", "jc_cow_list_get", "i64", "i32")
		cowm("remove", "(I)Ljava/lang/Object;", "jc_cow_list_remove_at", "i64", "i32")
		cowm("remove", "(Ljava/lang/Object;)Z", "jc_cow_list_remove_obj", "i32", "i64")
		cowm("removeAll", "(Ljava/util/Collection;)Z", "jc_cow_list_removeAll", "i32", "i64")
		cowm("retainAll", "(Ljava/util/Collection;)Z", "jc_cow_list_retainAll", "i32", "i64")
		cowm("containsAll", "(Ljava/util/Collection;)Z", "jc_cow_list_containsAll", "i32", "i64")
		cowm("contains", "(Ljava/lang/Object;)Z", "jc_cow_list_contains", "i32", "i64")
		cowm("indexOf", "(Ljava/lang/Object;)I", "jc_cow_list_indexOf", "i32", "i64")
		cowm("lastIndexOf", "(Ljava/lang/Object;)I", "jc_cow_list_lastIndexOf", "i32", "i64")
		cowm("size", "()I", "jc_cow_list_size", "i32")
		cowm("isEmpty", "()Z", "jc_cow_list_isEmpty", "i32")
		cowm("clear", "()V", "jc_cow_list_clear", "void")
		cowm("iterator", "()Ljava/util/Iterator;", "jc_cow_list_iterator", "i64")
		cowm("toString", "()Ljava/lang/String;", "jc_cow_list_to_string", "i64")
		add("java/util/concurrent/CopyOnWriteArrayList", "toArray", "()[Ljava/lang/Object;",
			&Intrinsic{Sym: "jc_cow_list_to_array", Ret: "i64", Params: []string{"i64", "i64"},
				Extra: []string{"i64 0"}, Instance: true, Requires: cowReq})
		cowm("toArray", "([Ljava/lang/Object;)[Ljava/lang/Object;", "jc_cow_list_to_array", "i64", "i64")

		// CopyOnWriteArraySet.
		cowsReq := []string{"java/util/concurrent/CopyOnWriteArraySet",
			"java/util/concurrent/CopyOnWriteArrayList", "java/util/Set",
			"java/util/Collection", "java/util/Iterator", "java/util/ArrayList"}
		cowsm := func(name, desc, sym, ret string, params ...string) {
			add("java/util/concurrent/CopyOnWriteArraySet", name, desc, &Intrinsic{Sym: sym, Ret: ret,
				Params: append([]string{"i64"}, params...), Instance: true, Requires: cowsReq})
		}
		cowsm("<init>", "()V", "jc_cow_set_init", "void")
		cowsm("<init>", "(Ljava/util/Collection;)V", "jc_cow_set_init_coll", "void", "i64")
		cowsm("add", "(Ljava/lang/Object;)Z", "jc_cow_set_add", "i32", "i64")
		cowsm("remove", "(Ljava/lang/Object;)Z", "jc_cow_set_remove", "i32", "i64")
		cowsm("contains", "(Ljava/lang/Object;)Z", "jc_cow_set_contains", "i32", "i64")
		cowsm("size", "()I", "jc_cow_set_size", "i32")
		cowsm("isEmpty", "()Z", "jc_cow_set_isEmpty", "i32")
		cowsm("clear", "()V", "jc_cow_set_clear", "void")
		cowsm("iterator", "()Ljava/util/Iterator;", "jc_cow_set_iterator", "i64")
		cowsm("toString", "()Ljava/lang/String;", "jc_cow_set_to_string", "i64")
		cowsm("addAll", "(Ljava/util/Collection;)Z", "jc_cow_set_addAll", "i32", "i64")
		cowsm("addAllAbsent", "(Ljava/util/Collection;)Z", "jc_cow_set_addAllAbsent", "i32", "i64")
		cowsm("removeAll", "(Ljava/util/Collection;)Z", "jc_cow_set_removeAll", "i32", "i64")
		cowsm("retainAll", "(Ljava/util/Collection;)Z", "jc_cow_set_retainAll", "i32", "i64")
		cowsm("containsAll", "(Ljava/util/Collection;)Z", "jc_cow_set_containsAll", "i32", "i64")
		add("java/util/concurrent/CopyOnWriteArraySet", "toArray", "()[Ljava/lang/Object;",
			&Intrinsic{Sym: "jc_coll_to_array", Ret: "i64", Params: []string{"i64", "i64"},
				Extra: []string{"i64 0"}, Instance: true, Requires: cowsReq})
		cowsm("toArray", "([Ljava/lang/Object;)[Ljava/lang/Object;", "jc_coll_to_array", "i64", "i64")

		// ScheduledExecutorService.
		schedReq := []string{"java/util/concurrent/ScheduledThreadPoolExecutor",
			"java/util/concurrent/ScheduledExecutorService", "java/util/concurrent/Executors",
			"java/util/concurrent/ScheduledFuture", "java/util/concurrent/Future",
			"java/util/concurrent/FutureTask", "java/util/concurrent/TimeUnit",
			"java/lang/Runnable", "java/util/concurrent/Callable"}
		add("java/util/concurrent/Executors", "newScheduledThreadPool",
			"(I)Ljava/util/concurrent/ScheduledExecutorService;",
			&Intrinsic{Sym: "jc_sched_new_fixed", Ret: "i64", Params: []string{"i32"}, Requires: schedReq})
		add("java/util/concurrent/Executors", "newSingleThreadScheduledExecutor",
			"()Ljava/util/concurrent/ScheduledExecutorService;",
			&Intrinsic{Sym: "jc_sched_new_single", Ret: "i64", Requires: schedReq})
		add("java/util/concurrent/Executors", "newScheduledThreadPool",
			"(ILjava/util/concurrent/ThreadFactory;)Ljava/util/concurrent/ScheduledExecutorService;",
			&Intrinsic{Sym: "jc_sched_new_fixed_tf", Ret: "i64", Params: []string{"i32", "i64"}, Requires: schedReq})
		add("java/util/concurrent/Executors", "newSingleThreadScheduledExecutor",
			"(Ljava/util/concurrent/ThreadFactory;)Ljava/util/concurrent/ScheduledExecutorService;",
			&Intrinsic{Sym: "jc_sched_new_single_tf", Ret: "i64", Params: []string{"i64"}, Requires: schedReq})
		add("java/util/concurrent/ScheduledThreadPoolExecutor", "<init>", "(I)V",
			&Intrinsic{Sym: "jc_sched_init", Ret: "void", Params: []string{"i64", "i32"}, Instance: true, Requires: schedReq})
		add("java/util/concurrent/ScheduledThreadPoolExecutor", "<init>", "(ILjava/util/concurrent/ThreadFactory;)V",
			&Intrinsic{Sym: "jc_sched_init_tf", Ret: "void", Params: []string{"i64", "i32", "i64"}, Instance: true, Requires: schedReq})
		add("java/util/concurrent/ScheduledThreadPoolExecutor", "<init>", "(ILjava/util/concurrent/RejectedExecutionHandler;)V",
			&Intrinsic{Sym: "jc_sched_init_tf", Ret: "void", Params: []string{"i64", "i32", "i64"}, Instance: true, Requires: schedReq})
		for _, owner := range []string{"java/util/concurrent/ScheduledExecutorService",
			"java/util/concurrent/ScheduledThreadPoolExecutor"} {
			add(owner, "schedule", "(Ljava/lang/Runnable;JLjava/util/concurrent/TimeUnit;)Ljava/util/concurrent/ScheduledFuture;",
				&Intrinsic{Sym: "jc_sched_schedule_runnable", Ret: "i64", Params: []string{"i64", "i64", "i64", "i64"}, Instance: true, Requires: schedReq})
			add(owner, "schedule", "(Ljava/util/concurrent/Callable;JLjava/util/concurrent/TimeUnit;)Ljava/util/concurrent/ScheduledFuture;",
				&Intrinsic{Sym: "jc_sched_schedule_callable", Ret: "i64", Params: []string{"i64", "i64", "i64", "i64"}, Instance: true, Requires: schedReq})
			add(owner, "scheduleAtFixedRate", "(Ljava/lang/Runnable;JJLjava/util/concurrent/TimeUnit;)Ljava/util/concurrent/ScheduledFuture;",
				&Intrinsic{Sym: "jc_sched_schedule_at_fixed_rate", Ret: "i64", Params: []string{"i64", "i64", "i64", "i64", "i64"}, Instance: true, Requires: schedReq})
			add(owner, "scheduleWithFixedDelay", "(Ljava/lang/Runnable;JJLjava/util/concurrent/TimeUnit;)Ljava/util/concurrent/ScheduledFuture;",
				&Intrinsic{Sym: "jc_sched_schedule_with_fixed_delay", Ret: "i64", Params: []string{"i64", "i64", "i64", "i64", "i64"}, Instance: true, Requires: schedReq})
			add(owner, "execute", "(Ljava/lang/Runnable;)V", &Intrinsic{Sym: "jc_exec_execute", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Requires: schedReq})
			add(owner, "submit", "(Ljava/util/concurrent/Callable;)Ljava/util/concurrent/Future;",
				&Intrinsic{Sym: "jc_exec_submit", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: schedReq})
			add(owner, "submit", "(Ljava/lang/Runnable;)Ljava/util/concurrent/Future;",
				&Intrinsic{Sym: "jc_exec_submit_runnable", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: schedReq})
			add(owner, "submit", "(Ljava/lang/Runnable;Ljava/lang/Object;)Ljava/util/concurrent/Future;",
				&Intrinsic{Sym: "jc_exec_submit_runnable_result", Ret: "i64", Params: []string{"i64", "i64", "i64"}, Instance: true, Requires: schedReq})
			add(owner, "shutdown", "()V", &Intrinsic{Sym: "jc_exec_shutdown", Ret: "void", Params: []string{"i64"}, Instance: true, Requires: schedReq})
			add(owner, "shutdownNow", "()Ljava/util/List;", &Intrinsic{Sym: "jc_exec_shutdown_now_list", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: schedReq})
			add(owner, "isShutdown", "()Z", &Intrinsic{Sym: "jc_exec_isShutdown", Ret: "i32", Params: []string{"i64"}, Instance: true, Requires: schedReq})
			add(owner, "isTerminated", "()Z", &Intrinsic{Sym: "jc_exec_isTerminated", Ret: "i32", Params: []string{"i64"}, Instance: true, Requires: schedReq})
			add(owner, "awaitTermination", "(JLjava/util/concurrent/TimeUnit;)Z",
				&Intrinsic{Sym: "jc_exec_awaitTermination", Ret: "i32", Params: []string{"i64", "i64", "i64"}, Instance: true, Requires: schedReq})
		}
		for _, owner := range []string{"java/util/concurrent/ExecutorService", "java/util/concurrent/ScheduledExecutorService"} {
			add(owner, "submit", "(Ljava/lang/Runnable;Ljava/lang/Object;)Ljava/util/concurrent/Future;",
				&Intrinsic{Sym: "jc_exec_submit_runnable_result", Ret: "i64", Params: []string{"i64", "i64", "i64"}, Instance: true, Requires: schedReq})
			add(owner, "isTerminated", "()Z", &Intrinsic{Sym: "jc_exec_isTerminated", Ret: "i32", Params: []string{"i64"}, Instance: true, Requires: schedReq})
			add(owner, "awaitTermination", "(JLjava/util/concurrent/TimeUnit;)Z",
				&Intrinsic{Sym: "jc_exec_awaitTermination", Ret: "i32", Params: []string{"i64", "i64", "i64"}, Instance: true, Requires: schedReq})
		}
		schedFutReq := []string{"java/util/concurrent/ScheduledFuture", "java/util/concurrent/Delayed",
			"java/util/concurrent/Future", "java/util/concurrent/TimeUnit"}
		for _, owner := range []string{"java/util/concurrent/ScheduledFuture", "java/util/concurrent/FutureTask"} {
			add(owner, "getDelay", "(Ljava/util/concurrent/TimeUnit;)J",
				&Intrinsic{Sym: "jc_future_getDelay", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: schedFutReq})
		}
		for _, owner := range []string{"java/util/concurrent/ScheduledFuture", "java/util/concurrent/Future", "java/util/concurrent/FutureTask"} {
			add(owner, "isCancelled", "()Z", &Intrinsic{Sym: "jc_future_isCancelled", Ret: "i32", Params: []string{"i64"}, Instance: true})
		}
		add("java/util/concurrent/ScheduledFuture", "get", "()Ljava/lang/Object;",
			&Intrinsic{Sym: "jc_future_get", Ret: "i64", Params: []string{"i64"}, Instance: true})
		add("java/util/concurrent/ScheduledFuture", "get", "(JLjava/util/concurrent/TimeUnit;)Ljava/lang/Object;",
			&Intrinsic{Sym: "jc_future_get_unit", Ret: "i64", Params: []string{"i64", "i64", "i64"}, Instance: true, Requires: schedFutReq})
		add("java/util/concurrent/ScheduledFuture", "cancel", "(Z)Z",
			&Intrinsic{Sym: "jc_future_cancel", Ret: "i32", Params: []string{"i64", "i32"}, Instance: true})
		add("java/util/concurrent/ScheduledFuture", "isDone", "()Z",
			&Intrinsic{Sym: "jc_future_isDone", Ret: "i32", Params: []string{"i64"}, Instance: true})

		// ExecutorCompletionService.
		ecsReq := []string{"java/util/concurrent/ExecutorCompletionService",
			"java/util/concurrent/CompletionService", "java/util/concurrent/Executor",
			"java/util/concurrent/LinkedBlockingQueue", "java/util/concurrent/FutureTask",
			"java/util/concurrent/BlockingQueue", "java/util/concurrent/TimeUnit",
			"java/util/concurrent/Future", "java/util/concurrent/Callable",
			"java/lang/Runnable"}
		add("java/util/concurrent/ExecutorCompletionService", "<init>", "(Ljava/util/concurrent/Executor;)V",
			&Intrinsic{Sym: "jc_ecs_init", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Requires: ecsReq})
		add("java/util/concurrent/ExecutorCompletionService", "<init>", "(Ljava/util/concurrent/Executor;Ljava/util/concurrent/BlockingQueue;)V",
			&Intrinsic{Sym: "jc_ecs_init_queue", Ret: "void", Params: []string{"i64", "i64", "i64"}, Instance: true, Requires: ecsReq})
		for _, owner := range []string{"java/util/concurrent/ExecutorCompletionService", "java/util/concurrent/CompletionService"} {
			add(owner, "submit", "(Ljava/util/concurrent/Callable;)Ljava/util/concurrent/Future;",
				&Intrinsic{Sym: "jc_ecs_submit_callable", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: ecsReq})
			add(owner, "submit", "(Ljava/lang/Runnable;Ljava/lang/Object;)Ljava/util/concurrent/Future;",
				&Intrinsic{Sym: "jc_ecs_submit_runnable_result", Ret: "i64", Params: []string{"i64", "i64", "i64"}, Instance: true, Requires: ecsReq})
			add(owner, "take", "()Ljava/util/concurrent/Future;",
				&Intrinsic{Sym: "jc_ecs_take", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: ecsReq})
			add(owner, "poll", "()Ljava/util/concurrent/Future;",
				&Intrinsic{Sym: "jc_ecs_poll", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: ecsReq})
			add(owner, "poll", "(JLjava/util/concurrent/TimeUnit;)Ljava/util/concurrent/Future;",
				&Intrinsic{Sym: "jc_ecs_poll_timeout", Ret: "i64", Params: []string{"i64", "i64", "i64"}, Instance: true, Requires: ecsReq})
		}
	}

	// Remaining java.util collections (W4 follow-up).
	mapOwners := []string{"java/util/HashMap", "java/util/LinkedHashMap",
		"java/util/IdentityHashMap", "java/util/WeakHashMap", "java/util/EnumMap",
		"java/util/Map", "java/util/SortedMap", "java/util/NavigableMap"}
	mapReq := []string{"java/util/Set", "java/util/Iterator", "java/util/NoSuchElementException",
		"java/util/Map$Entry"}
	fnReq := []string{"java/util/function/Function"}
	bifnReq := []string{"java/util/function/BiFunction"}
	biconsReq := []string{"java/util/function/BiConsumer"}
	for _, owner := range mapOwners {
		add(owner, "put", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;",
			&Intrinsic{Sym: "jc_map_put", Ret: "i64", Params: []string{"i64", "i64", "i64"}, Instance: true})
		add(owner, "get", "(Ljava/lang/Object;)Ljava/lang/Object;",
			&Intrinsic{Sym: "jc_map_get", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true})
		add(owner, "getOrDefault", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;",
			&Intrinsic{Sym: "jc_map_get_or", Ret: "i64", Params: []string{"i64", "i64", "i64"}, Instance: true})
		add(owner, "containsKey", "(Ljava/lang/Object;)Z",
			&Intrinsic{Sym: "jc_map_contains", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})
		add(owner, "containsValue", "(Ljava/lang/Object;)Z",
			&Intrinsic{Sym: "jc_map_contains_value", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})
		add(owner, "remove", "(Ljava/lang/Object;)Ljava/lang/Object;",
			&Intrinsic{Sym: "jc_map_remove", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true})
		add(owner, "remove", "(Ljava/lang/Object;Ljava/lang/Object;)Z",
			&Intrinsic{Sym: "jc_map_remove_kv", Ret: "i32", Params: []string{"i64", "i64", "i64"}, Instance: true})
		add(owner, "size", "()I", &Intrinsic{Sym: "jc_map_size", Ret: "i32", Params: []string{"i64"}, Instance: true})
		add(owner, "isEmpty", "()Z", &Intrinsic{Sym: "jc_map_isEmpty", Ret: "i32", Params: []string{"i64"}, Instance: true})
		add(owner, "clear", "()V", &Intrinsic{Sym: "jc_map_clear", Ret: "void", Params: []string{"i64"}, Instance: true})
		add(owner, "putAll", "(Ljava/util/Map;)V",
			&Intrinsic{Sym: "jc_map_put_all", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
		add(owner, "keySet", "()Ljava/util/Set;",
			&Intrinsic{Sym: "jc_map_keySet", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: mapReq})
		add(owner, "entrySet", "()Ljava/util/Set;",
			&Intrinsic{Sym: "jc_map_entrySet", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: mapReq})
		add(owner, "values", "()Ljava/util/Collection;",
			&Intrinsic{Sym: "jc_map_values", Ret: "i64", Params: []string{"i64"}, Instance: true})
		add(owner, "toString", "()Ljava/lang/String;",
			&Intrinsic{Sym: "jc_map_to_string", Ret: "i64", Params: []string{"i64"}, Instance: true})
		add(owner, "equals", "(Ljava/lang/Object;)Z",
			&Intrinsic{Sym: "jc_map_equals", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})
		add(owner, "hashCode", "()I",
			&Intrinsic{Sym: "jc_map_hashCode", Ret: "i32", Params: []string{"i64"}, Instance: true})
		add(owner, "putIfAbsent", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;",
			&Intrinsic{Sym: "jc_map_putIfAbsent", Ret: "i64", Params: []string{"i64", "i64", "i64"}, Instance: true})
		add(owner, "replace", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;",
			&Intrinsic{Sym: "jc_map_replace", Ret: "i64", Params: []string{"i64", "i64", "i64"}, Instance: true})
		add(owner, "replace", "(Ljava/lang/Object;Ljava/lang/Object;Ljava/lang/Object;)Z",
			&Intrinsic{Sym: "jc_map_replace_kvv", Ret: "i32", Params: []string{"i64", "i64", "i64", "i64"}, Instance: true})
		add(owner, "computeIfAbsent", "(Ljava/lang/Object;Ljava/util/function/Function;)Ljava/lang/Object;",
			&Intrinsic{Sym: "jc_map_computeIfAbsent", Ret: "i64", Params: []string{"i64", "i64", "i64"}, Instance: true, Requires: fnReq})
		add(owner, "computeIfPresent", "(Ljava/lang/Object;Ljava/util/function/BiFunction;)Ljava/lang/Object;",
			&Intrinsic{Sym: "jc_map_computeIfPresent", Ret: "i64", Params: []string{"i64", "i64", "i64"}, Instance: true, Requires: bifnReq})
		add(owner, "compute", "(Ljava/lang/Object;Ljava/util/function/BiFunction;)Ljava/lang/Object;",
			&Intrinsic{Sym: "jc_map_compute", Ret: "i64", Params: []string{"i64", "i64", "i64"}, Instance: true, Requires: bifnReq})
		add(owner, "merge", "(Ljava/lang/Object;Ljava/lang/Object;Ljava/util/function/BiFunction;)Ljava/lang/Object;",
			&Intrinsic{Sym: "jc_map_merge", Ret: "i64", Params: []string{"i64", "i64", "i64", "i64"}, Instance: true, Requires: bifnReq})
		add(owner, "forEach", "(Ljava/util/function/BiConsumer;)V",
			&Intrinsic{Sym: "jc_map_forEach", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Requires: biconsReq})
		add(owner, "replaceAll", "(Ljava/util/function/BiFunction;)V",
			&Intrinsic{Sym: "jc_map_replaceAll", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Requires: bifnReq})
		add(owner, "search", "(Ljava/util/function/BiFunction;)Ljava/lang/Object;",
			&Intrinsic{Sym: "jc_map_search", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: bifnReq})
	}

	// Map constructors, including capacity/load-factor and copy forms.
	add("java/util/HashMap", "<init>", "(Ljava/util/Map;)V", &Intrinsic{Sym: "jc_map_init_copy_flags", Ret: "void", Params: []string{"i64", "i64", "i32"}, Extra: []string{"i32 0"}, Instance: true})
	add("java/util/HashMap", "<init>", "(IF)V", &Intrinsic{Sym: "jc_map_init_cap_f", Ret: "void", Params: []string{"i64", "i32", "i64"}, Instance: true})
	add("java/util/LinkedHashMap", "<init>", "(IF)V", &Intrinsic{Sym: "jc_map_init_cap_f", Ret: "void", Params: []string{"i64", "i32", "i64"}, Instance: true})
	add("java/util/LinkedHashMap", "<init>", "(IFZ)V", &Intrinsic{Sym: "jc_map_init_access_f", Ret: "void", Params: []string{"i64", "i32", "i64", "i32"}, Instance: true})
	add("java/util/LinkedHashMap", "<init>", "(Ljava/util/Map;)V", &Intrinsic{Sym: "jc_map_init_copy_flags", Ret: "void", Params: []string{"i64", "i64", "i32"}, Extra: []string{"i32 0"}, Instance: true})
	add("java/util/IdentityHashMap", "<init>", "()V", &Intrinsic{Sym: "jc_map_init_identity", Ret: "void", Params: []string{"i64", "i32"}, Extra: []string{"i32 0"}, Instance: true})
	add("java/util/IdentityHashMap", "<init>", "(I)V", &Intrinsic{Sym: "jc_map_init_identity", Ret: "void", Params: []string{"i64", "i32"}, Instance: true})
	add("java/util/IdentityHashMap", "<init>", "(IF)V", &Intrinsic{Sym: "jc_map_init_identity_f", Ret: "void", Params: []string{"i64", "i32", "i64"}, Instance: true})
	add("java/util/IdentityHashMap", "<init>", "(Ljava/util/Map;)V", &Intrinsic{Sym: "jc_map_init_copy_flags", Ret: "void", Params: []string{"i64", "i64", "i32"}, Extra: []string{"i32 1"}, Instance: true})
	add("java/util/WeakHashMap", "<init>", "()V", &Intrinsic{Sym: "jc_map_init_weak", Ret: "void", Params: []string{"i64", "i32"}, Extra: []string{"i32 0"}, Instance: true})
	add("java/util/WeakHashMap", "<init>", "(I)V", &Intrinsic{Sym: "jc_map_init_weak", Ret: "void", Params: []string{"i64", "i32"}, Instance: true})
	add("java/util/WeakHashMap", "<init>", "(IF)V", &Intrinsic{Sym: "jc_map_init_weak_f", Ret: "void", Params: []string{"i64", "i32", "i64"}, Instance: true})
	add("java/util/WeakHashMap", "<init>", "(Ljava/util/Map;)V", &Intrinsic{Sym: "jc_map_init_copy_flags", Ret: "void", Params: []string{"i64", "i64", "i32"}, Extra: []string{"i32 4"}, Instance: true})
	for _, owner := range []string{"java/util/HashMap", "java/util/LinkedHashMap", "java/util/IdentityHashMap", "java/util/WeakHashMap"} {
		add(owner, "clone", "()Ljava/lang/Object;", &Intrinsic{Sym: "jc_map_clone", Ret: "i64", Params: []string{"i64"}, Instance: true})
	}
	add("java/util/EnumMap", "<init>", "(Ljava/lang/Class;)V", &Intrinsic{Sym: "jc_enummap_init_class", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
	add("java/util/EnumMap", "<init>", "(Ljava/util/EnumMap;)V", &Intrinsic{Sym: "jc_enummap_init_copy", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
	add("java/util/EnumMap", "<init>", "(Ljava/util/Map;)V", &Intrinsic{Sym: "jc_enummap_init_map", Ret: "void", Params: []string{"i64", "i64"}, Instance: true})
	add("java/util/EnumMap", "put", "(Ljava/lang/Enum;Ljava/lang/Object;)Ljava/lang/Object;",
		&Intrinsic{Sym: "jc_map_put", Ret: "i64", Params: []string{"i64", "i64", "i64"}, Instance: true})
	add("java/util/EnumMap", "clone", "()Ljava/util/EnumMap;", &Intrinsic{Sym: "jc_map_clone", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/util/EnumMap", "clone", "()Ljava/lang/Object;", &Intrinsic{Sym: "jc_map_clone", Ret: "i64", Params: []string{"i64"}, Instance: true})

	// EnumSet factories and instance methods.
	esReq := []string{"java/util/EnumSet", "java/util/Set", "java/util/Collection",
		"java/util/Iterator", "java/util/NoSuchElementException"}
	add("java/util/EnumSet", "allOf", "(Ljava/lang/Class;)Ljava/util/EnumSet;",
		&Intrinsic{Sym: "jc_enumset_allOf", Ret: "i64", Params: []string{"i64"}, Requires: esReq})
	add("java/util/EnumSet", "noneOf", "(Ljava/lang/Class;)Ljava/util/EnumSet;",
		&Intrinsic{Sym: "jc_enumset_noneOf", Ret: "i64", Params: []string{"i64"}, Requires: esReq})
	add("java/util/EnumSet", "of", "(Ljava/lang/Enum;)Ljava/util/EnumSet;",
		&Intrinsic{Sym: "jc_enumset_of_1", Ret: "i64", Params: []string{"i64"}, Requires: esReq})
	add("java/util/EnumSet", "of", "(Ljava/lang/Enum;Ljava/lang/Enum;)Ljava/util/EnumSet;",
		&Intrinsic{Sym: "jc_enumset_of_2", Ret: "i64", Params: []string{"i64", "i64"}, Requires: esReq})
	add("java/util/EnumSet", "of", "(Ljava/lang/Enum;Ljava/lang/Enum;Ljava/lang/Enum;)Ljava/util/EnumSet;",
		&Intrinsic{Sym: "jc_enumset_of_3", Ret: "i64", Params: []string{"i64", "i64", "i64"}, Requires: esReq})
	add("java/util/EnumSet", "of", "(Ljava/lang/Enum;Ljava/lang/Enum;Ljava/lang/Enum;Ljava/lang/Enum;)Ljava/util/EnumSet;",
		&Intrinsic{Sym: "jc_enumset_of_4", Ret: "i64", Params: []string{"i64", "i64", "i64", "i64"}, Requires: esReq})
	add("java/util/EnumSet", "of", "(Ljava/lang/Enum;Ljava/lang/Enum;Ljava/lang/Enum;Ljava/lang/Enum;Ljava/lang/Enum;)Ljava/util/EnumSet;",
		&Intrinsic{Sym: "jc_enumset_of_5", Ret: "i64", Params: []string{"i64", "i64", "i64", "i64", "i64"}, Requires: esReq})
	add("java/util/EnumSet", "of", "(Ljava/lang/Enum;[Ljava/lang/Enum;)Ljava/util/EnumSet;",
		&Intrinsic{Sym: "jc_enumset_of_varargs", Ret: "i64", Params: []string{"i64", "i64"}, Requires: esReq})
	add("java/util/EnumSet", "copyOf", "(Ljava/util/EnumSet;)Ljava/util/EnumSet;",
		&Intrinsic{Sym: "jc_enumset_copyOf_set", Ret: "i64", Params: []string{"i64"}, Requires: esReq})
	add("java/util/EnumSet", "copyOf", "(Ljava/util/Collection;)Ljava/util/EnumSet;",
		&Intrinsic{Sym: "jc_enumset_copyOf_coll", Ret: "i64", Params: []string{"i64"}, Requires: esReq})
	add("java/util/EnumSet", "complementOf", "(Ljava/util/EnumSet;)Ljava/util/EnumSet;",
		&Intrinsic{Sym: "jc_enumset_complementOf", Ret: "i64", Params: []string{"i64"}, Requires: esReq})
	add("java/util/EnumSet", "range", "(Ljava/lang/Enum;Ljava/lang/Enum;)Ljava/util/EnumSet;",
		&Intrinsic{Sym: "jc_enumset_range", Ret: "i64", Params: []string{"i64", "i64"}, Requires: esReq})
	esm := func(name, desc, sym, ret string, params ...string) {
		add("java/util/EnumSet", name, desc, &Intrinsic{Sym: sym, Ret: ret,
			Params: append([]string{"i64"}, params...), Instance: true, Requires: esReq})
	}
	esm("add", "(Ljava/lang/Object;)Z", "jc_set_add", "i32", "i64")
	esm("remove", "(Ljava/lang/Object;)Z", "jc_set_remove", "i32", "i64")
	esm("contains", "(Ljava/lang/Object;)Z", "jc_set_contains", "i32", "i64")
	esm("size", "()I", "jc_set_size", "i32")
	esm("isEmpty", "()Z", "jc_set_isEmpty", "i32")
	esm("clear", "()V", "jc_set_clear", "void")
	esm("iterator", "()Ljava/util/Iterator;", "jc_set_iterator", "i64")
	esm("toString", "()Ljava/lang/String;", "jc_set_to_string", "i64")
	esm("addAll", "(Ljava/util/Collection;)Z", "jc_set_addAll", "i32", "i64")
	esm("removeAll", "(Ljava/util/Collection;)Z", "jc_set_removeAll", "i32", "i64")
	esm("retainAll", "(Ljava/util/Collection;)Z", "jc_set_retainAll", "i32", "i64")
	esm("containsAll", "(Ljava/util/Collection;)Z", "jc_set_containsAll", "i32", "i64")
	add("java/util/EnumSet", "toArray", "()[Ljava/lang/Object;",
		&Intrinsic{Sym: "jc_coll_to_array", Ret: "i64", Params: []string{"i64", "i64"}, Extra: []string{"i64 0"}, Instance: true, Requires: []string{"[Ljava/lang/Object;"}})
	add("java/util/EnumSet", "toArray", "([Ljava/lang/Object;)[Ljava/lang/Object;",
		&Intrinsic{Sym: "jc_coll_to_array", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: []string{"[Ljava/lang/Object;"}})
	add("java/util/EnumSet", "clone", "()Ljava/util/EnumSet;", &Intrinsic{Sym: "jc_enumset_clone", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/util/EnumSet", "clone", "()Ljava/lang/Object;", &Intrinsic{Sym: "jc_enumset_clone", Ret: "i64", Params: []string{"i64"}, Instance: true})

	// BitSet.
	add("java/util/BitSet", "<init>", "()V",
		&Intrinsic{Sym: "jc_bitset_init", Ret: "void", Params: []string{"i64", "i32"}, Extra: []string{"i32 64"}, Instance: true})
	add("java/util/BitSet", "<init>", "(I)V",
		&Intrinsic{Sym: "jc_bitset_init", Ret: "void", Params: []string{"i64", "i32"}, Instance: true})
	bsm := func(name, desc, sym, ret string, params ...string) {
		add("java/util/BitSet", name, desc, &Intrinsic{Sym: sym, Ret: ret,
			Params: append([]string{"i64"}, params...), Instance: true})
	}
	bsm("set", "(I)V", "jc_bitset_set", "void", "i32")
	bsm("set", "(IZ)V", "jc_bitset_set_value", "void", "i32", "i32")
	bsm("set", "(II)V", "jc_bitset_set_range", "void", "i32", "i32")
	bsm("set", "(IIZ)V", "jc_bitset_set_range_value", "void", "i32", "i32", "i32")
	bsm("clear", "()V", "jc_bitset_clear", "void")
	bsm("clear", "(I)V", "jc_bitset_clear_bit", "void", "i32")
	bsm("clear", "(II)V", "jc_bitset_clear_range", "void", "i32", "i32")
	bsm("flip", "(I)V", "jc_bitset_flip", "void", "i32")
	bsm("flip", "(II)V", "jc_bitset_flip_range", "void", "i32", "i32")
	bsm("get", "(I)Z", "jc_bitset_get", "i32", "i32")
	bsm("get", "(II)Ljava/util/BitSet;", "jc_bitset_get_range", "i64", "i32", "i32")
	bsm("cardinality", "()I", "jc_bitset_cardinality", "i32")
	bsm("size", "()I", "jc_bitset_size", "i32")
	bsm("length", "()I", "jc_bitset_length", "i32")
	bsm("isEmpty", "()Z", "jc_bitset_isEmpty", "i32")
	bsm("nextSetBit", "(I)I", "jc_bitset_nextSetBit", "i32", "i32")
	bsm("nextClearBit", "(I)I", "jc_bitset_nextClearBit", "i32", "i32")
	bsm("previousSetBit", "(I)I", "jc_bitset_previousSetBit", "i32", "i32")
	bsm("previousClearBit", "(I)I", "jc_bitset_previousClearBit", "i32", "i32")
	bsm("intersects", "(Ljava/util/BitSet;)Z", "jc_bitset_intersects", "i32", "i64")
	bsm("and", "(Ljava/util/BitSet;)V", "jc_bitset_and", "void", "i64")
	bsm("or", "(Ljava/util/BitSet;)V", "jc_bitset_or", "void", "i64")
	bsm("xor", "(Ljava/util/BitSet;)V", "jc_bitset_xor", "void", "i64")
	bsm("andNot", "(Ljava/util/BitSet;)V", "jc_bitset_andNot", "void", "i64")
	bsm("equals", "(Ljava/lang/Object;)Z", "jc_bitset_equals", "i32", "i64")
	bsm("hashCode", "()I", "jc_bitset_hashCode", "i32")
	bsm("toString", "()Ljava/lang/String;", "jc_bitset_toString", "i64")
	add("java/util/BitSet", "toLongArray", "()[J",
		&Intrinsic{Sym: "jc_bitset_toLongArray", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: []string{"[J"}})
	add("java/util/BitSet", "toByteArray", "()[B",
		&Intrinsic{Sym: "jc_bitset_toByteArray", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: []string{"[B"}})
	add("java/util/BitSet", "valueOf", "([J)Ljava/util/BitSet;",
		&Intrinsic{Sym: "jc_bitset_valueOf_long", Ret: "i64", Params: []string{"i64"}, Requires: []string{"[J"}})
	add("java/util/BitSet", "valueOf", "([B)Ljava/util/BitSet;",
		&Intrinsic{Sym: "jc_bitset_valueOf_byte", Ret: "i64", Params: []string{"i64"}, Requires: []string{"[B"}})
	add("java/util/BitSet", "clone", "()Ljava/lang/Object;",
		&Intrinsic{Sym: "jc_bitset_clone", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/util/BitSet", "stream", "()Ljava/util/stream/IntStream;",
		&Intrinsic{Sym: "jc_bitset_stream", Ret: "i64", Params: []string{"i64"}, Instance: true,
			Requires: []string{"java/util/stream/IntStream", "java/util/stream/Stream", "java/util/ArrayList", "java/util/List", "java/lang/Integer"}})

	// Collection / Set interface additions for wrappers and EnumSet.
	collOwners := []string{"java/util/ArrayList", "java/util/LinkedList", "java/util/ArrayDeque",
		"java/util/HashSet", "java/util/LinkedHashSet", "java/util/TreeSet", "java/util/EnumSet",
		"java/util/List", "java/util/Set", "java/util/Collection",
		"java/util/SequencedCollection", "java/util/SequencedSet"}
	for _, owner := range collOwners {
		add(owner, "addAll", "(Ljava/util/Collection;)Z",
			&Intrinsic{Sym: "jc_coll_addAll", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})
		add(owner, "removeAll", "(Ljava/util/Collection;)Z",
			&Intrinsic{Sym: "jc_coll_removeAll", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})
		add(owner, "retainAll", "(Ljava/util/Collection;)Z",
			&Intrinsic{Sym: "jc_coll_retainAll", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})
		add(owner, "containsAll", "(Ljava/util/Collection;)Z",
			&Intrinsic{Sym: "jc_coll_containsAll", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})
	}
	add("java/util/List", "toArray", "([Ljava/lang/Object;)[Ljava/lang/Object;",
		&Intrinsic{Sym: "jc_coll_to_array", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true})
	add("java/util/List", "toArray", "()[Ljava/lang/Object;",
		&Intrinsic{Sym: "jc_coll_to_array", Ret: "i64", Params: []string{"i64", "i64"}, Extra: []string{"i64 0"}, Instance: true})
	add("java/util/List", "containsAll", "(Ljava/util/Collection;)Z",
		&Intrinsic{Sym: "jc_coll_containsAll", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})

	// Collections wrappers.
	add("java/util/Collections", "unmodifiableCollection", "(Ljava/util/Collection;)Ljava/util/Collection;",
		&Intrinsic{Sym: "jc_collections_unmodifiable_collection", Ret: "i64", Params: []string{"i64", "i32"}, Extra: []string{"i32 0"}, Requires: []string{"java/util/Collections$UnmodifiableCollection"}})
	add("java/util/Collections", "synchronizedCollection", "(Ljava/util/Collection;)Ljava/util/Collection;",
		&Intrinsic{Sym: "jc_collections_synchronized_collection", Ret: "i64", Params: []string{"i64", "i32"}, Extra: []string{"i32 0"}, Requires: []string{"java/util/Collections$SynchronizedCollection"}})
	add("java/util/Collections", "synchronizedList", "(Ljava/util/List;)Ljava/util/List;",
		&Intrinsic{Sym: "jc_collections_synchronized_list", Ret: "i64", Params: []string{"i64"}, Requires: []string{"java/util/Collections$SynchronizedList"}})
	add("java/util/Collections", "synchronizedMap", "(Ljava/util/Map;)Ljava/util/Map;",
		&Intrinsic{Sym: "jc_collections_synchronized_map", Ret: "i64", Params: []string{"i64"}, Requires: []string{"java/util/Collections$SynchronizedMap", "java/util/Collections$SynchronizedSet", "java/util/Collections$SynchronizedCollection"}})
	add("java/util/Collections", "synchronizedSet", "(Ljava/util/Set;)Ljava/util/Set;",
		&Intrinsic{Sym: "jc_collections_synchronized_set", Ret: "i64", Params: []string{"i64"}, Requires: []string{"java/util/Collections$SynchronizedSet"}})
	add("java/util/Collections", "unmodifiableSortedSet", "(Ljava/util/SortedSet;)Ljava/util/SortedSet;",
		&Intrinsic{Sym: "jc_collections_unmodifiable_sorted_set", Ret: "i64", Params: []string{"i64"}, Requires: []string{"java/util/Collections$UnmodifiableSortedSet", "java/util/SortedSet"}})
	add("java/util/Collections", "unmodifiableNavigableSet", "(Ljava/util/NavigableSet;)Ljava/util/NavigableSet;",
		&Intrinsic{Sym: "jc_collections_unmodifiable_navigable_set", Ret: "i64", Params: []string{"i64"}, Requires: []string{"java/util/Collections$UnmodifiableNavigableSet", "java/util/NavigableSet", "java/util/SortedSet"}})
	add("java/util/Collections", "unmodifiableSortedMap", "(Ljava/util/SortedMap;)Ljava/util/SortedMap;",
		&Intrinsic{Sym: "jc_collections_unmodifiable_sorted_map", Ret: "i64", Params: []string{"i64"}, Requires: []string{"java/util/Collections$UnmodifiableSortedMap", "java/util/Collections$UnmodifiableMap", "java/util/Collections$UnmodifiableSet", "java/util/Collections$UnmodifiableCollection", "java/util/SortedMap"}})
	add("java/util/Collections", "unmodifiableNavigableMap", "(Ljava/util/NavigableMap;)Ljava/util/NavigableMap;",
		&Intrinsic{Sym: "jc_collections_unmodifiable_navigable_map", Ret: "i64", Params: []string{"i64"}, Requires: []string{"java/util/Collections$UnmodifiableNavigableMap", "java/util/Collections$UnmodifiableMap", "java/util/Collections$UnmodifiableSet", "java/util/Collections$UnmodifiableCollection", "java/util/NavigableMap", "java/util/SortedMap"}})
	add("java/util/Collections", "synchronizedSortedSet", "(Ljava/util/SortedSet;)Ljava/util/SortedSet;",
		&Intrinsic{Sym: "jc_collections_synchronized_sorted_set", Ret: "i64", Params: []string{"i64"}, Requires: []string{"java/util/Collections$SynchronizedSortedSet", "java/util/SortedSet"}})
	add("java/util/Collections", "synchronizedNavigableSet", "(Ljava/util/NavigableSet;)Ljava/util/NavigableSet;",
		&Intrinsic{Sym: "jc_collections_synchronized_navigable_set", Ret: "i64", Params: []string{"i64"}, Requires: []string{"java/util/Collections$SynchronizedNavigableSet", "java/util/NavigableSet", "java/util/SortedSet"}})
	add("java/util/Collections", "synchronizedSortedMap", "(Ljava/util/SortedMap;)Ljava/util/SortedMap;",
		&Intrinsic{Sym: "jc_collections_synchronized_sorted_map", Ret: "i64", Params: []string{"i64"}, Requires: []string{"java/util/Collections$SynchronizedSortedMap", "java/util/Collections$SynchronizedMap", "java/util/Collections$SynchronizedSet", "java/util/Collections$SynchronizedCollection", "java/util/SortedMap"}})
	add("java/util/Collections", "synchronizedNavigableMap", "(Ljava/util/NavigableMap;)Ljava/util/NavigableMap;",
		&Intrinsic{Sym: "jc_collections_synchronized_navigable_map", Ret: "i64", Params: []string{"i64"}, Requires: []string{"java/util/Collections$SynchronizedNavigableMap", "java/util/Collections$SynchronizedMap", "java/util/Collections$SynchronizedSet", "java/util/Collections$SynchronizedCollection", "java/util/NavigableMap", "java/util/SortedMap"}})

	// Structural equals/hashCode for List and Set implementations and wrappers.
	for _, owner := range []string{"java/util/ArrayList", "java/util/LinkedList", "java/util/ArrayDeque",
		"java/util/List"} {
		add(owner, "equals", "(Ljava/lang/Object;)Z",
			&Intrinsic{Sym: "jc_list_equals", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})
		add(owner, "hashCode", "()I",
			&Intrinsic{Sym: "jc_list_hashCode", Ret: "i32", Params: []string{"i64"}, Instance: true})
	}
	for _, owner := range []string{"java/util/HashSet", "java/util/LinkedHashSet", "java/util/TreeSet",
		"java/util/EnumSet", "java/util/Set", "java/util/Collection",
		"java/util/SequencedSet", "java/util/SequencedCollection",
		"java/util/SortedSet", "java/util/NavigableSet"} {
		add(owner, "equals", "(Ljava/lang/Object;)Z",
			&Intrinsic{Sym: "jc_set_equals", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})
		add(owner, "hashCode", "()I",
			&Intrinsic{Sym: "jc_set_hashCode", Ret: "i32", Params: []string{"i64"}, Instance: true})
	}

	// TreeSet collection constructor and SortedSet/NavigableSet interface dispatch.
	add("java/util/TreeSet", "<init>", "(Ljava/util/Collection;)V",
		&Intrinsic{Sym: "jc_treeset_init_coll", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Requires: treeReq})
	add("java/util/TreeSet", "<init>", "(Ljava/util/SortedSet;)V",
		&Intrinsic{Sym: "jc_treeset_init_coll", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Requires: treeReq})
	add("java/util/TreeSet", "clear", "()V",
		&Intrinsic{Sym: "jc_treeset_clear", Ret: "void", Params: []string{"i64"}, Instance: true})
	add("java/util/TreeSet", "comparator", "()Ljava/util/Comparator;",
		&Intrinsic{Sym: "jc_treeset_comparator", Ret: "i64", Params: []string{"i64"}, Instance: true})
	for _, owner := range []string{"java/util/SortedSet", "java/util/NavigableSet"} {
		add(owner, "size", "()I", &Intrinsic{Sym: "jc_coll_size", Ret: "i32", Params: []string{"i64"}, Instance: true})
		add(owner, "isEmpty", "()Z", &Intrinsic{Sym: "jc_coll_isEmpty", Ret: "i32", Params: []string{"i64"}, Instance: true})
		add(owner, "contains", "(Ljava/lang/Object;)Z", &Intrinsic{Sym: "jc_coll_contains", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})
		add(owner, "add", "(Ljava/lang/Object;)Z", &Intrinsic{Sym: "jc_coll_add", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})
		add(owner, "remove", "(Ljava/lang/Object;)Z", &Intrinsic{Sym: "jc_coll_remove_obj", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})
		add(owner, "clear", "()V", &Intrinsic{Sym: "jc_coll_clear", Ret: "void", Params: []string{"i64"}, Instance: true})
		add(owner, "iterator", "()Ljava/util/Iterator;", &Intrinsic{Sym: "jc_coll_iterator", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: []string{"java/util/Iterator", "java/util/NoSuchElementException"}})
		add(owner, "toString", "()Ljava/lang/String;", &Intrinsic{Sym: "jc_coll_to_string", Ret: "i64", Params: []string{"i64"}, Instance: true})
		add(owner, "addAll", "(Ljava/util/Collection;)Z", &Intrinsic{Sym: "jc_coll_addAll", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})
		add(owner, "removeAll", "(Ljava/util/Collection;)Z", &Intrinsic{Sym: "jc_coll_removeAll", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})
		add(owner, "retainAll", "(Ljava/util/Collection;)Z", &Intrinsic{Sym: "jc_coll_retainAll", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})
		add(owner, "containsAll", "(Ljava/util/Collection;)Z", &Intrinsic{Sym: "jc_coll_containsAll", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})
		add(owner, "toArray", "()[Ljava/lang/Object;", &Intrinsic{Sym: "jc_coll_to_array", Ret: "i64", Params: []string{"i64", "i64"}, Extra: []string{"i64 0"}, Instance: true})
		add(owner, "toArray", "([Ljava/lang/Object;)[Ljava/lang/Object;", &Intrinsic{Sym: "jc_coll_to_array", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true})
		add(owner, "first", "()Ljava/lang/Object;", &Intrinsic{Sym: "jc_treeset_first", Ret: "i64", Params: []string{"i64"}, Instance: true})
		add(owner, "last", "()Ljava/lang/Object;", &Intrinsic{Sym: "jc_treeset_last", Ret: "i64", Params: []string{"i64"}, Instance: true})
		add(owner, "comparator", "()Ljava/util/Comparator;", &Intrinsic{Sym: "jc_treeset_comparator", Ret: "i64", Params: []string{"i64"}, Instance: true})
		add(owner, "stream", "()Ljava/util/stream/Stream;", &Intrinsic{Sym: "jc_stream_source", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: streamReq})
	}

	// ArrayDeque / LinkedList extra edge operations.
	for _, owner := range []string{"java/util/LinkedList", "java/util/ArrayDeque", "java/util/Deque"} {
		add(owner, "<init>", "(Ljava/util/Collection;)V",
			&Intrinsic{Sym: "jc_list_init_coll", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Requires: dequeReq})
		add(owner, "removeLastOccurrence", "(Ljava/lang/Object;)Z",
			&Intrinsic{Sym: "jc_list_remove_last_obj", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true, Requires: dequeReq})
		add(owner, "descendingIterator", "()Ljava/util/Iterator;",
			&Intrinsic{Sym: "jc_list_descending_iterator", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: dequeReq})
		add(owner, "toArray", "([Ljava/lang/Object;)[Ljava/lang/Object;",
			&Intrinsic{Sym: "jc_list_to_array", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: dequeReq})
	}

	// sun.misc.Unsafe and jdk.internal.misc.Unsafe. The runtime functions take
	// the raw ABI values directly; the Java receiver is ignored.
	unsafeReq := []string{"java/lang/reflect/Field", "java/lang/Class",
		"java/lang/InstantiationException", "java/lang/IllegalArgumentException",
		"java/lang/SecurityException", "java/lang/UnsupportedOperationException",
		"java/lang/ArrayIndexOutOfBoundsException", "java/lang/NullPointerException",
		"java/lang/InternalError", "java/lang/ClassFormatError",
		"java/lang/NoClassDefFoundError", "java/lang/LinkageError"}
	unsafeTypes := []struct {
		name string
		desc string
		kind int
	}{
		{"Boolean", "Z", 0}, {"Byte", "B", 1}, {"Short", "S", 2}, {"Char", "C", 3},
		{"Int", "I", 4}, {"Long", "J", 5}, {"Float", "F", 6}, {"Double", "D", 7},
		{"Object", "Ljava/lang/Object;", 8}, {"Reference", "Ljava/lang/Object;", 8},
	}
	for _, owner := range []string{"sun/misc/Unsafe", "jdk/internal/misc/Unsafe"} {
		uadd := func(name, desc string, in *Intrinsic) {
			in.Requires = unsafeReq
			for range in.Extra {
				in.Params = append(in.Params, "i32")
			}
			add(owner, name, desc, in)
		}
		if owner == "sun/misc/Unsafe" {
			uadd("getUnsafe", "()Lsun/misc/Unsafe;", &Intrinsic{Sym: "jc_unsafe_sun_getUnsafe", Ret: "i64"})
		} else {
			uadd("getUnsafe", "()Ljdk/internal/misc/Unsafe;", &Intrinsic{Sym: "jc_unsafe_internal_getUnsafe", Ret: "i64"})
		}
		for _, t := range unsafeTypes {
			kind := fmt.Sprintf("i32 %d", t.kind)
			getObjDesc := "(Ljava/lang/Object;J)" + t.desc
			putObjDesc := "(Ljava/lang/Object;J" + t.desc + ")V"
			for _, g := range []struct {
				pfx   string
				order int
			}{{"", 0}, {"Volatile", 3}, {"Acquire", 1}, {"Opaque", 4}} {
				uadd("get"+t.name+g.pfx, getObjDesc,
					&Intrinsic{Sym: "jc_unsafe_getObj", Ret: "i64", Params: []string{"i64", "i64"},
						Extra: []string{kind, fmt.Sprintf("i32 %d", g.order)}})
			}
			for _, p := range []struct {
				pfx   string
				order int
			}{{"", 0}, {"Volatile", 3}, {"Release", 2}, {"Opaque", 4}} {
				uadd("put"+t.name+p.pfx, putObjDesc,
					&Intrinsic{Sym: "jc_unsafe_putObj", Ret: "void", Params: []string{"i64", "i64", "i64"},
						Extra: []string{kind, fmt.Sprintf("i32 %d", p.order)}})
			}
			uadd("putOrdered"+t.name, putObjDesc,
				&Intrinsic{Sym: "jc_unsafe_putObj", Ret: "void", Params: []string{"i64", "i64", "i64"},
					Extra: []string{kind, "i32 2"}})
			uadd("get"+t.name, "(J)"+t.desc,
				&Intrinsic{Sym: "jc_unsafe_getRaw", Ret: "i64", Params: []string{"i64"}, Extra: []string{kind, "i32 0"}})
			uadd("put"+t.name, "(J"+t.desc+")V",
				&Intrinsic{Sym: "jc_unsafe_putRaw", Ret: "void", Params: []string{"i64", "i64"}, Extra: []string{kind, "i32 0"}})
			casDesc := "(Ljava/lang/Object;J" + t.desc + t.desc + ")Z"
			exchDesc := "(Ljava/lang/Object;J" + t.desc + t.desc + ")" + t.desc
			for _, nm := range []string{"compareAndSwap" + t.name, "compareAndSet" + t.name} {
				uadd(nm, casDesc, &Intrinsic{Sym: "jc_unsafe_casObj", Ret: "i32",
					Params: []string{"i64", "i64", "i64", "i64"}, Extra: []string{kind}})
			}
			for _, sfx := range []string{"", "Plain", "Acquire", "Release"} {
				uadd("weakCompareAndSet"+t.name+sfx, casDesc, &Intrinsic{Sym: "jc_unsafe_casObj", Ret: "i32",
					Params: []string{"i64", "i64", "i64", "i64"}, Extra: []string{kind}})
			}
			for _, sfx := range []string{"", "Acquire", "Release"} {
				uadd("compareAndExchange"+t.name+sfx, exchDesc, &Intrinsic{Sym: "jc_unsafe_casExchangeObj", Ret: "i64",
					Params: []string{"i64", "i64", "i64", "i64"}, Extra: []string{kind}})
			}
			gsDesc := "(Ljava/lang/Object;J" + t.desc + ")" + t.desc
			for _, sfx := range []string{"", "Acquire", "Release"} {
				uadd("getAndSet"+t.name+sfx, gsDesc, &Intrinsic{Sym: "jc_unsafe_getAndSetObj", Ret: "i64",
					Params: []string{"i64", "i64", "i64"}, Extra: []string{kind}})
				uadd("getAndAdd"+t.name+sfx, gsDesc, &Intrinsic{Sym: "jc_unsafe_getAndAddObj", Ret: "i64",
					Params: []string{"i64", "i64", "i64"}, Extra: []string{kind}})
			}
		}
		uadd("getAddress", "(Ljava/lang/Object;J)J", &Intrinsic{Sym: "jc_unsafe_getObj", Ret: "i64",
			Params: []string{"i64", "i64"}, Extra: []string{"i32 5", "i32 0"}})
		uadd("putAddress", "(Ljava/lang/Object;JJ)V", &Intrinsic{Sym: "jc_unsafe_putObj", Ret: "void",
			Params: []string{"i64", "i64", "i64"}, Extra: []string{"i32 5", "i32 0"}})
		uadd("getAddress", "(J)J", &Intrinsic{Sym: "jc_unsafe_getRaw", Ret: "i64",
			Params: []string{"i64"}, Extra: []string{"i32 5", "i32 0"}})
		uadd("putAddress", "(JJ)V", &Intrinsic{Sym: "jc_unsafe_putRaw", Ret: "void",
			Params: []string{"i64", "i64"}, Extra: []string{"i32 5", "i32 0"}})
		uadd("getUncompressedObject", "(J)Ljava/lang/Object;", &Intrinsic{Sym: "jc_unsafe_getUncompressedObject", Ret: "i64", Params: []string{"i64"}})
		for _, t := range unsafeTypes {
			if t.name == "Object" || t.name == "Reference" || t.name == "Boolean" || t.name == "Float" || t.name == "Double" {
				continue
			}
			kind := fmt.Sprintf("i32 %d", t.kind)
			for _, op := range []struct {
				name string
				op   int
			}{{"Or", 0}, {"And", 1}, {"Xor", 2}} {
				desc := "(Ljava/lang/Object;J" + t.desc + ")" + t.desc
				for _, sfx := range []string{"", "Acquire", "Release"} {
					uadd("getAndBitwise"+op.name+t.name+sfx, desc, &Intrinsic{Sym: "jc_unsafe_bitwiseObj", Ret: "i64",
						Params: []string{"i64", "i64", "i64"}, Extra: []string{kind, fmt.Sprintf("i32 %d", op.op)}})
				}
			}
		}
		for _, op := range []struct {
			name string
			op   int
		}{{"Or", 0}, {"And", 1}, {"Xor", 2}} {
			uadd("getAndBitwise"+op.name+"Boolean", "(Ljava/lang/Object;JZ)Z", &Intrinsic{Sym: "jc_unsafe_bitwiseObj", Ret: "i64",
				Params: []string{"i64", "i64", "i64"}, Extra: []string{"i32 0", fmt.Sprintf("i32 %d", op.op)}})
			for _, sfx := range []string{"Acquire", "Release"} {
				uadd("getAndBitwise"+op.name+"Boolean"+sfx, "(Ljava/lang/Object;JZ)Z", &Intrinsic{Sym: "jc_unsafe_bitwiseObj", Ret: "i64",
					Params: []string{"i64", "i64", "i64"}, Extra: []string{"i32 0", fmt.Sprintf("i32 %d", op.op)}})
			}
		}
		uadd("allocateMemory", "(J)J", &Intrinsic{Sym: "jc_unsafe_allocateMemory", Ret: "i64", Params: []string{"i64"}})
		uadd("reallocateMemory", "(JJ)J", &Intrinsic{Sym: "jc_unsafe_reallocateMemory", Ret: "i64", Params: []string{"i64", "i64"}})
		uadd("freeMemory", "(J)V", &Intrinsic{Sym: "jc_unsafe_freeMemory", Ret: "void", Params: []string{"i64"}})
		uadd("setMemory", "(Ljava/lang/Object;JJB)V", &Intrinsic{Sym: "jc_unsafe_setMemoryObj", Ret: "void",
			Params: []string{"i64", "i64", "i64", "i32"}})
		uadd("setMemory", "(JJB)V", &Intrinsic{Sym: "jc_unsafe_setMemoryRaw", Ret: "void",
			Params: []string{"i64", "i64", "i32"}})
		uadd("copyMemory", "(Ljava/lang/Object;JLjava/lang/Object;JJ)V", &Intrinsic{Sym: "jc_unsafe_copyMemoryObj", Ret: "void",
			Params: []string{"i64", "i64", "i64", "i64", "i64"}})
		uadd("copyMemory", "(JJJ)V", &Intrinsic{Sym: "jc_unsafe_copyMemoryRaw", Ret: "void",
			Params: []string{"i64", "i64", "i64"}})
		uadd("copySwapMemory", "(Ljava/lang/Object;JLjava/lang/Object;JJJ)V", &Intrinsic{Sym: "jc_unsafe_copySwapMemoryObj", Ret: "void",
			Params: []string{"i64", "i64", "i64", "i64", "i64", "i64"}})
		uadd("copySwapMemory", "(JJJJ)V", &Intrinsic{Sym: "jc_unsafe_copySwapMemoryRaw", Ret: "void",
			Params: []string{"i64", "i64", "i64", "i64"}})
		uadd("writebackMemory", "(JJ)V", &Intrinsic{Sym: "jc_noop", Ret: "void", DropArgs: true})
		uadd("objectFieldOffset", "(Ljava/lang/reflect/Field;)J", &Intrinsic{Sym: "jc_unsafe_objectFieldOffset", Ret: "i64", Params: []string{"i64"}})
		uadd("objectFieldOffset", "(Ljava/lang/Class;Ljava/lang/String;)J", &Intrinsic{Sym: "jc_unsafe_objectFieldOffsetName", Ret: "i64", Params: []string{"i64", "i64"}})
		uadd("staticFieldOffset", "(Ljava/lang/reflect/Field;)J", &Intrinsic{Sym: "jc_unsafe_staticFieldOffset", Ret: "i64", Params: []string{"i64"}})
		uadd("staticFieldBase", "(Ljava/lang/reflect/Field;)Ljava/lang/Object;", &Intrinsic{Sym: "jc_unsafe_staticFieldBase", Ret: "i64", Params: []string{"i64"}})
		uadd("shouldBeInitialized", "(Ljava/lang/Class;)Z", &Intrinsic{Sym: "jc_unsafe_shouldBeInitialized", Ret: "i32", Params: []string{"i64"}})
		uadd("ensureClassInitialized", "(Ljava/lang/Class;)V", &Intrinsic{Sym: "jc_unsafe_ensureClassInitialized", Ret: "void", Params: []string{"i64"}})
		uadd("arrayBaseOffset", "(Ljava/lang/Class;)I", &Intrinsic{Sym: "jc_unsafe_arrayBaseOffset", Ret: "i32", Params: []string{"i64"}})
		uadd("arrayIndexScale", "(Ljava/lang/Class;)I", &Intrinsic{Sym: "jc_unsafe_arrayIndexScale", Ret: "i32", Params: []string{"i64"}})
		uadd("addressSize", "()I", &Intrinsic{Sym: "jc_unsafe_addressSize", Ret: "i32"})
		uadd("pageSize", "()I", &Intrinsic{Sym: "jc_unsafe_pageSize", Ret: "i32"})
		uadd("dataCacheLineFlushSize", "()I", &Intrinsic{Sym: "jc_unsafe_dataCacheLineFlushSize", Ret: "i32"})
		uadd("dataCacheLineAlignDown", "(J)J", &Intrinsic{Sym: "jc_unsafe_dataCacheLineAlignDown", Ret: "i64", Params: []string{"i64"}})
		uadd("isWritebackEnabled", "()Z", &Intrinsic{Sym: "jc_unsafe_isWritebackEnabled", Ret: "i32"})
		uadd("allocateInstance", "(Ljava/lang/Class;)Ljava/lang/Object;", &Intrinsic{Sym: "jc_unsafe_allocateInstance", Ret: "i64", Params: []string{"i64"}})
		uadd("allocateUninitializedArray", "(Ljava/lang/Class;I)Ljava/lang/Object;", &Intrinsic{Sym: "jc_unsafe_allocateUninitializedArray", Ret: "i64", Params: []string{"i64", "i32"}})
		uadd("throwException", "(Ljava/lang/Throwable;)V", &Intrinsic{Sym: "jc_unsafe_throwException", Ret: "void", Params: []string{"i64"}})
		uadd("defineClass", "(Ljava/lang/String;[BIILjava/lang/ClassLoader;Ljava/security/ProtectionDomain;)Ljava/lang/Class;",
			&Intrinsic{Sym: "jc_unsafe_defineClass", Ret: "i64", Params: []string{"i64", "i64", "i32", "i32", "i64", "i64"}})
		uadd("defineClass0", "(Ljava/lang/String;[BIILjava/lang/ClassLoader;Ljava/security/ProtectionDomain;)Ljava/lang/Class;",
			&Intrinsic{Sym: "jc_unsafe_defineClass", Ret: "i64", Params: []string{"i64", "i64", "i32", "i32", "i64", "i64"}})
		uadd("getLoadAverage", "([DI)I", &Intrinsic{Sym: "jc_unsafe_getLoadAverage", Ret: "i32", Params: []string{"i64", "i32"}})
		uadd("park", "(ZJ)V", &Intrinsic{Sym: "jc_unsafe_park", Ret: "void", Params: []string{"i32", "i64"}})
		uadd("unpark", "(Ljava/lang/Object;)V", &Intrinsic{Sym: "jc_unsafe_unpark", Ret: "void", Params: []string{"i64"}})
		uadd("loadFence", "()V", &Intrinsic{Sym: "jc_unsafe_loadFence", Ret: "void"})
		uadd("loadLoadFence", "()V", &Intrinsic{Sym: "jc_unsafe_loadFence", Ret: "void"})
		uadd("storeFence", "()V", &Intrinsic{Sym: "jc_unsafe_storeFence", Ret: "void"})
		uadd("storeStoreFence", "()V", &Intrinsic{Sym: "jc_unsafe_storeFence", Ret: "void"})
		uadd("fullFence", "()V", &Intrinsic{Sym: "jc_unsafe_fullFence", Ret: "void"})
		uadd("invokeCleaner", "(Ljava/nio/ByteBuffer;)V", &Intrinsic{Sym: "jc_noop", Ret: "void", DropArgs: true})
		uadd("isBigEndian", "()Z", &Intrinsic{Sym: "jc_false", Ret: "i32"})
		uadd("unalignedAccess", "()Z", &Intrinsic{Sym: "jc_true", Ret: "i32"})
		for _, t := range []struct {
			name string
			desc string
			kind int
		}{{"Long", "J", 5}, {"Int", "I", 4}, {"Short", "S", 2}, {"Char", "C", 3}} {
			kind := fmt.Sprintf("i32 %d", t.kind)
			uadd("get"+t.name+"Unaligned", "(Ljava/lang/Object;J)"+t.desc, &Intrinsic{Sym: "jc_unsafe_getObj", Ret: "i64",
				Params: []string{"i64", "i64"}, Extra: []string{kind, "i32 0"}})
			uadd("get"+t.name+"Unaligned", "(Ljava/lang/Object;JZ)"+t.desc, &Intrinsic{Sym: "jc_unsafe_getUnaligned", Ret: "i64",
				Params: []string{"i64", "i64", "i32"}, Extra: []string{kind}})
			uadd("put"+t.name+"Unaligned", "(Ljava/lang/Object;J"+t.desc+")V", &Intrinsic{Sym: "jc_unsafe_putObj", Ret: "void",
				Params: []string{"i64", "i64", "i64"}, Extra: []string{kind, "i32 0"}})
			uadd("put"+t.name+"Unaligned", "(Ljava/lang/Object;J"+t.desc+"Z)V", &Intrinsic{Sym: "jc_unsafe_putUnaligned", Ret: "void",
				Params: []string{"i64", "i64", "i64", "i32"}, Extra: []string{kind}})
		}
	}

	// Every java.math operation can raise the standard runtime exceptions even
	// when the program only catches a superclass.
	for key, in := range m {
		if strings.HasPrefix(key, "java/math/") {
			for _, req := range []string{"java/lang/ArithmeticException", "java/lang/NumberFormatException",
				"java/lang/IllegalArgumentException", "java/lang/NullPointerException"} {
				found := false
				for _, have := range in.Requires {
					if have == req {
						found = true
						break
					}
				}
				if !found {
					in.Requires = append(in.Requires, req)
				}
			}
		}
	}
	// Locale, Currency, ResourceBundle, Calendar, TimeZone, collation and CLDR.
	localeReq := []string{"java/util/Locale", "java/util/Locale$Category", "java/util/Locale$Builder",
		"java/lang/Enum", "java/util/MissingResourceException", "java/util/IllformedLocaleException",
		"[Ljava/lang/String;", "[Ljava/util/Locale;"}
	locm := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret,
			Params: append([]string{"i64"}, params...), Instance: true, Requires: localeReq})
	}
	locm("java/util/Locale", "<init>", "()V", "jc_locale_init", "void")
	locm("java/util/Locale", "<init>", "(Ljava/lang/String;)V", "jc_locale_init_str", "void", "i64")
	locm("java/util/Locale", "<init>", "(Ljava/lang/String;Ljava/lang/String;)V", "jc_locale_init_lc", "void", "i64", "i64")
	locm("java/util/Locale", "<init>", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)V", "jc_locale_init_lcv", "void", "i64", "i64", "i64")
	locm("java/util/Locale", "getLanguage", "()Ljava/lang/String;", "jc_locale_getLanguage", "i64")
	locm("java/util/Locale", "getCountry", "()Ljava/lang/String;", "jc_locale_getCountry", "i64")
	locm("java/util/Locale", "getVariant", "()Ljava/lang/String;", "jc_locale_getVariant", "i64")
	locm("java/util/Locale", "getScript", "()Ljava/lang/String;", "jc_locale_getScript", "i64")
	locm("java/util/Locale", "toString", "()Ljava/lang/String;", "jc_locale_toString", "i64")
	locm("java/util/Locale", "toLanguageTag", "()Ljava/lang/String;", "jc_locale_toLanguageTag", "i64")
	locm("java/util/Locale", "equals", "(Ljava/lang/Object;)Z", "jc_locale_equals", "i32", "i64")
	locm("java/util/Locale", "hashCode", "()I", "jc_locale_hashCode", "i32")
	locm("java/util/Locale", "clone", "()Ljava/lang/Object;", "jc_locale_clone", "i64")
	locm("java/util/Locale", "getDisplayLanguage", "()Ljava/lang/String;", "jc_locale_getDisplayLanguage", "i64")
	locm("java/util/Locale", "getDisplayLanguage", "(Ljava/util/Locale;)Ljava/lang/String;", "jc_locale_getDisplayLanguage_loc", "i64", "i64")
	locm("java/util/Locale", "getDisplayCountry", "()Ljava/lang/String;", "jc_locale_getDisplayCountry", "i64")
	locm("java/util/Locale", "getDisplayCountry", "(Ljava/util/Locale;)Ljava/lang/String;", "jc_locale_getDisplayCountry_loc", "i64", "i64")
	locm("java/util/Locale", "getDisplayName", "()Ljava/lang/String;", "jc_locale_getDisplayName", "i64")
	locm("java/util/Locale", "getDisplayName", "(Ljava/util/Locale;)Ljava/lang/String;", "jc_locale_getDisplayName_loc", "i64", "i64")
	locm("java/util/Locale", "getDisplayVariant", "()Ljava/lang/String;", "jc_locale_getDisplayVariant", "i64")
	locm("java/util/Locale", "getDisplayVariant", "(Ljava/util/Locale;)Ljava/lang/String;", "jc_locale_getDisplayVariant_loc", "i64", "i64")
	locm("java/util/Locale", "getDisplayScript", "()Ljava/lang/String;", "jc_locale_getDisplayScript", "i64")
	locm("java/util/Locale", "getDisplayScript", "(Ljava/util/Locale;)Ljava/lang/String;", "jc_locale_getDisplayScript_loc", "i64", "i64")
	locm("java/util/Locale", "getISO3Language", "()Ljava/lang/String;", "jc_locale_getISO3Language", "i64")
	locm("java/util/Locale", "getISO3Country", "()Ljava/lang/String;", "jc_locale_getISO3Country", "i64")
	add("java/util/Locale", "forLanguageTag", "(Ljava/lang/String;)Ljava/util/Locale;", &Intrinsic{Sym: "jc_locale_forLanguageTag", Ret: "i64", Params: []string{"i64"}, Requires: localeReq})
	add("java/util/Locale", "getAvailableLocales", "()[Ljava/util/Locale;", &Intrinsic{Sym: "jc_locale_getAvailableLocales", Ret: "i64", Requires: localeReq})
	add("java/util/Locale", "getISOCountries", "()[Ljava/lang/String;", &Intrinsic{Sym: "jc_locale_getISOCountries", Ret: "i64", Requires: localeReq})
	add("java/util/Locale", "getISOLanguages", "()[Ljava/lang/String;", &Intrinsic{Sym: "jc_locale_getISOLanguages", Ret: "i64", Requires: localeReq})
	add("java/util/Locale$Builder", "<init>", "()V", &Intrinsic{Sym: "jc_locale_builder_init", Ret: "void", Params: []string{"i64"}, Instance: true, Requires: localeReq})
	add("java/util/Locale$Builder", "<init>", "(Ljava/lang/String;)V", &Intrinsic{Sym: "jc_locale_builder_init_tag", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Requires: localeReq})
	for _, name := range []string{"setLanguage", "setRegion", "setScript", "setVariant"} {
		add("java/util/Locale$Builder", name, "(Ljava/lang/String;)Ljava/util/Locale$Builder;",
			&Intrinsic{Sym: "jc_locale_builder_" + name, Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Self: true, Requires: localeReq})
	}
	add("java/util/Locale$Builder", "setLanguageTag", "(Ljava/lang/String;)Ljava/util/Locale$Builder;",
		&Intrinsic{Sym: "jc_locale_builder_setLanguageTag", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Self: true, Requires: localeReq})
	add("java/util/Locale$Builder", "toString", "()Ljava/lang/String;",
		&Intrinsic{Sym: "jc_locale_builder_toString", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: localeReq})
	add("java/util/Locale$Builder", "setLocale", "(Ljava/util/Locale;)Ljava/util/Locale$Builder;",
		&Intrinsic{Sym: "jc_locale_builder_setLocale", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Self: true, Requires: localeReq})
	add("java/util/Locale$Builder", "clear", "()Ljava/util/Locale$Builder;",
		&Intrinsic{Sym: "jc_locale_builder_clear", Ret: "void", Params: []string{"i64"}, Instance: true, Self: true, Requires: localeReq})
	add("java/util/Locale$Builder", "build", "()Ljava/util/Locale;",
		&Intrinsic{Sym: "jc_locale_builder_build", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: localeReq})

	curReq := []string{"java/util/Currency", "java/util/Locale", "java/util/HashMap", "java/util/Set",
		"java/util/Iterator", "java/lang/Boolean", "java/util/NoSuchElementException"}
	add("java/util/Currency", "getInstance", "(Ljava/util/Locale;)Ljava/util/Currency;", &Intrinsic{Sym: "jc_currency_getInstance_locale", Ret: "i64", Params: []string{"i64"}, Requires: curReq})
	add("java/util/Currency", "getInstance", "(Ljava/lang/String;)Ljava/util/Currency;", &Intrinsic{Sym: "jc_currency_getInstance_code", Ret: "i64", Params: []string{"i64"}, Requires: curReq})
	curm := func(name, desc, sym, ret string, params ...string) {
		add("java/util/Currency", name, desc, &Intrinsic{Sym: sym, Ret: ret,
			Params: append([]string{"i64"}, params...), Instance: true, Requires: curReq})
	}
	curm("getCurrencyCode", "()Ljava/lang/String;", "jc_currency_getCurrencyCode", "i64")
	curm("getSymbol", "()Ljava/lang/String;", "jc_currency_getSymbol", "i64")
	curm("getSymbol", "(Ljava/util/Locale;)Ljava/lang/String;", "jc_currency_getSymbol_locale", "i64", "i64")
	curm("getDisplayName", "()Ljava/lang/String;", "jc_currency_getDisplayName", "i64")
	curm("getDisplayName", "(Ljava/util/Locale;)Ljava/lang/String;", "jc_currency_getDisplayName_locale", "i64", "i64")
	curm("getNumericCode", "()I", "jc_currency_getNumericCode", "i32")
	curm("getDefaultFractionDigits", "()I", "jc_currency_getDefaultFractionDigits", "i32")
	curm("equals", "(Ljava/lang/Object;)Z", "jc_currency_equals", "i32", "i64")
	curm("hashCode", "()I", "jc_currency_hashCode", "i32")
	curm("toString", "()Ljava/lang/String;", "jc_currency_toString", "i64")
	add("java/util/Currency", "getAvailableCurrencies", "()Ljava/util/Set;", &Intrinsic{Sym: "jc_currency_getAvailableCurrencies", Ret: "i64", Requires: curReq})

	dfsReq := []string{"java/text/DateFormatSymbols", "java/util/Locale", "[Ljava/lang/String;", "[[Ljava/lang/String;", "java/util/TimeZone"}
	add("java/text/DateFormatSymbols", "<init>", "()V", &Intrinsic{Sym: "jc_dfs_init", Ret: "void", Params: []string{"i64"}, Instance: true, Requires: dfsReq})
	add("java/text/DateFormatSymbols", "<init>", "(Ljava/util/Locale;)V", &Intrinsic{Sym: "jc_dfs_init_locale", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Requires: dfsReq})
	add("java/text/DateFormatSymbols", "getInstance", "()Ljava/text/DateFormatSymbols;", &Intrinsic{Sym: "jc_dfs_getInstance", Ret: "i64", Requires: dfsReq})
	add("java/text/DateFormatSymbols", "getInstance", "(Ljava/util/Locale;)Ljava/text/DateFormatSymbols;", &Intrinsic{Sym: "jc_dfs_getInstance_locale", Ret: "i64", Params: []string{"i64"}, Requires: dfsReq})
	for _, mname := range []struct{ n, d, s string }{
		{"getLocale", "()Ljava/util/Locale;", "jc_dfs_getLocale"},
		{"getMonths", "()[Ljava/lang/String;", "jc_dfs_getMonths"},
		{"getShortMonths", "()[Ljava/lang/String;", "jc_dfs_getShortMonths"},
		{"getWeekdays", "()[Ljava/lang/String;", "jc_dfs_getWeekdays"},
		{"getShortWeekdays", "()[Ljava/lang/String;", "jc_dfs_getShortWeekdays"},
		{"getAmPmStrings", "()[Ljava/lang/String;", "jc_dfs_getAmPmStrings"},
		{"getEras", "()[Ljava/lang/String;", "jc_dfs_getEras"},
		{"getZoneStrings", "()[[Ljava/lang/String;", "jc_dfs_getZoneStrings"},
		{"getLocalPatternChars", "()Ljava/lang/String;", "jc_dfs_getLocalPatternChars"},
		{"clone", "()Ljava/lang/Object;", "jc_dfs_clone"},
	} {
		add("java/text/DateFormatSymbols", mname.n, mname.d, &Intrinsic{Sym: mname.s, Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: dfsReq})
	}
	for _, mname := range []struct{ n, d, s string }{
		{"setMonths", "([Ljava/lang/String;)V", "jc_dfs_setMonths"},
		{"setShortMonths", "([Ljava/lang/String;)V", "jc_dfs_setShortMonths"},
		{"setWeekdays", "([Ljava/lang/String;)V", "jc_dfs_setWeekdays"},
		{"setShortWeekdays", "([Ljava/lang/String;)V", "jc_dfs_setShortWeekdays"},
		{"setAmPmStrings", "([Ljava/lang/String;)V", "jc_dfs_setAmPmStrings"},
		{"setEras", "([Ljava/lang/String;)V", "jc_dfs_setEras"},
		{"setLocalPatternChars", "(Ljava/lang/String;)V", "jc_dfs_setLocalPatternChars"},
	} {
		add("java/text/DateFormatSymbols", mname.n, mname.d, &Intrinsic{Sym: mname.s, Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Requires: dfsReq})
	}
	add("java/text/DateFormatSymbols", "equals", "(Ljava/lang/Object;)Z", &Intrinsic{Sym: "jc_dfs_equals", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true, Requires: dfsReq})
	add("java/text/DateFormatSymbols", "hashCode", "()I", &Intrinsic{Sym: "jc_dfs_hashCode", Ret: "i32", Params: []string{"i64"}, Instance: true, Requires: dfsReq})
	add("java/text/DateFormatSymbols", "getAvailableLocales", "()[Ljava/util/Locale;", &Intrinsic{Sym: "jc_dfs_getAvailableLocales", Ret: "i64", Requires: append(dfsReq, "[Ljava/util/Locale;")})

	decfsReq := []string{"java/text/DecimalFormatSymbols", "java/util/Locale"}
	add("java/text/DecimalFormatSymbols", "<init>", "()V", &Intrinsic{Sym: "jc_decfs_init", Ret: "void", Params: []string{"i64"}, Instance: true, Requires: decfsReq})
	add("java/text/DecimalFormatSymbols", "<init>", "(Ljava/util/Locale;)V", &Intrinsic{Sym: "jc_decfs_init_locale", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Requires: decfsReq})
	add("java/text/DecimalFormatSymbols", "getInstance", "()Ljava/text/DecimalFormatSymbols;", &Intrinsic{Sym: "jc_decfs_getInstance", Ret: "i64", Requires: decfsReq})
	add("java/text/DecimalFormatSymbols", "getInstance", "(Ljava/util/Locale;)Ljava/text/DecimalFormatSymbols;", &Intrinsic{Sym: "jc_decfs_getInstance_locale", Ret: "i64", Params: []string{"i64"}, Requires: decfsReq})
	for _, mname := range []struct{ n, d, s string }{
		{"getLocale", "()Ljava/util/Locale;", "jc_decfs_getLocale"},
		{"getDecimalSeparator", "()C", "jc_decfs_getDecimalSeparator"},
		{"getGroupingSeparator", "()C", "jc_decfs_getGroupingSeparator"},
		{"getZeroDigit", "()C", "jc_decfs_getZeroDigit"},
		{"getMinusSign", "()C", "jc_decfs_getMinusSign"},
		{"getCurrencySymbol", "()Ljava/lang/String;", "jc_decfs_getCurrencySymbol"},
		{"getInternationalCurrencySymbol", "()Ljava/lang/String;", "jc_decfs_getInternationalCurrencySymbol"},
		{"getNaN", "()Ljava/lang/String;", "jc_decfs_getNaN"},
		{"getInfinity", "()Ljava/lang/String;", "jc_decfs_getInfinity"},
		{"getPerMill", "()C", "jc_decfs_getPerMill"},
		{"getPercent", "()C", "jc_decfs_getPercent"},
		{"getDigit", "()C", "jc_decfs_getDigit"},
		{"getPatternSeparator", "()C", "jc_decfs_getPatternSeparator"},
		{"getMonetaryDecimalSeparator", "()C", "jc_decfs_getMonetaryDecimalSeparator"},
		{"getMonetaryGroupingSeparator", "()C", "jc_decfs_getMonetaryGroupingSeparator"},
		{"getExponentSeparator", "()Ljava/lang/String;", "jc_decfs_getExponentSeparator"},
		{"getCurrency", "()Ljava/util/Currency;", "jc_decfs_getCurrency"},
	} {
		ret := "i64"
		if mname.d == "()C" {
			ret = "i32"
		}
		add("java/text/DecimalFormatSymbols", mname.n, mname.d, &Intrinsic{Sym: mname.s, Ret: ret, Params: []string{"i64"}, Instance: true, Requires: decfsReq})
	}
	for _, mname := range []struct{ n, d, s string }{
		{"setZeroDigit", "(C)V", "jc_decfs_setZeroDigit"},
		{"setGroupingSeparator", "(C)V", "jc_decfs_setGroupingSeparator"},
		{"setDecimalSeparator", "(C)V", "jc_decfs_setDecimalSeparator"},
		{"setMinusSign", "(C)V", "jc_decfs_setMinusSign"},
		{"setPerMill", "(C)V", "jc_decfs_setPerMill"},
		{"setPercent", "(C)V", "jc_decfs_setPercent"},
		{"setDigit", "(C)V", "jc_decfs_setDigit"},
		{"setPatternSeparator", "(C)V", "jc_decfs_setPatternSeparator"},
		{"setMonetaryDecimalSeparator", "(C)V", "jc_decfs_setMonetaryDecimalSeparator"},
		{"setMonetaryGroupingSeparator", "(C)V", "jc_decfs_setMonetaryGroupingSeparator"},
	} {
		add("java/text/DecimalFormatSymbols", mname.n, mname.d, &Intrinsic{Sym: mname.s, Ret: "void", Params: []string{"i64", "i32"}, Instance: true, Requires: decfsReq})
	}
	for _, mname := range []struct{ n, d, s string }{
		{"setCurrencySymbol", "(Ljava/lang/String;)V", "jc_decfs_setCurrencySymbol"},
		{"setInternationalCurrencySymbol", "(Ljava/lang/String;)V", "jc_decfs_setInternationalCurrencySymbol"},
		{"setNaN", "(Ljava/lang/String;)V", "jc_decfs_setNaN"},
		{"setInfinity", "(Ljava/lang/String;)V", "jc_decfs_setInfinity"},
		{"setExponentSeparator", "(Ljava/lang/String;)V", "jc_decfs_setExponentSeparator"},
		{"setCurrency", "(Ljava/util/Currency;)V", "jc_decfs_setCurrency"},
	} {
		add("java/text/DecimalFormatSymbols", mname.n, mname.d, &Intrinsic{Sym: mname.s, Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Requires: append(decfsReq, "java/util/Currency")})
	}
	add("java/text/DecimalFormatSymbols", "getAvailableLocales", "()[Ljava/util/Locale;", &Intrinsic{Sym: "jc_locale_getAvailableLocales", Ret: "i64", Requires: append(decfsReq, "[Ljava/util/Locale;")})
	add("java/text/DecimalFormatSymbols", "clone", "()Ljava/lang/Object;", &Intrinsic{Sym: "jc_decfs_clone", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: decfsReq})
	add("java/text/DecimalFormatSymbols", "equals", "(Ljava/lang/Object;)Z", &Intrinsic{Sym: "jc_decfs_equals", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true, Requires: decfsReq})
	add("java/text/DecimalFormatSymbols", "hashCode", "()I", &Intrinsic{Sym: "jc_decfs_hashCode", Ret: "i32", Params: []string{"i64"}, Instance: true, Requires: decfsReq})

	rbReq := []string{"java/util/ResourceBundle", "java/util/PropertyResourceBundle", "java/util/ListResourceBundle",
		"java/util/ResourceBundle$Control", "java/util/MissingResourceException", "java/util/Locale",
		"java/util/HashMap", "java/util/ArrayList", "java/util/List", "java/util/Properties",
		"java/util/Set", "java/util/Iterator", "java/util/Enumeration", "jc/EntryEnum",
		"java/io/InputStream", "java/io/Reader", "java/lang/ClassLoader",
		"java/lang/reflect/Method", "java/lang/reflect/Field", "java/lang/reflect/Constructor",
		"java/lang/ReflectiveOperationException", "java/lang/InstantiationException",
		"java/lang/ClassCastException", "[Ljava/lang/String;", "[Ljava/lang/Object;"}
	rbs := func(name, desc, sym, ret string, params ...string) {
		add("java/util/ResourceBundle", name, desc, &Intrinsic{Sym: sym, Ret: ret, Params: params, Requires: rbReq})
	}
	rbs("getBundle", "(Ljava/lang/String;)Ljava/util/ResourceBundle;", "jc_rb_getBundle", "i64", "i64")
	rbs("getBundle", "(Ljava/lang/String;Ljava/util/Locale;)Ljava/util/ResourceBundle;", "jc_rb_getBundle_locale", "i64", "i64", "i64")
	rbs("getBundle", "(Ljava/lang/String;Ljava/util/Locale;Ljava/lang/ClassLoader;)Ljava/util/ResourceBundle;", "jc_rb_getBundle_loader", "i64", "i64", "i64", "i64")
	rbs("getBundle", "(Ljava/lang/String;Ljava/util/Locale;Ljava/util/ResourceBundle$Control;)Ljava/util/ResourceBundle;", "jc_rb_getBundle_control", "i64", "i64", "i64", "i64")
	rbs("getBundle", "(Ljava/lang/String;Ljava/util/Locale;Ljava/lang/ClassLoader;Ljava/util/ResourceBundle$Control;)Ljava/util/ResourceBundle;", "jc_rb_getBundle_loader_control", "i64", "i64", "i64", "i64", "i64")
	rbi := func(name, desc, sym, ret string, params ...string) {
		add("java/util/ResourceBundle", name, desc, &Intrinsic{Sym: sym, Ret: ret,
			Params: append([]string{"i64"}, params...), Instance: true, Requires: rbReq})
	}
	rbi("<init>", "()V", "jc_rb_init", "void")
	rbi("getObject", "(Ljava/lang/String;)Ljava/lang/Object;", "jc_rb_getObject", "i64", "i64")
	rbi("getString", "(Ljava/lang/String;)Ljava/lang/String;", "jc_rb_getString", "i64", "i64")
	rbi("getStringArray", "(Ljava/lang/String;)[Ljava/lang/String;", "jc_rb_getStringArray", "i64", "i64")
	rbi("containsKey", "(Ljava/lang/String;)Z", "jc_rb_containsKey", "i32", "i64")
	rbi("keySet", "()Ljava/util/Set;", "jc_rb_keySet", "i64")
	rbi("getKeys", "()Ljava/util/Enumeration;", "jc_rb_getKeys", "i64")
	rbi("getLocale", "()Ljava/util/Locale;", "jc_rb_getLocale", "i64")
	rbi("getBaseName", "()Ljava/lang/String;", "jc_rb_getBaseName", "i64")
	rbi("parent", "()Ljava/util/ResourceBundle;", "jc_rb_parent", "i64")
	rbi("setParent", "(Ljava/util/ResourceBundle;)V", "jc_rb_setParent", "void", "i64")
	rbi("handleGetObject", "(Ljava/lang/String;)Ljava/lang/Object;", "jc_rb_handleGetObject", "i64", "i64")
	for _, owner := range []string{"java/util/PropertyResourceBundle", "java/util/ListResourceBundle"} {
		add(owner, "getObject", "(Ljava/lang/String;)Ljava/lang/Object;", &Intrinsic{Sym: "jc_rb_getObject", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: rbReq})
		add(owner, "getString", "(Ljava/lang/String;)Ljava/lang/String;", &Intrinsic{Sym: "jc_rb_getString", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: rbReq})
		add(owner, "getStringArray", "(Ljava/lang/String;)[Ljava/lang/String;", &Intrinsic{Sym: "jc_rb_getStringArray", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: rbReq})
		add(owner, "containsKey", "(Ljava/lang/String;)Z", &Intrinsic{Sym: "jc_rb_containsKey", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true, Requires: rbReq})
		add(owner, "keySet", "()Ljava/util/Set;", &Intrinsic{Sym: "jc_rb_keySet", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: rbReq})
		add(owner, "getKeys", "()Ljava/util/Enumeration;", &Intrinsic{Sym: "jc_rb_getKeys", Ret: "i64", Params: []string{"i64"}, Instance: true, Requires: rbReq})
		add(owner, "handleGetObject", "(Ljava/lang/String;)Ljava/lang/Object;", &Intrinsic{Sym: "jc_rb_handleGetObject", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: rbReq})
	}
	add("java/util/PropertyResourceBundle", "<init>", "(Ljava/io/InputStream;)V", &Intrinsic{Sym: "jc_rb_prop_init_stream", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Requires: rbReq})
	add("java/util/PropertyResourceBundle", "<init>", "(Ljava/io/Reader;)V", &Intrinsic{Sym: "jc_rb_prop_init_reader", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Requires: rbReq})
	add("java/util/ListResourceBundle", "<init>", "()V", &Intrinsic{Sym: "jc_rb_list_init", Ret: "void", Params: []string{"i64"}, Instance: true, Requires: rbReq})
	add("java/util/ResourceBundle$Control", "<init>", "()V", &Intrinsic{Sym: "jc_rb_control_init", Ret: "void", Params: []string{"i64"}, Instance: true, Requires: rbReq})
	add("java/util/ResourceBundle$Control", "getControl", "(Ljava/util/List;)Ljava/util/ResourceBundle$Control;", &Intrinsic{Sym: "jc_rb_control_get", Ret: "i64", Params: []string{"i64", "i32"}, Extra: []string{"i32 0"}, Requires: rbReq})
	add("java/util/ResourceBundle$Control", "getNoFallbackControl", "(Ljava/util/List;)Ljava/util/ResourceBundle$Control;", &Intrinsic{Sym: "jc_rb_control_get", Ret: "i64", Params: []string{"i64", "i32"}, Extra: []string{"i32 1"}, Requires: rbReq})
	rbcm := func(name, desc, sym, ret string, params ...string) {
		add("java/util/ResourceBundle$Control", name, desc, &Intrinsic{Sym: sym, Ret: ret,
			Params: append([]string{"i64"}, params...), Instance: true, Requires: rbReq})
	}
	rbcm("getFormats", "(Ljava/lang/String;)Ljava/util/List;", "jc_rb_control_getFormats", "i64", "i64")
	rbcm("getCandidateLocales", "(Ljava/lang/String;Ljava/util/Locale;)Ljava/util/List;", "jc_rb_control_getCandidateLocales", "i64", "i64", "i64")
	rbcm("toBundleName", "(Ljava/lang/String;Ljava/util/Locale;)Ljava/lang/String;", "jc_rb_control_toBundleName", "i64", "i64", "i64")
	rbcm("toResourceName", "(Ljava/lang/String;Ljava/lang/String;)Ljava/lang/String;", "jc_rb_control_toResourceName", "i64", "i64", "i64")
	rbcm("getFallbackLocale", "(Ljava/lang/String;Ljava/util/Locale;)Ljava/util/Locale;", "jc_rb_control_getFallbackLocale", "i64", "i64", "i64")

	tzReq := []string{"java/util/TimeZone", "java/util/Date", "java/util/Locale", "java/time/ZoneId", "[Ljava/lang/String;"}
	add("java/util/TimeZone", "getDefault", "()Ljava/util/TimeZone;", &Intrinsic{Sym: "jc_timezone_getDefault", Ret: "i64", Requires: tzReq})
	add("java/util/TimeZone", "setDefault", "(Ljava/util/TimeZone;)V", &Intrinsic{Sym: "jc_timezone_setDefault", Ret: "void", Params: []string{"i64"}, Requires: tzReq})
	add("java/util/TimeZone", "getTimeZone", "(Ljava/lang/String;)Ljava/util/TimeZone;", &Intrinsic{Sym: "jc_timezone_getTimeZone", Ret: "i64", Params: []string{"i64"}, Requires: tzReq})
	add("java/util/TimeZone", "getTimeZone", "(Ljava/time/ZoneId;)Ljava/util/TimeZone;", &Intrinsic{Sym: "jc_timezone_getTimeZone_zoneid", Ret: "i64", Params: []string{"i64"}, Requires: tzReq})
	tzm := func(name, desc, sym, ret string, params ...string) {
		add("java/util/TimeZone", name, desc, &Intrinsic{Sym: sym, Ret: ret,
			Params: append([]string{"i64"}, params...), Instance: true, Requires: tzReq})
	}
	tzm("getID", "()Ljava/lang/String;", "jc_timezone_getID", "i64")
	tzm("setID", "(Ljava/lang/String;)V", "jc_timezone_setID", "void", "i64")
	tzm("getOffset", "(J)I", "jc_timezone_getOffset", "i32", "i64")
	tzm("getOffset", "(IIIIII)I", "jc_timezone_getOffset_fields", "i32", "i32", "i32", "i32", "i32", "i32", "i32")
	tzm("getRawOffset", "()I", "jc_timezone_getRawOffset", "i32")
	tzm("setRawOffset", "(I)V", "jc_timezone_setRawOffset", "void", "i32")
	tzm("getDSTSavings", "()I", "jc_timezone_getDSTSavings", "i32")
	tzm("useDaylightTime", "()Z", "jc_timezone_useDaylightTime", "i32")
	tzm("observesDaylightTime", "()Z", "jc_timezone_observesDaylightTime", "i32")
	tzm("inDaylightTime", "(Ljava/util/Date;)Z", "jc_timezone_inDaylightTime", "i32", "i64")
	add("java/util/TimeZone", "getDisplayName", "()Ljava/lang/String;", &Intrinsic{Sym: "jc_timezone_getDisplayName", Ret: "i64", Params: []string{"i64", "i32", "i32", "i64"}, Instance: true, Extra: []string{"i32 0", "i32 1", "i64 0"}, Requires: tzReq})
	add("java/util/TimeZone", "getDisplayName", "(Z)Ljava/lang/String;", &Intrinsic{Sym: "jc_timezone_getDisplayName", Ret: "i64", Params: []string{"i64", "i32", "i32", "i64"}, Instance: true, Extra: []string{"i32 1", "i64 0"}, Requires: tzReq})
	add("java/util/TimeZone", "getDisplayName", "(ZI)Ljava/lang/String;", &Intrinsic{Sym: "jc_timezone_getDisplayName", Ret: "i64", Params: []string{"i64", "i32", "i32", "i64"}, Instance: true, Extra: []string{"i64 0"}, Requires: tzReq})
	add("java/util/TimeZone", "getDisplayName", "(Ljava/util/Locale;)Ljava/lang/String;", &Intrinsic{Sym: "jc_timezone_getDisplayName_default_loc", Ret: "i64", Params: []string{"i64", "i64"}, Instance: true, Requires: tzReq})
	add("java/util/TimeZone", "getDisplayName", "(ZILjava/util/Locale;)Ljava/lang/String;", &Intrinsic{Sym: "jc_timezone_getDisplayName", Ret: "i64", Params: []string{"i64", "i32", "i32", "i64"}, Instance: true, Requires: tzReq})
	tzm("hasSameRules", "(Ljava/util/TimeZone;)Z", "jc_timezone_hasSameRules", "i32", "i64")
	tzm("clone", "()Ljava/lang/Object;", "jc_timezone_clone", "i64")
	add("java/util/TimeZone", "getAvailableIDs", "()[Ljava/lang/String;", &Intrinsic{Sym: "jc_timezone_getAvailableIDs", Ret: "i64", Requires: tzReq})
	add("java/util/TimeZone", "getAvailableIDs", "(I)[Ljava/lang/String;", &Intrinsic{Sym: "jc_timezone_getAvailableIDs_offset", Ret: "i64", Params: []string{"i32"}, Requires: tzReq})

	calReq := []string{"java/util/Calendar", "java/util/GregorianCalendar", "java/util/TimeZone",
		"java/util/Date", "java/util/Locale", "java/util/TimeZone"}
	add("java/util/Calendar", "getInstance", "()Ljava/util/Calendar;", &Intrinsic{Sym: "jc_calendar_getInstance", Ret: "i64", Requires: calReq})
	add("java/util/Calendar", "getInstance", "(Ljava/util/TimeZone;)Ljava/util/Calendar;", &Intrinsic{Sym: "jc_calendar_getInstance_tz", Ret: "i64", Params: []string{"i64"}, Requires: calReq})
	add("java/util/Calendar", "getInstance", "(Ljava/util/Locale;)Ljava/util/Calendar;", &Intrinsic{Sym: "jc_calendar_getInstance_locale", Ret: "i64", Params: []string{"i64"}, Requires: calReq})
	add("java/util/Calendar", "getInstance", "(Ljava/util/TimeZone;Ljava/util/Locale;)Ljava/util/Calendar;", &Intrinsic{Sym: "jc_calendar_getInstance_tz_locale", Ret: "i64", Params: []string{"i64", "i64"}, Requires: calReq})
	add("java/util/GregorianCalendar", "<init>", "()V", &Intrinsic{Sym: "jc_gcal_init", Ret: "void", Params: []string{"i64"}, Instance: true, Requires: calReq})
	add("java/util/GregorianCalendar", "<init>", "(Ljava/util/TimeZone;)V", &Intrinsic{Sym: "jc_gcal_init_tz", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Requires: calReq})
	add("java/util/GregorianCalendar", "<init>", "(Ljava/util/Locale;)V", &Intrinsic{Sym: "jc_gcal_init_locale", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Requires: calReq})
	add("java/util/GregorianCalendar", "<init>", "(Ljava/util/TimeZone;Ljava/util/Locale;)V", &Intrinsic{Sym: "jc_gcal_init_tz_locale", Ret: "void", Params: []string{"i64", "i64", "i64"}, Instance: true, Requires: calReq})
	add("java/util/GregorianCalendar", "<init>", "(III)V", &Intrinsic{Sym: "jc_gcal_init_ymd", Ret: "void", Params: []string{"i64", "i32", "i32", "i32"}, Instance: true, Requires: calReq})
	add("java/util/GregorianCalendar", "<init>", "(IIIII)V", &Intrinsic{Sym: "jc_gcal_init_ymdhmin", Ret: "void", Params: []string{"i64", "i32", "i32", "i32", "i32", "i32"}, Instance: true, Requires: calReq})
	add("java/util/GregorianCalendar", "<init>", "(IIIIII)V", &Intrinsic{Sym: "jc_gcal_init_ymdhmis", Ret: "void", Params: []string{"i64", "i32", "i32", "i32", "i32", "i32", "i32"}, Instance: true, Requires: calReq})
	add("java/util/GregorianCalendar", "isLeapYear", "(I)Z", &Intrinsic{Sym: "jc_calendar_isLeapYear", Ret: "i32", Params: []string{"i32"}, Requires: calReq})
	calm := func(name, desc, sym, ret string, params ...string) {
		add("java/util/Calendar", name, desc, &Intrinsic{Sym: sym, Ret: ret,
			Params: append([]string{"i64"}, params...), Instance: true, Requires: calReq})
	}
	calm("setTime", "(Ljava/util/Date;)V", "jc_calendar_setTime", "void", "i64")
	calm("setTimeInMillis", "(J)V", "jc_calendar_setTimeInMillis", "void", "i64")
	calm("getTime", "()Ljava/util/Date;", "jc_calendar_getTime", "i64")
	calm("getTimeInMillis", "()J", "jc_calendar_getTimeInMillis", "i64")
	calm("get", "(I)I", "jc_calendar_get", "i32", "i32")
	calm("set", "(II)V", "jc_calendar_set", "void", "i32", "i32")
	calm("set", "(III)V", "jc_calendar_set3", "void", "i32", "i32", "i32")
	calm("set", "(IIIII)V", "jc_calendar_set5", "void", "i32", "i32", "i32", "i32", "i32")
	calm("set", "(IIIIII)V", "jc_calendar_set6", "void", "i32", "i32", "i32", "i32", "i32", "i32")
	calm("add", "(II)V", "jc_calendar_add", "void", "i32", "i32")
	calm("roll", "(II)V", "jc_calendar_roll", "void", "i32", "i32")
	calm("getActualMaximum", "(I)I", "jc_calendar_getActualMaximum", "i32", "i32")
	calm("getActualMinimum", "(I)I", "jc_calendar_getActualMinimum", "i32", "i32")
	calm("getMinimum", "(I)I", "jc_calendar_getMinimum", "i32", "i32")
	calm("getMaximum", "(I)I", "jc_calendar_getMaximum", "i32", "i32")
	calm("getGreatestMinimum", "(I)I", "jc_calendar_getGreatestMinimum", "i32", "i32")
	calm("getLeastMaximum", "(I)I", "jc_calendar_getLeastMaximum", "i32", "i32")
	calm("clear", "()V", "jc_calendar_clear", "void")
	calm("clear", "(I)V", "jc_calendar_clear_field", "void", "i32")
	calm("setLenient", "(Z)V", "jc_calendar_setLenient", "void", "i32")
	calm("isLenient", "()Z", "jc_calendar_isLenient", "i32")
	calm("setFirstDayOfWeek", "(I)V", "jc_calendar_setFirstDayOfWeek", "void", "i32")
	calm("getFirstDayOfWeek", "()I", "jc_calendar_getFirstDayOfWeek", "i32")
	calm("setMinimalDaysInFirstWeek", "(I)V", "jc_calendar_setMinimalDaysInFirstWeek", "void", "i32")
	calm("getMinimalDaysInFirstWeek", "()I", "jc_calendar_getMinimalDaysInFirstWeek", "i32")
	calm("setTimeZone", "(Ljava/util/TimeZone;)V", "jc_calendar_setTimeZone", "void", "i64")
	calm("getTimeZone", "()Ljava/util/TimeZone;", "jc_calendar_getTimeZone", "i64")
	calm("getLocale", "()Ljava/util/Locale;", "jc_calendar_getLocale", "i64")
	calm("compareTo", "(Ljava/util/Calendar;)I", "jc_calendar_compareTo", "i32", "i64")
	calm("before", "(Ljava/lang/Object;)Z", "jc_calendar_before", "i32", "i64")
	calm("after", "(Ljava/lang/Object;)Z", "jc_calendar_after", "i32", "i64")
	calm("equals", "(Ljava/lang/Object;)Z", "jc_calendar_equals", "i32", "i64")
	calm("getDisplayName", "(IILjava/util/Locale;)Ljava/lang/String;", "jc_calendar_getDisplayName", "i64", "i32", "i32", "i64")
	add("java/util/Calendar", "getDisplayNames", "(IILjava/util/Locale;)Ljava/util/Map;", &Intrinsic{Sym: "jc_calendar_getDisplayNames", Ret: "i64", Params: []string{"i64", "i32", "i32", "i64"}, Instance: true, Requires: append(append([]string{}, calReq...), "java/util/Map", "java/util/HashMap", "java/lang/Integer")})
	calm("toString", "()Ljava/lang/String;", "jc_calendar_toString", "i64")
	calm("isLeapYear", "(I)Z", "jc_calendar_isLeapYear_inst", "i32", "i32")
	calm("clone", "()Ljava/lang/Object;", "jc_calendar_clone", "i64")

	collReq := []string{"java/text/Collator", "java/text/RuleBasedCollator", "java/text/CollationKey", "java/util/Locale", "[B"}
	add("java/text/Collator", "getInstance", "()Ljava/text/Collator;", &Intrinsic{Sym: "jc_collator_getInstance", Ret: "i64", Requires: collReq})
	add("java/text/Collator", "getInstance", "(Ljava/util/Locale;)Ljava/text/Collator;", &Intrinsic{Sym: "jc_collator_getInstance_locale", Ret: "i64", Params: []string{"i64"}, Requires: collReq})
	add("java/text/Collator", "getAvailableLocales", "()[Ljava/util/Locale;", &Intrinsic{Sym: "jc_locale_getAvailableLocales", Ret: "i64", Requires: append(collReq, "[Ljava/util/Locale;")})
	add("java/text/RuleBasedCollator", "<init>", "(Ljava/lang/String;)V", &Intrinsic{Sym: "jc_rbc_init", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Requires: collReq})
	colm := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret,
			Params: append([]string{"i64"}, params...), Instance: true, Requires: collReq})
	}
	colm("java/text/Collator", "compare", "(Ljava/lang/String;Ljava/lang/String;)I", "jc_collator_compare", "i32", "i64", "i64")
	colm("java/text/Collator", "compare", "(Ljava/lang/Object;Ljava/lang/Object;)I", "jc_collator_compare", "i32", "i64", "i64")
	colm("java/text/Collator", "getCollationKey", "(Ljava/lang/String;)Ljava/text/CollationKey;", "jc_collator_getCollationKey", "i64", "i64")
	colm("java/text/Collator", "setStrength", "(I)V", "jc_collator_setStrength", "void", "i32")
	colm("java/text/Collator", "getStrength", "()I", "jc_collator_getStrength", "i32")
	colm("java/text/Collator", "setDecomposition", "(I)V", "jc_collator_setDecomposition", "void", "i32")
	colm("java/text/Collator", "getDecomposition", "()I", "jc_collator_getDecomposition", "i32")
	colm("java/text/Collator", "clone", "()Ljava/lang/Object;", "jc_collator_clone", "i64")
	colm("java/text/Collator", "equals", "(Ljava/lang/Object;)Z", "jc_collator_equals", "i32", "i64")
	colm("java/text/Collator", "hashCode", "()I", "jc_collator_hashCode", "i32")
	colm("java/text/RuleBasedCollator", "getRules", "()Ljava/lang/String;", "jc_rbc_getRules", "i64")
	colm("java/text/CollationKey", "compareTo", "(Ljava/text/CollationKey;)I", "jc_ckey_compareTo", "i32", "i64")
	colm("java/text/CollationKey", "toByteArray", "()[B", "jc_ckey_toByteArray", "i64")
	colm("java/text/CollationKey", "getSourceString", "()Ljava/lang/String;", "jc_ckey_getSourceString", "i64")

	biReq := []string{"java/text/BreakIterator", "java/util/Locale"}
	biStat := func(name, desc, sym string) {
		add("java/text/BreakIterator", name, desc, &Intrinsic{Sym: sym, Ret: "i64", Requires: biReq})
	}
	biStatLoc := func(name, desc, sym string) {
		add("java/text/BreakIterator", name, desc, &Intrinsic{Sym: sym, Ret: "i64", Params: []string{"i64"}, Requires: biReq})
	}
	add("java/text/BreakIterator", "getAvailableLocales", "()[Ljava/util/Locale;", &Intrinsic{Sym: "jc_locale_getAvailableLocales", Ret: "i64", Requires: append(biReq, "[Ljava/util/Locale;")})
	biStat("getCharacterInstance", "()Ljava/text/BreakIterator;", "jc_bi_getCharacterInstance")
	biStatLoc("getCharacterInstance", "(Ljava/util/Locale;)Ljava/text/BreakIterator;", "jc_bi_getCharacterInstance_locale")
	biStat("getWordInstance", "()Ljava/text/BreakIterator;", "jc_bi_getWordInstance")
	biStatLoc("getWordInstance", "(Ljava/util/Locale;)Ljava/text/BreakIterator;", "jc_bi_getWordInstance_locale")
	biStat("getLineInstance", "()Ljava/text/BreakIterator;", "jc_bi_getLineInstance")
	biStatLoc("getLineInstance", "(Ljava/util/Locale;)Ljava/text/BreakIterator;", "jc_bi_getLineInstance_locale")
	biStat("getSentenceInstance", "()Ljava/text/BreakIterator;", "jc_bi_getSentenceInstance")
	biStatLoc("getSentenceInstance", "(Ljava/util/Locale;)Ljava/text/BreakIterator;", "jc_bi_getSentenceInstance_locale")
	bim := func(name, desc, sym, ret string, params ...string) {
		add("java/text/BreakIterator", name, desc, &Intrinsic{Sym: sym, Ret: ret,
			Params: append([]string{"i64"}, params...), Instance: true, Requires: biReq})
	}
	bim("setText", "(Ljava/lang/String;)V", "jc_bi_setText", "void", "i64")
	bim("getText", "()Ljava/lang/String;", "jc_bi_getText", "i64")
	bim("first", "()I", "jc_bi_first", "i32")
	bim("last", "()I", "jc_bi_last", "i32")
	bim("next", "()I", "jc_bi_next", "i32")
	bim("next", "(I)I", "jc_bi_next_n", "i32", "i32")
	bim("previous", "()I", "jc_bi_previous", "i32")
	bim("current", "()I", "jc_bi_current", "i32")
	bim("following", "(I)I", "jc_bi_following", "i32", "i32")
	bim("preceding", "(I)I", "jc_bi_preceding", "i32", "i32")
	bim("isBoundary", "(I)Z", "jc_bi_isBoundary", "i32", "i32")
	bim("clone", "()Ljava/lang/Object;", "jc_bi_clone", "i64")

	// java.util.logging: levels, records, logger hierarchy, handlers,
	// formatters and LogManager configuration.
	logReq := []string{
		"java/util/logging/Level", "java/util/logging/LogRecord",
		"java/util/logging/Logger", "java/util/logging/LogManager",
		"java/util/logging/Handler", "java/util/logging/StreamHandler",
		"java/util/logging/ConsoleHandler", "java/util/logging/FileHandler",
		"java/util/logging/SocketHandler", "java/util/logging/MemoryHandler",
		"java/util/logging/Formatter", "java/util/logging/SimpleFormatter",
		"java/util/logging/XMLFormatter", "java/util/logging/ErrorManager",
		"java/util/logging/Filter", "java/util/logging/LoggingMXBean",
		"java/util/logging/LoggingPermission", "java/security/Permission",
		"java/security/BasicPermission", "java/util/logging/Logging",
		"java/lang/IllegalArgumentException", "java/lang/IllegalStateException",
		"java/lang/SecurityException", "java/lang/NullPointerException",
		"java/lang/RuntimeException", "java/io/IOException",
		"java/io/FileNotFoundException", "java/io/UnsupportedEncodingException",
		"java/io/PrintStream", "java/io/OutputStream", "java/io/InputStream", "java/util/Properties",
		"java/util/Enumeration", "java/util/ArrayList", "java/util/List",
		"java/util/ResourceBundle", "java/time/Instant", "java/net/Socket",
		"java/lang/System", "java/lang/Throwable", "java/lang/String",
		"java/util/TimeZone", "java/util/Date", "java/time/Instant",
		"java/nio/charset/Charset",
		"java/lang/Object", "java/util/function/Supplier",
		"java/util/function/Function", "java/util/function/BiFunction",
		"jc/EntryEnum", "[Ljava/lang/Object;", "[Ljava/lang/String;",
		"[Ljava/util/logging/Handler;", "[Ljava/util/logging/LogRecord;",
		"[Ljava/util/logging/Logger;", "[Ljava/lang/StackTraceElement;",
	}
	lmgi := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret,
			Params: append([]string{"i64"}, params...), Instance: true, Requires: logReq})
	}
	lmgiD := func(owner, name, desc, sym, disp, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Dispatch: disp, Ret: ret,
			Params: append([]string{"i64"}, params...), Instance: true, Requires: logReq})
	}
	lvl := "java/util/logging/Level"
	lmgi(lvl, "<init>", "(Ljava/lang/String;I)V", "jc_level_init", "void", "i64", "i32")
	lmgi(lvl, "<init>", "(Ljava/lang/String;ILjava/lang/String;)V", "jc_level_init_rb", "void", "i64", "i32", "i64")
	lmgi(lvl, "getResourceBundleName", "()Ljava/lang/String;", "jc_level_getResourceBundleName", "i64")
	lmgi(lvl, "getName", "()Ljava/lang/String;", "jc_level_getName", "i64")
	lmgi(lvl, "getLocalizedName", "()Ljava/lang/String;", "jc_level_getLocalizedName", "i64")
	lmgi(lvl, "toString", "()Ljava/lang/String;", "jc_level_toString", "i64")
	lmgi(lvl, "intValue", "()I", "jc_level_intValue", "i32")
	lmgi(lvl, "equals", "(Ljava/lang/Object;)Z", "jc_level_equals", "i32", "i64")
	lmgi(lvl, "hashCode", "()I", "jc_level_hashCode", "i32")
	lmgi(lvl, "compareTo", "(Ljava/util/logging/Level;)I", "jc_level_compareTo", "i32", "i64")
	add(lvl, "parse", "(Ljava/lang/String;)Ljava/util/logging/Level;",
		&Intrinsic{Sym: "jc_level_parse", Ret: "i64", Params: []string{"i64"}, Requires: logReq})

	rec := "java/util/logging/LogRecord"
	lmgi(rec, "<init>", "(Ljava/util/logging/Level;Ljava/lang/String;)V", "jc_record_init", "void", "i64", "i64")
	lmgi(rec, "getLoggerName", "()Ljava/lang/String;", "jc_record_getLoggerName", "i64")
	lmgi(rec, "setLoggerName", "(Ljava/lang/String;)V", "jc_record_setLoggerName", "void", "i64")
	lmgi(rec, "getResourceBundle", "()Ljava/util/ResourceBundle;", "jc_record_getResourceBundle", "i64")
	lmgi(rec, "setResourceBundle", "(Ljava/util/ResourceBundle;)V", "jc_record_setResourceBundle", "void", "i64")
	lmgi(rec, "getResourceBundleName", "()Ljava/lang/String;", "jc_record_getResourceBundleName", "i64")
	lmgi(rec, "setResourceBundleName", "(Ljava/lang/String;)V", "jc_record_setResourceBundleName", "void", "i64")
	lmgi(rec, "getLevel", "()Ljava/util/logging/Level;", "jc_record_getLevel", "i64")
	lmgi(rec, "setLevel", "(Ljava/util/logging/Level;)V", "jc_record_setLevel", "void", "i64")
	lmgi(rec, "getSequenceNumber", "()J", "jc_record_getSequenceNumber", "i64")
	lmgi(rec, "setSequenceNumber", "(J)V", "jc_record_setSequenceNumber", "void", "i64")
	lmgi(rec, "getSourceClassName", "()Ljava/lang/String;", "jc_record_getSourceClassName", "i64")
	lmgi(rec, "setSourceClassName", "(Ljava/lang/String;)V", "jc_record_setSourceClassName", "void", "i64")
	lmgi(rec, "getSourceMethodName", "()Ljava/lang/String;", "jc_record_getSourceMethodName", "i64")
	lmgi(rec, "setSourceMethodName", "(Ljava/lang/String;)V", "jc_record_setSourceMethodName", "void", "i64")
	lmgi(rec, "getMessage", "()Ljava/lang/String;", "jc_record_getMessage", "i64")
	lmgi(rec, "setMessage", "(Ljava/lang/String;)V", "jc_record_setMessage", "void", "i64")
	lmgi(rec, "getParameters", "()[Ljava/lang/Object;", "jc_record_getParameters", "i64")
	lmgi(rec, "setParameters", "([Ljava/lang/Object;)V", "jc_record_setParameters", "void", "i64")
	lmgi(rec, "getThreadID", "()I", "jc_record_getThreadID", "i32")
	lmgi(rec, "setThreadID", "(I)V", "jc_record_setThreadID", "void", "i32")
	lmgi(rec, "getLongThreadID", "()J", "jc_record_getLongThreadID", "i64")
	add(rec, "setLongThreadID", "(J)Ljava/util/logging/LogRecord;",
		&Intrinsic{Sym: "jc_record_setLongThreadID", Ret: "void", Params: []string{"i64", "i64"}, Instance: true, Self: true, Requires: logReq})
	lmgi(rec, "getMillis", "()J", "jc_record_getMillis", "i64")
	lmgi(rec, "setMillis", "(J)V", "jc_record_setMillis", "void", "i64")
	lmgi(rec, "getInstant", "()Ljava/time/Instant;", "jc_record_getInstant", "i64")
	lmgi(rec, "setInstant", "(Ljava/time/Instant;)V", "jc_record_setInstant", "void", "i64")
	lmgi(rec, "getThrown", "()Ljava/lang/Throwable;", "jc_record_getThrown", "i64")
	lmgi(rec, "setThrown", "(Ljava/lang/Throwable;)V", "jc_record_setThrown", "void", "i64")

	logger := "java/util/logging/Logger"
	add(logger, "getLogger", "(Ljava/lang/String;)Ljava/util/logging/Logger;",
		&Intrinsic{Sym: "jc_logger_getLogger", Ret: "i64", Params: []string{"i64"}, Requires: logReq})
	add(logger, "getLogger", "(Ljava/lang/String;Ljava/lang/String;)Ljava/util/logging/Logger;",
		&Intrinsic{Sym: "jc_logger_getLogger_rb", Ret: "i64", Params: []string{"i64", "i64"}, Requires: logReq})
	add(logger, "getAnonymousLogger", "()Ljava/util/logging/Logger;",
		&Intrinsic{Sym: "jc_logger_getAnonymousLogger", Ret: "i64", Requires: logReq})
	add(logger, "getAnonymousLogger", "(Ljava/lang/String;)Ljava/util/logging/Logger;",
		&Intrinsic{Sym: "jc_logger_getAnonymousLogger_rb", Ret: "i64", Params: []string{"i64"}, Requires: logReq})
	add(logger, "getGlobal", "()Ljava/util/logging/Logger;",
		&Intrinsic{Sym: "jc_logger_getGlobal", Ret: "i64", Requires: logReq})
	lmgi(logger, "<init>", "(Ljava/lang/String;Ljava/lang/String;)V", "jc_logger_init", "void", "i64", "i64")
	lmgi(logger, "getResourceBundle", "()Ljava/util/ResourceBundle;", "jc_logger_getResourceBundle", "i64")
	lmgi(logger, "getResourceBundleName", "()Ljava/lang/String;", "jc_logger_getResourceBundleName", "i64")
	lmgi(logger, "setResourceBundle", "(Ljava/util/ResourceBundle;)V", "jc_logger_setResourceBundle", "void", "i64")
	lmgi(logger, "setFilter", "(Ljava/util/logging/Filter;)V", "jc_logger_setFilter", "void", "i64")
	lmgi(logger, "getFilter", "()Ljava/util/logging/Filter;", "jc_logger_getFilter", "i64")
	lmgi(logger, "log", "(Ljava/util/logging/LogRecord;)V", "jc_logger_log_record", "void", "i64")
	lmgi(logger, "log", "(Ljava/util/logging/Level;Ljava/lang/String;)V", "jc_logger_log_level", "void", "i64", "i64")
	lmgi(logger, "log", "(Ljava/util/logging/Level;Ljava/util/function/Supplier;)V", "jc_logger_log_supplier", "void", "i64", "i64")
	lmgi(logger, "log", "(Ljava/util/logging/Level;Ljava/lang/String;Ljava/lang/Object;)V", "jc_logger_log_obj", "void", "i64", "i64", "i64")
	lmgi(logger, "log", "(Ljava/util/logging/Level;Ljava/lang/String;[Ljava/lang/Object;)V", "jc_logger_log_arr", "void", "i64", "i64", "i64")
	lmgi(logger, "log", "(Ljava/util/logging/Level;Ljava/lang/String;Ljava/lang/Throwable;)V", "jc_logger_log_throw", "void", "i64", "i64", "i64")
	lmgi(logger, "log", "(Ljava/util/logging/Level;Ljava/lang/Throwable;Ljava/util/function/Supplier;)V", "jc_logger_log_throw_supplier", "void", "i64", "i64", "i64")
	lmgi(logger, "logp", "(Ljava/util/logging/Level;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)V", "jc_logger_logp_msg", "void", "i64", "i64", "i64", "i64")
	lmgi(logger, "logp", "(Ljava/util/logging/Level;Ljava/lang/String;Ljava/lang/String;Ljava/util/function/Supplier;)V", "jc_logger_logp_supplier", "void", "i64", "i64", "i64", "i64")
	lmgi(logger, "logp", "(Ljava/util/logging/Level;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/Object;)V", "jc_logger_logp_obj", "void", "i64", "i64", "i64", "i64", "i64")
	lmgi(logger, "logp", "(Ljava/util/logging/Level;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;[Ljava/lang/Object;)V", "jc_logger_logp_arr", "void", "i64", "i64", "i64", "i64", "i64")
	lmgi(logger, "logp", "(Ljava/util/logging/Level;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/Throwable;)V", "jc_logger_logp_throw", "void", "i64", "i64", "i64", "i64", "i64")
	lmgi(logger, "logp", "(Ljava/util/logging/Level;Ljava/lang/String;Ljava/lang/String;Ljava/lang/Throwable;Ljava/util/function/Supplier;)V", "jc_logger_logp_throw_supplier", "void", "i64", "i64", "i64", "i64", "i64")
	lmgi(logger, "logrb", "(Ljava/util/logging/Level;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)V", "jc_logger_logrb_msg", "void", "i64", "i64", "i64", "i64", "i64")
	lmgi(logger, "logrb", "(Ljava/util/logging/Level;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/Object;)V", "jc_logger_logrb_obj", "void", "i64", "i64", "i64", "i64", "i64", "i64")
	lmgi(logger, "logrb", "(Ljava/util/logging/Level;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;[Ljava/lang/Object;)V", "jc_logger_logrb_arr", "void", "i64", "i64", "i64", "i64", "i64", "i64")
	lmgi(logger, "logrb", "(Ljava/util/logging/Level;Ljava/lang/String;Ljava/lang/String;Ljava/util/logging/ResourceBundle;Ljava/lang/String;[Ljava/lang/Object;)V", "jc_logger_logrb_rb_arr", "void", "i64", "i64", "i64", "i64", "i64", "i64", "i64")
	lmgi(logger, "logrb", "(Ljava/util/logging/Level;Ljava/util/logging/ResourceBundle;Ljava/lang/String;[Ljava/lang/Object;)V", "jc_logger_logrb_rb_arr2", "void", "i64", "i64", "i64", "i64")
	lmgi(logger, "logrb", "(Ljava/util/logging/Level;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/Throwable;)V", "jc_logger_logrb_throw", "void", "i64", "i64", "i64", "i64", "i64", "i64")
	lmgi(logger, "logrb", "(Ljava/util/logging/Level;Ljava/lang/String;Ljava/lang/String;Ljava/util/logging/ResourceBundle;Ljava/lang/String;Ljava/lang/Throwable;)V", "jc_logger_logrb_rb_throw", "void", "i64", "i64", "i64", "i64", "i64", "i64", "i64")
	lmgi(logger, "logrb", "(Ljava/util/logging/Level;Ljava/util/logging/ResourceBundle;Ljava/lang/String;Ljava/lang/Throwable;)V", "jc_logger_logrb_rb_throw2", "void", "i64", "i64", "i64", "i64")
	lmgi(logger, "entering", "(Ljava/lang/String;Ljava/lang/String;)V", "jc_logger_entering", "void", "i64", "i64")
	lmgi(logger, "entering", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/Object;)V", "jc_logger_entering_obj", "void", "i64", "i64", "i64")
	lmgi(logger, "entering", "(Ljava/lang/String;Ljava/lang/String;[Ljava/lang/Object;)V", "jc_logger_entering_arr", "void", "i64", "i64", "i64")
	lmgi(logger, "exiting", "(Ljava/lang/String;Ljava/lang/String;)V", "jc_logger_exiting", "void", "i64", "i64")
	lmgi(logger, "exiting", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/Object;)V", "jc_logger_exiting_obj", "void", "i64", "i64", "i64")
	lmgi(logger, "throwing", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/Throwable;)V", "jc_logger_throwing", "void", "i64", "i64", "i64")
	for i, name := range []string{"severe", "warning", "info", "config", "fine", "finer", "finest"} {
		add(logger, name, "(Ljava/lang/String;)V", &Intrinsic{Sym: "jc_logger_log_const", Ret: "void",
			Params: []string{"i64", "i64", "i32"}, Instance: true, Requires: logReq, Extra: []string{fmt.Sprintf("i32 %d", i)}})
		add(logger, name, "(Ljava/util/function/Supplier;)V", &Intrinsic{Sym: "jc_logger_log_const_supplier", Ret: "void",
			Params: []string{"i64", "i64", "i32"}, Instance: true, Requires: logReq, Extra: []string{fmt.Sprintf("i32 %d", i)}})
	}
	lmgi(logger, "setLevel", "(Ljava/util/logging/Level;)V", "jc_logger_setLevel", "void", "i64")
	lmgi(logger, "getLevel", "()Ljava/util/logging/Level;", "jc_logger_getLevel", "i64")
	lmgi(logger, "isLoggable", "(Ljava/util/logging/Level;)Z", "jc_logger_isLoggable", "i32", "i64")
	lmgi(logger, "getName", "()Ljava/lang/String;", "jc_logger_getName", "i64")
	lmgi(logger, "toString", "()Ljava/lang/String;", "jc_logger_toString", "i64")
	lmgi(logger, "addHandler", "(Ljava/util/logging/Handler;)V", "jc_logger_addHandler", "void", "i64")
	lmgi(logger, "removeHandler", "(Ljava/util/logging/Handler;)V", "jc_logger_removeHandler", "void", "i64")
	lmgi(logger, "getHandlers", "()[Ljava/util/logging/Handler;", "jc_logger_getHandlers", "i64")
	lmgi(logger, "setUseParentHandlers", "(Z)V", "jc_logger_setUseParentHandlers", "void", "i32")
	lmgi(logger, "getUseParentHandlers", "()Z", "jc_logger_getUseParentHandlers", "i32")
	lmgi(logger, "getParent", "()Ljava/util/logging/Logger;", "jc_logger_getParent", "i64")
	lmgi(logger, "setParent", "(Ljava/util/logging/Logger;)V", "jc_logger_setParent", "void", "i64")

	lm := "java/util/logging/LogManager"
	add(lm, "getLogManager", "()Ljava/util/logging/LogManager;",
		&Intrinsic{Sym: "jc_logmanager_get", Ret: "i64", Requires: logReq})
	lmgi(lm, "addLogger", "(Ljava/util/logging/Logger;)Z", "jc_logmanager_addLogger", "i32", "i64")
	lmgi(lm, "getLogger", "(Ljava/lang/String;)Ljava/util/logging/Logger;", "jc_logmanager_getLogger", "i64", "i64")
	lmgi(lm, "getLoggerNames", "()Ljava/util/Enumeration;", "jc_logmanager_getLoggerNames", "i64")
	lmgi(lm, "readConfiguration", "()V", "jc_logmanager_readConfiguration", "void")
	lmgi(lm, "reset", "()V", "jc_logmanager_reset", "void")
	lmgi(lm, "readConfiguration", "(Ljava/io/InputStream;)V", "jc_logmanager_readConfiguration_stream", "void", "i64")
	lmgi(lm, "updateConfiguration", "(Ljava/util/function/Function;)V", "jc_logmanager_updateConfiguration", "void", "i64")
	lmgi(lm, "updateConfiguration", "(Ljava/io/InputStream;Ljava/util/function/Function;)V", "jc_logmanager_updateConfiguration_stream", "void", "i64", "i64")
	lmgi(lm, "getProperty", "(Ljava/lang/String;)Ljava/lang/String;", "jc_logmanager_getProperty", "i64", "i64")
	lmgi(lm, "checkAccess", "()V", "jc_logmanager_checkAccess", "void")
	add(lm, "getLoggingMXBean", "()Ljava/util/logging/LoggingMXBean;",
		&Intrinsic{Sym: "jc_logmanager_getLoggingMXBean", Ret: "i64", Requires: logReq})
	lmgi(lm, "addConfigurationListener", "(Ljava/lang/Runnable;)Ljava/util/logging/LogManager;", "jc_logmanager_addConfigurationListener", "i64", "i64")
	lmgi(lm, "removeConfigurationListener", "(Ljava/lang/Runnable;)V", "jc_logmanager_removeConfigurationListener", "void", "i64")

	handler := "java/util/logging/Handler"
	lmgi(handler, "<init>", "()V", "jc_handler_init", "void")
	lmgi(handler, "setFormatter", "(Ljava/util/logging/Formatter;)V", "jc_handler_setFormatter", "void", "i64")
	lmgi(handler, "getFormatter", "()Ljava/util/logging/Formatter;", "jc_handler_getFormatter", "i64")
	lmgi(handler, "setEncoding", "(Ljava/lang/String;)V", "jc_handler_setEncoding", "void", "i64")
	lmgi(handler, "getEncoding", "()Ljava/lang/String;", "jc_handler_getEncoding", "i64")
	lmgi(handler, "setFilter", "(Ljava/util/logging/Filter;)V", "jc_handler_setFilter", "void", "i64")
	lmgi(handler, "getFilter", "()Ljava/util/logging/Filter;", "jc_handler_getFilter", "i64")
	lmgi(handler, "setErrorManager", "(Ljava/util/logging/ErrorManager;)V", "jc_handler_setErrorManager", "void", "i64")
	lmgi(handler, "getErrorManager", "()Ljava/util/logging/ErrorManager;", "jc_handler_getErrorManager", "i64")
	lmgi(handler, "setLevel", "(Ljava/util/logging/Level;)V", "jc_handler_setLevel", "void", "i64")
	lmgi(handler, "getLevel", "()Ljava/util/logging/Level;", "jc_handler_getLevel", "i64")
	lmgi(handler, "reportError", "(Ljava/lang/String;Ljava/lang/Exception;I)V", "jc_handler_reportError", "void", "i64", "i64", "i32")
	lmgiD(handler, "isLoggable", "(Ljava/util/logging/LogRecord;)Z", "jc_handler_isLoggable", "jc_log_dispatch_isLoggable", "i32", "i64")
	lmgiD(handler, "publish", "(Ljava/util/logging/LogRecord;)V", "jc_handler_publish_base", "jc_log_dispatch_publish", "void", "i64")
	lmgiD(handler, "flush", "()V", "jc_handler_flush_base", "jc_log_dispatch_flush", "void")
	lmgiD(handler, "close", "()V", "jc_handler_close_base", "jc_log_dispatch_close", "void")

	stream := "java/util/logging/StreamHandler"
	lmgi(stream, "<init>", "()V", "jc_log_stream_init", "void")
	lmgi(stream, "<init>", "(Ljava/io/OutputStream;Ljava/util/logging/Formatter;)V", "jc_log_stream_init_out", "void", "i64", "i64")
	lmgi(stream, "setOutputStream", "(Ljava/io/OutputStream;)V", "jc_log_stream_setOutputStream", "void", "i64")
	lmgiD(stream, "publish", "(Ljava/util/logging/LogRecord;)V", "jc_log_stream_publish", "jc_log_dispatch_publish", "void", "i64")
	lmgiD(stream, "flush", "()V", "jc_log_stream_flush", "jc_log_dispatch_flush", "void")
	lmgiD(stream, "close", "()V", "jc_log_stream_close", "jc_log_dispatch_close", "void")
	lmgiD(stream, "isLoggable", "(Ljava/util/logging/LogRecord;)Z", "jc_handler_isLoggable", "jc_log_dispatch_isLoggable", "i32", "i64")

	console := "java/util/logging/ConsoleHandler"
	lmgi(console, "<init>", "()V", "jc_log_console_init", "void")
	lmgiD(console, "publish", "(Ljava/util/logging/LogRecord;)V", "jc_log_console_publish", "jc_log_dispatch_publish", "void", "i64")
	lmgiD(console, "close", "()V", "jc_log_console_close", "jc_log_dispatch_close", "void")

	fileh := "java/util/logging/FileHandler"
	lmgi(fileh, "<init>", "()V", "jc_filehandler_init", "void")
	lmgi(fileh, "<init>", "(Ljava/lang/String;)V", "jc_filehandler_init_pattern", "void", "i64")
	lmgi(fileh, "<init>", "(Ljava/lang/String;Z)V", "jc_filehandler_init_pattern_append", "void", "i64", "i32")
	lmgi(fileh, "<init>", "(Ljava/lang/String;II)V", "jc_filehandler_init_pattern_limit_count", "void", "i64", "i32", "i32")
	lmgi(fileh, "<init>", "(Ljava/lang/String;IIZ)V", "jc_filehandler_init_pattern_limit_count_append", "void", "i64", "i32", "i32", "i32")
	lmgi(fileh, "<init>", "(Ljava/lang/String;JIZ)V", "jc_filehandler_init_pattern_long_count_append", "void", "i64", "i64", "i32", "i32")
	lmgiD(fileh, "publish", "(Ljava/util/logging/LogRecord;)V", "jc_filehandler_publish", "jc_log_dispatch_publish", "void", "i64")
	lmgiD(fileh, "close", "()V", "jc_filehandler_close", "jc_log_dispatch_close", "void")

	sockh := "java/util/logging/SocketHandler"
	lmgi(sockh, "<init>", "()V", "jc_sockethandler_init", "void")
	lmgi(sockh, "<init>", "(Ljava/lang/String;I)V", "jc_sockethandler_init_host", "void", "i64", "i32")
	lmgiD(sockh, "publish", "(Ljava/util/logging/LogRecord;)V", "jc_sockethandler_publish", "jc_log_dispatch_publish", "void", "i64")
	lmgiD(sockh, "close", "()V", "jc_sockethandler_close", "jc_log_dispatch_close", "void")

	memh := "java/util/logging/MemoryHandler"
	lmgi(memh, "<init>", "()V", "jc_memoryhandler_init", "void")
	lmgi(memh, "<init>", "(Ljava/util/logging/Handler;ILjava/util/logging/Level;)V", "jc_memoryhandler_init_target", "void", "i64", "i32", "i64")
	lmgiD(memh, "publish", "(Ljava/util/logging/LogRecord;)V", "jc_memoryhandler_publish", "jc_log_dispatch_publish", "void", "i64")
	lmgi(memh, "push", "()V", "jc_memoryhandler_push", "void")
	lmgiD(memh, "flush", "()V", "jc_memoryhandler_flush", "jc_log_dispatch_flush", "void")
	lmgiD(memh, "close", "()V", "jc_memoryhandler_close", "jc_log_dispatch_close", "void")
	lmgi(memh, "setPushLevel", "(Ljava/util/logging/Level;)V", "jc_memoryhandler_setPushLevel", "void", "i64")
	lmgi(memh, "getPushLevel", "()Ljava/util/logging/Level;", "jc_memoryhandler_getPushLevel", "i64")
	lmgiD(memh, "isLoggable", "(Ljava/util/logging/LogRecord;)Z", "jc_handler_isLoggable", "jc_log_dispatch_isLoggable", "i32", "i64")

	fmtcls := "java/util/logging/Formatter"
	lmgi(fmtcls, "<init>", "()V", "jc_formatter_init", "void")
	lmgiD(fmtcls, "format", "(Ljava/util/logging/LogRecord;)Ljava/lang/String;", "jc_formatter_format_base", "jc_log_dispatch_format", "i64", "i64")
	lmgiD(fmtcls, "getHead", "(Ljava/util/logging/Handler;)Ljava/lang/String;", "jc_formatter_getHead", "jc_log_dispatch_getHead", "i64", "i64")
	lmgiD(fmtcls, "getTail", "(Ljava/util/logging/Handler;)Ljava/lang/String;", "jc_formatter_getTail", "jc_log_dispatch_getTail", "i64", "i64")
	lmgiD(fmtcls, "formatMessage", "(Ljava/util/logging/LogRecord;)Ljava/lang/String;", "jc_formatter_formatMessage", "jc_log_dispatch_formatMessage", "i64", "i64")

	simple := "java/util/logging/SimpleFormatter"
	lmgi(simple, "<init>", "()V", "jc_simpleformatter_init", "void")
	lmgiD(simple, "format", "(Ljava/util/logging/LogRecord;)Ljava/lang/String;", "jc_simpleformatter_format", "jc_log_dispatch_format", "i64", "i64")

	xmlf := "java/util/logging/XMLFormatter"
	lmgi(xmlf, "<init>", "()V", "jc_xmlformatter_init", "void")
	lmgiD(xmlf, "format", "(Ljava/util/logging/LogRecord;)Ljava/lang/String;", "jc_xmlformatter_format", "jc_log_dispatch_format", "i64", "i64")
	lmgiD(xmlf, "getHead", "(Ljava/util/logging/Handler;)Ljava/lang/String;", "jc_xmlformatter_getHead", "jc_log_dispatch_getHead", "i64", "i64")
	lmgiD(xmlf, "getTail", "(Ljava/util/logging/Handler;)Ljava/lang/String;", "jc_xmlformatter_getTail", "jc_log_dispatch_getTail", "i64", "i64")

	em := "java/util/logging/ErrorManager"
	lmgi(em, "<init>", "()V", "jc_errormanager_init", "void")
	lmgi(em, "error", "(Ljava/lang/String;Ljava/lang/Exception;I)V", "jc_errormanager_error", "void", "i64", "i64", "i32")

	lp := "java/util/logging/LoggingPermission"
	lmgi(lp, "<init>", "(Ljava/lang/String;Ljava/lang/String;)V", "jc_loggingpermission_init", "void", "i64", "i64")
	lmgi("java/security/Permission", "getName", "()Ljava/lang/String;", "jc_permission_getName", "i64")
	lmgi("java/security/Permission", "getActions", "()Ljava/lang/String;", "jc_permission_getActions", "i64")
	lmgi("java/security/Permission", "implies", "(Ljava/security/Permission;)Z", "jc_permission_implies", "i32", "i64")
	lmgi("java/security/Permission", "hashCode", "()I", "jc_permission_hashCode", "i32")
	lmgi("java/security/Permission", "getName", "()Ljava/lang/String;", "jc_permission_getName", "i64")

	mx := "java/util/logging/Logging"
	lmgi(mx, "getLoggerNames", "()Ljava/util/List;", "jc_log_mx_getLoggerNames", "i64")
	lmgi(mx, "getLoggerLevel", "(Ljava/lang/String;)Ljava/lang/String;", "jc_log_mx_getLoggerLevel", "i64", "i64")
	lmgi(mx, "setLoggerLevel", "(Ljava/lang/String;Ljava/lang/String;)V", "jc_log_mx_setLoggerLevel", "void", "i64", "i64")
	lmgi(mx, "getParentLoggerName", "(Ljava/lang/String;)Ljava/lang/String;", "jc_log_mx_getParentLoggerName", "i64", "i64")
	add("java/util/Collections", "list", "(Ljava/util/Enumeration;)Ljava/util/ArrayList;",
		&Intrinsic{Sym: "jc_collections_list_enum", Ret: "i64", Params: []string{"i64"},
			Requires: []string{"java/util/ArrayList", "jc/EntryEnum", "java/util/Enumeration"}})
	add("java/util/Collections", "enumeration", "(Ljava/util/Collection;)Ljava/util/Enumeration;",
		&Intrinsic{Sym: "jc_collections_enumeration", Ret: "i64", Params: []string{"i64"},
			Requires: []string{"java/util/Collection", "java/lang/Iterable", "java/util/Iterator",
				"java/util/Enumeration", "jc/CollectionEnum"}})

	// java.text.Normalizer and java.text.Normalizer.Form
	normReq := []string{"java/text/Normalizer", "java/text/Normalizer$Form"}
	add("java/text/Normalizer", "normalize", "(Ljava/lang/CharSequence;Ljava/text/Normalizer$Form;)Ljava/lang/String;", &Intrinsic{Sym: "jc_normalizer_normalize", Ret: "i64", Params: []string{"i64", "i64"}, Requires: normReq})
	add("java/text/Normalizer", "isNormalized", "(Ljava/lang/CharSequence;Ljava/text/Normalizer$Form;)Z", &Intrinsic{Sym: "jc_normalizer_isNormalized", Ret: "i32", Params: []string{"i64", "i64"}, Requires: normReq})
	add("java/text/Normalizer$Form", "values", "()[Ljava/text/Normalizer$Form;", &Intrinsic{Sym: "jc_normalizer_form_values", Ret: "i64", Requires: []string{"[Ljava/text/Normalizer$Form;"}})
	add("java/text/Normalizer$Form", "valueOf", "(Ljava/lang/String;)Ljava/text/Normalizer$Form;", &Intrinsic{Sym: "jc_normalizer_form_valueOf", Ret: "i64", Params: []string{"i64"}, Requires: []string{"java/text/Normalizer$Form", "java/lang/IllegalArgumentException"}})
	add("java/text/Normalizer$Form", "name", "()Ljava/lang/String;", &Intrinsic{Sym: "jc_enum_name", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/text/Normalizer$Form", "toString", "()Ljava/lang/String;", &Intrinsic{Sym: "jc_enum_name", Ret: "i64", Params: []string{"i64"}, Instance: true})
	add("java/text/Normalizer$Form", "ordinal", "()I", &Intrinsic{Sym: "jc_enum_ordinal", Ret: "i32", Params: []string{"i64"}, Instance: true})
	add("java/text/Normalizer$Form", "compareTo", "(Ljava/lang/Enum;)I", &Intrinsic{Sym: "jc_enum_compareTo", Ret: "i32", Params: []string{"i64", "i64"}, Instance: true})

	// java.lang.StringBuffer shares the StringBuilder backing layout and
	// ABI; mirror its intrinsics with StringBuffer return descriptors.
	for key, in := range m {
		parts := strings.SplitN(key, "|", 3)
		if len(parts) != 3 || parts[0] != "java/lang/StringBuilder" {
			continue
		}
		desc := strings.ReplaceAll(parts[2], "Ljava/lang/StringBuilder;", "Ljava/lang/StringBuffer;")
		copied := *in
		m[intKey("java/lang/StringBuffer", parts[1], desc)] = &copied
	}

	compatAdd := func(owner, name, desc string, in *Intrinsic) {
		key := intKey(owner, name, desc)
		if _, exists := m[key]; !exists {
			add(owner, name, desc, in)
		}
	}
	addCompatIntrinsics(m, compatAdd)
	addLoomIntrinsics(add)
	addStreamIntrinsics(m, add)
	return m
}

// intrinsicFor looks up a JDK method intrinsic, following superclasses so that
// e.g. println(Object) handles any receiver type.
func (w *World) intrinsicFor(owner, name, desc string) *Intrinsic {
	if in := w.dynamicMethodHandleIntrinsic(owner, name, desc); in != nil {
		return in
	}
	if in := w.dynamicVarHandleIntrinsic(owner, name, desc); in != nil {
		return in
	}
	ci := w.mustClass(owner)
	if ci == nil {
		return nil
	}
	for c := ci; c != nil; c = c.Sup {
		if c.CF != nil {
			// A class file method always wins over a runtime intrinsic.
			if _, ok := c.Methods[name+desc]; ok {
				return nil
			}
			continue
		}
		if in, ok := intrinsics[intKey(c.Name, name, desc)]; ok {
			return in
		}
	}
	if ci.IsIface && ci.CF != nil {
		// External interface owners (for example fastutil interfaces extending
		// JDK functional interfaces) inherit runtime-provided default methods.
		// Built-in JDK interfaces already resolve their own runtime dispatch;
		// walking their superinterfaces would e.g. give BlockingQueue.add the
		// generic Collection/Queue jc_coll_add helper instead of its queue impl.
		seen := map[string]bool{}
		var walk func(*ClassInfo) *Intrinsic
		walk = func(in *ClassInfo) *Intrinsic {
			if in == nil || seen[in.Name] {
				return nil
			}
			seen[in.Name] = true
			if in.CF != nil {
				if _, ok := in.Methods[name+desc]; ok {
					return nil
				}
			} else if intr, ok := intrinsics[intKey(in.Name, name, desc)]; ok {
				return intr
			}
			for _, sup := range in.Ifaces {
				if intr := walk(sup); intr != nil {
					return intr
				}
			}
			return nil
		}
		for _, in := range ci.Ifaces {
			if intr := walk(in); intr != nil {
				return intr
			}
		}
	}
	return nil
}

// Remaining collection implementations and wrapper views.
func init() {
	for name, def := range map[string]builtinDef{
		"java/util/WeakHashMap": {Name: "java/util/WeakHashMap", Super: "java/lang/Object", Size: 56},
		"java/util/EnumMap":     {Name: "java/util/EnumMap", Super: "java/lang/Object", Size: 56},
		"java/util/EnumSet":     {Name: "java/util/EnumSet", Super: "java/lang/Object", Size: 24},
		"java/util/BitSet":      {Name: "java/util/BitSet", Super: "java/lang/Object", Size: 24},

		"java/util/Collections$UnmodifiableCollection":   {Name: "java/util/Collections$UnmodifiableCollection", Super: "java/lang/Object", Size: 24},
		"java/util/Collections$UnmodifiableSet":          {Name: "java/util/Collections$UnmodifiableSet", Super: "java/lang/Object", Size: 24},
		"java/util/Collections$UnmodifiableList":         {Name: "java/util/Collections$UnmodifiableList", Super: "java/lang/Object", Size: 24},
		"java/util/Collections$UnmodifiableMap":          {Name: "java/util/Collections$UnmodifiableMap", Super: "java/lang/Object", Size: 24},
		"java/util/Collections$UnmodifiableSortedSet":    {Name: "java/util/Collections$UnmodifiableSortedSet", Super: "java/lang/Object", Size: 24},
		"java/util/Collections$UnmodifiableNavigableSet": {Name: "java/util/Collections$UnmodifiableNavigableSet", Super: "java/lang/Object", Size: 24},
		"java/util/Collections$UnmodifiableSortedMap":    {Name: "java/util/Collections$UnmodifiableSortedMap", Super: "java/lang/Object", Size: 24},
		"java/util/Collections$UnmodifiableNavigableMap": {Name: "java/util/Collections$UnmodifiableNavigableMap", Super: "java/lang/Object", Size: 24},
		"java/util/Collections$SynchronizedCollection":   {Name: "java/util/Collections$SynchronizedCollection", Super: "java/lang/Object", Size: 24},
		"java/util/Collections$SynchronizedSet":          {Name: "java/util/Collections$SynchronizedSet", Super: "java/lang/Object", Size: 24},
		"java/util/Collections$SynchronizedList":         {Name: "java/util/Collections$SynchronizedList", Super: "java/lang/Object", Size: 24},
		"java/util/Collections$SynchronizedMap":          {Name: "java/util/Collections$SynchronizedMap", Super: "java/lang/Object", Size: 24},
		"java/util/Collections$SynchronizedSortedSet":    {Name: "java/util/Collections$SynchronizedSortedSet", Super: "java/lang/Object", Size: 24},
		"java/util/Collections$SynchronizedNavigableSet": {Name: "java/util/Collections$SynchronizedNavigableSet", Super: "java/lang/Object", Size: 24},
		"java/util/Collections$SynchronizedSortedMap":    {Name: "java/util/Collections$SynchronizedSortedMap", Super: "java/lang/Object", Size: 24},
		"java/util/Collections$SynchronizedNavigableMap": {Name: "java/util/Collections$SynchronizedNavigableMap", Super: "java/lang/Object", Size: 24},
	} {
		builtinDefs[name] = def
	}
}

// java.util.logging and permission type layouts.
func init() {
	for name, def := range map[string]builtinDef{
		"java/security/Permission":            {Name: "java/security/Permission", Super: "java/lang/Object", Size: 16},
		"java/security/BasicPermission":       {Name: "java/security/BasicPermission", Super: "java/security/Permission", Size: 16},
		"java/util/logging/LoggingPermission": {Name: "java/util/logging/LoggingPermission", Super: "java/security/BasicPermission", Size: 16},
		"java/util/logging/Level":             {Name: "java/util/logging/Level", Super: "java/lang/Object", Size: 16},
		"java/util/logging/LogRecord":         {Name: "java/util/logging/LogRecord", Super: "java/lang/Object", Size: 16},
		"java/util/logging/Logger":            {Name: "java/util/logging/Logger", Super: "java/lang/Object", Size: 16},
		"java/util/logging/LogManager":        {Name: "java/util/logging/LogManager", Super: "java/lang/Object", Size: 16},
		"java/util/logging/Handler":           {Name: "java/util/logging/Handler", Super: "java/lang/Object", Size: 16},
		"java/util/logging/StreamHandler":     {Name: "java/util/logging/StreamHandler", Super: "java/util/logging/Handler", Size: 16},
		"java/util/logging/ConsoleHandler":    {Name: "java/util/logging/ConsoleHandler", Super: "java/util/logging/StreamHandler", Size: 16},
		"java/util/logging/FileHandler":       {Name: "java/util/logging/FileHandler", Super: "java/util/logging/StreamHandler", Size: 16},
		"java/util/logging/SocketHandler":     {Name: "java/util/logging/SocketHandler", Super: "java/util/logging/StreamHandler", Size: 16},
		"java/util/logging/MemoryHandler":     {Name: "java/util/logging/MemoryHandler", Super: "java/util/logging/Handler", Size: 16},
		"java/util/logging/Formatter":         {Name: "java/util/logging/Formatter", Super: "java/lang/Object", Size: 16},
		"java/util/logging/SimpleFormatter":   {Name: "java/util/logging/SimpleFormatter", Super: "java/util/logging/Formatter", Size: 16},
		"java/util/logging/XMLFormatter":      {Name: "java/util/logging/XMLFormatter", Super: "java/util/logging/Formatter", Size: 16},
		"java/util/logging/ErrorManager":      {Name: "java/util/logging/ErrorManager", Super: "java/lang/Object", Size: 16},
		"java/util/logging/Filter": {Name: "java/util/logging/Filter", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{{"isLoggable", "(Ljava/util/logging/LogRecord;)Z"}}},
		"java/util/logging/LoggingMXBean": {Name: "java/util/logging/LoggingMXBean", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{{"getLoggerNames", "()Ljava/util/List;"},
				{"getLoggerLevel", "(Ljava/lang/String;)Ljava/lang/String;"},
				{"setLoggerLevel", "(Ljava/lang/String;Ljava/lang/String;)V"},
				{"getParentLoggerName", "(Ljava/lang/String;)Ljava/lang/String;"}}},
		"java/util/logging/Logging": {Name: "java/util/logging/Logging", Super: "java/lang/Object", Size: 16},
	} {
		builtinDefs[name] = def
	}
	builtinIfaces["java/util/logging/Logging"] = []string{"java/util/logging/LoggingMXBean"}
	builtinIfaces["java/util/logging/Logger"] = []string{"java/io/Serializable"}
	builtinIfaces["java/util/logging/Level"] = []string{"java/io/Serializable"}
	builtinIfaces["java/util/logging/LogRecord"] = []string{"java/io/Serializable"}
	builtinIfaces["java/util/logging/LoggingPermission"] = []string{"java/io/Serializable"}
}

func atoiSimple(s string) int {
	if s == "0" {
		return 0
	}
	if s == "1" {
		return 1
	}
	if s == "2" {
		return 2
	}
	if s == "3" {
		return 3
	}
	return 0
}

// Serialization support wrapper classes and JDK wire-type descriptors.
func init() {
	for name, def := range map[string]builtinDef{
		"java/io/ObjectOutputStream$PutField":                {Name: "java/io/ObjectOutputStream$PutField", Super: "java/lang/Object", Size: 24},
		"java/io/ObjectInputStream$GetField":                 {Name: "java/io/ObjectInputStream$GetField", Super: "java/lang/Object", Size: 24},
		"java/util/EnumSet$SerializationProxy":               {Name: "java/util/EnumSet$SerializationProxy", Super: "java/lang/Object", Size: 24},
		"java/util/Collections$UnmodifiableRandomAccessList": {Name: "java/util/Collections$UnmodifiableRandomAccessList", Super: "java/lang/Object", Size: 24},
		"java/util/Collections$SingletonList":                {Name: "java/util/Collections$SingletonList", Super: "java/lang/Object", Size: 24},
		"java/util/Collections$SingletonSet":                 {Name: "java/util/Collections$SingletonSet", Super: "java/lang/Object", Size: 24},
		"java/util/Collections$SingletonMap":                 {Name: "java/util/Collections$SingletonMap", Super: "java/lang/Object", Size: 24},
		"java/util/Collections$CopiesList":                   {Name: "java/util/Collections$CopiesList", Super: "java/lang/Object", Size: 24},
		"java/util/Collections$EmptyList":                    {Name: "java/util/Collections$EmptyList", Super: "java/lang/Object", Size: 16},
		"java/util/Collections$EmptySet":                     {Name: "java/util/Collections$EmptySet", Super: "java/lang/Object", Size: 16},
		"java/util/Collections$EmptyMap":                     {Name: "java/util/Collections$EmptyMap", Super: "java/lang/Object", Size: 16},
		"java/util/Collections$ReverseComparator":            {Name: "java/util/Collections$ReverseComparator", Super: "java/lang/Object", Size: 16},
	} {
		builtinDefs[name] = def
	}
}

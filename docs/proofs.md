# Proofs

Every claim below is reproducible with `scripts/fetch-test-jars.sh`,
`make build` and `go test ./... -count=1`.

## JBox2D 2.2.1.1 (physics engine, 167 classes, Java 6 bytecode)

```
$ ./build/jc build -cp testdata/jars/jbox2d-library-2.2.1.1.jar \
    -o physics examples/physics/Physics.java
$ ./physics
bodies=13
DYNAMIC x=5.7675924 y=0.31499833 angle=3.9200393E-5
DYNAMIC x=4.862622 y=0.31499985 angle=3.8808426E-5
DYNAMIC x=4.2048535 y=0.35499993 angle=-0.93921477
...
STATIC x=0.0 y=-1.0 angle=0.0
contacts=16
```

`TestJBox2D` runs the same program on the JVM and on the native binary and
requires identical stdout. Sample output above is byte-identical to `java`.

## org.json 20231013 (JSON parser/serializer, 47 classes, Java 8 bytecode)

```
$ ./build/jc build -cp testdata/jars/json-20231013.jar \
    -o jsonapp examples/json/JsonApp.java
$ ./jsonapp
jc v1
tags=java,llvm,native
ok=true
{"name":"jc","version":1,"tags":["java","llvm","native"],"nested":{"ok":true},"compiled":true,"count":3}
roundtrip=3,true,3
```

`TestJSONApp` compares typed access, array iteration, boolean access and the
round trip exactly, and compares the serialized document as JSON because
`HashMap` iteration order is unspecified (the runtime keeps insertion order,
HotSpot hashes).

## Commons Collections 4.4, Commons Codec 1.16.0, Commons Lang 3.12.0, Commons CLI 1.6.0, Commons Math 3.6.1, Jackson Core 2.17.1, Gson 2.10.1, jBCrypt 0.4, SLF4J Simple 2.0.13, JSON.simple 1.1.1, JNA 5.14.0

```
$ ./build/jc build -cp testdata/jars/commons-collections4-4.4.jar \
    -o collections examples/collections/CollectionsApp.java && ./collections
union=[a, b, c, d, c, d, e]
intersection=[c, d]
subtract=[a, b]
bag=2:2:5
$ ./build/jc build -cp testdata/jars/commons-codec-1.16.0.jar \
    -o codec examples/codec/CodecApp.java && ./codec
b64=amMgbmF0aXZlIHJ1bnRpbWU=
decoded=jc native runtime
hex=00010f10ff
bytes=jc
sha256=9f1c9ed30e18c43065c407b436df0ac3d4962085a78cb40e94bd70be1d2cfbb1
md5=b7adde8a9eec8ce92b5ee0507ce054a4
$ ./build/jc build -cp testdata/jars/commons-lang3-3.12.0.jar \
    -o commonslang examples/commonslang/CommonsLangApp.java && ./commonslang
text=Hello world
joined=a,b,c
parts=3:a|b|c
blank=true,pad=2,n=42,day=86400000
$ ./build/jc build -cp testdata/jars/jackson-core-2.17.1.jar \
    -o jackson examples/jackson/JacksonCoreApp.java && ./jackson
tokens=f=name;s=jc;f=values;i=1;i=2;i=3;f=ok;b=true
json={"name":"jc","answer":42,"ok":true}
$ ./build/jc build -cp testdata/jars/commons-cli-1.6.0.jar \
    -o cli examples/cli/CliApp.java && ./cli
name=jc
verbose=true,args=1
help=true,required=true
$ ./build/jc build -cp testdata/jars/commons-math3-3.6.1.jar \
    -o math examples/math/MathApp.java && ./math
mean=4.0,stddev=3.536,median=3.0
sqrt=12,max=3.5,fraction=1 / 2
$ ./build/jc build -cp testdata/jars/gson-2.10.1.jar \
    -o gsonapp examples/gson/GsonApp.java && ./gsonapp
name=jc
version=1
tags=java,llvm,native
ok=true
has=true,false
built=jc:true
size=4:3
$ ./build/jc build -cp testdata/jars/jbcrypt-0.4.jar \
    -o bcrypt examples/bcrypt/BcryptApp.java && ./bcrypt
match=true
mismatch=false
prefix=true,length=60
$ ./build/jc build -cp testdata/jars/slf4j-api-2.0.13.jar:testdata/jars/slf4j-simple-2.0.13.jar \
    -o slf4j examples/slf4j/Slf4jApp.java && ./slf4j
factory=org.slf4j.simple.SimpleLoggerFactory
logger=Slf4jApp
enabled=true:false
$ ./build/jc build -cp testdata/jars/json-simple-1.1.1.jar \
    -o jsonsimple examples/jsonsimple/JsonSimpleApp.java && ./jsonsimple
{"name":"jc","sum":6}
name=jc,count=3,sum=6
$ ./build/jc build -cp testdata/jars/jna-5.14.0.jar \
    -o nativeapp examples/native/JnaApp.java && ./nativeapp
abs=42
atoi=1234
pageSize=4096
```

`TestCommonsCollectionsJar`, `TestCommonsCodecJar`, `TestCommonsLangJar`,
`TestCommonsCLIJar`, `TestCommonsMathJar`, `TestJacksonCoreJar`,
`TestGsonJar`, `TestGsonRoundTripJar`, `TestBcryptJar`, `TestSlf4jSimpleJar`,
`TestJsonSimpleJar` and `TestJNAExample` require byte-identical stdout against HotSpot. The JNA
example loads POSIX libc and is skipped on Windows. The wider popular JAR
matrix, including native build/run follow-up for databind/full Gson/Guava/
Netty/H2 and other libraries, is recorded in
[docs/check-report.md](check-report.md).

## GeographicLib-Java 2.0 (geodesic math, Java 7 bytecode)

```
java: s12=5551759.4003186785 area=-6.889643573866406E11
jc:   s12=5551759.400318679  area=-6.889643573866487E11
```

`TestGeodesicJar` requires agreement within 1e-12 relative. The difference is
libm versus Java's fdlibm port, not an algorithmic difference.

## Bundled JVM (`jc bundle`)

```
$ ./build/jc bundle -o /tmp/bundle-hello /tmp/hjar/hello.jar
bundled /tmp/hjar/hello.jar -> /tmp/bundle-hello (61.2 MB, main Hello)
$ /tmp/bundle-hello/run
hello from jc
$ ls /tmp/bundle-hello
app.jar  run  run.bat  runtime
```

`TestBundle` builds the jar, bundles it, and runs the launcher. This path runs
any JVM application because it ships a JVM; it is not `jc`'s native runtime.

## Static runtime library

```
$ ./build/jc runtime
.../build/lib/arm64-apple-macosx11.0.0/libjc.a
$ ./build/jc runtime x86_64-unknown-linux-gnu
.../build/lib/x86_64-unknown-linux-gnu/libjc.a
$ ar t build/lib/arm64-apple-macosx11.0.0/libjc.a
jc_big.o
jc_regex.o
jc_runtime.o
$ ./build/jc build -runtime-lib "$(./build/jc runtime)" -o hello examples/hello/Hello.java
$ ./hello
hello from jc
```

`TestStaticRuntime` builds the archive, checks its members, links an app
against it and runs the binary.

## Benchmark

`scripts/bench.sh`, 801 bodies, 900 steps, Apple M2, HotSpot 27:

```
java:  real 2.76s  checksum 4617.079106178251
jc:    real 13.3s  checksum 4617.079106178251
```

Both binaries compute the same checksum.

## Differential corpus (milestone gate)

`TestCorpus` compiles every file in `testdata/corpus` with `javac --release 8`,
runs the class on the JVM, builds the native binary with `jc`, runs it in a
fresh working directory and requires identical stdout and exit codes.

```
$ go test ./internal/e2e -run TestCorpus -count=1 -v
=== RUN   TestCorpus
=== RUN   TestCorpus/Core
=== RUN   TestCorpus/IoBasics
=== RUN   TestCorpus/LambdaBasics
=== RUN   TestCorpus/ThreadsBasics
--- PASS: TestCorpus
```

## File and standard I/O (W3)

```
$ ./build/jc build -o io testdata/corpus/IoBasics.java
$ cd /tmp/scratch && /tmp/io </dev/null
mkdir=true
dir?true file?false
exists=true len=47
name=notes.txt
parent=work
dirList=1
line 1: first line
line 2: second line
line 3: count=42
line 4:  3.14|ab  |007
bytes=7 first=1 last=66
format=x--3-002.3
sep=1
prop=null
stdin=eof
delete=true text=true dir=true
```

The JVM prints the same lines (including `%5.2f` HALF_UP rounding to `3.14`
and `%05.1f` of `2.25` to `002.3`). `TestCorpus/IoBasics` enforces it.

## Threads, monitors and wait/notify (W2)

```
$ ./build/jc build -o threads testdata/corpus/ThreadsBasics.java
$ ./threads
shared=800 log=4
worker 0 logged 1
worker 1 logged 1
worker 2 logged 1
worker 3 logged 1
consumed=5
main=main alive=true
named=idle before=false
after=false
```

`TestThreadGCStress` runs 8 allocating threads x 3 rounds x 20000 strings with a
thread-aware collector and compares the total with HotSpot; `TestMonitors`
checks synchronized blocks, synchronized methods and `wait`/`notify` totals
over five runs.

`TestCorpus/ThreadSemantics` compares with HotSpot the daemon/priority flags,
unique ids, thread groups and enumeration, context class loader identity and
inheritance, interrupt waking `sleep`/`join`/`Object.wait` with the status
cleared, and per-thread/default uncaught exception handlers. `TestThreadUncaughtDefault`
checks the default worker report does not kill the process, and
`TestThreadInterruptBlockingIO` checks interrupt waking `ServerSocket.accept`
and socket input with `InterruptedException` (jc extends classic blocking I/O
with interruptible waits).

## JMM litmus tests: volatile and final fields (W2)

```
$ ./build/jc build -o jmm testdata/corpus/JmmLitmus.java && ./jmm
message=ok
staticMessage=ok
storeBuffering=ok
volatileLong=ok
finalFields=ok
```

`volatile` fields lower to LLVM `seq_cst` atomic 64-bit loads/stores (static
fields through `jc_static_get_ordered`/`jc_static_put_ordered`, including
per-loader copies); reflection and JNI field access use the same `__atomic`
builtins. Instance `final` fields use release stores and acquire loads, and a
constructor with final fields emits a seq_cst `fence` before returning (which
lowers to `dmb ish` on AArch64) so freeze covers initialization of objects
reachable through final fields.
Monitors and `java.util.concurrent` primitives provide the remaining
happens-before edges; non-volatile fields stay relaxed. `TestCorpus/JmmLitmus`
and `TestJMMLitmus` compare message passing, store buffering (SC forbids both
threads reading 0), volatile long tearing, and unsynchronized publication of
final fields/arrays with HotSpot over repeated runs.

## Lambdas and method references (W1)

```
$ ./build/jc build -o lambdas testdata/corpus/LambdaBasics.java
$ ./lambdas
anonymous
lambda
add=15
mul=42
captured [Hello]
length=5
trim=pad
fresh=made
maker=x!
pick=b
from method reference
max=banana
twice=42
scaled=21
nested=5
```

Covers `LambdaMetafactory` call sites (capturing and non-capturing), anonymous
classes, static (`LambdaBasics::twice`), unbound instance (`String::trim`,
`String::charAt`), bound (`System.out::println`), constructor
(`StringBuilder::new`) references and the metafactory's `int` -> `Integer`
boxing bridge (`Supplier`/`Function` returns).

## Modern javac releases

```
$ ./build/jc build -release 11 -o hello11 examples/hello/Hello.java
built hello11
$ ./hello11
hello from jc
$ ./build/jc build -release 17 -o mod /tmp/Mod.java   # text block + switch expression + record
built mod
$ ./mod
line1
line2|1|val
```

`StringConcatFactory` call sites are lowered to `StringBuilder` appends, so
`--release 9` and newer compile without the previous `invokedynamic` rejection.

## ConstantBootstraps and class-file versions

`TestConstantBootstraps` generates a class file with `CONSTANT_Dynamic` entries
using `java.lang.invoke.ConstantBootstraps` and compares native output with
HotSpot:

```
2147483647
42
GREEN
null
int
42
44
42
hi
42
```

The cases cover `getStaticFinal` (both overloads, including an intrinsic JDK
constant and a user `static final` field), `enumConstant`, `nullConstant`,
`primitiveClass`, `explicitCast` (narrowing, widening and boxing) and `invoke`
through a static method handle. `internal/classfile` tests parse major versions
45 through 69, preview minor `0xFFFF`, and reject versions outside the range or
invalid minor versions for major 56+.

## Generic bridges, signatures and MethodHandle call sites (W1)

`TestInvokeDynamicBootstrapLinkage` builds class files whose `invokedynamic`
bootstrap methods are ordinary static Java methods returning
`ConstantCallSite`, `MutableCallSite` and a varargs `Object...` collector, and
compares bootstrap arguments, lookup class, call-site name/type, target
replacement through `setTarget`, and invocation results with HotSpot.
`TestGenericBridgeAndSignatureReflection` compares generic interface/covariant
bridge dispatch, reflective bridge return types and `Method.getGenericReturnType`
/`getGenericParameterTypes`, `MethodHandles.Lookup.findVirtual` on both the
bridge and specialized descriptors, and generic `Proxy` bridge handler method
metadata with HotSpot. Proxy method metadata now resolves covariant generic
overrides the same way `Class.getMethod` does, while identical descriptors from
diamond interface hierarchies remain deduplicated.

## Collections, text and time-adjacent APIs (W4)

```
$ ./build/jc build -o ct testdata/corpus/CollectionsText.java
$ ./ct
words=[pear, fig, apple, kiwi] empty=false
natural=[apple, fig, kiwi, pear]
byLength=[fig, kiwi, pear, apple]
reversed=[apple, pear, kiwi, fig]
swapped=[pear, apple, kiwi, fig]
frequency=1
emptyList=0 singleton=[one]
unmodifiable=4
people=[bo(27), ana(34), cy(41)]
stock={apple=3, fig=7} has7=true
getOrDefault=-1,7
copySize=2 values=[3, 7]
removeKV=false,true size=1
tree={apple=5, fig=2, pear=3} first=apple last=pear apple=5
treeKeys=[apple, fig, pear] removed=3
nums=[1, 3, 5, 9] order=1359 first=1
some=true,value,value
none=false,fallback
present value
supplied=generated
toText=Optional[value]
ana  034
bo   027
cy   041
total=102 avg=34.00
matches=true digits=a#b#c first=a#b22c
contains=true lastIdx=12 join=ana,34|bo,27|cy,41
parse=true,false
```

`TestCorpus/CollectionsText` requires byte-identical output from HotSpot. The
program exercises `Collections.sort` (natural and comparator order),
`reverse`/`swap`/`frequency`, list mutation and views, `TreeMap`/`TreeSet`
ordering with `firstKey`/`first`, `Optional` including lambda callbacks,
regex-backed `String` methods and `Formatter` output.

## Records (W4, `ObjectMethods` bootstrap)

```
$ ./build/jc build -release 17 -o rec Rec.java
$ ./rec
toString=P[x=2, y=5, s=hi, d=1.5]
hash=1073385122
equals=true false false
nullComp=P[x=2, y=5, s=null, d=0.0] hash=64387
```

The `java/lang/runtime/ObjectMethods` call sites are lowered to `StringBuilder`
appends for `toString` and to the JVM's `h = h * 31 + hash(component)` fold for
`hashCode`; `equals` checks `instanceof` and compares every component
(`jc_obj_equals` for references, `Float/Double.compare` for floating point).
`TestModernRelease` compares the same values with HotSpot.

## Regex greediness

```
$ ./build/jc build -o rx Rx.java && ./rx
group=[22] 1-3
group=[3] 4-5
alt=Xb
star=--
```

Quantifiers now return greedy (longest-first) matches, matching
`java.util.regex`; the same program under HotSpot prints identical lines.

## Parser and templating pass (W4)

The `Collect` corpus program also renders a `{{name}}` template with
`StringBuilder.replace` and aggregates a `key:value;...` document into a sorted
`TreeMap` report:

```
$ ./build/jc build -o ct testdata/corpus/CollectionsText.java && ./ct
...
rendered=Hello Ada, you have 3 messages.
parsed=east=7;north=17;south=9; first=east largest=17
arrays=[3, 1, 2] list=[a, b] builder=>hi!
```

`Arrays.toString`/`asList`/`copyOf`, `Collections.min/max`, `Math.floorMod`,
`Integer.sum` and the `StringBuilder` editing family print identical output on
HotSpot (`TestCorpus/CollectionsText`).

## Deques, arrays and big numbers (W4)

```
$ ./build/jc build -o ct testdata/corpus/CollectionsText.java && ./ct
...
linked=[a, b, c] first=a poll=a now=[b, c]
deque=[] popped=321
deck=[w, x] last=x
...
$ ./build/jc build -o bn testdata/corpus/BigNumbers.java && ./bn
add=-864197532086419753208641975320
sub=1111111110111111111011111111100
mul=121932631112635269
div=123456789012345678901234567
rem=0 mod=0
...
exact=0.125
third=0.33
ceil=1
half=3 even=2 negHalf=-3
scale=2 up=10.2500 down=10.3
eq=false cmp=0
toBigInt=-42 long=7
overflow caught
non-terminating caught
```

`BigInteger` uses base-2^32 magnitude limbs with schoolbook multiplication and
Knuth division; decimal/radix formatting uses repeated small division, and bit
operations apply two's-complement semantics for mixed signs. `BigDecimal`
tracks an unscaled `BigInteger` plus a 32-bit scale; arithmetic aligns scales,
`setScale`/`divide`/`MathContext` rounding implement every `RoundingMode`, and
`sqrt` computes integer square roots with guard digits for correct rounding.
`TestCorpus/BigNumbers` and `TestCorpus/MathEdgeCases` require byte-identical
output from HotSpot, including overflow, non-terminating, square-root, and
rounding exceptions.

## Streams and PriorityQueue (W4)

```
$ ./build/jc build -o st testdata/corpus/StreamsBasics.java && ./st
lengths=[4, 3, 5, 4, 3]
long=[pear, apple, kiwi]
joined=apple,fig,kiwi,pear
count=2
any=true all=true none=true
sorted=[pear, kiwi, fig]
first=apple
set=4
counting=5
total=19
range=30
rangeClosed=10
boxed=[1, 2, 3]
intArr=[3, 1, 2]
filtered=20
pfakf
pq=5 peek=1 has3=true
polled=11359
byLen=fig size=3
dispatch=2,2,true
head=2 rest=1
toArray=[7, 8, 9] iter=true
```

Stream pipelines are lazy and pull elements through a chain of stage nodes,
so infinite `iterate`/`generate` sources work with `limit`, `takeWhile` and
`dropWhile`. Primitive streams use narrow element carriers and box only at
`boxed`/collection boundaries; SAM calls dispatch through the interface
tables. `PriorityQueue` is a binary heap over list-compatible storage;
`Collection`/`Set`/`Queue` call sites dispatch on the runtime class, so
`Queue<Integer> q = new PriorityQueue<>()` gets heap order while
`Queue<Integer> q = new LinkedList<>()` stays FIFO. `TestCorpus/StreamsBasics`
requires byte-identical output from HotSpot.

## Dates and number formatting (W4)

```
$ ./build/jc build -o dt testdata/corpus/DateText.java && ./dt
epochs=0,1700000000123
order=true,true,-1,true
iso=2023-11-14 22:13:20.123
zero=1970-01-01 00:00:00.000
zone=UTC
parsed=1615766400000 back=15/03/2021
basic=Thu Jan 1 01:01:01 AM
local=1970-01-01T10:00:00
money=1,234,567.89,-0.50,42.00
padded=007.123,12.3%
nf=1,234,567.891,25%
num=1234.5
fmt=2023-11-15 09:13:20 2023 123
fmt2=01/01/70 10:00 Sun
```

`SimpleDateFormat` converts epoch millis through the tzdb helpers, formats the
full pattern-letter surface and parses dates, localized names, numeric offsets
and time zones via `ParsePosition`/`ParseException`. `DecimalFormat` supports
positive/negative subpatterns, grouping, percent/per-mille, currency,
scientific notation, custom symbols, localized patterns, all rounding modes and
preserves `FieldPosition`/`AttributedCharacterIterator` attributes.
`ChoiceFormat`, `MessageFormat`, `AttributedString` and `AttributedCharacterIterator`
round out the `java.text` surface. `TestCorpus/DateText` and
`TestCorpus/FormattingText` require byte-identical output from HotSpot with
`Locale.US`, including the default-timezone lines.

## java.time core (W4)

```
$ ./build/jc build -o tm testdata/corpus/JavaTime.java && ./tm
d=2021-03-15 y=2021 m=3 day=15
doy=74 dow=MONDAY/1 month=MARCH/3 len=31 leap=false
plus=2021-04-04 2022-02-15 2023-03-15 minus=2021-01-29 2020-11-15
with=2024-03-15 2021-03-01 epoch=18701 ofEpoch=1970-01-01
parse=1999-12-31 cmp=1 before=false eq=true
enum=true true
t=13:45:30.123456789 h=13 mi=45 s=30 n=123456789
tplus=01:30 11:30 nano=01:00 parse=08:05:04
...
dt=2021-03-15T13:45:30 date=2021-03-15 time=13:45:30
dtplus=2021-03-17T01:45:30 minus=2021-03-14T23:45:30 parse=2020-01-02T03:04:05
i=2023-11-14T22:13:20.123Z s=1700000000 n=123000000 ms=1700000000123
dur=PT1H30M15S s=5415 ms=5415000 zero=true neg=true
fmt=2021-03-15 13:45 2021-03-15 13:45:30.123456789 2021-03-15T13:45:30 2023-11-14T22:13:20.123Z
fmt2=15/03/2021 Mon 01:45 PM
```

Dates are epoch-day counted with the civil-from-days algorithm; times are
nano-of-day. `Month`/`DayOfWeek` are cached singleton objects so `==`
comparisons against the constants behave like enums. `Instant` prints the
fraction in groups of three digits (or none), `Duration` trims trailing zeros.
`TestCorpus/JavaTime` requires byte-identical output from HotSpot.

## Reflection subset (W5)

```
$ ./build/jc build -o refl testdata/corpus/ReflectionBasics.java && ./refl
name=ReflectionBasics$Target simple=Target
ctor=Target
invoke=22
modifiers=true,false name=hidden
static=D:x
field=value get=5 int=5
afterSet=42
afterSetInt=9
label=init static=true
label2=changed
bump=1
declaredMethods=4
declaredFields=2
```

The compiler emits a per-class table of `{name, descriptor, function pointer,
access flags, argument count}` and `{name, descriptor, static address/offset,
access}`, plus a guarded class-initialiser pointer. `Method.invoke` converts
boxed `Object[]` arguments to the runtime ABI, calls the compiled function
through an 8-slot integer thunk (up to 8 arguments) and boxes the result.
Using reflection switches the reachability analysis to "all compiled methods
are roots"; bodies only reachable that way that need unsupported JDK APIs are
emitted as stubs that throw `UnsupportedOperationException` instead of failing
the build. `TestCorpus/ReflectionBasics` compares with HotSpot; org.json and
JBox2D still build and pass with reflection enabled.

## Resources and ServiceLoader (W5)

```
$ ./build/jc build -cp /tmp/proof2 -o res testdata/corpus/Resources.java && (cd /tmp && ./res)
name=demo count=42 missing=default
escaped=line1line2
unicode=café
empty=[]
size=5 names=5 isEmpty=false
loader=true
runtime=yes size=6
```

```
$ ./build/jc build -cp /tmp/proof3 -o svc testdata/corpus/Services.java && (cd /tmp && ./svc)
plugins=2 names=alpha,beta
withLoader=2
```

Non-class classpath files are embedded as `%jc_resource { name, data, length }`
and registered at startup. `Class.getResourceAsStream` resolves package-relative
names; `ClassLoader` streams read the same table through memory-backed
`InputStream`s (`jc_input_stream_bytes`). `Properties.load` parses comments,
`=`/`:`/whitespace separators, backslash continuations, `\uXXXX` escapes and
ISO-8859-1 bytes. `ServiceLoader.load` reads `META-INF/services/<binary name>`,
resolves providers from the compiled class table and instantiates them through
the reflection registry (so using `ServiceLoader` also enables the reflection
reachability expansion). `TestCorpus/Resources` and `TestCorpus/Services`
require identical output from HotSpot.

## ClassLoader hierarchy and URL/jar loaders (W5)

```
$ ./build/jc build -cp helper -main Main -o cl main && ./cl helper helper.jar
sys=true sysParent=true sysParentRoot=true
dfltParent=true nullParent=true explicitParent=true
loaded=Helper same=true now=true cl=true
missing=ClassNotFoundException
load=Helper overrideLoad=Helper
wrong=NoClassDefFoundError bad=ClassFormatError defined=Helper cl=true dup=LinkageError
findRes=true data=data-here overrideRes=direct:x
dirClass=Helper urls=1 cl=true dirRes=true data=data-here
jarClass=Helper urls=1 cl=true jarRes=true data=jar-data jarAll=1
```

Custom `ClassLoader` subclasses delegate to their parent and dispatch overridden
`loadClass`, `findClass` and resource methods back into compiled Java code.
`defineClass` validates the class-file structure, requested name and compiled
bytes, then tracks defined names per loader for duplicate `LinkageError`
detection. `URLClassLoader` searches directory and jar URLs for class bytes and
resources; jar resources are read with the existing zip reader. Resources
embedded from the build classpath carry their `file:`/`jar:file:` origin URL so
`Class.getResource` and `ClassLoader.getResource` return a URL whose stream
opens while returning the embedded bytes for `getResourceAsStream`.
`TestClassLoaderHierarchy` compares every printed line with HotSpot.

## Class loading semantics (W5)

```
$ ./build/jc build -cp helper -main Main -o sem main && ./sem helper helper.jar
same=false names=Helper/Helper loaders=true/true
supers=false baseName=Base
bumps=2,4,2
statics=4,2/8,7
staticMethods=14,12/14,12
cast=ClassCastException
reg=true
parallel=true,true sameLoader=true
pkg=package p name=p sealed=true same=true neq=false
dup=IllegalArgumentException
sealed=p.A:A:p:true
viol=SecurityException
hi=signed signers=1
cert=true subj=CN=Test Signer,O=JC,C=US
loc=file:/tmp/.../plain.jar certs=1
tampered=SecurityException
boot=true
strmod=java.base
unnamed=true name=null
cun=true
find=true all=1
mod=m named=true layer=true pkg=true desc=m
class=p.M sameLayer=true hi=hi
```

Runtime class copies are represented by distinct `jc_class` clones keyed by
defining loader; static fields are stored per copy and the compiler lowers
static accesses to loader-aware helpers, with a thread-local active loader
saved/restored around compiled methods, class initialisers and reflective
calls. Parallel-capable loaders use per-(loader, class-name) gates, while
non-parallel loaders serialize by loader. Package metadata and sealing are
checked when a class is defined (including jar manifest `Sealed` entries).
Signed jars verify manifest/SF digests with SHA-1/256/384/512, parse PKCS#7
signer info, verify RSA/ECDSA signatures over the `.SF` signed attributes and
attach X.509 signer certificates plus `CodeSource`/`ProtectionDomain` metadata.
Symbolic call/field sites check loader constraints before use, raising
`LinkageError` when signature types resolve to different class copies.
Module finders parse `module-info.class` from directories and jars and create
named modules, configurations and layers backed by URL loaders.
`TestClassLoaderPerLoaderIdentityAndParallel`, `TestPackageSealing`,
`TestSignedJarClassLoading`, `TestClassLoaderConstraints` and
`TestModuleLayerLoading` compare output with HotSpot.

## Per-loader metadata lifetime and class unloading (W2)

Per-loader metadata (`jc_class_meta` plus `jc_loader_state`) is owned by the
loader/class cycle rather than a global root: loader state is attached to the
loader object and classes point back to their defining loader.  A GC finalizer
on the loader state releases the loader's class clones, per-loader static
slots, reflection member references, package/module auxiliaries and signer
metadata when no external reference keeps the loader or any of its classes
alive, and updates `ClassLoadingMXBean` loaded/unloaded counts.  Static fields
and reflection metadata are recreated freshly when a class is loaded again by
a new loader.  `TestClassLoaderUnloadingMetadataLifetime` drops a custom
loader in a worker thread, checks WeakReferences to the loader, Class,
Package, Method and Field clear after `System.gc`, verifies unloaded count
increases, and reloads the class with fresh statics and working reflection.

## Method area and per-loader metadata (#162)

Each loader's `jc_loader_state` owns a method area that accounts for class
metadata, copied vtables and interface tables, per-loader constant-pool
descriptors emitted alongside each compiled class, and its reflection lookup
cache. Reflection caches store resolved metadata-table pointers in the class's
per-loader metadata; reflected `Method`/`Field` objects are still created
fresh with object-local accessibility state. Collecting the defining loader
releases the entire method area, updates the class-loading counters and drops
the Metaspace `MemoryPoolMXBean` usage. `TestClassLoaderMethodAreaMetadata`
loads a class through a custom loader, exercises its vtables/itables and
repeated reflection lookups, drops the loader, verifies WeakReferences clear,
checks unloaded counts and Metaspace usage decrease, and reloads the class with
fresh statics and metadata.

## JPMS modules and layers (W1)

`classfile.Parse` decodes the Module attribute (name, flags, version, requires,
exports, opens, uses and provides), ModulePackages and ModuleMainClass.
`--module-path` entries are scanned as modular jars, exploded modules,
directories of modules or automatic modules (manifest Automatic-Module-Name or
filename-derived); inputs with `module-info.class` and `module-info.java`
sources are detected automatically, and `-m` selects the main module/class.
Resolution follows `requires` (including `requires transitive` readability and
optional `requires static`), uses `--add-modules` roots, and keeps unresolved
module-path metadata available to `ModuleFinder` for custom layers.

The resolved descriptors and class-to-module bindings are emitted as compact
metadata. `ModuleLayer.boot()` contains the resolved modules (plus `java.base`
and JDK modules used by the program), `ModuleLayer.empty()` is empty, and
`Configuration.resolve`/`defineModulesWithOneLoader` build custom layers over
the compiled metadata. `Module`, `ModuleDescriptor` members, layers,
configurations, resolved modules, references and finders are implemented in
`runtime/jc_module.c`. `ServiceLoader` merges classpath `META-INF/services`
providers with module `provides` declarations, enforces the calling module's
`uses` declarations (throwing `ServiceConfigurationError` when missing), and
provides layer-aware `load`, `findFirst` and `reload`. Qualified descriptor
`Exports`/`Opens` render targets as bracketed sets. `TestModuleSystem`,
`TestModuleSourceAndAutomaticModule`, `TestModuleCustomLayer`,
`TestModuleServiceLoaderCallerUses` and `TestModuleDescriptorQualifiedTargets`
compare module resolution, descriptors, layer behavior and service discovery
against HotSpot.

## java.util.concurrent subset (W2 follow-up)

```
$ ./build/jc build -o conc testdata/corpus/ConcurrentBasics.java && ./conc
sum=55 done=true
hits=3 latch=0
single=hello
shutdown=true
```

A fixed thread pool runs `Callable`s through the interface table, stores the
result in the `Future` and wakes `get()` waiters. `execute` runs `Runnable`s on
the pool; `CountDownLatch` counts down and wakes `await()` waiters. Pools are
created with `GC_pthread_create` so worker stacks are scanned by the
collector, and `shutdown` drains the queue before workers exit.
`TestCorpus/ConcurrentBasics` compares with HotSpot.

## TCP sockets (W6)

```
$ ./build/jc build -o net testdata/corpus/NetworkBasics.java && ./net
reply=echo:ping
next=second
closed=true
```

`ServerSocket(0)` binds an ephemeral port, `accept()` returns a `Socket` whose
`getInputStream`/`getOutputStream` build `java.io` streams over duplicated file
descriptors (so readers buffer independently from writers). The Windows build
links `-lws2_32` and calls `WSAStartup` from `jc_init`; POSIX targets use the
plain socket API. `setSoTimeout` maps to `SO_RCVTIMEO`. `TestCorpus/NetworkBasics`
compares against HotSpot and passes for windows-gnu, linux-musl and linux-gnu
cross builds (compile-only for the non-host targets).

## NIO selectors, nonblocking channels and memory mapping (W6)

```
$ ./build/jc build -o niosel testdata/corpus/NioSelectors.java && ./niosel
server=false,16
register=true,16,true,true,true,true
idle=true,0
connect=true,true,false,true
accept=true,false,client
nonblockingRead=0
serverRead=5,hello,client
clientRead=10,echo:hello
selectedEmpty=true,connected=true
attach=connect,swapped,4
cancelled=true,true
cancelledThrows=true
keysAfterCancel=1
closed=true,true
closedSelect=true
reject=true,true
wakeup=0
timeout=0,true
map=aZcdYf,6,false,true,aZ,6,true
fcClosed=true
missing=true
```

`Selector.open()` drives a poll/select loop over registered nonblocking
`SocketChannel`/`ServerSocketChannel` descriptors, mapping `OP_ACCEPT`/`OP_READ`/
`OP_WRITE`/`OP_CONNECT` readiness into `SelectionKey` ready ops and maintaining
live key/selected-key sets with cancellation, wakeup and attachments.
`configureBlocking(false)` sets `O_NONBLOCK` (or `FIONBIO` on Windows); connect
starts asynchronously and completes through `finishConnect`, nonblocking reads
and writes return 0 on would-block, and nonblocking `accept` returns null when
no connection is pending. `FileChannel.open` parses `OpenOption`s (including
the `Set` overload) and feeds the shared `FileChannel` implementation used by
`map`/`MappedByteBuffer`, positional I/O and locks. `TestCorpus/NioSelectors`
compares byte-for-byte with HotSpot; `TestCorpus/FilesystemSemantics` covers the
polling `WatchService`, and `TestCorpus/RandomAccessFileChannel` covers
`FileChannel` mapping and locks.

## Socket options, IPv6, multicast and Unix domain sockets (W6)

```
$ ./build/jc build -release 16 -o opts testdata/corpus/SocketOptionsIpv6.java && ./opts
v4=127.0.0.1 true true true
v6=0:0:0:0:0:0:0:1 true 16 true false false
...
opt=true,-1,false,true
ss=true,false,true,1200,0.0.0.0
v6tcp=true true 0:0:0:0:0:0:0:1 true true
u6=v6-dgram,0:0:0:0:0:0:0:1,16
ni=true,true,true,true,true,true
all=true
```

`InetAddress` stores the raw byte address and allocates `Inet4Address` or
`Inet6Address`, with Java-formatted IPv6 text. `Socket`, `ServerSocket` and
datagram sockets cache options before bind/connect and apply them with
`setsockopt`; `StandardSocketOptions` values map to the same getter/setter
surface on sockets and channels. `MulticastSocket` uses
`IP_ADD_MEMBERSHIP`/`IPV6_JOIN_GROUP` and multicast TTL/loopback/interface
options. `NetworkInterface` walks `getifaddrs`; `UnixDomainSocketAddress` and
`StandardProtocolFamily.UNIX` drive `AF_UNIX` `SocketChannel` and
`ServerSocketChannel` ByteBuffer I/O. `TestCorpus/SocketOptionsIpv6`,
`TestCorpus/MulticastBasics` and `TestCorpus/UnixDomainSockets` compare
against HotSpot.

## Concurrency breadth (W2 follow-up)

```
$ ./build/jc build -o cb testdata/corpus/ConcurrentBreadth.java && ./cb
ai=5,6,16,true,99,99,1
al=10000000005,10000000005
ab=false,true,true
ar=a,true,b
held=true try=true
released=false
tl=7
tl2=9
tl3=7
unit=2000,60000,5
chm=2,1,true,1,1
future=42
atomicHits=4
```

Atomics use `__atomic` builtins on the 8-byte object slot. `ReentrantLock` is
implemented on the monitor table (`lock`/`unlock`/`tryLock`). `ThreadLocal`
allocates a `pthread_key_t` per instance. `TimeUnit` constants are pushed by
`emitGetstatic` (`tu_0..tu_6`) and the timed `Future.get`/`CountDownLatch.await`
variants convert through `jc_timeunit_toMillis`. `ConcurrentHashMap` is the
native map guarded by one global mutex for its own methods.
`TestCorpus/ConcurrentBreadth` compares with HotSpot; the latch waits for all
four workers so the counter is deterministic.

## Dynamic proxies (W5)

```
$ ./build/jc build -o prox testdata/corpus/ProxyBasics.java && ./prox
call=greet
greet=hello world
call=answer
answer=42
call=add
add=42
proxy=true
handler=true
plain=y:x7
```

The compiler emits one `jc/Proxy` implementation template with bodies for all
interface methods plus `Object.equals`/`hashCode`/`toString`. Runtime
`Proxy.getProxyClass(loader, interfaces)` creates a cached final class per
loader and exact ordered interface list (extending `java.lang.reflect.Proxy`,
implementing exactly those interfaces and their superinterfaces), sharing the
template bodies and per-interface method tables. Each method builds a boxed
`Object[]` (or passes `null` for zero parameters), obtains a `Method` selected
by proxy-interface order and `fromClass.getMethod(name, params)` resolution from
the emitted declaration tables (so annotations from the winning interface method
are forwarded and covariant methods report the most specific declaration), calls
`InvocationHandler.invoke` through the interface table, casts/unboxes the result
and checks primitive wrapper types. Checked throwables not allowed by the proxy
method's throws clause are wrapped in `reflect.UndeclaredThrowableException`,
while declared exceptions, `RuntimeException` and `Error` pass through. `InvocationHandler.invokeDefault` resolves
and calls the default interface body on the proxy receiver; default interface
bodies are retained as reachability roots when proxies are used.
`Proxy.getInvocationHandler`/`isProxyClass` validate proxy-class identity, and
reflection over a proxy class exposes its selected public final methods and
`(InvocationHandler)` constructor.

```
$ ./build/jc build -release 17 -o proxc testdata/corpus/ProxyCompleteness.java && ./proxc
cache=true,true order=[interface ProxyCompleteness$Extra, interface ProxyCompleteness$Derived, interface ProxyCompleteness$Marker]
meta=true,false super=true final=true ifaces=[interface ProxyCompleteness$Derived, interface ProxyCompleteness$Extra, interface ProxyCompleteness$Marker]
...
dup=alpha:|alpha:|common:|common:
defaults=Derived.d:Base.d|42
...
object=77,true,proxy-string,proxy-string
```

`TestCorpus/ProxyBasics` and `TestCorpus/ProxyCompleteness` compare with
HotSpot; `TestProxyPerLoaderClasses` verifies per-loader class identity and
caching for interfaces defined by custom class loaders.

## Runtime annotations (W5)

```
$ ./build/jc build -o ann testdata/corpus/AnnotationBasics.java && ./ann
class=class-level level=1 present=true
classAnnos=1
type=Tag
run=run level=5 present=true
plain=plain default=1
unmarked=true present=false
field=field level=9 present=true
```

The compiler parses `RuntimeVisibleAnnotations`, `RuntimeInvisibleAnnotations`
and both type-annotation attributes on classes, fields and methods, tracks the
annotation type's `@Retention` (defaulting to CLASS) and `@Repeatable`
container in metadata, and generates one synthetic implementation per annotation
type with a field per element, field-returning accessors and `annotationType()`.
A factory per occurrence fills the instance with declared values or the
`AnnotationDefault` fallback, including primitives, strings, classes, enum
constants, arrays and nested annotations. The runtime table records declaration
and type-use entries with retention, target/type-path keys, and filters
reflection to RUNTIME entries; `getAnnotationsByType` expands repeatable
containers. Generic signatures are lowered into a type-node graph backing
`AnnotatedType`, `AnnotatedArrayType`, `AnnotatedParameterizedType`,
`AnnotatedTypeVariable` and `AnnotatedWildcardType` reflection on classes,
fields, method/constructor parameters, return types, receivers, throws clauses
and supertypes. `TestCorpus/AnnotationBasics` and
`TestCorpus/AnnotationAdvanced` compare with HotSpot.

## HTTP client and InetAddress (W6)

```
$ ./build/jc build -o http testdata/corpus/HttpBasics.java && ./http
url=http://127.0.0.1/hello?x=1 port=true default=80
code=200 msg=OK
type=application/json len=34
body={"path":"GET /hello?x=1 HTTP/1.1"}
direct={"path":"GET /direct HTTP/1.1"}
inet=127.0.0.1 loop=true
```

`URL` parses protocol/host/port/file and `HttpURLConnection` sends
`GET <file> HTTP/1.1` through `jc_net_connect`, parses the status line and
headers (stored lower-cased in a native map) and reads the body by
Content-Length, chunked transfer-coding or to EOF. Bodies become memory-backed
`InputStream`s; `setReadTimeout` maps to `SO_RCVTIMEO`. HTTPS throws
`UnsupportedOperationException` (no TLS yet). The corpus starts its own
`ServerSocket` HTTP responder, so the test is self-contained and deterministic.

## java.nio files, charsets, ByteBuffer and Base64 (W3/W4)

```
$ ./build/jc build -o nio testdata/corpus/NioBasics.java && ./nio
exists=true size=13 name=data.txt parent=nio-work
bytes=13 text=héllo|world|
latin=héllo
lines=2:héllo,world
bb=42,1234567890123,7,300 rem=0
le=true
wrap=abc
b64=aGVsbG8gd29ybGQ= back=hello world
url=-wEC
deleted=true
```

`Files` maps onto POSIX stdio/stat; `Path` is a thin wrapper over the path
string. `ByteBuffer` keeps `{byte[], position, limit, capacity, byte order}` and
reads/writes primitives big- or little-endian with bounds checks. The Java 8
descriptors that return `Buffer` from `flip`/`clear`/`rewind`/`position`/
`limit` are registered too. `TestCorpus/NioBasics` compares with HotSpot.

## Standard charsets, encoders/decoders and providers (W3)

```
$ ./build/jc build -o charset testdata/corpus/CharsetBasics.java && ./charset
UTF-8=41c3a9e282ace4b8ad:Aé€中:false:true
UTF-16=feff004100e920ac4e2d:Aé€中:false:true
GBK=41a8a6a2e3d6d0:Aé€中:true:true
...
actions=REPORT,REPORT,max=1.0,repl=3f
default=UnmappableCharacterException
lines=1:A?€?
available=true:true:true:true:true:true
```

`Charset.forName` resolves the supported catalogue from JDK-generated mapping
tables: UTF-8, UTF-16/BE/LE, US-ASCII, ISO-8859-1..9/13/15/16,
windows-1250..1258, GBK, Big5 and Shift_JIS, with their JDK aliases. String,
`Files.*(Charset)` and reader/writer charset constructors share the conversion
engine; `CharsetEncoder`/`CharsetDecoder` implement REPORT/REPLACE/IGNORE,
replacement values and convenience encode/decode through `CharBuffer`/
`ByteBuffer`/`CoderResult`. `CharsetProvider` implementations registered in
`META-INF/services/java.nio.charset.spi.CharsetProvider` are discovered for
`forName`, `isSupported`, `availableCharsets` and `ServiceLoader`; custom
`Charset` subclasses can supply `encodeLoop`/`decodeLoop`.
`TestCorpus/CharsetBasics` and `TestCorpus/CharsetProviderTest` compare with
HotSpot.

## CompletableFuture, read/write locks, ConcurrentLinkedQueue (W2 follow-up)

```
$ ./build/jc build -o cf testdata/corpus/ConcurrentFutures.java && ./cf
apply=42 done=true
accept=60 seen=60
completed=ready true
read=42 tryWrite=false
clq=2 peek=a poll=a size=1 has=true
empty=true
```

`supplyAsync`/`runAsync` start a detached `GC_pthread_create` thread; each
`thenApply`/`thenAccept`/`thenRun` also runs on its own thread that waits on the
source future and completes the target. `ReentrantReadWriteLock` uses a
`pthread_rwlock_t`; `Lock.lock/unlock/tryLock` dispatch on the receiver class
(read lock / write lock / monitor-backed `ReentrantLock`).
`ConcurrentLinkedQueue` reuses the native list storage behind one global mutex.
`TestCorpus/ConcurrentFutures` compares with HotSpot.


## CompletableFuture stages, combinators and executors (W2 follow-up)

```
$ ./build/jc build -o cfs testdata/corpus/CompletableFutureStages.java && ./cfs
allOf=null done=true
allEmpty=true
allFail=IllegalStateException:allboom
anyOf=first
anyFail=IllegalArgumentException:anyboom
applyEither=42
applyEither2=9
acceptEither=left
runEither=1
combine=42
acceptBoth=6+7
runBoth=1
compose=8
stage=null
stageValue=staged
supplyExec=10 exec=1
thenExec=6 exec=2
nullExec=NPE
pooled=14
delayed=later waited=true
delayedBase=7
completeTimeout=fallback
completeEarly=done
orTimeout=TimeoutException
cancel=true isCancelled=true isDone=true exc=true
cancelAgain=true
completeAfterCancel=false
cancelJoin=CancellationException
cancelEx=true,true
getNow=absent
getNow2=present
completeAsync=77 exec=1
copy=3
done
```

`allOf` completes after every source (propagating the first failure) and
`anyOf` completes with the first terminal source. `thenCombine`/
`thenAcceptBoth`/`runAfterBoth` wait for both sources; `applyToEither`/
`acceptEither`/`runAfterEither` race both and run the callback once.
`completeOnTimeout`/`orTimeout` arm one-shot timers; `cancel` completes with a
`CancellationException`; dependent stages propagate failures and cancelled
sources as `CompletionException`. Async overloads and `supplyAsync`/`runAsync`
dispatch through `jc/CfTask` onto supplied executors (including custom
`Executor` implementations and `delayedExecutor`), while the default path runs
on a detached pthread. Completion stages are exposed through both
`CompletableFuture` and `CompletionStage` intrinsics. `TestCorpus/
CompletableFutureStages` compares with HotSpot.

## Binary streams (W3)

```
$ ./build/jc build -o data testdata/corpus/DataStreams.java && ./data
size=34=34 dsSize=34
int=123456 long=-9876543210 bool=true short=300 char=Z double=2.5 utf=héllo byte=7
avail=0
sliceLong=-9876543210 rest=0
file=99,file
deleted=true
text=abc len=3
```

`ByteArrayOutputStream` grows a byte buffer; `ByteArrayInputStream` wraps a copy
in a memory-backed `InputStream`. `DataOutputStream`/`DataInputStream` encode
big-endian primitives, modified UTF-8 (`writeUTF`/`readUTF` with a two-byte
length), and throw `EOFException` from `readFully` on short reads. They accept
either a `ByteArrayOutputStream` or any `InputStream`/`OutputStream`
(`jc_stream_read_bytes`/`jc_stream_write_bytes`). `TestCorpus/DataStreams`
compares with HotSpot.

## Random and Scanner (W4)

```
$ ./build/jc build -o rand testdata/corpus/RandomBasics.java && ./rand
a=-1170105035,72,135,-7617977304233492412,true,0.2313105639449597,0.4965694
b=-1155484576,4,-3915185876293865659,0.2640223761066592
buckets=95 114 100 96 112 96 97 96 96 98
```

```
$ ./build/jc build -o scan testdata/corpus/ScannerBasics.java && ./scan
has=true
ints=10,20,30
line=
nextLine2=alpha beta
rest=3.5,true,false
csv=a|b|c has=false
file=42,,hello world,2.75,false,false
deleted=true
words=one-two-three-
```

`java.util.Random` reproduces the JDK's 48-bit LCG exactly (including the
rejection-sampling path of `nextInt(bound)`), so seeded sequences are
bit-identical. `Scanner` slurps its source into a string and scans tokens with
whitespace or a literal delimiter; typed accessors use the existing parse
intrinsics, and `useDelimiter` returns the receiver.

## Devirtualization (W10 start)

Closed-world call binding: `invokevirtual` binds directly when the resolved
method is final, the static class is final, or no compiled class extends the
static class; `invokeinterface` binds directly when exactly one implementation
exists in the world. Lambda call-site interfaces and the generated proxy
interfaces are excluded (they can add implementations after load).

JBox2D bench (801 bodies, 900 steps, same checksum 4617.079106178251, Apple M2):

```
before devirtualization: real 13.62, 13.75, 14.47, 14.86
after  devirtualization: real 13.19, 13.21, 13.18, 13.27
```

Single-digit percent, as expected for a benchmark dominated by bounds-checked
array helpers and allocation rather than dispatch. `make verify` stays green and
the corpus output is unchanged.

## Target matrix (W9)

```
$ ./build/jc targets
arm64-apple-macosx11.0.0    zig:aarch64-macos      gc:true
x86_64-apple-macosx10.15.0  zig:x86_64-macos       gc:true
x86_64-unknown-linux-gnu    zig:x86_64-linux-gnu
aarch64-unknown-linux-gnu   zig:aarch64-linux-gnu
x86_64-pc-windows-gnu       zig:x86_64-windows-gnu
aarch64-pc-windows-gnu      zig:aarch64-windows-gnu
x86_64-unknown-linux-musl   zig:x86_64-linux-musl
aarch64-unknown-linux-musl  zig:aarch64-linux-musl
x86_64-unknown-freebsd      zig:x86_64-freebsd
riscv64-unknown-linux-gnu   zig:riscv64-linux-gnu
powerpc64le-unknown-linux-gnu zig:powerpc64le-linux-gnu
```

`examples/hello` cross-builds for every non-host triple (ELF/PE headers
verified with `file`). RISC-V needs `-mattr=+m,+a,+f,+d,+c` and
`-target-abi=lp64d`, otherwise llc emits the soft-float ABI and the link fails
against zig's lp64d sysroot; the driver now passes those per target.

The corpus gate now runs per target:

```
$ JC_TARGET=aarch64-pc-windows-gnu JC_CORPUS_ARTIFACT_DIR=corpus-artifacts \
    go test ./internal/e2e -run '^TestCorpus$' -count=1 -v
ok  github.com/h4kbas/jc/internal/e2e  37.7s
$ JC_TARGET=x86_64-unknown-linux-musl \
    go test ./internal/e2e -run '^TestCorpus$' -count=1
ok  github.com/h4kbas/jc/internal/e2e  37.8s
```

`TestCorpus` builds all 55 corpus programs for `JC_TARGET`, validates ELF/PE/
Mach-O machine headers, and executes/diffs them when the target runs on this
host (x86_64 gnu and static musl on Linux). `JC_TARGET_RUNNER` runs a foreign
binary through an emulator. `.github/workflows/ci.yml` runs the matrix for all
11 triples and uploads `build/lib/<triple>/libjc.a` and the 55 corpus binaries
per target. Running the corpus on the no-GC musl runtime exposed three
cross-target bugs fixed here: generated IR now uses the Windows
`__intrinsic_setjmpex` ABI (with the entry SP on AArch64), runtime-backed
interface classes keep their allocation size (`java/util/Iterator`), and the
synthetic `jc/Proxy` layout now includes its handler field.

## Mobile targets, static linking and reproducible cross builds (W9)

`jc targets` adds Android (`aarch64-linux-android`, `x86_64-linux-android`) and
iOS (`arm64-apple-ios15.0.0`, arm64/x86_64 simulator) alongside the 11 desktop
triples. Android/iOS entries advertise their sysroot variable and restrictions;
both require an SDK sysroot via `-sysroot`, `JC_SYSROOT_<TRIPLE>`, their
`JC_ANDROID_SYSROOT`/`JC_IOS_SYSROOT` variable or an NDK/iOS SDK root. The
sysroot is passed to runtime compilation and linking and included in the
runtime archive cache stamp, so switching sysroots rebuilds the archive.

`-static` links a fully static executable and switches the host runtime to the
no-GC allocator/archive variant (`libjc-static.a`); macOS and iOS reject static
executables. Cross builds are reproducible: archives use deterministic `ar`
metadata (`rcsD`) and Apple links (host or cross) use a stable temporary output
leaf before renaming, avoiding filename-dependent ad-hoc code signatures.

Android restriction metadata (`process-sandbox`,
`load-library-packaged-only`, `proc-info-limited`) documents app sandbox
limits while iOS restrictions (`no-process-spawn`, `no-dynamic-loading`,
`no-proc-filesystem`) are enforced at compile time: `jc check` and `jc build`
reject reachable `ProcessBuilder`/`ProcessHandle`/`Runtime.exec` and
`System.load`/`Runtime.load` references, and the iOS runtime guards process
creation and non-null `dlopen` calls if reached indirectly.

`TestMobileTargetsAndRestrictions` validates target metadata and iOS
restriction reporting without requiring mobile SDKs. `TestDeterministicCrossBuild`
builds a static `x86_64-unknown-linux-musl` program from different source/output
paths and filenames and requires byte-identical binaries.

## Platform ABI, unwind, TLS and safepoints (W9)

The runtime now has a portable C ABI layer (`runtime/jc_abi.c`) separate from
the uniform i64 Java calling convention. `jc_abi_classify` implements register
assignment, aggregate classification, return-value placement, varargs default
promotions and 16-byte stack layout for System V x86_64, Windows x64, AAPCS64,
Apple ARM64, Windows ARM64, RISC-V LP64D and PowerPC64 ELFv2. The assembly
call bridge handles scalar float/double returns, register and memory-returned
structs (including mixed integer/SSE and HFA aggregates), struct arguments,
varargs and stack arguments on x86_64 (System V and Windows SEH), ARM64
(AAPCS64/Apple) and RISC-V LP64D. All 11 targets compile the classification path; the host
call bridge is exercised directly by `TestPlatformABI`.

Generated functions carry `uwtable alignstack(16)`, runtime sources are built
with `-funwind-tables` (and asynchronous unwind tables on ELF/Mach-O), Windows
x64 uses SEH `.pdata` records, and the runtime uses `<platform>_thread`/
`__declspec(thread)` TLS (initial-exec on ELF) for frames, pending exceptions,
thread identity and TLABs. Generated methods poll `jc_safepoint_poll` at entry
and loop backedges; `jc_safepoint_begin/end` stops registered threads with a
collision-free POSIX signal (falling back to cooperative polling on Windows).
`System.gc()` relies on Boehm GC's own stop-the-world pass rather than an
asynchronous signal safepoint, since a thread parked inside the collector
lock would deadlock collection. `SIGPIPE` is ignored after runtime init so
closed-socket writes surface as Java IO errors.

```
$ go test ./internal/e2e -run '^(TestPlatformABI|TestSafepointGC)$' -count=1 -v
=== RUN   TestPlatformABI
--- PASS: TestPlatformABI
=== RUN   TestSafepointGC
--- PASS: TestSafepointGC
PASS
```

`TestPlatformABI` compiles a C harness against `jc_abi.c` and
`jc_safepoint.c`, calls real C functions with float/struct returns, varargs,
stack arguments and HFA aggregates, checks all per-platform classification
rules, and verifies that a native worker loop that never polls is suspended by
the safepoint signal. `TestSafepointGC` keeps four Java workers running while
main calls `System.gc()` sixteen times and compares stdout with HotSpot.

## Windows platform specifics (W9)

Windows-only behavior is implemented behind `_WIN32` and built for both
`x86_64-pc-windows-gnu` and `aarch64-pc-windows-gnu`:

- UTF-8 <-> UTF-16 conversion helpers (`jc_utf8_to_utf16`,
  `jc_utf16_to_utf8`) back wide `_wfopen` paths, wide DLL loading and recovery
  of UTF-16 command-line arguments via `CommandLineToArgvW`.
- Console startup selects UTF-8 code pages and enables virtual-terminal
  processing; `jc_console_write` emits through `WriteConsoleW` when attached to
  a console and falls back to raw UTF-8 on pipes.
- `java.io.File` normalizes `/` to `\` on Windows, preserves drive/UNC roots,
  and implements hidden flags, canonical paths and `setLastModified` through
  Win32 APIs. System properties expose `\r\n`, `\\` and `;` separators, and
  `println`/`newLine` use the platform line separator (text input already
  accepts CR, LF and CRLF).
- Dynamic loading uses UTF-16 `LoadLibraryExW` with
  `LOAD_LIBRARY_SEARCH_DEFAULT_DIRS`/`AddDllDirectory`, `JC_LIBRARY_PATH` and
  `PATH` search; `System.loadLibrary` feeds `java.library.path`/`PATH` entries
  into the same search list.
- Winsock sockets are kept at full `SOCKET` width across net/TLS/HTTP APIs,
  initialized once with a checked, serialized `WSAStartup(2,2)`, duplicate
  handles with `WSADuplicateSocket`, wrap socket streams with recv/send
  callbacks instead of CRT `fdopen`, and map `WSAEWOULDBLOCK`/`WSAETIMEDOUT`
  timeout results.
- JNI uses `__stdcall` only on 32-bit Windows (no decoration on x64/ARM64),
  exports the invocation API with `__declspec(dllexport)`, and resolves MSVC
  x86 `_Name@N`/`_Name` decorated native symbols as a fallback. Native calls
  go through the Windows x64/ARM64 entry of `jc_abi_call`.

Build check:

```
$ ./build/jc runtime x86_64-pc-windows-gnu
/workspace/jc/build/lib/x86_64-pc-windows-gnu/libjc.a
$ zig cc -target x86_64-windows-gnu -O2 -funwind-tables -DJC_NO_GC \
    -I runtime -c runtime/jc_sys.c -o /tmp/sys.o
$ llvm-objdump -h /tmp/sys.o   # has .pdata, .xdata, .tls
```

`TestWindowsPlatformHelpersC` exercises UTF-8/UTF-16 round-trips, invalid
sequence rejection, wide file opening and console setup. The cross-surface test
compiles `jc_sys.c` and `jc_jni.c` for both Windows targets and checks SEH/TLS
sections plus the wide-path, DLL-search, console and JNI invocation symbols.

## Class-file parser fuzzing (W11)

```
$ make fuzz
fuzz: elapsed: 21s, execs: 6126914 (215847/sec), new interesting: 104 (total: 111)
PASS
```

`Parse` recovers from truncated/corrupt input and returns an error; the fuzz
target also decodes every method body and touches fields, bootstraps and
attributes on anything that parses. Seeds include a real `Hello.class` and its
prefixes.

## Semaphore, CyclicBarrier, Condition (W2 follow-up)

```
$ ./build/jc build -o sync testdata/corpus/SyncBasics.java && ./sync
sem max=2 permits=2 inside=0
barrier trip
barrier parties=3 passed=3 waiting=0
consumed=77
done
```

`Semaphore` counts permits behind a mutex+condvar; `CyclicBarrier` waits for the
party count, runs its barrier action on the tripping thread and starts a new
generation. `ReentrantLock.newCondition()` returns a Condition bound to the
lock's monitor, so `await`/`signal`/`signalAll` reuse the monitor's condition
variable. `TestCorpus/SyncBasics` compares with HotSpot.

## Blocking queues (W2 follow-up)

```
$ ./build/jc build -o bq testdata/corpus/BlockingQueues.java && ./bq
array total=109900 size=0 empty=true remaining=4
linked total=314850 size=0
offer=true,true,false peek=5 contains6=true poll=5 remove5=false size=1 remaining=1
names=alpha alpha beta
cleared=true done
```

`ArrayBlockingQueue` is a fixed ring buffer; `LinkedBlockingQueue()` starts
unbounded and grows. Both use one mutex plus `notEmpty`/`notFull` condition
variables, and the timed `offer`/`poll` overloads use `pthread_cond_timedwait`.
The interface methods are intrinsified on `BlockingQueue` too, so calls through
the interface skip the itab. `TestCorpus/BlockingQueues` compares with HotSpot.

## ConcurrentHashMap compute family (W2 follow-up)

```
$ ./build/jc build -o chm testdata/corpus/ChmCompute.java && ./chm
getOrDefault=1,9
putIfAbsent=1 now=1
replace=1 now=5 cond=false after=5
removeCond=false,false size=1
computeIfPresent=15 compAbsent=15 new=100
computeNull=null hasN=false
compute=21
merge=5 merge2=20
mergeNew=2
getOrDefaultMissing=42 size=5
done
```

Mutations take the shared CHM mutex; the `Function`/`BiFunction` callbacks are
invoked outside it and then the result is stored (a null result removes the
entry). `computeIfPresent`, `compute`, `merge` and the reach hooks that keep
`Function.apply`/`BiFunction.apply` implementations alive are wired through the
itab. `TestCorpus/ChmCompute` compares with HotSpot.

## Exceptional futures (W2 follow-up)

```
$ ./build/jc build -o cfe testdata/corpus/ExceptionalFutures.java && ./cfe
recovered=42 failed=true recoveredFailed=false
handled=no-value err=java.lang.IllegalStateException: boom
wc threw=java.lang.IllegalStateException: boom
seen=complete:java.lang.IllegalStateException: boom
join msg=java.lang.IllegalStateException: boom class=CompletionException
manual=true chain=7
ok handle=10/true exceptionally=5
thenApply threw=9
done
```

A stage that throws is caught by its worker frame and completes the future
exceptionally. Dependent stages skip their callback and forward the failure;
`exceptionally`/`handle`/`whenComplete` get a `CompletionException` whose
message is the cause's `toString()`; `join` throws that exception. `TestCorpus/
ExceptionalFutures` compares with HotSpot.

Handler pc fix: generated code records the call-site pc before every runtime
intrinsic call (`l.setPC(in.PC)` in `callInvoke`). Without it, an exception
raised inside an intrinsic (for example `join`, `parseInt` or `charAt`) kept the
pc of the previous call, so the exception-table range check failed and the
exception was rethrown instead of caught.

Integer/Long parsing now matches the JDK, including the messages:

```
[12x] -> For input string: "12x"
long overflow -> For input string: "9223372036854775808"
radix -> radix 99 greater than Character.MAX_RADIX
```

## Inline null and bounds checks (W10)

Profiling the JBox2D bench (`sample`) showed ~33% of samples in the `jc_obj`
null-check helper and ~4% in the array helpers, all called once per field
access and array element access. Both are now emitted inline: a compare plus a
branch to a cold block that calls the same throwing helper, and the load/store
itself uses a typed `getelementptr` (data at +16, element size from the
instruction). `arraylength` reads `jc_array.length` at +8 after an inline null
check.

JBox2D bench, same session, same checksum `4617.079106178251` (Apple M2):

```
before: real 12.41, 12.48, 12.49
after:  real 10.85, 10.86, 10.94
```

~13% on this benchmark. `make verify` green; corpus output unchanged
(including char/short/float/double arrays and out-of-bounds messages).

## Escape analysis and stack storage (W10)

Escape analysis runs on reachable bytecode before lowering. It traces
reference tokens through locals and operand stack slots, merges across branches
and exception-handler edges, and checks method parameter summaries at direct,
devirtualized and monomorphic-interface calls. An allocation is eligible for
stack storage only when it never escapes through a return, field/static/array
store, monitor, throw, or opaque call; objects with a `finalize()` override and
builtin/runtime layouts stay on the GC heap. Loop reuse of one stack slot is
allowed only when the previous instance is dead at the `new` instruction (local
liveness), so two live instances never alias.

Factory methods whose sole returned value is one fresh allocation (for example
`new Vec2(...)` returned from a value method) get a specialized `$stk` clone
taking a caller-owned stack-slot pointer. A direct call uses the clone only
when the caller's analysis proves the result does not escape; escaping callers
keep the normal heap-allocating function. `TestEscapeAnalysis` covers local
objects, fluent/identity aliases, factory calls in loops, a loop retaining the
previous object, reference fields across `System.gc()`, identity checks,
escaping stores/returns, and checks the emitted IR has stack storage without
`jc_alloc` for a non-escaping method. `make verify` remains green.

On the JBox2D bench the compiler selects 8 stack sites, including the per-step
`BodyDef`/`FixtureDef` loop locals (about 1,600 allocations avoided per run);
the dominant `Vec2`/`Contact`/`ManifoldPoint` allocations escape into the
persistent World/Contact graph and correctly remain GC allocations. Output and
checksum are unchanged (`4617.079106178251`), and timing is within noise.

## Per-thread allocation cache (W10)

`jc_alloc`, `jc_newarray`, string creation and `StringBuilder` buffers now take
small blocks (<=512 bytes) from a per-thread free-list cache filled with
`GC_malloc_many` batches, instead of calling Boehm's allocation lock for every
small object. We use Boehm's batch free lists rather than carving Java objects
out of one large slab: every cached block remains an independently collected
Boehm object, so `WeakReference`/`SoftReference`/`PhantomReference` disappear at
the right granularity and per-object `finalize()` registration still works.
Cached lists are rooted through a global cache list, and a pthread key
destructor removes a thread's cache when it exits so leftover blocks can be
collected. `jc_init` also tunes Boehm before initialization: free-space divisor
2, full-collection frequency 20, a 1 MiB minimum allocation interval, no
incremental time limit, and an initial 4 MiB heap.

Microbenchmark: 8 rounds of 3,000,000 small `Node` allocations plus 3,000,000
`long[4]` arrays, same checksum `40499986500000` (Linux x86_64):

```
before: 1320, 1302, 1397 ms
after:   415,  411,  425 ms
```

JBox2D bench (801 bodies, 900 steps, checksum `4617.079106178251`) is unchanged
(about 8.2 s here); GC stats show only ~6 collections and a few milliseconds of
collector time, so that workload is dominated by array/helper dispatch rather
than allocation. `TestAllocationCache` checks object/array integrity, weak
clearing for an object sharing a size class with live objects, and finalization;
`TestReferencesAndFinalization` and `TestThreadGCStress` stay green.

## Link-time optimization and PGO (W10)

`-lto` compiles the runtime C sources to LLVM bitcode, links them with the
generated Java IR into one module, runs `opt -O<level>`, then emits the object
with `llc`. `-pgo generate` runs the same merged module through
`pgo-instr-gen,instrprof`; the instrumented binary writes a `.profraw` file
(default `<output>.profraw`, overridable with `-pgo-out` or
`LLVM_PROFILE_FILE`). `-pgo <path>` accepts `.profdata`, or merges `.profraw`
with `llvm-profdata`, and runs `pgo-instr-use` before the optimization pipeline.

```
$ ./build/jc build -lto -o hello-lto examples/hello/Hello.java
$ ./hello-lto
hello from jc
$ ./build/jc build -pgo generate -o hello-gen examples/hello/Hello.java
$ ./hello-gen
hello from jc
$ ls hello-gen.profraw
$ ./build/jc build -pgo hello-gen.profraw -o hello-pgo examples/hello/Hello.java
$ ./hello-pgo
hello from jc
```

Methods with exception handlers keep local/stack slots volatile so LLVM's
full optimizer cannot promote them to SSA values across `setjmp`/`longjmp`;
`TestLTOAndPGO` builds and runs the LTO, instrumented and profile-optimized
variants of a program with a live local across `try`/`catch` and a hot loop,
and verifies the instrumented run creates its baked profile.

## Tiered dynamic-method optimization (W10)

Runtime-generated bytecode starts in the existing interpreter and records
method/backedge ticks plus virtual/interface receiver classes per call site.
Once a method reaches the hot threshold (default 256 ticks,
`JC_TIER_THRESHOLD`), it is recompiled into a decoded instruction array whose
branches and switch targets are instruction indices, whose class and field
references are lazily cached, and whose virtual/interface sites carry a
profile-guided monomorphic receiver guard with a normal dynamic-dispatch
fallback. A hot backedge can promote the current invocation mid-loop while
keeping locals, operand stack and exception frames intact. `JC_TIERED=off`
disables tiering; `JC_TIER_STATS=1` writes tiering counters to stderr and
`JC_TIER_PROFILE=<path>` (or `JC_TIER_PROFILE_OUT=<path>`) loads/writes a
simple receiver profile guiding later runs. Profile output covers definitions
from every class loader, and saved receiver names resolve through the hot
method's defining loader before falling back to the compiled image.

`TestDynamicTieredRecompilation` loads a generated class through
`Lookup.defineClass`, calls it through reflection enough times to promote it,
checks identical output against HotSpot, verifies recompilation stats and
profile creation, and checks `JC_TIERED=off` keeps the interpreter path with
no recompilations. `TestDynamicTieredSpecialization` additionally exercises an
interface call site inside a hot runtime-defined method, checking monomorphic
profile-guided specialization, polymorphic guard fallback, and loading a saved
receiver profile.

## CHA calls, interface inline caches and bounds-check elimination (W10)

Virtual call sites now also bind directly when every concrete subtype in the
closed world resolves the method to the same implementation (for example an
inherited base-class method shared by all subclasses). Remaining dynamic
interface sites use a per-call-site inline cache: generated code atomically
loads an immutable `{klass, fn}` entry, compares the receiver class, and calls
the cached function pointer; only misses call `jc_ic_resolve`, which looks up
the interface table and publishes the first entry without allocating on
polymorphic misses.

Bounds-check elimination is a conservative must-analysis over bytecode CFG
states. It tracks non-negative int locals, `idx < array.length` facts from
branch comparisons and int locals holding an array-length copy. Stores,
increments that could wrap, ref reassignments and exception handler entries
kill or omit facts. `arrayPtr` then drops the upper/lower check when proven and
still keeps the null check and any unproven bound.

`TestW10CallsAndBounds` verifies the IR: the CHA call is a direct
`M_Base__shared` call, the interface call contains `@jc_ic_resolve`, the
ascending loop `sum` has no `@jc_throw_index`, and unchecked `oob` retains it.
`TestCorpus/DispatchBounds` compares polymorphic calls, inherited dispatch,
ascending loops (direct length and length-local), writes and caught negative /
upper-bound exceptions against HotSpot.

## LinkedBlockingDeque (W2 follow-up)

```
$ ./build/jc build -o lbd testdata/corpus/DequeBasics.java && ./lbd
peek=3,4 size=4 contains=true,false
take=3,4 size=2
poll=1,2 empty=true
offer=true,true,false remaining=0
ofirst=x olast=true peek=w last=y
cleared=true remaining=2
sum=15
done
```

A ring buffer with `head` and `len`, so puts and takes work at either end;
bounded deques wait on `notFull`, unbounded ones double the buffer. Two bugs
surfaced while testing: the no-arg `LinkedBlockingQueue`/`LinkedBlockingDeque`
constructors did not pass the declared capacity (now `Extra {"i32 0"}`), and
`bq_grow` used the physical capacity instead of doubling, so an unbounded
`LinkedBlockingQueue` silently wrapped once it held more than eight elements.
The interface intrinsics are registered only on `BlockingDeque`, not the shared
`java/util/Deque`, because `ArrayDeque`/`LinkedList` use a different layout.
`TestCorpus/DequeBasics` and `TestCorpus/BlockingQueues` compare with HotSpot.

## PriorityBlockingQueue and SynchronousQueue (W2 follow-up)

```
$ ./build/jc build -o pbq testdata/corpus/PriorityQueues.java && ./pbq
size=5 peek=1 contains3=true cmp=null
order=1 2 3 5 9 empty=true
byLen=a,fig,kiwi,pear
remove7=true remove8=false size=2 top=1
cleared=true
sq sum=60
sq size=0 empty=true poll=null offer=false
done
```

`PriorityBlockingQueue` keeps a binary heap under one mutex; natural order uses
the runtime's boxed/natural comparison (`jc_natural_compare`) and a supplied
`Comparator` is dispatched through the itab. `SynchronousQueue` is a single-slot
handshake: `put` waits until a `take` claims the value, `offer` only succeeds
when a taker is already waiting, `poll` only when a put is pending.
`TestCorpus/PriorityQueues` compares with HotSpot.

## UDP datagrams (W6)

```
$ ./build/jc build -o udp testdata/corpus/UdpBasics.java && ./udp
port positive=true
len=14 off=0 text=hello datagram portOk=true addr=127.0.0.1
sliced= pa
set len=4 port=9 dataLen=16
closed
done
```

`DatagramSocket` binds an ephemeral IPv4 port (or the given one) and
`DatagramPacket` stores the data array, offset/length and address/port in one
runtime struct; `send` resolves the address and `sendto`s the slice, `receive`
`recvfrom`s into the packet's buffer and updates length, address and port.
`setSoTimeout` maps to `SO_RCVTIMEO` (a timeout throws
`SocketTimeoutException`). `new String(byte[], int, int[, charsetName])` was
added while testing. `TestCorpus/UdpBasics` compares with HotSpot.

## HTTP request bodies (W6)

```
$ ./build/jc build -o hp testdata/corpus/HttpPost.java && ./hp
post code=200 msg=OK
post body=POST /hello HTTP/1.1 | abc | name=jc&n=2
put code=200 body=PUT /put HTTP/1.1 | - | raw-bytes
done
```

`getOutputStream` returns a `java.io.OutputStream` backed by a growable memory
buffer (the same `jc_stream` used for resources, now writable); the body and any
`setRequestProperty` headers are written when the connection opens, with
`Content-Length` added automatically. The corpus runs a loopback `ServerSocket`
in a thread, so the test needs no external server. Chunked request bodies and
redirects remain unsupported. `TestCorpus/HttpPost` compares with HotSpot.

## HTTP redirects, proxies and streaming uploads (W6)

```
$ ./build/jc build -o hr testdata/corpus/HttpRedirects.java && ./hr
get code=200 url=/final?x=1 method=GET
get headers=two key1=X-Multi f1=one key2=X-Multi f2=two f0=HTTP/1.1 200 OK
fields=2:one,two
get body=final
cfg=1234,2345,true,false,true,false,text/plain,5,5
post302=200 url=/dest body=dest
post307=200 url=/put body=put
nofollow=302 url=/nofollow follow=false body=redir
reqProps=1:req
404=404 msg=Not Found req=req cache=false interact=true cl=7 cll=7 date=-5
error=missing
404 input=FileNotFoundException
...
```

`HttpURLConnection` follows 300–307 `Location` redirects (resolving relative
locations, preserving headers and method/body on 307, converting POST to GET
and resetting request headers on 301/302/303, honoring the instance and static
follow-redirect switches and the `http.maxRedirects` limit). Response headers
are kept in order for `getHeaderField`/`getHeaderFieldKey`/`getHeaderFields`,
error responses expose `getErrorStream`, and `getInputStream` throws
`IOException`/`FileNotFoundException` for 4xx/5xx like the JDK. `URL` supports
component/context constructors, resolution, `sameFile`/`equals` and all
getters.

```
$ ./build/jc build -o hc testdata/corpus/HttpChunked.java && ./hc
chunked code=200 body=ok
fixed code=200 body=ok
chunkresp code=200 len=-1 body=hello world
head code=200 read=-1
/chunk|chunked=true|cl=-1|body=hello world
/fixed|chunked=false|cl=11|body=hello world
/chunkresp|chunked=false|cl=-1|body=
/head|chunked=false|cl=-1|body=
```

`setChunkedStreamingMode` opens the connection at `getOutputStream` and writes
real chunked framing as bytes are flushed/closed (with a tee for possible
redirect replay); `setFixedLengthStreamingMode(int/long)` streams a validated
fixed `Content-Length`; default output remains buffered with an automatic
`Content-Length`. Chunked responses handle extensions, trailers and multiline
chunk bodies.

```
$ ./build/jc build -o hp testdata/corpus/HttpProxy.java && ./hp
system proxy=200 body=via-proxy using=true
explicit proxy=200 body=explicit using=true type=HTTP addrOk=true
nonproxy=200 body=direct1 using=false
no_proxy=200 body=direct2 using=false
proxy log:
GET http://proxy-target.test:8081/hello?x=1 HTTP/1.1|host=proxy-target.test:8081
GET http://explicit.test/path HTTP/1.1|host=explicit.test
target log:
GET /direct HTTP/1.1
GET /noproxy HTTP/1.1
prop old=null next=one cleared=two after=none
proxy cleared=none
```

Proxy selection honors `http.proxyHost`/`http.proxyPort`/`http.nonProxyHosts`
(with wildcard matching), `https.*` properties, `Proxy`/`Proxy.NO_PROXY`
instances and `URL.openConnection(Proxy)`; proxy requests use the absolute
target URI and report `usingProxy()`. `System.setProperty`/`clearProperty`/
`getProperties` back the settings. `TestCorpus/HttpRedirects`,
`TestCorpus/HttpChunked` and `TestCorpus/HttpProxy` compare with HotSpot.

## Comparator chains (W4 breadth)

```
$ ./build/jc build -o cmp testdata/corpus/ComparatorChain.java && ./cmp
age=[bo/27, cy/27, ana/34, di/41]
age+name=[bo/27, cy/27, ana/34, di/41]
reversed=[di/41, ana/34, cy/27, bo/27]
len+name=[bo/27, cy/27, di/41, ana/34]
pq=y/3 x/5 z/5
tree keys=[n/2, m/9, o/9] first=n/2
words=[a, fig, kiwi, pear, apple]
revLen=[apple, kiwi, pear, fig, a]
done
```

`Comparator.comparing`/`comparingInt` allocate a generated
`jc/ComparatorImpl` backed by an immutable list of runtime comparison steps
(key extraction, sub-comparator, null policy or negation). The generated
`compare` body delegates to `jc_comparator_compare`, which calls
`Function`/`ToIntFunction`/`Comparator` through their itabs and falls back to
`jc_natural_compare`; `Arrays.sort(T[], Comparator)` uses the same comparator
interface. `TestCorpus/ComparatorChain` compares with HotSpot.

## Comparator tail (W4)

```
$ ./build/jc build -o cmpt testdata/corpus/ComparatorTail.java && ./cmpt
age+name=[ai/27, bo/27, cy/27, bo/31, ana/34, di/41]
revAge+name=[di/41, ana/34, bo/31, ai/27, bo/27, cy/27]
revAll=[di/41, ana/34, bo/31, cy/27, bo/27, ai/27]
descAge+name=[di/41, ana/34, bo/31, ai/27, bo/27, cy/27]
name+descAge=[ai/27, ana/34, bo/31, bo/27, cy/27, di/41]
age+descName=[cy/27, bo/27, ai/27, bo/31, ana/34, di/41]
descName=[di/41, cy/27, bo/27, bo/31, ana/34, ai/27]
age+custom=[cy/27, bo/27, ai/27, bo/31, ana/34, di/41]
nullsFirst=[null, null, apple, fig, kiwi, pear]
nullsLast=[apple, fig, kiwi, pear, null, null]
nullsFirstRev=[pear, kiwi, fig, apple, null, null]
nullsFirstDesc=[null, null, pear, kiwi, fig, apple]
nullsFirstNull=[null, null, b, a, c]
len+desc=[fig, plum, pear, kiwi, apple]
natural+desc=[apple, fig, kiwi, pear, plum]
pq=z/5 x/5 y/3
tree=[n/2, a/9, m/9, o/9]
done
```

`thenComparing(Comparator)` appends a sub-comparator step, while
`thenComparing(Function, Comparator)` and `Comparator.comparing(Function,
Comparator)` use the supplied comparator for extracted keys. `nullsFirst` and
`nullsLast` wrap any comparator (including `null`, which treats non-null values
as equal), and `reversed()` negates the comparator it is called on, so a
downstream tie-break added afterwards stays in forward order.
`TestCorpus/ComparatorTail` compares with HotSpot.

## Stack traces with line numbers (W11)

```
$ ./build/jc build -o tr testdata/corpus/StackTraces.java && ./tr
msg=boom
  StackTraces.inner(StackTraces.java:3)
  StackTraces.middle(StackTraces.java:7)
  StackTraces.main(StackTraces.java:17)
same=true
deep=deep@11 frames=4
done
```

When the program uses `getStackTrace`/`printStackTrace`/`fillInStackTrace`,
every method pushes a frame that records its class, method and source line
(updated by `jc_set_pc_line` at each call site from the `LineNumberTable`).
`Throwable` constructors and `fillInStackTrace` snapshot the frame chain into
`StackTraceElement` objects stored on the throwable itself, so construction time
and repeated calls see a stable trace; `getStackTrace` returns a fresh array
with the same elements. Frames that only carry trace metadata (no handler
installed) are skipped when unwinding, so `longjmp` only targets real `setjmp`
frames. `TestCorpus/StackTraces` and `TestCorpus/SuppressedExceptions` compare
with HotSpot.

## Stack traces with line numbers (W11)

```
$ ./build/jc build -o tr testdata/corpus/StackTraces.java && ./tr
msg=boom
  StackTraces.inner(StackTraces.java:3)
  StackTraces.middle(StackTraces.java:7)
  StackTraces.main(StackTraces.java:17)
same=true
deep=deep@11 frames=4
done
```

When a program uses `getStackTrace`/`printStackTrace`/`fillInStackTrace`, every
method pushes a frame recording its class, method and source line (updated at
each call site by `jc_set_pc_line` from the `LineNumberTable`). `Throwable`
constructors and `fillInStackTrace` capture the chain into `StackTraceElement`
objects stored on the throwable; `getStackTrace` returns a fresh array with the
same elements. Frames that only carry trace metadata (no handler installed) are
skipped while unwinding, so `longjmp` never targets an unarmed frame.
`TestCorpus/StackTraces` and `TestCorpus/SuppressedExceptions` compare with
HotSpot.

## NIO files, walk and streams (W4/W6 breadth)

```
$ ./build/jc build -o niof testdata/corpus/NioFiles.java && ./niof
lines=[alpha, beta]
bytes=31
walk=[a.txt, sub, sub/b.txt, sub/deep, sub/deep/c.txt]
list=[a.txt, sub]
count=6
read=10,20,30 eof=-1
toPath=a.txt abs=false exists=true size=11
exists=false
done
```

`Files.lines` wraps `readAllLines` in an eager `Stream`; `Files.list`/`walk`
build path lists from `File.listFiles` (recursive for `walk`) and wrap them too.
`Files.newInputStream`/`newOutputStream` allocate `FileInputStream`/
`FileOutputStream` (their classes must be in the intrinsic `Requires`, otherwise
`jc_class_for_name` returns null and allocation crashes). `Path.relativize`
strips a shared prefix (empty path when equal), `Stream.reduce(identity,
BinaryOperator)` dispatches through a new `BinaryOperator` interface, and
`Throwable.addSuppressed`/`getSuppressed` track suppressed exceptions in order, so try-with-resources close order matches HotSpot (`TestCorpus/SuppressedExceptions`).
`TestCorpus/NioFiles` compares with HotSpot.

## Filesystem semantics, attributes and watch service (W3)

```
$ ./build/jc build -o fsem testdata/corpus/FilesystemSemantics.java && ./fsem
norm=a/c normUp=../b rel=../c/d
parts=/,c,/a/b,3,b,b/c
match=true,true,a/b/c,a/b/d,true
caseEq=false globCase=false
glob=true,false
globDir=false,true,true
brace=true,true,false
separators=/,:,/
copyMove=hello,false,true
basic=5,true,false,false,false,true,basic,5,1000000000000,2000,1000000000
posix=rw-------,rw-------,rw-------,true,true
dosSupported=true
dos=false,false,false,false
dosSet=true,true,true,true
dosReset=false,false
dosAttr=true
createDirs=java.nio.file.FileSystemException
attr=5,rw-------
link=true,sub/data.txt,true,true,true,false,hello,data.txt
linkAttrs=true,false
hidden=true,false
uri=file,data.txt
watchCreate=true,true,true
watchDelete=true
deleted=true done
```

`testdata/corpus/FilesystemSemantics.java` covers OS path normalization,
relativization and case sensitivity (`Path` equality and glob matching),
glob `**`, brace alternation and directory-aware `PathMatcher` behavior,
POSIX permissions and `FileTime`, POSIX/DOS attributes including DOS setters
and `setAttribute` where the host provider supports DOS views (Linux and
Windows; macOS rejects them like HotSpot), `Files.createDirectories` error
types, symbolic links with `LinkOption.NOFOLLOW_LINKS`, `Files.copy`/`move`
options, attribute views, and polling `WatchService` create/delete events.
`TestCorpus/FilesystemSemantics` requires byte-identical output with HotSpot
on the host platform.

## Reflection types and arrays (W5)

```
$ ./build/jc build -o refl testdata/corpus/ReflectionTypes.java && ./refl
name=REFL$Model simple=Model prim=false array=false
m=describe count=2 ret=String
  p0=int prim=true
  p1=java.lang.String prim=false
invoke=bo21!
ctor count=1 p0=java.lang.String
static=7 ret=int
field=size type=int prim=true value=7
array len=3 v=11,33 comp=int
refs=null,hi comp=String
done
```

Primitive types are first-class `Class` objects (`int`, `long`, ... with
`isPrimitive` true); `getParameterTypes` parses the member descriptor, and
`Array.newInstance` builds the matching array class (`[I`, `[Ljava/lang/String;`)
with `get`/`set` boxing and unboxing. `Integer.TYPE` now maps to `int.class`
instead of the box class. `TestCorpus/ReflectionTypes` compares with HotSpot.

## Hashed maps and sets (W4/W10)

```
$ ./build/jc build -o ms testdata/corpus/MapScale.java && ./ms
size=5000 found=1667 get=v4321 missing=null
after remove=2500 has2=false has3=true
firstKey=1 one=updated
set=2000 dups=500 has1999=true
chm=1000 sum=499500 contains=true
props=300 p299=x299 missing=null
order=yyyyy done
```

`jc_map` keeps its insertion-ordered key/value arrays (so iteration matches the
old behaviour and the JVM's insertion order for `LinkedHashMap`), and adds an
open-addressing index (`idx`/`idxcap`, slot+1 entries) rebuilt on growth and
after removals. Lookups are O(1) instead of a linear scan, and
`HashSet`/`LinkedHashSet` are backed by such a map. `TestCorpus/MapScale`
inserts 5000 entries, removes half, checks order, and exercises
`ConcurrentHashMap`/`Properties`.

## TreeMap range views (W4)

```
$ ./build/jc build -o trange testdata/corpus/TreeRanges.java && ./trange
all={0=v0, 1=v1, ..., 11=v11}
sub={3=v3, 4=v4, 5=v5, 6=v6, 7=v7} size=5 first=3 get5=v5 has8=false
incl={3=v3, ..., 8=v8} first=3 last=8
head={0=v0, 1=v1, 2=v2, 3=v3} headIncl={0=v0, ..., 4=v4}
tail={9=v9, 10=v10, 11=v11} tailExcl={10=v10, 11=v11}
desc={11=v11, ..., 0=v0} first=11
names={fig=2, kiwi=4} head={apple=1} tail={fig=2, kiwi=4, pear=3}
empty=0 done
```

`subMap`/`headMap`/`tailMap` and `descendingMap` create live `TreeMap` views
that reference the backing root and materialize their filtered range in the
view's iteration order, refreshed on every backing mutation. Writes through a
view update the backing map and all other views; out-of-range puts throw
`IllegalArgumentException`, removals outside the range return null/false, and
`clear` removes only the view's range. Nested range views are validated against
their parent bounds like the JDK. `TestCorpus/TreeRanges` and
`TestCorpus/TreeViewMutation` compare with HotSpot.

## TreeMap live view mutation (W4)

```
$ ./build/jc build -o tview testdata/corpus/TreeViewMutation.java && ./tview
put-in sub={2=v2, 3=v3, 4=v4, 5=changed, 6=v6, 7=v7} m5=changed
put-out=IAE m8=v8
root-to-view sub={2=v2, 3=v3, 4=root, 5=changed, 6=v6, 7=v7} has4=root
remove-in=v6 m6=null
remove-out=null sub={2=v2, 3=v3, 4=root, 5=changed, 7=v7}
head={0=v0, 1=v1, 2=v2, 3=v3, 4=root, 5=head-edge} m5=head-edge
head-out=IAE
tail={8=tail, 9=v9} m8=tail
tail-out=IAE
plain-sub={1=v1, 2=v2, 3=plain} m3=plain
plain-out=IAE
nested={2=v2, 3=nested, 4=root, 5=head-edge} sub={2=v2, 3=nested, 4=root, 5=head-edge, 7=v7} m3=nested
nested-out=IAE
desc-first=11 m11=desc
dsub={9=v9, 8=tail, 7=dsub, 5=head-edge, 4=root, 3=nested} m7=dsub
dsub-out=IAE
keyset-remove={3=nested, 4=root} m2=null
cleared m={0=v0, 1=v1, 8=tail, 9=v9, 11=desc} view={} sub={}
done
```

`TestCorpus/TreeViewMutation` compares with HotSpot.

## RandomAccessFile and FileChannel (W6)

```
$ ./build/jc build -o raf testdata/corpus/RandomAccessFileChannel.java && ./raf
len=6 pos=6
read=e pos=2
all=hello!
len2=10
chSize=10 chPos=10
chRead n=4 text=ello
chWrite=3 size=10
readAt=3 first=!
trunc size=6
closed
final=XYZlo!
done
```

`RandomAccessFile` opens `rb` for "r" and `r+b` (creating with `w+b` when the
file is new) for "rw", exposes seek/length/setLength and `readFully`, and
`getChannel` shares the same `FILE*`. The channel's `read`/`write` copy
ByteBuffer contents directly and advance its position; the positional overloads
save/restore the file offset, and `truncate`/`force` map to `ftruncate`/
`fflush`. `TestCorpus/RandomAccessFileChannel` compares with HotSpot.

## Files.walkFileTree (W6)

```
$ ./build/jc build -o wft testdata/corpus/WalkFileTree.java && ./wft
files=[a.txt:4:false, b.txt:2:false, c.txt:1:false]
dirs=[, sub, sub/deep]
events=9
terminated at=2
exists=false done
```

`Files.walkFileTree` recurses with `preVisitDirectory`/`visitFile`/
`postVisitDirectory` and honours `CONTINUE`, `TERMINATE`, `SKIP_SUBTREE` and
`SKIP_SIBLINGS` (the constants are interned `FileVisitResult` objects returned
by static-field intrinsics). `BasicFileAttributes` exposes `size`/
`isDirectory`. User visitors extend the builtin `SimpleFileVisitor`; the world
now records interfaces implemented by builtin classes (`builtinIfaces`) so a
subclass's itab contains `FileVisitor` and unresolved callbacks fall back to the
default result via `jc_itab_lookup_opt`. `TestCorpus/WalkFileTree` compares with
HotSpot.

## Parallel streams (W4)

```
$ ./build/jc build -o par testdata/corpus/ParallelStreams.java && ./par
sum=13266
names=[n100, n125, n150, n175, n200, n25, n50, n75]
seq=false par=true count=200
int=17 max=8
done
```

`Collection.parallelStream()`, `parallel()` and `StreamSupport` mark a
pipeline parallel. Stateless pipelines are split by source range or by
repeated `Spliterator.trySplit` and evaluated by worker threads registered as
common-pool workers; partial reductions/collector states are combined in
encounter order so ordered terminals match sequential results. Stateful stages
(`sorted`, `distinct`, `limit`, `skip`, `takeWhile`, `dropWhile`) fall back
to sequential evaluation. `IntStream.max`/`min` return real `OptionalInt`
values. `TestCorpus/ParallelStreams` and `TestCorpus/StreamSurface` compare
with HotSpot.

## Extended stream surface (W4)

```
$ ./build/jc build -o sf testdata/corpus/StreamSurface.java && ./sf
long=60
longArr=[1, 2, 3]
longBoxed=[3, 1, 2]
longAvg=2.5
double=14.0
doubleArr=[1.5, 2.5]
doubleMap=3,[1.2, 2.3]
iterate=1,2,3,4,5
iteratePred=1,3,5
generate=x,x,x
intIterate=[1, 2, 4, 8, 16]
intGenerate=28
longGenerate=9
doubleGenerate=6.0
takeInf=[0, 1, 2, 3, 4]
dropInf=[100, 101, 102]
take=[0, 1, 2, 3]
drop=[6, 7, 8, 9]
limit0=0
skip=[2, 3]
skipAll=0
skipErr=IllegalArgumentException
limitErr=IllegalArgumentException
...
summarizing=IntSummaryStatistics{count=5, sum=31, min=5, average=6.200000, max=7}
...
custom=apple/banana
unmod=5 true
...
par=true threads=true
parSum=62500
parSp=[3, 6, 9, 12, 15, 18, 21, 24]
```

`LongStream`/`DoubleStream` share the lazy carrier pipeline; `iterate`/
`generate`/`takeWhile`/`dropWhile` are lazy and short-circuit. Summary
statistics, the full `Collectors` set (including `mapping`, `filtering`,
`flatMapping`, `collectingAndThen`, `groupingBy`, `partitioningBy`, `toMap`,
`teeing` and unmodifiable/concurrent variants), `Collector.of`, `Spliterator`
(including primitive and custom spliterators), `Spliterators` and
`StreamSupport` are supported. `TestCorpus/StreamSurface` compares byte-for-byte
with HotSpot.

## java.time.Period (W4)

```
$ ./build/jc build -o per testdata/corpus/PeriodMath.java && ./per
p=P1Y2M3D y=1 m=2 d=3
zero=P0D isZero=true neg=P-1Y-2M-3D mul=P2Y4M6D
plus=P1Y13M33D minus=P1Y1M-2D
norm=P2Y1M4D negflag=true
between=P1M1D
between2=P1Y1D
backwards=P-1Y-1D
add=2020-03-01 sub=2018-11-29
leap=2021-02-28
eq=P1Y days=P45D
done
```

`Period.between` follows `LocalDate.until`: whole months first, then borrow a
month when the day-of-month decreases and recompute the remaining days against
`start.plusMonths(months)` (so 2019-01-31 to 2019-03-01 is `P1M1D`, not
`P2M-30D`). `Period` fields live after the object header (klass first) and
`jc_obj_toString` dispatches to `Period.toString` for string concatenation.
`TestCorpus/PeriodMath` compares with HotSpot.

## YearMonth and MonthDay (W4)

```
$ ./build/jc build -o ym testdata/corpus/YearMonthMonthDay.java && ./ym
ym=2024-02 year=2024 month=2 enum=FEBRUARY len=29 leap=true
end=2024-02-29 day10=2024-02-10 plus=2025-01 minus=2021-02 plusm=2026-03
before=true after=false cmp=-1 eq=0
md=--02-29 m=2 d=29 enum=FEBRUARY
at2020=2020-02-29 at2021=2021-02-28 valid2020=true valid2021=false
cmp=-1 neg=1
june=--06-15
done
```

`YearMonth` stores year/month after the object header and normalises months
across year boundaries; `MonthDay.atYear` clamps 02-29 to 02-28 in common years.
`Month` arguments use `jc_month_getValue` (Month objects are cached index
objects, not `jc_enum`, so `jc_enum_ordinal` is wrong here). Both types have a
`jc_obj_toString` dispatch case for string concatenation.
`TestCorpus/YearMonthMonthDay` compares with HotSpot.

## ZoneOffset and ZonedDateTime (W4)

```
$ ./build/jc build -o zd testdata/corpus/ZonedDateTimeBasics.java && ./zd
plus2=+02:00 utc=Z sysPresent=true offset=Z secs=0
ofHours=+05:00 ofHM=-03:30
z=2024-03-10T23:45:30+02:00 y=2024 m=3 d=10 h=23 mi=45 s=30
ldt=2024-03-10T23:45:30 date=2024-03-10 time=23:45:30
instant=2024-03-10T21:45:30Z epoch=1710107130 offset=+02:00 zone=+02:00
utcSame=2024-03-10T21:45:30Z
fromInstant=2023-11-15T00:13:20+02:00
atZone=2020-01-02T03:04Z
instAtZone=1970-01-01T01:00+01:00
plus=2024-03-11T23:45:30+02:00 plusH=2024-03-11T01:45:30+02:00 plusM=2024-04-10T23:45:30+02:00
monthEnd=2024-02-29T12:00Z
done
```

`ZoneId`/`ZoneOffset` hold an id and offset: fixed offsets (`Z`, `+02:00`,
`-03:30`), UTC/GMT, and named IANA ids backed by the bundled tzdb.
`ZoneId.of` rejects unknown ids, and `ZoneId.systemDefault()` follows the
system/`TimeZone` default. `ZonedDateTime` stores a `LocalDateTime`, the
resolved offset and the zone; local times are resolved through tzdb transitions
with DST gaps shifted forward and overlaps selecting the earlier offset (plus
`withEarlierOffsetAtOverlap`/`withLaterOffsetAtOverlap`). `ofInstant`, `atZone`,
`withZoneSameInstant`, and date/time arithmetic recompute offsets across DST
boundaries. `TestCorpus/ZonedDateTimeBasics` and
`TestCorpus/ZonedDateTimeZones` compare with HotSpot.

## Sealed types and pattern matching (W1)

```
$ ./build/jc build -release 17 -o sp testdata/corpus/SealedPatterns.java && ./sp
big circle 3.0 area=27.0
circle 1.0 area=3.0
square 4.0 area=16.0
rect 2.0x5.0 area=10.0
2.0 false
false
dog cat
true true false
true
true true true true true false
$ ./build/jc build -release 21 -o swp testdata/corpus/SwitchPatterns.java && ./swp
num 5 = 5
pair 2,3 = 5
other = 6
other = -9
num 3 | num 3
big num 20 | num 20
pair 1,2 | add 1+2
str hi | none
long hello | none
int 7 | none
color GREEN | none
null | none
other | none
rgnoneb
one two other null
4Num[v=6]
```

`SealedPatterns` covers sealed interfaces and classes at `--release 17`, `instanceof`
type patterns and `Class.isSealed`/`getPermittedSubclasses`; `SwitchPatterns`
covers `SwitchBootstraps.typeSwitch`/`enumSwitch` at `--release 21` with guards
(restart indices), `null`, enum and boxed-constant labels, record deconstruction
and exhaustive sealed switches. `TestCorpus/SealedPatterns` and
`TestCorpus/SwitchPatterns` require byte-identical stdout from HotSpot.

## Java 11 string helpers (W4)

```
$ ./build/jc build -release 11 -o str testdata/corpus/StringApis.java && ./str
strip=[Hello Java 11] lead=[Hello Java 11  ] trail=[  Hello Java 11]
blank=true,false emptyBlank=true
repeat=ababab zero=[]
lines=[alpha, beta, gamma, delta]
count=4
chars=294 cps=3 cpsSum=6
done
```

`strip*` trims Unicode whitespace (not just ASCII), `lines` splits on
`\n`/`\r\n`/`\r`, and `chars`/`codePoints` build `IntStream`s over UTF-16 units
or full code points. The corpus harness reads a leading `// release: N` comment
and passes that release to both `javac` and `jc build`, so Java 11+ corpora can
be added without changing the harness. `TestCorpus/StringApis` compares with
HotSpot.

## StringBuilder editing (W4)

```
$ ./build/jc build -o sb testdata/corpus/StringBuilderEdits.java && ./sb
ins=42!hexllo
long=412345678901232!hexllo
dup=412345678901232!hexllo412345678901232!hexllo,end len=48
idx=-1 idxFrom=19 last=42
edit=QXY sub=XY sub2=QX ch=X cp=81
cut=QXY cap=true len=0
u=Zcb done
```

`insert` accepts ints/longs/chars/strings, `append` handles `CharSequence`
(including the builder itself) and `char[]` ranges, and the editing methods
share the runtime's UTF-16 buffer with `sb_reserve`. `indexOf(String[,from])`,
`lastIndexOf`, `capacity`/`ensureCapacity` and `codePointAt` were added.
`TestCorpus/StringBuilderEdits` compares with HotSpot.

## StringBuilder/StringBuffer toString snapshots

```
$ ./build/jc build -o sbsnap testdata/corpus/StringBuilderSnapshot.java && ./sbsnap
name,nums,nums-suffix
left,right
true:true:true
```

`toString()` copies the UTF-16 buffer into a new `jc_string`, so later
`setLength`/`delete`/`append` calls cannot mutate strings already returned.
`TestCorpus/StringBuilderSnapshot` compares with HotSpot.

## Zip checksums (W4)

```
$ ./build/jc build -o crc testdata/corpus/ZipChecksums.java && ./crc
zero=0
fox=1095738169
bytewise=1095738169
slice=2378637015
plusA=3420659426
ad0=1
ad1=300286872
adBig=3085839468
crcBig=1728936560
done
```

`CRC32` uses the IEEE table built lazily at first update and the usual
`~crc` folding; `Adler32` keeps the two 16-bit sums modulo 65521. Both accept
single bytes, whole arrays and ranges, and `reset` restarts them.
`TestCorpus/ZipChecksums` compares with HotSpot.

## Map default methods (W4)

```
$ ./build/jc build -o mapc testdata/corpus/MapCompute.java && ./mapc
pia=1,null
cia=10 getc=10 absent=2
cip=11 removed=null
compute=10 null=null hasB=false
merge=18 new=4
replace=18,null
replaceKV=true,false get=1
removeKV=true,true size=1
forEach sum=10 keys=c
replaceAll=true null
search=y none=null
tree=one,?
treeEmpty=true size=0
done
```

`Map`/`HashMap`/`LinkedHashMap`/`IdentityHashMap` now share the compute family
(`putIfAbsent`, `computeIfAbsent`/`computeIfPresent`/`compute`, `merge`,
`replace(k,v)`/`replace(k,old,new)`, conditional `remove`, `forEach`,
`replaceAll`) built on the hashed map; `ConcurrentHashMap.search(long, fn)`
ignores the parallelism threshold and returns the first non-null result.
`TreeMap.getOrDefault` and `clear` previously went through the `jc_map` layout,
which overlaps the tree's comparator fields; both now use tree-specific
functions. `TestCorpus/MapCompute` compares with HotSpot.

## Files.find and depth-limited walk (W6)

```
$ ./build/jc build -o find testdata/corpus/FilesFind.java && ./find
txt=[a.txt, sub/c.txt, sub/deep/d.txt]
depth1=[, a.txt, b.log, sub]
big=[a.txt, c.txt, d.txt]
count=8
walk2=[a.txt, b.log, sub, sub/c.txt, sub/deep]
exists=false done
```

`Files.find(start, maxDepth, BiPredicate<Path,BasicFileAttributes>)` visits the
start path itself (depth 0, so a relative path prints as the empty string) and
then descends while `depth <= maxDepth`, calling the predicate through the
`BiPredicate` itab; `BasicFileAttributes` exposes `size`,
`isDirectory` and `isRegularFile`. `Files.walk(start, maxDepth)` is the same
traversal without the predicate. The varargs `FileVisitOption` overloads are
accepted and ignored. `TestCorpus/FilesFind` compares with HotSpot.

## Deflate streams (W3)

```
$ ./build/jc build -cp testdata/corpus/ZipStreams.resources -o zs testdata/corpus/ZipStreams.java && ./zs
packed=true totalOut=0
roundtrip=jc compression round trip 0123456789 jc jc jc finished=true remaining=0
zdata=148 buf=16
deflatedLen=178 first=The quick brown fox jumps over the lazy dog.
secondLine=Second line here.

stream=178
gzip=The quick brown fox,178
done
```

`Deflater` emits a valid zlib stream built from stored blocks plus the Adler-32
trailer; `Inflater` implements the full decoder (stored, fixed and dynamic
Huffman, length/distance tables) with a bit reader over a buffered input, and
consumes the Adler trailer so `getRemaining()` matches the JVM.
`InflaterInputStream`/`GZIPInputStream` slurp the wrapped stream (the gzip path
skips the header fields and inflates the raw deflate payload). The corpus
decompresses real JDK-produced fixtures from `ZipStreams.resources`.
`TestCorpus/ZipStreams` compares with HotSpot.

## Zip archives (W3)

```
$ ./build/jc build -cp testdata/corpus/ZipStreams.resources -o za testdata/corpus/ZipArchives.java && ./za
in beta.txt dir=false size=18 text=short beta c
in dir/ dir=true size=0
in dir/alpha.txt dir=false size=400 text=abcdefghijkl
in raw.bin dir=false size=5 bytes=1,2,3,4,5,
archive positive=true
back=[x.txt:9:hello zip, sub/:0:d, sub/y.txt:6:nested]
done
```

`ZipInputStream` slurps the stream, locates the end-of-central-directory record,
walks the central directory for names/sizes/methods and finds each entry's data
through its local header; stored entries are copied and deflated ones decoded
with the raw inflater. `ZipOutputStream` buffers an entry while it is open,
computes its CRC-32 and writes a stored local header on `closeEntry`; `finish`
appends the central directory and EOCD and copies the archive to the underlying
stream (works with `ByteArrayOutputStream` or file streams). `ZipFile` remains
unimplemented. `TestCorpus/ZipArchives` compares with HotSpot using a
JDK-produced fixture.

## ZipFile random access (W3)

```
$ ./build/jc build -cp testdata/corpus/ZipFileBasics.resources -o zf testdata/corpus/ZipFileBasics.java && ./zf
size=4 name=zf_sample.zip
entries=[beta.txt:18:false, dir/:0:true, dir/alpha.txt:400:false, raw.bin:5:false]
alpha len=400 head=abcdef
missing=true
beta=short beta content
done
```

`ZipFile` (and `JarFile`, which inherits its methods) slurps the archive file,
parses the central directory with the same helper as `ZipInputStream`, and
exposes `size`/`getName`/`getEntry` (entry names compared with `String.equals`)
and `getInputStream` (stored copy or raw inflate). `entries()` returns an
`Enumeration` backed by a snapshot list of `ZipEntry` objects
(`hasMoreElements`/`nextElement`). `TestCorpus/ZipFileBasics` compares with
HotSpot.


## References and finalization (W2)

```
$ ./build/jc build -cp /tmp/refclasses -o refs RefBasics.java && ./refs
weak.before=true
soft.before=true
phantom.get.before=false
weak.before=true
weak.after=false
weak.enqueued=true
q.poll.weak=true
q.poll.empty=true
weak.enqueued.afterPoll=false
soft.after=false enqueued=false
phantom.get.after=false
phantom.enqueued=true
pq.poll.phantom=true
pq.poll.again=true
phantom.enqueued.afterPoll=false
ordered.finalized=true enqueued=true
finalized=149
weak.finalized.enqueued=true
remove.thread=true
remove.timeout=true
manual.get=true
manual.clear=true enqueued=false
manual.enqueue=true again=false
manual.poll=true
manual.reenqueue=false
keep=true
```

`WeakReference` and `SoftReference` store their referent in a GC-atomic cell
registered with `GC_general_register_disappearing_link`, so Boehm clears it
when the referent becomes unreachable; `PhantomReference` uses a Boehm long
link so it clears only after finalization. A registry of live references is
scanned by `System.gc`, `System.runFinalization`, `isEnqueued` and
`ReferenceQueue` operations, moving cleared references onto their
`ReferenceQueue` (`poll`, blocking `remove`, timed `remove`). `clear()`
unregisters the link without enqueueing, and `enqueue()` moves the reference
manually and returns false when already enqueued or unqueued. Every class's
`jc_class` metadata carries its resolved `finalize()V` pointer; `jc_alloc`
registers Boehm no-order finalizers for objects whose class overrides it, and
`System.gc`/`runFinalization` invoke the finalizers before processing phantom
queues (objects with finalizers run after weak links clear and before phantom
links clear). `TestReferencesAndFinalization` checks the whole lifecycle,
including inherited finalizers, a blocking `ReferenceQueue.remove` on another
thread, and manual `clear`/`enqueue`. Soft references retain their referent
while the `SoftReference` itself is reachable; under heap pressure only
softly reachable referents are cleared and strongly reachable ones keep their
soft keep rather than clearing on every collection. `java.lang.ref.Cleaner` is
backed by a disappearing/long-link registry with a cleaner loop; `create`,
factory-backed `create(ThreadFactory)`, `register`, idempotent
`Cleanable.clean`, automatic cleanup through `System.gc`/`runFinalization`,
and exception suppression are implemented.
JNI critical sections pin their primitive arrays/strings, disable collection
while active, and participate in the GC/safepoint gate so explicit collections
and stop-the-world stops wait for critical sections to drain; attached native
threads register with the safepoint on `AttachCurrentThread` and unregister on
`DetachCurrentThread`.

## Exception and stack conformance

`testdata/corpus/ExceptionConformance.java` runs differentially against
HotSpot and covers recoverable repeated `StackOverflowError` (including a
worker thread), deterministic `OutOfMemoryError` for arrays beyond the VM
limit, helpful `NullPointerException` messages for field/array/invoke/
throw/monitor sites, exact `ArrayIndexOutOfBoundsException`,
`StringIndexOutOfBoundsException`, `NegativeArraySizeException`,
`ClassCastException`, `ArrayStoreException` and `NumberFormatException`
texts, multi-catch precise rethrow with finally, and finally completion paths.
`TestExceptionHugeTable` builds a method with well over a thousand exception
table entries and compares with HotSpot; `TestExceptionFinalizerSemantics`
verifies finalizer exceptions are discarded, resurrection still works and an
object is not finalized twice. Native entry stack checks raise
`StackOverflowError` before the OS guard page, allocation failures and the VM
array-size limit raise `OutOfMemoryError`, and the runtime bounds the GC heap
by default (override with `JC_MAX_HEAP` or `JC_INITIAL_HEAP`, accepting
K/M/G/T suffixes and values above 4 GiB).

## Bytecode verifier (W1)

`internal/compile/verify.go` validates methods before lowering. For class-file
versions 51+ (and version 50 when a `StackMapTable` is present without legacy
subroutines) it parses and validates every stack map frame, installs declared
frames as authoritative, checks fallthrough/branch/exception-handler frame
assignability, and verifies every instruction including framed dead code. It
tracks full JVM verification types for locals and operand stack (including
category-2 slots, uninitialized objects/`uninitializedThis`, array element
types and reference assignability), enforces `max_locals`/`max_stack`, and
requires stack map frames at branch targets, handlers and instructions after
unconditional transfers. Older class files use reachable dataflow inference
with type merging; unreachable legacy instructions are not lowered. Legacy
`jsr`/`jsr_w`/`ret` subroutines are verified with a return-address
verification type and lowered using return-address tokens and a dispatch at
`ret`, while class files version 51+ reject them like HotSpot. Wide local
loads/stores, `wide iinc` (signed 16-bit delta) and `wide ret` are decoded and
lowered; reserved opcodes and malformed `invokeinterface`/`invokedynamic`
trailing bytes fail decoding, and the verifier checks the `invokeinterface`
argument-slot count (including the receiver and category-2 parameters) against
the resolved method descriptor. The class-file parser rejects unknown or
version-mismatched constant-pool tags, malformed references, invalid
`MethodHandle` kinds, and long/double entries without their second slot.
`go test ./internal/compile` covers valid and malformed StackMapTables,
branch/handler type mismatches, local type checks, uninitialized-object rules,
unreachable code, stack/local limits and legacy version 49/50 behavior,
including `jsr`/`ret` and wide `ret`.

`TestBytecodeConformance` in `internal/e2e` generates class files for the
edge-case corpus and diffs each valid class against HotSpot (`java
-Xverify:all`) and native `jc` stdout: class-file versions 45.3 through 52,
shared `jsr`/`jsr_w` subroutines returning through normal and wide `ret`, wide
`iload`/`istore`/`iinc`/`aload`/`astore` at local slots above 255, and
unreferenced unusual constant-pool entries (long/double, `MethodHandle`,
`MethodType`, interface method refs, `CONSTANT_Dynamic` and `InvokeDynamic`).
Its rejection half generates reserved opcodes, modern `jsr`/`jsr_w`, `ret`
without a `jsr`, invalid/out-of-range wide instructions, legacy type
mismatches, missing stack maps, malformed/version-gated constant-pool entries,
mismatched/zero/reserved-byte `invokeinterface` sites and unsupported class
versions, and requires both HotSpot and `jc build` to
reject them. `internal/classfile` tests decode edge instructions and validate
the parser's pool checks directly.

```
$ go test ./internal/e2e -run TestBytecodeConformance -count=1
ok  	github.com/h4kbas/jc/internal/e2e
```

## T5 conformance tier

`make conformance` / `scripts/run-conformance.sh` runs the T5 differential gate
against HotSpot: the curated 49-case `testdata/conformance/public-suite.tsv`
manifest (`TestPublicConformance`), generated valid/malformed class files
(`TestBytecodeConformance`, `TestBytecodeConformanceRejects`), seeded random
programs (`TestDifferentialFuzz`), and the runner/JCK adapter contract self-test
(`TestConformanceTierScripts`). Set `JC_CONFORMANCE_FULL=1` to add the full
`TestCorpus` differential gate. Each run writes `report.md`, `public.txt` and,
when configured, the JCK log under `build/conformance` (override with `--out`).

The official JCK remains license-gated: `scripts/run-jck.sh` accepts an exported
`JCK_MANIFEST`, a `JCK_TESTS` source tree (including duplicate basenames across
packages), or `JCK_HOME/jc-conformance.tsv`, requires
`JCK_LICENSE_ACCEPTED=1`, runs the same HotSpot differential harness, and exits
2 when skipped. `TestConformanceTierScripts` verifies the adapter's license
gate, manifest generation, `JCK_HOME` discovery and failure propagation using a
fake `go` executable, and the runner selects both bytecode-conformance halves.

```sh
$ go test ./internal/e2e -run '^TestConformanceTierScripts$' -count=1
ok  	github.com/h4kbas/jc/internal/e2e
$ scripts/run-conformance.sh --public-only --out build/conformance
...
report: build/conformance/report.md
```

The interim native report is committed at
[docs/conformance-report.md](conformance-report.md). On 2026-12-20 at commit
`2ae21da` on `x86_64-unknown-linux-gnu` (Temurin 21.0.13.1, LLVM/clang 21.1.8),
`scripts/run-conformance.sh --public-only --out build/conformance` passed in
170.570s: 51/51 public differential manifest cases, 5 valid bytecode cases,
20 malformed bytecode rejections, 6 JCK-adapter contract subtests and 40/40
seeded fuzz programs. The official JCK is explicitly recorded as **BLOCKED /
NOT RUN** because no licensed JCK kit/license is available; this is not a JCK
pass and does not use `jc bundle`.

## Default and static interface methods (W1)

```
$ ./build/jc build -o /tmp/iface testdata/corpus/InterfaceMethods.java && /tmp/iface
hi a
hi base-ivs|[hi chain]
HELLO
hi b!
[hi chain!]:loud
hi base-ivs|[hi chain]:hi child
hi z
muted m
[muted chain]
boxed/boxed
sub-boxed/sub-boxed
iface-default/iface-default
override/override
43
1,2,registry:ok
before=
initial=1 log=Tracked,
```

Default methods are resolved through the class hierarchy first and then the
maximally-specific default across transitively implemented interfaces, with
abstract subinterface redeclarations shadowing inherited defaults. Both vtables
(for `invokevirtual` on a class receiver) and itables (for `invokeinterface`)
contain the resolved default symbol, and compiler-generated bridge methods in
classes and interfaces dispatch to the overridden covariant method. Static
interface methods lower as direct `invokestatic` calls with their declaring
interface initialised. `invokespecial` for `Interface.super.m()` resolves the
named interface method directly, while `super.m()` where a superclass only
inherits a default resolves through the class's interface closure. Class
initialisation also initialises superinterfaces that declare default methods
(in superinterface-first order), while initialising an interface itself does
not initialise its superinterfaces, matching HotSpot's clinit order (seen in
the `Tracked` line).
`TestCorpus/InterfaceMethods` compares every line and the exit code with the
JVM.

## Differential fuzzing and deterministic builds (W11)

`TestDifferentialFuzz` generates seeded Java programs covering integer/long
arithmetic, shifts, safe division, comparisons, branches, arrays, loops with
break/continue, static helper methods and string operations, then requires
HotSpot and native `jc` stdout and exit codes to match. `TestDeterministicBuild`
builds the same source from different directories with different output names
and compares the generated LLVM IR and final binaries byte-for-byte.

```
$ make diff-fuzz N=30 SEED=1
...
ok  	github.com/h4kbas/jc/internal/e2e
```

The LLVM module now emits a stable `source_filename = "jc"` instead of letting
`llc` derive the STT_FILE symbol from the output-derived `.ll` path, so the
object file and linked binary no longer vary with the `-o` name. On macOS Apple
ld64 hashes the output leaf filename into `LC_UUID` and uses it as the ad-hoc
code-signing identifier. `jc` links through a fixed leaf name in a temporary
sibling directory, passes `-install_name jc` to pin the signing identifier, and
renames the result into place. The binary keeps its `LC_UUID` and ad-hoc
signature, so modern dyld accepts it while artifacts stay byte-identical across
output names. `TestDeterministicBuild` also executes the resulting binary to
catch linker/signature regressions.

## Shutdown hooks and uncaught handlers (W2)

```
$ ./build/jc build -o hooks testdata/corpus/ShutdownHooks.java && ./hooks
removed=true
again=false
dup
null
default-same=true
default-cleared=true
main-done
sub-hook:exit-hook
```

`Runtime.addShutdownHook`/`removeShutdownHook` maintain an identity set of
unstarted `Thread` hooks and reject null, duplicate, already-started and
shutdown-in-progress calls. Hook threads run through the same virtual/interface
`run()` dispatch as normal threads; the runner catches and reports hook
exceptions so remaining hooks still execute. `System.exit(code)` runs hooks
before `exit(code)`, normal return from `main` runs them via `jc_shutdown` before
returning 0, and the default uncaught exception handler is consulted for the
main thread and for worker threads (worker failures terminate only that thread;
main failures exit 1 after hooks). `TestCorpus/{ShutdownHooks,ExitOrdering,
UncaughtHandler,HookFailure}` compare stdout and exit status with HotSpot.

## Class initialization edge cases (W2)

```
$ ./build/jc build -o /tmp/classinit testdata/corpus/ClassInit.java && /tmp/classinit
self=0/42 log=SelfRec,
cycle=5/5 log=CycleB,CycleA,
conc=99/99 log=Slow,
fail1=java.lang.ExceptionInInitializerError/null/true/y/java.lang.IllegalStateException:clinit boom
fail2=java.lang.NoClassDefFoundError/Could not initialize class ClassInit$Failing/true/true
err1=java.lang.AssertionError/error boom/true
err2=java.lang.NoClassDefFoundError/Could not initialize class ClassInit$FailingError
sub1=java.lang.ExceptionInInitializerError/java.lang.IllegalArgumentException:base boom
sub2=java.lang.NoClassDefFoundError/Could not initialize class ClassInit$BadSub
base=java.lang.NoClassDefFoundError/Could not initialize class ClassInit$BadBase
badLog=
implNo=ImplNoDefault,
implWith=WithDefault,ImplWithDefault,
subNo=1 log=SubNoDefault,
subWith=1 log=SubWithDefault,
noDef=1 log=NoDefault,
implChain=BaseDefault,MidDefault,ImplChain,
inheritedIface=1 log=ParentField,
inheritedClass=1 log=BaseField,
```

`jc_ensure_class` keeps a per-class state record (uninitialized, running with
owner thread, done, failed) and holds no lock while the initializer body runs.
Recursive requests on the owning thread return immediately, other threads wait
on a condition variable, and superclass/default-interface initialization runs
before `<clinit>`. A failure records the error as erroneous state: subsequent
active use throws `NoClassDefFoundError` with `Could not initialize class ...`;
the first failure rethrows `Error` subclasses unchanged and wraps other
throwables in `ExceptionInInitializerError` with the original cause.
`Throwable.getCause`/`initCause` and
`ExceptionInInitializerError.getException` are available to inspect the wrap.
Interface initialization does not initialize superinterfaces, while class
initialization initializes only superinterfaces that declare default methods
in superinterface-first order. Inherited static field access triggers
initialization of the declaring class/interface, and reflective class
initialization (`Class.forName` with initialize=true, static member access)
uses the same state machine. `TestCorpus/ClassInit` compares every line and
the exit code with the JVM.

## Concurrency utilities (W2)

`testdata/corpus/ConcurrencyUtilities.java` differentially checks `Phaser`
phases/registration/termination, `Exchanger` swaps and timeout, `LinkedTransferQueue`
queue/transfer operations, `DelayQueue` ordering and timed polling,
`ConcurrentSkipListMap`/`ConcurrentSkipListSet` ordering and navigation,
`CopyOnWriteArrayList`/`Set` snapshot iterators, `ScheduledExecutorService`
one-shot/periodic tasks and shutdown, and `ExecutorCompletionService` draining
against the JVM. The runtime uses pthread mutex/condition primitives for phase
waiting, exchanges, queue handoffs, delayed delivery, scheduled task dispatch
and completion delivery; COW collections serialize mutations and snapshot
iterators, while sorted concurrent collections protect the sorted map layout
and return snapshot range/view data.
## Remaining collections (W4)

```
$ ./build/jc build -o /tmp/remaining testdata/corpus/RemainingCollections.java
$ /tmp/remaining
bitset.basic={1, 3, 65, 70, 71, 72} len=73 size=128 card=6 get=true,false hash=1884
...
enumset.three=[GREEN, BLUE, GOLD] range=[GREEN, BLUE, GOLD] comp=[GREEN, GOLD]
enummap={RED=1, BLUE=4} size=2 get=4 has=true hasValue=true
identity.size=3 a=10 b=20 null=30 keyEq=true
linked.access={a=1, b=2, c=30} first=a
linked.lru={x=1, z=3} size=2
weak.basic=2 null=null-key kept=string-key containsKept=true
deque.desc=lycbazf remFirst=true remLast=true now=[f, z, c, y, l]
deque.emptyRemove / deque.null
wrap.listAdd / wrap.mapPut / wrap.keysetAdd / wrap.entrySetValue
wrap.sortedSet=[a, b, c] first=a last=c navFirst=a
```

`TestCorpus/RemainingCollections` compares every output line and the exit
status with HotSpot. It exercises `BitSet` ranges/bitwise ops/array and stream
round trips, `EnumSet`/`EnumMap` ordering and factories, `WeakHashMap`
basic operations (with `TestWeakHashMapGC` covering GC-cleared weak keys on
the host runtime), `IdentityHashMap` reference equality, `LinkedHashMap`
access order and `removeEldestEntry` LRU eviction, `ArrayDeque` capacity
growth/null/exceptions/`descendingIterator`, and unmodifiable/synchronized
wrappers (including their views and mutation failures).

## sun.misc.Unsafe and jdk.internal.misc.Unsafe (W5)

```
$ ./build/jc build -release 21 -o /tmp/unsafe testdata/corpus/UnsafeBasics.java
$ /tmp/unsafe
addr=8 page=true
const=16,4,8
load=3,true,true,true,42.5
loadOob=yes
should=true
alloc=1,0,0,null
fields=42,1234567890123,via-unsafe
raw=42,1234567890123,via-unsafe
volatile=7
ordered=8
cas=true,false,8
anda=8,13,100
iarr=77,77
oarr=obj,true
barr=-54,-54
mem=12345678,1122334455667788
grown=1122334455667788
staticBefore=true
static=13 after=false
staticSet=21
laterBefore=true
later-init
laterAfter=false
parked+fenced
thrown=thrown
unsafe-security
```

`TestCorpus/UnsafeBasics` compares every line with HotSpot (the only intentional
layout difference is `ARRAY_OBJECT_INDEX_SCALE`: jc reference slots are 8 bytes
rather than HotSpot's compressed 4-byte oops). Object/static field offsets come
from the reflection field table and match jc's 8-byte slot layout; object raw
accesses normalize field slots so compiled code sees consistent values, while
array and native-address accesses use the exact element width. `park`/`unpark`
use the thread mutex/condition variable with a binary permit, and
`TestInternalUnsafe` exercises `jdk.internal.misc.Unsafe` directly (compiled
with `--add-exports java.base/jdk.internal.misc=ALL-UNNAMED`) including
bitwise/CAS variants, release/acquire accesses, `park`/`unpark` with a worker
thread, `copySwapMemory` (including overlapping and invalid arguments),
`getLoadAverage`, `isWritebackEnabled`, `objectFieldOffset(Class, String)` and
`defineClass` validation (wrong name, corrupt bytes, duplicate definition) for
a classpath class in the image.

## Full java.net surface (W6)

`testdata/corpus/JavaNetSurface.java` and
`testdata/corpus/JavaNetHttpHooks.java` run the extended networking surface
differentially against HotSpot:

- URI component/raw getters, normalization, resolve/relativize, constructors,
  equality/ordering, `toASCIIString` and `URISyntaxException` input/reason/index
- IDN punycode encode/decode, file/jar/jrt URL handlers and `JarURLConnection`
  accessors plus JRT module class reading, IPv4/IPv6 `InetAddress`/
  `InetSocketAddress`, IPv6 loopback sockets, `NetworkInterface` and
  `InterfaceAddress` lookups
- `HttpCookie` parsing, `CookieManager` storage/request map, `ProxySelector.of`,
  loopback HTTP Basic auth through a custom `Authenticator` with credential
  caching, cookie persistence across connections and a custom `ProxySelector`
  routing requests through a loopback HTTP proxy

Both corpus programs match HotSpot stdout exactly.

## Nestmates and inner/enclosing metadata (W1)

```
$ ./build/jc build -release 17 -o /tmp/nestmates testdata/corpus/Nestmates.java && /tmp/nestmates
direct=81,43,41
nestInvoke=43
innerReflect=44
outsiderMethod=denied
nestField=41
outsiderField=denied
outsiderCtor=denied
outsiderAccessible=v=45,resetDenied=true
set=true try=true
reset=false
nestHost=Nestmates
nestMembers=14:Nestmates,ArrayModel,CtorVisibility,PrivateCtor,CtorHolder,,LocalMaker,,Local,Vars,StringBox,Box,Inner,Member
isNestmate=true,false,false
innerNestHost=Nestmates innerMembers=14
declared=10:Member,Inner,LocalMaker,CtorHolder,PrivateCtor,Box,StringBox,Vars,ArrayModel,CtorVisibility
member=Nestmates,Nestmates,true,false,false,Member
inner=Nestmates,true,Inner
localEnclosing=LocalMaker,make,true,false,false,Local
anonEnclosing=LocalMaker,make,false,true,''
ctorEnclosing=CtorHolder,Nestmates$CtorHolder,null,true
mods=true,true,true,false,false
types=false,true,false,false
methodFlags=bridge:1,synthetic:1,default:1,varargs:1
ctorFlags=false,1
fieldFlags=2,1
arrays=String[],String[],true
arrayMods=1041,1042,1040,1042
ctorLists=1,3
interfaceMethods=3,abstract:true,privDefault:false
```

Class metadata now carries access flags, inner/enclosing class details,
nest host/member references and declared member classes. Reflective
member access enforces Java access checks with Java 11 nestmate rules for
private access, including the cross-package protected receiver rule, and
`setAccessible` updates per-member state. Member reflection reports bridge,
synthetic, varargs, default and enum flags from class-file access flags,
includes abstract interface methods, filters `getConstructors` to public
constructors, and computes array modifiers from component visibility.
`TestCorpus/Nestmates` and `TestReflectionProtectedAccess` compare every
line with HotSpot.

## Class-file writer and dynamic code (W5)

`internal/classfile/writer.go` provides a class-file writer with interned
constant-pool entries, fields/ConstantValue, Code attributes, exception tables,
bootstrap methods and StackMapTable generation (`FullFrame`/`SameFrame` and
`StackMapTable` encoding); `TestClassWriterBuildsConstantPoolCodeAndStackMap`
parses the emitted class back and checks its code and stack map. At runtime,
`runtime/jc_dynamic.c` parses class files and executes their methods with a
bytecode interpreter, builds vtables/itables compatible with compiled classes
(using vtable slot metadata emitted with `jc build`), and exposes dynamic
reflection metadata. `MethodHandles.Lookup.defineClass`, `ClassLoader.defineClass`,
`Unsafe.defineClass` and JNI `DefineClass` can therefore define and run new
classes, including javac/ASM/ByteBuddy-generated subclasses, interfaces, fields,
static initializers, branches, exception handlers, string concatenation and
lambdas.

```
$ ./build/jc build -cp main -main Main -o bin main
$ ./bin gen/Gen.class
name=Gen simple=Gen super=Base
virt=42 label=gen41
run 41
twice=10
div=5,-1
greet=hi bob 41
...
```

`TestDynamicClassWriterAndLookupDefineClass` exercises the Go writer, Lookup
defineClass, StackMapTable frames and method handles; `TestDynamicJavacClassLookupAndInterpreter`
compares runtime-defined classes compiled from Java 21 bytecode (subclassing a
compiled base class, implementing an interface, static initializers, exception
handling, invokedynamic string concat, lambdas and a custom class loader)
against HotSpot.

## Reflection records, parameter names and type mirrors (W5)

```
$ javac --release 17 -parameters -d probe probe/ParameterProbe.java
$ ./build/jc build -release 17 -cp probe -o /tmp/param probe/ParameterProbe.class && /tmp/param
```

`Class.isRecord`/`getRecordComponents` expose `Record` class-file metadata
through `RecordComponent` (`getName`, `getType`, `getGenericType`,
`getGenericSignature`, `getAccessor`, `getDeclaringRecord`, annotation and
`AnnotatedType` queries). Record-component declaration and type-use annotations
are indexed with their own context so they stay separate from the backing
field; generic signatures are reflected through the existing `Type` mirror
graph. `Executable.getParameters` and `getParameterAnnotations` share
`MethodParameters` metadata (names when `javac -parameters` is used, access
flags otherwise), with implicit leading constructor parameters aligned to
descriptor indices. `TypeVariable.getGenericDeclaration`/`getAnnotatedBounds`,
`AnnotatedType.getAnnotatedOwnerType`, structural `Type` equality/hashCode and
the `AccessibleObject.setAccessible(AccessibleObject[], boolean)` overload are
also covered. `TestCorpus/ReflectionRecords` and
`TestReflectionParameterNamesAndRecords` compare every line with HotSpot.

## JCA/JCE crypto (#145)

`testdata/corpus/SecurityCrypto.java` is compiled with `javac --release 8` and
diffed against HotSpot. It exercises digest/MAC vectors, deterministic AES
CBC/ECB/CTR/GCM ciphertexts, RSA PKCS#1/PSS and ECDSA sign/verify, key
encoding round-trips through `KeyFactory`, PEM/DER X.509 parsing and
verification, X500 principal equality and SAN extraction, JKS/PKCS#12
keystore loading (fixtures generated by JDK `keytool`) plus in-memory
store/reload, exception types and the providers API. A separate check writes
JKS and PKCS#12 files from the native binary and verifies JDK `keytool` reads
both entries.

```sh
$ ./build/jc build -cp classes -o sc testdata/corpus/SecurityCrypto.java && ./sc
md SHA-256 SHA-256 32 ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad
...
pss=true 32 SHA-256 SHA-256
cert true X.509 3 ...
ks PKCS12 size=2 aliases=[alias1, trusted] key=true cert=true keyalg=RSA
provs=12 SUN,SunRsaSign,SunEC,SunJSSE,SunJCE,SunJGSS,SunSASL,XMLDSig,SunPCSC,JdkLDAP,JdkSASL,SunPKCS11 SunJCE 21
```

## Legacy security, JAAS and SASL/Kerberos (#153)

`testdata/corpus/SecurityRuntime.java` is compiled with `javac --release 8`
and diffed line-for-line with HotSpot. It exercises custom `Permission` and
`PermissionCollection` implementations, `Permissions`, `ProtectionDomain`,
`CodeSource`, `AccessController.doPrivileged`/`checkPermission`, a custom
`Policy`, `Subject` principals/credentials and `doAs`, JAAS callback classes,
`LoginContext` success/failure with a custom `LoginModule`/`Configuration`,
SASL PLAIN and CRAM-MD5 client/server flows, Kerberos principals/keys, GSS
`Oid`/`GSSName`/`Kerberos` exported names and `MessageProp`.

`TestLegacySecurityManager` installs a custom `SecurityManager` (with the
JDK 21 `-Djava.security.manager=allow` flag on the HotSpot side) and compares
`System.get/setSecurityManager`, `doPrivileged`, `AccessController.checkPermission`,
custom `checkPermission`/`checkRead` dispatch and clearing the manager.
`TestSignedJarTamperedSignature` signs a jar with `jarsigner`, then verifies
that a tampered `.SF` digest and a corrupted PKCS#7 signature block are both
rejected with `SecurityException` while the original signed jar loads.

```
$ ./build/jc build -release 8 -cp testdata/corpus -main SecurityRuntime -o /tmp/sec testdata/corpus/SecurityRuntime.java
...
perm=true:false:true
pd=true:false:null:0
priv=hello
pae=IOException:io
policy ok
policy no=AccessControlException:no
subject=true:alice@EXAMPLE.COM:1:1:true:true
login=1:login@EXAMPLE.COM
plain=PLAIN:true:626f6200616c69636500736563726574:true
cram=false:tim b913a602c7eda7a495b4e6e7334d3890:true
cramserver=true:tim:true
gssname=alice@EXAMPLE.COM:1.2.840.113554.1.2.1.1:false:36:alice@EXAMPLE.COM
oid=1.2.840.113554.1.2.2:11:true
```

## Truststore and security data bundle (#173)

`scripts/gen-data-bundle.sh` regenerates the locale/currency/tzdb headers and
`runtime/jc_securitydata.h` from JDK 21: `conf/security/java.security`,
`conf/security/java.policy`, `lib/security/default.policy`, the limited and
unlimited crypto policy files, and the default `lib/security/cacerts` PKCS#12
truststore (117 trusted roots). `Security.getProperty`/`setProperty` and the
provider list are backed by the embedded `java.security`; the data files are
also available through `ClassLoader.getSystemResourceAsStream` at their
JDK-style paths. `javax.net.ssl.TrustManagerFactory` initializes from an
explicit `KeyStore` or, on `init((KeyStore) null)`, from the embedded cacerts
store; `X509TrustManager.getAcceptedIssuers` returns all parsed roots and
`checkServerTrusted` validates chain signatures, validity and trust anchors.

```sh
$ ./build/jc build -cp classes -o sd testdata/corpus/SecurityData.java && ./sd
prov=SUN|SunJCE|XMLDSig
config=pkcs12|pkcs12|PKIX|PKIX
tls=true
set=42
tmf=1|true|PKIX|true|true
```

`TestCorpus/SecurityData` diffs this against HotSpot, and
`TestSecurityDataBundle` checks the embedded file sizes, built-in resource and
`jrt:` URL access, embedded cacerts loading (117 certificate entries), custom
truststore acceptance, default truststore rejection of an untrusted certificate,
and unknown-algorithm errors.

## Java compiler and annotation processing

`testdata/corpus/JavaCompilerTools.java` compares the `java.compiler`
surface against HotSpot: `ToolProvider`, `JavaCompiler.run`/`getTask`,
`StandardJavaFileManager` locations, in-memory `SimpleJavaFileObject`
sources, a forwarding file manager capturing class bytes, `Diagnostic`
kind/line/column/message/code, custom `DiagnosticListener`, `SourceVersion`,
`Processor`/`AbstractProcessor` annotation metadata, host-javac annotation
processing with generated source and class output, and
`com.sun.tools.javac.Main.compile`. Both sides print identical output.

`TestInProcessCompilerTools` runs a jc-built binary with no `javac` on `PATH`
and verifies the native compiler fallback emits valid class bytes and javac
compatible diagnostic codes; native `CompilationTask.setProcessors` runs
`Processor` objects in-process with `Filer` generated sources. `TestJavaDocTools`
runs a custom `Doclet` through `ToolProvider.getSystemDocumentationTool()` and
diffs the resulting `Elements`/`DocTrees`/`DocCommentTree` output against
HotSpot. `testdata/modules/jdk.compiler/Main.java` and
`testdata/modules/jdk.javadoc/Main.java` exercise `JavacTask.parse`/`analyze`
and Doclet execution through the module parity gate.

## XML stack

`testdata/corpus/XmlStack.java` and `testdata/corpus/XmlCrypto.java`
compare DOM/SAX/StAX parsing, XPath, XSLT, schema validation and HMAC XML
Signature signing/validation byte-for-byte with HotSpot.

## T2 dynamic programs tier

The T2 release gate is `make tier2`, which runs the dynamic-program e2e suite
against HotSpot where applicable:

- `TestT2DynamicPrograms` combines plugin discovery through `ServiceLoader` and
  `META-INF/services`, runtime annotation metadata on provider classes,
  `Class.forName` plus reflective construction/invocation, dynamic proxies over
  the plugin interface and runtime bytecode generation through the class-file
  writer and `MethodHandles.Lookup.defineClass`.
- `TestProxy*`, `TestDynamic*`, `TestClassLoader*`, `TestLookupDefineClass*`,
  `TestHiddenClasses*`, `TestReflection*`, `TestModuleServiceLoader*` and
  `TestConstantBootstraps*` cover per-loader proxies, runtime classes and
  hidden classes, class-loader hierarchy/isolation/unloading, full reflection
  metadata and dynamic constants.
- `TestCorpus` T2 programs (`AnnotationBasics`, `AnnotationAdvanced`,
  `ProxyBasics`, `ProxyCompleteness`, `ReflectionBasics`, `ReflectionTypes`,
  `ReflectionRecords`, `Services`, `Resources`) diff each feature against
  HotSpot.

The gate proves the documented T2 subset: providers and resources are part of
or loaded into the compiled world, and runtime-defined classes execute in the
bytecode interpreter with tiered hot-method recompilation rather than a full
JIT. Plugin jars discovered only at runtime outside the compiled closure remain
a documented gap handled by `jc bundle`.

```
$ make tier2
$ ./build/jc build -cp plugin -main Main -o bin main && ./bin Written.class
plugins=2 names=alpha,beta
meta=plugin.AlphaPlugin:alpha:1:6
meta=plugin.BetaPlugin:beta:0:10
forName=plugin.AlphaPlugin:11:alpha
proxy=proxy(beta):11:true:true
generated=Written:12:-1:10
```

## T3 native ecosystem tier

The T3 release gate is `make tier3`, which runs the native-ecosystem e2e
suite against HotSpot where applicable:

- `TestJNI`, `TestJNIAdvanced`, `TestJNIDefineClass` and
  `TestJNIInvocationAPI` cover native library loading, the `JNIEnv` table,
  upcalls, references, `DefineClass` and the invocation API.
- `TestJNA` covers `com.sun.jna` direct calls and `Native.load` proxies.
- `TestJDBC`, `TestJDBCJNI`, `TestJDBCSQLite` and `TestJDBCSQLiteJar` cover
  pure-Java and JNI-backed `DriverManager` drivers, including real SQLite
  queries through a JNI shared library and through the external `sqlite-jdbc`
  jar with bundled native-library extraction and temp cleanup.
- `TestSWTAndOpenGL` covers the headless-safe SWT widget/event model and the
  LWJGL-style OpenGL state, shader and buffer surface. `TestNativeSWTAndLWJGLToolkits`
  (opt-in with `JC_NATIVE_GUI_TEST=1` under Xvfb) loads and probes real
  SWT/LWJGL shared libraries, opens a real X11/GLX window/context and verifies
  LWJGL state/query/shader calls reach platform libGL.

The gate proves the documented T3 native subset. Full native SWT widget
implementations remain outside the subset; display-server toolkit integration
is verified by the opt-in native test and `jc bundle` remains the fallback
when a complete JVM toolkit is required.

## T4 GUI and servers tier

The T4 release gate is `make tier4`, which runs the GUI and server e2e suite
against HotSpot where applicable:

- `TestAWTPeersAndEventLoop` covers headless gating, AWT peers, controls and
  menus, layout managers, EDT dispatch (`invokeLater`/`invokeAndWait`), listener
  events, graphics/images/fonts, clipboard and virtual printing.
- `TestSwingComponentsAndScreenshots` covers Swing component models and
  listeners, layouts, menus, scrolling, and deterministic offscreen rendering
  with reference screenshot diffs.
- `TestJavaFXSceneGraphControlsAndProperties` compiles an app against the real
  OpenJFX 21 `javafx-base`/`javafx-graphics`/`javafx-controls` jars and runs
  it on the portable headless JavaFX runtime: `Application.launch`, scene
  graph and controls, layouts, properties/bindings, events, `Canvas`,
  `WritableImage` pixels and scene snapshots. It skips when the jars are not
  fetched (`scripts/fetch-test-jars.sh`).
- `TestJava2DRenderingAndFonts`, `TestImageIOAndImageCodecs`,
  `TestClipboardDragAndDrop`, `TestPrintAndSoundDifferential` and
  `TestPrintRuntime` cover the AWT/Java2D rendering pipeline, ImageIO codecs,
  clipboard/drag-and-drop, and print/sound surfaces.
- `TestHttpServerTimerGCThreads` and the `HttpServerApi`, `HttpsServerApi`,
  `NettyEcho` and `ServletStyle` corpus suites cover
  `com.sun.net.httpserver` contexts, filters, authenticators and executors,
  HTTPS/TLS, Netty-style nonblocking NIO echo, and Tomcat-style servlet
  request/response dispatch.
- `TestNettyJarEcho` compiles and runs a real Netty 4.1.108 echo server using
  the Netty core jars, binding a TCP socket, echoing a payload across a real
  Netty pipeline and shutting down its event loops; `jc check` also reports the
  app fully supported.
- `TestTomcatServletJar` compiles and runs a real `javax.servlet` application
  against Tomcat's servlet API jar (`tomcat-servlet-api-9.0.98.jar`) hosted on
  the native `com.sun.net.httpserver` stack, covering GET/POST dispatch, 405
  method handling and 404 routing.

The fast gate proves the portable subset. Native display verification is provided
by `TestNativeGUISwingPeers` and `TestNativeGUIJavaFXPeers` (opt-in with
`JC_NATIVE_GUI_TEST=1` on a host with X11/XWayland or AppKit): they open real
Swing/JavaFX windows, check native screen/font metrics, capture the window with
`java.awt.Robot`, and deliver a native mouse click to Swing. CI runs them under
Xvfb on Linux and on the macOS runner. jc now runs real Netty 4.1.108
core-transport echo servers and real Tomcat Servlet API applications on the
native stack; full embedded Tomcat container internals and OpenJFX's own native
Glass libraries remain handled by `jc bundle` when a full JVM is required.

## JNI bridge (W7)

`TestJNI` compiles a Java program and a shared C library against the JDK
`jni.h`, loads it with `System.loadLibrary` through `java.library.path`, and
compares every output line with HotSpot. It covers `JNI_OnLoad` +
`RegisterNatives`, short/long symbol names including overloaded natives, the
`JNIEnv` method/field/array/string tables, `NewObject` constructors, virtual
upcalls and exceptions left pending across native calls, local/global
references and `MonitorEnter`/`MonitorExit`:

```
map=libjnitest.so
add=42
mix=269
greeting=hi world
unicode=hi wörld
primitives=92.75
primUpcall=92.75
squares=0,1,4,9
arrays=218
refs=true
callback=53
registered=22
overload=104,220
object=40
join=a:4+b:6
objectArray=xy
string=bc:abc:abc:3
counter=5,base=13
throwIt=boom
upcallCatch=7
propagate=upcall-6
monitor=true
instance=3
```

`TestJNIAdvanced` extends the differential compare with weak-global-reference
clearing after GC, distinct local/global handle identity, local frame stress,
primitive-array/string critical sections, `Throw` with an existing throwable,
`RegisterNatives`/`UnregisterNatives` around a symbol-free native, the
`FromReflected*`/`ToReflected*` bridges, direct `ByteBuffer` address/capacity
and JavaVM `GetEnv`, plus `JNI_OnLoad` failure. `TestJNIDefineClass` compares
JNI `DefineClass` with HotSpot for named/derived names, custom and null loaders,
duplicate definitions, wrong names and malformed bytes.
`TestJNIInvocationAPI` checks the exported invocation entry points through
`dlsym`.

Native calls and upcalls use the portable C ABI classifier/trampoline from W9
(the libffi role) so no external libffi library is required on the target
matrix.

`TestJNA` compiles a shared C library and runs the same JNA program on HotSpot
(with `jna.jar`) and natively, comparing output line-for-line. It covers
`Native.load` interface mapping for `Library` proxies, `NativeLibrary`/
`Function` direct invocation (`invokeInt`/`invokeDouble`/`invokePointer`/
`invokeString`), `Pointer`/`Memory` reads and writes, primitive array
arguments, `IntByReference`/`LongByReference`, `PointerByReference` output
parameters and `NativeLibrary.getProcess().getFunction("malloc")`. It also
compares missing-library/missing-symbol `UnsatisfiedLinkError`s (direct and
through a `Native.load` proxy), proxy `Object` methods, negative/zero `Memory`
sizes and out-of-bounds memory access.

`TestJDBCSQLite` compiles a JNI shared library that binds `libsqlite3` via
`dlopen` and a Java `Driver`/`Connection`/`Statement`/`PreparedStatement`/
`ResultSet` implementation that calls it through native methods. Both HotSpot
and the native binary run the same `DriverManager` query, prepared insert and
rollback sequence, and compare output exactly.

`TestJDBCSQLiteJar` compiles a program against the external `sqlite-jdbc` jar
and `slf4j-api` (fetched by `scripts/fetch-test-jars.sh`), extracts the jar's
bundled native library, loads it via `System.load`, runs `DriverManager`
prepared inserts/queries and compares output with HotSpot. It also checks that
no extracted `sqlite-*` or `jc-nativelib-*` temp files remain after exit.

`TestSWTAndOpenGL` compiles an SWT hello-window program and basic OpenGL
shader/clear calls with small API stubs and runs it natively without a display
server. It checks shell/label geometry and visibility, `SelectionListener`
callback dispatch, `syncExec`/`asyncExec` work ordering, `GLCanvas.setCurrent`,
`glClearColor`/`glGetError`/`glGetString`/`glGetInteger`/`glGenTextures`, and
`GL20` shader compile/link/uniform lookup:

```
title=Hello SWT size=320x120
label=Hello, World! bounds=10,10,160,24
visible=true active=true
selection=true seen=clicked:...
dispatch=true dispatch2=false ticks=11
canvas=true
gl=0:jc:4.5 (Core Profile) jc
glint=16384:true
shader=true:1:true:true
closed=true
disposed=true
```

## ForkJoinPool and ConcurrentHashMap bulk operations (W2)

`testdata/corpus/ForkJoinBulk.java` compares with HotSpot. It covers
`ForkJoinPool.commonPool()` and a custom `ForkJoinPool(2)`, `RecursiveTask`
sums with `fork`/`compute`/`join`, `RecursiveAction` with `invokeAll`,
`ForkJoinTask.invokeAll`, `submit(Callable)`/`submit(Runnable, result)`, and
exception propagation through `invoke`. Forked tasks run on the pool's worker
threads through the shared executor queue; a thread waiting in `join` drains
queued tasks itself so `parallelism=1` or nested joins cannot deadlock.
Exceptions captured from `compute` are stored on the task and rethrown by
`join`/`invoke` (and wrapped as `ExecutionException` by `Future.get`).

The CHM bulk helpers snapshot key/value pairs under the global CHM mutex and
run all user callbacks outside it, so callbacks may mutate the map without
deadlocking. `forEachEntry`/`searchEntries`/`reduceEntries` materialize
`Map.Entry` objects whose `setValue` updates the backing CHM through its locked
path. The corpus checks `reduce`/`reduceKeys`/`reduceValues`/`reduceEntries`
(transformer and direct), `reduceToInt` plus key/value/entry `Long`/`Double`
variants, `forEach`/`forEachKey`/`forEachValue`/`forEachEntry` (including
transformer overloads), `search`/`searchKeys`/`searchValues`/`searchEntries`,
and empty-map results.

## JMX and management MXBeans

`TestCorpus/ManagementBasics` compares HotSpot and native output for the
platform MXBeans, `ObjectName`, `MBeanServer` with DynamicMBean/StandardMBean,
notifications and metadata. `TestManagementRemote` exercises the remote
connector (`JMXConnectorFactory`/`JMXConnectorServerFactory`, connection
notifications and close) over the native RMI transport;
`TestManagementRmiMBean` checks remote MBean queries, attributes, operations
and notification delivery, and `TestManagementRmiProviders` checks protocol
provider package dispatch. `TestManagementAgent` checks the
precompiled `jdk.management.agent` entry points (`Agent.startAgent`,
`ConnectorAddressLink`, `AgentConfigurationError` and
`ConnectorBootstrap.startLocalConnectorServer`). `TestManagementHooks` checks
the monitoring hooks: `MemoryNotificationInfo` and `MemoryUsage` composite-data
round trips, memory threshold and collection-threshold notifications delivered
both to direct emitter listeners and through the platform `MBeanServer`,
`GcInfo` collection notifications, bounded `ThreadInfo` stack depths, and
`LockInfo` construction/round trips. `ThreadMXBean` and `ClassLoadingMXBean`
counts are backed by the runtime thread/class tables, and `System.gc` triggers
the memory and collector monitoring hooks.

## Virtual threads and structured concurrency (W2)

`testdata/corpus/VirtualThreads.java` (Java 21) is diffed against HotSpot by
`TestCorpus/VirtualThreads`: virtual/platform `Thread` builders and factories,
`startVirtualThread`, default `VirtualThreads` group, daemon/priority rules,
`ThreadLocal` isolation, `InheritableThreadLocal` inheritance with
`inheritInheritableThreadLocals(false)` and overridden `childValue`, and
`Executors.newVirtualThreadPerTaskExecutor`/`newThreadPerTaskExecutor`.

`testdata/corpus/StructuredConcurrency.java` (Java 21 preview, corpus
`preview: true`) is diffed by `TestCorpus/StructuredConcurrency`:
`ShutdownOnFailure`/`ShutdownOnSuccess`, sibling cancellation, subtask
state/get/exception/task, `joinUntil` timeout, base scopes, custom
`handleComplete` subclasses, explicit platform `ThreadFactory`, and nested
scopes. The corpus harness passes `--enable-preview`/`-enable-preview` for
programs marked preview.

Card #216 adds continuation-based carrier multiplexing for virtual threads
(bounded carrier pool with user-space continuation stacks, virtual-aware
runtime condition waits and monitors on glibc Linux/macOS) and models Java 21
preview `ScopedValue` (`newInstance`, `get`, `isBound`, `orElse`,
`orElseThrow`, chained `where` carriers, `call`/`run`/`get`, static
`callWhere`/`getWhere`/`runWhere`, exception-safe close/restore, and
inheritance into `StructuredTaskScope` subtasks).

`testdata/corpus/ScopedValues.java` (Java 21 preview, corpus `preview: true`)
is diffed against HotSpot by `TestCorpus/ScopedValues`: unbound access,
`where` binding and nested rebinding, chained and reused `Carrier`s, static
`callWhere`/`getWhere`/`runWhere`, exception-safe close and restoration for
`run`/`call`, `StructuredTaskScope` subtask inheritance, and
non-inheritance by ordinary platform/virtual threads.

```
$ ./build/jc build -release 21 -o /tmp/vt testdata/corpus/VirtualThreads.java
$ /tmp/vt
main=false:false
v0=true:true:5:[]:VirtualThreads:system
seq=v-3,v-4
...
```

## Complete Formatter surface (W4)

`testdata/corpus/FormatterFull.java` is the differential gate for the full
`java.util.Formatter`/`String.format` surface against HotSpot. It exercises
all general, integral, floating and date/time conversion categories, explicit
and relative argument indexes, width/precision/flags, negative two's-complement
byte/short/int/long hex/octal, BigInteger decimal/hex/octal plus grouping,
BigDecimal rounding and scale, NaN/Infinity/negative zero, hex floats with
precision padding and rounding, `Formattable`/`FormattableFlags` callbacks,
the format exception hierarchy, `Date`/`Calendar`/`long` and `java.time`
temporal `%t` arguments, locale-aware CLDR digits/separators/month/weekday
names (`de_DE`, `fr_FR`, `ar_SA`, `tr_TR`, ROOT and null locale), and
`Formatter` appendable/file destinations with `out`/`locale`/`flush`/`close`
and closed-state errors.

## Object serialization wire compatibility and filters

`TestSerializationWireInterop` writes standard Java serialization streams
(magic `0xACED`, version 5) with jc and HotSpot and reads each stream with the
other implementation, matching output for class descriptors and
`serialVersionUID`, custom `writeObject`/`readObject` block data,
`Externalizable`, `writeReplace`/`readResolve`, enums, primitive/object
arrays, collections, `Date`, `BigInteger`/`BigDecimal`, primitives and
modified-UTF strings. `TestSerializationClassEvolution` verifies compatible
field evolution and `InvalidClassException` on `serialVersionUID` mismatch in
both directions. `TestSerializationClassAnnotations` covers the
`annotateClass`/`resolveClass` hooks used by RMI marshaling streams, and
`TestSerializationFilters` checks per-stream `ObjectInputFilter`s, `FilterInfo`
metadata, `Config.createFilter` limits/patterns, `Status`, and the one-time
JVM-wide `Config.setSerialFilter`. `TestSerializationPutGetFields` compares
`ObjectOutputStream.PutField`/`GetField` primitive and object overloads across
both directions, and `TestSerializationJDKTypes` checks HotSpot interop for
`UUID`, `Properties`, `TreeMap`/`TreeSet`, `EnumSet` proxies, and
`Collections` singleton/unmodifiable/copies wrappers.


## JDK module parity tracker (#169)

`testdata/module-parity.json` tracks all 69 JDK 21 modules (`java.base`
through `jdk.zipfs`). Each entry records the parity status (`native`, `partial`,
`missing` or `meta`), a representative app at
`testdata/modules/<module>/Main.java`, linked existing tests, and notes.
`docs/module-parity.md` is the human checklist. `jdkModuleForPackage` uses the
generated JDK 21 package-to-module table in
`internal/compile/jdk_modules.go`, so classes loaded from every JDK package
(including `jdk.zipfs`, `java.net.http`, `java.sql.rowset` and the
`java.security.*` modules) are attributed to the right module.

`TestModuleParityManifest` checks the manifest against the full JDK 21 module
list, verifies every app and recorded Go test exists and that the docs table
lists every module. `TestModuleParity` compiles each app with `javac`. For
`native` modules it builds with `jc` and diffs stdout/exit status against
HotSpot; for the other statuses it runs `jc check` and requires the compiler
not to crash or fail loading the app. The `module-parity` CI job runs the
suite on every pull request.

```sh
go test ./internal/e2e -run '^TestModuleParity' -count=1 -v
go test ./internal/compile -run '^TestJDKModuleMap$' -count=1 -v
```

## java.net.http client and WebSocket (W6)

`testdata/corpus/HttpClientBasics.java` exercises the `java.net.http`
surface against loopback servers: synchronous and asynchronous requests,
request/response builders, headers (`firstValue`/`allValues`/`map`), string,
byte-array, stream and line body handlers, byte-array/string publishers,
redirect policies, cookies through `CookieManager`, proxy selection including
`HttpClient.Builder.NO_PROXY`, timeout configuration and HTTP/1.1 fallback.
`testdata/corpus/HttpClientHttp2.java` verifies cleartext h2c upgrade,
HTTP/2 connection preface/framing, HPACK response decoding (including Huffman
values), response version reporting and HTTP/2 body transfer against a
loopback server. `testdata/corpus/WebSocketBasics.java` verifies the WebSocket
handshake, subprotocol selection, masked text frame upload, fragmented sends
with the `last` flag, listener callbacks, echoed frames and close handshake.

## Performance target and perf CI (W10)

`benchmarks/Corpus.java` defines ten deterministic workloads (arithmetic,
arrays, sieve, Mandelbrot, N-body, selection sort, quicksort, matrix multiply,
binary search and byte-array cipher). `cmd/jcbench` compiles the corpus with
both HotSpot and `jc build -O 3`, checks that every checksum matches, and
enforces per-workload and geometric-mean ratios plus a baseline regression
gate against `benchmarks/baseline.json`. `.github/workflows/perf.yml` runs the
same gate on pull requests and pushes and uploads the markdown/JSON results.

Two compiler changes close the remaining loop overhead: generated methods emit
an inline acquire load of the runtime safepoint stop flag and only call
`jc_safepoint_poll` on the cold path when a stop is in progress, and normal
(non-LTO) builds run `opt -O<level>` over the generated Java IR before `llc`
so locals become SSA values and invariant loads hoist. On `linux/amd64` with
OpenJDK 21.0.13.1 the published corpus table in `docs/benchmarks.md` reports a
1.22x geometric mean versus HotSpot, with every workload between 0.99x and
1.56x and every checksum identical.

```
$ make bench
... corpus table, geometric mean 1.22x, all checks ok ...
```

`scripts/bench.sh` stays as the separate JBox2D stress benchmark; its hot path
is dominated by runtime call/allocation overhead and it is not part of the W10
ratio gate. `TestW10CallsAndBounds` and the LTO/PGO tests remain green.


## Large heaps, reference representation and OOM behavior (W10)

Heap sizing is centralized in `runtime/jc_heap.c`. Before `GC_INIT` the
runtime parses `JC_MAX_HEAP` (default 8 GiB on 64-bit targets) and
`JC_INITIAL_HEAP`/`JC_MIN_HEAP` (default 4 MiB) with binary K/M/G/T suffixes,
applies the limit to Boehm and expands to the initial heap. `Runtime.maxMemory`,
`totalMemory`, `freeMemory`, `gc`, `runFinalization` and
`availableProcessors`, `MemoryMXBean`/`MemoryPoolMXBean` usage limits, and
`HotSpotDiagnosticMXBean` `VMOption`s (`MaxHeapSize`, `InitialHeapSize`,
`UseCompressedOops`, `UseCompressedClassPointers`) all read the same heap and
reference configuration. System properties expose `jc.heap.max`,
`jc.heap.initial`, `jc.reference.strategy`, `jc.reference.compressed`,
`jc.reference.handles`, `sun.arch.data.model` and standard `java.vm.*` fields.

`JC_REF_STRATEGY=compressed` (and `auto`/the default on 64-bit targets) selects
a compressed-reference representation: references stored in managed reference
slots are 32-bit dense handle indices into a GC-scanned handle table, with a
base handle table and zero representing null. This is an equivalent of a
compressed-oops base/shift pair whose handle space is independent of the
collector address space, so it also supports heaps above 4 GiB. Static
reference fields use the compressed slot encode/decode/release path
(`jc_static_get_ref`/`jc_static_put_ref` and the reflection, dynamic-bytecode
and JNI field paths); handle overwrite releases the previous slot, and
`JC_REF_STRATEGY=uncompressed`/`pointer`/`full` keeps full-width 64-bit native
pointers. Arrays beyond the VM length limit still raise
`OutOfMemoryError("Requested array size exceeds VM limit")`; allocations larger
than the configured heap or collector allocation failures raise a catchable
`OutOfMemoryError("Java heap space")`. `jc_newarray` rejects requests over the
heap cap before asking the collector, and OOM construction has a re-entrancy
guard so an exhausted heap cannot recurse while throwing.

`TestHeapSizingLimitsAndOOM` builds a probe, runs it with
`JC_MAX_HEAP=64m JC_INITIAL_HEAP=8m` in default auto/compressed mode to verify
exact `Runtime`/MXBean values, compressed strategy and VM option reporting,
static-reference handle allocation/release and bounded handle reuse under
churn, catch a 40 MiB + 40 MiB allocation failure, collect and recover with a
new allocation; it also runs with explicit `JC_REF_STRATEGY=uncompressed` and
with `JC_MAX_HEAP=5g` under both `compressed` and `auto` to verify
>4 GiB configuration parsing, limits and compressed selection without touching
the host heap.


## Crash diagnostics, symbolization, GC logs and diagnostic flags (W11)

Native binaries accept HotSpot-style options before program arguments and via
`JC_OPTS` / `JAVA_TOOL_OPTIONS`; `jc build` and `jc run` bake them as defaults.
`-Xmx`/`-Xms` and `-XX:MaxHeapSize`/`InitialHeapSize` feed the same heap
configuration used by `Runtime` and management beans, and
`-XX:+/-UseCompressedOops` overrides the reference strategy.
`RuntimeMXBean.getInputArguments()`, `jc jcmd <pid> VM.flags` and
`HotSpotDiagnosticMXBean.getVMOption(...)` expose the effective flags.

`-XX:+PrintGC`, `-XX:+PrintGCDetails`, `-XX:+PrintGCTimeStamps` and
`-Xlog:gc[:file=<path>]` install a Boehm collection-event hook and emit
`GC(n)` pause lines with heap usage and duration when collections run.
`-XX:+HeapDumpOnOutOfMemoryError` with `-XX:HeapDumpPath` writes an HPROF dump
on the first OOM, `-XX:OnOutOfMemoryError` runs a command, and
`-XX:+CrashOnOutOfMemoryError` aborts.

Uncaught exceptions print their full compiled Java stack trace, causes and
suppressed exceptions to stderr. Fatal POSIX signals (`SIGSEGV`, `SIGBUS`,
`SIGILL`, `SIGFPE`, `SIGABRT`) install alternate-stack handlers that write a
HotSpot-style report to stderr and `-XX:ErrorFile` (default
`hs_err_pid<pid>.log`). The report includes the crashing thread's Java
frames (`J Class.method(File.java:line)`) and a native backtrace symbolized
through `dladdr` with generated `M_Class__method__desc` symbols demangled to
`Class.method`, then re-raises the signal so the process exits with the
original failure.

Tests added for W11: `TestParseVMRuntimeOptions` checks build-time extraction of
`-Xmx`/`-Xms`/`-XX`/`-Xlog` flags; `TestW11RuntimeOptionsAndGCLogs` covers
baked, `JC_OPTS` and runtime flag parsing, option reporting through management
beans, argument stripping and GC log output to stderr and files;
`TestW11OOMHooks` covers `HeapDumpOnOutOfMemoryError`/`HeapDumpPath` HPROF
creation and `OnOutOfMemoryError`; `TestW11FatalSignalCrashReport` checks
`SIGSEGV` reports, Java frames, native symbolization and `-XX:ErrorFile`; and
`TestW11UncaughtStackTrace` checks uncaught stack traces with suppressed
exceptions and causes including their own frames.


## JDK Flight Recorder, JShell and JDK tooling parity (JDK)

`jdk.jfr` provides the Recording lifecycle, RecordingState, Event/EventSettings,
FlightRecorder, EventType/ValueDescriptor, Configuration and EventFactory
surface. Recording start/stop captures built-in JFR events (including
`jdk.ThreadSleep` from the thread sleep path) and events committed by custom
`jdk.jfr.Event` subclasses, honoring per-recording enabled/disabled settings and
field metadata. `Recording.dump` writes a compact JCJFR1 recording consumed by
`jdk.jfr.consumer.RecordingFile`, `RecordedEvent` and `RecordedObject`
(including duration/instant/string/numeric field access and `readAllEvents`).
`jdk.management.jfr` exposes `FlightRecorderMXBean` through
`ManagementFactory.getPlatformMXBean`, with recording control, streams,
settings/options and RecordingInfo/ConfigurationInfo/EventTypeInfo objects.

`jdk.jshell` implements JShell builder/create/eval/drop, persistent variables,
methods, types and imports, snippet events/statuses/values, variable value
queries, diagnostics, SourceCodeAnalysis completion metadata and the snippet
hierarchy; snippet evaluation is executed through the host JDK javac/java
toolchain while preserving session declarations across evals.
`jdk.jartool` implements JarSigner Builder/JarSigner signing over the host
jarsigner tool plus KeyStore.getEntry/PrivateKeyEntry/PasswordProtection access.

Tooling replacements: `jc jar` (create/list/extract/update, manifest/main-class,
-C directory operands), `jc javap` (class/field/method signatures and decoded
bytecode with -c/-p/-s/-v), `jc jdeps` (class/jar/dir dependency mapping to
JDK modules or packages using the module parity table), `jc jshell` and
`jc jfr` (JCJFR1 summary/print plus host jfr fallback). `TestJDKTooling` covers
JFR recording/RecordingFile/MXBean, JShell eval, and the jar/javap/jdeps CLIs.

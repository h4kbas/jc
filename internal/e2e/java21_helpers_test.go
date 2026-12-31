package e2e

import (
	"os"
	"path/filepath"
	"testing"
)

// TestJava21HelpersDifferential compares the Java 21 helper surface added for
// the Minecraft 1.21.11 check against HotSpot.
func TestJava21HelpersDifferential(t *testing.T) {
	need(t, "javac", "java")
	jc := buildJC(t)
	tmp := t.TempDir()
	fastPkg := filepath.Join(tmp, "src", "it", "unimi", "dsi", "fastutil")
	if err := os.MkdirAll(fastPkg, 0o755); err != nil {
		t.Fatal(err)
	}
	fastSrc := filepath.Join(fastPkg, "Function.java")
	if err := os.WriteFile(fastSrc, []byte(`package it.unimi.dsi.fastutil;
public interface Function<K,V> extends java.util.function.Function<K,V> {
    default V apply(K k) { return get(k); }
    V get(Object k);
}`), 0o644); err != nil {
		t.Fatal(err)
	}
	src := filepath.Join(tmp, "src", "Java21Probe.java")
	if err := os.WriteFile(src, []byte(`import java.util.*;
import java.util.concurrent.atomic.*;
import java.util.concurrent.locks.*;
import java.util.function.*;
import java.time.*;

public class Java21Probe {
    static class WalkHelper {
        final StackWalker sw = StackWalker.getInstance(
                Set.of(StackWalker.Option.RETAIN_CLASS_REFERENCE), 5);
        Class<?> caller() { return sw.getCallerClass(); }
        String firstFrames() {
            return sw.walk(s -> {
                StringBuilder sb = new StringBuilder();
                s.limit(3).forEach(f -> {
                    if (sb.length() > 0) sb.append('|');
                    sb.append(f.getClassName()).append('.').append(f.getMethodName());
                });
                return sb.toString();
            });
        }
        String firstSte() {
            return sw.walk(s -> {
                StackTraceElement e = s.findFirst().get().toStackTraceElement();
                return e.getClassName() + "." + e.getMethodName() + ":" + e.getFileName();
            });
        }
        int count() { return sw.walk(s -> Math.toIntExact(s.count())); }
        String declaring() {
            return sw.walk(s -> s.findFirst().get().getDeclaringClass().getName());
        }
        String forEachFirst() {
            StringBuilder sb = new StringBuilder();
            sw.forEach(f -> {
                if (sb.length() == 0) sb.append(f.getClassName()).append('.').append(f.getMethodName());
            });
            return sb.toString();
        }
    }
    static String cmp(double a, double b) {
        Comparator<String> c = Comparator.comparingDouble((String s) -> s.length() + a)
                .thenComparingDouble((String s) -> s.charAt(0) + b);
        return String.valueOf(c.compare("aa", "ab"));
    }
    public static void main(String[] args) {
        System.out.println(Objects.requireNonNullElse(null, "d") + ":"
                + Objects.requireNonNullElse("v", "d") + ":"
                + Objects.requireNonNullElseGet(null, () -> "g"));
        System.out.println(Optional.of("abc").stream().count() + ":"
                + Optional.empty().stream().count());

        Function<String,String> f = s -> s + "!";
        Function<String,String> g = f.andThen(s -> s + "?").compose(s -> "x" + s);
        System.out.println(g.apply("a"));
        StringBuilder sb = new StringBuilder();
        Consumer<String> c = s -> sb.append(s).append("1");
        c.andThen(s -> sb.append(s).append("2")).accept("a");
        System.out.println(sb);
        Predicate<String> p = s -> s.startsWith("a");
        p = p.and(s -> s.length() > 1).or(s -> s.equals("z")).negate();
        System.out.println(p.test("ab") + ":" + p.test("z") + ":"
                + Predicate.not((String s) -> s.isEmpty()).test("x"));
        System.out.println(UnaryOperator.<String>identity().apply("id"));

        System.out.println(Duration.ofSeconds(2).toNanos() + ":"
                + Duration.between(Instant.ofEpochSecond(1, 500000000),
                        Instant.ofEpochSecond(3, 200000000)).toString());
        ZonedDateTime zdt = ZonedDateTime.now(ZoneOffset.UTC);
        System.out.println(zdt.getOffset().getTotalSeconds() + ":"
                + (ZonedDateTime.now() != null));

        System.out.println(cmp(0.0, 0.0));
        Comparator<String> cl = Comparator.comparingLong((String s) -> s.length())
                .thenComparingLong((String s) -> s.charAt(0));
        System.out.println(cl.compare("aa", "ab"));

        AtomicReference<String> ref = new AtomicReference<>("a");
        System.out.println(ref.getPlain() + ":" + ref.getOpaque() + ":" + ref.getAcquire());
        ref.setPlain("b"); ref.setOpaque("c"); ref.setRelease("d");
        System.out.println(ref.get() + ":" + ref.compareAndExchange("d", "e") + ":" + ref.get());
        AtomicBoolean flag = new AtomicBoolean(true);
        System.out.println(flag.getPlain() + ":" + flag.getOpaque() + ":" + flag.getAcquire());
        flag.setPlain(false); flag.setOpaque(true); flag.setRelease(false);
        System.out.println(flag.get());

        HexFormat hf = HexFormat.of().withUpperCase().withPrefix("0x");
        System.out.println(hf.toHexDigits((byte)0xab) + ":" + hf.toHexDigits(0x1234)
                + ":" + hf.toHexDigits(0x123456789aL, 6));
        System.out.println(HexFormat.of().formatHex(new byte[]{1, (byte)0xab}) + ":"
                + Arrays.toString(HexFormat.of().parseHex("01ab")) + ":"
                + HexFormat.fromHexDigits("1f") + ":"
                + HexFormat.fromHexDigitsToLong("ffffffff", 0, 8));
        System.out.println(HexFormat.ofDelimiter(":").formatHex(new byte[]{1, 2}));

        LinkedHashMap<String,Integer> map = new LinkedHashMap<>();
        map.put("a", 1); map.put("b", 2);
        SequencedMap<String,Integer> sm = map;
        System.out.println(sm.firstEntry() + ":" + sm.lastEntry() + ":"
                + sm.pollFirstEntry() + ":" + map);
        LinkedHashSet<String> set = new LinkedHashSet<>();
        SequencedSet<String> ss = set;
        ss.add("x"); ss.add("y");
        System.out.println(ss.getFirst() + ":" + ss.getLast());

        WalkHelper wh = new WalkHelper();
        System.out.println(wh.caller().getName() + ":" + wh.firstFrames() + ":" + wh.count());
        System.out.println(wh.firstSte());
        System.out.println(wh.declaring() + ":" + wh.forEachFirst());
        StackWalker plain = StackWalker.getInstance();
        try {
            plain.getCallerClass();
            System.out.println("unexpected");
        } catch (UnsupportedOperationException e) {
            System.out.println("no-retain");
        }

        StampedLock lock = new StampedLock();
        long ws = lock.writeLock();
        System.out.println(lock.isWriteLocked() + ":" + lock.validate(ws));
        lock.unlockWrite(ws);
        long os = lock.tryOptimisticRead();
        System.out.println(lock.validate(os));
        long rs = lock.readLock();
        System.out.println(lock.isReadLocked() + ":" + lock.getReadLockCount());
        lock.unlockRead(rs);
        Lock readView = lock.asReadLock();
        Lock writeView = lock.asWriteLock();
        ReadWriteLock rwView = lock.asReadWriteLock();
        System.out.println((readView != null) + ":" + (writeView != null) + ":" + (rwView != null)
                + ":" + (readView == lock.asReadLock()));
        readView.lock();
        System.out.println(lock.isReadLocked() + ":" + lock.getReadLockCount());
        readView.unlock();
        writeView.lock();
        System.out.println(lock.isWriteLocked() + ":" + lock.isReadLocked());
        writeView.unlock();
        System.out.println(lock.isReadLocked() + ":" + lock.isWriteLocked());
        rwView.readLock().lock();
        System.out.println(lock.isReadLocked() + ":" + lock.getReadLockCount());
        rwView.readLock().unlock();
        rwView.writeLock().lock();
        System.out.println(lock.isWriteLocked());
        rwView.writeLock().unlock();
        StampedLock lock2 = new StampedLock();
        Lock readView2 = lock2.asReadLock();
        System.out.println(readView2.tryLock() + ":" + lock2.isReadLocked());
        readView2.unlock();
        System.out.println(lock2.isReadLocked());

        it.unimi.dsi.fastutil.Function<String,String> ff =
                new it.unimi.dsi.fastutil.Function<String,String>() {
                    public String get(Object k) { return (String) k; }
                };
        java.util.function.Function<String,String> composed =
                ff.andThen((Function<String,String>) s -> s + "!").compose(s -> s + s);
        System.out.println(composed.apply("a"));
    }
}`), 0o644); err != nil {
		t.Fatal(err)
	}
	classes := filepath.Join(tmp, "classes")
	if err := os.MkdirAll(classes, 0o755); err != nil {
		t.Fatal(err)
	}
	javac(t, "--release", "21", "-d", classes, fastSrc, src)
	want := run(t, "", "java", "-cp", classes, "Java21Probe")
	if want.code != 0 {
		t.Fatalf("java failed: %s", want.err)
	}
	bin := filepath.Join(tmp, "java21probe")
	if r := run(t, "", jc, "build", "-release", "21", "-cp", classes, "-o", bin, src); r.code != 0 {
		t.Fatalf("jc build failed: %s\n%s", r.err, r.out)
	}
	got := run(t, "", bin)
	if got.code != 0 {
		t.Fatalf("jc run failed: exit %d: %s", got.code, got.err)
	}
	if got.out != want.out {
		t.Fatalf("stdout mismatch\n--- java ---\n%s--- jc ---\n%s--- stderr ---\n%s",
			want.out, got.out, got.err)
	}
}

// release: 17
import java.util.*;
import java.util.concurrent.*;
import java.util.concurrent.atomic.*;
import java.util.function.*;
import java.util.stream.*;

// StreamSurface.java covers the extended stream surface: primitive streams,
// lazy iterate/generate/takeWhile/dropWhile, limit/skip edges, statistics,
// collectors, spliterators, StreamSupport and true parallel splitting.
public class StreamSurface {
  static String join(java.util.stream.Stream<?> s) {
    return s.map(String::valueOf).collect(Collectors.joining(","));
  }

  static String expectIse(Runnable r) {
    try {
      r.run();
      return "no";
    } catch (IllegalStateException e) {
      return e.getClass().getSimpleName();
    }
  }

  public static void main(String[] args) {
    System.out.println("long=" + LongStream.range(1, 5).map(x -> x * 10).filter(x -> x % 20 == 0).sum());
    System.out.println("longArr=" + Arrays.toString(LongStream.of(3L, 1L, 2L).sorted().toArray()));
    System.out.println("longBoxed=" + LongStream.of(3L, 1L, 2L).boxed().collect(Collectors.toList()));
    System.out.println("longAvg=" + LongStream.of(1, 2, 3, 4).average().getAsDouble());
    System.out.println("double=" + DoubleStream.of(1.5, 2.5, 3.0).map(x -> x * 2).sum());
    System.out.println("doubleArr=" + Arrays.toString(DoubleStream.of(1.5, 2.5).toArray()));
    System.out.println("doubleMap=" + DoubleStream.of(1.9, 2.1).mapToInt(x -> (int) x).sum()
        + "," + DoubleStream.of(1.2, 2.3).boxed().collect(Collectors.toList()));

    System.out.println("iterate=" + join(java.util.stream.Stream.iterate(1, x -> x + 1).limit(5)));
    System.out.println("iteratePred=" + join(java.util.stream.Stream.iterate(1, x -> x < 6, x -> x + 2)));
    System.out.println("generate=" + join(java.util.stream.Stream.generate(() -> "x").limit(3)));
    System.out.println("intIterate=" + IntStream.iterate(1, x -> x * 2).limit(5).boxed().collect(Collectors.toList()));
    System.out.println("intGenerate=" + IntStream.generate(() -> 7).limit(4).sum());
    System.out.println("longGenerate=" + LongStream.generate(() -> 3L).limit(3).sum());
    System.out.println("doubleGenerate=" + DoubleStream.generate(() -> 2.0).limit(3).sum());
    System.out.println("takeInf=" + java.util.stream.Stream.iterate(0, x -> x + 1).takeWhile(x -> x < 5).collect(Collectors.toList()));
    System.out.println("dropInf=" + java.util.stream.Stream.iterate(0, x -> x + 1).dropWhile(x -> x < 100).limit(3).collect(Collectors.toList()));
    System.out.println("take=" + IntStream.range(0, 10).takeWhile(x -> x < 4).boxed().collect(Collectors.toList()));
    System.out.println("drop=" + LongStream.range(0, 10).dropWhile(x -> x < 6).boxed().collect(Collectors.toList()));
    System.out.println("limit0=" + java.util.stream.Stream.iterate(0, x -> x + 1).limit(0).count());
    System.out.println("skip=" + IntStream.range(0, 5).skip(2).limit(2).boxed().collect(Collectors.toList()));
    System.out.println("skipAll=" + IntStream.range(0, 5).skip(20).count());
    try { java.util.stream.Stream.of(1).skip(-1); } catch (IllegalArgumentException e) { System.out.println("skipErr=" + e.getClass().getSimpleName()); }
    try { java.util.stream.Stream.of(1).limit(-1); } catch (IllegalArgumentException e) { System.out.println("limitErr=" + e.getClass().getSimpleName()); }

    System.out.println("flat=" + join(java.util.stream.Stream.of(1, 2, 3).flatMap(x -> java.util.stream.Stream.of(x, -x))));
    System.out.println("flatNull=" + java.util.stream.Stream.of(1, 2).flatMap(x -> null).count()
        + "," + IntStream.of(1, 2).flatMap(x -> null).count());
    System.out.println("flatInt=" + Arrays.toString(java.util.stream.Stream.of("a", "bb").flatMapToInt(s -> IntStream.range(0, s.length())).toArray()));
    System.out.println("mapObj=" + IntStream.range(1, 4).mapToObj(x -> "v" + x).collect(Collectors.joining(",", "[", "]")));
    System.out.println("mapMulti=" + java.util.stream.Stream.of(1, 2).mapMulti((x, out) -> { out.accept(x); out.accept(-x); }).collect(Collectors.toList()));
    System.out.println("mapMultiInt=" + IntStream.range(0, 2).mapMulti((x, out) -> { out.accept(x); out.accept(x + 5); }).boxed().collect(Collectors.toList()));
    java.util.stream.Stream.Builder<String> sb = java.util.stream.Stream.builder();
    sb.add("a"); sb.accept("b"); sb.add("c");
    System.out.println("builder=" + sb.build().collect(Collectors.joining("-")));
    System.out.println("concat=" + join(java.util.stream.Stream.concat(java.util.stream.Stream.of("a", "b"), java.util.stream.Stream.of("c"))));
    AtomicInteger closed = new AtomicInteger();
    java.util.stream.Stream<Integer> closeStream = java.util.stream.Stream.of(1, 2)
        .onClose(() -> { closed.incrementAndGet(); });
    System.out.println("onClose=" + closeStream.count());
    closeStream.close();
    System.out.println("onCloseRuns=" + closed.get());
    System.out.println("unordered=" + java.util.stream.Stream.of(1, 2).unordered().count()
        + "," + IntStream.of(1, 2).unordered().count()
        + "," + LongStream.of(1, 2).unordered().count()
        + "," + DoubleStream.of(1, 2).unordered().count());
    System.out.println("ofNullable=" + java.util.stream.Stream.ofNullable(null).count() + "," + java.util.stream.Stream.ofNullable("z").collect(Collectors.joining()));
    System.out.println("asLong=" + Arrays.toString(IntStream.range(0, 3).asLongStream().toArray()));
    System.out.println("asDouble=" + Arrays.toString(IntStream.range(0, 3).asDoubleStream().toArray()));
    System.out.println("toList=" + Arrays.asList(1, 2, 3).stream().map(x -> x * 2).toList());

    IntSummaryStatistics iss = IntStream.of(1, 2, 3, 4).summaryStatistics();
    System.out.println("iss=" + iss + " " + iss.getCount() + "," + iss.getSum() + "," + iss.getMin() + "," + iss.getMax() + "," + iss.getAverage());
    LongSummaryStatistics lss = LongStream.rangeClosed(1, 5).summaryStatistics();
    System.out.println("lss=" + lss);
    DoubleSummaryStatistics dss = DoubleStream.of(1.5, 2.5, 3.0).summaryStatistics();
    System.out.println("dss=" + dss);
    System.out.println("emptyStats=" + new IntSummaryStatistics() + " | " + new LongSummaryStatistics() + " | " + new DoubleSummaryStatistics());
    IntSummaryStatistics copy = new IntSummaryStatistics(3, 1, 5, 9);
    System.out.println("copyStats=" + copy + " " + copy.getAverage());

    List<String> words = Arrays.asList("apple", "banana", "avocado", "cherry", "apricot");
    System.out.println("mapping=" + words.stream().collect(Collectors.mapping(String::length, Collectors.toList())));
    System.out.println("filtering=" + words.stream().collect(Collectors.filtering(s -> s.startsWith("a"), Collectors.toList())));
    System.out.println("flatMapping=" + Arrays.asList("ab", "cde").stream().collect(Collectors.flatMapping(s -> s.chars().mapToObj(c -> (char) c), Collectors.toList())));
    System.out.println("andThen=" + words.stream().collect(Collectors.collectingAndThen(Collectors.counting(), n -> "n=" + n)));
    System.out.println("minBy=" + words.stream().collect(Collectors.minBy(Comparator.naturalOrder())).get()
        + " maxBy=" + words.stream().collect(Collectors.maxBy(Comparator.comparingInt(String::length))).get());
    System.out.println("summing=" + words.stream().collect(Collectors.summingInt(String::length))
        + "," + words.stream().collect(Collectors.summingLong(String::length))
        + "," + words.stream().collect(Collectors.summingDouble(String::length)));
    System.out.println("averaging=" + words.stream().collect(Collectors.averagingInt(String::length))
        + "," + words.stream().collect(Collectors.averagingLong(String::length))
        + "," + words.stream().collect(Collectors.averagingDouble(String::length)));
    System.out.println("summarizing=" + words.stream().collect(Collectors.summarizingInt(String::length)));
    System.out.println("reducing=" + IntStream.range(1, 5).boxed().collect(Collectors.reducing(0, (a, b) -> a + b))
        + "," + IntStream.range(1, 5).boxed().collect(Collectors.reducing((a, b) -> a * b)).get()
        + "," + words.stream().collect(Collectors.reducing(0, String::length, (a, b) -> a + b)));
    System.out.println("toCollection=" + words.stream().collect(Collectors.toCollection(LinkedList::new)).getClass().getSimpleName());
    Map<Integer, List<String>> grp = words.stream().collect(Collectors.groupingBy(String::length));
    System.out.println("grouping=" + grp.get(5) + grp.get(6) + grp.get(7));
    Map<Integer, Long> grpCount = words.stream().collect(Collectors.groupingBy(String::length, Collectors.counting()));
    System.out.println("groupingCount=" + grpCount.get(5) + "," + grpCount.get(6) + "," + grpCount.get(7));
    Map<Integer, Set<String>> grpTree = words.stream().collect(Collectors.groupingBy(String::length, TreeMap::new, Collectors.toSet()));
    System.out.println("groupingTree=" + new ArrayList<>(grpTree.keySet()) + " " + grpTree.get(5).size() + "," + grpTree.get(6).size() + "," + grpTree.get(7).size());
    Map<Boolean, List<String>> part = words.stream().collect(Collectors.partitioningBy(s -> s.startsWith("a")));
    System.out.println("partition=" + part.get(false) + " / " + part.get(true));
    Map<Boolean, Long> partCount = words.stream().collect(Collectors.partitioningBy(s -> s.startsWith("a"), Collectors.counting()));
    System.out.println("partitionCount=" + partCount.get(false) + "," + partCount.get(true));
    Map<Integer, String> merged = words.stream().collect(Collectors.toMap(String::length, s -> s, (a, b) -> a + "+" + b));
    System.out.println("toMap=" + merged);
    try {
      System.out.println("toMapNull=" + java.util.stream.Stream.of("a").collect(Collectors.toMap(x -> x, x -> null)));
    } catch (NullPointerException e) {
      System.out.println("toMapNull=" + e.getClass().getSimpleName());
    }
    try {
      System.out.println("unmodMapNull=" + java.util.stream.Stream.of("a").collect(Collectors.toUnmodifiableMap(x -> x, x -> null)));
    } catch (NullPointerException e) {
      System.out.println("unmodMapNull=" + e.getClass().getSimpleName());
    }
    Map<Integer, Integer> treeMap = words.stream().collect(Collectors.toMap(String::length, String::length, Integer::sum, TreeMap::new));
    System.out.println("treeMap=" + treeMap + " " + (treeMap instanceof TreeMap));
    Map<Integer, String> unmod = words.stream().collect(Collectors.toUnmodifiableMap(String::length, s -> s, (a, b) -> a + "+" + b));
    boolean unmodThrows = false;
    try { unmod.put(9, "x"); } catch (UnsupportedOperationException e) { unmodThrows = true; }
    System.out.println("unmodMap=" + unmod.get(5) + " " + unmodThrows);
    Map<Integer, String> cmap = words.stream().collect(Collectors.toConcurrentMap(String::length, s -> s, (a, b) -> a));
    System.out.println("concurrentMap=" + cmap.get(7) + " " + (cmap instanceof ConcurrentMap));
    System.out.println("teeing=" + words.stream().collect(Collectors.teeing(Collectors.counting(), Collectors.joining(","), (n, s) -> n + ":" + s)));
    Collector<String, ArrayList<String>, String> custom = Collector.of(ArrayList::new, List::add,
        (a, b) -> { a.addAll(b); return a; }, l -> String.join("/", l));
    System.out.println("custom=" + words.stream().limit(2).collect(custom));
    boolean unmodListThrows = false;
    try { words.stream().collect(Collectors.toUnmodifiableList()).add("x"); } catch (UnsupportedOperationException e) { unmodListThrows = true; }
    System.out.println("unmod=" + words.stream().collect(Collectors.toUnmodifiableSet()).size() + " " + unmodListThrows);

    List<Integer> nums = Arrays.asList(1, 2, 3, 4, 5);
    Spliterator<Integer> sp = nums.stream().spliterator();
    Spliterator<Integer> half = sp.trySplit();
    List<Integer> got = new ArrayList<>();
    half.forEachRemaining(got::add);
    while (sp.tryAdvance(got::add)) {}
    System.out.println("split=" + sp.estimateSize() + "," + half.estimateSize() + "," + got + " " + sp.hasCharacteristics(Spliterator.SIZED));
    Spliterator.OfInt isp = IntStream.range(0, 6).spliterator();
    Spliterator.OfInt isp2 = isp.trySplit();
    int[] ints = new int[8]; AtomicInteger idx = new AtomicInteger();
    isp.forEachRemaining((IntConsumer) (v -> ints[idx.getAndIncrement()] = v));
    isp2.forEachRemaining((IntConsumer) (v -> ints[idx.getAndIncrement()] = v));
    System.out.println("intSplit=" + Arrays.toString(Arrays.copyOf(ints, idx.get())) + " chars=" + isp.characteristics());
    Spliterator<Integer> arrSp = Spliterators.spliterator(new Integer[]{10, 20, 30, 40}, Spliterator.ORDERED);
    Spliterator<Integer> arrSp2 = arrSp.trySplit();
    System.out.println("arrSplit=" + arrSp.estimateSize() + "," + arrSp2.estimateSize() + "," + arrSp.hasCharacteristics(Spliterator.ORDERED));
    PrimitiveIterator.OfInt pit = Spliterators.iterator(Spliterators.spliterator(new int[]{7, 8, 9}, 0));
    System.out.println("primIter=" + pit.nextInt() + "," + pit.nextInt() + "," + pit.hasNext());
    Spliterator<Integer> unknown = Spliterators.spliteratorUnknownSize(Arrays.asList(5, 6).iterator(), Spliterator.ORDERED);
    List<Integer> ug = new ArrayList<>(); unknown.forEachRemaining(ug::add);
    System.out.println("unknown=" + ug);
    java.util.stream.Stream<Integer> supported = StreamSupport.stream(Spliterators.spliterator(new Integer[]{1, 2, 3}, Spliterator.ORDERED), false);
    System.out.println("support=" + supported.map(x -> x * 2).collect(Collectors.toList()));
    System.out.println("supportInt=" + StreamSupport.intStream(Spliterators.spliterator(new int[]{1, 2, 3}, 0), false).sum());
    Spliterator<Integer> customSp = new Spliterator<Integer>() {
      int i = 0;
      public boolean tryAdvance(Consumer<? super Integer> action) {
        if (i >= 3) return false;
        action.accept(i++);
        return true;
      }
      public Spliterator<Integer> trySplit() { return null; }
      public long estimateSize() { return 3 - i; }
      public int characteristics() { return ORDERED | SIZED; }
    };
    List<Integer> customGot = new ArrayList<>();
    StreamSupport.stream(customSp, false).forEach(customGot::add);
    System.out.println("customSp=" + customGot);

    ConcurrentHashMap<String, Boolean> names = new ConcurrentHashMap<>();
    List<Integer> input = IntStream.range(0, 2000).boxed().collect(Collectors.toList());
    List<Integer> parOut = input.parallelStream()
        .map(x -> { names.put(Thread.currentThread().getName(), Boolean.TRUE); return x * 2; })
        .collect(Collectors.toList());
    System.out.println("par=" + (parOut.size() == 2000 && parOut.get(0) == 0 && parOut.get(1999) == 3998) + " threads=" + (names.size() > 1));
    System.out.println("parSum=" + IntStream.range(0, 500).parallel().filter(x -> x % 2 == 0).map(x -> x + 1).sum());
    List<Integer> parSp = StreamSupport.<Integer>stream(
        Spliterators.spliterator(new Integer[]{1, 2, 3, 4, 5, 6, 7, 8}, Spliterator.ORDERED), true)
        .map(x -> x * 3).collect(Collectors.toList());
    System.out.println("parSp=" + parSp);
    Map<Integer, Long> parGroup = input.parallelStream().limit(100).collect(Collectors.groupingBy(x -> x % 3, Collectors.counting()));
    System.out.println("parGroup=" + parGroup.get(0) + "," + parGroup.get(1) + "," + parGroup.get(2));
    java.util.stream.Stream<Integer> reused = java.util.stream.Stream.of(1, 2);
    long reusedCount = reused.count();
    try {
      reused.iterator().next();
      System.out.println("reuse=no");
    } catch (IllegalStateException e) {
      System.out.println("reuse=" + reusedCount + "," + e.getClass().getSimpleName());
    }
    java.util.stream.Stream<Integer> linkedBase = java.util.stream.Stream.of(1, 2);
    java.util.stream.Stream<Integer> linkedDerived = linkedBase.map(x -> x * 2);
    String linkedError;
    try {
      linkedBase.count();
      linkedError = "no";
    } catch (IllegalStateException e) {
      linkedError = e.getClass().getSimpleName();
    }
    System.out.println("linkedReuse=" + linkedError + "," + linkedDerived.count());
    java.util.stream.Stream<Integer> usedObj = java.util.stream.Stream.of(1, 2);
    usedObj.count();
    IntStream usedInt = IntStream.of(1, 2);
    usedInt.count();
    LongStream usedLong = LongStream.of(1, 2);
    usedLong.count();
    DoubleStream usedDouble = DoubleStream.of(1.0, 2.0);
    usedDouble.count();
    System.out.println("flatReuse="
        + expectIse(() -> java.util.stream.Stream.of(1).flatMap(x -> usedObj).count())
        + "," + expectIse(() -> java.util.stream.Stream.of(1).flatMapToInt(x -> usedInt).count())
        + "," + expectIse(() -> java.util.stream.Stream.of(1).flatMapToLong(x -> usedLong).count())
        + "," + expectIse(() -> java.util.stream.Stream.of(1).flatMapToDouble(x -> usedDouble).count()));
    java.util.stream.Stream<Integer> flatBase = java.util.stream.Stream.of(1, 2);
    java.util.stream.Stream<Integer> flatDerived = flatBase.map(x -> x * 2);
    System.out.println("flatLinked="
        + java.util.stream.Stream.of(1).flatMap(x -> flatDerived).collect(Collectors.toList())
        + "," + expectIse(() -> java.util.stream.Stream.of(1).flatMap(x -> flatBase).count()));
    java.util.stream.Stream<Integer> sharedInner = java.util.stream.Stream.of(7).map(x -> x * 2);
    System.out.println("flatShared="
        + expectIse(() -> java.util.stream.Stream.of(1, 2).flatMap(x -> sharedInner).count()));
    java.util.stream.Stream<Integer> closedInner = java.util.stream.Stream.of(1, 2);
    closedInner.close();
    System.out.println("flatClosed="
        + expectIse(() -> java.util.stream.Stream.of(1).flatMap(x -> closedInner).count()));
    List<String> flatCloseLog = new ArrayList<>();
    System.out.println("flatClose=" + java.util.stream.Stream.of(1, 2)
        .flatMap(x -> java.util.stream.Stream.of(x).onClose(() -> flatCloseLog.add("c" + x))).count()
        + "," + flatCloseLog);
    System.out.println("opt=" + OptionalLong.of(9).getAsLong() + "," + OptionalLong.empty().orElse(4L)
        + "," + OptionalDouble.of(2.5).getAsDouble() + "," + OptionalInt.of(5).stream().sum()
        + "," + OptionalInt.empty().isEmpty());
  }
}

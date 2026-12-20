// ParallelStreams.java covers parallelStream/parallel/sequential/isParallel
// and IntStream terminals. Evaluation stays eager, so results match.
import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;
import java.util.stream.Collectors;

public class ParallelStreams {
  public static void main(String[] a) {
    List<Integer> xs = new ArrayList<Integer>();
    for (int i = 1; i <= 200; i++) xs.add(i);
    long sum = xs.parallelStream().mapToInt(x -> x * 2).filter(x -> x % 3 == 0).sum();
    System.out.println("sum=" + sum);
    List<String> names = xs.parallelStream().filter(x -> x % 25 == 0).map(x -> "n" + x)
        .sorted().collect(Collectors.toList());
    System.out.println("names=" + names);
    System.out.println("seq=" + xs.parallelStream().sequential().isParallel()
        + " par=" + xs.parallelStream().parallel().isParallel()
        + " count=" + xs.parallelStream().count());
    int[] ys = {5, 3, 8, 1};
    System.out.println("int=" + Arrays.stream(ys).parallel().sorted().sum()
        + " max=" + Arrays.stream(ys).parallel().max().getAsInt());
    System.out.println("done");
  }
}

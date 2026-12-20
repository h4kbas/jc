import java.util.*;
public class Main {
    public static void main(String[] args) {
        List<String> xs = new ArrayList<>(Arrays.asList("b", "a"));
        Collections.sort(xs);
        System.out.println(String.join(",", xs));
    }
}

import java.util.random.RandomGenerator;
public class Main {
    public static void main(String[] args) {
        RandomGenerator g = RandomGenerator.of("L32X64MixRandom");
        System.out.println(g.nextInt(10) >= 0);
    }
}

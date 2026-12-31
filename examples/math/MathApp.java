import org.apache.commons.math3.fraction.Fraction;
import org.apache.commons.math3.stat.descriptive.DescriptiveStatistics;
import org.apache.commons.math3.util.FastMath;

public class MathApp {
    public static void main(String[] args) {
        DescriptiveStatistics stats = new DescriptiveStatistics();
        double[] values = {1.0, 2.0, 3.0, 4.0, 10.0};
        for (double value : values) stats.addValue(value);
        Fraction sum = new Fraction(1, 3).add(new Fraction(1, 6));
        System.out.printf("mean=%.1f,stddev=%.3f,median=%.1f%n",
                stats.getMean(), stats.getStandardDeviation(), stats.getPercentile(50));
        System.out.printf("sqrt=%.0f,max=%.1f,fraction=%s%n",
                FastMath.sqrt(144.0), FastMath.max(3.5, -2.0), sum);
    }
}

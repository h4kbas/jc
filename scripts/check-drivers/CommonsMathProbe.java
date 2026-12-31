import org.apache.commons.math3.stat.descriptive.DescriptiveStatistics;
import org.apache.commons.math3.util.FastMath;

public class CommonsMathProbe {
    public static void main(String[] args) {
        DescriptiveStatistics stats = new DescriptiveStatistics();
        double[] values = {1, 2, 3, 4, 10};
        for (double v : values) stats.addValue(v);
        System.out.printf("%.1f:%.3f:%.0f:%.1f%n", stats.getMean(), stats.getStandardDeviation(), FastMath.sqrt(144.0), FastMath.max(3.5, -2.0));
    }
}

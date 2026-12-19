import com.sun.management.OperatingSystemMXBean;
import java.lang.management.ManagementFactory;
public class Main {
    public static void main(String[] args) {
        OperatingSystemMXBean os =
            (OperatingSystemMXBean) ManagementFactory.getOperatingSystemMXBean();
        System.out.println(os.getAvailableProcessors() > 0);
    }
}

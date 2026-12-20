import java.lang.management.ManagementFactory;
import jdk.management.jfr.FlightRecorderMXBean;

public class Main {
    public static void main(String[] args) {
        System.out.println(FlightRecorderMXBean.class.getName());
        System.out.println(FlightRecorderMXBean.MXBEAN_NAME);
        FlightRecorderMXBean bean = ManagementFactory.getPlatformMXBean(FlightRecorderMXBean.class);
        System.out.println(bean != null && !bean.getEventTypes().isEmpty());
    }
}

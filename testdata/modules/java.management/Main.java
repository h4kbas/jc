import java.lang.management.*;
public class Main {
    public static void main(String[] args) {
        System.out.println(ManagementFactory.getRuntimeMXBean().getVmName().length() > 0);
    }
}

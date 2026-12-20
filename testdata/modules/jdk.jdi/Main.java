import com.sun.jdi.Bootstrap;
public class Main {
    public static void main(String[] args) {
        System.out.println(Bootstrap.virtualMachineManager().allConnectors().size() >= 0);
    }
}

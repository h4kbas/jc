import java.lang.module.ModuleFinder;
public class Main {
    public static void main(String[] args) {
        System.out.println(ModuleFinder.ofSystem().find("jdk.unsupported.desktop").isPresent());
    }
}

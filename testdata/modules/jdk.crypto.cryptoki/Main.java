import java.lang.module.ModuleFinder;
import java.security.Provider;
import java.security.Security;
public class Main {
    public static void main(String[] args) {
        System.out.println(ModuleFinder.ofSystem().find("jdk.crypto.cryptoki").isPresent());
        Provider p = Security.getProvider("SunPKCS11");
        System.out.println(p == null ? "missing" : p.getName());
        System.out.println(p == null ? "" : p.getInfo());
        System.out.println(p == null ? "" : p.getVersionStr());
        System.out.println(p == null ? -1 : p.getServices().size());
        System.out.println(p == null ? "" : p.getClass().getName());
    }
}

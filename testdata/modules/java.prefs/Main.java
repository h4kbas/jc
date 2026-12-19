import java.io.File;
import java.util.prefs.Preferences;
public class Main {
    public static void main(String[] args) throws Exception {
        System.setProperty("java.util.prefs.userRoot", new File("prefs-user").getAbsolutePath());
        Preferences p = Preferences.userRoot().node("jc-module-parity");
        p.put("key", "value");
        System.out.println(p.get("key", ""));
        p.removeNode();
    }
}

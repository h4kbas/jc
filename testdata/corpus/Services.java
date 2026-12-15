import java.util.ServiceLoader;

// Services.java covers java.util.ServiceLoader with providers discovered from
// META-INF/services in the compiled classpath.
public class Services {
    public interface Plugin {
        String name();
    }

    public static class Alpha implements Plugin {
        public Alpha() {}

        public String name() {
            return "alpha";
        }
    }

    public static class Beta implements Plugin {
        public Beta() {}

        public String name() {
            return "beta";
        }
    }

    public static void main(String[] args) {
        int count = 0;
        StringBuilder names = new StringBuilder();
        for (Plugin plugin : ServiceLoader.load(Plugin.class)) {
            count++;
            if (names.length() > 0) names.append(',');
            names.append(plugin.name());
        }
        System.out.println("plugins=" + count + " names=" + names);

        int withLoader = 0;
        for (Plugin plugin : ServiceLoader.load(Plugin.class, Services.class.getClassLoader())) {
            withLoader++;
        }
        System.out.println("withLoader=" + withLoader);
    }
}

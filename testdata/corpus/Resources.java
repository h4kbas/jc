import java.io.InputStream;
import java.util.Properties;

// Resources.java covers classpath resources (Class.getResourceAsStream,
// ClassLoader resource streams) and java.util.Properties loading.
public class Resources {
    public static void main(String[] args) throws Exception {
        Properties props = new Properties();
        InputStream in = Resources.class.getResourceAsStream("/app.properties");
        if (in == null) {
            System.out.println("missing");
            return;
        }
        props.load(in);
        in.close();

        System.out.println("name=" + props.getProperty("name")
                + " count=" + props.getProperty("count")
                + " missing=" + props.getProperty("nope", "default"));
        System.out.println("escaped=" + props.getProperty("escaped").replace('\n', '|'));
        System.out.println("unicode=" + props.getProperty("unicode"));
        System.out.println("empty=[" + props.getProperty("empty") + "]");
        System.out.println("size=" + props.size() + " names=" + props.stringPropertyNames().size()
                + " isEmpty=" + props.isEmpty());

        InputStream viaLoader = ClassLoader.getSystemClassLoader().getResourceAsStream("app.properties");
        System.out.println("loader=" + (viaLoader != null));
        if (viaLoader != null) viaLoader.close();

        props.setProperty("runtime", "yes");
        System.out.println("runtime=" + props.getProperty("runtime") + " size=" + props.size());
    }
}

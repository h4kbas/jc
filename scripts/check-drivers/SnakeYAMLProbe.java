import java.util.Map;
import org.yaml.snakeyaml.Yaml;

public class SnakeYAMLProbe {
    public static void main(String[] args) {
        Yaml yaml = new Yaml();
        Map<?, ?> data = yaml.load("name: jc\nitems:\n  - a\n  - b\ncount: 2\n");
        System.out.println(data.get("name") + ":" + ((java.util.List<?>) data.get("items")).size() + ":" + data.get("count"));
        System.out.println(yaml.dump(data).replace("\n", "|"));
    }
}

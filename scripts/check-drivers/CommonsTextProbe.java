import java.util.HashMap;
import java.util.Map;
import org.apache.commons.text.StringEscapeUtils;
import org.apache.commons.text.StringSubstitutor;

public class CommonsTextProbe {
    public static void main(String[] args) {
        Map<String, String> values = new HashMap<String, String>();
        values.put("name", "jc");
        values.put("n", "42");
        String replaced = StringSubstitutor.replace("hello ${name} ${n}", values);
        String escaped = StringEscapeUtils.escapeHtml4("<a href=\"x\">&</a>");
        String unescaped = StringEscapeUtils.escapeJava("a\nb");
        System.out.println(replaced + ":" + escaped + ":" + unescaped);
    }
}

import com.github.mustachejava.DefaultMustacheFactory;
import com.github.mustachejava.Mustache;
import com.github.mustachejava.MustacheFactory;
import java.io.StringReader;
import java.io.StringWriter;
import java.util.HashMap;
import java.util.Map;

public class MustacheProbe {
    public static void main(String[] args) throws Exception {
        MustacheFactory mf = new DefaultMustacheFactory();
        Mustache mustache = mf.compile(new StringReader("Hello {{name}}!"), "test");
        Map<String, Object> scope = new HashMap<String, Object>();
        scope.put("name", "jc");
        StringWriter out = new StringWriter();
        mustache.execute(out, scope).flush();
        System.out.println(out.toString());
    }
}

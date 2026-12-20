import javax.tools.*;
import jdk.javadoc.doclet.*;
import com.sun.source.util.*;
import com.sun.source.doctree.*;
import javax.lang.model.SourceVersion;
import javax.lang.model.element.*;
import javax.lang.model.util.Elements;
import java.net.URI;
import java.util.*;

public class Main {
    public static class Doc implements Doclet {
        static String summary = "";
        public void init(Locale locale, Reporter reporter) {}
        public String getName() { return "parity"; }
        public Set<? extends Option> getSupportedOptions() { return Collections.emptySet(); }
        public SourceVersion getSupportedSourceVersion() { return SourceVersion.latest(); }
        public boolean run(DocletEnvironment env) {
            Elements el = env.getElementUtils();
            TypeElement t = el.getTypeElement("p.A");
            if (t == null) { summary = "none"; return true; }
            summary = t.getSimpleName() + ":" + t.getEnclosedElements().size();
            DocCommentTree dc = env.getDocTrees().getDocCommentTree(t);
            if (dc != null && !dc.getBody().isEmpty()) {
                for (DocTree n : dc.getBody()) {
                    if (n instanceof TextTree) summary += ":" + ((TextTree) n).getBody();
                }
            }
            return true;
        }
    }
    public static void main(String[] args) throws Exception {
        DocumentationTool tool = ToolProvider.getSystemDocumentationTool();
        StandardJavaFileManager fm = tool.getStandardFileManager(null, null, null);
        JavaFileObject src = new SimpleJavaFileObject(URI.create("string:///p/A.java"), JavaFileObject.Kind.SOURCE) {
            public CharSequence getCharContent(boolean ignore) {
                return "package p; /** First sentence. Second sentence. */ public class A { /** field doc */ public int x; /** method doc */ public int m() { return 1; } }";
            }
        };
        boolean ok = tool.getTask(null, fm, null, Doc.class, Collections.emptyList(),
                Collections.singletonList(src)).call();
        System.out.println("doc=" + ok + ":" + Doc.summary);
    }
}

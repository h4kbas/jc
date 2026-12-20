import com.sun.source.tree.CompilationUnitTree;
import com.sun.source.util.JavacTask;
import javax.tools.*;
import java.net.URI;
import java.util.*;
public class Main {
    public static void main(String[] args) throws Exception {
        JavaCompiler compiler = ToolProvider.getSystemJavaCompiler();
        StandardJavaFileManager fm = compiler.getStandardFileManager(null, null, null);
        JavaFileObject src = new SimpleJavaFileObject(URI.create("string:///p/A.java"), JavaFileObject.Kind.SOURCE) {
            public CharSequence getCharContent(boolean ignore) {
                return "package p; public class A { public int v() { return 1; } }";
            }
        };
        JavacTask task = (JavacTask) compiler.getTask(null, fm, null,
                Collections.emptyList(), null, Collections.singletonList(src));
        int parsed = 0;
        for (CompilationUnitTree cu : task.parse()) {
            parsed++;
            System.out.println("unit=" + cu.getSourceFile().toUri().toString().endsWith("p/A.java"));
        }
        int analyzed = 0;
        for (Object e : task.analyze()) analyzed++;
        System.out.println("compiler=" + JavacTask.class.getName() + ":parsed=" + parsed
                + ":analyzed=" + analyzed + ":elements=" + (task.getElements() != null));
    }
}

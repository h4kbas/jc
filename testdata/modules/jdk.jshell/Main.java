import jdk.jshell.JShell;
import jdk.jshell.SnippetEvent;

public class Main {
    public static void main(String[] args) {
        try (JShell js = JShell.create()) {
            SnippetEvent v = js.eval("int x = 4;").get(0);
            System.out.println(v.status());
            SnippetEvent e = js.eval("x * 3").get(0);
            System.out.println(e.status() + ":" + e.value());
        }
    }
}

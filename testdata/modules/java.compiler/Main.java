import javax.tools.ToolProvider;
import java.util.*;
public class Main {
    public static void main(String[] args) {
        System.out.println(ToolProvider.getSystemJavaCompiler() != null);
    }
}

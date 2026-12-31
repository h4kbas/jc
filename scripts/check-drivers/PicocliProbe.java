import java.io.PrintWriter;
import java.io.StringWriter;
import picocli.CommandLine;
import picocli.CommandLine.Command;
import picocli.CommandLine.Option;

public class PicocliProbe {
    @Command(name = "app", mixinStandardHelpOptions = true)
    static class App implements Runnable {
        @Option(names = {"-n", "--name"}, required = true)
        String name;
        public void run() { System.out.println("name=" + name); }
    }
    public static void main(String[] args) {
        App app = new App();
        CommandLine cl = new CommandLine(app);
        int code = cl.execute("-n", "jc");
        StringWriter sw = new StringWriter();
        cl.usage(new PrintWriter(sw));
        System.out.println(code + ":" + sw.toString().contains("--name"));
    }
}

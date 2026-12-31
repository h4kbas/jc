import java.io.PrintWriter;
import java.io.StringWriter;
import org.apache.commons.cli.CommandLine;
import org.apache.commons.cli.DefaultParser;
import org.apache.commons.cli.HelpFormatter;
import org.apache.commons.cli.Option;
import org.apache.commons.cli.Options;

public class CliApp {
    public static void main(String[] args) throws Exception {
        Options options = new Options();
        options.addOption(Option.builder("n").longOpt("name").hasArg().required().desc("name").build());
        options.addOption("v", "verbose", false, "verbose");
        CommandLine line = new DefaultParser().parse(options, new String[]{"-n", "jc", "-v", "file.txt"});
        StringWriter help = new StringWriter();
        new HelpFormatter().printHelp(new PrintWriter(help), 80, "app", "", options, 2, 4, "");
        String usage = help.toString();
        System.out.println("name=" + line.getOptionValue("name"));
        System.out.println("verbose=" + line.hasOption("v") + ",args=" + line.getArgList().size());
        System.out.println("help=" + usage.contains("--name") + ",required=" + usage.contains("-n"));
    }
}

import java.io.PrintWriter;
import java.io.StringWriter;
import org.apache.commons.cli.CommandLine;
import org.apache.commons.cli.DefaultParser;
import org.apache.commons.cli.HelpFormatter;
import org.apache.commons.cli.Option;
import org.apache.commons.cli.Options;

public class CommonsCLIProbe {
    public static void main(String[] args) throws Exception {
        Options options = new Options();
        options.addOption(Option.builder("n").longOpt("name").hasArg().required().desc("name").build());
        options.addOption("v", "verbose", false, "verbose");
        CommandLine line = new DefaultParser().parse(options, new String[]{"-n", "jc", "-v"});
        StringWriter sw = new StringWriter();
        HelpFormatter formatter = new HelpFormatter();
        formatter.printHelp(new PrintWriter(sw), 80, "app", "", options, 2, 4, "");
        System.out.println(line.getOptionValue("name") + ":" + line.hasOption("v") + ":" + sw.toString().contains("--name"));
    }
}

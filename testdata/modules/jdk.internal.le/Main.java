import jdk.internal.org.jline.terminal.*;
import jdk.internal.org.jline.reader.*;
import java.io.*;

public class Main {
    public static void main(String[] args) throws Exception {
        byte[] input = "hello jline\nsecond line\n".getBytes("UTF-8");
        ByteArrayInputStream in = new ByteArrayInputStream(input);
        ByteArrayOutputStream out = new ByteArrayOutputStream();
        Terminal term = TerminalBuilder.builder()
            .streams(in, out).system(false).dumb(true).type("dumb")
            .encoding("UTF-8").size(new Size(120, 40)).build();
        System.out.println("type=" + term.getType());
        System.out.println("size=" + term.getWidth() + "x" + term.getHeight());
        Attributes attrs = term.getAttributes();
        attrs.setInputFlag(Attributes.InputFlag.IGNCR, true);
        System.out.println("flag=" + attrs.getInputFlag(Attributes.InputFlag.IGNCR));
        attrs.setControlChar(Attributes.ControlChar.VINTR, 7);
        System.out.println("ctrl=" + attrs.getControlChar(Attributes.ControlChar.VINTR));
        LineReader reader = LineReaderBuilder.builder().terminal(term).appName("parity").build();
        reader.option(LineReader.Option.HISTORY_IGNORE_DUPS, true);
        String line = reader.readLine("> ");
        System.out.println("line=" + line);
        System.out.println("hist=" + reader.getHistory().size() + ":" + reader.getHistory().get(0));
        System.out.println("opt=" + reader.isSet(LineReader.Option.HISTORY_IGNORE_DUPS));
        System.out.println("prompt=" + out.toString("UTF-8").startsWith("> "));
        System.out.println("parsed=" + reader.getParsedLine().word());
        term.close();
    }
}

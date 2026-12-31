import java.io.StringReader;
import java.io.StringWriter;
import org.apache.commons.csv.CSVFormat;
import org.apache.commons.csv.CSVParser;
import org.apache.commons.csv.CSVPrinter;
import org.apache.commons.csv.CSVRecord;

public class CommonsCSVProbe {
    public static void main(String[] args) throws Exception {
        CSVFormat format = CSVFormat.DEFAULT.builder().setHeader("id", "name").build();
        CSVParser parser = new CSVParser(new StringReader("1,alpha\n2,beta\n"), format);
        int total = 0;
        for (CSVRecord rec : parser) { total += Integer.parseInt(rec.get("id")); }
        StringWriter sw = new StringWriter();
        try (CSVPrinter printer = new CSVPrinter(sw, CSVFormat.DEFAULT)) {
            printer.printRecord("x", 42);
            printer.printRecord("y", "z");
        }
        parser.close();
        System.out.println(total + ":" + sw.toString().replace("\r\n", "|"));
    }
}

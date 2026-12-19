import java.text.Collator;
import java.util.Locale;
public class Main {
    public static void main(String[] args) {
        Collator c = Collator.getInstance(Locale.forLanguageTag("de"));
        System.out.println(c.compare("\u00e4", "a") > 0);
    }
}

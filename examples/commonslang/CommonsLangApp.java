import org.apache.commons.lang3.ArrayUtils;
import org.apache.commons.lang3.StringUtils;
import org.apache.commons.lang3.math.NumberUtils;
import org.apache.commons.lang3.time.DateUtils;

import java.util.Date;

public class CommonsLangApp {
    public static void main(String[] args) {
        String text = StringUtils.capitalize("hello world");
        String joined = StringUtils.join(new String[]{"a", "b", "c"}, ",");
        String[] parts = StringUtils.split("a,b,c", ',');
        boolean blank = StringUtils.isBlank(" ");
        String[] padded = ArrayUtils.add(new String[]{"x"}, "y");
        int n = NumberUtils.toInt("42", 0);
        Date day = DateUtils.addDays(new Date(0L), 1);
        System.out.println("text=" + text);
        System.out.println("joined=" + joined);
        System.out.println("parts=" + parts.length + ":" + String.join("|", parts));
        System.out.println("blank=" + blank + ",pad=" + padded.length + ",n=" + n + ",day=" + day.getTime());
    }
}

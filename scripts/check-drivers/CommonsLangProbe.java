import org.apache.commons.lang3.ArrayUtils;
import org.apache.commons.lang3.StringUtils;
import org.apache.commons.lang3.math.NumberUtils;
import org.apache.commons.lang3.time.DateUtils;

public class CommonsLangProbe {
    public static void main(String[] args) {
        String text = StringUtils.capitalize("hello world");
        String joined = StringUtils.join(new String[]{"a", "b", "c"}, ",");
        String[] parts = StringUtils.split("a,b,c", ',');
        boolean blank = StringUtils.isBlank(" ");
        String[] padded = ArrayUtils.add(new String[]{"x"}, "y");
        int n = NumberUtils.toInt("42", 0);
        java.util.Date now = new java.util.Date(0L);
        java.util.Date day = DateUtils.addDays(now, 1);
        System.out.println(text + joined + parts.length + blank + padded.length + n + day.getTime());
    }
}

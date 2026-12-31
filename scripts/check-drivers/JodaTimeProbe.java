import org.joda.time.DateTime;
import org.joda.time.DateTimeZone;
import org.joda.time.Period;
import org.joda.time.format.DateTimeFormat;
import org.joda.time.format.DateTimeFormatter;

public class JodaTimeProbe {
    public static void main(String[] args) {
        DateTime dt = new DateTime(2020, 1, 2, 3, 4, 5, DateTimeZone.UTC);
        DateTime later = dt.plus(Period.days(3).plusHours(2));
        DateTimeFormatter fmt = DateTimeFormat.forPattern("yyyy-MM-dd HH:mm");
        System.out.println(fmt.print(later) + ":" + later.getDayOfWeek() + ":" + dt.dayOfYear().get());
    }
}

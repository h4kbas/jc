// ZonedDateTimeBasics.java covers ZoneId/ZoneOffset (fixed offsets and UTC) and
// ZonedDateTime construction from date/time, LocalDateTime, Instant, plus
// conversions, withZoneSameInstant and plusDays/Hours/Months.
import java.time.Instant;
import java.time.LocalDate;
import java.time.LocalDateTime;
import java.time.LocalTime;
import java.time.ZoneId;
import java.time.ZoneOffset;
import java.time.ZonedDateTime;

public class ZonedDateTimeBasics {
  public static void main(String[] a) {
    ZoneId plus2 = ZoneId.of("+02:00");
    ZoneId utc = ZoneId.of("Z");
    System.out.println("plus2=" + plus2 + " utc=" + utc + " sysPresent=" + (ZoneId.systemDefault() != null)
        + " offset=" + ZoneOffset.UTC + " secs=" + ZoneOffset.UTC.getTotalSeconds());
    System.out.println("ofHours=" + ZoneOffset.ofHours(5) + " ofHM=" + ZoneOffset.ofHoursMinutes(-3, -30));

    ZonedDateTime z = ZonedDateTime.of(LocalDate.of(2024, 3, 10), LocalTime.of(23, 45, 30), plus2);
    System.out.println("z=" + z + " y=" + z.getYear() + " m=" + z.getMonthValue() + " d=" + z.getDayOfMonth()
        + " h=" + z.getHour() + " mi=" + z.getMinute() + " s=" + z.getSecond());
    System.out.println("ldt=" + z.toLocalDateTime() + " date=" + z.toLocalDate() + " time=" + z.toLocalTime());
    System.out.println("instant=" + z.toInstant() + " epoch=" + z.toEpochSecond()
        + " offset=" + z.getOffset() + " zone=" + z.getZone());

    System.out.println("utcSame=" + z.withZoneSameInstant(utc));
    System.out.println("fromInstant=" + ZonedDateTime.ofInstant(Instant.ofEpochSecond(1700000000L), plus2));
    System.out.println("atZone=" + LocalDateTime.of(2020, 1, 2, 3, 4).atZone(utc));
    System.out.println("instAtZone=" + Instant.ofEpochSecond(0).atZone(ZoneOffset.ofHours(1)));
    System.out.println("plus=" + z.plusDays(1) + " plusH=" + z.plusHours(2) + " plusM=" + z.plusMonths(1));
    System.out.println("monthEnd=" + LocalDateTime.of(2024, 1, 31, 12, 0).atZone(utc).plusMonths(1));
    System.out.println("done");
  }
}

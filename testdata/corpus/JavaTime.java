import java.time.Duration;
import java.time.Instant;
import java.time.LocalDate;
import java.time.LocalDateTime;
import java.time.LocalTime;
import java.time.Month;
import java.time.DayOfWeek;
import java.time.format.DateTimeFormatter;

// JavaTime.java covers the java.time subset: LocalDate, LocalTime,
// LocalDateTime, Instant, Duration, Month/DayOfWeek and DateTimeFormatter.
public class JavaTime {
  public static void main(String[] a) {
    LocalDate d = LocalDate.of(2021, 3, 15);
    System.out.println("d=" + d + " y=" + d.getYear() + " m=" + d.getMonthValue() + " day=" + d.getDayOfMonth());
    System.out.println("doy=" + d.getDayOfYear() + " dow=" + d.getDayOfWeek() + "/" + d.getDayOfWeek().getValue()
        + " month=" + d.getMonth() + "/" + d.getMonth().getValue() + " len=" + d.lengthOfMonth() + " leap=" + d.isLeapYear());
    System.out.println("plus=" + d.plusDays(20) + " " + d.plusMonths(11) + " " + d.plusYears(2)
        + " minus=" + d.minusDays(45) + " " + d.minusMonths(4));
    System.out.println("with=" + d.withYear(2024) + " " + d.withDayOfMonth(1) + " epoch=" + d.toEpochDay()
        + " ofEpoch=" + LocalDate.ofEpochDay(0));
    System.out.println("parse=" + LocalDate.parse("1999-12-31") + " cmp=" + d.compareTo(LocalDate.of(2020, 1, 1))
        + " before=" + d.isBefore(LocalDate.of(2020, 1, 1)) + " eq=" + d.isEqual(LocalDate.of(2021, 3, 15)));
    System.out.println("enum=" + (d.getMonth() == Month.MARCH) + " " + (d.getDayOfWeek() == DayOfWeek.MONDAY));

    LocalTime t = LocalTime.of(13, 45, 30, 123456789);
    System.out.println("t=" + t + " h=" + t.getHour() + " mi=" + t.getMinute() + " s=" + t.getSecond() + " n=" + t.getNano());
    System.out.println("tplus=" + LocalTime.of(23, 30).plusHours(2) + " " + LocalTime.of(10, 0).plusMinutes(90)
        + " nano=" + LocalTime.ofNanoOfDay(3600000000000L) + " parse=" + LocalTime.parse("08:05:04"));
    System.out.println("tcmp=" + t.compareTo(LocalTime.of(12, 0)) + " before=" + t.isBefore(LocalTime.of(12, 0))
        + " eq=" + t.equals(LocalTime.of(13, 45, 30, 123456789)));

    LocalDateTime dt = LocalDateTime.of(2021, 3, 15, 13, 45, 30);
    System.out.println("dt=" + dt + " date=" + dt.toLocalDate() + " time=" + dt.toLocalTime());
    System.out.println("dtplus=" + dt.plusHours(12).plusDays(1) + " minus=" + dt.minusHours(14)
        + " parse=" + LocalDateTime.parse("2020-01-02T03:04:05"));
    System.out.println("dtcmp=" + dt.isAfter(LocalDateTime.of(2020, 1, 1, 0, 0)) + " " + dt.getDayOfWeek());

    Instant i = Instant.ofEpochMilli(1700000000123L);
    System.out.println("i=" + i + " s=" + i.getEpochSecond() + " n=" + i.getNano() + " ms=" + i.toEpochMilli());
    System.out.println("ip=" + i.plusSeconds(60) + " " + i.minusMillis(500) + " parse=" + Instant.parse("1970-01-01T00:00:00Z"));
    System.out.println("icmp=" + i.isAfter(Instant.ofEpochSecond(0)) + " eq=" + i.equals(Instant.ofEpochMilli(1700000000123L)));

    Duration du = Duration.ofHours(1).plusMinutes(30).plusSeconds(15);
    System.out.println("dur=" + du + " s=" + du.getSeconds() + " ms=" + du.toMillis()
        + " zero=" + Duration.ZERO.isZero() + " neg=" + Duration.ofSeconds(-5).isNegative());
    System.out.println("dur2=" + Duration.ofMillis(1500) + " " + Duration.ofDays(2) + " cmp=" + du.compareTo(Duration.ofMinutes(90)));

    DateTimeFormatter f = DateTimeFormatter.ofPattern("yyyy-MM-dd HH:mm");
    System.out.println("fmt=" + dt.format(f) + " " + d.format(DateTimeFormatter.ISO_LOCAL_DATE)
        + " " + t.format(DateTimeFormatter.ISO_LOCAL_TIME)
        + " " + dt.format(DateTimeFormatter.ISO_LOCAL_DATE_TIME)
        + " " + DateTimeFormatter.ISO_INSTANT.format(i));
    System.out.println("fmt2=" + dt.format(DateTimeFormatter.ofPattern("dd/MM/yyyy E hh:mm a")));
  }
}

// ArraysSortBuiltins.java covers Arrays.sort over built-in Comparable types:
// String, boxed primitives, BigInteger/BigDecimal and java.time values.
import java.math.BigDecimal;
import java.math.BigInteger;
import java.time.DayOfWeek;
import java.time.Duration;
import java.time.Instant;
import java.time.LocalDate;
import java.time.LocalDateTime;
import java.time.LocalTime;
import java.time.Month;
import java.time.MonthDay;
import java.time.YearMonth;
import java.util.Arrays;

public class ArraysSortBuiltins {
  public static void main(String[] a) {
    String[] words = {"pear", "fig", "apple", "kiwi", "apple"};
    Arrays.sort(words);
    System.out.println("strings=" + Arrays.toString(words));

    Integer[] ints = {5, -2, 9, 0, 5};
    Arrays.sort(ints);
    System.out.println("ints=" + Arrays.toString(ints));

    Double[] doubles = {2.5, Double.NaN, -0.0, 0.0, 1.25};
    Arrays.sort(doubles);
    System.out.println("doubles=" + Arrays.toString(doubles));

    BigInteger[] bigs = {
      new BigInteger("123456789012345678901234567890"),
      new BigInteger("-987654321098765432109876543210"),
      new BigInteger("42")
    };
    Arrays.sort(bigs);
    System.out.println("bigints=" + Arrays.toString(bigs));

    BigDecimal[] decs = {
      new BigDecimal("10.25"), new BigDecimal("-3.5"), new BigDecimal("1.00"), new BigDecimal("1.0")
    };
    Arrays.sort(decs);
    System.out.println("bigdecs=" + Arrays.toString(decs));

    LocalDate[] dates = {
      LocalDate.of(2024, 2, 29), LocalDate.of(2023, 12, 31), LocalDate.of(2024, 1, 1)
    };
    Arrays.sort(dates);
    System.out.println("dates=" + Arrays.toString(dates));

    LocalTime[] times = {
      LocalTime.of(12, 0), LocalTime.of(6, 30, 15), LocalTime.of(23, 59, 59)
    };
    Arrays.sort(times);
    System.out.println("times=" + Arrays.toString(times));

    LocalDateTime[] dateTimes = {
      LocalDateTime.of(2024, 2, 29, 12, 0),
      LocalDateTime.of(2024, 1, 1, 0, 0),
      LocalDateTime.of(2024, 2, 29, 6, 0)
    };
    Arrays.sort(dateTimes);
    System.out.println("dateTimes=" + Arrays.toString(dateTimes));

    Instant[] instants = {
      Instant.ofEpochSecond(20, 5), Instant.ofEpochSecond(10, 9), Instant.ofEpochSecond(20, 1)
    };
    Arrays.sort(instants);
    System.out.println("instants=" + Arrays.toString(instants));

    Duration[] durations = {
      Duration.ofSeconds(30), Duration.ofMillis(500), Duration.ofSeconds(-2)
    };
    Arrays.sort(durations);
    System.out.println("durations=" + Arrays.toString(durations));

    Month[] months = {Month.MARCH, Month.JANUARY, Month.DECEMBER};
    Arrays.sort(months);
    System.out.println("months=" + Arrays.toString(months));

    DayOfWeek[] days = {DayOfWeek.WEDNESDAY, DayOfWeek.MONDAY, DayOfWeek.SUNDAY};
    Arrays.sort(days);
    System.out.println("days=" + Arrays.toString(days));

    YearMonth[] yearMonths = {
      YearMonth.of(2024, 2), YearMonth.of(2023, 12), YearMonth.of(2024, 1)
    };
    Arrays.sort(yearMonths);
    System.out.println("yearMonths=" + Arrays.toString(yearMonths));

    MonthDay[] monthDays = {
      MonthDay.of(2, 29), MonthDay.of(1, 31), MonthDay.of(2, 1)
    };
    Arrays.sort(monthDays);
    System.out.println("monthDays=" + Arrays.toString(monthDays));
  }
}

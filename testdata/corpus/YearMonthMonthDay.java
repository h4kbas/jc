// YearMonthMonthDay.java covers java.time.YearMonth and MonthDay: construction
// (including Month enum overloads), lengths, leap years, plus/minus, atDay/
// atYear, comparisons and toString.
import java.time.LocalDate;
import java.time.Month;
import java.time.MonthDay;
import java.time.YearMonth;

public class YearMonthMonthDay {
  public static void main(String[] a) {
    YearMonth ym = YearMonth.of(2024, 2);
    System.out.println("ym=" + ym + " year=" + ym.getYear() + " month=" + ym.getMonthValue()
        + " enum=" + ym.getMonth() + " len=" + ym.lengthOfMonth() + " leap=" + ym.isLeapYear());
    System.out.println("end=" + ym.atEndOfMonth() + " day10=" + ym.atDay(10)
        + " plus=" + ym.plusMonths(11) + " minus=" + ym.minusYears(3)
        + " plusm=" + ym.plusMonths(25));
    YearMonth other = YearMonth.of(2023, 12);
    System.out.println("before=" + other.isBefore(ym) + " after=" + other.isAfter(ym)
        + " cmp=" + other.compareTo(ym) + " eq=" + YearMonth.of(2024, 2).compareTo(ym));

    MonthDay md = MonthDay.of(2, 29);
    System.out.println("md=" + md + " m=" + md.getMonthValue() + " d=" + md.getDayOfMonth()
        + " enum=" + md.getMonth());
    System.out.println("at2020=" + md.atYear(2020) + " at2021=" + md.atYear(2021)
        + " valid2020=" + md.isValidYear(2020) + " valid2021=" + md.isValidYear(2021));
    System.out.println("cmp=" + MonthDay.of(2, 29).compareTo(MonthDay.of(3, 1))
        + " neg=" + MonthDay.of(3, 1).compareTo(md));
    System.out.println("june=" + MonthDay.of(Month.JUNE, 15).toString());
    System.out.println("done");
  }
}

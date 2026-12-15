// PeriodMath.java covers java.time.Period arithmetic: of/ofYears/ofDays,
// between (month-end clamping), normalized, plus/minus/negated/multipliedBy,
// isZero/isNegative, toString and LocalDate plus/minus(Period).
import java.time.LocalDate;
import java.time.Period;

public class PeriodMath {
  public static void main(String[] a) {
    Period p = Period.of(1, 2, 3);
    System.out.println("p=" + p + " y=" + p.getYears() + " m=" + p.getMonths() + " d=" + p.getDays());
    System.out.println("zero=" + Period.ZERO + " isZero=" + Period.ZERO.isZero()
        + " neg=" + p.negated() + " mul=" + p.multipliedBy(2));
    System.out.println("plus=" + p.plus(Period.of(0, 11, 30)) + " minus=" + p.minus(Period.of(0, 1, 5)));
    System.out.println("norm=" + Period.of(0, 25, 4).normalized()
        + " negflag=" + Period.of(-1, 0, 0).isNegative());

    LocalDate d = LocalDate.of(2019, 1, 31);
    System.out.println("between=" + Period.between(d, LocalDate.of(2019, 3, 1)));
    System.out.println("between2=" + Period.between(LocalDate.of(2020, 2, 29), LocalDate.of(2021, 3, 1)));
    System.out.println("backwards=" + Period.between(LocalDate.of(2021, 3, 1), LocalDate.of(2020, 2, 29)));
    System.out.println("add=" + d.plus(Period.of(1, 1, 1)) + " sub=" + d.minus(Period.of(0, 2, 1)));
    System.out.println("leap=" + LocalDate.of(2020, 2, 29).plus(Period.ofYears(1)));
    System.out.println("eq=" + Period.of(0, 12, 0).normalized() + " days=" + Period.ofDays(45));
    System.out.println("done");
  }
}

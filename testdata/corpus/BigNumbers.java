import java.math.BigDecimal;
import java.math.BigInteger;
import java.math.RoundingMode;

// BigNumbers.java covers W4 arithmetic on BigInteger/BigDecimal: exact
// integer math, scaled decimals, rounding modes and overflow detection.
public class BigNumbers {
    public static void main(String[] args) {
        BigInteger a = new BigInteger("123456789012345678901234567890");
        BigInteger b = new BigInteger("-987654321098765432109876543210");
        System.out.println("add=" + a.add(b));
        System.out.println("sub=" + a.subtract(b));
        System.out.println("mul=" + new BigInteger("123456789").multiply(new BigInteger("987654321")));
        System.out.println("div=" + a.divide(new BigInteger("1000")));
        System.out.println("div7=" + a.divide(new BigInteger("7")));
        System.out.println("rem=" + a.remainder(new BigInteger("7"))
                + " mod=" + a.mod(new BigInteger("7")));
        System.out.println("cmp=" + a.compareTo(b) + " signum=" + b.signum()
                + " abs=" + b.abs() + " negate=" + a.negate());

        BigDecimal p = new BigDecimal("10.25");
        BigDecimal q = new BigDecimal("3.5");
        System.out.println("sum=" + p.add(q) + " diff=" + p.subtract(q) + " product=" + p.multiply(q));
        System.out.println("div=" + p.divide(q, 4, RoundingMode.HALF_UP));
        System.out.println("exact=" + new BigDecimal("1").divide(new BigDecimal("8")));
        System.out.println("third=" + new BigDecimal("1").divide(new BigDecimal("3"), 2, RoundingMode.DOWN));
        System.out.println("ceil=" + new BigDecimal("1").divide(new BigDecimal("3"), RoundingMode.UP));
        System.out.println("half=" + new BigDecimal("2.5").setScale(0, RoundingMode.HALF_UP)
                + " even=" + new BigDecimal("2.5").setScale(0, RoundingMode.HALF_EVEN)
                + " negHalf=" + new BigDecimal("-2.5").setScale(0, RoundingMode.HALF_UP));
        System.out.println("scale=" + p.scale() + " up=" + p.setScale(4) + " down="
                + p.setScale(1, RoundingMode.HALF_UP));
        System.out.println("eq=" + new BigDecimal("1.0").equals(new BigDecimal("1.00"))
                + " cmp=" + new BigDecimal("1.0").compareTo(new BigDecimal("1.00")));
        System.out.println("valueOf=" + BigDecimal.valueOf(12345L) + " " + BigDecimal.valueOf(0.5));
        System.out.println("toBigInt=" + new BigDecimal("-42.99").toBigInteger()
                + " long=" + new BigDecimal("7.9").longValue());

        try {
            System.out.println("overflow=" + Math.addExact(Integer.MAX_VALUE, 1));
        } catch (ArithmeticException e) {
            System.out.println("overflow caught");
        }
        try {
            System.out.println("exactDivide=" + new BigDecimal("1").divide(new BigDecimal("3")));
        } catch (ArithmeticException e) {
            System.out.println("non-terminating caught");
        }
    }
}

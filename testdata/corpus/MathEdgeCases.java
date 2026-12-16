// release: 17
import java.math.BigDecimal;
import java.math.BigInteger;
import java.math.MathContext;
import java.math.RoundingMode;

// MathEdgeCases.java covers W4 java.math edge cases: BigInteger parsing and
// radix conversion, modular arithmetic/inverses, bit operations, BigDecimal
// MathContext rounding, precision/ulp/pow/sqrt/divideAndRemainder.
public class MathEdgeCases {
    static void printBI(String k, BigInteger v) { System.out.println(k + "=" + v); }
    static void printBD(String k, BigDecimal v) { System.out.println(k + "=" + v); }
    static void printMsg(String k, String v) { System.out.println(k + "=" + v); }

    static String bytes(BigInteger v) {
        byte[] b = v.toByteArray();
        StringBuilder sb = new StringBuilder();
        for (int i = 0; i < b.length; i++) {
            if (i > 0) sb.append(',');
            sb.append(b[i]);
        }
        return sb.toString();
    }

    public static void main(String[] args) {
        // BigInteger parse/format/base conversion
        printBI("biParsePlus", new BigInteger("+00123"));
        printBI("biParseRadix", new BigInteger("-ff", 16));
        printBI("biParse36", new BigInteger("zz", 36));
        printMsg("biToString16", new BigInteger("-255").toString(16));
        printMsg("biToString2", new BigInteger("255").toString(2));
        printMsg("biToString1", new BigInteger("10").toString(1));
        printBI("biValueOf", BigInteger.valueOf(Long.MIN_VALUE));
        printBI("biFromBytes", new BigInteger(new byte[]{(byte) 0x80, 0}));
        printBI("biFromSignBytes", new BigInteger(-1, new byte[]{(byte) 0x80, 0}));
        printBI("biFromSignZero", new BigInteger(0, new byte[]{0, 0}));
        printMsg("biBytesNeg", bytes(new BigInteger("-129")));
        printMsg("biBytesNeg128", bytes(new BigInteger("-128")));
        printMsg("biBytesNeg1", bytes(new BigInteger("-1")));
        printMsg("biBytesPos", bytes(new BigInteger("128")));
        printMsg("biBytesZero", bytes(BigInteger.ZERO));
        printMsg("biConstants", (BigInteger.ZERO == BigInteger.ZERO) + " "
                + (BigInteger.TWO == BigInteger.TWO) + " " + BigInteger.TWO);

        // BigInteger modPow/modInverse/gcd/pow/divideAndRemainder
        printBI("biModPow", new BigInteger("2").modPow(new BigInteger("10"), new BigInteger("1000")));
        printBI("biModPowNeg", new BigInteger("-2").modPow(new BigInteger("3"), new BigInteger("5")));
        printBI("biModPow0", new BigInteger("2").modPow(BigInteger.ZERO, BigInteger.valueOf(7)));
        printBI("biModPow1", new BigInteger("2").modPow(BigInteger.ZERO, BigInteger.ONE));
        printBI("biModInv", new BigInteger("3").modInverse(new BigInteger("11")));
        printBI("biModInvNeg", new BigInteger("-3").modInverse(new BigInteger("11")));
        printBI("biGcd", new BigInteger("-12").gcd(new BigInteger("18")));
        printBI("biGcd0", BigInteger.ZERO.gcd(BigInteger.ZERO));
        printBI("biPow", new BigInteger("123456789").pow(3));
        BigInteger[] qr = new BigInteger("-12345678901234567890").divideAndRemainder(new BigInteger("7"));
        printBI("biDivRem", qr[0]);
        printBI("biDivRem2", qr[1]);
        printMsg("biShort", BigInteger.valueOf(1234567890123L).shortValue() + " "
                + BigInteger.valueOf(1234567890123L).byteValue());
        printMsg("biExact", new BigInteger("127").byteValueExact() + " "
                + new BigInteger("-128").byteValueExact() + " "
                + new BigInteger("32767").shortValueExact() + " "
                + new BigInteger("-32768").shortValueExact());
        try { new BigInteger("128").byteValueExact(); }
        catch (ArithmeticException e) { System.out.println("biByteExact=caught"); }
        try { new BigInteger("32768").shortValueExact(); }
        catch (ArithmeticException e) { System.out.println("biShortExact=caught"); }
        try { new BigInteger("4294967296").byteValueExact(); }
        catch (ArithmeticException e) { System.out.println("biByteExactWrap=caught"); }
        try { new BigInteger("4294967296").shortValueExact(); }
        catch (ArithmeticException e) { System.out.println("biShortExactWrap=caught"); }
        try { new BigInteger("2147483648").intValueExact(); }
        catch (ArithmeticException e) { System.out.println("biIntExact=caught"); }

        // BigInteger bit operations
        BigInteger neg5 = new BigInteger("-5");
        System.out.println("biBits=" + new BigInteger("-1").bitLength() + ","
                + new BigInteger("-8").bitLength() + ","
                + new BigInteger("-4").bitCount() + ","
                + new BigInteger("-4").getLowestSetBit());
        System.out.println("biTestBits=" + neg5.testBit(0) + "," + neg5.testBit(1)
                + "," + neg5.testBit(2));
        printBI("biShiftR", neg5.shiftRight(1));
        printBI("biShiftL", neg5.shiftLeft(2));
        printBI("biNot", new BigInteger("5").not());
        printBI("biNotNeg", neg5.not());
        printBI("biAnd", neg5.and(new BigInteger("3")));
        printBI("biOr", neg5.or(new BigInteger("3")));
        printBI("biXor", neg5.xor(new BigInteger("3")));
        printBI("biAndNot", neg5.andNot(new BigInteger("3")));
        printBI("biSetBit", neg5.setBit(1));
        printBI("biClearBit", neg5.clearBit(0));
        printBI("biFlipBit", neg5.flipBit(1));
        printMsg("biHashMap", "" + new BigInteger("12345678901234567890").hashCode());

        // BigDecimal parse/format/valueOf/constructors
        printBD("bdZeroScale", new BigDecimal("0.00"));
        printBD("bdZeroNeg", new BigDecimal("0E+3"));
        printBD("bdSci", new BigDecimal("1E-7"));
        printBD("bdPlainSci", new BigDecimal("1E+3"));
        printBD("bdPlain", new BigDecimal("1E+3"));
        printMsg("bdToPlain", new BigDecimal("1E+3").toPlainString());
        printMsg("bdToEng", new BigDecimal("12345E-8").toEngineeringString());
        printMsg("bdToEngZeroPos", new BigDecimal("0E+4").toEngineeringString());
        printMsg("bdToEngZero3", new BigDecimal("0E+3").toEngineeringString());
        printMsg("bdToEngZero2", new BigDecimal("0E+2").toEngineeringString());
        printMsg("bdToEngZeroNeg", new BigDecimal("0E-10").toEngineeringString());
        printMsg("bdToEngZeroNeg2", new BigDecimal("0E-11").toEngineeringString());
        printMsg("bdToEngZero12", new BigDecimal("0E-12").toEngineeringString());
        printMsg("bdToEngZeroPlain", new BigDecimal("0.00").toEngineeringString());
        printBD("bdValueOf", BigDecimal.valueOf(12345L, 2));
        printBD("bdValueOfD", BigDecimal.valueOf(0.1));
        printBD("bdNewD", new BigDecimal(0.1));
        printBD("bdFromBI", new BigDecimal(new BigInteger("123"), 3));
        printBD("bdFromBIMC", new BigDecimal(new BigInteger("12345"), 3, new MathContext(2)));
        printBD("bdStrip", new BigDecimal("1.2300").stripTrailingZeros());
        printBD("bdStrip0", new BigDecimal("0.00").stripTrailingZeros());
        printBD("bdStrip100", new BigDecimal("100").stripTrailingZeros());
        printBD("bdMoveL", new BigDecimal("123.45").movePointLeft(2));
        printBD("bdMoveR", new BigDecimal("123.45").movePointRight(5));
        printBD("bdScalePow", new BigDecimal("123.45").scaleByPowerOfTen(2));
        printMsg("bdUnscaled", "" + new BigDecimal("12.300").unscaledValue());
        System.out.println("bdMeta=" + new BigDecimal("100.0").precision() + ","
                + new BigDecimal("0.000").precision() + ","
                + new BigDecimal("1.23").ulp() + ","
                + new BigDecimal("0.00").ulp() + ","
                + new BigDecimal("1E+3").ulp());

        // BigDecimal MathContext arithmetic and rounding
        MathContext mc2 = new MathContext(2, RoundingMode.HALF_UP);
        MathContext mc3 = new MathContext("precision=3 roundingMode=HALF_EVEN");
        printMsg("mc", MathContext.DECIMAL32 + " | " + MathContext.DECIMAL64 + " | "
                + MathContext.DECIMAL128 + " | " + MathContext.UNLIMITED);
        printMsg("mcPrivate", mc3.getPrecision() + "," + mc3.getRoundingMode()
                + "," + (new MathContext(7, RoundingMode.HALF_EVEN).equals(MathContext.DECIMAL32)));
        printBD("bdRound1", new BigDecimal("1.2345").round(new MathContext(3, RoundingMode.HALF_EVEN)));
        printBD("bdRound2", new BigDecimal("123.45").round(new MathContext(2)));
        printBD("bdRound3", new BigDecimal("0.001234").round(new MathContext(2)));
        printBD("bdRound4", new BigDecimal("0.000900").round(new MathContext(2)));
        printBD("bdRound5", new BigDecimal("500").round(new MathContext(1)));
        printBD("bdRoundNeg", new BigDecimal("-1.25").round(new MathContext(2, RoundingMode.HALF_UP)));
        printBD("bdRoundCeil", new BigDecimal("-1.25").round(new MathContext(2, RoundingMode.CEILING)));
        printBD("bdRoundFloor", new BigDecimal("-1.25").round(new MathContext(2, RoundingMode.FLOOR)));
        printBD("bdAddMC", new BigDecimal("1.23").add(new BigDecimal("4.567"), mc2));
        printBD("bdSubMC", new BigDecimal("1.23").subtract(new BigDecimal("4.567"), mc2));
        printBD("bdMulMC", new BigDecimal("1234").multiply(new BigDecimal("5678"), new MathContext(4)));
        printBD("bdPlusMC", new BigDecimal("1.2300").plus(mc2));
        printBD("bdNegMC", new BigDecimal("-1.2300").negate(mc2));
        printBD("bdAbsMC", new BigDecimal("-1.2300").abs(mc2));
        printBD("bdSetScaleNeg", new BigDecimal("123.45").setScale(-1, RoundingMode.HALF_UP));

        // BigDecimal divide family / divideAndRemainder
        printBD("bdDivExact1", new BigDecimal("1.00").divide(new BigDecimal("2")));
        printBD("bdDivExact2", new BigDecimal("1.0").divide(new BigDecimal("8")));
        printBD("bdDivExact3", new BigDecimal("1").divide(new BigDecimal("0.5")));
        printBD("bdDivExact0", new BigDecimal("0.00").divide(new BigDecimal("2")));
        printBD("bdDivMC1", new BigDecimal("1").divide(new BigDecimal("3"), new MathContext(5)));
        printBD("bdDivMC2", new BigDecimal("125.45").divide(new BigDecimal("10"), new MathContext(3)));
        printBD("bdDivMC3", new BigDecimal("125.45").divide(new BigDecimal("10"), new MathContext(2)));
        printBD("bdDivScale", new BigDecimal("10.25").divide(new BigDecimal("3.5"), 4, RoundingMode.HALF_UP));
        printBD("bdDivRM", new BigDecimal("1").divide(new BigDecimal("3"), RoundingMode.UP));
        printBD("bdDivInt1", new BigDecimal("1.00").divideToIntegralValue(new BigDecimal("0.3")));
        printBD("bdDivInt2", new BigDecimal("1.00").divideToIntegralValue(new BigDecimal("0.003")));
        printBD("bdDivInt3", new BigDecimal("125.45").divideToIntegralValue(new BigDecimal("10"), mc3));
        printBD("bdDivInt4", new BigDecimal("123.45").divideToIntegralValue(new BigDecimal("10"), new MathContext(5)));
        printBD("bdRem1", new BigDecimal("1.00").remainder(new BigDecimal("0.3")));
        printBD("bdRem2", new BigDecimal("-5.5").remainder(new BigDecimal("2")));
        printBD("bdRemMC", new BigDecimal("125.45").remainder(new BigDecimal("10"), new MathContext(2)));
        BigDecimal[] bqr = new BigDecimal("125.45").divideAndRemainder(new BigDecimal("10"), mc3);
        printBD("bdDivRem1", bqr[0]);
        printBD("bdDivRem2", bqr[1]);

        // BigDecimal pow/sqrt
        printBD("bdPow0", new BigDecimal("1.20").pow(0));
        printBD("bdPow2", new BigDecimal("1.20").pow(2));
        printBD("bdPowMC", new BigDecimal("1.20").pow(2, new MathContext(2)));
        printBD("bdPowMC5", new BigDecimal("1.20").pow(5, new MathContext(3, RoundingMode.HALF_EVEN)));
        printBD("bdPowMCNeg5", new BigDecimal("-1.20").pow(5, new MathContext(3, RoundingMode.HALF_EVEN)));
        printBD("bdPowMCNegExp", new BigDecimal("2").pow(-3, new MathContext(5)));
        printBD("bdSqrt2", new BigDecimal("2").sqrt(new MathContext(10)));
        printBD("bdSqrt3down", new BigDecimal("3").sqrt(new MathContext(5, RoundingMode.DOWN)));
        printBD("bdSqrt4", new BigDecimal("4.00").sqrt(new MathContext(5)));
        printBD("bdSqrtZero", new BigDecimal("0.00").sqrt(new MathContext(5)));
        printBD("bdSqrtZeroNeg", new BigDecimal("0E+3").sqrt(new MathContext(5)));
        printBD("bdSqrtSmall", new BigDecimal("1E-10").sqrt(new MathContext(5)));
        printBD("bdSqrtExact", new BigDecimal("2.25").sqrt(MathContext.UNLIMITED));
        printBD("bdSqrt200", new BigDecimal("200").sqrt(new MathContext(5)));

        // conversion and exact methods
        printMsg("bdConvert", new BigDecimal("-42.99").toBigInteger() + " "
                + new BigDecimal("123.00").toBigIntegerExact() + " "
                + new BigDecimal("7.9").longValue() + " "
                + new BigDecimal("123.45").doubleValue() + " "
                + new BigDecimal("0.1").floatValue());
        printMsg("bdHash", new BigDecimal("123.4500").hashCode() + " "
                + new BigDecimal("0.00").hashCode());
        printMsg("bdExactOk", new BigDecimal("-128").byteValueExact() + " "
                + new BigDecimal("32767").shortValueExact() + " "
                + new BigDecimal("-2147483648").intValueExact());
        try { new BigDecimal("128").byteValueExact(); }
        catch (ArithmeticException e) { System.out.println("bdByteExact=caught"); }
        try { new BigDecimal("32768").shortValueExact(); }
        catch (ArithmeticException e) { System.out.println("bdShortExact=caught"); }
        try { new BigDecimal("18446744073709551616").intValueExact(); }
        catch (ArithmeticException e) { System.out.println("bdIntExactWrap=caught"); }
        try { new BigDecimal("18446744073709551616").shortValueExact(); }
        catch (ArithmeticException e) { System.out.println("bdShortExactWrap=caught"); }
        try { new BigDecimal("18446744073709551616").byteValueExact(); }
        catch (ArithmeticException e) { System.out.println("bdByteExactWrap=caught"); }

        // errors
        try { new BigInteger("12z"); } catch (NumberFormatException e) { System.out.println("biBadParse=caught"); }
        try { new BigInteger("1", 37); } catch (NumberFormatException e) { System.out.println("biBadRadix=caught"); }
        try { new BigInteger("10").modInverse(new BigInteger("11")).add(BigInteger.ONE).modInverse(BigInteger.ZERO); }
        catch (ArithmeticException e) { System.out.println("biBadMod=caught"); }
        try { new BigInteger("2").modInverse(new BigInteger("4")); }
        catch (ArithmeticException e) { System.out.println("biNoInv=caught"); }
        try { new BigDecimal("1").divide(new BigDecimal("3")); }
        catch (ArithmeticException e) { System.out.println("bdNonTerm=caught"); }
        try { new BigDecimal("1.2300").round(new MathContext(2, RoundingMode.UNNECESSARY)); }
        catch (ArithmeticException e) { System.out.println("bdNecessary=caught"); }
        try { new BigDecimal("123456").divideToIntegralValue(new BigDecimal("1"), new MathContext(2)); }
        catch (ArithmeticException e) { System.out.println("bdDivImpossible=caught"); }
        try { new BigDecimal("-1").sqrt(new MathContext(5)); }
        catch (ArithmeticException e) { System.out.println("bdSqrtNeg=caught"); }
        try { new BigInteger("1").testBit(-1); }
        catch (ArithmeticException e) { System.out.println("biNegBit=caught"); }
        try { new MathContext("precision=9"); }
        catch (IllegalArgumentException e) { System.out.println("mcBadString=caught"); }
        try { new MathContext(5, (RoundingMode) null); }
        catch (NullPointerException e) { System.out.println("mcNullMode=caught"); }
    }
}

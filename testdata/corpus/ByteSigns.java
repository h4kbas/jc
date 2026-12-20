import java.lang.reflect.Array;
import java.util.Arrays;

public class ByteSigns {
    static byte field = (byte) 0xCA;

    static byte returnByte() {
        return (byte) 0x80;
    }

    public static void main(String[] args) {
        byte[] a = {1, (byte) 0xCA, (byte) 0x80, (byte) 0xFF, 0x7F, 0};
        System.out.println("literal=" + new byte[]{1, (byte) 0xCA}[1]);
        System.out.println("equal=" + (a[1] == (byte) 0xCA) + "," + (a[2] == (byte) 0x80)
                + "," + (a[2] == -128) + "," + (a[3] == -1));
        System.out.println("values=" + a[1] + "," + a[2] + "," + a[3] + "," + a[4]);
        System.out.println("widen=" + (int) a[1] + "," + (long) a[2] + "," + (int) a[3]);
        for (byte b : a) {
            System.out.print(b + " ");
        }
        System.out.println();
        byte local = (byte) 0xFF;
        System.out.println("local=" + local + "," + (local == -1));
        System.out.println("field=" + field + "," + returnByte());

        Byte boxed = a[1];
        System.out.println("box=" + boxed.byteValue() + "," + boxed.intValue() + "," + boxed);
        System.out.println("boxEq=" + boxed.equals((byte) 0xCA)
                + "," + Byte.valueOf((byte) 0xCA).equals(boxed)
                + "," + boxed.equals(Byte.valueOf((byte) 0x80)));
        System.out.println("boxHash=" + boxed.hashCode() + ","
                + Byte.valueOf((byte) 0xCA).hashCode());
        System.out.println("boxCtor=" + new Byte((byte) 0x80).byteValue()
                + "," + new Byte((byte) 0x80).toString());
        System.out.println("parse=" + Byte.parseByte("-128") + ","
                + Byte.parseByte("-54"));

        System.out.println("arrays=" + Arrays.toString(a) + ","
                + Arrays.hashCode(new byte[]{(byte) 0xCA, (byte) 0x80})
                + "," + Arrays.equals(new byte[]{(byte) 0xCA}, new byte[]{-54}));
        byte[] sorted = {(byte) 0x7F, (byte) 0x80, (byte) 0xCA, 1, (byte) 0xFF};
        Arrays.sort(sorted);
        System.out.println("sorted=" + Arrays.toString(sorted));
        System.out.println("binary=" + Arrays.binarySearch(sorted, (byte) 0xCA)
                + "," + Arrays.binarySearch(sorted, (byte) 1));

        Object got = Array.get(a, 1);
        System.out.println("reflectGet=" + got + "," + got.getClass().getSimpleName()
                + "," + got.equals(Byte.valueOf((byte) 0xCA)));
        System.out.println("reflectPrim=" + Array.getByte(a, 1)
                + "," + Array.getInt(a, 2) + "," + Array.getLong(a, 3));
        byte[] reflected = new byte[3];
        Array.setByte(reflected, 0, (byte) 0xCA);
        Array.set(reflected, 1, Byte.valueOf((byte) 0x80));
        Array.set(reflected, 2, Byte.valueOf((byte) 0xFF));
        System.out.println("reflectSet=" + reflected[0] + "," + reflected[1] + ","
                + reflected[2] + "," + Arrays.toString(reflected));
    }
}

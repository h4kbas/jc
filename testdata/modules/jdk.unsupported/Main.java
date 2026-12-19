import java.lang.reflect.Field;
import sun.misc.Unsafe;
public class Main {
    public static void main(String[] args) throws Exception {
        Field f = Unsafe.class.getDeclaredField("theUnsafe");
        f.setAccessible(true);
        Unsafe u = (Unsafe) f.get(null);
        System.out.println(u.addressSize() > 0);
    }
}

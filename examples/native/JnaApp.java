import com.sun.jna.Library;
import com.sun.jna.Native;

public class JnaApp {
    public interface LibC extends Library {
        int abs(int value);
        int atoi(String text);
        int getpagesize();
    }

    public static void main(String[] args) {
        LibC libc = Native.load("c", LibC.class);
        System.out.println("abs=" + libc.abs(-42));
        System.out.println("atoi=" + libc.atoi("1234"));
        System.out.println("pageSize=" + libc.getpagesize());
    }
}

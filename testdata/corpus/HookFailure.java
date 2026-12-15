// HookFailure.java verifies a throwing shutdown hook does not prevent later
// hooks from running or change the normal exit status.
public class HookFailure {
    static final Object lock = new Object();
    static boolean firstDone;

    public static void main(String[] args) {
        Runtime.getRuntime().addShutdownHook(new Thread(new Runnable() {
            public void run() {
                System.out.println("first");
                synchronized (lock) {
                    firstDone = true;
                    lock.notifyAll();
                }
                throw new RuntimeException("hook-boom");
            }
        }));
        Runtime.getRuntime().addShutdownHook(new Thread(new Runnable() {
            public void run() {
                synchronized (lock) {
                    while (!firstDone) {
                        try {
                            lock.wait();
                        } catch (InterruptedException e) {
                            return;
                        }
                    }
                }
                System.out.println("second");
            }
        }));
        System.out.println("main");
    }
}

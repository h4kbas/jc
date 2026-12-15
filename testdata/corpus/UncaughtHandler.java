// UncaughtHandler.java covers the default uncaught exception handler for
// worker and main threads, followed by shutdown hooks on main termination.
public class UncaughtHandler {
    static class Worker extends Thread {
        public void run() {
            throw new RuntimeException("worker-boom");
        }
    }

    public static void main(String[] args) throws Exception {
        Thread.setDefaultUncaughtExceptionHandler(new Thread.UncaughtExceptionHandler() {
            public void uncaughtException(Thread t, Throwable e) {
                System.out.println("caught:" + t.getName() + ":"
                    + e.getClass().getSimpleName() + ":" + e.getMessage());
            }
        });
        Runtime.getRuntime().addShutdownHook(new Thread(new Runnable() {
            public void run() { System.out.println("shutdown-after-uncaught"); }
        }));
        Thread w = new Worker();
        w.setName("worker-1");
        w.start();
        w.join();
        System.out.println("after-worker");
        throw new IllegalStateException("main-boom");
    }
}

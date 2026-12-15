// ShutdownHooks.java covers Runtime shutdown hook registration, removal,
// duplicate rejection and hooks running during normal program exit.
public class ShutdownHooks {
    static class Hook extends Thread {
        public void run() {
            System.out.println("sub-hook:" + getName());
        }
    }

    public static void main(String[] args) {
        Runtime r = Runtime.getRuntime();
        Thread removed = new Thread(new Runnable() {
            public void run() { System.out.println("removed-hook"); }
        });
        r.addShutdownHook(removed);
        System.out.println("removed=" + r.removeShutdownHook(removed));
        System.out.println("again=" + r.removeShutdownHook(removed));
        try {
            r.addShutdownHook(removed);
            r.addShutdownHook(removed);
        } catch (IllegalArgumentException e) {
            System.out.println("dup");
        }
        r.removeShutdownHook(removed);
        try {
            r.addShutdownHook(null);
        } catch (NullPointerException e) {
            System.out.println("null");
        }
        Thread.UncaughtExceptionHandler h = new Thread.UncaughtExceptionHandler() {
            public void uncaughtException(Thread t, Throwable e) {}
        };
        Thread.setDefaultUncaughtExceptionHandler(h);
        System.out.println("default-same=" + (Thread.getDefaultUncaughtExceptionHandler() == h));
        Thread.setDefaultUncaughtExceptionHandler(null);
        System.out.println("default-cleared=" + (Thread.getDefaultUncaughtExceptionHandler() == null));

        Thread hook = new Hook();
        hook.setName("exit-hook");
        r.addShutdownHook(hook);
        System.out.println("main-done");
    }
}

// ExitOrdering.java checks that System.exit stops execution, runs shutdown
// hooks before terminating and preserves the requested status code.
public class ExitOrdering {
    public static void main(String[] args) {
        Runtime.getRuntime().addShutdownHook(new Thread(new Runnable() {
            public void run() { System.out.println("hook-before-exit"); }
        }));
        System.out.println("start");
        System.exit(9);
        System.out.println("unreachable");
    }
}

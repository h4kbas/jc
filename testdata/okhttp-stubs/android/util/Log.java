package android.util;

/** Minimal Android Log stub for OkHttp's Android log bridge. */
public final class Log {
    private Log() {
    }

    public static boolean isLoggable(String tag, int level) {
        return false;
    }

    public static int println(int priority, String tag, String msg) {
        return 0;
    }

    public static String getStackTraceString(Throwable tr) {
        return tr == null ? "" : tr.toString();
    }
}

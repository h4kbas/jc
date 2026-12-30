package android.security;

/**
 * Minimal Android NetworkSecurityPolicy stub for running OkHttp tests on the
 * native runtime. The real API is supplied by Android on device.
 */
public class NetworkSecurityPolicy {
    private static final NetworkSecurityPolicy INSTANCE = new NetworkSecurityPolicy();

    public static NetworkSecurityPolicy getInstance() {
        return INSTANCE;
    }

    public boolean isCleartextTrafficPermitted() {
        return true;
    }

    public boolean isCleartextTrafficPermitted(String hostname) {
        return true;
    }
}

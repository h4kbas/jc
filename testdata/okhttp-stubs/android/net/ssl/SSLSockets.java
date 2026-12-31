package android.net.ssl;

import javax.net.ssl.SSLSocket;

/** Minimal Android SSLSockets stub for OkHttp tests. */
public class SSLSockets {
    public static boolean isSupportedSocket(SSLSocket socket) {
        return false;
    }

    public static void setUseSessionTickets(SSLSocket socket, boolean useSessionTickets) {
    }
}

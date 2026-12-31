import org.slf4j.Logger;
import org.slf4j.LoggerFactory;

public class Slf4jApp {
    public static void main(String[] args) {
        Logger log = LoggerFactory.getLogger(Slf4jApp.class);
        log.info("hello {}", "jc");
        log.debug("hidden");
        System.out.println("factory=" + LoggerFactory.getILoggerFactory().getClass().getName());
        System.out.println("logger=" + log.getName());
        System.out.println("enabled=" + log.isInfoEnabled() + ":" + log.isDebugEnabled());
    }
}

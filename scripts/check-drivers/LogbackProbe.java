import org.slf4j.Logger;
import org.slf4j.LoggerFactory;

public class LogbackProbe {
    public static void main(String[] args) {
        Logger log = LoggerFactory.getLogger(LogbackProbe.class);
        log.info("hello {}", "jc");
        System.out.println(log.isInfoEnabled() + ":" + log.getName());
    }
}

import org.slf4j.Logger;
import org.slf4j.LoggerFactory;

public class Slf4jSimpleProbe {
    public static void main(String[] args) {
        Logger log = LoggerFactory.getLogger(Slf4jSimpleProbe.class);
        log.info("hello {}", "jc");
        System.out.println(log.isInfoEnabled() + ":" + log.getName());
    }
}

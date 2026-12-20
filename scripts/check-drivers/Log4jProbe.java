import org.apache.logging.log4j.Level;
import org.apache.logging.log4j.LogManager;
import org.apache.logging.log4j.Logger;
import org.apache.logging.log4j.core.LoggerContext;
import org.apache.logging.log4j.core.config.Configuration;
import org.apache.logging.log4j.core.layout.PatternLayout;

public class Log4jProbe {
    public static void main(String[] args) {
        Logger logger = LogManager.getLogger(Log4jProbe.class);
        logger.info("hello {}", "log4j");
        LoggerContext ctx = (LoggerContext) LogManager.getContext(false);
        Configuration config = ctx.getConfiguration();
        PatternLayout layout = PatternLayout.newBuilder().withPattern("%d %p %m%n").build();
        Level level = logger.getLevel();
        System.out.println(config.getName() + layout.getContentType() + level);
    }
}

import org.apache.logging.log4j.Level;
import org.apache.logging.log4j.LogManager;
import org.apache.logging.log4j.Logger;
import org.apache.logging.log4j.message.ParameterizedMessage;

public class Log4jApiProbe {
    public static void main(String[] args) {
        Logger logger = LogManager.getLogger(Log4jApiProbe.class);
        logger.info("hello {}", "log4j");
        ParameterizedMessage message = new ParameterizedMessage("value {}", 42);
        Level level = Level.INFO;
        System.out.println(message.getFormattedMessage() + level + logger.isInfoEnabled());
    }
}

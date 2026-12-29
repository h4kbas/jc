package org.apache.logging.log4j;
import org.apache.logging.log4j.spi.ExtendedLogger;
import org.apache.logging.log4j.spi.ExtendedLoggerWrapper;
public class LogManager {
  public static Logger getLogger(String name) {
    return new ExtendedLoggerWrapper(null, name, null);
  }
}

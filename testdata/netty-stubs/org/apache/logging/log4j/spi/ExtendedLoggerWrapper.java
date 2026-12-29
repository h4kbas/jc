package org.apache.logging.log4j.spi;
import org.apache.logging.log4j.Level;
import org.apache.logging.log4j.Logger;
import org.apache.logging.log4j.message.MessageFactory;
public class ExtendedLoggerWrapper implements ExtendedLogger {
  private final String name;
  public ExtendedLoggerWrapper(ExtendedLogger logger, String name, MessageFactory factory) { this.name = name; }
  public String getName() { return name; }
  public MessageFactory getMessageFactory() { return null; }
  public boolean isEnabled(Level level) { return false; }
  public void log(Level level, String msg) {}
  public void log(Level level, String msg, Object p1) {}
  public void log(Level level, String msg, Object p1, Object p2) {}
  public void log(Level level, String msg, Object... params) {}
  public void log(Level level, String msg, Throwable t) {}
  public void log(Level level, Throwable t) {}
  public void trace(String msg) {}
  public void trace(String msg, Object p1) {}
  public void trace(String msg, Object p1, Object p2) {}
  public void trace(String msg, Object... params) {}
  public void trace(String msg, Throwable t) {}
  public void trace(Throwable t) {}
  public void debug(String msg) {}
  public void debug(String msg, Object p1) {}
  public void debug(String msg, Object p1, Object p2) {}
  public void debug(String msg, Object... params) {}
  public void debug(String msg, Throwable t) {}
  public void debug(Throwable t) {}
  public void info(String msg) {}
  public void info(String msg, Object p1) {}
  public void info(String msg, Object p1, Object p2) {}
  public void info(String msg, Object... params) {}
  public void info(String msg, Throwable t) {}
  public void info(Throwable t) {}
  public void warn(String msg) {}
  public void warn(String msg, Object p1) {}
  public void warn(String msg, Object p1, Object p2) {}
  public void warn(String msg, Object... params) {}
  public void warn(String msg, Throwable t) {}
  public void warn(Throwable t) {}
  public void error(String msg) {}
  public void error(String msg, Object p1) {}
  public void error(String msg, Object p1, Object p2) {}
  public void error(String msg, Object... params) {}
  public void error(String msg, Throwable t) {}
  public void error(Throwable t) {}
  public boolean isTraceEnabled() { return false; }
  public boolean isDebugEnabled() { return false; }
  public boolean isInfoEnabled() { return false; }
  public boolean isWarnEnabled() { return false; }
  public boolean isErrorEnabled() { return false; }
}

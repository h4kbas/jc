package org.apache.log4j;
public class Logger {
  private final String name;
  public Logger(String name) { this.name = name; }
  public static Logger getLogger(String name) { return new Logger(name); }
  public String getName() { return name; }
  public boolean isDebugEnabled() { return false; }
  public boolean isInfoEnabled() { return false; }
  public boolean isTraceEnabled() { return false; }
  public boolean isEnabledFor(Priority p) { return false; }
  public void log(String msg, Priority p, Object o, Throwable t) {}
}

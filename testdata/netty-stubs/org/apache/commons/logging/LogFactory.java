package org.apache.commons.logging;
public class LogFactory {
  public static Log getLog(String name) {
    return new Log() {
      public boolean isTraceEnabled() { return false; }
      public void trace(Object m) {}
      public void trace(Object m, Throwable t) {}
      public boolean isDebugEnabled() { return false; }
      public void debug(Object m) {}
      public void debug(Object m, Throwable t) {}
      public boolean isInfoEnabled() { return false; }
      public void info(Object m) {}
      public void info(Object m, Throwable t) {}
      public boolean isWarnEnabled() { return false; }
      public void warn(Object m) {}
      public void warn(Object m, Throwable t) {}
      public boolean isErrorEnabled() { return false; }
      public void error(Object m) {}
      public void error(Object m, Throwable t) {}
    };
  }
}

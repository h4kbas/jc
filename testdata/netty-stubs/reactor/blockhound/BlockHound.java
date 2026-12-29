package reactor.blockhound;
public class BlockHound {
  public static class Builder {
    public Builder allowBlockingCallsInside(String className, String methodName) { return this; }
    public Builder nonBlockingThreadPredicate(java.util.function.Function<Thread, Boolean> predicate) { return this; }
  }
}

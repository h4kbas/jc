import java.lang.reflect.InvocationHandler;
import java.lang.reflect.Method;
import java.lang.reflect.Proxy;

// ProxyBasics.java covers java.lang.reflect.Proxy: interface handlers,
// argument boxing, primitive returns, isProxyClass and getInvocationHandler.
public class ProxyBasics {
  interface Greeter {
    String greet(String name);
    int answer();
  }

  interface Counter {
    int add(int a, int b);
  }

  public static void main(String[] a) throws Exception {
    InvocationHandler handler = new InvocationHandler() {
      public Object invoke(Object proxy, Method method, Object[] args) {
        System.out.println("call=" + method.getName());
        if (method.getName().equals("greet")) return "hello " + args[0];
        if (method.getName().equals("answer")) return 42;
        int x = (Integer) args[0];
        int y = (Integer) args[1];
        return x + y;
      }
    };
    Object p = Proxy.newProxyInstance(ProxyBasics.class.getClassLoader(),
        new Class<?>[]{Greeter.class, Counter.class}, handler);
    Greeter g = (Greeter) p;
    Counter c = (Counter) p;
    System.out.println("greet=" + g.greet("world"));
    System.out.println("answer=" + g.answer());
    System.out.println("add=" + c.add(19, 23));
    System.out.println("proxy=" + Proxy.isProxyClass(p.getClass()));
    System.out.println("handler=" + (Proxy.getInvocationHandler(p) == handler));

    Greeter lambdaBacked = new Greeter() {
      public String greet(String name) { return "y:" + name; }
      public int answer() { return 7; }
    };
    System.out.println("plain=" + lambdaBacked.greet("x") + lambdaBacked.answer());
  }
}

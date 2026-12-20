import netscape.javascript.JSException;
import netscape.javascript.JSObject;
import java.util.LinkedHashMap;
import java.util.Map;

public class Main {
    static class Bridge extends JSObject {
        final Map<String, Object> members = new LinkedHashMap<>();
        public Object call(String name, Object... args) { return name + ":" + args.length; }
        public Object eval(String script) { return "eval:" + script; }
        public Object getMember(String name) { return members.get(name); }
        public void setMember(String name, Object value) { members.put(name, value); }
        public void removeMember(String name) { members.remove(name); }
        public Object getSlot(int index) { return "slot" + index; }
        public void setSlot(int index, Object value) { members.put("#" + index, value); }
    }
    public static void main(String[] args) {
        Bridge b = new Bridge();
        b.setMember("x", 7);
        JSObject ref = b;
        System.out.println("member=" + ref.getMember("x") + " eval=" + ref.eval("1+2")
            + " call=" + ref.call("f", 1, 2) + " slot=" + ref.getSlot(3));
        b.setSlot(1, "s");
        b.removeMember("x");
        System.out.println("slot=" + ref.getSlot(1) + " removed=" + (ref.getMember("x") == null));
        JSException ex = new JSException("oops");
        System.out.println("name=" + JSObject.class.getName() + " ex=" + ex.getMessage()
            + " runtime=" + (ex instanceof RuntimeException));
    }
}

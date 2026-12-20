import javax.script.*;
import java.io.Reader;
import java.util.Arrays;
import java.util.List;

public class Main {
    static class Fac implements ScriptEngineFactory {
        public String getEngineName() { return "probe"; }
        public String getEngineVersion() { return "1.0"; }
        public List<String> getExtensions() { return Arrays.asList("p"); }
        public List<String> getMimeTypes() { return Arrays.asList("text/x-probe"); }
        public List<String> getNames() { return Arrays.asList("probe"); }
        public String getLanguageName() { return "ProbeLang"; }
        public String getLanguageVersion() { return "2"; }
        public Object getParameter(String key) { return key.equals("key") ? "val" : null; }
        public String getMethodCallSyntax(String obj, String m, String... args) { return obj + "." + m; }
        public String getOutputStatement(String toDisplay) { return "print " + toDisplay; }
        public String getProgram(String... statements) { return String.join(";", statements); }
        public ScriptEngine getScriptEngine() { return new Eng(this); }
    }
    static class Eng extends AbstractScriptEngine {
        final Fac f;
        Eng(Fac f) { this.f = f; }
        public Object eval(String s, ScriptContext c) throws ScriptException {
            if (s.equals("boom")) throw new ScriptException("bad", "x.js", 2, 3);
            put("last", s);
            return s.toUpperCase();
        }
        public Object eval(Reader r, ScriptContext c) throws ScriptException { return "reader"; }
        public ScriptEngineFactory getFactory() { return f; }
        public Bindings createBindings() { Bindings b = new SimpleBindings(); b.put("created", "yes"); return b; }
    }
    public static void main(String[] args) throws Exception {
        ScriptEngineManager m = new ScriptEngineManager();
        System.out.println("factories=" + m.getEngineFactories().size());
        Fac f = new Fac();
        m.registerEngineName("probe", f);
        m.registerEngineExtension("p", f);
        m.registerEngineMimeType("text/x-probe", f);
        ScriptEngine e = m.getEngineByName("probe");
        System.out.println("found=" + (e != null) + " ext=" + (m.getEngineByExtension("p") != null)
            + " mime=" + (m.getEngineByMimeType("text/x-probe") != null));
        System.out.println("eval=" + e.eval("hi"));
        e.put("x", "y");
        System.out.println("get=" + e.get("x") + " bindings=" + e.getBindings(ScriptContext.ENGINE_SCOPE).get("x"));
        Bindings b = e.createBindings();
        b.put("k", 1);
        System.out.println("bindings=" + b.get("k") + " size=" + b.size());
        try { e.eval("boom"); } catch (ScriptException ex) {
            System.out.println("ex=" + ex.getMessage() + ":" + ex.getFileName() + ":" + ex.getLineNumber());
        }
        SimpleScriptContext c = new SimpleScriptContext();
        c.setAttribute("a", "b", ScriptContext.ENGINE_SCOPE);
        System.out.println("ctx=" + c.getAttribute("a") + ":" + c.getAttributesScope("a") + ":" + c.getScopes());
        System.out.println("constants=" + ScriptEngine.NAME + ":" + ScriptContext.GLOBAL_SCOPE);
    }
}

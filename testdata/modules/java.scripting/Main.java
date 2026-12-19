import javax.script.ScriptEngineManager;
public class Main {
    public static void main(String[] args) {
        System.out.println(new ScriptEngineManager().getEngineFactories().size());
    }
}

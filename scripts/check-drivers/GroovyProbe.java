import groovy.lang.Binding;
import groovy.lang.GroovyShell;
import groovy.lang.Script;

public class GroovyProbe {
    public static void main(String[] args) {
        Binding binding = new Binding();
        binding.setVariable("name", "jc");
        GroovyShell shell = new GroovyShell(binding);
        Object result = shell.evaluate("def greet(n) { 'hello ' + n }; greet(name)");
        Script script = shell.parse("return 40 + 2");
        System.out.println(result + ":" + script.run());
    }
}

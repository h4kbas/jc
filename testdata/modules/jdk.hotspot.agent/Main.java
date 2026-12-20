import sun.jvm.hotspot.HotSpotAgent;
import sun.jvm.hotspot.tools.Tool;
import sun.jvm.hotspot.runtime.VM;
import java.lang.management.ManagementFactory;

public class Main {
    static class ProbeTool extends Tool {
        boolean ran;
        public String getName() { return "probe"; }
        public void run() {
            ran = true;
            System.out.println("run=" + ran);
        }
    }
    public static void main(String[] args) {
        System.out.println("modes=" + HotSpotAgent.PROCESS_MODE + ":"
            + HotSpotAgent.CORE_FILE_MODE + ":" + HotSpotAgent.REMOTE_MODE);
        HotSpotAgent agent = new HotSpotAgent();
        String name = ManagementFactory.getRuntimeMXBean().getName();
        int at = name.indexOf('@');
        int pid = Integer.parseInt(at > 0 ? name.substring(0, at) : name);
        agent.attach(pid);
        System.out.println("attached=" + agent.getStartupMode()
            + ":" + (agent.getDebugger() == null)
            + ":" + (agent.getTypeDataBase() == null));
        System.out.println("detach=" + agent.detach());
        ProbeTool tool = new ProbeTool();
        tool.start();
        System.out.println("name=" + tool.getName());
        VM vm = VM.getVM();
        System.out.println("vm=" + vm.getAddressSize() + ":" + vm.getOopSize() + ":" + vm.isLP64());
    }
}

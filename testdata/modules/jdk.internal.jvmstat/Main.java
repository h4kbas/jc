import sun.jvmstat.monitor.*;
import sun.jvmstat.monitor.event.*;
import java.util.Set;

public class Main {
    public static void main(String[] args) throws Exception {
        HostIdentifier hi = new HostIdentifier("localhost");
        System.out.println("host=" + hi.getHost());
        VmIdentifier vmid = new VmIdentifier("123");
        System.out.println("id=" + vmid.getLocalVmId());
        MonitoredHost host = MonitoredHost.getMonitoredHost(hi);
        Set<Integer> pids = host.activeVms();
        int pid = pids.iterator().next();
        System.out.println("active=" + pids.contains(pid));
        MonitoredVm vm = host.getMonitoredVm(new VmIdentifier(String.valueOf(pid)));
        Monitor up = vm.findByName("sun.rt.uptime");
        System.out.println("uptime=" + (up instanceof LongMonitor && ((LongMonitor) up).longValue() >= 0));
        StringMonitor ver = (StringMonitor) vm.findByName("java.property.java.version");
        System.out.println("version=" + (ver.stringValue().length() > 0));
        System.out.println("pattern=" + (vm.findByPattern("sun.rt.*").size() > 0));
        System.out.println("attach=" + MonitoredVmUtil.isAttachable(vm));
        System.out.println("cmd=" + (MonitoredVmUtil.commandLine(vm).length() > 0));
        VmEvent ev = new VmEvent(vm);
        System.out.println("event=" + (ev.getMonitoredVm() == vm));
        host.detach(vm);
    }
}

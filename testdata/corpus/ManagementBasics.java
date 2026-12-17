import java.lang.management.*;
import javax.management.*;
import javax.management.remote.*;
import java.util.*;

// ManagementBasics.java covers platform MXBeans, MBeanServer, ObjectName,
// metadata, DynamicMBean/StandardMBean and notifications.
public class ManagementBasics {
  public interface GreeterMBean { String getName(); void setName(String n); int add(int a, int b); }
  public static class Greeter implements GreeterMBean, NotificationBroadcaster, MBeanRegistration {
    String name = "hello"; boolean pre, post;
    List<NotificationListener> listeners = new ArrayList<NotificationListener>();
    List<Object> filters = new ArrayList<Object>();
    List<Object> handbacks = new ArrayList<Object>();
    public String getName() { return name; }
    public void setName(String n) { name = n; }
    public int add(int a, int b) { return a + b; }
    public void addNotificationListener(NotificationListener l, NotificationFilter f, Object h) { listeners.add(l); filters.add(f); handbacks.add(h); }
    public void removeNotificationListener(NotificationListener l) {}
    public MBeanNotificationInfo[] getNotificationInfo() { return new MBeanNotificationInfo[]{new MBeanNotificationInfo(new String[]{"greeter.changed"}, "Greeter", "change")}; }
    public ObjectName preRegister(MBeanServer s, ObjectName n) { pre = true; return n; }
    public void postRegister(Boolean ok) { post = ok.booleanValue(); }
    public void preDeregister() {}
    public void postDeregister() {}
  }
  static class Dynamic extends NotificationBroadcasterSupport implements DynamicMBean {
    int value = 3;
    public Object getAttribute(String n) throws AttributeNotFoundException {
      if (n.equals("Value")) return Integer.valueOf(value); throw new AttributeNotFoundException(n);
    }
    public void setAttribute(Attribute a) throws AttributeNotFoundException {
      if (a.getName().equals("Value")) { value = ((Integer)a.getValue()).intValue(); return; } throw new AttributeNotFoundException(a.getName());
    }
    public AttributeList getAttributes(String[] ns) {
      AttributeList out = new AttributeList();
      for (int i = 0; i < ns.length; i++) try { out.add(new Attribute(ns[i], getAttribute(ns[i]))); } catch (Exception e) {}
      return out;
    }
    public AttributeList setAttributes(AttributeList in) {
      AttributeList out = new AttributeList();
      for (int i = 0; i < in.size(); i++) { Attribute a = (Attribute) in.get(i); try { setAttribute(a); out.add(a); } catch (Exception e) {} }
      return out;
    }
    public Object invoke(String op, Object[] args, String[] sig) {
      if (op.equals("echo")) return "echo:" + args[0];
      if (op.equals("bump")) { value++; return Integer.valueOf(value); }
      return null;
    }
    public MBeanInfo getMBeanInfo() {
      return new MBeanInfo("ManagementBasics$Dynamic", "dyn",
        new MBeanAttributeInfo[]{new MBeanAttributeInfo("Value", "value", "int", true, true, false)},
        new MBeanConstructorInfo[0],
        new MBeanOperationInfo[]{
          new MBeanOperationInfo("echo", "echo", new MBeanParameterInfo[]{new MBeanParameterInfo("arg", "java.lang.String", "arg")}, "java.lang.String", MBeanOperationInfo.ACTION),
          new MBeanOperationInfo("bump", "bump", new MBeanParameterInfo[0], "int", MBeanOperationInfo.ACTION)},
        new MBeanNotificationInfo[]{new MBeanNotificationInfo(new String[]{"dyn.tick"}, "Dyn", "tick")});
    }
  }
  static class MyQuery implements QueryExp {
    MBeanServer server; int sets;
    public boolean apply(ObjectName n) { return server != null && n.getDomain().equals("mgmt"); }
    public void setMBeanServer(MBeanServer s) { server = s; sets++; }
  }
  public static void main(String[] args) throws Exception {
    RuntimeMXBean rt = ManagementFactory.getRuntimeMXBean();
    System.out.println("rt=" + rt.getName().contains("@") + ":" + (rt.getVmName() != null)
        + ":" + (rt.getUptime() >= 0) + ":" + (rt.getStartTime() > 0)
        + ":" + (rt.getInputArguments() != null) + ":" + (rt.getSystemProperties() != null));
    MemoryMXBean mem = ManagementFactory.getMemoryMXBean();
    MemoryUsage heap = mem.getHeapMemoryUsage(), nonheap = mem.getNonHeapMemoryUsage();
    System.out.println("mem=" + (heap.getUsed() >= 0) + ":" + (heap.getCommitted() >= heap.getUsed())
        + ":" + (nonheap.getCommitted() >= nonheap.getUsed()) + ":" + (mem.getObjectPendingFinalizationCount() >= 0));
    mem.setVerbose(true);
    System.out.println("verbose=" + mem.isVerbose());
    mem.setVerbose(false);
    System.out.println("types=" + MemoryType.HEAP + ":" + MemoryType.NON_HEAP + ":" + MemoryType.HEAP.name()
        + ":" + MemoryType.HEAP.ordinal() + ":" + MemoryType.valueOf("NON_HEAP").ordinal() + ":" + MemoryType.values().length);
    List<MemoryPoolMXBean> pools = ManagementFactory.getMemoryPoolMXBeans();
    boolean pok = pools.size() > 0;
    for (int i = 0; i < pools.size(); i++) {
      MemoryPoolMXBean p = pools.get(i);
      if (p.getName() == null || p.getType() == null || p.getUsage() == null || p.getPeakUsage() == null || p.getMemoryManagerNames().length == 0) pok = false;
    }
    System.out.println("pools=" + pok + ":" + (ManagementFactory.getMemoryManagerMXBeans().size() > 0));
    MemoryPoolMXBean firstPool = pools.get(0); firstPool.setUsageThreshold(12345L);
    System.out.println("poolthr=" + firstPool.getUsageThreshold() + ":" + firstPool.isUsageThresholdSupported() + ":" + firstPool.isValid());
    List<GarbageCollectorMXBean> gcs = ManagementFactory.getGarbageCollectorMXBeans();
    GarbageCollectorMXBean gc = gcs.get(0);
    System.out.println("gc=" + (gcs.size() > 0) + ":" + (gc.getName() != null) + ":" + (gc.getCollectionCount() >= 0)
        + ":" + (gc.getCollectionTime() >= 0) + ":" + (gc.getMemoryPoolNames().length > 0));
    ThreadMXBean tm = ManagementFactory.getThreadMXBean(); Thread cur = Thread.currentThread();
    ThreadInfo ti = tm.getThreadInfo(cur.getId(), 4);
    System.out.println("threads=" + (tm.getThreadCount() > 0) + ":" + (tm.getDaemonThreadCount() >= 0)
        + ":" + (tm.getPeakThreadCount() >= tm.getThreadCount()) + ":" + (tm.getTotalStartedThreadCount() > 0));
    boolean hasId = false; long[] ids = tm.getAllThreadIds();
    for (int i = 0; i < ids.length; i++) if (ids[i] == cur.getId()) hasId = true;
    System.out.println("ids=" + hasId + ":" + (tm.getThreadInfo(ids) != null) + ":" + (tm.dumpAllThreads(false, false).length > 0));
    System.out.println("ti=" + (ti != null && ti.getThreadId() == cur.getId()) + ":" + ti.getThreadName() + ":" + ti.getThreadState()
        + ":" + (ti.getStackTrace().length > 0) + ":" + ti.getLockOwnerId() + ":" + ti.getLockedMonitors().length);
    System.out.println("state=" + cur.getState() + ":" + Thread.State.values().length + ":" + Thread.State.valueOf("WAITING").ordinal()
        + ":" + (tm.isThreadCpuTimeSupported() && tm.isThreadContentionMonitoringSupported()));
    tm.setThreadCpuTimeEnabled(true); tm.setThreadContentionMonitoringEnabled(true);
    System.out.println("tflags=" + tm.isThreadCpuTimeEnabled() + ":" + tm.isThreadContentionMonitoringEnabled() + ":" + (tm.getCurrentThreadCpuTime() >= 0));
    ClassLoadingMXBean cl = ManagementFactory.getClassLoadingMXBean(); cl.setVerbose(true);
    System.out.println("cl=" + (cl.getLoadedClassCount() > 0) + ":" + (cl.getTotalLoadedClassCount() >= cl.getLoadedClassCount())
        + ":" + (cl.getUnloadedClassCount() >= 0) + ":" + cl.isVerbose());
    cl.setVerbose(false);
    OperatingSystemMXBean os = ManagementFactory.getOperatingSystemMXBean();
    System.out.println("os=" + (os.getName() != null) + ":" + (os.getArch() != null) + ":" + (os.getAvailableProcessors() > 0) + ":" + (os.getVersion() != null));

    ObjectName n1 = new ObjectName("d:k2=v2,k1=v1"), n2 = new ObjectName("d:k1=v1,k2=v2");
    System.out.println("on=" + n1.getCanonicalName() + ":" + n1.getDomain() + ":" + n1.getKeyProperty("k1")
        + ":" + n1.getKeyPropertyList().get("k2") + ":" + n1.equals(n2) + ":" + n1.hashCode() + ":" + n1.isPattern());
    System.out.println("pat=" + new ObjectName("d:k1=v*").apply(n1) + ":" + new ObjectName("d:k1=v*,*").apply(n1)
        + ":" + new ObjectName("*:*").apply(n1) + ":" + new ObjectName("d:*").isPropertyListPattern());
    ObjectName quoted = new ObjectName("d:k1=\"a,b\"");
    System.out.println("quote=" + quoted.getKeyProperty("k1") + ":" + quoted.getCanonicalName() + ":" + ObjectName.quote("abc")
        + ":" + ObjectName.unquote("\"a\\nb\""));
    try { new ObjectName("bad"); System.out.println("malformed=no"); } catch (MalformedObjectNameException e) { System.out.println("malformed=yes"); }

    MBeanServer fs = MBeanServerFactory.createMBeanServer("tmp");
    int before = MBeanServerFactory.findMBeanServer(null).size();
    MBeanServerFactory.releaseMBeanServer(fs);
    int after = MBeanServerFactory.findMBeanServer(null).size();
    System.out.println("factory=" + (before > 0) + ":" + (after == before - 1));
    MBeanServer mbs = MBeanServerFactory.newMBeanServer("mgmt");
    System.out.println("mbs=" + mbs.getDefaultDomain() + ":" + mbs.isRegistered(MBeanServerDelegate.DELEGATE_NAME)
        + ":" + mbs.getAttribute(MBeanServerDelegate.DELEGATE_NAME, "SpecificationName"));
    final List<String> events = new ArrayList<String>();
    NotificationListener listener = new NotificationListener() {
      public void handleNotification(Notification n, Object h) { events.add(n.getType() + ":" + h + ":" + n.getSequenceNumber() + ":" + n.getMessage()); }
    };
    NotificationFilterSupport filter = new NotificationFilterSupport(); filter.enableType("greeter.changed");
    ObjectName gn = new ObjectName("mgmt:type=Greeter"); Greeter greeter = new Greeter();
    ObjectInstance gi = mbs.registerMBean(greeter, gn);
    mbs.addNotificationListener(gn, listener, filter, "hb");
    Notification good = new Notification("greeter.changed", greeter, 5L, "ok"), bad = new Notification("other", greeter, 6L, "no");
    for (int i = 0; i < greeter.listeners.size(); i++) {
      NotificationListener gl = greeter.listeners.get(i); NotificationFilter gf = (NotificationFilter) greeter.filters.get(i);
      if (gf == null || gf.isNotificationEnabled(good)) gl.handleNotification(good, greeter.handbacks.get(i));
      if (gf == null || gf.isNotificationEnabled(bad)) gl.handleNotification(bad, greeter.handbacks.get(i));
    }
    System.out.println("reg=" + gi.getObjectName().equals(gn) + ":" + gi.getClassName() + ":" + greeter.pre + ":" + greeter.post + ":" + greeter.listeners.size() + ":" + events);
    ObjectName dn = new ObjectName("mgmt:type=Dynamic"); Dynamic dyn = new Dynamic();
    mbs.registerMBean(dyn, dn); mbs.addNotificationListener(dn, listener, null, "dyn");
    Notification tick = new Notification("dyn.tick", dyn, 9L, "tick"); dyn.sendNotification(tick);
    System.out.println("dynEv=" + events);
    System.out.println("dyn=" + mbs.getAttribute(dn, "Value") + ":" + mbs.invoke(dn, "echo", new Object[]{"x"}, new String[]{"java.lang.String"})
        + ":" + mbs.invoke(dn, "bump", new Object[0], new String[0]) + ":" + mbs.invoke(dn, "echo", new Object[]{"y"}, new String[]{"java.lang.String"})
        + ":" + mbs.getObjectInstance(dn).getClassName());
    mbs.setAttribute(dn, new Attribute("Value", Integer.valueOf(42)));
    AttributeList gl = mbs.getAttributes(dn, new String[]{"Value", "Missing"});
    System.out.println("attrs=" + mbs.getAttribute(dn, "Value") + ":" + gl.size() + ":" + ((Attribute) gl.get(0)).getValue() + ":" + mbs.setAttributes(dn, gl).size());
    MBeanInfo di = mbs.getMBeanInfo(dn); List<String> an = new ArrayList<String>(), on = new ArrayList<String>();
    for (int i = 0; i < di.getAttributes().length; i++) an.add(di.getAttributes()[i].getName());
    for (int i = 0; i < di.getOperations().length; i++) on.add(di.getOperations()[i].getName());
    Collections.sort(on);
    System.out.println("dinfo=" + di.getClassName() + ":" + di.getAttributes().length + ":" + an + ":" + on + ":" + di.getNotifications().length + ":" + di.getNotifications()[0].getNotifTypes()[0]);
    MyQuery q = new MyQuery();
    System.out.println("query=" + mbs.queryNames(new ObjectName("mgmt:*"), q).size() + ":" + mbs.queryNames(new ObjectName("other:*"), null).size() + ":" + q.sets);
    ObjectName sn = new ObjectName("mgmt:type=Greeter"); mbs.unregisterMBean(sn);
    System.out.println("unreg=" + !mbs.isRegistered(sn));
    ObjectName stn = new ObjectName("mgmt:type=Std"); mbs.registerMBean(new StandardMBean(new Greeter(), GreeterMBean.class), stn);
    System.out.println("std=" + mbs.getAttribute(stn, "Name"));
    mbs.setAttribute(stn, new Attribute("Name", "world"));
    System.out.println("std2=" + mbs.getAttribute(stn, "Name") + ":" + mbs.invoke(stn, "add", new Object[]{Integer.valueOf(4), Integer.valueOf(5)}, new String[]{"int", "int"}));
    try { mbs.registerMBean(new StandardMBean(new Greeter(), GreeterMBean.class), stn); System.out.println("regdup=no"); }
    catch (InstanceAlreadyExistsException e) { System.out.println("regdup=" + e.getClass().getName() + ":" + e.getMessage()); }
    try { mbs.getAttribute(stn, "Nope"); System.out.println("attrmiss=no"); }
    catch (AttributeNotFoundException e) { System.out.println("attrmiss=" + e.getClass().getName() + ":" + e.getMessage()); }
    try { mbs.invoke(stn, "nope", new Object[0], new String[0]); System.out.println("opmiss=no"); }
    catch (ReflectionException e) { System.out.println("opmiss=" + e.getClass().getName() + ":" + e.getMessage()); }
    try { mbs.unregisterMBean(new ObjectName("mgmt:type=No")); System.out.println("nombean=no"); }
    catch (InstanceNotFoundException e) { System.out.println("nombean=" + e.getClass().getName() + ":" + e.getMessage()); }
    MBeanInfo si = mbs.getMBeanInfo(stn); Set<String> sattrs = new TreeSet<String>(), sops = new TreeSet<String>();
    for (int i = 0; i < si.getAttributes().length; i++) sattrs.add(si.getAttributes()[i].getName());
    for (int i = 0; i < si.getOperations().length; i++) sops.add(si.getOperations()[i].getName());
    System.out.println("smeta=" + si.getClassName() + ":" + sattrs + ":" + sops);
    MBeanAttributeInfo ai = new MBeanAttributeInfo("Value", "desc", "int", true, false, false);
    ImmutableDescriptor desc = new ImmutableDescriptor("a=1", "b=two");
    MBeanOperationInfo oi = new MBeanOperationInfo("doIt", "desc", new MBeanParameterInfo[]{new MBeanParameterInfo("x", "java.lang.String", "x")}, "java.lang.String", MBeanOperationInfo.INFO);
    MBeanInfo info = new MBeanInfo("C", "D", new MBeanAttributeInfo[]{ai}, new MBeanConstructorInfo[0], new MBeanOperationInfo[]{oi},
        new MBeanNotificationInfo[]{new MBeanNotificationInfo(new String[]{"t1"}, "N", "n")}, desc);
    System.out.println("meta=" + info.getAttributes()[0].getName() + ":" + info.getAttributes()[0].getType() + ":" + info.getAttributes()[0].isReadable()
        + ":" + info.getAttributes()[0].isWritable() + ":" + info.getOperations()[0].getName() + ":" + info.getOperations()[0].getReturnType()
        + ":" + info.getOperations()[0].getSignature()[0].getType() + ":" + info.getDescriptor().getFieldValue("a") + ":" + info.getDescriptor().getFieldNames().length);
    System.out.println("usage=" + new MemoryUsage(1, 2, 3, 4));
    try { new MemoryUsage(0, 5, 4, 5); System.out.println("muused=no"); }
    catch (IllegalArgumentException e) { System.out.println("muused=" + e.getClass().getName() + ":" + e.getMessage()); }
    try { new MemoryUsage(0, 1, 1, 0); System.out.println("mumax=no"); }
    catch (IllegalArgumentException e) { System.out.println("mumax=" + e.getClass().getName() + ":" + e.getMessage()); }
    try { new MemoryUsage(0, -1, 0, 0); System.out.println("muneg=no"); }
    catch (IllegalArgumentException e) { System.out.println("muneg=" + e.getClass().getName() + ":" + e.getMessage()); }
    try { new MemoryUsage(-2, 0, 0, 0); System.out.println("muinit=no"); }
    catch (IllegalArgumentException e) { System.out.println("muinit=" + e.getClass().getName() + ":" + e.getMessage()); }
    try { new ObjectName("d:k=v,k=v"); System.out.println("ondup=no"); }
    catch (MalformedObjectNameException e) { System.out.println("ondup=" + e.getClass().getName() + ":" + e.getMessage()); }
    JMXServiceURL url = new JMXServiceURL("service:jmx:rmi:///jndi/rmi://localhost:1099/jmxrmi");
    JMXServiceURL url2 = new JMXServiceURL("rmi", "localhost", 1099, "/jmxrmi");
    System.out.println("url=" + url.getProtocol() + ":" + url.getHost() + ":" + url.getPort() + ":" + url.getURLPath() + ":" + url + ":" + url2
        + ":" + url2.equals(new JMXServiceURL("service:jmx:rmi://localhost:1099/jmxrmi")));
    try { new JMXServiceURL("bad"); System.out.println("urlbad=no"); } catch (java.net.MalformedURLException e) { System.out.println("urlbad=yes"); }
    try { new JMXServiceURL("rmi", "host", -1, "/p"); System.out.println("urlneg=no"); }
    catch (java.net.MalformedURLException e) { System.out.println("urlneg=" + e.getClass().getName() + ":" + e.getMessage()); }
    try { new JMXServiceURL("service:jmx:rmi://host:-1/p"); System.out.println("urlstrneg=no"); }
    catch (java.net.MalformedURLException e) { System.out.println("urlstrneg=" + e.getClass().getName() + ":" + e.getMessage()); }
    System.out.println("done");
  }
}

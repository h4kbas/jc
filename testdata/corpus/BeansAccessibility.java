import java.beans.*;
import java.io.*;
import java.lang.reflect.*;
import java.util.*;
import javax.accessibility.*;
import org.xml.sax.InputSource;

public class BeansAccessibility {
  public static class Bean {
    private String name = "init";
    private int age;
    private String[] tags = new String[2];
    public Bean() {}
    public String getName(){ return name; }
    public void setName(String v){ name = v; }
    public int getAge(){ return age; }
    public void setAge(int v){ age = v; }
    public String getTag(int i){ return tags[i]; }
    public void setTag(int i, String v){ tags[i] = v; }
    public void addPropertyChangeListener(PropertyChangeListener l){}
    public void removePropertyChangeListener(PropertyChangeListener l){}
  }
  public static class CustomBean {
    private String title = "t";
    public CustomBean() {}
    public String getTitle(){ return title; }
    public void setTitle(String v){ title = v; }
  }
  public static class CustomBeanBeanInfo extends SimpleBeanInfo {
    public PropertyDescriptor[] getPropertyDescriptors() {
      try {
        PropertyDescriptor pd = new PropertyDescriptor("title", CustomBean.class);
        pd.setDisplayName("Title!");
        pd.setShortDescription("title desc");
        pd.setExpert(true);
        pd.setPreferred(true);
        pd.setBound(true);
        pd.setConstrained(true);
        pd.setValue("k", "v");
        return new PropertyDescriptor[]{pd};
      } catch (Exception e) { throw new RuntimeException(e); }
    }
    public int getDefaultPropertyIndex(){ return 0; }
  }
  public interface MyListener extends EventListener {
    void changed(PropertyChangeEvent e);
  }
  public static class Target {
    public String log = "";
    public void act(){ log = "act"; }
    public void setValue(String v){ log = "value:" + v; }
  }
  public static class MyEditor extends PropertyEditorSupport {
    public void setAsText(String s){ setValue("ED:" + s); }
  }
  public static class SaveBean {
    private String x = "old";
    public SaveBean() {}
    public String getX(){ return x; }
    public void setX(String v){ x = v; }
  }
  public static class MyContext extends AccessibleContext {
    public AccessibleRole getAccessibleRole(){ return AccessibleRole.PUSH_BUTTON; }
    public AccessibleStateSet getAccessibleStateSet(){
      AccessibleStateSet s = new AccessibleStateSet();
      s.add(AccessibleState.ENABLED);
      return s;
    }
    public int getAccessibleIndexInParent(){ return 2; }
    public int getAccessibleChildrenCount(){ return 1; }
    public Accessible getAccessibleChild(int i){ return null; }
    public Locale getLocale(){ return Locale.US; }
  }
  public static class MyLink extends AccessibleHyperlink {
    public boolean isValid(){ return true; }
    public int getAccessibleActionCount(){ return 1; }
    public boolean doAccessibleAction(int i){ return i == 0; }
    public String getAccessibleActionDescription(int i){ return "go"; }
    public Object getAccessibleActionObject(int i){ return "obj"; }
    public Object getAccessibleActionAnchor(int i){ return "anchor"; }
    public int getStartIndex(){ return 3; }
    public int getEndIndex(){ return 5; }
  }
  public static void main(String[] args) throws Exception {
    BeanInfo bi = Introspector.getBeanInfo(Bean.class);
    System.out.println("bean=" + bi.getBeanDescriptor().getName() + "|" +
        bi.getBeanDescriptor().getDisplayName() + "|" +
        bi.getBeanDescriptor().getShortDescription() + "|" +
        bi.getBeanDescriptor().getBeanClass().getSimpleName());
    List<String> plist = new ArrayList<>();
    for (PropertyDescriptor pd : bi.getPropertyDescriptors()) {
      String s = pd.getName() + "|" + pd.getDisplayName() + "|" +
          pd.getShortDescription() + "|" +
          (pd.getPropertyType() == null ? "null" : pd.getPropertyType().getName()) + "|" +
          (pd.getReadMethod() == null ? "null" : pd.getReadMethod().getName()) + "|" +
          (pd.getWriteMethod() == null ? "null" : pd.getWriteMethod().getName()) + "|" +
          pd.isBound() + "|" + pd.isConstrained() + "|" +
          (pd instanceof IndexedPropertyDescriptor);
      plist.add(s);
      if (pd instanceof IndexedPropertyDescriptor) {
        IndexedPropertyDescriptor ip = (IndexedPropertyDescriptor) pd;
        plist.add("idx:" + ip.getIndexedPropertyType().getName() + "|" +
            ip.getIndexedReadMethod().getName() + "|" +
            ip.getIndexedWriteMethod().getName());
      }
    }
    Collections.sort(plist);
    for (String s : plist) System.out.println("pd=" + s);
    for (EventSetDescriptor ed : bi.getEventSetDescriptors()) {
      System.out.println("ev=" + ed.getName() + "|" + ed.getListenerType().getName() +
          "|" + ed.getAddListenerMethod().getName() + "|" +
          ed.getRemoveListenerMethod().getName() + "|" +
          ed.getListenerMethods().length + "|" +
          ed.getListenerMethods()[0].getName() + "|" +
          ed.isInDefaultEventSet() + "|" + ed.isUnicast());
    }
    System.out.println("idx=" + bi.getDefaultPropertyIndex() + "|" + bi.getDefaultEventIndex());
    System.out.println("decap=" + Introspector.decapitalize("URL") + "|" +
        Introspector.decapitalize("Name") + "|" +
        Introspector.decapitalize("x") + "|" + Introspector.decapitalize(""));

    BeanInfo cbi = Introspector.getBeanInfo(CustomBean.class);
    PropertyDescriptor cpd = cbi.getPropertyDescriptors()[0];
    System.out.println("custom=" + cbi.getBeanDescriptor().getName() + "|" +
        cbi.getPropertyDescriptors().length + "|" + cpd.getName() + "|" +
        cpd.getDisplayName() + "|" + cpd.getShortDescription() + "|" +
        cpd.isExpert() + "|" + cpd.isPreferred() + "|" + cpd.isBound() + "|" +
        cpd.isConstrained() + "|" + cpd.getValue("k") + "|" +
        cbi.getDefaultPropertyIndex());

    PropertyChangeSupport pcs = new PropertyChangeSupport("src");
    final List<String> log = new ArrayList<>();
    PropertyChangeListener l1 = new PropertyChangeListener() {
      public void propertyChange(PropertyChangeEvent e) {
        log.add("L1:" + e.getPropertyName() + ":" + e.getOldValue() + "->" +
            e.getNewValue() + ":" + e.getSource());
      }
    };
    PropertyChangeListener l2 = new PropertyChangeListener() {
      public void propertyChange(PropertyChangeEvent e) {
        log.add("L2:" + e.getPropertyName());
      }
    };
    pcs.addPropertyChangeListener(l1);
    pcs.addPropertyChangeListener("x", l2);
    PropertyChangeListener[] all = pcs.getPropertyChangeListeners();
    PropertyChangeListener[] xs = pcs.getPropertyChangeListeners("x");
    System.out.println("lis=" + all.length + "|" + xs.length + "|" +
        pcs.hasListeners("x") + "|" + pcs.hasListeners("z") + "|" +
        (all[1] instanceof PropertyChangeListenerProxy) + "|" +
        ((PropertyChangeListenerProxy) all[1]).getPropertyName() + "|" +
        (((PropertyChangeListenerProxy) all[1]).getListener() == l2));
    pcs.firePropertyChange("x", 1, 2);
    pcs.firePropertyChange("x", 2, 2);
    pcs.firePropertyChange("q", null, null);
    pcs.fireIndexedPropertyChange("x", 1, "a", "b");
    for (String s : log) System.out.println("log=" + s);
    PropertyChangeEvent pe = new PropertyChangeEvent("src2", "p", "a", "b");
    IndexedPropertyChangeEvent ipe = new IndexedPropertyChangeEvent("src", "p", "a", "b", 3);
    System.out.println("ev=" + pe.getSource() + "|" + pe.getPropertyName() + "|" +
        pe.getOldValue() + "|" + pe.getNewValue() + "|" + pe.getPropagationId() + "|" +
        ipe.getIndex() + "|" + pe.toString());

    VetoableChangeSupport vcs = new VetoableChangeSupport("vs");
    VetoableChangeListener veto = new VetoableChangeListener() {
      public void vetoableChange(PropertyChangeEvent e) throws PropertyVetoException {
        if ("bad".equals(e.getNewValue())) throw new PropertyVetoException("no", e);
      }
    };
    vcs.addVetoableChangeListener(veto);
    vcs.fireVetoableChange("p", "ok", "good");
    try {
      vcs.fireVetoableChange("p", "good", "bad");
    } catch (PropertyVetoException e) {
      System.out.println("veto=" + e.getMessage() + "|" +
          e.getPropertyChangeEvent().getNewValue());
    }

    Target t = new Target();
    MyListener ml = (MyListener) EventHandler.create(MyListener.class, t, "act");
    ml.changed(new PropertyChangeEvent("s", "p", "a", "b"));
    System.out.println("eh1=" + t.log);
    PropertyChangeListener pl = (PropertyChangeListener) EventHandler.create(
        PropertyChangeListener.class, t, "setValue", "newValue");
    pl.propertyChange(new PropertyChangeEvent("s", "p", "a", "z"));
    System.out.println("eh2=" + t.log);

    MyEditor ed = new MyEditor();
    final List<String> elog = new ArrayList<>();
    ed.addPropertyChangeListener(new PropertyChangeListener() {
      public void propertyChange(PropertyChangeEvent e) { elog.add(String.valueOf(e.getNewValue())); }
    });
    ed.setAsText("abc");
    System.out.println("editor=" + ed.getValue() + "|" + ed.getAsText() + "|" +
        elog.size() + "|" + ed.isPaintable() + "|" + (ed.getTags() == null));
    PropertyEditorManager.registerEditor(String.class, MyEditor.class);
    PropertyEditor found = PropertyEditorManager.findEditor(String.class);
    System.out.println("found=" + found.getClass().getSimpleName() + "|" +
        (PropertyEditorManager.getEditorSearchPath().length > 0));

    Statement st = new Statement(t, "act", new Object[0]);
    st.execute();
    Expression ex = new Expression(t, "setValue", new Object[]{"expr"});
    System.out.println("expr=" + ex.getValue() + "|" + t.log);
    Expression ex2 = new Expression(t, "act", new Object[0]);
    ex2.setValue("preset");
    System.out.println("expr2=" + ex2.getValue());

    MyContext ctx = new MyContext();
    ctx.setAccessibleName("Btn");
    ctx.setAccessibleDescription("A button");
    AccessibleContext base = ctx;
    final List<String> alog = new ArrayList<>();
    base.addPropertyChangeListener(new PropertyChangeListener() {
      public void propertyChange(PropertyChangeEvent e) {
        alog.add(e.getPropertyName() + ":" + e.getOldValue() + "->" + e.getNewValue());
      }
    });
    base.firePropertyChange(AccessibleContext.ACCESSIBLE_NAME_PROPERTY, "Old", "New");
    base.firePropertyChange(AccessibleContext.ACCESSIBLE_NAME_PROPERTY, "New", "New");
    System.out.println("ctx=" + base.getAccessibleName() + "|" +
        base.getAccessibleDescription() + "|" + base.getAccessibleRole() + "|" +
        base.getAccessibleStateSet() + "|" + base.getAccessibleIndexInParent() + "|" +
        base.getAccessibleChildrenCount() + "|" + base.getAccessibleChild(0) + "|" +
        base.getLocale() + "|" + base.getAccessibleAction() + "|" +
        base.getAccessibleTable() + "|" + alog);

    AccessibleStateSet ss = new AccessibleStateSet(
        new AccessibleState[]{AccessibleState.ENABLED, AccessibleState.FOCUSABLE});
    System.out.println("ss=" + ss + "|" + ss.add(AccessibleState.ACTIVE) + "|" +
        ss.contains(AccessibleState.ENABLED) + "|" +
        ss.remove(AccessibleState.FOCUSABLE) + "|" + ss + "|" +
        new AccessibleStateSet());
    System.out.println("roles=" + AccessibleRole.ALERT + "|" +
        AccessibleRole.AWT_COMPONENT + "|" + AccessibleRole.PUSH_BUTTON + "|" +
        AccessibleRole.ALERT.toDisplayString(Locale.US));
    System.out.println("states=" + AccessibleState.ENABLED + "|" +
        AccessibleState.MULTI_LINE + "|" + AccessibleState.MANAGES_DESCENDANTS);
    AccessibleRelation ar = new AccessibleRelation(AccessibleRelation.LABEL_FOR, "lbl");
    AccessibleRelation ar2 = new AccessibleRelation("CHILD_NODE_OF", new Object[]{"a", "b"});
    AccessibleRelationSet rs = new AccessibleRelationSet(
        new AccessibleRelation[]{ar, ar2});
    System.out.println("rel=" + ar.getKey() + "|" + ar.getTarget()[0] + "|" + ar + "|" +
        rs + "|" + rs.size() + "|" + rs.contains(AccessibleRelation.LABEL_FOR) + "|" +
        rs.get("CHILD_NODE_OF").getTarget().length);
    AccessibleHyperlink hl = new MyLink();
    System.out.println("link=" + hl.isValid() + "|" + hl.getAccessibleActionCount() + "|" +
        hl.doAccessibleAction(0) + "|" + hl.getAccessibleActionDescription(0) + "|" +
        hl.getAccessibleActionObject(0) + "|" + hl.getAccessibleActionAnchor(0) + "|" +
        hl.getStartIndex() + "|" + hl.getEndIndex());
    AccessibleTextSequence seq = new AccessibleTextSequence(1, 3, "abc");
    System.out.println("seq=" + seq.startIndex + "|" + seq.endIndex + "|" + seq.text);
    java.awt.Point pt = new java.awt.Point(1, 2);
    java.awt.Rectangle rc = new java.awt.Rectangle(1, 2, 3, 4);
    java.awt.Dimension dm = new java.awt.Dimension(5, 6);
    System.out.println("geom=" + pt + "|" + rc + "|" + dm);

    ByteArrayOutputStream baos = new ByteArrayOutputStream();
    XMLEncoder enc = new XMLEncoder(baos);
    SaveBean save = new SaveBean();
    save.setX("changed");
    List<Object> shared = new ArrayList<>();
    shared.add(save);
    shared.add(save);
    shared.add(Integer.valueOf(7));
    enc.writeObject(shared);
    enc.close();
    String xml = baos.toString("UTF-8");
    System.out.println("xml=" + xml.contains("class=\"BeansAccessibility$SaveBean\"") + "|" +
        xml.contains("<string>changed</string>") + "|" +
        xml.contains("id=\"") + "|" + xml.contains("idref=\""));
    XMLDecoder dec = new XMLDecoder(new ByteArrayInputStream(xml.getBytes("UTF-8")));
    List<?> decoded = (List<?>) dec.readObject();
    dec.close();
    System.out.println("dec=" + decoded.size() + "|" +
        (decoded.get(0) == decoded.get(1)) + "|" +
        ((SaveBean) decoded.get(0)).getX() + "|" + decoded.get(2));

    String fixed = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>" +
        "<java version=\"1.8.0\" class=\"java.beans.XMLDecoder\">" +
        "<object class=\"BeansAccessibility$SaveBean\" id=\"b0\">" +
        "<void property=\"x\"><string>direct</string></void></object>" +
        "<object idref=\"b0\"/>" +
        "<array class=\"java.lang.String\" length=\"2\">" +
        "<void index=\"0\"><string>a</string></void>" +
        "<void index=\"1\"><string>b</string></void></array>" +
        "<class>java.lang.String</class>" +
        "<object class=\"java.lang.Integer\" method=\"valueOf\"><string>42</string></object>" +
        "</java>";
    XMLDecoder d2 = new XMLDecoder(new InputSource(new StringReader(fixed)));
    SaveBean sb = (SaveBean) d2.readObject();
    SaveBean sb2 = (SaveBean) d2.readObject();
    String[] sarr = (String[]) d2.readObject();
    Class<?> cl = (Class<?>) d2.readObject();
    Integer iv = (Integer) d2.readObject();
    d2.close();
    System.out.println("fixed=" + sb.getX() + "|" + (sb == sb2) + "|" +
        Arrays.toString(sarr) + "|" + cl.getName() + "|" + iv);

    final List<String> errs = new ArrayList<>();
    XMLDecoder bad = new XMLDecoder(
        new ByteArrayInputStream("<java><object class=\"NoSuchClass\"/></java>".getBytes()),
        null, new ExceptionListener() {
          public void exceptionThrown(Exception e) { errs.add(e.getClass().getSimpleName()); }
        });
    try {
      Object badObj = bad.readObject();
      System.out.println("bad=" + badObj + "|" + (errs.size() > 0));
    } catch (Exception e) {
      System.out.println("bad=" + e.getClass().getSimpleName() + "|" + (errs.size() > 0));
    }
    Beans.setDesignTime(true);
    boolean designTime = Beans.isDesignTime();
    Beans.setDesignTime(false);
    Beans.setGuiAvailable(true);
    boolean guiAvailable = Beans.isGuiAvailable();
    Beans.setGuiAvailable(false);
    System.out.println("beans=" + designTime + "|" + Beans.isDesignTime() + "|" +
        guiAvailable + "|" + Beans.isGuiAvailable() + "|" +
        (Beans.getInstanceOf(save, SaveBean.class) == save) + "|" +
        (Beans.getInstanceOf(save, String.class) == null));
  }
}

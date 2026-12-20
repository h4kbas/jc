// release: 8
import java.util.prefs.*;
import java.util.*;
import java.io.*;

public class PrefsBasics {
  static final List<String> events = Collections.synchronizedList(new ArrayList<String>());
  static class PCL implements PreferenceChangeListener {
    public void preferenceChange(PreferenceChangeEvent e) {
      events.add("pcl=" + e.getKey() + "|" + e.getNode().name() + "|" + e.getNewValue());
    }
  }
  static class NCL implements NodeChangeListener {
    public void childAdded(NodeChangeEvent e) {
      events.add("add=" + e.getParent().name() + "|" + e.getChild().name());
    }
    public void childRemoved(NodeChangeEvent e) {
      events.add("remove=" + e.getParent().name() + "|" + e.getChild().name());
    }
  }
  static void waitEvents(int count) throws Exception {
    long deadline = System.currentTimeMillis() + 2000;
    while (events.size() < count && System.currentTimeMillis() < deadline) Thread.sleep(5);
  }
  public static void main(String[] args) throws Exception {
    System.setProperty("java.util.prefs.userRoot", new File("prefs-user").getAbsolutePath());
    System.setProperty("java.util.prefs.systemRoot", new File("prefs-system").getAbsolutePath());
    Preferences user = Preferences.userRoot();
    Preferences sys = Preferences.systemRoot();
    System.out.println("roots=" + user.isUserNode() + "|" + sys.isUserNode());
    System.out.println("rootNames=" + user.name() + "|" + user.absolutePath() + "|" + sys.name() + "|" + sys.absolutePath());
    if (user.nodeExists("corpus")) user.node("corpus").removeNode();
    Preferences n = user.node("corpus");
    System.out.println("node=" + n + "|" + n.toString() + "|" + n.parent().absolutePath());
    PCL pcl = new PCL();
    NCL ncl = new NCL();
    n.addPreferenceChangeListener(pcl);
    n.addNodeChangeListener(ncl);
    n.put("s", "v");
    n.put("s", "v");
    n.putBoolean("b", true);
    n.putInt("i", -7);
    n.putLong("l", 1234567890123L);
    n.putFloat("f", 1.5f);
    n.putDouble("d", 2.25);
    n.putByteArray("ba", new byte[]{1, 2, 3, -1, 0});
    System.out.println("typed=" + n.get("s", "def") + "|" + n.getBoolean("b", false) + "|" + n.getInt("i", 0) + "|" + n.getLong("l", 0) + "|" + n.getFloat("f", 0f) + "|" + n.getDouble("d", 0d) + "|" + Arrays.toString(n.getByteArray("ba", null)));
    String[] keys = n.keys();
    Arrays.sort(keys);
    System.out.println("keys=" + Arrays.toString(keys));
    n.remove("s");
    Preferences c = n.node("child");
    c.put("x", "y");
    System.out.println("exists=" + n.nodeExists("child") + "|" + n.nodeExists("missing") + "|" + Arrays.toString(n.childrenNames()));
    System.out.println("child=" + c.absolutePath() + "|" + c.get("x", "none"));
    c.removeNode();
    System.out.println("childGone=" + !n.nodeExists("child"));
    waitEvents(11);
    n.removePreferenceChangeListener(pcl);
    n.removeNodeChangeListener(ncl);
    for (String ev : events) System.out.println(ev);
    n.clear();
    System.out.println("afterClear=" + n.get("s", "def") + "|" + n.getInt("i", 0) + "|" + Arrays.toString(n.keys()));
    n.putInt("keep", 9);
    n.flush();
    n.sync();
    System.out.println("flushed=" + n.getInt("keep", 0));
    Preferences sub = n.node("sub");
    sub.put("x", "2");
    ByteArrayOutputStream out = new ByteArrayOutputStream();
    n.exportSubtree(out);
    System.out.println("exported=" + (out.size() > 0));
    n.removeNode();
    System.out.println("removed=" + !user.nodeExists("corpus"));
    Preferences.importPreferences(new ByteArrayInputStream(out.toByteArray()));
    Preferences imported = user.node("corpus");
    System.out.println("imported=" + imported.getInt("keep", 0) + "|" + imported.nodeExists("sub") + "|" + imported.node("sub").get("x", "none") + "|" + Arrays.toString(imported.keys()));
    imported.removeNode();
  }
}

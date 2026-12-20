import com.sun.tools.jconsole.*;
import java.beans.*;
import java.util.*;
import javax.management.MBeanServerConnection;
import javax.swing.JPanel;
import javax.swing.SwingWorker;

public class Main {
    static class Ctx implements JConsoleContext {
        public MBeanServerConnection getMBeanServerConnection() { return null; }
        public JConsoleContext.ConnectionState getConnectionState() {
            return JConsoleContext.ConnectionState.DISCONNECTED;
        }
        public void addPropertyChangeListener(PropertyChangeListener l) {}
        public void removePropertyChangeListener(PropertyChangeListener l) {}
    }
    static class Listener implements PropertyChangeListener {
        public void propertyChange(PropertyChangeEvent e) {}
    }
    static class Plugin extends JConsolePlugin {
        public Map<String, JPanel> getTabs() { return new HashMap<String, JPanel>(); }
        public SwingWorker<?, ?> newSwingWorker() { return null; }
    }

    public static void main(String[] args) {
        System.out.println("class=" + JConsoleContext.class.getName());
        System.out.println("prop=" + JConsoleContext.CONNECTION_STATE_PROPERTY);
        System.out.println("state=" + JConsoleContext.ConnectionState.CONNECTED);
        Plugin p = new Plugin();
        Ctx c = new Ctx();
        p.setContext(c);
        System.out.println("ctx=" + (p.getContext() == c));
        System.out.println("tabs=" + (p.getTabs() != null));
        p.addContextPropertyChangeListener(new Listener());
        p.removeContextPropertyChangeListener(new Listener());
        p.dispose();
        System.out.println("ok");
    }
}

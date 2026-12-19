import java.beans.PropertyChangeSupport;
public class Main {
    public static void main(String[] args) {
        PropertyChangeSupport p = new PropertyChangeSupport(new Object());
        p.addPropertyChangeListener(evt -> System.out.println(evt.getPropertyName()));
        p.firePropertyChange("ready", "old", "new");
    }
}

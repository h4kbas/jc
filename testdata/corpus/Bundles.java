import java.io.*;
import java.util.*;

// Bundles.java covers ResourceBundle, ListResourceBundle,
// PropertyResourceBundle, ResourceBundle.Control and fallback chains.
public class Bundles {
    public static class ListBundle extends ListResourceBundle {
        protected Object[][] getContents() {
            return new Object[][] {
                {"hello", "Hello list"},
                {"count", new String[] {"one", "two"}},
            };
        }
    }
    public static class ListBundle_fr extends ListResourceBundle {
        protected Object[][] getContents() {
            return new Object[][] {
                {"hello", "Bonjour liste"},
                {"only", "seulement"},
            };
        }
    }
    static class DirectBundle extends ResourceBundle {
        protected Object handleGetObject(String key) {
            if (key.equals("k")) return "direct";
            return null;
        }
        public Enumeration<String> getKeys() {
            return null;
        }
    }
    static class CountingControl extends ResourceBundle.Control {
        boolean formats, candidates;
        public List<String> getFormats(String baseName) {
            formats = true;
            return Arrays.asList("java.properties");
        }
        public List<Locale> getCandidateLocales(String baseName, Locale locale) {
            candidates = true;
            return super.getCandidateLocales(baseName, locale);
        }
    }
    public static void main(String[] args) throws Exception {
        ResourceBundle list = ResourceBundle.getBundle("Bundles$ListBundle", Locale.US);
        System.out.println("list=" + list.getString("hello") + "|" + list.getStringArray("count").length
                + "|" + list.containsKey("nope") + "|" + list.keySet().size());
        ResourceBundle listFr = ResourceBundle.getBundle("Bundles$ListBundle", Locale.FRANCE);
        System.out.println("listFr=" + listFr.getString("hello") + "|" + listFr.getStringArray("count")[1]
                + "|" + listFr.getString("only") + "|" + listFr.getLocale());
        Enumeration<String> keys = list.getKeys();
        List<String> ks = new ArrayList<String>();
        while (keys.hasMoreElements()) ks.add(keys.nextElement());
        Collections.sort(ks);
        System.out.println("keys=" + ks);

        ResourceBundle props = ResourceBundle.getBundle("Messages", Locale.FRANCE,
                ResourceBundle.Control.getNoFallbackControl(ResourceBundle.Control.FORMAT_PROPERTIES));
        System.out.println("props=" + props.getString("hello") + "|" + props.getString("count") + "|" + props.getLocale());
        PropertyResourceBundle readerBundle = new PropertyResourceBundle(new StringReader("a=1\nb=2\n"));
        System.out.println("reader=" + readerBundle.getString("a") + "|" + readerBundle.getString("b"));
        CountingControl control = new CountingControl();
        ResourceBundle props2 = ResourceBundle.getBundle("Messages", Locale.GERMANY, control);
        System.out.println("control=" + props2.getString("hello") + "|" + control.formats + "|" + control.candidates);

        boolean missing = false;
        try {
            ResourceBundle.getBundle("NoSuchBundle", Locale.US);
        } catch (MissingResourceException e) {
            missing = true;
        }
        System.out.println("missing=" + missing);
        ResourceBundle.Control def = ResourceBundle.Control.getControl(ResourceBundle.Control.FORMAT_DEFAULT);
        System.out.println("ctl=" + def.toBundleName("a.b.M", Locale.US) + "|"
                + def.toResourceName("a.b.M_en_US", "properties") + "|" + def.getFormats("M"));
        System.out.println("cand=" + def.getCandidateLocales("M", Locale.FRANCE) + "|"
                + def.getFallbackLocale("M", Locale.FRANCE) + "|"
                + ResourceBundle.Control.getNoFallbackControl(ResourceBundle.Control.FORMAT_PROPERTIES).getFallbackLocale("M", Locale.FRANCE));
        DirectBundle direct = new DirectBundle();
        System.out.println("direct=" + direct.getString("k"));
    }
}

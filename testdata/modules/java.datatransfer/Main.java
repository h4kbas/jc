import java.awt.datatransfer.*;
public class Main {
    public static void main(String[] args) throws Exception {
        StringSelection s = new StringSelection("clip");
        System.out.println(s.getTransferData(DataFlavor.stringFlavor));
    }
}

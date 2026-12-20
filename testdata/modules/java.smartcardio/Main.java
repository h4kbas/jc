import javax.smartcardio.TerminalFactory;
public class Main {
    public static void main(String[] args) {
        System.out.println(TerminalFactory.getDefault().getType());
    }
}

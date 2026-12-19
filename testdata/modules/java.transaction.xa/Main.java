import javax.transaction.xa.XAException;
public class Main {
    public static void main(String[] args) {
        XAException e = new XAException(XAException.XAER_RMERR);
        System.out.println(e.errorCode);
    }
}

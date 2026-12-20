import javax.smartcardio.*;
import java.util.Arrays;

public class Main {
    public static void main(String[] args) throws Exception {
        TerminalFactory f = TerminalFactory.getDefault();
        System.out.println(TerminalFactory.getDefaultType());
        System.out.println(f.getType());
        System.out.println(f.getProvider().getName());
        System.out.println(f);
        System.out.println(f.terminals().list().size());
        System.out.println(f.terminals().getTerminal("missing") == null);

        ATR atr = new ATR(new byte[]{0x3b, 0x02, 0x01, 0x02});
        System.out.println(atr);
        System.out.println(Arrays.toString(atr.getHistoricalBytes()));
        System.out.println(atr.equals(new ATR(new byte[]{0x3b, 0x02, 0x01, 0x02})));

        CommandAPDU cmd = new CommandAPDU(0x00, 0xA4, 0x04, 0x00, new byte[]{1, 2, 3}, 0x10);
        System.out.println(cmd);
        System.out.println(cmd.getCLA() + ":" + cmd.getINS() + ":" + cmd.getP1() + ":" + cmd.getP2());
        System.out.println(cmd.getNc() + ":" + cmd.getNe() + ":" + Arrays.toString(cmd.getData()));
        System.out.println(Arrays.toString(cmd.getBytes()));

        ResponseAPDU rsp = new ResponseAPDU(new byte[]{1, 2, (byte) 0x90, 0x00});
        System.out.println(rsp);
        System.out.println(rsp.getNr() + ":" + rsp.getSW() + ":" + rsp.getSW1() + ":" + rsp.getSW2());
        System.out.println(Arrays.toString(rsp.getData()));

        CardPermission cp = new CardPermission("*", "connect,exclusive");
        System.out.println(cp);
        System.out.println(cp.getActions());
        System.out.println(cp.implies(new CardPermission("reader", "connect")));
        System.out.println(cp.implies(new CardPermission("reader", "reset")));
    }
}

import com.sun.nio.sctp.*;
import java.util.Arrays;

public class Main {
    public static void main(String[] args) {
        System.out.println(SctpChannel.class.getName());
        System.out.println(SctpServerChannel.class.getName());
        System.out.println(SctpMultiChannel.class.getName());

        MessageInfo mi = MessageInfo.createOutgoing(null, 5)
                .complete(true).unordered(true).payloadProtocolID(7).timeToLive(1000).streamNumber(9);
        System.out.println(mi.address() + ":" + mi.association() + ":" + mi.bytes());
        System.out.println(mi.isComplete() + ":" + mi.isUnordered() + ":" + mi.payloadProtocolID()
                + ":" + mi.streamNumber() + ":" + mi.timeToLive());

        SctpStandardSocketOptions.InitMaxStreams ims =
                SctpStandardSocketOptions.InitMaxStreams.create(3, 4);
        System.out.println(ims.maxInStreams() + ":" + ims.maxOutStreams() + ":"
                + ims.equals(SctpStandardSocketOptions.InitMaxStreams.create(3, 4)) + ":" + ims.hashCode());

        SctpSocketOption<?>[] opts = {
                SctpStandardSocketOptions.SCTP_DISABLE_FRAGMENTS,
                SctpStandardSocketOptions.SCTP_EXPLICIT_COMPLETE,
                SctpStandardSocketOptions.SCTP_FRAGMENT_INTERLEAVE,
                SctpStandardSocketOptions.SCTP_INIT_MAXSTREAMS,
                SctpStandardSocketOptions.SCTP_NODELAY,
                SctpStandardSocketOptions.SCTP_PRIMARY_ADDR,
                SctpStandardSocketOptions.SCTP_SET_PEER_PRIMARY_ADDR,
                SctpStandardSocketOptions.SO_SNDBUF,
                SctpStandardSocketOptions.SO_RCVBUF,
                SctpStandardSocketOptions.SO_LINGER};
        for (SctpSocketOption<?> o : opts) {
            System.out.println(o.name() + ":" + o.type().getName());
        }

        System.out.println(Arrays.toString(HandlerResult.values()));
        System.out.println(Arrays.toString(AssociationChangeNotification.AssocChangeEvent.values()));
        System.out.println(Arrays.toString(PeerAddressChangeNotification.AddressChangeEvent.values()));
    }
}

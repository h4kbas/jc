import com.google.protobuf.ByteString;
import com.google.protobuf.CodedOutputStream;
import java.io.ByteArrayOutputStream;

public class ProtobufProbe {
    public static void main(String[] args) throws Exception {
        ByteArrayOutputStream out = new ByteArrayOutputStream();
        CodedOutputStream cos = CodedOutputStream.newInstance(out);
        cos.writeInt32(1, 42);
        cos.writeString(2, "jc");
        cos.flush();
        System.out.println(out.size() + ":" + ByteString.copyFrom(out.toByteArray()).toStringUtf8().contains("jc"));
    }
}

import java.io.ByteArrayInputStream;
import java.io.ByteArrayOutputStream;
import java.io.DataInputStream;
import java.io.DataOutputStream;
import java.io.FileInputStream;
import java.io.FileOutputStream;

// DataStreams.java covers ByteArrayInputStream/OutputStream,
// DataInputStream/DataOutputStream primitives and writeUTF/readUTF.
public class DataStreams {
  public static void main(String[] a) throws Exception {
    ByteArrayOutputStream baos = new ByteArrayOutputStream();
    DataOutputStream out = new DataOutputStream(baos);
    out.writeInt(123456);
    out.writeLong(-9876543210L);
    out.writeBoolean(true);
    out.writeShort(300);
    out.writeChar('Z');
    out.writeDouble(2.5);
    out.writeUTF("héllo");
    out.writeByte(7);
    out.flush();
    byte[] bytes = baos.toByteArray();
    System.out.println("size=" + baos.size() + "=" + bytes.length + " dsSize=" + out.size());

    DataInputStream in = new DataInputStream(new ByteArrayInputStream(bytes));
    System.out.println("int=" + in.readInt() + " long=" + in.readLong() + " bool=" + in.readBoolean()
        + " short=" + in.readShort() + " char=" + in.readChar() + " double=" + in.readDouble()
        + " utf=" + in.readUTF() + " byte=" + in.readByte());
    System.out.println("avail=" + in.available());

    DataInputStream sliced = new DataInputStream(new ByteArrayInputStream(bytes, 4, 8));
    System.out.println("sliceLong=" + sliced.readLong() + " rest=" + sliced.available());

    java.io.File file = new java.io.File("data.bin");
    DataOutputStream fo = new DataOutputStream(new FileOutputStream(file));
    fo.writeInt(99);
    fo.writeUTF("file");
    fo.close();
    DataInputStream fi = new DataInputStream(new FileInputStream(file));
    System.out.println("file=" + fi.readInt() + "," + fi.readUTF());
    fi.close();
    System.out.println("deleted=" + file.delete());

    ByteArrayOutputStream text = new ByteArrayOutputStream();
    text.write("ab".getBytes());
    text.write('c');
    System.out.println("text=" + text.toString() + " len=" + text.size());
  }
}

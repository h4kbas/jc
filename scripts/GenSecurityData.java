import java.io.*;
import java.nio.charset.StandardCharsets;
import java.nio.file.*;
import java.util.*;

/** Generates runtime/jc_securitydata.h from the JDK's security data files. */
public class GenSecurityData {
  static final String HEADER =
      "/* Generated security configuration, policy and default truststore data from Java 21; do not edit. */\n";

  static String cstr(byte[] bytes) {
    StringBuilder out = new StringBuilder("\"");
    for (byte x : bytes) {
      int c = x & 0xff;
      if (c == '"') out.append("\\\"");
      else if (c == '\\') out.append("\\\\");
      else if (c == '\n') out.append("\\n");
      else if (c == '\r') out.append("\\r");
      else if (c == '\t') out.append("\\t");
      else if (c >= 0x20 && c < 0x7f) out.append((char) c);
      else out.append(String.format("\\%03o", c));
    }
    return out.append('"').toString();
  }

  static String cstr(String s) {
    return cstr(s.getBytes(StandardCharsets.UTF_8));
  }

  static void emitBytes(PrintWriter w, String name, byte[] data) {
    w.println("static const char " + name + "[] =");
    int chunk = 32;
    for (int i = 0; i < data.length; i += chunk) {
      int end = Math.min(data.length, i + chunk);
      StringBuilder line = new StringBuilder("  \"");
      for (int j = i; j < end; j++) {
        int c = data[j] & 0xff;
        if (c == '"') line.append("\\\"");
        else if (c == '\\') line.append("\\\\");
        else if (c == '\n') line.append("\\n");
        else if (c == '\r') line.append("\\r");
        else if (c == '\t') line.append("\\t");
        else if (c >= 0x20 && c < 0x7f) line.append((char) c);
        else line.append(String.format("\\%03o", c));
      }
      line.append('"');
      if (end < data.length) line.append(' ');
      w.println(line);
    }
    w.println(";");
  }

  static byte[] readRequired(Path base, String rel) throws IOException {
    Path p = base.resolve(rel);
    if (!Files.isRegularFile(p)) {
      throw new FileNotFoundException("security data file not found: " + p);
    }
    return Files.readAllBytes(p);
  }

  public static void main(String[] args) throws Exception {
    Path runtime = Paths.get(args.length > 0 ? args[0] : "runtime");
    Path home = Paths.get(System.getProperty("java.home"));

    String[] names = {
        "lib/security/cacerts",
        "conf/security/java.security",
        "conf/security/java.policy",
        "lib/security/default.policy",
        "conf/security/policy/limited/default_US_export.policy",
        "conf/security/policy/limited/default_local.policy",
        "conf/security/policy/limited/exempt_local.policy",
        "conf/security/policy/unlimited/default_US_export.policy",
        "conf/security/policy/unlimited/default_local.policy",
    };
    Map<String, byte[]> files = new LinkedHashMap<>();
    for (String name : names) files.put(name, readRequired(home, name));

    Properties props = new Properties();
    try (Reader r = new StringReader(new String(files.get("conf/security/java.security"), StandardCharsets.UTF_8))) {
      props.load(r);
    }
    TreeMap<String, String> sorted = new TreeMap<>();
    for (String key : props.stringPropertyNames()) sorted.put(key, props.getProperty(key));

    Files.createDirectories(runtime);
    try (PrintWriter w = new PrintWriter(new BufferedWriter(new OutputStreamWriter(
        Files.newOutputStream(runtime.resolve("jc_securitydata.h")), StandardCharsets.UTF_8)))) {
      w.print(HEADER);
      w.println("#ifndef JC_SECURITYDATA_H");
      w.println("#define JC_SECURITYDATA_H");
      w.println();
      int idx = 0;
      Map<String, String> syms = new LinkedHashMap<>();
      for (Map.Entry<String, byte[]> e : files.entrySet()) {
        String sym = "jc_secdat_file_" + idx++;
        syms.put(e.getKey(), sym);
        emitBytes(w, sym, e.getValue());
        w.println();
      }
      w.println("typedef struct { const char *name; const char *data; int32_t len; } jc_secdat_file;");
      w.println("static const jc_secdat_file jc_secdat_files[] = {");
      for (Map.Entry<String, byte[]> e : files.entrySet()) {
        w.println("  {" + cstr(e.getKey()) + ", " + syms.get(e.getKey()) + ", "
            + e.getValue().length + "},");
      }
      w.println("};");
      w.println("static const int32_t jc_secdat_file_count = " + files.size() + ";");
      w.println();
      w.println("static const char *const jc_secdat_prop_keys[] = {");
      for (String key : sorted.keySet()) w.println("  " + cstr(key) + ",");
      w.println("};");
      w.println("static const char *const jc_secdat_prop_vals[] = {");
      for (String key : sorted.keySet()) w.println("  " + cstr(sorted.get(key)) + ",");
      w.println("};");
      w.println("static const int32_t jc_secdat_prop_count = " + sorted.size() + ";");
      w.println();
      w.println("#endif");
    }
  }
}

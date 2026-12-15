import org.json.JSONArray;
import org.json.JSONObject;
import org.json.JSONTokener;

/** Exercises parsing, typed access, mutation and serialization with org.json. */
public class JsonApp {
    static final String TEXT =
        "{\"name\":\"jc\",\"version\":1,\"tags\":[\"java\",\"llvm\",\"native\"],\"nested\":{\"ok\":true}}";

    public static void main(String[] args) {
        JSONObject o = new JSONObject(new JSONTokener(TEXT));
        System.out.println(o.getString("name") + " v" + o.getInt("version"));
        JSONArray tags = o.getJSONArray("tags");
        StringBuilder sb = new StringBuilder();
        for (int i = 0; i < tags.length(); i++) {
            if (i > 0) sb.append(',');
            sb.append(tags.getString(i));
        }
        System.out.println("tags=" + sb);
        System.out.println("ok=" + o.getJSONObject("nested").getBoolean("ok"));
        o.put("compiled", true);
        o.put("count", 3);
        System.out.println(o.toString());
        JSONObject reparsed = new JSONObject(o.toString());
        System.out.println("roundtrip=" + reparsed.getInt("count") + "," + reparsed.getBoolean("compiled")
            + "," + reparsed.getJSONArray("tags").length());
    }
}

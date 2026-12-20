import com.google.gson.JsonArray;
import com.google.gson.JsonObject;
import com.google.gson.JsonParser;

public class GsonApp {
    static final String TEXT = "{\"name\":\"jc\",\"version\":1,\"tags\":[\"java\",\"llvm\",\"native\"],\"nested\":{\"ok\":true}}";

    public static void main(String[] args) {
        JsonObject root = JsonParser.parseString(TEXT).getAsJsonObject();
        System.out.println("name=" + root.get("name").getAsString());
        System.out.println("version=" + root.get("version").getAsString());
        JsonArray tags = root.getAsJsonArray("tags");
        StringBuilder joined = new StringBuilder();
        for (int i = 0; i < tags.size(); i++) {
            if (i > 0) joined.append(',');
            joined.append(tags.get(i).getAsString());
        }
        System.out.println("tags=" + joined);
        System.out.println("ok=" + root.getAsJsonObject("nested").get("ok").getAsBoolean());
        System.out.println("has=" + root.has("name") + "," + root.has("missing"));
        JsonObject built = new JsonObject();
        built.addProperty("name", "jc");
        built.addProperty("native", true);
        System.out.println("built=" + built.get("name").getAsString() + ":" + built.get("native").getAsBoolean());
        System.out.println("size=" + root.size() + ":" + tags.size());
    }
}

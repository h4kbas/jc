import com.google.gson.Gson;
import com.google.gson.GsonBuilder;
import com.google.gson.JsonArray;
import com.google.gson.JsonObject;
import com.google.gson.JsonParser;
import com.google.gson.reflect.TypeToken;
import java.lang.reflect.Type;
import java.util.List;

public class GsonRoundTripApp {
    public static class Point {
        int x = 1;
        int y = 2;
    }

    public static void main(String[] args) {
        Gson gson = new GsonBuilder().setPrettyPrinting().create();
        Point p = gson.fromJson("{\"x\":3,\"y\":4}", Point.class);
        String json = gson.toJson(p);
        JsonObject obj = JsonParser.parseString("{\"a\":1}").getAsJsonObject();
        JsonArray arr = new JsonArray();
        arr.add(1);
        Type listType = new TypeToken<List<String>>(){}.getType();
        List<String> list = gson.fromJson("[\"a\",\"b\"]", listType);
        System.out.println(json + obj.get("a").getAsInt() + arr.size() + list.size());
    }
}

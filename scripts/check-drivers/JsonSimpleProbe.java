import org.json.simple.JSONArray;
import org.json.simple.JSONObject;
import org.json.simple.parser.JSONParser;

public class JsonSimpleProbe {
    public static void main(String[] args) throws Exception {
        JSONObject obj = (JSONObject) new JSONParser().parse("{\"name\":\"jc\",\"nums\":[1,2,3]}");
        JSONArray nums = (JSONArray) obj.get("nums");
        JSONObject out = new JSONObject();
        out.put("name", obj.get("name"));
        out.put("sum", ((Long) nums.get(0)) + ((Long) nums.get(1)) + ((Long) nums.get(2)));
        System.out.println(out.toJSONString() + ":" + obj.containsKey("name"));
    }
}

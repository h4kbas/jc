import org.json.simple.JSONArray;
import org.json.simple.JSONObject;
import org.json.simple.parser.JSONParser;

public class JsonSimpleApp {
    public static void main(String[] args) throws Exception {
        JSONObject obj = (JSONObject) new JSONParser().parse("{\"name\":\"jc\",\"nums\":[1,2,3]}");
        JSONArray nums = (JSONArray) obj.get("nums");
        JSONObject out = new JSONObject();
        long sum = 0;
        for (Object n : nums) sum += ((Long) n).longValue();
        out.put("name", obj.get("name"));
        out.put("sum", sum);
        System.out.println(out.toJSONString());
        System.out.println("name=" + obj.get("name") + ",count=" + nums.size() + ",sum=" + sum);
    }
}

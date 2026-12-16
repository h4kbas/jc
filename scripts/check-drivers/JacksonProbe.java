import com.fasterxml.jackson.databind.JsonNode;
import com.fasterxml.jackson.databind.ObjectMapper;
import com.fasterxml.jackson.databind.node.ObjectNode;
import java.util.Map;

public class JacksonProbe {
    public static class Point {
        public int x;
        public int y;
        public Point() {}
        public Point(int x, int y) { this.x = x; this.y = y; }
    }

    public static void main(String[] args) throws Exception {
        ObjectMapper mapper = new ObjectMapper();
        String json = mapper.writeValueAsString(new Point(1, 2));
        Point point = mapper.readValue(json, Point.class);
        JsonNode tree = mapper.readTree("{\"name\":\"jc\",\"values\":[1,2,3]}");
        ObjectNode obj = mapper.createObjectNode();
        obj.put("answer", 42);
        Map<?, ?> map = mapper.readValue(json, Map.class);
        System.out.println(point.x + tree.get("name").asText() + obj.size() + map.size());
    }
}

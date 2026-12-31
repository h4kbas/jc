import com.fasterxml.jackson.databind.JsonNode;
import com.fasterxml.jackson.databind.ObjectMapper;
import com.fasterxml.jackson.databind.node.ObjectNode;
import com.fasterxml.jackson.databind.util.LRUMap;
import com.fasterxml.jackson.databind.util.internal.PrivateMaxEntriesMap;

import java.util.Map;
import java.util.function.BiConsumer;

public class JacksonDatabindApp {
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

        PrivateMaxEntriesMap<String, Integer> entries =
                new PrivateMaxEntriesMap.Builder<String, Integer>()
                        .initialCapacity(4).maximumCapacity(16).concurrencyLevel(1).build();
        entries.put("a", 1);
        entries.put("b", 2);
        int entrySum = 0;
        for (Map.Entry<String, Integer> en : entries.entrySet()) {
            entrySum += en.getValue();
        }

        LRUMap<String, Integer> lru = new LRUMap<>(4, 4);
        lru.put("a", 3);
        lru.put("b", 4);
        final int[] lruSum = {0};
        lru.contents(new BiConsumer<String, Integer>() {
            public void accept(String k, Integer v) { lruSum[0] += v; }
        });

        System.out.println(point.x + tree.get("name").asText() + obj.size() + map.size()
                + ":" + entrySum + ":" + lruSum[0]);
    }
}

import com.jayway.jsonpath.JsonPath;

public class JsonPathProbe {
    public static void main(String[] args) {
        Object name = JsonPath.read("{\"store\":{\"book\":[{\"title\":\"a\",\"price\":10},{\"title\":\"b\",\"price\":20}]}}", "$.store.book[1].title");
        java.util.List<?> prices = JsonPath.read("{\"store\":{\"book\":[{\"price\":10},{\"price\":20}]}}", "$.store.book[*].price");
        System.out.println(name + ":" + prices.size() + ":" + prices.get(1));
    }
}

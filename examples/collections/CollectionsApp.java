import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;
import org.apache.commons.collections4.Bag;
import org.apache.commons.collections4.CollectionUtils;
import org.apache.commons.collections4.ListUtils;
import org.apache.commons.collections4.bag.HashBag;

public class CollectionsApp {
    public static void main(String[] args) {
        List<String> a = new ArrayList<String>(Arrays.asList("a", "b", "c", "d"));
        List<String> b = new ArrayList<String>(Arrays.asList("c", "d", "e"));
        System.out.println("union=" + ListUtils.union(a, b));
        System.out.println("intersection=" + CollectionUtils.intersection(a, b));
        System.out.println("subtract=" + CollectionUtils.subtract(a, b));
        Bag<String> bag = new HashBag<String>(Arrays.asList("x", "x", "y"));
        bag.add("z", 2);
        System.out.println("bag=" + bag.getCount("x") + ":" + bag.getCount("z") + ":" + bag.size());
    }
}

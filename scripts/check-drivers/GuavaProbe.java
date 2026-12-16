import com.google.common.base.Joiner;
import com.google.common.base.Preconditions;
import com.google.common.base.Splitter;
import com.google.common.base.Strings;
import com.google.common.collect.ImmutableList;
import com.google.common.collect.ImmutableMap;
import com.google.common.collect.Lists;
import com.google.common.collect.Maps;
import com.google.common.collect.Multimap;
import com.google.common.collect.ArrayListMultimap;
import java.util.List;
import java.util.Map;

public class GuavaProbe {
    public static void main(String[] args) {
        ImmutableList<String> list = ImmutableList.of("a", "b", "c");
        ImmutableMap<String, Integer> map = ImmutableMap.of("a", 1, "b", 2);
        Multimap<String, String> multi = ArrayListMultimap.create();
        multi.put("k", "v1");
        multi.put("k", "v2");
        List<Integer> numbers = Lists.newArrayList(1, 2, 3);
        Map<String, String> copied = Maps.newHashMap();
        copied.put("x", "y");
        String joined = Joiner.on(',').skipNulls().join(list);
        List<String> split = Splitter.on(',').trimResults().splitToList("a, b,c");
        String checked = Preconditions.checkNotNull(Strings.nullToEmpty("ok"));
        System.out.println(joined + split.size() + map.size() + multi.size() + numbers.size() + copied.size() + checked);
    }
}

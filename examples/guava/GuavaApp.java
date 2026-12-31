import com.google.common.base.Joiner;
import com.google.common.base.Preconditions;
import com.google.common.base.Splitter;
import com.google.common.base.Strings;
import com.google.common.collect.ArrayListMultimap;
import com.google.common.collect.ImmutableList;
import com.google.common.collect.ImmutableMap;
import com.google.common.collect.ImmutableSet;
import com.google.common.collect.Lists;
import com.google.common.collect.Maps;
import com.google.common.collect.Multimap;

import java.util.List;
import java.util.Map;

public class GuavaApp {
    public static void main(String[] args) {
        ImmutableList<String> list = ImmutableList.of("a", "b", "c");
        ImmutableSet<String> set = ImmutableSet.of("x", "y", "z");
        ImmutableMap<String, Integer> map = ImmutableMap.of("a", 1, "b", 2);
        Multimap<String, String> multi = ArrayListMultimap.create();
        multi.put("k", "v1");
        multi.put("k", "v2");
        List<Integer> numbers = Lists.newArrayList(1, 2, 3);
        Map<String, String> copied = Maps.newHashMap();
        copied.put("x", "y");

        StringBuilder iterated = new StringBuilder();
        for (String item : set) {
            if (iterated.length() > 0) iterated.append('|');
            iterated.append(item);
        }
        String joined = Joiner.on(',').skipNulls().join(list);
        String joinedSet = Joiner.on(',').join(set);
        List<String> split = Splitter.on(',').trimResults().splitToList("a, b,c");
        String checked = Preconditions.checkNotNull(Strings.nullToEmpty("ok"));
        System.out.println("joined=" + joined);
        System.out.println("set=" + iterated + ":" + joinedSet);
        System.out.println("split=" + split.size() + ":" + split);
        System.out.println("sizes=" + map.size() + "," + multi.size() + "," + numbers.size() + "," + copied.size());
        System.out.println("checked=" + checked);
    }
}

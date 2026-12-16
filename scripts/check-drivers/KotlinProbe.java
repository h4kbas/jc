import kotlin.Unit;
import kotlin.collections.CollectionsKt;
import kotlin.jvm.functions.Function1;
import java.util.Arrays;
import java.util.List;

public class KotlinProbe {
    public static void main(String[] args) {
        List<String> list = Arrays.asList("a", "b", "c");
        String joined = CollectionsKt.joinToString(list, ", ", "", "", -1, "...", null);
        Function1<String, String> upper = new Function1<String, String>() {
            public String invoke(String s) { return s.toUpperCase(); }
        };
        kotlin.Pair<String, Integer> pair = new kotlin.Pair<String, Integer>("x", 1);
        System.out.println(joined + upper.invoke(pair.getFirst()) + pair.getSecond() + Unit.INSTANCE);
    }
}

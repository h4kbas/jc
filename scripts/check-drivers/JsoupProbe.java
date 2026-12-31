import org.jsoup.Jsoup;
import org.jsoup.nodes.Document;
import org.jsoup.select.Elements;

public class JsoupProbe {
    public static void main(String[] args) {
        Document doc = Jsoup.parse("<html><head><title>jc</title></head><body><ul><li>a</li><li>b</li></ul><a href=\"/docs\">docs</a></body></html>");
        Elements items = doc.select("ul li");
        System.out.println(doc.title() + ":" + items.size() + ":" + items.first().text() + ":" + doc.select("a").attr("href"));
    }
}

import java.net.http.HttpClient;
public class Main {
    public static void main(String[] args) {
        System.out.println(HttpClient.newHttpClient().version());
    }
}

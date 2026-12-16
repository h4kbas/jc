import okhttp3.HttpUrl;
import okhttp3.MediaType;
import okhttp3.OkHttpClient;
import okhttp3.Request;
import okhttp3.RequestBody;
import okhttp3.Response;
import okio.Buffer;

public class OkHttpProbe {
    public static void main(String[] args) throws Exception {
        OkHttpClient client = new OkHttpClient.Builder().followRedirects(true).build();
        HttpUrl url = HttpUrl.parse("https://example.com/api?x=1");
        RequestBody body = RequestBody.create(MediaType.parse("text/plain"), "hello");
        Request request = new Request.Builder().url(url).post(body).header("X-Test", "1").build();
        Buffer buffer = new Buffer();
        body.writeTo(buffer);
        System.out.println(request.method() + url.host() + buffer.readUtf8() + client.followRedirects());
        if (args.length > 0) {
            Response response = client.newCall(request).execute();
            response.close();
        }
    }
}

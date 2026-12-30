import com.fasterxml.jackson.core.JsonFactory;
import com.fasterxml.jackson.core.JsonGenerator;
import com.fasterxml.jackson.core.JsonParser;
import com.fasterxml.jackson.core.JsonToken;

import java.io.StringWriter;

public class JacksonCoreApp {
    public static void main(String[] args) throws Exception {
        JsonFactory factory = new JsonFactory();
        JsonParser parser = factory.createParser("{\"name\":\"jc\",\"values\":[1,2,3],\"ok\":true}");
        StringBuilder tokens = new StringBuilder();
        while (parser.nextToken() != null) {
            JsonToken token = parser.currentToken();
            if (token == JsonToken.FIELD_NAME) {
                if (tokens.length() > 0) tokens.append(';');
                tokens.append("f=").append(parser.currentName());
            } else if (token == JsonToken.VALUE_STRING) {
                tokens.append(";s=").append(parser.getText());
            } else if (token == JsonToken.VALUE_NUMBER_INT) {
                tokens.append(";i=").append(parser.getIntValue());
            } else if (token == JsonToken.VALUE_TRUE) {
                tokens.append(";b=true");
            }
        }
        parser.close();
        StringWriter out = new StringWriter();
        JsonGenerator generator = factory.createGenerator(out);
        generator.writeStartObject();
        generator.writeStringField("name", "jc");
        generator.writeNumberField("answer", 42);
        generator.writeBooleanField("ok", true);
        generator.writeEndObject();
        generator.close();
        System.out.println("tokens=" + tokens);
        System.out.println("json=" + out);
    }
}

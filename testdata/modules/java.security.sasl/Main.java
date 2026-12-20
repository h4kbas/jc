import javax.security.sasl.Sasl;
public class Main {
    public static void main(String[] args) {
        System.out.println(Sasl.getSaslClientFactories().hasMoreElements());
    }
}

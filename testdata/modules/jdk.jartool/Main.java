import jdk.security.jarsigner.JarSigner;

public class Main {
    public static void main(String[] args) {
        System.out.println(JarSigner.class.getName());
        System.out.println(JarSigner.Builder.getDefaultDigestAlgorithm());
    }
}

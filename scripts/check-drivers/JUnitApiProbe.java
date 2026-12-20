import org.junit.jupiter.api.AfterEach;
import org.junit.jupiter.api.Assertions;
import org.junit.jupiter.api.BeforeEach;
import org.junit.jupiter.api.DisplayName;
import org.junit.jupiter.api.Test;

public class JUnitApiProbe {
    int value;

    @BeforeEach
    void setUp() { value = 2; }

    @AfterEach
    void tearDown() { value = 0; }

    @Test
    @DisplayName("simple assertion")
    void adds() {
        Assertions.assertEquals(4, value + value);
        Assertions.assertTrue(value > 0);
        Assertions.assertNotNull("jc");
    }

    public static void main(String[] args) {
        JUnitApiProbe probe = new JUnitApiProbe();
        probe.setUp();
        probe.adds();
        probe.tearDown();
        System.out.println("ok");
    }
}

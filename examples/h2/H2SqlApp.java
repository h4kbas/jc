import java.sql.Connection;
import java.sql.DriverManager;
import java.sql.ResultSet;
import java.sql.Statement;

public class H2SqlApp {
    public static void main(String[] args) throws Exception {
        Class.forName("org.h2.Driver");
        try (Connection conn = DriverManager.getConnection("jdbc:h2:mem:test");
             Statement stmt = conn.createStatement()) {
            stmt.execute("create table t (id int primary key, name varchar(20))");
            stmt.execute("insert into t values (1, 'jc')");
            try (ResultSet rs = stmt.executeQuery("select name from t where id = 1")) {
                System.out.println(rs.next() + ":" + rs.getString(1));
            }
        }
    }
}

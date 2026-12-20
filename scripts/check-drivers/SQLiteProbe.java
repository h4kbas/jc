import java.sql.Connection;
import java.sql.DriverManager;
import java.sql.ResultSet;
import java.sql.Statement;

public class SQLiteProbe {
    public static void main(String[] args) throws Exception {
        Class.forName("org.sqlite.JDBC");
        try (Connection conn = DriverManager.getConnection("jdbc:sqlite::memory:");
             Statement stmt = conn.createStatement()) {
            stmt.executeUpdate("create table t (id integer primary key, name text)");
            stmt.executeUpdate("insert into t (name) values ('jc')");
            try (ResultSet rs = stmt.executeQuery("select id, name from t")) {
                System.out.println(rs.next() + ":" + rs.getString(2));
            }
        }
    }
}

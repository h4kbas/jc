import java.sql.*;
public class Main {
    public static void main(String[] args) {
        System.out.println(DriverManager.getDrivers().hasMoreElements());
    }
}

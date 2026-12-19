import java.io.*;
import java.sql.*;
import java.util.*;
import javax.sql.RowSet;
import javax.sql.rowset.*;
public class MainRowset {
    public static void main(String[] args) throws Exception {
        RowSetFactory f = RowSetProvider.newFactory();
        RowSetMetaDataImpl md = new RowSetMetaDataImpl();
        md.setColumnCount(2);
        md.setColumnName(1, "ID");
        md.setColumnLabel(1, "ID");
        md.setColumnType(1, Types.INTEGER);
        md.setColumnName(2, "NAME");
        md.setColumnLabel(2, "NAME");
        md.setColumnType(2, Types.VARCHAR);
        CachedRowSet c = f.createCachedRowSet();
        c.setTableName("USERS");
        c.setKeyColumns(new int[]{1});
        c.setMetaData(md);
        c.moveToInsertRow();
        c.updateInt(1, 1);
        c.updateString(2, "alice");
        c.insertRow();
        c.moveToCurrentRow();
        c.moveToInsertRow();
        c.updateInt(1, 2);
        c.updateString(2, "bob");
        c.insertRow();
        c.moveToCurrentRow();
        System.out.println("cached=" + c.size() + ":" + c.getTableName() + ":"
            + c.getMetaData().getColumnName(2) + ":" + Arrays.toString(c.getKeyColumns()));
        c.beforeFirst();
        while (c.next()) {
            System.out.println("row=" + c.getRow() + ":" + c.getInt(1) + ":" + c.getString(2));
        }
        CachedRowSet cp = c.createCopy();
        cp.first();
        cp.updateString(2, "ALICE");
        cp.updateRow();
        System.out.println("copy=" + cp.size() + ":" + cp.getString(2) + ":" + cp.columnUpdated(2));
        WebRowSet w = f.createWebRowSet();
        w.setMetaData(md);
        w.moveToInsertRow();
        w.updateInt(1, 7);
        w.updateString(2, "x&y");
        w.insertRow();
        w.moveToCurrentRow();
        StringWriter sw = new StringWriter();
        w.writeXml(sw);
        WebRowSet w2 = f.createWebRowSet();
        w2.readXml(new StringReader(sw.toString()));
        w2.first();
        System.out.println("web=" + w2.size() + ":" + w2.getInt(1) + ":" + w2.getString(2)
            + ":" + w2.getMetaData().getColumnType(1));
        JdbcRowSet j = f.createJdbcRowSet();
        System.out.println("jdbc=" + j.getClass().getSimpleName() + ":" + (j instanceof RowSet));
        RowSetFactory f2 = RowSetProvider.newFactory("com.sun.rowset.RowSetFactoryImpl", null);
        System.out.println("factory=" + (f2.createFilteredRowSet() instanceof FilteredRowSet)
            + ":" + (f2.createJoinRowSet() instanceof JoinRowSet));
    }
}

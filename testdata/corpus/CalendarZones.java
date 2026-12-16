import java.text.*;
import java.util.*;

// CalendarZones.java covers TimeZone tzdb offsets/DST and GregorianCalendar.
public class CalendarZones {
    static void show(GregorianCalendar c, String tag) {
        System.out.println(tag + "=" + c.get(Calendar.YEAR) + "-" + (c.get(Calendar.MONTH) + 1) + "-"
                + c.get(Calendar.DAY_OF_MONTH) + " " + c.get(Calendar.HOUR_OF_DAY) + ":" + c.get(Calendar.MINUTE)
                + " doy=" + c.get(Calendar.DAY_OF_YEAR) + " dow=" + c.get(Calendar.DAY_OF_WEEK)
                + " woy=" + c.get(Calendar.WEEK_OF_YEAR) + " wom=" + c.get(Calendar.WEEK_OF_MONTH)
                + " maxwom=" + c.getActualMaximum(Calendar.WEEK_OF_MONTH));
    }
    public static void main(String[] args) throws Exception {
        TimeZone ny = TimeZone.getTimeZone("America/New_York");
        TimeZone berlin = TimeZone.getTimeZone("Europe/Berlin");
        long jan = 1705320000000L;
        long jul = 1721016000000L;
        System.out.println("tz=" + ny.getID() + "|" + ny.getRawOffset() + "|" + ny.getDSTSavings() + "|"
                + ny.useDaylightTime() + "|" + ny.getOffset(jan) + "|" + ny.getOffset(jul));
        System.out.println("berlin=" + berlin.getOffset(jan) + "|" + berlin.getOffset(jul) + "|"
                + berlin.inDaylightTime(new Date(jan)) + "|" + berlin.inDaylightTime(new Date(jul)));
        System.out.println("gmt=" + TimeZone.getTimeZone("GMT+05:30").getID() + "|"
                + TimeZone.getTimeZone("GMT+05:30").getRawOffset() + "|" + TimeZone.getTimeZone("Bad/Zone").getID());
        System.out.println("ids=" + TimeZone.getAvailableIDs().length + "|" + !ny.hasSameRules(berlin));

        SimpleDateFormat sdf = new SimpleDateFormat("yyyy-MM-dd HH:mm:ss z Z", Locale.US);
        sdf.setTimeZone(ny);
        System.out.println("sdf=" + sdf.format(new Date(jan)) + "|" + sdf.format(new Date(jul)));
        System.out.println("parsed=" + sdf.parse("2024-03-10 03:30:00 EDT -0400").getTime());

        GregorianCalendar c = new GregorianCalendar(TimeZone.getTimeZone("America/New_York"), Locale.US);
        c.setTimeInMillis(jan);
        show(c, "jan");
        c.clear();
        c.set(2024, Calendar.MARCH, 9, 12, 0, 0);
        c.set(Calendar.MILLISECOND, 0);
        long before = c.getTimeInMillis();
        c.add(Calendar.DAY_OF_MONTH, 1);
        long after = c.getTimeInMillis();
        System.out.println("dst=" + (after - before) + "|" + c.get(Calendar.HOUR_OF_DAY));
        c.add(Calendar.HOUR_OF_DAY, 2);
        System.out.println("addh=" + c.get(Calendar.HOUR_OF_DAY) + "|" + c.getTimeInMillis());
        c.set(2024, Calendar.JANUARY, 31);
        c.add(Calendar.MONTH, 1);
        show(c, "clamp");
        c.set(2024, Calendar.FEBRUARY, 29);
        c.add(Calendar.YEAR, 1);
        show(c, "leap");
        c.set(2024, Calendar.MARCH, 15);
        c.roll(Calendar.MONTH, 11);
        show(c, "roll");
        c.setFirstDayOfWeek(Calendar.MONDAY);
        c.setMinimalDaysInFirstWeek(4);
        c.clear();
        c.set(2023, Calendar.JANUARY, 1);
        show(c, "eu");
        System.out.println("leap=" + c.isLeapYear(2024) + "|" + c.getActualMaximum(Calendar.DAY_OF_MONTH)
                + "|" + c.getActualMinimum(Calendar.DAY_OF_MONTH)
                + "|" + c.getMinimum(Calendar.WEEK_OF_MONTH));
        c.setLenient(false);
        boolean threw = false;
        c.set(Calendar.MONTH, 13);
        try {
            c.getTimeInMillis();
        } catch (IllegalArgumentException e) {
            threw = true;
        }
        System.out.println("lenient=" + threw);
        GregorianCalendar d = new GregorianCalendar(TimeZone.getTimeZone("UTC"), Locale.US);
        d.clear();
        d.set(2024, Calendar.FEBRUARY, 10);
        System.out.println("display=" + d.getDisplayName(Calendar.MONTH, Calendar.LONG, Locale.FRANCE));
    }
}

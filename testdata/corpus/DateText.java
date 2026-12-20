import java.text.DecimalFormat;
import java.text.NumberFormat;
import java.text.SimpleDateFormat;
import java.util.Date;
import java.util.Locale;
import java.util.TimeZone;

// DateText.java covers W4 date/number formatting: java.util.Date,
// SimpleDateFormat (format and parse, UTC and default zone), DecimalFormat,
// NumberFormat and the Formatter %t conversions.
public class DateText {
    public static void main(String[] args) throws Exception {
        Date epoch = new Date(0);
        Date sample = new Date(1700000000123L);
        System.out.println("epochs=" + epoch.getTime() + "," + sample.getTime());
        System.out.println("order=" + epoch.before(sample) + "," + sample.after(epoch)
                + "," + epoch.compareTo(sample) + "," + sample.equals(new Date(1700000000123L)));

        SimpleDateFormat iso = new SimpleDateFormat("yyyy-MM-dd HH:mm:ss.SSS", Locale.US);
        iso.setTimeZone(TimeZone.getTimeZone("UTC"));
        System.out.println("iso=" + iso.format(sample));
        System.out.println("zero=" + iso.format(epoch));
        System.out.println("zone=" + iso.getTimeZone().getID());

        SimpleDateFormat parsed = new SimpleDateFormat("dd/MM/yyyy", Locale.US);
        parsed.setTimeZone(TimeZone.getTimeZone("UTC"));
        Date when = parsed.parse("15/03/2021");
        System.out.println("parsed=" + when.getTime() + " back=" + parsed.format(when));

        SimpleDateFormat basic = new SimpleDateFormat("EEE MMM d hh:mm:ss a", Locale.US);
        basic.setTimeZone(TimeZone.getTimeZone("UTC"));
        System.out.println("basic=" + basic.format(new Date(86400000L + 3661000L)));

        SimpleDateFormat local = new SimpleDateFormat("yyyy-MM-dd'T'HH:mm:ss");
        System.out.println("local=" + local.format(epoch));

        DecimalFormat money = new DecimalFormat("#,##0.00");
        System.out.println("money=" + money.format(1234567.891) + "," + money.format(-0.5)
                + "," + money.format(42));
        System.out.println("padded=" + new DecimalFormat("000.###").format(7.1234)
                + "," + new DecimalFormat("0.0%").format(0.1234));
        NumberFormat plain = NumberFormat.getNumberInstance();
        NumberFormat percent = NumberFormat.getPercentInstance();
        System.out.println("nf=" + plain.format(1234567.891) + "," + percent.format(0.25));
        System.out.println("num=" + new DecimalFormat("#,##0.##").parse("1,234.5"));

        System.out.println("fmt=" + String.format("%tF %tT %tY %tL", sample, sample, sample, sample));
        System.out.println("fmt2=" + String.format("%tD %tR %ta", epoch, epoch, epoch));
    }
}

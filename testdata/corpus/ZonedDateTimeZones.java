// ZonedDateTimeZones.java covers named IANA ZoneIds, tzdb/DST offsets,
// local-time gaps and overlaps, and zone conversions.
import java.time.DateTimeException;
import java.time.Instant;
import java.time.LocalDate;
import java.time.LocalDateTime;
import java.time.LocalTime;
import java.time.ZoneId;
import java.time.ZoneOffset;
import java.time.ZonedDateTime;
import java.util.TimeZone;

public class ZonedDateTimeZones {
  static void show(String tag, ZonedDateTime z) {
    System.out.println(tag + "=" + z + "|off=" + z.getOffset() + "|zone=" + z.getZone()
        + "|epoch=" + z.toEpochSecond() + "|instant=" + z.toInstant());
  }

  public static void main(String[] args) {
    ZoneId ny = ZoneId.of("America/New_York");
    ZoneId berlin = ZoneId.of("Europe/Berlin");
    ZoneId tokyo = ZoneId.of("Asia/Tokyo");
    ZoneId sydney = ZoneId.of("Australia/Sydney");
    ZoneId lordHowe = ZoneId.of("Australia/Lord_Howe");
    ZoneId utcZone = ZoneId.of("UTC");

    System.out.println("ids=" + ny + "|" + berlin + "|" + tokyo + "|" + sydney + "|" + utcZone
        + "|" + ny.getId() + "|" + ZoneId.of("Z") + "|" + ZoneId.of("+05:30")
        + "|" + ZoneId.of("GMT+04:30"));
    System.out.println("equals=" + ny.equals(ZoneId.of("America/New_York")) + "|"
        + ny.equals(berlin) + "|" + utcZone.equals(ZoneId.of("Z")));
    System.out.println("systemDefault=" + (ZoneId.systemDefault() != null) + "|"
        + ZoneId.systemDefault().getId().equals(TimeZone.getDefault().getID()));
    boolean unknown = false;
    try {
      ZoneId.of("Bad/Zone");
    } catch (DateTimeException e) {
      unknown = true;
    }
    System.out.println("unknown=" + unknown);

    // Spring-forward gap in New York: 02:30 does not exist.
    ZonedDateTime gap = LocalDateTime.of(2024, 3, 10, 2, 30).atZone(ny);
    show("gap", gap);
    System.out.println("gapLocal=" + gap.toLocalDateTime() + "|" + gap.toLocalTime());
    show("gapOf", ZonedDateTime.of(LocalDate.of(2024, 3, 10), LocalTime.of(2, 30), ny));

    // Fall-back overlap in New York: 01:30 occurs twice.
    ZonedDateTime overlap = LocalDateTime.of(2024, 11, 3, 1, 30).atZone(ny);
    show("overlap", overlap);
    show("earlier", overlap.withEarlierOffsetAtOverlap());
    show("later", overlap.withLaterOffsetAtOverlap());

    // Instant conversions on either side of both New York transitions.
    long[] instants = {1710053999L, 1710054000L, 1730611799L, 1730611800L};
    for (int i = 0; i < instants.length; i++) {
      show("nyInstant" + i, ZonedDateTime.ofInstant(Instant.ofEpochSecond(instants[i]), ny));
    }
    show("instantAtZone", Instant.ofEpochSecond(1710054000L).atZone(ny));

    // European and Southern Hemisphere transitions.
    show("berlinGap", LocalDateTime.of(2024, 3, 31, 2, 30).atZone(berlin));
    ZonedDateTime berlinOverlap = LocalDateTime.of(2024, 10, 27, 2, 30).atZone(berlin);
    show("berlinOverlap", berlinOverlap);
    show("berlinLater", berlinOverlap.withLaterOffsetAtOverlap());
    show("sydneyGap", LocalDateTime.of(2024, 10, 6, 2, 30).atZone(sydney));
    ZonedDateTime sydneyOverlap = LocalDateTime.of(2024, 4, 7, 2, 30).atZone(sydney);
    show("sydneyOverlap", sydneyOverlap);
    show("sydneyLater", sydneyOverlap.withLaterOffsetAtOverlap());

    // Half-hour DST transition.
    show("lordHoweGap", LocalDateTime.of(2024, 10, 6, 2, 15).atZone(lordHowe));
    ZonedDateTime lordOverlap = LocalDateTime.of(2024, 4, 7, 1, 45).atZone(lordHowe);
    show("lordHoweOverlap", lordOverlap);
    show("lordHoweLater", lordOverlap.withLaterOffsetAtOverlap());

    // Non-DST named zone and zone-to-zone conversion.
    show("tokyo", LocalDateTime.of(2024, 6, 1, 12, 0).atZone(tokyo));
    show("utc", LocalDateTime.of(2024, 1, 1, 0, 0).atZone(utcZone));
    show("sameInstant", LocalDateTime.of(2024, 3, 10, 3, 30).atZone(ny)
        .withZoneSameInstant(berlin));
    show("fixedZone", LocalDateTime.of(2024, 1, 1, 0, 0).atZone(ZoneOffset.ofHours(2)));

    // Date-based and time-based arithmetic across DST.
    show("plusDays", LocalDateTime.of(2024, 3, 9, 12, 0).atZone(ny).plusDays(1));
    show("plusHours", LocalDateTime.of(2024, 3, 10, 1, 30).atZone(ny).plusHours(1));
    show("plusMonths", LocalDateTime.of(2024, 2, 29, 12, 0).atZone(ny).plusMonths(1));
    System.out.println("done");
  }
}

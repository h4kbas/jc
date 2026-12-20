import jdk.jfr.Recording;
import jdk.jfr.FlightRecorder;
import jdk.jfr.consumer.RecordingFile;
import jdk.jfr.consumer.RecordedEvent;
import java.nio.file.Files;
import java.nio.file.Path;
import java.time.Duration;

public class Main {
    public static void main(String[] args) throws Exception {
        Path p = Files.createTempFile("jc-jfr", ".jfr");
        try {
            try (Recording r = new Recording()) {
                r.enable("jdk.ThreadSleep").withThreshold(Duration.ZERO);
                r.start();
                Thread.sleep(2);
                r.stop();
                r.dump(p);
            }
            System.out.println(FlightRecorder.isAvailable());
            boolean found = false;
            try (RecordingFile f = new RecordingFile(p)) {
                while (f.hasMoreEvents()) {
                    RecordedEvent e = f.readEvent();
                    if (e.getEventType().getName().equals("jdk.ThreadSleep")) found = true;
                }
            }
            System.out.println(found);
        } finally {
            Files.deleteIfExists(p);
        }
    }
}

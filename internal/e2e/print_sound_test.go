package e2e

import (
	"os"
	"path/filepath"
	"strings"
	"testing"
)

// runJavaDifferential compiles a Java program with javac, runs it on HotSpot,
// then compiles it with jc and requires identical stdout and exit status.
func runJavaDifferential(t *testing.T, jc, main, source string) result {
	t.Helper()
	tmp := t.TempDir()
	classes := filepath.Join(tmp, "classes")
	if err := os.MkdirAll(classes, 0o755); err != nil {
		t.Fatal(err)
	}
	src := filepath.Join(tmp, main+".java")
	if err := os.WriteFile(src, []byte(source), 0o644); err != nil {
		t.Fatal(err)
	}
	javac(t, "--release", "8", "-Xlint:-options", "-d", classes, src)
	want := run(t, tmp, "java", "-cp", classes, main)
	if want.code != 0 {
		t.Fatalf("HotSpot run failed: code=%d\n%s\n%s", want.code, want.out, want.err)
	}
	bin := filepath.Join(tmp, main+"_jc")
	built := run(t, "", jc, "build", "-release", "8", "-cp", classes, "-o", bin, src)
	if built.code != 0 {
		t.Fatalf("jc build failed: code=%d\n%s\n%s", built.code, built.err, built.out)
	}
	got := run(t, tmp, bin)
	if got.code != want.code {
		t.Fatalf("exit code %d, want %d\n--- java ---\n%s\n--- jc ---\n%s\nstderr:\n%s", got.code, want.code, want.out, got.out, got.err)
	}
	if got.out != want.out {
		t.Fatalf("stdout mismatch\n--- java ---\n%s--- jc ---\n%s", want.out, got.out)
	}
	return got
}

// TestPrintAndSoundDifferential checks the standard javax.print attribute,
// flavor and document APIs plus sampled-audio and MIDI message/file roundtrips
// against HotSpot.
func TestPrintAndSoundDifferential(t *testing.T) {
	need(t, "javac", "java")
	jc := buildJC(t)

	t.Run("print", func(t *testing.T) {
		runJavaDifferential(t, jc, "PrintDifferential", printDifferentialProgram)
	})
	t.Run("sound", func(t *testing.T) {
		got := runJavaDifferential(t, jc, "SoundDifferential", soundDifferentialProgram)
		for _, line := range []string{
			"track=0/3/90/903c64,240/3/b0/b0077f,480/3/80/803c00,480/3/ff/ff2f00",
		} {
			if !strings.Contains(got.out, line) {
				t.Fatalf("missing EOT roundtrip line %q in:\n%s", line, got.out)
			}
		}
	})
}

// TestPrintRuntime exercises the virtual print service, document print job,
// attribute listeners and stream print service on native jc.
func TestPrintRuntime(t *testing.T) {
	need(t, "javac")
	jc := buildJC(t)
	tmp := t.TempDir()
	classes := filepath.Join(tmp, "classes")
	if err := os.MkdirAll(classes, 0o755); err != nil {
		t.Fatal(err)
	}
	src := filepath.Join(tmp, "PrintRuntime.java")
	if err := os.WriteFile(src, []byte(printRuntimeProgram), 0o644); err != nil {
		t.Fatal(err)
	}
	javac(t, "--release", "8", "-Xlint:-options", "-d", classes, src)
	bin := filepath.Join(tmp, "print_runtime")
	built := run(t, "", jc, "build", "-release", "8", "-cp", classes, "-o", bin, src)
	if built.code != 0 {
		t.Fatalf("jc build failed: code=%d\n%s\n%s", built.code, built.err, built.out)
	}
	got := run(t, tmp, bin)
	if got.code != 0 {
		t.Fatalf("print runtime failed: code=%d\n%s\n%s", got.code, got.out, got.err)
	}
	want := "default=true:JC Virtual Printer\n" +
		"services=1:JC Virtual Printer\n" +
		"flavors=8:true:11:true\n" +
		"serviceAttrs=5:JC Virtual Printer:1:idle\n" +
		"emptyJob=true:true\n" +
		"stream=1:application/postscript:hello print:false\n" +
		"disposed=true\n" +
		"jobAttrs=true:5:2:completed:1:1\n" +
		"events=[xfer106, done102, none105]:1\n"
	if got.out != want {
		t.Fatalf("stdout mismatch\n--- want ---\n%s--- got ---\n%s", want, got.out)
	}
}

const printDifferentialProgram = `import javax.print.*;
import javax.print.attribute.*;
import javax.print.attribute.standard.*;
import java.io.*;
import java.net.URI;
import java.util.*;

public class PrintDifferential {
    static void show(String label, Attribute a) {
        System.out.println(label + "=" + a.getName() + ":" + a.getCategory().getName() + ":" + a.toString());
    }
    public static void main(String[] args) throws Exception {
        DocFlavor fl = DocFlavor.STRING.TEXT_PLAIN;
        System.out.println("flavor=" + fl.getMimeType() + ":" + fl.getMediaType() + ":" + fl.getMediaSubtype() + ":" + fl.getRepresentationClassName() + ":" + fl.equals(DocFlavor.STRING.TEXT_PLAIN) + ":" + fl.equals(DocFlavor.STRING.TEXT_HTML));
        System.out.println("flavorParam=" + DocFlavor.BYTE_ARRAY.TEXT_PLAIN_UTF_8.getParameter("charset") + ":" + DocFlavor.BYTE_ARRAY.TEXT_PLAIN_UTF_8.getRepresentationClassName());

        show("copies", new Copies(3));
        show("jobName", new JobName("job", Locale.US));
        show("isoA4", MediaSizeName.ISO_A4);
        show("landscape", OrientationRequested.LANDSCAPE);
        show("duplex", Sides.DUPLEX);
        show("quality", PrintQuality.HIGH);
        show("color", Chromaticity.COLOR);
        show("jobState", JobState.COMPLETED);
        Date d = new Date(1234567890000L);
        System.out.println("date=" + new DateTimeAtCreation(d).getValue().getTime() + ":" + new DateTimeAtCreation(d).equals(new DateTimeAtCreation(d)));

        Destination dest = new Destination(URI.create("ipp://host/printer"));
        System.out.println("dest=" + dest.getURI().equals(URI.create("ipp://host/printer")) + ":" + dest.getCategory().getName());
        MediaSize a4 = MediaSize.getMediaSizeForName(MediaSizeName.ISO_A4);
        float[] sz = a4.getSize(MediaSize.MM);
        System.out.println("media=" + Math.round(sz[0]) + ":" + Math.round(sz[1]) + ":" + a4.getMediaSizeName());

        HashPrintRequestAttributeSet set = new HashPrintRequestAttributeSet();
        boolean first = set.add(new Copies(2));
        set.add(new Copies(4));
        System.out.println("add=" + first + ":" + set.size() + ":" + ((Copies) set.get(Copies.class)).getValue());
        set.add(new JobName("j", Locale.US));
        set.add(MediaSizeName.ISO_A4);
        set.add(OrientationRequested.LANDSCAPE);
        System.out.println("set=" + set.size() + ":" + set.containsKey(Copies.class) + ":" + set.containsKey(Sides.class) + ":" + set.containsValue(new Copies(4)) + ":" + set.isEmpty());
        HashPrintRequestAttributeSet copy = new HashPrintRequestAttributeSet(set);
        System.out.println("copy=" + copy.equals(set) + ":" + copy.size());
        HashPrintRequestAttributeSet copy2 = new HashPrintRequestAttributeSet();
        copy2.addAll(set);
        System.out.println("clone=" + set.equals(copy2) + ":" + copy2.size());
        set.remove(Copies.class);
        System.out.println("remove=" + set.size() + ":" + set.containsKey(Copies.class) + ":" + copy.containsKey(Copies.class));
        set.clear();
        System.out.println("clear=" + set.isEmpty() + ":" + set.size());

        DocAttributeSet das = new HashDocAttributeSet();
        das.add(new DocumentName("doc", Locale.US));
        SimpleDoc doc = new SimpleDoc("hello", fl, das);
        char[] cbuf = new char[16];
        int n = doc.getReaderForText().read(cbuf);
        System.out.println("doc=" + doc.getDocFlavor().equals(fl) + ":" + doc.getPrintData() + ":" + doc.getAttributes().containsKey(DocumentName.class) + ":" + new String(cbuf, 0, n));
        SimpleDoc bdoc = new SimpleDoc(new byte[]{65, 66}, DocFlavor.BYTE_ARRAY.AUTOSENSE, null);
        InputStream bis = bdoc.getStreamForBytes();
        byte[] bb = new byte[4];
        int bn = bis.read(bb);
        System.out.println("bdoc=" + bn + ":" + (char) bb[0] + (char) bb[1]);

        PrintException pe = new PrintException("oops");
        System.out.println("pex=" + pe.getMessage());
    }
}
`

const soundDifferentialProgram = `import javax.sound.sampled.*;
import javax.sound.midi.*;
import java.io.*;
import java.util.*;

public class SoundDifferential {
    static String hex(byte[] b, int n) {
        StringBuilder sb = new StringBuilder();
        for (int i = 0; i < n && i < b.length; i++) sb.append(String.format("%02x", b[i] & 255));
        return sb.toString();
    }
    static void dumpTrack(Track tr) {
        StringBuilder sb = new StringBuilder();
        for (int i = 0; i < tr.size(); i++) {
            MidiEvent e = tr.get(i);
            MidiMessage m = e.getMessage();
            byte[] d = m.getMessage();
            if (i > 0) sb.append(',');
            sb.append(e.getTick()).append('/').append(m.getLength()).append('/').append(String.format("%02x", m.getStatus() & 255)).append('/').append(hex(d, d.length));
        }
        System.out.println("track=" + sb);
    }
    public static void main(String[] args) throws Exception {
        AudioFormat f = new AudioFormat(AudioFormat.Encoding.PCM_SIGNED, 8000f, 16, 1, 2, 8000f, false);
        System.out.println("fmt=" + f.getEncoding() + ":" + (int) f.getSampleRate() + ":" + f.getSampleSizeInBits() + ":" + f.getChannels() + ":" + f.getFrameSize() + ":" + (int) f.getFrameRate() + ":" + f.isBigEndian() + ":" + f.matches(f));
        AudioFormat f2 = new AudioFormat(8000f, 16, 1, true, false);
        System.out.println("fmt2=" + f2.getEncoding() + ":" + f2.matches(f) + ":" + f2.getProperty("x"));
        Map<String, Object> props = new HashMap<String, Object>();
        props.put("k", "v");
        AudioFormat f3 = new AudioFormat(AudioFormat.Encoding.PCM_UNSIGNED, 8000f, 8, 1, 1, 8000f, false, props);
        System.out.println("fmt3=" + f3.getProperty("k") + ":" + f3.getEncoding().equals(AudioFormat.Encoding.PCM_UNSIGNED));

        byte[] pcm = new byte[]{0, 0, 0x00, 0x40, 0x00, (byte) 0xC0, 0x00, 0x20};
        AudioInputStream in = new AudioInputStream(new ByteArrayInputStream(pcm), f, 4);
        ByteArrayOutputStream wavOut = new ByteArrayOutputStream();
        int wavN = AudioSystem.write(in, AudioFileFormat.Type.WAVE, wavOut);
        byte[] wav = wavOut.toByteArray();
        AudioFileFormat wavFF = AudioSystem.getAudioFileFormat(new ByteArrayInputStream(wav));
        AudioInputStream wavIn = AudioSystem.getAudioInputStream(new ByteArrayInputStream(wav));
        byte[] wavRead = new byte[100];
        int wavGot = wavIn.read(wavRead);
        System.out.println("wav=" + wavN + ":" + wavFF.getType() + ":" + wavFF.getFrameLength() + ":" + wavFF.getByteLength() + ":" + wavIn.getFrameLength() + ":" + wavGot + ":" + wavIn.getFormat().getEncoding() + ":" + (int) wavIn.getFormat().getSampleRate() + ":" + wavIn.getFormat().getSampleSizeInBits() + ":" + wavIn.getFormat().getChannels() + ":" + wavIn.getFormat().isBigEndian() + ":" + hex(wavRead, wavGot));

        AudioFormat auFmt = new AudioFormat(AudioFormat.Encoding.PCM_SIGNED, 8000f, 16, 1, 2, 8000f, true);
        byte[] auPcm = new byte[]{0x00, 0x00, 0x40, 0x00, (byte) 0xC0, 0x00, 0x20, 0x00};
        AudioInputStream in2 = new AudioInputStream(new ByteArrayInputStream(auPcm), auFmt, 4);
        ByteArrayOutputStream auOut = new ByteArrayOutputStream();
        int auN = AudioSystem.write(in2, AudioFileFormat.Type.AU, auOut);
        byte[] au = auOut.toByteArray();
        AudioFileFormat auFF = AudioSystem.getAudioFileFormat(new ByteArrayInputStream(au));
        AudioInputStream auIn = AudioSystem.getAudioInputStream(new ByteArrayInputStream(au));
        byte[] auRead = new byte[100];
        int auGot = auIn.read(auRead);
        System.out.println("au=" + auN + ":" + auFF.getType() + ":" + auFF.getFrameLength() + ":" + auFF.getByteLength() + ":" + auIn.getFrameLength() + ":" + auGot + ":" + auIn.getFormat().getEncoding() + ":" + (int) auIn.getFormat().getSampleRate() + ":" + auIn.getFormat().getSampleSizeInBits() + ":" + auIn.getFormat().getChannels() + ":" + auIn.getFormat().isBigEndian() + ":" + hex(auRead, auGot));

        AudioInputStream srcConv = new AudioInputStream(new ByteArrayInputStream(new byte[]{0x12, 0x34, (byte) 0x80, 0x00}), f, 2);
        AudioFormat be = new AudioFormat(AudioFormat.Encoding.PCM_SIGNED, 8000f, 16, 1, 2, 8000f, true);
        boolean convSupported = AudioSystem.isConversionSupported(be, f);
        AudioInputStream conv = AudioSystem.getAudioInputStream(be, srcConv);
        byte[] convOut = new byte[4];
        int convGot = conv.read(convOut);
        System.out.println("conv=" + convSupported + ":" + conv.getFormat().isBigEndian() + ":" + conv.getFrameLength() + ":" + convGot + ":" + hex(convOut, convGot));

        ShortMessage sm = new ShortMessage();
        sm.setMessage(ShortMessage.PROGRAM_CHANGE, 2, 7);
        System.out.println("short=" + sm.getCommand() + ":" + sm.getChannel() + ":" + sm.getData1() + ":" + sm.getData2() + ":" + sm.getLength() + ":" + hex(sm.getMessage(), sm.getLength()) + ":" + hex(((ShortMessage) sm.clone()).getMessage(), sm.getLength()));
        ShortMessage sm2 = new ShortMessage(ShortMessage.PROGRAM_CHANGE, 2, 7, 9);
        System.out.println("short2=" + sm2.getCommand() + ":" + sm2.getChannel() + ":" + sm2.getData1() + ":" + sm2.getData2() + ":" + hex(sm2.getMessage(), sm2.getLength()));
        MetaMessage mm = new MetaMessage();
        mm.setMessage(0x51, new byte[]{7, (byte) 0xA1, 0x20}, 3);
        byte[] md = mm.getData();
        System.out.println("meta=" + mm.getType() + ":" + mm.getLength() + ":" + hex(mm.getMessage(), mm.getLength()) + ":" + hex(md, md.length));
        SysexMessage sx = new SysexMessage();
        sx.setMessage(SysexMessage.SYSTEM_EXCLUSIVE, new byte[]{0x7E, 0x7F}, 2);
        byte[] sd = sx.getData();
        System.out.println("sysex=" + sx.getStatus() + ":" + sx.getLength() + ":" + hex(sx.getMessage(), sx.getLength()) + ":" + hex(sd, sd.length));

        Sequence seq = new Sequence(Sequence.PPQ, 480);
        Track tr = seq.createTrack();
        tr.add(new MidiEvent(new ShortMessage(ShortMessage.NOTE_ON, 0, 60, 100), 0));
        tr.add(new MidiEvent(new ShortMessage(ShortMessage.CONTROL_CHANGE, 0, 7, 127), 240));
        tr.add(new MidiEvent(new ShortMessage(ShortMessage.NOTE_OFF, 0, 60, 0), 480));
        System.out.println("seq=" + seq.getDivisionType() + ":" + seq.getResolution() + ":" + seq.getTracks().length + ":" + tr.ticks() + ":" + seq.getTickLength() + ":" + seq.getMicrosecondLength());
        ByteArrayOutputStream midiOut = new ByteArrayOutputStream();
        int mn = MidiSystem.write(seq, 1, midiOut);
        byte[] mb = midiOut.toByteArray();
        MidiFileFormat mff = MidiSystem.getMidiFileFormat(new ByteArrayInputStream(mb));
        Sequence rseq = MidiSystem.getSequence(new ByteArrayInputStream(mb));
        Track rtr = rseq.getTracks()[0];
        System.out.println("midi=" + mn + ":" + mff.getType() + ":" + (int) mff.getDivisionType() + ":" + mff.getResolution() + ":" + hex(mb, mb.length));
        System.out.println("rseq=" + rseq.getDivisionType() + ":" + rseq.getResolution() + ":" + rseq.getTracks().length + ":" + rtr.size() + ":" + rtr.ticks() + ":" + rseq.getTickLength() + ":" + rseq.getMicrosecondLength());
        dumpTrack(rtr);

        Sequence seq2 = new Sequence(Sequence.PPQ, 480);
        Track tr2 = seq2.createTrack();
        tr2.add(new MidiEvent(new ShortMessage(ShortMessage.NOTE_ON, 0, 60, 100), 0));
        tr2.add(new MidiEvent(new MetaMessage(0x2f, new byte[0], 0), 100));
        ByteArrayOutputStream midiOut2 = new ByteArrayOutputStream();
        int mn2 = MidiSystem.write(seq2, 0, midiOut2);
        byte[] mb2 = midiOut2.toByteArray();
        Sequence rseq2 = MidiSystem.getSequence(new ByteArrayInputStream(mb2));
        System.out.println("existingEot=" + mn2 + ":" + rseq2.getTracks()[0].size() + ":" + hex(mb2, mb2.length));
        dumpTrack(rseq2.getTracks()[0]);

        System.out.println("types=" + Arrays.toString(MidiSystem.getMidiFileTypes()) + ":" + MidiSystem.isFileTypeSupported(0) + ":" + MidiSystem.isFileTypeSupported(1));
    }
}
`

const printRuntimeProgram = `import javax.print.*;
import javax.print.attribute.*;
import javax.print.attribute.standard.*;
import javax.print.event.*;
import java.io.*;
import java.util.*;

public class PrintRuntime {
    public static void main(String[] args) throws Exception {
        PrintService def = PrintServiceLookup.lookupDefaultPrintService();
        System.out.println("default=" + (def != null) + ":" + def.getName());
        PrintService[] svcs = PrintServiceLookup.lookupPrintServices(null, null);
        System.out.println("services=" + svcs.length + ":" + svcs[0].getName());
        System.out.println("flavors=" + def.getSupportedDocFlavors().length + ":" + def.isDocFlavorSupported(DocFlavor.STRING.TEXT_PLAIN) + ":" + def.getSupportedAttributeCategories().length + ":" + def.isAttributeCategorySupported(Copies.class));
        PrintServiceAttributeSet sa = def.getAttributes();
        PrinterName pn = (PrinterName) def.getAttribute(PrinterName.class);
        System.out.println("serviceAttrs=" + sa.size() + ":" + pn.getValue() + ":" + def.getDefaultAttributeValue(Copies.class) + ":" + def.getAttribute(PrinterState.class));
        PrintJobAttributeSet ja0 = def.createPrintJob().getAttributes();
        System.out.println("emptyJob=" + ja0.isEmpty() + ":" + def.equals(def));
        final List<String> events = new ArrayList<String>();
        final int[] attrEvents = new int[]{0};
        final ByteArrayOutputStream captured = new ByteArrayOutputStream();
        StreamPrintServiceFactory[] facs = StreamPrintServiceFactory.lookupStreamPrintServiceFactories(DocFlavor.STRING.TEXT_PLAIN, "application/postscript");
        StreamPrintService sps = facs[0].getPrintService(captured);
        DocPrintJob sjob = sps.createPrintJob();
        sjob.addPrintJobListener(new PrintJobListener() {
            public void printDataTransferCompleted(PrintJobEvent e) { events.add("xfer" + e.getPrintEventType()); }
            public void printJobCompleted(PrintJobEvent e) { events.add("done" + e.getPrintEventType()); }
            public void printJobFailed(PrintJobEvent e) { events.add("fail"); }
            public void printJobCanceled(PrintJobEvent e) { events.add("cancel"); }
            public void printJobNoMoreEvents(PrintJobEvent e) { events.add("none" + e.getPrintEventType()); }
            public void printJobRequiresAttention(PrintJobEvent e) { events.add("attn"); }
        });
        sjob.addPrintJobAttributeListener(new PrintJobAttributeListener() {
            public void attributeUpdate(PrintJobAttributeEvent e) { attrEvents[0]++; }
        }, null);
        HashPrintRequestAttributeSet req = new HashPrintRequestAttributeSet();
        req.add(new Copies(2));
        req.add(new JobName("job", Locale.US));
        sjob.print(new SimpleDoc("hello print", DocFlavor.STRING.TEXT_PLAIN, null), req);
        System.out.println("stream=" + facs.length + ":" + sps.getOutputFormat() + ":" + captured.toString("UTF-8") + ":" + sps.isDisposed());
        sps.dispose();
        System.out.println("disposed=" + sps.isDisposed());
        PrintJobAttributeSet ja = sjob.getAttributes();
        System.out.println("jobAttrs=" + sjob.getPrintService().equals(sps) + ":" + ja.size() + ":" + ((Copies) ja.get(Copies.class)).getValue() + ":" + ja.get(JobState.class) + ":" + ((IntegerSyntax) ja.get(NumberOfDocuments.class)).getValue() + ":" + ((IntegerSyntax) ja.get(JobImpressionsCompleted.class)).getValue());
        System.out.println("events=" + events + ":" + attrEvents[0]);
    }
}
`

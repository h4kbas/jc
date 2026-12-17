// release: 17
import javax.annotation.processing.*;
import javax.lang.model.SourceVersion;
import javax.lang.model.element.ElementKind;
import javax.lang.model.element.Modifier;
import javax.lang.model.element.NestingKind;
import javax.lang.model.element.TypeElement;
import javax.lang.model.type.TypeKind;
import javax.tools.*;
import java.io.*;
import java.net.URI;
import java.util.*;

class DefaultProc extends AbstractProcessor {
    public boolean process(Set<? extends TypeElement> annotations, RoundEnvironment roundEnv) {
        return false;
    }
}

@SupportedAnnotationTypes({"demo.Hello", "demo.World"})
@SupportedOptions({"first", "second"})
@SupportedSourceVersion(SourceVersion.RELEASE_17)
class AnnotatedProc extends DefaultProc {
    boolean initializedFlag() { return isInitialized(); }
    boolean runProcess(RoundEnvironment env) {
        return process(Collections.emptySet(), env);
    }
}

class CapturedClass extends SimpleJavaFileObject {
    final ByteArrayOutputStream bytes = new ByteArrayOutputStream();
    CapturedClass() { super(URI.create("mem:///Captured.class"), JavaFileObject.Kind.CLASS); }
    public OutputStream openOutputStream() { return bytes; }
}

class CapturingManager extends ForwardingJavaFileManager<StandardJavaFileManager> {
    CapturedClass captured;
    CapturingManager(StandardJavaFileManager delegate) { super(delegate); }
    public JavaFileObject getJavaFileForOutput(Location location, String className,
                                               JavaFileObject.Kind kind, FileObject sibling) throws IOException {
        if (kind == JavaFileObject.Kind.CLASS && className.equals("Captured")) {
            captured = new CapturedClass();
            return captured;
        }
        return super.getJavaFileForOutput(location, className, kind, sibling);
    }
}

public class JavaCompilerTools {
    static File tempDir(String tag) {
        File dir = new File("/tmp/jc-javac-" + tag + "-" + System.nanoTime());
        dir.mkdirs();
        return dir;
    }

    static void write(File file, String text) throws Exception {
        FileWriter writer = new FileWriter(file);
        writer.write(text);
        writer.close();
    }

    static class BadListener implements DiagnosticListener<JavaFileObject> {
        int errors;
        public void report(Diagnostic<? extends JavaFileObject> diagnostic) {
            if (diagnostic.getKind() == Diagnostic.Kind.ERROR) errors++;
        }
    }

    public static void main(String[] args) throws Exception {
        JavaCompiler compiler = ToolProvider.getSystemJavaCompiler();
        System.out.println("compiler=" + (compiler != null) + ":" + compiler.getClass().getName());
        StandardJavaFileManager fm = compiler.getStandardFileManager(null, null, null);
        System.out.println("fm=" + fm.getClass().getName());
        System.out.println("doc=" + ToolProvider.getSystemDocumentationTool().getClass().getName());
        System.out.println("toolLoader=" + (ToolProvider.getSystemToolClassLoader() == null));
        System.out.println("loc=" + StandardLocation.CLASS_OUTPUT.getName() + ":"
                + StandardLocation.CLASS_OUTPUT.isOutputLocation() + ":"
                + StandardLocation.CLASS_PATH.isOutputLocation());
        System.out.println("kind=" + JavaFileObject.Kind.SOURCE.extension + ":"
                + JavaFileObject.Kind.SOURCE + ":" + Diagnostic.Kind.ERROR);
        System.out.println("srcver=" + SourceVersion.latest() + ":"
                + SourceVersion.RELEASE_8.ordinal() + ":"
                + SourceVersion.isName("a.b.C") + ":" + SourceVersion.isKeyword("class")
                + ":" + SourceVersion.isIdentifier("9bad"));
        System.out.println("kinds=" + ElementKind.CLASS.isClass() + ":"
                + TypeKind.INT.isPrimitive() + ":" + Modifier.PUBLIC + ":" + NestingKind.TOP_LEVEL);
        System.out.println("completion=" + Completions.of("value", "message").getValue());

        DefaultProc plain = new DefaultProc();
        System.out.println("plain=" + new TreeSet<>(plain.getSupportedAnnotationTypes())
                + ":" + new TreeSet<>(plain.getSupportedOptions()) + ":" + plain.getSupportedSourceVersion());
        AnnotatedProc annotated = new AnnotatedProc();
        System.out.println("annotated=" + new TreeSet<>(annotated.getSupportedAnnotationTypes())
                + ":" + new TreeSet<>(annotated.getSupportedOptions()) + ":" + annotated.getSupportedSourceVersion());
        try {
            annotated.init(null);
            System.out.println("initNpe=false");
        } catch (NullPointerException ex) {
            System.out.println("initNpe=true:init=" + annotated.initializedFlag());
        }
        System.out.println("defaultProcess=" + annotated.runProcess(null));

        File dir = tempDir("run");
        File hello = new File(dir, "Hello.java");
        write(hello, "public class Hello { public static void main(String[] a) { System.out.println(\"hi\"); } }");
        File runOut = new File(dir, "classes");
        runOut.mkdirs();
        ByteArrayOutputStream runErr = new ByteArrayOutputStream();
        int rc = compiler.run(null, null, runErr, "-d", runOut.getPath(), hello.getPath());
        System.out.println("run=" + rc + ":" + (new File(runOut, "Hello.class").length() > 0));

        File bad = new File(dir, "Bad.java");
        write(bad, "public class Bad { int x = ; }");
        DiagnosticCollector<JavaFileObject> collector = new DiagnosticCollector<>();
        StandardJavaFileManager dfm = compiler.getStandardFileManager(collector, null, null);
        boolean badOk = compiler.getTask(null, dfm, collector, Arrays.asList("-d", runOut.getPath()),
                null, dfm.getJavaFileObjects(bad)).call();
        Diagnostic<? extends JavaFileObject> diag = collector.getDiagnostics().get(0);
        System.out.println("bad=" + badOk + ":" + collector.getDiagnostics().size() + ":"
                + diag.getKind() + ":" + diag.getLineNumber() + ":" + diag.getColumnNumber() + ":"
                + diag.getMessage(null).equals("illegal start of expression") + ":"
                + diag.getSource().getName().endsWith("Bad.java") + ":" + diag.getCode());

        File memOut = tempDir("mem");
        StandardJavaFileManager mfm = compiler.getStandardFileManager(null, null, null);
        mfm.setLocation(StandardLocation.CLASS_OUTPUT, Collections.singletonList(memOut));
        JavaFileObject memory = new SimpleJavaFileObject(URI.create("string:///p/Mem.java"),
                JavaFileObject.Kind.SOURCE) {
            public CharSequence getCharContent(boolean ignore) {
                return "package p; public class Mem { public int value() { return 7; } }";
            }
        };
        boolean memOk = compiler.getTask(null, mfm, null, Collections.emptyList(), null,
                Collections.singletonList(memory)).call();
        System.out.println("mem=" + memOk + ":" + new File(memOut, "p/Mem.class").exists() + ":"
                + mfm.hasLocation(StandardLocation.CLASS_OUTPUT) + ":"
                + mfm.getLocation(StandardLocation.CLASS_OUTPUT).iterator().next().equals(memOut));

        File capDir = tempDir("cap");
        File capSrc = new File(capDir, "Captured.java");
        write(capSrc, "public class Captured { public int v() { return 1; } }");
        StandardJavaFileManager capStd = compiler.getStandardFileManager(null, null, null);
        CapturingManager capFm = new CapturingManager(capStd);
        boolean capOk = compiler.getTask(null, capFm, null, Collections.emptyList(), null,
                capStd.getJavaFileObjects(capSrc)).call();
        System.out.println("capture=" + capOk + ":" + (capFm.captured != null
                && capFm.captured.bytes.size() > 0));

        BadListener listener = new BadListener();
        StandardJavaFileManager lfm = compiler.getStandardFileManager(null, null, null);
        boolean lintOk = compiler.getTask(null, lfm, listener, Arrays.asList("-d", runOut.getPath()),
                null, lfm.getJavaFileObjects(bad)).call();
        System.out.println("listener=" + lintOk + ":" + listener.errors);

        File procDir = tempDir("proc");
        File procSrc = new File(procDir, "GenProc.java");
        write(procSrc, "import javax.annotation.processing.*; import javax.lang.model.*; "
                + "import javax.lang.model.element.*; import javax.tools.*; import java.io.*; import java.util.*; "
                + "@SupportedAnnotationTypes(\"demo.Hello\") @SupportedSourceVersion(SourceVersion.RELEASE_17) "
                + "public class GenProc extends AbstractProcessor { "
                + "public boolean process(Set<? extends TypeElement> annos, RoundEnvironment round) { "
                + "TypeElement hello = processingEnv.getElementUtils().getTypeElement(\"demo.Hello\"); "
                + "for (Element e : round.getElementsAnnotatedWith(hello)) { try { "
                + "JavaFileObject f = processingEnv.getFiler().createSourceFile(\"demo.Generated\"); "
                + "Writer w = f.openWriter(); "
                + "w.write(\"package demo; public class Generated { public static int v(){ return 42; } }\"); "
                + "w.close(); } catch (Exception ex) { throw new RuntimeException(ex); } } return true; } }");
        File procClasses = new File(procDir, "classes");
        procClasses.mkdirs();
        int procCompile = compiler.run(null, null, null, "-d", procClasses.getPath(), procSrc.getPath());
        File procSrcDir = new File(procDir, "src/demo");
        procSrcDir.mkdirs();
        File app = new File(procSrcDir, "App.java");
        write(app, "package demo; import java.lang.annotation.*; @Retention(RetentionPolicy.RUNTIME) "
                + "@interface Hello {} @Hello public class App {}");
        File appOut = new File(procDir, "out");
        appOut.mkdirs();
        File genOut = new File(procDir, "gen");
        genOut.mkdirs();
        DiagnosticCollector<JavaFileObject> pdc = new DiagnosticCollector<>();
        StandardJavaFileManager pfm = compiler.getStandardFileManager(pdc, null, null);
        boolean processed = compiler.getTask(null, pfm, pdc, Arrays.asList(
                "-d", appOut.getPath(), "-s", genOut.getPath(),
                "-processorpath", procClasses.getPath(), "-processor", "GenProc"),
                null, pfm.getJavaFileObjects(app)).call();
        System.out.println("proc=" + procCompile + ":" + processed + ":"
                + new File(genOut, "demo/Generated.java").exists() + ":"
                + new File(appOut, "demo/Generated.class").exists());

        File mainDir = tempDir("main");
        File mainSrc = new File(mainDir, "One.java");
        write(mainSrc, "public class One {}");
        int mainCompile = com.sun.tools.javac.Main.compile(
                new String[]{"-d", mainDir.getPath(), mainSrc.getPath()});
        System.out.println("main=" + mainCompile + ":" + new File(mainDir, "One.class").exists());
    }
}

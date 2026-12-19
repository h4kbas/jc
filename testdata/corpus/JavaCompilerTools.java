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

    static String listSummary(StandardJavaFileManager fm, String pkg,
                              Set<JavaFileObject.Kind> kinds, boolean recurse) throws IOException {
        TreeSet<String> names = new TreeSet<>();
        for (JavaFileObject fo : fm.list(StandardLocation.CLASS_PATH, pkg, kinds, recurse)) {
            String path = fo.toUri().getPath();
            int slash = path.lastIndexOf('/');
            String base = slash >= 0 ? path.substring(slash + 1) : path;
            names.add(base + ":" + fo.getKind());
        }
        return names.toString();
    }

    static String diagCodeOf(JavaCompiler compiler, File dir, String name, String src)
            throws Exception {
        File file = new File(dir, name);
        write(file, src);
        DiagnosticCollector<JavaFileObject> dc = new DiagnosticCollector<>();
        StandardJavaFileManager fm = compiler.getStandardFileManager(dc, null, null);
        boolean ok = compiler.getTask(null, fm, dc, Collections.emptyList(), null,
                fm.getJavaFileObjects(file)).call();
        List<Diagnostic<? extends JavaFileObject>> ds = dc.getDiagnostics();
        Diagnostic<? extends JavaFileObject> d = ds.get(0);
        return ok + ":" + ds.size() + ":" + d.getKind() + ":" + d.getCode();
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

        DiagnosticCollector<JavaFileObject> fresh = new DiagnosticCollector<>();
        boolean freshEmpty = fresh.getDiagnostics() != null && fresh.getDiagnostics().isEmpty();
        fresh.report(diag);
        System.out.println("collector=" + freshEmpty + ":" + fresh.getDiagnostics().size()
                + ":" + (fresh.getDiagnostics().get(0) == diag));

        File typeBad = new File(dir, "TypeBad.java");
        String typeBadSrc = "public class TypeBad { void f() { int x = \"a\"; } }";
        write(typeBad, typeBadSrc);
        DiagnosticCollector<JavaFileObject> tdc = new DiagnosticCollector<>();
        StandardJavaFileManager tlfm = compiler.getStandardFileManager(tdc, null, null);
        boolean typeBadOk = compiler.getTask(null, tlfm, tdc, Collections.emptyList(), null,
                tlfm.getJavaFileObjects(typeBad)).call();
        Diagnostic<? extends JavaFileObject> td = tdc.getDiagnostics().get(0);
        System.out.println("span=" + typeBadOk + ":" + tdc.getDiagnostics().size() + ":"
                + td.getKind() + ":" + td.getCode() + ":" + td.getLineNumber() + ":"
                + td.getColumnNumber() + ":" + (td.getPosition() == typeBadSrc.indexOf("\"a\""))
                + ":" + (td.getEndPosition() > td.getPosition()) + ":"
                + td.getSource().getName().endsWith("TypeBad.java") + ":"
                + (td.getMessage(null).indexOf("incompatible types") >= 0));

        String memBadSrc = "package p; public class MemBad { void f() { int x = \"a\"; } }";
        JavaFileObject badMem = new SimpleJavaFileObject(URI.create("string:///p/MemBad.java"),
                JavaFileObject.Kind.SOURCE) {
            public CharSequence getCharContent(boolean ignore) { return memBadSrc; }
        };
        DiagnosticCollector<JavaFileObject> bmdc = new DiagnosticCollector<>();
        StandardJavaFileManager bmfm = compiler.getStandardFileManager(bmdc, null, null);
        boolean memBadOk = compiler.getTask(null, bmfm, bmdc, Collections.emptyList(), null,
                Collections.singletonList(badMem)).call();
        List<Diagnostic<? extends JavaFileObject>> memDiags = bmdc.getDiagnostics();
        Diagnostic<? extends JavaFileObject> md = memDiags.get(0);
        System.out.println("memspan=" + memBadOk + ":" + memDiags.size() + ":" + md.getKind()
                + ":" + md.getCode() + ":" + md.getLineNumber() + ":" + md.getColumnNumber()
                + ":" + (md.getPosition() == memBadSrc.indexOf("\"a\""))
                + ":" + (md.getEndPosition() > md.getPosition())
                + ":" + md.getSource().toUri().toString().endsWith("p/MemBad.java")
                + ":" + (md.getMessage(null).indexOf("incompatible types") >= 0));

        System.out.println("codes="
                + diagCodeOf(compiler, dir, "MissingVar.java",
                        "public class MissingVar { int x = missing; }")
                + "|" + diagCodeOf(compiler, dir, "Expected.java",
                        "public class Expected { int x = 1 }")
                + "|" + diagCodeOf(compiler, dir, "Eof.java",
                        "public class Eof { void f() {"));

        File listRoot = tempDir("list").getCanonicalFile();
        File listPkg = new File(listRoot, "pkg");
        File listSub = new File(listPkg, "sub");
        listSub.mkdirs();
        write(new File(listPkg, "A.java"), "package pkg; public class A {}");
        write(new File(listPkg, "B.class"), "not-a-class");
        write(new File(listPkg, "Note.html"), "<html></html>");
        write(new File(listPkg, "Other.txt"), "text");
        write(new File(listSub, "C.java"), "package pkg.sub; public class C {}");
        write(new File(listSub, "C.class"), "not-a-class");
        StandardJavaFileManager listFm = compiler.getStandardFileManager(null, null, null);
        listFm.setLocation(StandardLocation.CLASS_PATH, Collections.singletonList(listRoot));
        Set<JavaFileObject.Kind> allKinds = new LinkedHashSet<>(
                Arrays.asList(JavaFileObject.Kind.values()));
        Set<JavaFileObject.Kind> noKinds = new LinkedHashSet<>();
        System.out.println("list="
                + listSummary(listFm, "pkg", allKinds, false) + "|"
                + listSummary(listFm, "pkg", allKinds, true) + "|"
                + listSummary(listFm, "pkg", Collections.singleton(JavaFileObject.Kind.SOURCE), false) + "|"
                + listSummary(listFm, "pkg", Collections.singleton(JavaFileObject.Kind.SOURCE), true) + "|"
                + listSummary(listFm, "pkg", Collections.singleton(JavaFileObject.Kind.CLASS), false) + "|"
                + listSummary(listFm, "pkg", Collections.singleton(JavaFileObject.Kind.HTML), false) + "|"
                + listSummary(listFm, "pkg", noKinds, false) + "|"
                + listSummary(listFm, "pkg", noKinds, true));
        File classFile = new File(listSub, "C.class");
        JavaFileObject classFo = listFm.getJavaFileObjectsFromFiles(
                Collections.singletonList(classFile)).iterator().next();
        File sourceFile = new File(listPkg, "A.java");
        JavaFileObject sourceFo = listFm.getJavaFileObjectsFromFiles(
                Collections.singletonList(sourceFile)).iterator().next();
        System.out.println("infer=" + listFm.inferBinaryName(StandardLocation.CLASS_PATH, classFo)
                + ":" + listFm.inferBinaryName(StandardLocation.CLASS_PATH, sourceFo));

        File modDir = tempDir("mod");
        File modSrc = new File(modDir, "Mod.java");
        write(modSrc, "public class Mod {}");
        StandardJavaFileManager modFm = compiler.getStandardFileManager(null, null, null);
        JavaCompiler.CompilationTask modGood = compiler.getTask(null, modFm, null,
                Collections.emptyList(), null, modFm.getJavaFileObjects(modSrc));
        modGood.addModules(Collections.singletonList("java.base"));
        boolean modGoodOk = modGood.call();
        DiagnosticCollector<JavaFileObject> modDc = new DiagnosticCollector<>();
        StandardJavaFileManager modBadFm = compiler.getStandardFileManager(modDc, null, null);
        JavaCompiler.CompilationTask modBad = compiler.getTask(null, modBadFm, modDc,
                Collections.emptyList(), null, modBadFm.getJavaFileObjects(modSrc));
        modBad.addModules(Collections.singletonList("jc.no.such.module"));
        boolean modBadOk = modBad.call();
        Diagnostic<? extends JavaFileObject> modDiag = modDc.getDiagnostics().get(0);
        System.out.println("addModules=" + modGoodOk + ":" + modBadOk + ":"
                + modDc.getDiagnostics().size() + ":" + modDiag.getKind() + ":"
                + (modDiag.getMessage(null).indexOf("module not found") >= 0));

        System.out.println("options=" + compiler.isSupportedOption("--release") + ":"
                + compiler.isSupportedOption("--add-modules") + ":"
                + compiler.isSupportedOption("-processor") + ":"
                + compiler.isSupportedOption("--add-exports") + ":"
                + compiler.isSupportedOption("-proc:none") + ":"
                + compiler.isSupportedOption("-Werror") + ":"
                + compiler.isSupportedOption("-Xlint:all") + ":"
                + compiler.isSupportedOption("--bogus") + "|"
                + fm.isSupportedOption("-d") + ":"
                + fm.isSupportedOption("-classpath") + ":"
                + fm.isSupportedOption("-cp") + ":"
                + fm.isSupportedOption("-s") + ":"
                + fm.isSupportedOption("-h") + ":"
                + fm.isSupportedOption("-encoding") + ":"
                + fm.isSupportedOption("-processorpath") + ":"
                + fm.isSupportedOption("--module-path") + ":"
                + fm.isSupportedOption("--bogus"));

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

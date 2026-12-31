package e2e

import (
	"os"
	"path/filepath"
	"runtime"
	"strings"
	"testing"
)

func testExampleJar(t *testing.T, jarName, srcRel, main string) {
	t.Helper()
	testExampleJars(t, []string{jarName}, srcRel, main)
}

func testExampleJars(t *testing.T, jarNames []string, srcRel, main string) {
	t.Helper()
	need(t, "javac", "java")
	root := repoRoot(t)
	var jarPaths []string
	for _, jarName := range jarNames {
		jar, err := filepath.Abs(filepath.Join(root, "testdata/jars", jarName))
		if err != nil {
			t.Fatal(err)
		}
		if _, err := os.Stat(jar); err != nil {
			t.Skipf("%s missing; run scripts/fetch-test-jars.sh", jarName)
		}
		jarPaths = append(jarPaths, jar)
	}
	jc := buildJC(t)
	tmp := t.TempDir()
	classes := filepath.Join(tmp, "classes")
	if err := os.MkdirAll(classes, 0o755); err != nil {
		t.Fatal(err)
	}
	src := filepath.Join(root, srcRel)
	jarCP := strings.Join(jarPaths, string(os.PathListSeparator))
	javac(t, "--release", "8", "-d", classes, "-cp", jarCP, src)
	cp := classes + string(os.PathListSeparator) + jarCP
	want := run(t, "", "java", "-cp", cp, main)
	if want.code != 0 {
		t.Fatalf("java failed: %s", want.err)
	}
	bin := filepath.Join(tmp, main+"-bin")
	if r := run(t, "", jc, "build", "-release", "8", "-cp", jarCP, "-o", bin, src); r.code != 0 {
		t.Fatalf("jc build failed: %s\n%s", r.err, r.out)
	}
	got := run(t, "", bin)
	if got.code != 0 {
		t.Fatalf("jc binary failed: %s", got.err)
	}
	if got.out != want.out {
		t.Fatalf("stdout mismatch\n--- java ---\n%s\n--- jc ---\n%s", want.out, got.out)
	}
}

func TestCommonsCodecJar(t *testing.T) {
	testExampleJar(t, "commons-codec-1.16.0.jar", "examples/codec/CodecApp.java", "CodecApp")
}

func TestCommonsLangJar(t *testing.T) {
	testExampleJar(t, "commons-lang3-3.12.0.jar", "examples/commonslang/CommonsLangApp.java", "CommonsLangApp")
}

func TestJacksonCoreJar(t *testing.T) {
	testExampleJar(t, "jackson-core-2.17.1.jar", "examples/jackson/JacksonCoreApp.java", "JacksonCoreApp")
}

func TestJacksonDatabindJar(t *testing.T) {
	testExampleJars(t, []string{
		"jackson-databind-2.17.1.jar",
		"jackson-core-2.17.1.jar",
		"jackson-annotations-2.17.1.jar",
	}, "examples/jackson/JacksonDatabindApp.java", "JacksonDatabindApp")
}

func TestCommonsCollectionsJar(t *testing.T) {
	testExampleJar(t, "commons-collections4-4.4.jar", "examples/collections/CollectionsApp.java", "CollectionsApp")
}

func TestGsonJar(t *testing.T) {
	testExampleJar(t, "gson-2.10.1.jar", "examples/gson/GsonApp.java", "GsonApp")
}

func TestGsonRoundTripJar(t *testing.T) {
	testExampleJar(t, "gson-2.10.1.jar", "examples/gson/GsonRoundTripApp.java", "GsonRoundTripApp")
}

func TestGuavaJar(t *testing.T) {
	testExampleJar(t, "guava-33.0.0-jre.jar", "examples/guava/GuavaApp.java", "GuavaApp")
}

func TestCommonsCLIJar(t *testing.T) {
	testExampleJar(t, "commons-cli-1.6.0.jar", "examples/cli/CliApp.java", "CliApp")
}

func TestCommonsMathJar(t *testing.T) {
	testExampleJar(t, "commons-math3-3.6.1.jar", "examples/math/MathApp.java", "MathApp")
}

func TestBcryptJar(t *testing.T) {
	testExampleJar(t, "jbcrypt-0.4.jar", "examples/bcrypt/BcryptApp.java", "BcryptApp")
}

func TestSlf4jSimpleJar(t *testing.T) {
	testExampleJars(t, []string{"slf4j-api-2.0.13.jar", "slf4j-simple-2.0.13.jar"}, "examples/slf4j/Slf4jApp.java", "Slf4jApp")
}

func TestJsonSimpleJar(t *testing.T) {
	testExampleJar(t, "json-simple-1.1.1.jar", "examples/jsonsimple/JsonSimpleApp.java", "JsonSimpleApp")
}

func TestJNAExample(t *testing.T) {
	if runtime.GOOS == "windows" {
		t.Skip("JNA example loads the POSIX libc")
	}
	testExampleJar(t, "jna-5.14.0.jar", "examples/native/JnaApp.java", "JnaApp")
}

GO ?= go
JC := ./build/jc

# Go 1.22's internal Darwin linker omits LC_UUID unless a host build ID is
# requested; newer dyld aborts such binaries before main.
BUILD_LDFLAGS :=
ifeq ($(shell uname -s),Darwin)
BUILD_LDFLAGS := -ldflags="-B gobuildid"
endif
LLVM_PREFIX ?= $(shell ls -d /opt/homebrew/opt/llvm* 2>/dev/null | tail -1)
export PATH := $(LLVM_PREFIX)/bin:$(PATH)

.PHONY: build runtime install test fmt fmt-check vet clean examples verify tier2 tier3 tier4 bench bench-jbox2d fuzz diff-fuzz conformance conformance-jck module-parity

PREFIX ?= /usr/local

build:
	@mkdir -p build
	$(GO) build $(BUILD_LDFLAGS) -o $(JC) ./cmd/jc

runtime: build
	$(JC) runtime

install: build runtime
	install -d $(PREFIX)/bin $(PREFIX)/lib $(PREFIX)/include/jc
	install build/jc $(PREFIX)/bin/jc
	install "$$($(JC) runtime)" $(PREFIX)/lib/libjc.a
	install runtime/*.h $(PREFIX)/include/jc/

test:
	$(GO) test -timeout 45m ./...

fmt:
	gofmt -l -w cmd internal

fmt-check:
	@test -z "$$(gofmt -l cmd internal)" || { gofmt -l cmd internal; exit 1; }

vet:
	$(GO) vet ./...

verify: fmt-check vet test

tier2: build
	$(GO) test ./internal/e2e -run '^(TestT2DynamicPrograms|TestProxy.*|TestDynamic.*|TestClassLoader.*|TestLookupDefineClass.*|TestHiddenClasses.*|TestReflection.*|TestModuleServiceLoader.*|TestConstantBootstraps.*)$' -count=1 -timeout 20m
	$(GO) test ./internal/e2e -run '^TestCorpus$$/^(AnnotationBasics|AnnotationAdvanced|ProxyBasics|ProxyCompleteness|ReflectionBasics|ReflectionTypes|ReflectionRecords|Services|Resources)$$' -count=1 -timeout 20m

tier3: build
	$(GO) test ./internal/e2e -run '^(TestJNI.*|TestJNA|TestJDBC.*|TestSWTAndOpenGL)$$' -count=1 -timeout 20m

tier4: build
	$(GO) test ./internal/e2e -run '^(TestAWTPeersAndEventLoop|TestSwingComponentsAndScreenshots|TestJavaFXSceneGraphControlsAndProperties|TestJava2DRenderingAndFonts|TestImageIOAndImageCodecs|TestClipboardDragAndDrop|TestPrintAndSoundDifferential|TestPrintRuntime|TestHttpServerTimerGCThreads|TestNettyJarEcho|TestTomcatServletJar)$$' -count=1 -timeout 20m
	$(GO) test ./internal/e2e -run '^TestCorpus$$/^(HttpServerApi|HttpsServerApi|NettyEcho|ServletStyle)$$' -count=1 -timeout 20m

module-parity: build
	go test ./internal/e2e -run '^TestModuleParity' -count=1 -v
	go test ./internal/compile -run '^TestJDKModuleMap' -count=1 -v

bench: build
	$(GO) run ./cmd/jcbench -jc $(JC) -baseline benchmarks/baseline.json -out build/bench

bench-jbox2d: build
	./scripts/bench.sh

fuzz:
	$(GO) test ./internal/classfile -run Fuzz -fuzz FuzzParse -fuzztime 30s

N ?= 40
SEED ?= 1
diff-fuzz: build
	JC_DIFF_FUZZ=$(N) JC_DIFF_FUZZ_SEED=$(SEED) $(GO) test ./internal/e2e -run TestDifferentialFuzz -count=1

conformance:
	./scripts/run-conformance.sh

conformance-jck:
	./scripts/run-jck.sh

examples: build
	@mkdir -p build/examples
	$(JC) build -o build/examples/hello examples/hello/Hello.java
	$(JC) build -o build/examples/tour examples/tour/Tour.java
	$(JC) build -o build/examples/features examples/features/Features.java

clean:
	rm -rf build

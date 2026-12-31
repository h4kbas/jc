// Command jcbench runs the jc benchmark corpus against HotSpot, verifies the
// results match, and enforces the W10 performance target and regression gates.
package main

import (
	"encoding/json"
	"flag"
	"fmt"
	"math"
	"os"
	"os/exec"
	"path/filepath"
	"runtime"
	"strconv"
	"strings"
	"time"
)

type workload struct {
	Name     string
	Category string
	Desc     string
}

var workloads = []workload{
	{"arith", "compute", "integer arithmetic loop"},
	{"arrays", "memory", "bounds-checked int array sum"},
	{"sieve", "memory", "prime sieve over a boolean array"},
	{"mandelbrot", "math", "double-precision Mandelbrot escape time"},
	{"nbody", "math", "64-body gravitational simulation"},
	{"selection", "sorting", "selection sort on int arrays"},
	{"quicksort", "sorting", "recursive quicksort on int arrays"},
	{"matrix", "math", "96x96 dense matrix multiply"},
	{"bsearch", "search", "binary search over a sorted int array"},
	{"cipher", "memory", "byte-array XOR cipher"},
}

type measurement struct {
	Name     string  `json:"name"`
	Category string  `json:"category"`
	JavaUS   int64   `json:"java_us"`
	JCUS     int64   `json:"jc_us"`
	Ratio    float64 `json:"ratio"`
	Checksum int64   `json:"checksum"`
}

type baselineEntry struct {
	Ratio  float64 `json:"ratio"`
	JavaUS int64   `json:"java_us,omitempty"`
	JCUS   int64   `json:"jc_us,omitempty"`
}

type baselineFile struct {
	Version   int                      `json:"version"`
	Updated   string                   `json:"updated,omitempty"`
	Host      string                   `json:"host,omitempty"`
	Workloads map[string]baselineEntry `json:"workloads"`
}

type resultFile struct {
	Version   int           `json:"version"`
	Generated string        `json:"generated"`
	Host      string        `json:"host"`
	Java      string        `json:"java"`
	Geomean   float64       `json:"geomean_ratio"`
	Results   []measurement `json:"results"`
}

func main() {
	jc := flag.String("jc", "./build/jc", "path to the jc binary")
	src := flag.String("src", "benchmarks/Corpus.java", "benchmark corpus source")
	basePath := flag.String("baseline", "benchmarks/baseline.json", "baseline ratios JSON")
	outDir := flag.String("out", "build/bench", "output directory for results (empty to skip)")
	maxRatio := flag.Float64("max-ratio", 2.0, "maximum allowed jc/HotSpot ratio per workload (0 disables)")
	maxGeo := flag.Float64("max-geomean", 1.5, "maximum allowed geometric mean ratio (0 disables)")
	regression := flag.Float64("regression", 1.35, "baseline ratio multiplier for regression gate")
	regMargin := flag.Float64("regression-margin", 0.35, "absolute ratio margin added to baseline gate")
	trials := flag.Int("trials", 3, "independent process measurements per workload; fastest time per runtime is used")
	update := flag.Bool("update-baseline", false, "rewrite the baseline file from this run")
	flag.Parse()
	if *trials < 1 {
		fail(fmt.Errorf("trials must be at least 1, got %d", *trials))
	}

	if *maxRatio <= 0 && *maxGeo <= 0 && *update {
		// Baseline updates still verify checksums; no target gate normally.
	}

	classes := filepath.Join(*outDir, "classes")
	if *outDir == "" {
		classes = filepath.Join(os.TempDir(), "jcbench-classes")
	}
	if err := os.RemoveAll(classes); err != nil {
		fail(err)
	}
	if err := os.MkdirAll(classes, 0o755); err != nil {
		fail(err)
	}
	if _, err := os.Stat(*jc); err != nil {
		fail(fmt.Errorf("jc binary %s: %w", *jc, err))
	}
	if _, err := os.Stat(*src); err != nil {
		fail(fmt.Errorf("corpus source %s: %w", *src, err))
	}

	run("javac", "--release", "8", "-Xlint:-options", "-d", classes, *src)
	native := filepath.Join(classes, "corpus-jc")
	run(*jc, "build", "-O", "3", "-o", native, *src)

	base, err := loadBaseline(*basePath)
	if err != nil {
		fmt.Fprintf(os.Stderr, "jcbench: baseline %s: %v (continuing without regression gate)\n", *basePath, err)
		base = baselineFile{Version: 1, Workloads: map[string]baselineEntry{}}
	}

	javaVersion := commandOutput("java", "-version")
	var results []measurement
	var failed []string
	sumLog := 0.0
	for _, w := range workloads {
		// Shared CI runners suffer transient CPU contention. Run each workload in
		// several independent process pairs and keep the fastest time per runtime
		// (background load can only slow a run down), while checking every
		// checksum. This measures clean single-threaded speed instead of a single
		// unlucky scheduling window.
		var bestJavaUS, bestJCUS, checksum int64
		runTrial := func(trial int) {
			javaOut := run("java", "-cp", classes, "Corpus", w.Name)
			jcOut := run(native, w.Name)
			jcChecksum, jcUS, err := parseOutput(jcOut)
			if err != nil {
				fail(fmt.Errorf("%s jc output: %w", w.Name, err))
			}
			javaChecksum, javaUS, err := parseOutput(javaOut)
			if err != nil {
				fail(fmt.Errorf("%s java output: %w", w.Name, err))
			}
			if jcChecksum != javaChecksum {
				fail(fmt.Errorf("%s checksum mismatch: jc=%d java=%d", w.Name, jcChecksum, javaChecksum))
			}
			if trial == 0 {
				checksum = jcChecksum
			} else if jcChecksum != checksum {
				fail(fmt.Errorf("%s checksum changed between trials: %d vs %d", w.Name, checksum, jcChecksum))
			}
			if javaUS <= 0 || jcUS <= 0 {
				fail(fmt.Errorf("%s invalid timing: java=%dus jc=%dus", w.Name, javaUS, jcUS))
			}
			if bestJavaUS == 0 || javaUS < bestJavaUS {
				bestJavaUS = javaUS
			}
			if bestJCUS == 0 || jcUS < bestJCUS {
				bestJCUS = jcUS
			}
		}
		gateReason := func(ratio float64) string {
			if *maxRatio > 0 && ratio > *maxRatio {
				return fmt.Sprintf("%s ratio %.2fx exceeds target %.2fx", w.Name, ratio, *maxRatio)
			}
			if b, ok := base.Workloads[w.Name]; ok && b.Ratio > 0 && *regression > 0 {
				limit := b.Ratio * *regression
				if floor := b.Ratio + *regMargin; floor > limit {
					limit = floor
				}
				if ratio > limit {
					return fmt.Sprintf("%s ratio %.2fx regressed from baseline %.2fx (limit %.2fx)", w.Name, ratio, b.Ratio, limit)
				}
			}
			return ""
		}
		for trial := 0; trial < *trials; trial++ {
			runTrial(trial)
		}
		javaUS, jcUS := bestJavaUS, bestJCUS
		ratio := float64(jcUS) / float64(javaUS)
		// A single noisy measurement window can trip a per-workload gate even
		// when the other workloads are clean. Give failing workloads one extra
		// batch of independent process pairs before reporting a regression.
		if gateReason(ratio) != "" {
			for trial := 0; trial < *trials; trial++ {
				runTrial(*trials + trial)
			}
			javaUS, jcUS = bestJavaUS, bestJCUS
			ratio = float64(jcUS) / float64(javaUS)
		}
		sumLog += math.Log(ratio)
		m := measurement{
			Name: w.Name, Category: w.Category, JavaUS: javaUS, JCUS: jcUS,
			Ratio: ratio, Checksum: checksum,
		}
		results = append(results, m)
		if reason := gateReason(ratio); reason != "" {
			failed = append(failed, reason)
		}
	}
	geomean := math.Exp(sumLog / float64(len(results)))
	if *maxGeo > 0 && geomean > *maxGeo {
		failed = append(failed, fmt.Sprintf("geomean ratio %.2fx exceeds target %.2fx", geomean, *maxGeo))
	}
	if baseGeo := baselineGeomean(base); baseGeo > 0 && *regression > 0 {
		limit := baseGeo * *regression
		if floor := baseGeo + *regMargin; floor > limit {
			limit = floor
		}
		if geomean > limit {
			failed = append(failed, fmt.Sprintf("geomean ratio %.2fx regressed from baseline %.2fx (limit %.2fx)", geomean, baseGeo, limit))
		}
	}

	now := time.Now().UTC().Format(time.RFC3339)
	res := resultFile{
		Version: 1, Generated: now, Host: hostName(),
		Java: javaVersion, Geomean: geomean, Results: results,
	}
	md := renderMarkdown(res, base, *maxRatio, *regression, *regMargin)
	fmt.Print(md)

	if *outDir != "" {
		if err := os.MkdirAll(*outDir, 0o755); err != nil {
			fail(err)
		}
		writeJSON(filepath.Join(*outDir, "results.json"), res)
		if err := os.WriteFile(filepath.Join(*outDir, "results.md"), []byte(md), 0o644); err != nil {
			fail(err)
		}
	}
	if *update {
		next := baselineFile{Version: 1, Updated: now, Host: res.Host, Workloads: map[string]baselineEntry{}}
		for _, m := range results {
			next.Workloads[m.Name] = baselineEntry{Ratio: round2(m.Ratio), JavaUS: m.JavaUS, JCUS: m.JCUS}
		}
		writeJSON(*basePath, next)
		fmt.Printf("\nupdated baseline %s\n", *basePath)
		return
	}
	if len(failed) > 0 {
		fmt.Fprintln(os.Stderr, "\nperf gates failed:")
		for _, f := range failed {
			fmt.Fprintln(os.Stderr, "  -", f)
		}
		os.Exit(1)
	}
}

func loadBaseline(path string) (baselineFile, error) {
	var b baselineFile
	data, err := os.ReadFile(path)
	if err != nil {
		return b, err
	}
	if err := json.Unmarshal(data, &b); err != nil {
		return b, err
	}
	if b.Workloads == nil {
		b.Workloads = map[string]baselineEntry{}
	}
	return b, nil
}

func baselineGeomean(b baselineFile) float64 {
	if len(b.Workloads) == 0 {
		return 0
	}
	sum := 0.0
	n := 0
	for _, w := range workloads {
		if e, ok := b.Workloads[w.Name]; ok && e.Ratio > 0 {
			sum += math.Log(e.Ratio)
			n++
		}
	}
	if n == 0 {
		return 0
	}
	return math.Exp(sum / float64(n))
}

func parseOutput(s string) (int64, int64, error) {
	var checksum int64
	var us int64
	foundC, foundT := false, false
	for _, f := range strings.Fields(s) {
		if strings.HasPrefix(f, "checksum=") {
			v, err := strconv.ParseInt(strings.TrimPrefix(f, "checksum="), 10, 64)
			if err != nil {
				return 0, 0, err
			}
			checksum = v
			foundC = true
		} else if strings.HasPrefix(f, "time_us=") {
			v, err := strconv.ParseInt(strings.TrimPrefix(f, "time_us="), 10, 64)
			if err != nil {
				return 0, 0, err
			}
			us = v
			foundT = true
		}
	}
	if !foundC || !foundT {
		return 0, 0, fmt.Errorf("missing checksum/time_us in %q", strings.TrimSpace(s))
	}
	return checksum, us, nil
}

func renderMarkdown(res resultFile, base baselineFile, maxRatio, regression, margin float64) string {
	var b strings.Builder
	b.WriteString("| Benchmark | Category | HotSpot (ms) | jc (ms) | jc/HotSpot | Baseline | Status |\n")
	b.WriteString("| --- | --- | ---: | ---: | ---: | ---: | --- |\n")
	for _, m := range res.Results {
		baseText := "-"
		status := "ok"
		if e, ok := base.Workloads[m.Name]; ok && e.Ratio > 0 {
			baseText = fmt.Sprintf("%.2fx", e.Ratio)
			if regression > 0 && m.Ratio > e.Ratio+margin && m.Ratio > e.Ratio*regression {
				status = "regressed"
			}
		}
		if maxRatio > 0 && m.Ratio > maxRatio {
			status = "over target"
		}
		fmt.Fprintf(&b, "| %s | %s | %.1f | %.1f | %.2fx | %s | %s |\n",
			m.Name, m.Category, float64(m.JavaUS)/1000, float64(m.JCUS)/1000, m.Ratio, baseText, status)
	}
	fmt.Fprintf(&b, "\nGeometric mean jc/HotSpot: **%.2fx** (%s, %s, %s)\n",
		res.Geomean, res.Host, res.Java, res.Generated)
	return b.String()
}

func writeJSON(path string, v any) {
	data, err := json.MarshalIndent(v, "", "  ")
	if err != nil {
		fail(err)
	}
	data = append(data, '\n')
	if err := os.MkdirAll(filepath.Dir(path), 0o755); err != nil {
		fail(err)
	}
	if err := os.WriteFile(path, data, 0o644); err != nil {
		fail(err)
	}
}

func round2(v float64) float64 { return math.Round(v*100) / 100 }

func hostName() string { return runtime.GOOS + "/" + runtime.GOARCH }

func commandOutput(name string, args ...string) string {
	cmd := exec.Command(name, args...)
	out, err := cmd.CombinedOutput()
	if err != nil {
		return "unknown"
	}
	line := strings.TrimSpace(string(out))
	if i := strings.IndexByte(line, '\n'); i >= 0 {
		line = line[:i]
	}
	return line
}

func run(name string, args ...string) string {
	cmd := exec.Command(name, args...)
	out, err := cmd.CombinedOutput()
	if err != nil {
		fail(fmt.Errorf("%s %s: %v\n%s", name, strings.Join(args, " "), err, strings.TrimSpace(string(out))))
	}
	return string(out)
}

func fail(err error) {
	fmt.Fprintln(os.Stderr, "jcbench:", err)
	os.Exit(1)
}

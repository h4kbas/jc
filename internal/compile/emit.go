package compile

import (
	"fmt"
	"math"
	"sort"
	"strings"

	"github.com/h4kbas/jc/internal/classfile"
	"github.com/h4kbas/jc/internal/llvm"
)

// Compile lowers the whole world into a single LLVM module.
func (w *World) Compile(source string) (*llvm.Module, error) {
	mod := llvm.NewModule(source)
	declareRuntime(mod, w.Target)
	if err := w.buildEscapeSummaries(); err != nil {
		return nil, err
	}
	w.allocSpecs = map[string]*allocSpec{}
	mod.AddType("%jc_class = type { ptr, ptr, i32, i32, i32, i32, ptr, ptr, ptr, i32, i32, ptr, ptr, i32, i32, ptr, ptr, i32, i32, i32, i32, ptr, ptr, ptr, ptr, ptr, ptr, ptr, i32, i32, ptr, i32, i32 }")
	mod.AddType("%jc_iface_method = type { ptr, ptr, ptr }")
	mod.AddType("%jc_iface_map = type { ptr, i32, i32, ptr }")
	mod.AddType("%jc_run_entry = type { ptr, ptr }")
	mod.AddType("%jc_reflect_method = type { ptr, ptr, ptr, i32, i32, i32 }")
	mod.AddType("%jc_reflect_field = type { ptr, ptr, i64, i32, i32 }")
	mod.AddType("%jc_reflect_class = type { ptr, ptr, i32, ptr, i32, ptr }")
	mod.AddType("%jc_serial_field = type { ptr, ptr, i32, i32 }")
	mod.AddType("%jc_serial_class = type { ptr, i64, ptr, i32, i32 }")
	mod.AddType("%jc_resource = type { ptr, ptr, i32 }")
	mod.AddType("%jc_proxy_method = type { ptr, ptr, ptr, i32, i32 }")
	mod.AddType("%jc_annotation = type { ptr, ptr, i32, ptr, ptr }")
	mod.AddType("%jc_switch_label = type { i32, i32, ptr }")

	// Method bodies first: lowering discovers string and raw-string constants.
	for _, name := range w.Order {
		ci := w.Classes[name]
		if ci.CF == nil {
			continue
		}
		for _, m := range ci.CF.Methods {
			if m.Code == nil {
				continue
			}
			mi := ci.Methods[m.Name+m.Descriptor]
			if mi == nil || !w.IsReached(mi.Sym) {
				continue
			}
			if err := LowerMethod(w, ci, mi, mod); err != nil {
				if w.reflectionOnly[mi.Sym] {
					mod.RemoveFunc(mi.Sym)
					EmitReflectionStub(w, mod, mi)
					continue
				}
				return nil, err
			}
		}
	}

	// Emit any specialized factory clones requested by non-escaping call
	// sites discovered while lowering (including nested requests from clones).
	for {
		var pending []*allocSpec
		for _, sp := range w.allocSpecs {
			if !sp.emitted {
				pending = append(pending, sp)
			}
		}
		if len(pending) == 0 {
			break
		}
		sort.Slice(pending, func(i, j int) bool { return pending[i].sym < pending[j].sym })
		for _, sp := range pending {
			sp.emitted = true
			if err := lowerMethod(w, sp.ci, sp.mi, mod, &lowerOpts{sym: sp.sym, allocPC: sp.allocPC}); err != nil {
				return nil, err
			}
		}
	}
	if w.syntheticDirty {
		// Lambda call sites add closure classes while lowering runs. Their
		// layout is fixed when the class is created, so only the dispatch
		// tables need rebuilding.
		w.buildVtables()
	}
	for _, site := range w.LambdaSites {
		if err := w.EmitLambdaBody(mod, site); err != nil {
			return nil, err
		}
	}
	if err := w.EmitProxyBodies(mod); err != nil {
		return nil, err
	}
	if err := w.EmitComparatorBodies(mod); err != nil {
		return nil, err
	}
	proxySym, proxyCount := w.EmitProxyTable(mod)
	if err := w.EmitAnnoBodies(mod); err != nil {
		return nil, err
	}
	annoSym, annoCount := w.EmitAnnoTable(mod)
	reflectSym, reflectCount := w.EmitReflectTables(mod)
	serialSym, serialCount := w.EmitSerialTables(mod)
	resSym, resCount := w.EmitResources(mod)

	w.emitClassMeta(mod)
	w.emitSwitchTables(mod)
	w.emitStatics(mod)
	w.emitClassTable(mod)
	w.emitClassInits(mod)
	w.emitProgramInit(mod)
	runSym, runCount := w.emitRunEntries(mod)
	// Program init interns constant strings, so emit the data afterwards.
	w.emitDataStrings(mod)
	w.emitMain(mod, runSym, runCount, reflectSym, reflectCount, serialSym, serialCount, resSym, resCount, proxySym, proxyCount, annoSym, annoCount)
	return mod, nil
}

// emitRunEntries records the classes that implement run()V so the runtime can
// dispatch Thread.start() to the right override.
func (w *World) emitRunEntries(m *llvm.Module) (string, int) {
	type entry struct {
		ci  *ClassInfo
		sym string
	}
	var entries []entry
	for _, name := range w.Order {
		ci := w.Classes[name]
		if ci.CF == nil {
			continue
		}
		mi := ci.Methods["run()V"]
		if mi == nil || mi.Static || mi.Abstract || mi.M.Code == nil {
			continue
		}
		if !w.IsReached(mi.Sym) {
			continue
		}
		entries = append(entries, entry{ci: ci, sym: mi.Sym})
	}
	if len(entries) == 0 {
		return "", 0
	}
	var sb strings.Builder
	fmt.Fprintf(&sb, "@jc_run_entries = internal global [%d x %%jc_run_entry] [", len(entries))
	for i, e := range entries {
		if i > 0 {
			sb.WriteString(", ")
		}
		fmt.Fprintf(&sb, "%%jc_run_entry { ptr @%s, ptr @%s }", classSym(e.ci.Name), e.sym)
	}
	sb.WriteString("]")
	m.AddGlobal(sb.String())
	return "@jc_run_entries", len(entries)
}

func declareRuntime(m *llvm.Module, target string) {
	if strings.Contains(target, "windows") {
		// The mingw CRT exposes setjmp through the _setjmpex intrinsic on
		// Windows; on AArch64 it needs the function entry SP for unwinding.
		m.RawDecl("declare i32 @__intrinsic_setjmpex(ptr, ptr) returns_twice")
		m.RawDecl("declare ptr @llvm.sponentry.p0()")
		m.RawDecl("declare ptr @llvm.frameaddress.p0(i32 immarg)")
	} else {
		m.RawDecl("declare i32 @setjmp(ptr) returns_twice")
	}
	type fn struct {
		name   string
		ret    string
		params []string
	}
	list := []fn{
		{"jc_init", "void", nil},
		{"jc_register_classes", "void", []string{"ptr", "i32"}},
		{"jc_ensure_class", "void", []string{"ptr"}},
		{"jc_exit", "void", []string{"i32"}},
		{"jc_shutdown", "void", nil},
		{"jc_runtime_getRuntime", "i64", nil},
		{"jc_runtime_addShutdownHook", "void", []string{"i64", "i64"}},
		{"jc_runtime_removeShutdownHook", "i32", []string{"i64", "i64"}},
		{"jc_system_gc", "void", nil},
		{"jc_system_runFinalization", "void", nil},
		{"jc_ref_init_weak", "void", []string{"i64", "i64", "i64"}},
		{"jc_ref_init_soft", "void", []string{"i64", "i64", "i64"}},
		{"jc_ref_init_phantom", "void", []string{"i64", "i64", "i64"}},
		{"jc_ref_get", "i64", []string{"i64"}},
		{"jc_ref_clear", "void", []string{"i64"}},
		{"jc_ref_isEnqueued", "i32", []string{"i64"}},
		{"jc_ref_enqueue", "i32", []string{"i64"}},
		{"jc_refqueue_init", "void", []string{"i64"}},
		{"jc_refqueue_poll", "i64", []string{"i64"}},
		{"jc_refqueue_peek", "i64", []string{"i64"}},
		{"jc_refqueue_remove", "i64", []string{"i64"}},
		{"jc_refqueue_remove_timeout", "i64", []string{"i64", "i64"}},
		{"jc_alloc", "ptr", []string{"ptr"}},
		{"jc_newarray", "ptr", []string{"ptr", "i32", "i32"}},
		{"jc_multianewarray", "ptr", []string{"ptr", "i32", "ptr"}},
		{"jc_obj", "ptr", []string{"i64"}},
		{"jc_arraylength", "i32", []string{"i64"}},
		{"jc_arr_load", "i64", []string{"ptr", "i32", "i32"}},
		{"jc_arr_store", "void", []string{"ptr", "i32", "i64", "i32"}},
		{"jc_idiv", "i64", []string{"i64", "i64"}},
		{"jc_irem", "i64", []string{"i64", "i64"}},
		{"jc_ldiv", "i64", []string{"i64", "i64"}},
		{"jc_lrem", "i64", []string{"i64", "i64"}},
		{"jc_f2i", "i64", []string{"i64"}},
		{"jc_f2l", "i64", []string{"i64"}},
		{"jc_d2i", "i64", []string{"i64"}},
		{"jc_d2l", "i64", []string{"i64"}},
		{"jc_class_of", "ptr", []string{"i64"}},
		{"jc_instanceof", "i32", []string{"i64", "ptr"}},
		{"jc_checkcast", "i64", []string{"i64", "ptr"}},
		{"jc_itab_lookup", "ptr", []string{"ptr", "ptr", "ptr", "ptr"}},
		{"jc_ic_resolve", "ptr", []string{"ptr", "ptr", "ptr", "ptr", "ptr"}},
		{"jc_string_from_utf8", "i64", []string{"ptr", "i32"}},
		{"jc_str_length", "i32", []string{"i64"}},
		{"jc_str_charAt", "i32", []string{"i64", "i32"}},
		{"jc_str_hashCode", "i32", []string{"i64"}},
		{"jc_str_equals", "i32", []string{"i64", "i64"}},
		{"jc_str_isEmpty", "i32", []string{"i64"}},
		{"jc_str_concat", "i64", []string{"i64", "i64"}},
		{"jc_str_substring_from", "i64", []string{"i64", "i32"}},
		{"jc_str_substring", "i64", []string{"i64", "i32", "i32"}},
		{"jc_str_toString", "i64", []string{"i64"}},
		{"jc_sb_init", "void", []string{"i64"}},
		{"jc_sb_init_cap", "void", []string{"i64", "i32"}},
		{"jc_sb_init_str", "void", []string{"i64", "i64"}},
		{"jc_sb_append_str", "void", []string{"i64", "i64"}},
		{"jc_sb_append_char", "void", []string{"i64", "i32"}},
		{"jc_sb_append_int", "void", []string{"i64", "i32"}},
		{"jc_sb_append_long", "void", []string{"i64", "i64"}},
		{"jc_sb_append_bool", "void", []string{"i64", "i32"}},
		{"jc_sb_append_float", "void", []string{"i64", "i64"}},
		{"jc_sb_append_double", "void", []string{"i64", "i64"}},
		{"jc_sb_append_obj", "void", []string{"i64", "i64"}},
		{"jc_sb_reverse", "void", []string{"i64"}},
		{"jc_sb_to_string", "i64", []string{"i64"}},
		{"jc_sb_length", "i32", []string{"i64"}},
		{"jc_make_args", "i64", []string{"i32", "ptr", "ptr"}},
		{"jc_double_to_string", "i64", []string{"i64"}},
		{"jc_float_to_string", "i64", []string{"i64"}},
		{"jc_system_out", "i64", nil},
		{"jc_system_err", "i64", nil},
		{"jc_print_str", "void", []string{"i64"}},
		{"jc_print_int", "void", []string{"i32"}},
		{"jc_print_long", "void", []string{"i64"}},
		{"jc_print_char", "void", []string{"i32"}},
		{"jc_print_bool", "void", []string{"i32"}},
		{"jc_print_float", "void", []string{"i64"}},
		{"jc_print_double", "void", []string{"i64"}},
		{"jc_print_obj", "void", []string{"i64"}},
		{"jc_println_nl", "void", nil},
		{"jc_println_str", "void", []string{"i64"}},
		{"jc_println_int", "void", []string{"i32"}},
		{"jc_println_long", "void", []string{"i64"}},
		{"jc_println_char", "void", []string{"i32"}},
		{"jc_println_bool", "void", []string{"i32"}},
		{"jc_println_float", "void", []string{"i64"}},
		{"jc_println_double", "void", []string{"i64"}},
		{"jc_println_obj", "void", []string{"i64"}},
		{"jc_print_flush", "void", nil},
		{"jc_int_to_string", "i64", []string{"i32"}},
		{"jc_long_to_string", "i64", []string{"i64"}},
		{"jc_int_to_hex", "i64", []string{"i32"}},
		{"jc_int_to_octal", "i64", []string{"i32"}},
		{"jc_int_to_binary", "i64", []string{"i32"}},
		{"jc_long_to_hex", "i64", []string{"i64"}},
		{"jc_bool_to_string", "i64", []string{"i32"}},
		{"jc_char_to_string", "i64", []string{"i32"}},
		{"jc_string_to_int", "i32", []string{"i64"}},
		{"jc_string_to_int_radix", "i32", []string{"i64", "i32"}},
		{"jc_string_to_long_radix", "i64", []string{"i64", "i32"}},
		{"jc_double_parse", "i64", []string{"i64"}},
		{"jc_float_parse", "i64", []string{"i64"}},
		{"jc_double_valueOf_str", "i64", []string{"i64"}},
		{"jc_float_valueOf_str", "i64", []string{"i64"}},
		{"jc_int_valueOf_str", "i64", []string{"i64"}},
		{"jc_long_valueOf_str", "i64", []string{"i64"}},
		{"jc_string_to_long", "i64", []string{"i64"}},
		{"jc_system_nanoTime", "i64", nil},
		{"jc_system_currentTimeMillis", "i64", nil},
		{"jc_arrays_fill", "void", []string{"i64", "i64", "i32"}},
		{"jc_arraycopy", "void", []string{"i64", "i32", "i64", "i32", "i32"}},
		{"jc_arrays_sort_obj", "void", []string{"i64", "i32", "i32", "ptr"}},
		{"jc_arrays_sort_obj_cmp", "void", []string{"i64", "i32", "i32", "i64"}},
		{"jc_arrays_sort_obj_cmp_all", "void", []string{"i64", "i64"}},
		{"jc_arrays_sort_obj_cmp", "void", []string{"i64", "i32", "i32", "i64"}},
		{"jc_arrays_sort_obj_cmp_all", "void", []string{"i64", "i64"}},
		{"jc_arrays_sort_obj_all", "void", []string{"i64", "ptr"}},
		{"jc_arrays_sort_int", "void", []string{"i64"}},
		{"jc_arrays_sort_long", "void", []string{"i64"}},
		{"jc_arrays_sort_char", "void", []string{"i64"}},
		{"jc_arrays_sort_byte", "void", []string{"i64"}},
		{"jc_arrays_sort_short", "void", []string{"i64"}},
		{"jc_arrays_sort_float", "void", []string{"i64"}},
		{"jc_arrays_sort_double", "void", []string{"i64"}},
		{"jc_str_codePointAt", "i32", []string{"i64", "i32"}},
		{"jc_str_chars", "i64", []string{"i64"}},
		{"jc_str_code_points", "i64", []string{"i64"}},
		{"jc_str_isBlank", "i32", []string{"i64"}},
		{"jc_str_strip", "i64", []string{"i64"}},
		{"jc_str_strip_leading", "i64", []string{"i64"}},
		{"jc_str_strip_trailing", "i64", []string{"i64"}},
		{"jc_str_repeat", "i64", []string{"i64", "i32"}},
		{"jc_str_lines", "i64", []string{"i64"}},

		{"jc_str_toCharArray", "i64", []string{"i64"}},
		{"jc_str_init_chars", "void", []string{"i64", "i64"}},
		{"jc_str_init_chars_range", "void", []string{"i64", "i64", "i32", "i32"}},
		{"jc_str_init_str", "void", []string{"i64", "i64"}},
		{"jc_string_from_chars", "i64", []string{"i64"}},
		{"jc_pattern_compile", "i64", []string{"i64"}},
		{"jc_pattern_compile_flags", "i64", []string{"i64", "i32"}},
		{"jc_pattern_matcher", "i64", []string{"i64", "i64"}},
		{"jc_pattern_source", "i64", []string{"i64"}},
		{"jc_pattern_flags", "i32", []string{"i64"}},
		{"jc_pattern_matches", "i32", []string{"i64", "i64"}},
		{"jc_pattern_quote", "i64", []string{"i64"}},
		{"jc_quote_replacement", "i64", []string{"i64"}},
		{"jc_pattern_split", "i64", []string{"i64", "i64"}},
		{"jc_pattern_split_limit", "i64", []string{"i64", "i64", "i32"}},
		{"jc_matcher_matches", "i32", []string{"i64"}},
		{"jc_matcher_lookingAt", "i32", []string{"i64"}},
		{"jc_matcher_find", "i32", []string{"i64"}},
		{"jc_matcher_find_from", "i32", []string{"i64", "i32"}},
		{"jc_matcher_group", "i64", []string{"i64"}},
		{"jc_matcher_group_i", "i64", []string{"i64", "i32"}},
		{"jc_matcher_group_name", "i64", []string{"i64", "i64"}},
		{"jc_matcher_groupCount", "i32", []string{"i64"}},
		{"jc_matcher_start", "i32", []string{"i64"}},
		{"jc_matcher_end", "i32", []string{"i64"}},
		{"jc_matcher_start_i", "i32", []string{"i64", "i32"}},
		{"jc_matcher_end_i", "i32", []string{"i64", "i32"}},
		{"jc_matcher_start_name", "i32", []string{"i64", "i64"}},
		{"jc_matcher_end_name", "i32", []string{"i64", "i64"}},
		{"jc_matcher_pattern", "i64", []string{"i64"}},
		{"jc_matcher_reset", "void", []string{"i64"}},
		{"jc_matcher_reset_seq", "void", []string{"i64", "i64"}},
		{"jc_matcher_replaceAll", "i64", []string{"i64", "i64"}},
		{"jc_matcher_replaceFirst", "i64", []string{"i64", "i64"}},
		{"jc_string_matches", "i32", []string{"i64", "i64"}},
		{"jc_string_replaceAll", "i64", []string{"i64", "i64", "i64"}},
		{"jc_string_replaceFirst", "i64", []string{"i64", "i64", "i64"}},
		{"jc_string_split", "i64", []string{"i64", "i64"}},
		{"jc_list_init", "void", []string{"i64"}},
		{"jc_list_init_cap", "void", []string{"i64", "i32"}},
		{"jc_list_ensure", "void", []string{"i64", "i32"}},
		{"jc_list_add", "i32", []string{"i64", "i64"}},
		{"jc_list_addAll", "i32", []string{"i64", "i64"}},
		{"jc_list_size", "i32", []string{"i64"}},
		{"jc_list_get", "i64", []string{"i64", "i32"}},
		{"jc_list_to_array", "i64", []string{"i64", "i64"}},
		{"jc_map_init", "void", []string{"i64"}},
		{"jc_map_init_cap", "void", []string{"i64", "i32"}},
		{"jc_map_put", "i64", []string{"i64", "i64", "i64"}},
		{"jc_map_get", "i64", []string{"i64", "i64"}},
		{"jc_map_putIfAbsent", "i64", []string{"i64", "i64", "i64"}},
		{"jc_map_computeIfAbsent", "i64", []string{"i64", "i64", "i64"}},
		{"jc_map_computeIfPresent", "i64", []string{"i64", "i64", "i64"}},
		{"jc_map_compute", "i64", []string{"i64", "i64", "i64"}},
		{"jc_map_merge", "i64", []string{"i64", "i64", "i64", "i64"}},
		{"jc_map_replace", "i64", []string{"i64", "i64", "i64"}},
		{"jc_map_replace_kvv", "i32", []string{"i64", "i64", "i64", "i64"}},
		{"jc_map_forEach", "void", []string{"i64", "i64"}},
		{"jc_map_replaceAll", "void", []string{"i64", "i64"}},
		{"jc_map_search", "i64", []string{"i64", "i64"}},
		{"jc_map_search_threshold", "i64", []string{"i64", "i64", "i64"}},
		{"jc_tree_get_or", "i64", []string{"i64", "i64", "i64"}},
		{"jc_tree_clear", "void", []string{"i64"}},

		{"jc_map_contains", "i32", []string{"i64", "i64"}},
		{"jc_map_remove", "i64", []string{"i64", "i64"}},
		{"jc_map_size", "i32", []string{"i64"}},
		{"jc_map_clear", "void", []string{"i64"}},
		{"jc_enum_init", "void", []string{"i64", "i64", "i32"}},
		{"jc_enum_name", "i64", []string{"i64"}},
		{"jc_enum_ordinal", "i32", []string{"i64"}},
		{"jc_enum_compareTo", "i32", []string{"i64", "i64"}},
		{"jc_float_isinfinite", "i32", []string{"i64"}},
		{"jc_int_bits_to_float", "i64", []string{"i32"}},
		{"jc_float_bits", "i32", []string{"i64"}},
		{"jc_double_bits", "i64", []string{"i64"}},
		{"jc_float_compare", "i32", []string{"i64", "i64"}},
		{"jc_double_compare", "i32", []string{"i64", "i64"}},
		{"jc_char_isDigit", "i32", []string{"i32"}},
		{"jc_char_isLetter", "i32", []string{"i32"}},
		{"jc_char_isLetterOrDigit", "i32", []string{"i32"}},
		{"jc_char_isWhitespace", "i32", []string{"i32"}},
		{"jc_char_isSpaceChar", "i32", []string{"i32"}},
		{"jc_char_isUpperCase", "i32", []string{"i32"}},
		{"jc_char_isLowerCase", "i32", []string{"i32"}},
		{"jc_char_isAlphabetic", "i32", []string{"i32"}},
		{"jc_char_isJavaIdentifierStart", "i32", []string{"i32"}},
		{"jc_char_isJavaIdentifierPart", "i32", []string{"i32"}},
		{"jc_char_toUpperCase", "i32", []string{"i32"}},
		{"jc_char_toLowerCase", "i32", []string{"i32"}},
		{"jc_box", "i64", []string{"ptr", "i64"}},
		{"jc_box_init", "void", []string{"i64", "i64"}},
		{"jc_unbox", "i64", []string{"i64"}},
		{"jc_box_to_string", "i64", []string{"i64"}},
		{"jc_box_isnan", "i32", []string{"i64"}},
		{"jc_box_isinfinite", "i32", []string{"i64"}},
		{"jc_box_true", "i64", nil},
		{"jc_box_false", "i64", nil},
		{"jc_box_hashCode", "i32", []string{"i64"}},
		{"jc_box_equals", "i32", []string{"i64", "i64"}},
		{"jc_obj_clone", "i64", []string{"i64"}},
		{"jc_obj_hashCode", "i32", []string{"i64"}},
		{"jc_obj_equals", "i32", []string{"i64", "i64"}},
		{"jc_obj_toString", "i64", []string{"i64"}},
		{"jc_obj_class", "i64", []string{"i64"}},
		{"jc_class_getName", "i64", []string{"ptr"}},
		{"jc_false", "i32", nil},
		{"jc_true", "i32", nil},
		{"jc_noop", "void", nil},
		{"jc_str_indexOf_char", "i32", []string{"i64", "i32", "i32"}},
		{"jc_str_indexOf_str", "i32", []string{"i64", "i64", "i32"}},
		{"jc_str_trim", "i64", []string{"i64"}},
		{"jc_str_equalsIgnoreCase", "i32", []string{"i64", "i64"}},
		{"jc_str_startsWith", "i32", []string{"i64", "i64", "i32"}},
		{"jc_str_endsWith", "i32", []string{"i64", "i64"}},
		{"jc_str_compareTo", "i32", []string{"i64", "i64"}},
		{"jc_str_replace_char", "i64", []string{"i64", "i32", "i32"}},
		{"jc_str_toLowerCase", "i64", []string{"i64"}},
		{"jc_str_replace_str", "i64", []string{"i64", "i64", "i64"}},
		{"jc_str_toLowerCase_locale", "i64", []string{"i64", "i64"}},
		{"jc_str_toUpperCase_locale", "i64", []string{"i64", "i64"}},
		{"jc_locale_root", "i64", nil},
		{"jc_str_toUpperCase", "i64", []string{"i64"}},
		{"jc_reader_init", "void", []string{"i64", "i64"}},
		{"jc_reader_wrap", "void", []string{"i64", "i64"}},
		{"jc_reader_readLine", "i64", []string{"i64"}},
		{"jc_reader_read1", "i32", []string{"i64"}},
		{"jc_reader_read_arr", "i32", []string{"i64", "i64"}},
		{"jc_reader_read_arr_range", "i32", []string{"i64", "i64", "i32", "i32"}},
		{"jc_reader_skip", "i64", []string{"i64", "i64"}},
		{"jc_reader_mark", "void", []string{"i64", "i32"}},
		{"jc_reader_reset", "void", []string{"i64"}},
		{"jc_writer_init", "void", []string{"i64"}},
		{"jc_writer_write_str", "void", []string{"i64", "i64"}},
		{"jc_writer_write_char", "void", []string{"i64", "i32"}},
		{"jc_writer_write_str_range", "void", []string{"i64", "i64", "i32", "i32"}},
		{"jc_writer_write_chars", "void", []string{"i64", "i64", "i32", "i32"}},
		{"jc_writer_to_string", "i64", []string{"i64"}},
		{"jc_list_iterator", "i64", []string{"i64"}},
		{"jc_map_keySet", "i64", []string{"i64"}},
		{"jc_map_entrySet", "i64", []string{"i64"}},
		{"jc_set_iterator", "i64", []string{"i64"}},
		{"jc_collections_newSetFromMap", "i64", []string{"i64"}},
		{"jc_hashset_init", "void", []string{"i64"}},
		{"jc_hashset_init_cap", "void", []string{"i64", "i32"}},
		{"jc_hashset_init_coll", "void", []string{"i64", "i64"}},
		{"jc_set_addAll", "i32", []string{"i64", "i64"}},
		{"jc_set_containsAll", "i32", []string{"i64", "i64"}},
		{"jc_set_removeAll", "i32", []string{"i64", "i64"}},
		{"jc_set_retainAll", "i32", []string{"i64", "i64"}},
		{"jc_set_clear", "void", []string{"i64"}},
		{"jc_set_add", "i32", []string{"i64", "i64"}},
		{"jc_set_remove", "i32", []string{"i64", "i64"}},
		{"jc_set_size", "i32", []string{"i64"}},
		{"jc_set_contains", "i32", []string{"i64", "i64"}},
		{"jc_iter_hasNext", "i32", []string{"i64"}},
		{"jc_iter_next", "i64", []string{"i64"}},
		{"jc_iter_remove", "void", []string{"i64"}},
		{"jc_number_int", "i32", []string{"i64"}},
		{"jc_number_long", "i64", []string{"i64"}},
		{"jc_number_double", "i64", []string{"i64"}},
		{"jc_number_float", "i64", []string{"i64"}},
		{"jc_class_getSuperclass", "i64", []string{"i64"}},
		{"jc_class_getComponentType", "i64", []string{"i64"}},
		{"jc_class_isArray", "i32", []string{"ptr"}},
		{"jc_class_isSealed", "i32", []string{"i64"}},
		{"jc_class_getPermittedSubclasses", "i64", []string{"i64"}},
		{"jc_switch_type", "i32", []string{"i64", "i32", "ptr", "i32"}},
		{"jc_switch_enum", "i32", []string{"i64", "i32", "ptr", "i32"}},
		{"jc_modifier_isStatic", "i32", []string{"i32"}},
		{"jc_modifier_isPublic", "i32", []string{"i32"}},
		{"jc_modifier_isTransient", "i32", []string{"i32"}},
		{"jc_unsupported_obj", "i64", nil},
		{"jc_null_obj", "i64", nil},
		{"jc_bigint_init", "void", []string{"i64", "i64"}},
		{"jc_bigint_valueOf", "i64", []string{"i64"}},
		{"jc_bigint_bitLength", "i32", []string{"i64"}},
		{"jc_bigint_intValue", "i32", []string{"i64"}},
		{"jc_bigint_longValue", "i64", []string{"i64"}},
		{"jc_bigint_toString", "i64", []string{"i64"}},
		{"jc_bigint_zero", "i64", nil},
		{"jc_bigint_one", "i64", nil},
		{"jc_bigint_ten", "i64", nil},
		{"jc_bigdec_init", "void", []string{"i64", "i64"}},
		{"jc_bigdec_toString", "i64", []string{"i64"}},
		{"jc_bigdec_compareTo", "i32", []string{"i64", "i64"}},
		{"jc_bigdec_toBigInteger", "i64", []string{"i64"}},
		{"jc_bigdec_double", "i64", []string{"i64"}},
		{"jc_bigdec_zero", "i64", nil},
		{"jc_bigint_add", "i64", []string{"i64", "i64"}},
		{"jc_bigint_subtract", "i64", []string{"i64", "i64"}},
		{"jc_bigint_multiply", "i64", []string{"i64", "i64"}},
		{"jc_bigint_divide", "i64", []string{"i64", "i64"}},
		{"jc_bigint_remainder", "i64", []string{"i64", "i64"}},
		{"jc_bigint_mod", "i64", []string{"i64", "i64"}},
		{"jc_bigint_negate", "i64", []string{"i64"}},
		{"jc_bigint_abs", "i64", []string{"i64"}},
		{"jc_bigint_signum", "i32", []string{"i64"}},
		{"jc_bigint_compareTo", "i32", []string{"i64", "i64"}},
		{"jc_bigdec_add", "i64", []string{"i64", "i64"}},
		{"jc_bigdec_subtract", "i64", []string{"i64", "i64"}},
		{"jc_bigdec_multiply", "i64", []string{"i64", "i64"}},
		{"jc_bigdec_divide", "i64", []string{"i64", "i64", "i32", "i32"}},
		{"jc_bigdec_divide_mode", "i64", []string{"i64", "i64", "i32"}},
		{"jc_bigdec_set_long", "void", []string{"i64", "i64"}},
		{"jc_bigdec_divide_exact", "i64", []string{"i64", "i64"}},
		{"jc_bigdec_negate", "i64", []string{"i64"}},
		{"jc_bigdec_abs", "i64", []string{"i64"}},
		{"jc_bigdec_signum", "i32", []string{"i64"}},
		{"jc_bigdec_scale", "i32", []string{"i64"}},
		{"jc_bigdec_setScale", "i64", []string{"i64", "i32"}},
		{"jc_bigdec_setScale_mode", "i64", []string{"i64", "i32", "i32"}},
		{"jc_bigdec_equals", "i32", []string{"i64", "i64"}},
		{"jc_bigdec_hashCode", "i32", []string{"i64"}},
		{"jc_bigdec_longValue", "i64", []string{"i64"}},
		{"jc_bigdec_intValue", "i32", []string{"i64"}},
		{"jc_bigdec_valueOf", "i64", []string{"i64"}},
		{"jc_bigdec_valueOf_double", "i64", []string{"i64"}},

		{"jc_bigdec_one", "i64", nil},
		{"jc_bigdec_ten", "i64", nil},
		{"jc_unsupported_int", "i32", nil},
		{"jc_unsupported_void", "void", nil},
		{"jc_unsupported_method", "void", []string{"ptr"}},
		{"jc_reflect_array_get", "i64", []string{"i64", "i32"}},
		{"jc_reflect_array_set", "void", []string{"i64", "i32", "i64"}},
		{"jc_class_isInstance", "i32", []string{"ptr", "i64"}},
		{"jc_class_isAssignableFrom", "i32", []string{"ptr", "ptr"}},
		{"jc_throwable_init", "void", []string{"i64", "i64"}},
		{"jc_throwable_init_obj", "void", []string{"i64", "i64"}},
		{"jc_throwable_init_cause", "void", []string{"i64", "i64", "i64"}},
		{"jc_throwable_init_cause_only", "void", []string{"i64", "i64"}},
		{"jc_throwable_getMessage", "i64", []string{"i64"}},
		{"jc_throwable_getCause", "i64", []string{"i64"}},
		{"jc_throwable_initCause", "i64", []string{"i64", "i64"}},
		{"jc_throwable_fillInStackTrace", "i64", []string{"i64"}},
		{"jc_throwable_fillInStackTraceVirtual", "i64", []string{"i64"}},
		{"jc_eie_init_cause", "void", []string{"i64", "i64"}},
		{"jc_throwable_to_string", "i64", []string{"i64"}},
		{"jc_print_stack_trace", "void", []string{"i64"}},
		{"jc_throw", "void", []string{"i64"}},
		{"jc_throw_null", "void", nil},
		{"jc_throw_index", "void", []string{"i32", "i32"}},
		{"jc_pending", "i64", nil},
		{"jc_take_pending", "i64", nil},
		{"jc_frame_meta", "void", []string{"ptr", "ptr"}},
		{"jc_frame_source", "void", []string{"ptr"}},
		{"jc_frame_arm", "void", nil},
		{"jc_set_pc_line", "void", []string{"i32", "i32"}},
		{"jc_enable_traces", "void", nil},
		{"jc_throwable_getStackTrace", "i64", []string{"i64"}},
		{"jc_throwable_addSuppressed", "void", []string{"i64", "i64"}},
		{"jc_throwable_getSuppressed", "i64", []string{"i64"}},
		{"jc_ste_class", "i64", []string{"i64"}},
		{"jc_ste_method", "i64", []string{"i64"}},
		{"jc_ste_file", "i64", []string{"i64"}},
		{"jc_ste_line", "i32", []string{"i64"}},
		{"jc_ste_toString", "i64", []string{"i64"}},
		{"jc_frame_push", "ptr", nil},
		{"jc_frame_pop", "void", nil},
		{"jc_set_pc", "void", []string{"i32"}},
		{"jc_get_pc", "i32", nil},
		{"jc_rethrow", "void", nil},
		{"jc_math_abs_i", "i32", []string{"i32"}},
		{"jc_math_abs_l", "i64", []string{"i64"}},
		{"jc_math_min_i", "i32", []string{"i32", "i32"}},
		{"jc_math_max_i", "i32", []string{"i32", "i32"}},
		{"jc_math_min_l", "i64", []string{"i64", "i64"}},
		{"jc_math_max_l", "i64", []string{"i64", "i64"}},
		{"jc_math_sqrt", "i64", []string{"i64"}},
		{"jc_math_sin", "i64", []string{"i64"}},
		{"jc_math_cos", "i64", []string{"i64"}},
		{"jc_math_tan", "i64", []string{"i64"}},
		{"jc_math_asin", "i64", []string{"i64"}},
		{"jc_math_acos", "i64", []string{"i64"}},
		{"jc_math_atan", "i64", []string{"i64"}},
		{"jc_math_exp", "i64", []string{"i64"}},
		{"jc_math_log", "i64", []string{"i64"}},
		{"jc_math_log10", "i64", []string{"i64"}},
		{"jc_math_log1p", "i64", []string{"i64"}},
		{"jc_math_expm1", "i64", []string{"i64"}},
		{"jc_math_ieeeremainder", "i64", []string{"i64", "i64"}},
		{"jc_math_cbrt", "i64", []string{"i64"}},
		{"jc_math_floor", "i64", []string{"i64"}},
		{"jc_math_ceil", "i64", []string{"i64"}},
		{"jc_math_rint", "i64", []string{"i64"}},
		{"jc_math_toRadians", "i64", []string{"i64"}},
		{"jc_math_toDegrees", "i64", []string{"i64"}},
		{"jc_math_absd", "i64", []string{"i64"}},
		{"jc_math_absf", "i64", []string{"i64"}},
		{"jc_math_ulp", "i64", []string{"i64"}},
		{"jc_math_signum", "i64", []string{"i64"}},
		{"jc_math_pow", "i64", []string{"i64", "i64"}},
		{"jc_math_atan2", "i64", []string{"i64", "i64"}},
		{"jc_math_hypot", "i64", []string{"i64", "i64"}},
		{"jc_math_copysign", "i64", []string{"i64", "i64"}},
		{"jc_math_max_d", "i64", []string{"i64", "i64"}},
		{"jc_math_min_d", "i64", []string{"i64", "i64"}},
		{"jc_math_max_f", "i64", []string{"i64", "i64"}},
		{"jc_math_min_f", "i64", []string{"i64", "i64"}},
		{"jc_math_round_d", "i64", []string{"i64"}},
		{"jc_math_round_f", "i32", []string{"i64"}},
		{"jc_double_isnan", "i32", []string{"i64"}},
		{"jc_double_isinfinite", "i32", []string{"i64"}},
		{"jc_float_isnan", "i32", []string{"i64"}},
		{"jc_double_isfinite", "i32", []string{"i64"}},
		{"jc_float_isfinite", "i32", []string{"i64"}},
		{"jc_system_in", "i64", nil},
		{"jc_monitor_enter", "void", []string{"i64"}},
		{"jc_monitor_exit", "void", []string{"i64"}},
		{"jc_monitor_wait", "void", []string{"i64", "i64"}},
		{"jc_monitor_wait2", "void", []string{"i64", "i64", "i32"}},
		{"jc_monitor_notify", "void", []string{"i64", "i32"}},
		{"jc_register_run_entries", "void", []string{"ptr", "i32"}},
		{"jc_thread_init", "void", []string{"i64"}},
		{"jc_thread_init_r", "void", []string{"i64", "i64"}},
		{"jc_thread_init_name", "void", []string{"i64", "i64"}},
		{"jc_thread_init_rn", "void", []string{"i64", "i64", "i64"}},
		{"jc_thread_init_ex", "void", []string{"i64", "i64", "i64", "i64"}},
		{"jc_thread_init_ex_stack", "void", []string{"i64", "i64", "i64", "i64", "i64"}},
		{"jc_thread_init_group_name", "void", []string{"i64", "i64", "i64"}},
		{"jc_thread_start", "void", []string{"i64"}},
		{"jc_thread_join", "void", []string{"i64"}},
		{"jc_thread_join_ms", "void", []string{"i64", "i64"}},
		{"jc_thread_join_nanos", "void", []string{"i64", "i64", "i32"}},
		{"jc_thread_sleep", "void", []string{"i64"}},
		{"jc_thread_sleep2", "void", []string{"i64", "i32"}},
		{"jc_thread_current", "i64", nil},
		{"jc_thread_getName", "i64", []string{"i64"}},
		{"jc_thread_setName", "void", []string{"i64", "i64"}},
		{"jc_thread_toString", "i64", []string{"i64"}},
		{"jc_thread_isAlive", "i32", []string{"i64"}},
		{"jc_thread_interrupt", "void", []string{"i64"}},
		{"jc_thread_isInterrupted", "i32", []string{"i64"}},
		{"jc_thread_interrupted_clear", "i32", nil},
		{"jc_thread_id", "i64", []string{"i64"}},
		{"jc_thread_yield", "void", nil},
		{"jc_thread_setDaemon", "void", []string{"i64", "i32"}},
		{"jc_thread_isDaemon", "i32", []string{"i64"}},
		{"jc_thread_noop", "void", []string{"i64"}},
		{"jc_thread_setDefaultUncaughtExceptionHandler", "void", []string{"i64"}},
		{"jc_thread_getDefaultUncaughtExceptionHandler", "i64", nil},
		{"jc_thread_setUncaughtExceptionHandler", "void", []string{"i64", "i64"}},
		{"jc_thread_getUncaughtExceptionHandler", "i64", []string{"i64"}},
		{"jc_thread_priority", "i32", []string{"i64"}},
		{"jc_thread_holds_lock", "i32", []string{"i64"}},
		{"jc_thread_setPriority", "void", []string{"i64", "i32"}},
		{"jc_thread_getThreadGroup", "i64", []string{"i64"}},
		{"jc_thread_setContextClassLoader", "void", []string{"i64", "i64"}},
		{"jc_thread_getContextClassLoader", "i64", []string{"i64"}},
		{"jc_thread_shutdown", "void", nil},
		{"jc_threadgroup_init_name", "void", []string{"i64", "i64"}},
		{"jc_threadgroup_init", "void", []string{"i64", "i64", "i64"}},
		{"jc_threadgroup_getName", "i64", []string{"i64"}},
		{"jc_threadgroup_getParent", "i64", []string{"i64"}},
		{"jc_threadgroup_activeCount", "i32", []string{"i64"}},
		{"jc_threadgroup_enumerate", "i32", []string{"i64", "i64", "i32"}},
		{"jc_threadgroup_isDaemon", "i32", []string{"i64"}},
		{"jc_threadgroup_setDaemon", "void", []string{"i64", "i32"}},
		{"jc_threadgroup_destroy", "void", []string{"i64"}},
		{"jc_threadgroup_parentOf", "i32", []string{"i64", "i64"}},
		{"jc_threadgroup_getMaxPriority", "i32", []string{"i64"}},
		{"jc_threadgroup_setMaxPriority", "void", []string{"i64", "i32"}},
		{"jc_threadgroup_uncaughtException", "void", []string{"i64", "i64", "i64"}},
		{"jc_threadgroup_toString", "i64", []string{"i64"}},
		{"jc_threadgroup_interrupt", "void", []string{"i64"}},
		{"jc_file_init_str", "void", []string{"i64", "i64"}},
		{"jc_file_init_parent_str", "void", []string{"i64", "i64", "i64"}},
		{"jc_file_init_parent", "void", []string{"i64", "i64", "i64"}},
		{"jc_file_getName", "i64", []string{"i64"}},
		{"jc_file_getPath", "i64", []string{"i64"}},
		{"jc_file_toString", "i64", []string{"i64"}},
		{"jc_file_getAbsolutePath", "i64", []string{"i64"}},
		{"jc_file_getCanonicalPath", "i64", []string{"i64"}},
		{"jc_file_getParent", "i64", []string{"i64"}},
		{"jc_file_getParentFile", "i64", []string{"i64"}},
		{"jc_file_getAbsoluteFile", "i64", []string{"i64"}},
		{"jc_file_getCanonicalFile", "i64", []string{"i64"}},
		{"jc_file_exists", "i32", []string{"i64"}},
		{"jc_file_isFile", "i32", []string{"i64"}},
		{"jc_file_isDirectory", "i32", []string{"i64"}},
		{"jc_file_isHidden", "i32", []string{"i64"}},
		{"jc_file_canRead", "i32", []string{"i64"}},
		{"jc_file_canWrite", "i32", []string{"i64"}},
		{"jc_file_canExecute", "i32", []string{"i64"}},
		{"jc_file_length", "i64", []string{"i64"}},
		{"jc_file_lastModified", "i64", []string{"i64"}},
		{"jc_file_setLastModified", "i32", []string{"i64", "i64"}},
		{"jc_file_mkdir", "i32", []string{"i64"}},
		{"jc_file_mkdirs", "i32", []string{"i64"}},
		{"jc_file_delete", "i32", []string{"i64"}},
		{"jc_file_createNewFile", "i32", []string{"i64"}},
		{"jc_file_deleteOnExit", "void", []string{"i64"}},
		{"jc_file_list", "i64", []string{"i64"}},
		{"jc_file_listFiles", "i64", []string{"i64"}},
		{"jc_is_init_file", "void", []string{"i64", "i64"}},
		{"jc_is_init_file_obj", "void", []string{"i64", "i64"}},
		{"jc_is_read1", "i32", []string{"i64"}},
		{"jc_is_read_arr", "i32", []string{"i64", "i64", "i32", "i32"}},
		{"jc_is_read_arr_all", "i32", []string{"i64", "i64"}},
		{"jc_is_skip", "i64", []string{"i64", "i64"}},
		{"jc_is_available", "i32", []string{"i64"}},
		{"jc_is_close", "void", []string{"i64"}},
		{"jc_os_init_file", "void", []string{"i64", "i64", "i32"}},
		{"jc_os_init_file_obj", "void", []string{"i64", "i64", "i32"}},
		{"jc_os_write1", "void", []string{"i64", "i32"}},
		{"jc_filter_out_write_arr_cb", "void", []string{"i64", "i64", "i32", "i32", "ptr", "ptr"}},
		{"jc_filter_out_write1_cb", "void", []string{"i64", "i32", "ptr", "ptr"}},
		{"jc_os_write_arr", "void", []string{"i64", "i64", "i32", "i32"}},
		{"jc_os_flush", "void", []string{"i64"}},
		{"jc_os_close", "void", []string{"i64"}},
		{"jc_ps_print_str", "void", []string{"i64", "i64"}},
		{"jc_ps_print_int", "void", []string{"i64", "i32"}},
		{"jc_ps_print_long", "void", []string{"i64", "i64"}},
		{"jc_ps_print_char", "void", []string{"i64", "i32"}},
		{"jc_ps_print_bool", "void", []string{"i64", "i32"}},
		{"jc_ps_print_float", "void", []string{"i64", "i64"}},
		{"jc_ps_print_double", "void", []string{"i64", "i64"}},
		{"jc_ps_print_obj", "void", []string{"i64", "i64"}},
		{"jc_ps_print_nl", "void", []string{"i64"}},
		{"jc_ps_println_str", "void", []string{"i64", "i64"}},
		{"jc_ps_println_int", "void", []string{"i64", "i32"}},
		{"jc_ps_println_long", "void", []string{"i64", "i64"}},
		{"jc_ps_println_char", "void", []string{"i64", "i32"}},
		{"jc_ps_println_bool", "void", []string{"i64", "i32"}},
		{"jc_ps_println_float", "void", []string{"i64", "i64"}},
		{"jc_ps_println_double", "void", []string{"i64", "i64"}},
		{"jc_ps_println_obj", "void", []string{"i64", "i64"}},
		{"jc_ps_println_nl", "void", []string{"i64"}},
		{"jc_ps_printf", "void", []string{"i64", "i64", "i64"}},
		{"jc_ps_flush", "void", []string{"i64"}},
		{"jc_ps_close", "void", []string{"i64"}},
		{"jc_ps_init_file", "void", []string{"i64", "i64"}},
		{"jc_ps_init_file_obj", "void", []string{"i64", "i64"}},
		{"jc_ps_init_stream", "void", []string{"i64", "i64"}},
		{"jc_pw_print_str", "void", []string{"i64", "i64"}},
		{"jc_pw_print_object", "void", []string{"i64", "i64"}},
		{"jc_pw_print_int", "void", []string{"i64", "i32"}},
		{"jc_pw_print_long", "void", []string{"i64", "i64"}},
		{"jc_pw_print_char", "void", []string{"i64", "i32"}},
		{"jc_pw_print_bool", "void", []string{"i64", "i32"}},
		{"jc_pw_print_double", "void", []string{"i64", "i64"}},
		{"jc_pw_print_float", "void", []string{"i64", "i64"}},
		{"jc_pw_println_str", "void", []string{"i64", "i64"}},
		{"jc_pw_println_object", "void", []string{"i64", "i64"}},
		{"jc_pw_println_int", "void", []string{"i64", "i32"}},
		{"jc_pw_println_long", "void", []string{"i64", "i64"}},
		{"jc_pw_println_char", "void", []string{"i64", "i32"}},
		{"jc_pw_println_bool", "void", []string{"i64", "i32"}},
		{"jc_pw_println_double", "void", []string{"i64", "i64"}},
		{"jc_pw_println_float", "void", []string{"i64", "i64"}},
		{"jc_pw_println_nl", "void", []string{"i64"}},
		{"jc_pw_printf", "void", []string{"i64", "i64", "i64"}},
		{"jc_pw_flush", "void", []string{"i64"}},
		{"jc_pw_close", "void", []string{"i64"}},
		{"jc_reader_open_file", "void", []string{"i64", "i64"}},
		{"jc_reader_open_file_obj", "void", []string{"i64", "i64"}},
		{"jc_reader_wrap_stream", "void", []string{"i64", "i64"}},
		{"jc_reader_wrap_stream_cs", "void", []string{"i64", "i64", "i64"}},
		{"jc_reader_wrap_stream_name", "void", []string{"i64", "i64", "i64"}},
		{"jc_reader_open_file_cs", "void", []string{"i64", "i64", "i64"}},
		{"jc_reader_open_file_obj_cs", "void", []string{"i64", "i64", "i64"}},
		{"jc_writer_stream_init_cs", "void", []string{"i64", "i64", "i64"}},
		{"jc_writer_stream_init_name", "void", []string{"i64", "i64", "i64"}},
		{"jc_reader_close", "void", []string{"i64"}},
		{"jc_writer_file_init", "void", []string{"i64", "i64", "i32"}},
		{"jc_writer_file_init_obj", "void", []string{"i64", "i64", "i32"}},
		{"jc_writer_wrap", "void", []string{"i64", "i64"}},
		{"jc_writer_close", "void", []string{"i64"}},
		{"jc_writer_flush", "void", []string{"i64"}},
		{"jc_list_isEmpty", "i32", []string{"i64"}},
		{"jc_list_clear", "void", []string{"i64"}},
		{"jc_list_set", "i64", []string{"i64", "i32", "i64"}},
		{"jc_list_remove_at", "i64", []string{"i64", "i32"}},
		{"jc_list_index_of", "i32", []string{"i64", "i64"}},
		{"jc_list_last_index_of", "i32", []string{"i64", "i64"}},
		{"jc_list_contains", "i32", []string{"i64", "i64"}},
		{"jc_list_add_at", "void", []string{"i64", "i32", "i64"}},
		{"jc_list_remove_obj", "i32", []string{"i64", "i64"}},
		{"jc_list_to_string", "i64", []string{"i64"}},
		{"jc_map_get_or", "i64", []string{"i64", "i64", "i64"}},
		{"jc_map_contains_value", "i32", []string{"i64", "i64"}},
		{"jc_map_put_all", "void", []string{"i64", "i64"}},
		{"jc_map_remove_kv", "i32", []string{"i64", "i64", "i64"}},
		{"jc_map_values", "i64", []string{"i64"}},
		{"jc_map_to_string", "i64", []string{"i64"}},
		{"jc_map_isEmpty", "i32", []string{"i64"}},
		{"jc_tree_init", "void", []string{"i64"}},
		{"jc_tree_init_cmp", "void", []string{"i64", "i64"}},
		{"jc_tree_put", "i64", []string{"i64", "i64", "i64"}},
		{"jc_tree_get", "i64", []string{"i64", "i64"}},
		{"jc_tree_contains", "i32", []string{"i64", "i64"}},
		{"jc_tree_remove", "i64", []string{"i64", "i64"}},
		{"jc_tree_sub_map", "i64", []string{"i64", "i64", "i32", "i64", "i32"}},
		{"jc_tree_sub_map_ii", "i64", []string{"i64", "i64", "i64"}},
		{"jc_tree_head_map_i", "i64", []string{"i64", "i64"}},
		{"jc_tree_tail_map_i", "i64", []string{"i64", "i64"}},
		{"jc_tree_head_map", "i64", []string{"i64", "i64", "i32"}},
		{"jc_tree_tail_map", "i64", []string{"i64", "i64", "i32"}},
		{"jc_tree_descending_map", "i64", []string{"i64"}},
		{"jc_tree_firstKey", "i64", []string{"i64"}},
		{"jc_tree_lastKey", "i64", []string{"i64"}},
		{"jc_tree_keySet", "i64", []string{"i64"}},
		{"jc_tree_entrySet", "i64", []string{"i64"}},
		{"jc_tree_values", "i64", []string{"i64"}},
		{"jc_treeset_init", "void", []string{"i64"}},
		{"jc_treeset_init_cmp", "void", []string{"i64", "i64"}},
		{"jc_treeset_add", "i32", []string{"i64", "i64"}},
		{"jc_treeset_remove", "i32", []string{"i64", "i64"}},
		{"jc_treeset_contains", "i32", []string{"i64", "i64"}},
		{"jc_treeset_size", "i32", []string{"i64"}},
		{"jc_treeset_isEmpty", "i32", []string{"i64"}},
		{"jc_treeset_iterator", "i64", []string{"i64"}},
		{"jc_treeset_first", "i64", []string{"i64"}},
		{"jc_treeset_last", "i64", []string{"i64"}},
		{"jc_treeset_to_string", "i64", []string{"i64"}},
		{"jc_treeset_init_coll", "void", []string{"i64", "i64"}},
		{"jc_treeset_clear", "void", []string{"i64"}},
		{"jc_treeset_comparator", "i64", []string{"i64"}},

		{"jc_set_isEmpty", "i32", []string{"i64"}},
		{"jc_set_to_string", "i64", []string{"i64"}},
		{"jc_collections_sort", "void", []string{"i64"}},
		{"jc_collections_sort_cmp", "void", []string{"i64", "i64"}},
		{"jc_collections_reverse", "void", []string{"i64"}},
		{"jc_collections_swap", "void", []string{"i64", "i32", "i32"}},
		{"jc_collections_frequency", "i32", []string{"i64", "i64"}},
		{"jc_collections_empty_list", "i64", nil},
		{"jc_collections_singleton_list", "i64", []string{"i64"}},
		{"jc_collections_unmodifiable_list", "i64", []string{"i64"}},
		{"jc_collections_unmodifiable_map", "i64", []string{"i64"}},
		{"jc_collections_unmodifiable_set", "i64", []string{"i64"}},
		{"jc_collections_empty_map", "i64", nil},
		{"jc_collections_empty_set", "i64", nil},
		{"jc_optional_empty", "i64", nil},
		{"jc_optional_of", "i64", []string{"i64"}},
		{"jc_optional_of_nullable", "i64", []string{"i64"}},
		{"jc_optional_isPresent", "i32", []string{"i64"}},
		{"jc_optional_isEmpty", "i32", []string{"i64"}},
		{"jc_optional_get", "i64", []string{"i64"}},
		{"jc_optional_orElse", "i64", []string{"i64", "i64"}},
		{"jc_optional_orElseGet", "i64", []string{"i64", "i64"}},
		{"jc_optional_ifPresent", "void", []string{"i64", "i64"}},
		{"jc_optional_toString", "i64", []string{"i64"}},
		{"jc_string_contains", "i32", []string{"i64", "i64"}},
		{"jc_string_lastIndexOf_char", "i32", []string{"i64", "i32"}},
		{"jc_string_lastIndexOf_str", "i32", []string{"i64", "i64"}},
		{"jc_string_repeat", "i64", []string{"i64", "i32"}},
		{"jc_string_join_array", "i64", []string{"i64", "i64"}},
		{"jc_string_join_list", "i64", []string{"i64", "i64"}},
		{"jc_string_split_limit", "i64", []string{"i64", "i64", "i32"}},
		{"jc_string_from_chars_range", "i64", []string{"i64", "i32", "i32"}},
		{"jc_int_compare", "i32", []string{"i32", "i32"}},
		{"jc_long_compare", "i32", []string{"i64", "i64"}},
		{"jc_char_compare", "i32", []string{"i32", "i32"}},
		{"jc_boolean_parse", "i32", []string{"i64"}},
		{"jc_boolean_valueOf", "i64", []string{"i64"}},
		{"jc_objects_hash", "i32", []string{"i64"}},
		{"jc_pbq_init", "void", []string{"i64"}},
		{"jc_pbq_init_cap", "void", []string{"i64", "i32"}},
		{"jc_pbq_init_cmp", "void", []string{"i64", "i64"}},
		{"jc_pbq_init_cap_cmp", "void", []string{"i64", "i32", "i64"}},
		{"jc_pbq_add", "void", []string{"i64", "i64"}},
		{"jc_pbq_take", "i64", []string{"i64"}},
		{"jc_pbq_poll", "i64", []string{"i64"}},
		{"jc_pbq_peek", "i64", []string{"i64"}},
		{"jc_pbq_size", "i32", []string{"i64"}},
		{"jc_pbq_isEmpty", "i32", []string{"i64"}},
		{"jc_pbq_comparator", "i64", []string{"i64"}},
		{"jc_pbq_clear", "void", []string{"i64"}},
		{"jc_pbq_contains", "i32", []string{"i64", "i64"}},
		{"jc_pbq_remove", "i32", []string{"i64", "i64"}},
		{"jc_sq_init", "void", []string{"i64"}},
		{"jc_sq_put", "void", []string{"i64", "i64"}},
		{"jc_sq_take", "i64", []string{"i64"}},
		{"jc_sq_offer", "i32", []string{"i64", "i64"}},
		{"jc_sq_poll", "i64", []string{"i64"}},
		{"jc_sq_peek", "i64", []string{"i64"}},
		{"jc_sq_size", "i32", []string{"i64"}},
		{"jc_sq_isEmpty", "i32", []string{"i64"}},
		{"jc_sq_clear", "void", []string{"i64"}},
		{"jc_dq_init", "void", []string{"i64", "i32"}},
		{"jc_dq_putFirst", "void", []string{"i64", "i64"}},
		{"jc_dq_putLast", "void", []string{"i64", "i64"}},
		{"jc_dq_offerFirst", "i32", []string{"i64", "i64"}},
		{"jc_dq_offerLast", "i32", []string{"i64", "i64"}},
		{"jc_dq_takeFirst", "i64", []string{"i64"}},
		{"jc_dq_takeLast", "i64", []string{"i64"}},
		{"jc_dq_pollFirst", "i64", []string{"i64"}},
		{"jc_dq_pollLast", "i64", []string{"i64"}},
		{"jc_dq_peekFirst", "i64", []string{"i64"}},
		{"jc_dq_peekLast", "i64", []string{"i64"}},
		{"jc_dq_size", "i32", []string{"i64"}},
		{"jc_dq_isEmpty", "i32", []string{"i64"}},
		{"jc_dq_remaining", "i32", []string{"i64"}},
		{"jc_dq_clear", "void", []string{"i64"}},
		{"jc_dq_contains", "i32", []string{"i64", "i64"}},
		{"jc_bq_init", "void", []string{"i64", "i32"}},
		{"jc_bq_put", "void", []string{"i64", "i64"}},
		{"jc_bq_offer", "i32", []string{"i64", "i64"}},
		{"jc_bq_offer_timeout", "i32", []string{"i64", "i64", "i64", "i64"}},
		{"jc_bq_take", "i64", []string{"i64"}},
		{"jc_bq_poll", "i64", []string{"i64"}},
		{"jc_bq_poll_timeout", "i64", []string{"i64", "i64", "i64"}},
		{"jc_bq_peek", "i64", []string{"i64"}},
		{"jc_bq_size", "i32", []string{"i64"}},
		{"jc_bq_remaining", "i32", []string{"i64"}},
		{"jc_bq_isEmpty", "i32", []string{"i64"}},
		{"jc_bq_clear", "void", []string{"i64"}},
		{"jc_bq_contains", "i32", []string{"i64", "i64"}},
		{"jc_bq_remove", "i32", []string{"i64", "i64"}},
		{"jc_sem_init", "void", []string{"i64", "i32"}},
		{"jc_sem_acquire", "void", []string{"i64"}},
		{"jc_sem_acquire_n", "void", []string{"i64", "i32"}},
		{"jc_sem_tryAcquire", "i32", []string{"i64"}},
		{"jc_sem_tryAcquire_timeout", "i32", []string{"i64", "i64"}},
		{"jc_sem_release", "void", []string{"i64"}},
		{"jc_sem_release_n", "void", []string{"i64", "i32"}},
		{"jc_sem_available", "i32", []string{"i64"}},
		{"jc_sem_drain", "i32", []string{"i64"}},
		{"jc_barrier_init", "void", []string{"i64", "i32"}},
		{"jc_barrier_init_action", "void", []string{"i64", "i32", "i64"}},
		{"jc_barrier_await", "i32", []string{"i64"}},
		{"jc_barrier_parties", "i32", []string{"i64"}},
		{"jc_barrier_waiting", "i32", []string{"i64"}},
		{"jc_barrier_reset", "void", []string{"i64"}},
		{"jc_condition_new", "i64", []string{"i64"}},
		{"jc_condition_await", "void", []string{"i64"}},
		{"jc_condition_await_timeout", "i32", []string{"i64", "i64"}},
		{"jc_condition_signal", "void", []string{"i64"}},
		{"jc_condition_signalAll", "void", []string{"i64"}},

		{"jc_deflater_init", "void", []string{"i64"}},
		{"jc_deflater_init_level", "void", []string{"i64", "i32"}},
		{"jc_deflater_set_input", "void", []string{"i64", "i64", "i32", "i32"}},
		{"jc_deflater_deflate", "i32", []string{"i64", "i64", "i32", "i32"}},
		{"jc_deflater_finish", "void", []string{"i64"}},
		{"jc_deflater_finished", "i32", []string{"i64"}},
		{"jc_deflater_needs_input", "i32", []string{"i64"}},
		{"jc_deflater_total_out", "i64", []string{"i64"}},
		{"jc_deflater_reset", "void", []string{"i64"}},
		{"jc_deflater_end", "void", []string{"i64"}},
		{"jc_inflater_init", "void", []string{"i64"}},
		{"jc_inflater_set_input", "void", []string{"i64", "i64", "i32", "i32"}},
		{"jc_inflater_inflate", "i32", []string{"i64", "i64", "i32", "i32"}},
		{"jc_inflater_finished", "i32", []string{"i64"}},
		{"jc_inflater_needs_input", "i32", []string{"i64"}},
		{"jc_inflater_total_out", "i64", []string{"i64"}},
		{"jc_inflater_remaining", "i32", []string{"i64"}},
		{"jc_inflater_reset", "void", []string{"i64"}},
		{"jc_inflater_end", "void", []string{"i64"}},
		{"jc_inflater_stream_init", "i64", []string{"i64", "i64"}},
		{"jc_gzip_stream_init", "i32", []string{"i64", "i64"}},
		{"jc_inflater_stream_read", "i32", []string{"i64", "i64", "i32", "i32"}},
		{"jc_inflater_stream_read1", "i32", []string{"i64"}},
		{"jc_inflater_stream_close", "void", []string{"i64"}},
		{"jc_zent_init", "void", []string{"i64", "i64"}},
		{"jc_zent_getName", "i64", []string{"i64"}},
		{"jc_zent_getSize", "i64", []string{"i64"}},
		{"jc_zent_getCompressedSize", "i64", []string{"i64"}},
		{"jc_zent_getCrc", "i64", []string{"i64"}},
		{"jc_zent_getMethod", "i32", []string{"i64"}},
		{"jc_zent_isDirectory", "i32", []string{"i64"}},
		{"jc_zent_setMethod", "void", []string{"i64", "i32"}},
		{"jc_zent_setTime", "void", []string{"i64", "i64"}},
		{"jc_zent_setSize", "void", []string{"i64", "i64"}},
		{"jc_zent_setCrc", "void", []string{"i64", "i64"}},
		{"jc_zipout_init", "void", []string{"i64", "i64"}},
		{"jc_zipout_putNextEntry", "void", []string{"i64", "i64"}},
		{"jc_zipout_write1", "void", []string{"i64", "i32"}},
		{"jc_zipout_write_arr", "void", []string{"i64", "i64", "i32", "i32"}},
		{"jc_zipout_closeEntry", "void", []string{"i64"}},
		{"jc_zipout_finish", "void", []string{"i64"}},
		{"jc_zipout_close", "void", []string{"i64"}},
		{"jc_zipin_init", "i64", []string{"i64", "i64"}},
		{"jc_zipin_getNextEntry", "i64", []string{"i64"}},
		{"jc_zipin_read1", "i32", []string{"i64"}},
		{"jc_zipin_read_arr", "i32", []string{"i64", "i64", "i32", "i32"}},
		{"jc_zipin_closeEntry", "void", []string{"i64"}},
		{"jc_zipin_close", "void", []string{"i64"}},
		{"jc_zipfile_init", "void", []string{"i64", "i64"}},
		{"jc_zipfile_init_file", "void", []string{"i64", "i64"}},
		{"jc_zipfile_size", "i32", []string{"i64"}},
		{"jc_zipfile_getName", "i64", []string{"i64"}},
		{"jc_zipfile_getEntry", "i64", []string{"i64", "i64"}},
		{"jc_zipfile_getInputStream", "i64", []string{"i64", "i64"}},
		{"jc_zipfile_entries", "i64", []string{"i64"}},
		{"jc_enum_hasMore", "i32", []string{"i64"}},
		{"jc_enum_next", "i64", []string{"i64"}},
		{"jc_zipfile_close", "void", []string{"i64"}},

		{"jc_crc32_init", "void", []string{"i64"}},
		{"jc_crc32_update1", "void", []string{"i64", "i32"}},
		{"jc_crc32_update_arr", "void", []string{"i64", "i64", "i32", "i32"}},
		{"jc_crc32_value", "i64", []string{"i64"}},
		{"jc_adler32_init", "void", []string{"i64"}},
		{"jc_adler32_update1", "void", []string{"i64", "i32"}},
		{"jc_adler32_update_arr", "void", []string{"i64", "i64", "i32", "i32"}},
		{"jc_adler32_value", "i64", []string{"i64"}},
		{"jc_random_init", "void", []string{"i64"}},
		{"jc_random_init_seed", "void", []string{"i64", "i64"}},
		{"jc_random_setSeed", "void", []string{"i64", "i64"}},
		{"jc_random_nextInt", "i32", []string{"i64"}},
		{"jc_random_nextIntBound", "i32", []string{"i64", "i32"}},
		{"jc_random_nextLong", "i64", []string{"i64"}},
		{"jc_random_nextBoolean", "i32", []string{"i64"}},
		{"jc_random_nextDouble", "i64", []string{"i64"}},
		{"jc_random_nextFloat", "i64", []string{"i64"}},
		{"jc_math_random", "i64", nil},
		{"jc_scanner_init_string", "void", []string{"i64", "i64"}},
		{"jc_scanner_init_stream", "void", []string{"i64", "i64"}},
		{"jc_scanner_init_file", "void", []string{"i64", "i64"}},
		{"jc_scanner_useDelimiter", "void", []string{"i64", "i64"}},
		{"jc_scanner_hasNext", "i32", []string{"i64"}},
		{"jc_scanner_hasNextLine", "i32", []string{"i64"}},
		{"jc_scanner_next", "i64", []string{"i64"}},
		{"jc_scanner_nextLine", "i64", []string{"i64"}},
		{"jc_scanner_nextInt", "i32", []string{"i64"}},
		{"jc_scanner_nextLong", "i64", []string{"i64"}},
		{"jc_scanner_nextDouble", "i64", []string{"i64"}},
		{"jc_scanner_nextFloat", "i64", []string{"i64"}},
		{"jc_scanner_nextBoolean", "i32", []string{"i64"}},
		{"jc_scanner_close", "void", []string{"i64"}},

		{"jc_baos_init", "void", []string{"i64"}},
		{"jc_baos_write1", "void", []string{"i64", "i32"}},
		{"jc_baos_write", "void", []string{"i64", "i64", "i32", "i32"}},
		{"jc_baos_toByteArray", "i64", []string{"i64"}},
		{"jc_baos_size", "i32", []string{"i64"}},
		{"jc_baos_reset", "void", []string{"i64"}},
		{"jc_baos_to_string", "i64", []string{"i64"}},
		{"jc_baos_writeTo", "void", []string{"i64", "i64"}},
		{"jc_bais_init", "void", []string{"i64", "i64", "i32", "i32"}},
		{"jc_dos_init", "void", []string{"i64", "i64"}},
		{"jc_dos_write1", "void", []string{"i64", "i32"}},
		{"jc_dos_write", "void", []string{"i64", "i64", "i32", "i32"}},
		{"jc_dos_writeShort", "void", []string{"i64", "i32"}},
		{"jc_dos_writeChar", "void", []string{"i64", "i32"}},
		{"jc_dos_writeInt", "void", []string{"i64", "i32"}},
		{"jc_dos_writeLong", "void", []string{"i64", "i64"}},
		{"jc_dos_writeFloat", "void", []string{"i64", "i64"}},
		{"jc_dos_writeDouble", "void", []string{"i64", "i64"}},
		{"jc_dos_writeBoolean", "void", []string{"i64", "i32"}},
		{"jc_dos_writeByte", "void", []string{"i64", "i32"}},
		{"jc_dos_writeUTF", "void", []string{"i64", "i64"}},
		{"jc_dos_flush", "void", []string{"i64"}},
		{"jc_dos_size", "i32", []string{"i64"}},
		{"jc_dos_close", "void", []string{"i64"}},
		{"jc_dis_init", "void", []string{"i64", "i64"}},
		{"jc_dis_read1", "i32", []string{"i64"}},
		{"jc_dis_read", "i32", []string{"i64", "i64", "i32", "i32"}},
		{"jc_dis_readBoolean", "i32", []string{"i64"}},
		{"jc_dis_readByte", "i32", []string{"i64"}},
		{"jc_dis_readUnsignedByte", "i32", []string{"i64"}},
		{"jc_dis_readShort", "i32", []string{"i64"}},
		{"jc_dis_readUnsignedShort", "i32", []string{"i64"}},
		{"jc_dis_readChar", "i32", []string{"i64"}},
		{"jc_dis_readInt", "i32", []string{"i64"}},
		{"jc_dis_readLong", "i64", []string{"i64"}},
		{"jc_dis_readFloat", "i64", []string{"i64"}},
		{"jc_dis_readDouble", "i64", []string{"i64"}},
		{"jc_dis_readFully", "void", []string{"i64", "i64"}},
		{"jc_dis_readUTF", "i64", []string{"i64"}},
		{"jc_dis_available", "i32", []string{"i64"}},
		{"jc_dis_skipBytes", "i64", []string{"i64", "i64"}},
		{"jc_dis_close", "void", []string{"i64"}},
		{"jc_buffered_in_init", "void", []string{"i64", "i64"}},
		{"jc_buffered_out_init", "void", []string{"i64", "i64"}},

		{"jc_cf_supply_async", "i64", []string{"i64", "i64"}},
		{"jc_cf_run_async", "i64", []string{"i64", "i64"}},
		{"jc_cf_completed", "i64", []string{"i64"}},
		{"jc_cf_complete", "i32", []string{"i64", "i64"}},
		{"jc_cf_join", "i64", []string{"i64"}},
		{"jc_cf_isDone", "i32", []string{"i64"}},
		{"jc_cf_thenApply", "i64", []string{"i64", "i64"}},
		{"jc_cf_init", "void", []string{"i64"}},
		{"jc_cf_exceptionally", "i64", []string{"i64", "i64"}},
		{"jc_cf_handle", "i64", []string{"i64", "i64"}},
		{"jc_cf_whenComplete", "i64", []string{"i64", "i64"}},
		{"jc_cf_completeExceptionally", "i32", []string{"i64", "i64"}},
		{"jc_cf_completedExceptionally", "i32", []string{"i64"}},
		{"jc_future_completedExceptionally", "i32", []string{"i64"}},

		{"jc_cf_thenAccept", "i64", []string{"i64", "i64"}},
		{"jc_cf_thenRun", "i64", []string{"i64", "i64"}},
		{"jc_cf_thenCompose", "i64", []string{"i64", "i64"}},
		{"jc_rwlock_init", "void", []string{"i64"}},
		{"jc_rwlock_readLock", "i64", []string{"i64"}},
		{"jc_rwlock_writeLock", "i64", []string{"i64"}},
		{"jc_clq_add", "i32", []string{"i64", "i64"}},
		{"jc_clq_poll", "i64", []string{"i64"}},
		{"jc_clq_peek", "i64", []string{"i64"}},
		{"jc_clq_size", "i32", []string{"i64"}},
		{"jc_clq_isEmpty", "i32", []string{"i64"}},
		{"jc_clq_contains", "i32", []string{"i64", "i64"}},
		{"jc_clq_remove_obj", "i32", []string{"i64", "i64"}},
		{"jc_clq_clear", "void", []string{"i64"}},
		{"jc_clq_iterator", "i64", []string{"i64"}},
		{"jc_clq_to_string", "i64", []string{"i64"}},

		{"jc_charset", "i64", []string{"i32"}},
		{"jc_charset_name", "i64", []string{"i64"}},
		{"jc_charset_forName", "i64", []string{"i64"}},
		{"jc_charset_forName_io", "i64", []string{"i64"}},
		{"jc_charset_forName_or", "i64", []string{"i64", "i64"}},
		{"jc_charset_isSupported", "i32", []string{"i64"}},
		{"jc_charset_available", "i64", nil},
		{"jc_charset_default", "i64", nil},
		{"jc_charset_info_name", "i64", []string{"ptr"}},
		{"jc_charset_encode_units_ex", "i32", []string{"ptr", "ptr", "i32", "i32", "ptr", "ptr"}},
		{"jc_charset_needs_bom", "i32", []string{"ptr"}},
		{"jc_charset_init", "void", []string{"i64", "i64", "i64"}},
		{"jc_charset_aliases", "i64", []string{"i64"}},
		{"jc_charset_isRegistered", "i32", []string{"i64"}},
		{"jc_charset_contains", "i32", []string{"i64", "i64"}},
		{"jc_charset_newDecoder", "i64", []string{"i64"}},
		{"jc_charset_newEncoder", "i64", []string{"i64"}},
		{"jc_charset_canEncode", "i32", []string{"i64"}},
		{"jc_charset_decode_bb", "i64", []string{"i64", "i64"}},
		{"jc_charset_encode_cb", "i64", []string{"i64", "i64"}},
		{"jc_charset_encode_str", "i64", []string{"i64", "i64"}},
		{"jc_charset_compareTo", "i32", []string{"i64", "i64"}},
		{"jc_charset_hashCode", "i32", []string{"i64"}},
		{"jc_charset_equals", "i32", []string{"i64", "i64"}},
		{"jc_charset_decode_bytes_obj", "i64", []string{"ptr", "i32", "i64"}},
		{"jc_charset_decode_string_cs", "i64", []string{"i64", "i64"}},
		{"jc_charset_read_char", "i32", []string{"ptr", "ptr", "ptr", "ptr", "ptr"}},
		{"jc_encoder_init", "void", []string{"i64", "i64", "i64", "i64"}},
		{"jc_encoder_init_repl", "void", []string{"i64", "i64", "i64", "i64", "i64"}},
		{"jc_encoder_charset", "i64", []string{"i64"}},
		{"jc_encoder_replacement", "i64", []string{"i64"}},
		{"jc_encoder_replaceWith", "i64", []string{"i64", "i64"}},
		{"jc_encoder_isLegalReplacement", "i32", []string{"i64", "i64"}},
		{"jc_encoder_malformedAction", "i64", []string{"i64"}},
		{"jc_encoder_unmappableAction", "i64", []string{"i64"}},
		{"jc_encoder_onMalformed", "i64", []string{"i64", "i64"}},
		{"jc_encoder_onUnmappable", "i64", []string{"i64", "i64"}},
		{"jc_encoder_avg", "i64", []string{"i64"}},
		{"jc_encoder_max", "i64", []string{"i64"}},
		{"jc_encoder_encode_loop", "i64", []string{"i64", "i64", "i64", "i32"}},
		{"jc_encoder_encode", "i64", []string{"i64", "i64"}},
		{"jc_encoder_flush", "i64", []string{"i64", "i64"}},
		{"jc_encoder_reset", "i64", []string{"i64"}},
		{"jc_encoder_canEncode_char", "i32", []string{"i64", "i32"}},
		{"jc_encoder_canEncode_seq", "i32", []string{"i64", "i64"}},
		{"jc_decoder_init", "void", []string{"i64", "i64", "i64", "i64"}},
		{"jc_decoder_charset", "i64", []string{"i64"}},
		{"jc_decoder_replacement", "i64", []string{"i64"}},
		{"jc_decoder_replaceWith", "i64", []string{"i64", "i64"}},
		{"jc_decoder_malformedAction", "i64", []string{"i64"}},
		{"jc_decoder_unmappableAction", "i64", []string{"i64"}},
		{"jc_decoder_onMalformed", "i64", []string{"i64", "i64"}},
		{"jc_decoder_onUnmappable", "i64", []string{"i64", "i64"}},
		{"jc_decoder_avg", "i64", []string{"i64"}},
		{"jc_decoder_max", "i64", []string{"i64"}},
		{"jc_decoder_decode_loop", "i64", []string{"i64", "i64", "i64", "i32"}},
		{"jc_decoder_decode", "i64", []string{"i64", "i64"}},
		{"jc_decoder_flush", "i64", []string{"i64", "i64"}},
		{"jc_decoder_reset", "i64", []string{"i64"}},
		{"jc_decoder_isAutoDetecting", "i32", []string{"i64"}},
		{"jc_decoder_isCharsetDetected", "i32", []string{"i64"}},
		{"jc_decoder_detectedCharset", "i64", []string{"i64"}},
		{"jc_cb_allocate", "i64", []string{"i32"}},
		{"jc_cb_wrap_chars", "i64", []string{"i64"}},
		{"jc_cb_wrap_chars_range", "i64", []string{"i64", "i32", "i32"}},
		{"jc_cb_wrap_seq", "i64", []string{"i64"}},
		{"jc_cb_wrap_seq_range", "i64", []string{"i64", "i32", "i32"}},
		{"jc_cb_array", "i64", []string{"i64"}},
		{"jc_cb_arrayOffset", "i32", []string{"i64"}},
		{"jc_cb_capacity", "i32", []string{"i64"}},
		{"jc_cb_position", "i32", []string{"i64"}},
		{"jc_cb_limit", "i32", []string{"i64"}},
		{"jc_cb_remaining", "i32", []string{"i64"}},
		{"jc_cb_hasRemaining", "i32", []string{"i64"}},
		{"jc_cb_position_set", "i64", []string{"i64", "i32"}},
		{"jc_cb_limit_set", "i64", []string{"i64", "i32"}},
		{"jc_cb_flip", "i64", []string{"i64"}},
		{"jc_cb_clear", "i64", []string{"i64"}},
		{"jc_cb_rewind", "i64", []string{"i64"}},
		{"jc_cb_get", "i32", []string{"i64"}},
		{"jc_cb_get_at", "i32", []string{"i64", "i32"}},
		{"jc_cb_put", "i64", []string{"i64", "i32"}},
		{"jc_cb_put_at", "i64", []string{"i64", "i32", "i32"}},
		{"jc_cb_get_arr", "i64", []string{"i64", "i64", "i32", "i32"}},
		{"jc_cb_get_arr_all", "i64", []string{"i64", "i64"}},
		{"jc_cb_put_arr", "i64", []string{"i64", "i64", "i32", "i32"}},
		{"jc_cb_put_arr_all", "i64", []string{"i64", "i64"}},
		{"jc_cb_put_str", "i64", []string{"i64", "i64", "i32", "i32"}},
		{"jc_cb_put_str_all", "i64", []string{"i64", "i64"}},
		{"jc_cb_toString", "i64", []string{"i64"}},
		{"jc_cb_length", "i32", []string{"i64"}},
		{"jc_cb_charAt", "i32", []string{"i64", "i32"}},
		{"jc_cb_isEmpty", "i32", []string{"i64"}},
		{"jc_cb_subSequence", "i64", []string{"i64", "i32", "i32"}},
		{"jc_buffer_capacity", "i32", []string{"i64"}},
		{"jc_buffer_position", "i32", []string{"i64"}},
		{"jc_buffer_limit", "i32", []string{"i64"}},
		{"jc_buffer_remaining", "i32", []string{"i64"}},
		{"jc_buffer_hasRemaining", "i32", []string{"i64"}},
		{"jc_buffer_position_set", "i64", []string{"i64", "i32"}},
		{"jc_buffer_limit_set", "i64", []string{"i64", "i32"}},
		{"jc_buffer_flip", "i64", []string{"i64"}},
		{"jc_buffer_clear", "i64", []string{"i64"}},
		{"jc_buffer_rewind", "i64", []string{"i64"}},
		{"jc_coder_result", "i64", []string{"i32", "i32"}},
		{"jc_coder_result_underflow", "i64", nil},
		{"jc_coder_result_overflow", "i64", nil},
		{"jc_coder_result_malformed", "i64", []string{"i32"}},
		{"jc_coder_result_unmappable", "i64", []string{"i32"}},
		{"jc_coder_result_isUnderflow", "i32", []string{"i64"}},
		{"jc_coder_result_isOverflow", "i32", []string{"i64"}},
		{"jc_coder_result_isError", "i32", []string{"i64"}},
		{"jc_coder_result_isMalformed", "i32", []string{"i64"}},
		{"jc_coder_result_isUnmappable", "i32", []string{"i64"}},
		{"jc_coder_result_length", "i32", []string{"i64"}},
		{"jc_coder_result_toString", "i64", []string{"i64"}},
		{"jc_coder_result_throwException", "void", []string{"i64"}},
		{"jc_coding_action", "i64", []string{"i32"}},
		{"jc_coding_action_toString", "i64", []string{"i64"}},
		{"jc_provider_charsets", "i64", []string{"i64"}},
		{"jc_provider_charsetForName", "i64", []string{"i64", "i64"}},
		{"jc_str_getbytes_cs", "i64", []string{"i64", "i64"}},
		{"jc_str_init_bytes_cs", "void", []string{"i64", "i64", "i64"}},
		{"jc_str_init_bytes_range", "void", []string{"i64", "i64", "i32", "i32"}},
		{"jc_str_init_bytes_range_name", "void", []string{"i64", "i64", "i32", "i32", "i64"}},
		{"jc_str_init_bytes_range_cs", "void", []string{"i64", "i64", "i32", "i32", "i64"}},
		{"jc_paths_get", "i64", []string{"i64", "i64"}},
		{"jc_path_toString", "i64", []string{"i64"}},
		{"jc_path_toAbsolutePath", "i64", []string{"i64"}},
		{"jc_path_toFile", "i64", []string{"i64"}},
		{"jc_path_getFileName", "i64", []string{"i64"}},
		{"jc_path_getParent", "i64", []string{"i64"}},
		{"jc_path_resolve_str", "i64", []string{"i64", "i64"}},
		{"jc_path_resolve_path", "i64", []string{"i64", "i64"}},
		{"jc_path_isAbsolute", "i32", []string{"i64"}},
		{"jc_path_toUri", "i64", []string{"i64"}},
		{"jc_path_of_string", "i64", []string{"i64"}},
		{"jc_path_relativize", "i64", []string{"i64", "i64"}},
		{"jc_file_toPath", "i64", []string{"i64"}},
		{"jc_fvr", "i64", []string{"i32"}},
		{"jc_fvr_ordinal", "i32", []string{"i64"}},
		{"jc_attrs_new", "i64", []string{"i64", "i32"}},
		{"jc_attrs_size", "i64", []string{"i64"}},
		{"jc_attrs_isDirectory", "i32", []string{"i64"}},
		{"jc_attrs_isRegularFile", "i32", []string{"i64"}},
		{"jc_files_walkFileTree", "i64", []string{"i64", "i64"}},
		{"jc_files_lines", "i64", []string{"i64"}},
		{"jc_files_lines_cs", "i64", []string{"i64", "i64"}},
		{"jc_files_list", "i64", []string{"i64"}},
		{"jc_files_walk", "i64", []string{"i64"}},
		{"jc_files_walk_depth", "i64", []string{"i64", "i32"}},
		{"jc_files_find", "i64", []string{"i64", "i32", "i64"}},
		{"jc_files_find_opts", "i64", []string{"i64", "i32", "i64", "i64"}},

		{"jc_files_newInputStream", "i64", []string{"i64"}},
		{"jc_files_newOutputStream", "i64", []string{"i64"}},
		{"jc_raf_init", "void", []string{"i64", "i64", "i64"}},
		{"jc_raf_init_file", "void", []string{"i64", "i64", "i64"}},
		{"jc_raf_read", "i32", []string{"i64"}},
		{"jc_raf_read_arr", "i32", []string{"i64", "i64", "i32", "i32"}},
		{"jc_raf_read_fully", "void", []string{"i64", "i64", "i32", "i32"}},
		{"jc_raf_write1", "void", []string{"i64", "i32"}},
		{"jc_raf_write_arr", "void", []string{"i64", "i64", "i32", "i32"}},
		{"jc_raf_seek", "void", []string{"i64", "i64"}},
		{"jc_raf_pos", "i64", []string{"i64"}},
		{"jc_raf_length", "i64", []string{"i64"}},
		{"jc_raf_set_length", "void", []string{"i64", "i64"}},
		{"jc_raf_close", "void", []string{"i64"}},
		{"jc_raf_getChannel", "i64", []string{"i64"}},
		{"jc_fc_read", "i32", []string{"i64", "i64"}},
		{"jc_fc_write", "i32", []string{"i64", "i64"}},
		{"jc_fc_read_at", "i32", []string{"i64", "i64", "i64"}},
		{"jc_fc_write_at", "i32", []string{"i64", "i64", "i64"}},
		{"jc_fc_size", "i64", []string{"i64"}},
		{"jc_fc_position", "i64", []string{"i64"}},
		{"jc_fc_position_set", "i64", []string{"i64", "i64"}},
		{"jc_fc_truncate", "i64", []string{"i64", "i64"}},
		{"jc_fc_force", "void", []string{"i64"}},
		{"jc_fc_close", "void", []string{"i64"}},
		{"jc_files_readAllBytes", "i64", []string{"i64"}},
		{"jc_files_write", "i64", []string{"i64", "i64"}},
		{"jc_files_exists", "i32", []string{"i64"}},
		{"jc_files_notExists", "i32", []string{"i64"}},
		{"jc_files_isDirectory", "i32", []string{"i64"}},
		{"jc_files_isRegularFile", "i32", []string{"i64"}},
		{"jc_files_size", "i64", []string{"i64"}},
		{"jc_files_createDirectories", "i64", []string{"i64"}},
		{"jc_files_createFile", "i64", []string{"i64"}},
		{"jc_files_delete", "void", []string{"i64"}},
		{"jc_files_deleteIfExists", "i32", []string{"i64"}},
		{"jc_files_copy", "i64", []string{"i64", "i64"}},
		{"jc_files_move", "i64", []string{"i64", "i64"}},
		{"jc_files_readAllLines", "i64", []string{"i64"}},
		{"jc_files_readAllLines_cs", "i64", []string{"i64", "i64"}},
		{"jc_files_newBufferedReader", "i64", []string{"i64"}},
		{"jc_files_newBufferedReader_cs", "i64", []string{"i64", "i64"}},
		{"jc_files_newBufferedWriter", "i64", []string{"i64", "i64"}},
		{"jc_files_newBufferedWriter_cs", "i64", []string{"i64", "i64", "i64"}},
		{"jc_bb_allocate", "i64", []string{"i32"}},
		{"jc_bb_wrap", "i64", []string{"i64"}},
		{"jc_bb_wrap_range", "i64", []string{"i64", "i32", "i32"}},
		{"jc_bb_array", "i64", []string{"i64"}},
		{"jc_bb_arrayOffset", "i32", []string{"i64"}},
		{"jc_bb_capacity", "i32", []string{"i64"}},
		{"jc_bb_position", "i32", []string{"i64"}},
		{"jc_bb_limit", "i32", []string{"i64"}},
		{"jc_bb_remaining", "i32", []string{"i64"}},
		{"jc_bb_hasRemaining", "i32", []string{"i64"}},
		{"jc_bb_position_set", "i64", []string{"i64", "i32"}},
		{"jc_bb_limit_set", "i64", []string{"i64", "i32"}},
		{"jc_bb_flip", "i64", []string{"i64"}},
		{"jc_bb_clear", "i64", []string{"i64"}},
		{"jc_bb_rewind", "i64", []string{"i64"}},
		{"jc_bb_order", "i64", []string{"i64", "i32"}},
		{"jc_bb_get", "i32", []string{"i64"}},
		{"jc_bb_get_index", "i32", []string{"i64", "i32"}},
		{"jc_bb_get_bytes", "i64", []string{"i64", "i64", "i32", "i32"}},
		{"jc_bb_put_byte", "i64", []string{"i64", "i32"}},
		{"jc_bb_put_bytes", "i64", []string{"i64", "i64", "i32", "i32"}},
		{"jc_bb_put_buffer", "i64", []string{"i64", "i64"}},
		{"jc_bb_getShort", "i32", []string{"i64"}},
		{"jc_bb_getInt", "i32", []string{"i64"}},
		{"jc_bb_getLong", "i64", []string{"i64"}},
		{"jc_bb_getFloat", "i64", []string{"i64"}},
		{"jc_bb_getDouble", "i64", []string{"i64"}},
		{"jc_bb_putShort", "i64", []string{"i64", "i32"}},
		{"jc_bb_putInt", "i64", []string{"i64", "i32"}},
		{"jc_bb_putLong", "i64", []string{"i64", "i64"}},
		{"jc_bb_putFloat", "i64", []string{"i64", "i64"}},
		{"jc_bb_putDouble", "i64", []string{"i64", "i64"}},
		{"jc_base64_encoder", "i64", []string{"i32"}},
		{"jc_base64_decoder", "i64", []string{"i32"}},
		{"jc_base64_encode", "i64", []string{"i64", "i64"}},
		{"jc_base64_encodeString", "i64", []string{"i64", "i64"}},
		{"jc_base64_decode", "i64", []string{"i64", "i64"}},

		{"jc_inet_getByName", "i64", []string{"i64"}},
		{"jc_inet_getHostAddress", "i64", []string{"i64"}},
		{"jc_inet_getHostName", "i64", []string{"i64"}},
		{"jc_inet_getLocalHost", "i64", nil},
		{"jc_inet_isLoopback", "i32", []string{"i64"}},
		{"jc_inet_toString", "i64", []string{"i64"}},
		{"jc_socket_init_inet", "i64", []string{"i64", "i64", "i32"}},
		{"jc_url_init", "void", []string{"i64", "i64"}},
		{"jc_url_init_ctx", "void", []string{"i64", "i64", "i64"}},
		{"jc_url_init_parts", "void", []string{"i64", "i64", "i64", "i32", "i64"}},
		{"jc_url_init_parts3", "void", []string{"i64", "i64", "i64", "i64"}},
		{"jc_url_getProtocol", "i64", []string{"i64"}},
		{"jc_url_getHost", "i64", []string{"i64"}},
		{"jc_url_getFile", "i64", []string{"i64"}},
		{"jc_url_getPath", "i64", []string{"i64"}},
		{"jc_url_getQuery", "i64", []string{"i64"}},
		{"jc_url_getRef", "i64", []string{"i64"}},
		{"jc_url_getAuthority", "i64", []string{"i64"}},
		{"jc_url_getPort", "i32", []string{"i64"}},
		{"jc_url_getDefaultPort", "i32", []string{"i64"}},
		{"jc_url_toString", "i64", []string{"i64"}},
		{"jc_url_sameFile", "i32", []string{"i64", "i64"}},
		{"jc_url_equals", "i32", []string{"i64", "i64"}},
		{"jc_url_hashCode", "i32", []string{"i64"}},
		{"jc_url_openConnection", "i64", []string{"i64"}},
		{"jc_url_openConnectionProxy", "i64", []string{"i64", "i64"}},
		{"jc_url_openStream", "i64", []string{"i64"}},
		{"jc_url_getContent", "i64", []string{"i64"}},
		{"jc_proxy_type", "i64", []string{"i32"}},
		{"jc_proxy_no_proxy", "i64", nil},
		{"jc_proxy_init", "void", []string{"i64", "i64", "i64"}},
		{"jc_proxy_getType", "i64", []string{"i64"}},
		{"jc_proxy_address", "i64", []string{"i64"}},
		{"jc_proxy_toString", "i64", []string{"i64"}},
		{"jc_isaddr_init_host", "void", []string{"i64", "i64", "i32"}},
		{"jc_isaddr_init_inet", "void", []string{"i64", "i64", "i32"}},
		{"jc_isaddr_init_port", "void", []string{"i64", "i32"}},
		{"jc_isaddr_getHostString", "i64", []string{"i64"}},
		{"jc_isaddr_getHostName", "i64", []string{"i64"}},
		{"jc_isaddr_getPort", "i32", []string{"i64"}},
		{"jc_isaddr_getAddress", "i64", []string{"i64"}},
		{"jc_isaddr_isUnresolved", "i32", []string{"i64"}},
		{"jc_isaddr_toString", "i64", []string{"i64"}},
		{"jc_conn_setRequestMethod", "void", []string{"i64", "i64"}},
		{"jc_conn_getRequestMethod", "i64", []string{"i64"}},
		{"jc_conn_setDoOutput", "void", []string{"i64", "i32"}},
		{"jc_conn_getDoOutput", "i32", []string{"i64"}},
		{"jc_conn_setDoInput", "void", []string{"i64", "i32"}},
		{"jc_conn_getDoInput", "i32", []string{"i64"}},
		{"jc_conn_setRequestProperty", "void", []string{"i64", "i64", "i64"}},
		{"jc_conn_addRequestProperty", "void", []string{"i64", "i64", "i64"}},
		{"jc_conn_getRequestProperty", "i64", []string{"i64", "i64"}},
		{"jc_conn_getRequestProperties", "i64", []string{"i64"}},
		{"jc_conn_getOutputStream", "i64", []string{"i64"}},
		{"jc_output_stream_mem", "i64", nil},
		{"jc_stream_mem_array", "i64", []string{"i64"}},
		{"jc_conn_setConnectTimeout", "void", []string{"i64", "i32"}},
		{"jc_conn_getConnectTimeout", "i32", []string{"i64"}},
		{"jc_conn_setReadTimeout", "void", []string{"i64", "i32"}},
		{"jc_conn_getReadTimeout", "i32", []string{"i64"}},
		{"jc_conn_connect", "void", []string{"i64"}},
		{"jc_conn_getResponseCode", "i32", []string{"i64"}},
		{"jc_conn_getResponseMessage", "i64", []string{"i64"}},
		{"jc_conn_getHeaderField", "i64", []string{"i64", "i64"}},
		{"jc_conn_getHeaderFieldInt", "i32", []string{"i64", "i64", "i32"}},
		{"jc_conn_getHeaderFieldLong", "i64", []string{"i64", "i64", "i64"}},
		{"jc_conn_getHeaderFieldDate", "i64", []string{"i64", "i64", "i64"}},
		{"jc_conn_getHeaderFieldKey", "i64", []string{"i64", "i32"}},
		{"jc_conn_getHeaderFieldAt", "i64", []string{"i64", "i32"}},
		{"jc_conn_getHeaderFields", "i64", []string{"i64"}},
		{"jc_conn_getContentLength", "i32", []string{"i64"}},
		{"jc_conn_getContentLengthLong", "i64", []string{"i64"}},
		{"jc_conn_getContentType", "i64", []string{"i64"}},
		{"jc_conn_getContentEncoding", "i64", []string{"i64"}},
		{"jc_conn_getDate", "i64", []string{"i64"}},
		{"jc_conn_getLastModified", "i64", []string{"i64"}},
		{"jc_conn_getExpiration", "i64", []string{"i64"}},
		{"jc_conn_getInputStream", "i64", []string{"i64"}},
		{"jc_conn_getErrorStream", "i64", []string{"i64"}},
		{"jc_conn_getURL", "i64", []string{"i64"}},
		{"jc_conn_getContent", "i64", []string{"i64"}},
		{"jc_conn_getPermission", "i64", []string{"i64"}},
		{"jc_conn_disconnect", "void", []string{"i64"}},
		{"jc_conn_setFollowRedirects", "void", []string{"i64", "i32"}},
		{"jc_conn_getFollowRedirects", "i32", []string{"i64"}},
		{"jc_http_setFollowRedirects", "void", []string{"i32"}},
		{"jc_http_getFollowRedirects", "i32", nil},
		{"jc_conn_setFixedLength", "void", []string{"i64", "i32"}},
		{"jc_conn_setFixedLengthLong", "void", []string{"i64", "i64"}},
		{"jc_conn_setChunkedStreamingMode", "void", []string{"i64", "i32"}},
		{"jc_conn_usingProxy", "i32", []string{"i64"}},
		{"jc_conn_setUseCaches", "void", []string{"i64", "i32"}},
		{"jc_conn_getUseCaches", "i32", []string{"i64"}},
		{"jc_http_setDefaultUseCaches", "void", []string{"i32"}},
		{"jc_http_getDefaultUseCaches", "i32", nil},
		{"jc_conn_setAllowUserInteraction", "void", []string{"i64", "i32"}},
		{"jc_conn_getAllowUserInteraction", "i32", []string{"i64"}},
		{"jc_http_setDefaultAllowUserInteraction", "void", []string{"i32"}},
		{"jc_http_getDefaultAllowUserInteraction", "i32", nil},
		{"jc_conn_setIfModifiedSince", "void", []string{"i64", "i64"}},
		{"jc_conn_getIfModifiedSince", "i64", []string{"i64"}},
		{"jc_net_connect", "i32", []string{"ptr", "i32"}},
		{"jc_net_resolve", "i32", []string{"ptr", "ptr", "i32"}},
		{"jc_net_set_timeout", "i32", []string{"i32", "i32"}},
		{"jc_net_close_fd", "void", []string{"i32"}},

		{"jc_register_annotations", "void", []string{"ptr", "i32"}},
		{"jc_class_getAnnotation", "i64", []string{"i64", "i64"}},
		{"jc_class_isAnnotationPresent", "i32", []string{"i64", "i64"}},
		{"jc_class_getAnnotations", "i64", []string{"i64"}},
		{"jc_member_getAnnotation", "i64", []string{"i64", "i64"}},
		{"jc_member_isAnnotationPresent", "i32", []string{"i64", "i64"}},
		{"jc_member_getAnnotations", "i64", []string{"i64"}},
		{"jc_member_class", "i64", []string{"i64"}},
		{"jc_member_kind", "i32", []string{"i64"}},
		{"jc_member_name_c", "ptr", []string{"i64"}},

		{"jc_register_proxy_methods", "void", []string{"ptr", "i32"}},
		{"jc_proxy_new", "i64", []string{"i64"}},
		{"jc_proxy_new_instance", "i64", []string{"i64", "i64", "i64"}},
		{"jc_proxy_get_handler", "i64", []string{"i64"}},
		{"jc_proxy_is_proxy", "i32", []string{"i64"}},
		{"jc_proxy_method_at", "i64", []string{"i32"}},

		{"jc_monitor_tryenter", "i32", []string{"i64"}},
		{"jc_monitor_owned_by_current", "i32", []string{"i64"}},
		{"jc_atomic_get", "i64", []string{"i64"}},
		{"jc_atomic_set", "void", []string{"i64", "i64"}},
		{"jc_atomic_getAndSet", "i64", []string{"i64", "i64"}},
		{"jc_atomic_compareAndSet", "i32", []string{"i64", "i64", "i64"}},
		{"jc_atomic_addAndGet", "i64", []string{"i64", "i64"}},
		{"jc_atomic_getAndAdd", "i64", []string{"i64", "i64"}},
		{"jc_atomic_incrementAndGet", "i64", []string{"i64"}},
		{"jc_atomic_getAndIncrement", "i64", []string{"i64"}},
		{"jc_atomic_decrementAndGet", "i64", []string{"i64"}},
		{"jc_lock_init", "void", []string{"i64"}},
		{"jc_lock_lock", "void", []string{"i64"}},
		{"jc_lock_unlock", "void", []string{"i64"}},
		{"jc_lock_tryLock", "i32", []string{"i64"}},
		{"jc_lock_isHeldByCurrent", "i32", []string{"i64"}},
		{"jc_tls_init", "void", []string{"i64"}},
		{"jc_tls_with", "i64", []string{"i64"}},
		{"jc_tls_get", "i64", []string{"i64"}},
		{"jc_tls_set", "void", []string{"i64", "i64"}},
		{"jc_tls_remove", "void", []string{"i64"}},
		{"jc_timeunit_of", "i64", []string{"i32"}},
		{"jc_timeunit_toMillis", "i64", []string{"i64", "i64"}},
		{"jc_future_get_unit", "i64", []string{"i64", "i64", "i64"}},
		{"jc_latch_await_unit", "i32", []string{"i64", "i64", "i64"}},
		{"jc_chm_put", "i64", []string{"i64", "i64", "i64"}},
		{"jc_chm_get", "i64", []string{"i64", "i64"}},
		{"jc_chm_putIfAbsent", "i64", []string{"i64", "i64", "i64"}},
		{"jc_chm_remove", "i64", []string{"i64", "i64"}},
		{"jc_chm_contains", "i32", []string{"i64", "i64"}},
		{"jc_chm_size", "i32", []string{"i64"}},
		{"jc_chm_isEmpty", "i32", []string{"i64"}},
		{"jc_chm_clear", "void", []string{"i64"}},
		{"jc_chm_getOrDefault", "i64", []string{"i64", "i64", "i64"}},
		{"jc_chm_replace_kv", "i64", []string{"i64", "i64", "i64"}},
		{"jc_chm_replace_kvv", "i32", []string{"i64", "i64", "i64", "i64"}},
		{"jc_chm_remove_kv", "i32", []string{"i64", "i64", "i64"}},
		{"jc_chm_computeIfAbsent", "i64", []string{"i64", "i64", "i64"}},
		{"jc_chm_computeIfPresent", "i64", []string{"i64", "i64", "i64"}},
		{"jc_chm_compute", "i64", []string{"i64", "i64", "i64"}},
		{"jc_chm_merge", "i64", []string{"i64", "i64", "i64", "i64"}},
		{"jc_chm_keySet", "i64", []string{"i64"}},
		{"jc_chm_entrySet", "i64", []string{"i64"}},
		{"jc_chm_values", "i64", []string{"i64"}},

		{"jc_net_init", "void", nil},
		{"jc_socket_new", "i64", nil},
		{"jc_dgram_init", "void", []string{"i64", "i32"}},
		{"jc_dgram_getLocalPort", "i32", []string{"i64"}},
		{"jc_dgram_close", "void", []string{"i64"}},
		{"jc_dgram_setSoTimeout", "void", []string{"i64", "i32"}},
		{"jc_dgram_send", "void", []string{"i64", "i64"}},
		{"jc_dgram_receive", "void", []string{"i64", "i64"}},
		{"jc_packet_init", "void", []string{"i64", "i64", "i32"}},
		{"jc_packet_init_off", "void", []string{"i64", "i64", "i32", "i32"}},
		{"jc_packet_init_addr", "void", []string{"i64", "i64", "i32", "i64", "i32"}},
		{"jc_packet_init_addr_off", "void", []string{"i64", "i64", "i32", "i32", "i64", "i32"}},
		{"jc_packet_getData", "i64", []string{"i64"}},
		{"jc_packet_getLength", "i32", []string{"i64"}},
		{"jc_packet_getOffset", "i32", []string{"i64"}},
		{"jc_packet_getAddress", "i64", []string{"i64"}},
		{"jc_packet_getPort", "i32", []string{"i64"}},
		{"jc_packet_setData", "void", []string{"i64", "i64"}},
		{"jc_packet_setLength", "void", []string{"i64", "i32"}},
		{"jc_packet_setPort", "void", []string{"i64", "i32"}},
		{"jc_packet_setAddress", "void", []string{"i64", "i64"}},
		{"jc_socket_init_host", "void", []string{"i64", "i64", "i32"}},
		{"jc_socket_getPort", "i32", []string{"i64"}},
		{"jc_socket_getInputStream", "i64", []string{"i64"}},
		{"jc_socket_getOutputStream", "i64", []string{"i64"}},
		{"jc_socket_setSoTimeout", "void", []string{"i64", "i32"}},
		{"jc_socket_close", "void", []string{"i64"}},
		{"jc_socket_isClosed", "i32", []string{"i64"}},
		{"jc_serversocket_new", "i64", nil},
		{"jc_serversocket_init", "void", []string{"i64", "i32", "i32"}},
		{"jc_serversocket_getLocalPort", "i32", []string{"i64"}},
		{"jc_serversocket_accept", "i64", []string{"i64"}},
		{"jc_serversocket_close", "void", []string{"i64"}},
		{"jc_serversocket_isClosed", "i32", []string{"i64"}},
		{"jc_serversocket_setSoTimeout", "void", []string{"i64", "i32"}},
		{"jc_stream_from_file", "i64", []string{"ptr", "i32"}},
		{"jc_writer_stream_init", "void", []string{"i64", "i64"}},

		{"jc_exec_new_fixed", "i64", []string{"i32"}},
		{"jc_exec_new_single", "i64", nil},
		{"jc_exec_new_cached", "i64", nil},
		{"jc_exec_new_work_stealing", "i64", nil},
		{"jc_exec_execute", "void", []string{"i64", "i64"}},
		{"jc_exec_submit", "i64", []string{"i64", "i64"}},
		{"jc_exec_submit_runnable", "i64", []string{"i64", "i64"}},
		{"jc_exec_shutdown", "void", []string{"i64"}},
		{"jc_exec_shutdown_now_list", "i64", []string{"i64"}},
		{"jc_exec_isShutdown", "i32", []string{"i64"}},
		{"jc_future_get", "i64", []string{"i64"}},
		{"jc_future_get_timeout", "i64", []string{"i64", "i64"}},
		{"jc_future_isDone", "i32", []string{"i64"}},
		{"jc_future_cancel", "i32", []string{"i64", "i32"}},
		{"jc_latch_new", "void", []string{"i64", "i32"}},
		{"jc_latch_countDown", "void", []string{"i64"}},
		{"jc_latch_await", "void", []string{"i64"}},
		{"jc_latch_await_timeout", "i32", []string{"i64", "i64"}},
		{"jc_latch_getCount", "i64", []string{"i64"}},

		{"jc_register_resources", "void", []string{"ptr", "i32"}},
		{"jc_resource_exists", "i32", []string{"i64"}},
		{"jc_resource_bytes", "i64", []string{"i64"}},
		{"jc_resource_stream", "i64", []string{"i64"}},
		{"jc_class_resource_stream", "i64", []string{"i64", "i64"}},
		{"jc_classloader_getSystem", "i64", nil},
		{"jc_classloader_resource_stream", "i64", []string{"i64", "i64"}},
		{"jc_service_load", "i64", []string{"i64"}},
		{"jc_service_load_loader", "i64", []string{"i64", "i64"}},
		{"jc_service_iterator", "i64", []string{"i64"}},
		{"jc_service_stream", "i64", []string{"i64"}},
		{"jc_props_init", "void", []string{"i64"}},
		{"jc_props_init_defaults", "void", []string{"i64", "i64"}},
		{"jc_props_load_stream", "void", []string{"i64", "i64"}},
		{"jc_props_get", "i64", []string{"i64", "i64"}},
		{"jc_props_get_or", "i64", []string{"i64", "i64", "i64"}},
		{"jc_props_set", "i64", []string{"i64", "i64", "i64"}},
		{"jc_props_names", "i64", []string{"i64"}},
		{"jc_props_size", "i32", []string{"i64"}},

		{"jc_register_reflection", "void", []string{"ptr", "i32"}},
		{"jc_register_serialization", "void", []string{"ptr", "i32"}},
		{"jc_ser_write_init", "void", []string{"i64", "i64"}},
		{"jc_ser_write_init_null", "void", []string{"i64"}},
		{"jc_ser_write_object", "void", []string{"i64", "i64"}},
		{"jc_ser_write_unshared", "void", []string{"i64", "i64"}},
		{"jc_ser_write_default", "void", []string{"i64"}},
		{"jc_ser_write_boolean", "void", []string{"i64", "i32"}},
		{"jc_ser_write_byte", "void", []string{"i64", "i32"}},
		{"jc_ser_write_short", "void", []string{"i64", "i32"}},
		{"jc_ser_write_char", "void", []string{"i64", "i32"}},
		{"jc_ser_write_int", "void", []string{"i64", "i32"}},
		{"jc_ser_write_long", "void", []string{"i64", "i64"}},
		{"jc_ser_write_float", "void", []string{"i64", "i64"}},
		{"jc_ser_write_double", "void", []string{"i64", "i64"}},
		{"jc_ser_write_utf", "void", []string{"i64", "i64"}},
		{"jc_ser_write_bytes", "void", []string{"i64", "i64"}},
		{"jc_ser_write_chars", "void", []string{"i64", "i64"}},
		{"jc_ser_write_flush", "void", []string{"i64"}},
		{"jc_ser_write_close", "void", []string{"i64"}},
		{"jc_ser_write_reset", "void", []string{"i64"}},
		{"jc_ser_write_protocol", "void", []string{"i64", "i32"}},
		{"jc_ser_write_replace_enable", "i32", []string{"i64", "i32"}},
		{"jc_ser_read_init", "void", []string{"i64", "i64"}},
		{"jc_ser_read_init_null", "void", []string{"i64"}},
		{"jc_ser_read_object", "i64", []string{"i64"}},
		{"jc_ser_read_unshared", "i64", []string{"i64"}},
		{"jc_ser_read_default", "void", []string{"i64"}},
		{"jc_ser_read_boolean", "i32", []string{"i64"}},
		{"jc_ser_read_byte", "i32", []string{"i64"}},
		{"jc_ser_read_unsigned_byte", "i32", []string{"i64"}},
		{"jc_ser_read_short", "i32", []string{"i64"}},
		{"jc_ser_read_unsigned_short", "i32", []string{"i64"}},
		{"jc_ser_read_char", "i32", []string{"i64"}},
		{"jc_ser_read_int", "i32", []string{"i64"}},
		{"jc_ser_read_long", "i64", []string{"i64"}},
		{"jc_ser_read_float", "i64", []string{"i64"}},
		{"jc_ser_read_double", "i64", []string{"i64"}},
		{"jc_ser_read_utf", "i64", []string{"i64"}},
		{"jc_ser_read_fully", "void", []string{"i64", "i64"}},
		{"jc_ser_read_fully_range", "void", []string{"i64", "i64", "i32", "i32"}},
		{"jc_ser_read_skip", "i32", []string{"i64", "i32"}},
		{"jc_ser_read_available", "i32", []string{"i64"}},
		{"jc_ser_read_close", "void", []string{"i64"}},
		{"jc_ser_read_replace_enable", "i32", []string{"i64", "i32"}},
		{"jc_ser_class_lookup", "i64", []string{"i64", "i32"}},
		{"jc_ser_class_getName", "i64", []string{"i64"}},
		{"jc_ser_class_getSerialVersionUID", "i64", []string{"i64"}},
		{"jc_ser_class_getFields", "i64", []string{"i64"}},
		{"jc_ser_class_getField", "i64", []string{"i64", "i64"}},
		{"jc_ser_class_forClass", "i64", []string{"i64"}},
		{"jc_ser_class_toString", "i64", []string{"i64"}},
		{"jc_ser_field_init", "void", []string{"i64", "i64", "i64"}},
		{"jc_ser_field_init_unshared", "void", []string{"i64", "i64", "i64", "i32"}},
		{"jc_ser_field_getName", "i64", []string{"i64"}},
		{"jc_ser_field_getTypeCode", "i32", []string{"i64"}},
		{"jc_ser_field_getTypeString", "i64", []string{"i64"}},
		{"jc_ser_field_getType", "i64", []string{"i64"}},
		{"jc_ser_field_isPrimitive", "i32", []string{"i64"}},
		{"jc_ser_field_getOffset", "i32", []string{"i64"}},
		{"jc_ser_field_isUnshared", "i32", []string{"i64"}},
		{"jc_ser_field_toString", "i64", []string{"i64"}},
		{"jc_reflect_forName", "i64", []string{"i64"}},
		{"jc_reflect_forName_init", "i64", []string{"i64", "i32", "i64"}},
		{"jc_reflect_getDeclaredMethod", "i64", []string{"i64", "i64", "i64"}},
		{"jc_reflect_getMethod", "i64", []string{"i64", "i64", "i64"}},
		{"jc_reflect_getDeclaredConstructor", "i64", []string{"i64", "i64"}},
		{"jc_reflect_getDeclaredMethods", "i64", []string{"i64"}},
		{"jc_reflect_getConstructors", "i64", []string{"i64"}},
		{"jc_reflect_getDeclaredConstructors", "i64", []string{"i64"}},
		{"jc_reflect_getDeclaredField", "i64", []string{"i64", "i64"}},
		{"jc_reflect_getField", "i64", []string{"i64", "i64"}},
		{"jc_reflect_field_int", "i32", []string{"i64", "i64"}},
		{"jc_reflect_field_long", "i64", []string{"i64", "i64"}},
		{"jc_reflect_field_bool", "i32", []string{"i64", "i64"}},
		{"jc_reflect_field_set_int", "void", []string{"i64", "i64", "i32"}},
		{"jc_reflect_field_set_long", "void", []string{"i64", "i64", "i64"}},
		{"jc_reflect_field_set_bool", "void", []string{"i64", "i64", "i32"}},
		{"jc_reflect_getDeclaredFields", "i64", []string{"i64"}},
		{"jc_reflect_method_invoke", "i64", []string{"i64", "i64", "i64"}},
		{"jc_reflect_constructor_newInstance", "i64", []string{"i64", "i64"}},
		{"jc_reflect_class_newInstance", "i64", []string{"i64"}},
		{"jc_reflect_field_get", "i64", []string{"i64", "i64"}},
		{"jc_reflect_field_set", "void", []string{"i64", "i64", "i64"}},
		{"jc_modifier_isPrivate", "i32", []string{"i32"}},
		{"jc_modifier_isProtected", "i32", []string{"i32"}},
		{"jc_modifier_isFinal", "i32", []string{"i32"}},
		{"jc_modifier_isSynchronized", "i32", []string{"i32"}},
		{"jc_modifier_isVolatile", "i32", []string{"i32"}},
		{"jc_modifier_isNative", "i32", []string{"i32"}},
		{"jc_modifier_isInterface", "i32", []string{"i32"}},
		{"jc_modifier_isAbstract", "i32", []string{"i32"}},
		{"jc_reflect_member_name", "i64", []string{"i64"}},
		{"jc_reflect_member_modifiers", "i32", []string{"i64"}},
		{"jc_reflect_member_type", "i64", []string{"i64"}},
		{"jc_reflect_member_params", "i64", []string{"i64"}},
		{"jc_reflect_member_param_count", "i32", []string{"i64"}},
		{"jc_reflect_getEnclosingMethod", "i64", []string{"i64"}},
		{"jc_reflect_getEnclosingConstructor", "i64", []string{"i64"}},
		{"jc_reflect_member_isBridge", "i32", []string{"i64"}},
		{"jc_reflect_member_isSynthetic", "i32", []string{"i64"}},
		{"jc_reflect_member_isVarArgs", "i32", []string{"i64"}},
		{"jc_reflect_member_isDefault", "i32", []string{"i64"}},
		{"jc_reflect_member_isEnumConstant", "i32", []string{"i64"}},
		{"jc_reflect_setAccessible", "void", []string{"i64", "i32"}},
		{"jc_reflect_isAccessible", "i32", []string{"i64"}},
		{"jc_reflect_trySetAccessible", "i32", []string{"i64"}},
		{"jc_reflect_method_invoke_caller", "i64", []string{"i64", "i64", "i64", "ptr"}},
		{"jc_reflect_constructor_newInstance_caller", "i64", []string{"i64", "i64", "ptr"}},
		{"jc_reflect_class_newInstance_caller", "i64", []string{"i64", "ptr"}},
		{"jc_reflect_field_get_caller", "i64", []string{"i64", "i64", "ptr"}},
		{"jc_reflect_field_int_caller", "i32", []string{"i64", "i64", "ptr"}},
		{"jc_reflect_field_long_caller", "i64", []string{"i64", "i64", "ptr"}},
		{"jc_reflect_field_bool_caller", "i32", []string{"i64", "i64", "ptr"}},
		{"jc_reflect_field_set_caller", "void", []string{"i64", "i64", "i64", "ptr"}},
		{"jc_reflect_field_set_int_caller", "void", []string{"i64", "i64", "i32", "ptr"}},
		{"jc_reflect_field_set_long_caller", "void", []string{"i64", "i64", "i64", "ptr"}},
		{"jc_reflect_field_set_bool_caller", "void", []string{"i64", "i64", "i32", "ptr"}},
		{"jc_class_getModifiers", "i32", []string{"i64"}},
		{"jc_class_isSynthetic", "i32", []string{"i64"}},
		{"jc_class_isInterface", "i32", []string{"i64"}},
		{"jc_class_isEnum", "i32", []string{"i64"}},
		{"jc_class_isAnnotation", "i32", []string{"i64"}},
		{"jc_class_isMemberClass", "i32", []string{"i64"}},
		{"jc_class_isLocalClass", "i32", []string{"i64"}},
		{"jc_class_isAnonymousClass", "i32", []string{"i64"}},
		{"jc_class_getEnclosingClass", "i64", []string{"i64"}},
		{"jc_class_getDeclaredClasses", "i64", []string{"i64"}},
		{"jc_class_getClasses", "i64", []string{"i64"}},
		{"jc_class_getDeclaringClass", "i64", []string{"i64"}},
		{"jc_class_getNestHost", "i64", []string{"i64"}},
		{"jc_class_getNestMembers", "i64", []string{"i64"}},
		{"jc_class_isNestmateOf", "i32", []string{"i64", "i64"}},
		{"jc_class_isPrimitive", "i32", []string{"i64"}},
		{"jc_class_getComponentType", "i64", []string{"i64"}},
		{"jc_array_newInstance", "i64", []string{"i64", "i32"}},
		{"jc_array_get", "i64", []string{"i64", "i32"}},
		{"jc_array_set", "void", []string{"i64", "i32", "i64"}},

		{"jc_class_getSimpleName", "i64", []string{"i64"}},

		{"jc_localdate_now", "i64", nil},
		{"jc_localdate_of", "i64", []string{"i32", "i32", "i32"}},
		{"jc_localdate_of_epoch", "i64", []string{"i64"}},
		{"jc_localdate_parse", "i64", []string{"i64"}},
		{"jc_localdate_toEpochDay", "i64", []string{"i64"}},
		{"jc_localdate_getYear", "i32", []string{"i64"}},
		{"jc_localdate_getMonthValue", "i32", []string{"i64"}},
		{"jc_localdate_getDayOfMonth", "i32", []string{"i64"}},
		{"jc_localdate_getDayOfYear", "i32", []string{"i64"}},
		{"jc_localdate_getDayOfWeek", "i32", []string{"i64"}},
		{"jc_localdate_getMonth", "i64", []string{"i64"}},
		{"jc_localdate_getDayOfWeekEnum", "i64", []string{"i64"}},
		{"jc_localdate_lengthOfMonth", "i32", []string{"i64"}},
		{"jc_localdate_isLeapYear", "i32", []string{"i64"}},
		{"jc_zoneoffset_utc", "i64", nil},
		{"jc_zone_system_default", "i64", nil},
		{"jc_zone_id_of", "i64", []string{"i64"}},
		{"jc_zoneoffset_of", "i64", []string{"i64"}},
		{"jc_zoneoffset_of_hours", "i64", []string{"i32"}},
		{"jc_zoneoffset_of_hours_minutes", "i64", []string{"i32", "i32"}},
		{"jc_zone_get_offset", "i32", []string{"i64"}},
		{"jc_zone_get_id", "i64", []string{"i64"}},
		{"jc_zone_equal", "i32", []string{"i64", "i64"}},
		{"jc_zoned_of_lt", "i64", []string{"i64", "i64"}},
		{"jc_zoned_of_date_time", "i64", []string{"i64", "i64", "i64"}},
		{"jc_zoned_of_instant", "i64", []string{"i64", "i64"}},
		{"jc_localdatetime_at_zone", "i64", []string{"i64", "i64"}},
		{"jc_zoned_to_local_date", "i64", []string{"i64"}},
		{"jc_zoned_to_local_time", "i64", []string{"i64"}},
		{"jc_zoned_to_local_datetime", "i64", []string{"i64"}},
		{"jc_zoned_get_offset", "i64", []string{"i64"}},
		{"jc_zoned_get_zone", "i64", []string{"i64"}},
		{"jc_zoned_get_year", "i32", []string{"i64"}},
		{"jc_zoned_get_month", "i32", []string{"i64"}},
		{"jc_zoned_get_day", "i32", []string{"i64"}},
		{"jc_zoned_get_hour", "i32", []string{"i64"}},
		{"jc_zoned_get_minute", "i32", []string{"i64"}},
		{"jc_zoned_get_second", "i32", []string{"i64"}},
		{"jc_zoned_to_instant", "i64", []string{"i64"}},
		{"jc_zoned_to_epoch_second", "i64", []string{"i64"}},
		{"jc_zoned_with_zone_same_instant", "i64", []string{"i64", "i64"}},
		{"jc_zoned_plus_days", "i64", []string{"i64", "i64"}},
		{"jc_zoned_plus_hours", "i64", []string{"i64", "i64"}},
		{"jc_zoned_plus_months", "i64", []string{"i64", "i64"}},
		{"jc_zoned_toString", "i64", []string{"i64"}},
		{"jc_yearmonth_of", "i64", []string{"i32", "i32"}},
		{"jc_yearmonth_getYear", "i32", []string{"i64"}},
		{"jc_yearmonth_getMonthValue", "i32", []string{"i64"}},
		{"jc_yearmonth_getMonth", "i64", []string{"i64"}},
		{"jc_yearmonth_lengthOfMonth", "i32", []string{"i64"}},
		{"jc_yearmonth_isLeapYear", "i32", []string{"i64"}},
		{"jc_yearmonth_atDay", "i64", []string{"i64", "i32"}},
		{"jc_yearmonth_atEndOfMonth", "i64", []string{"i64"}},
		{"jc_yearmonth_plusYears", "i64", []string{"i64", "i64"}},
		{"jc_yearmonth_plusMonths", "i64", []string{"i64", "i64"}},
		{"jc_yearmonth_minusYears", "i64", []string{"i64", "i64"}},
		{"jc_yearmonth_minusMonths", "i64", []string{"i64", "i64"}},
		{"jc_yearmonth_compareTo", "i32", []string{"i64", "i64"}},
		{"jc_yearmonth_isBefore", "i32", []string{"i64", "i64"}},
		{"jc_yearmonth_isAfter", "i32", []string{"i64", "i64"}},
		{"jc_yearmonth_toString", "i64", []string{"i64"}},
		{"jc_monthday_of", "i64", []string{"i32", "i32"}},
		{"jc_monthday_of_month", "i64", []string{"i64", "i32"}},
		{"jc_yearmonth_of_month", "i64", []string{"i32", "i64"}},
		{"jc_monthday_getMonthValue", "i32", []string{"i64"}},
		{"jc_monthday_getDayOfMonth", "i32", []string{"i64"}},
		{"jc_monthday_getMonth", "i64", []string{"i64"}},
		{"jc_monthday_atYear", "i64", []string{"i64", "i32"}},
		{"jc_monthday_isValidYear", "i32", []string{"i64", "i32"}},
		{"jc_monthday_compareTo", "i32", []string{"i64", "i64"}},
		{"jc_monthday_toString", "i64", []string{"i64"}},
		{"jc_period_of", "i64", []string{"i32", "i32", "i32"}},
		{"jc_period_zero", "i64", nil},
		{"jc_period_of_years", "i64", []string{"i32"}},
		{"jc_period_of_months", "i64", []string{"i32"}},
		{"jc_period_of_weeks", "i64", []string{"i32"}},
		{"jc_period_of_days", "i64", []string{"i32"}},
		{"jc_period_getYears", "i32", []string{"i64"}},
		{"jc_period_getMonths", "i32", []string{"i64"}},
		{"jc_period_getDays", "i32", []string{"i64"}},
		{"jc_period_between", "i64", []string{"i64", "i64"}},
		{"jc_period_normalized", "i64", []string{"i64"}},
		{"jc_period_plus", "i64", []string{"i64", "i64"}},
		{"jc_period_minus", "i64", []string{"i64", "i64"}},
		{"jc_period_multipliedBy", "i64", []string{"i64", "i32"}},
		{"jc_period_negated", "i64", []string{"i64"}},
		{"jc_period_isZero", "i32", []string{"i64"}},
		{"jc_period_isNegative", "i32", []string{"i64"}},
		{"jc_period_toString", "i64", []string{"i64"}},
		{"jc_localdate_plus_period", "i64", []string{"i64", "i64"}},
		{"jc_localdate_minus_period", "i64", []string{"i64", "i64"}},
		{"jc_localdate_plusDays", "i64", []string{"i64", "i64"}},
		{"jc_localdate_plusWeeks", "i64", []string{"i64", "i64"}},
		{"jc_localdate_plusMonths", "i64", []string{"i64", "i64"}},
		{"jc_localdate_plusYears", "i64", []string{"i64", "i64"}},
		{"jc_localdate_minusDays", "i64", []string{"i64", "i64"}},
		{"jc_localdate_minusMonths", "i64", []string{"i64", "i64"}},
		{"jc_localdate_minusYears", "i64", []string{"i64", "i64"}},
		{"jc_localdate_withYear", "i64", []string{"i64", "i32"}},
		{"jc_localdate_withMonth", "i64", []string{"i64", "i32"}},
		{"jc_localdate_withDayOfMonth", "i64", []string{"i64", "i32"}},
		{"jc_localdate_compareTo", "i32", []string{"i64", "i64"}},
		{"jc_localdate_isBefore", "i32", []string{"i64", "i64"}},
		{"jc_localdate_isAfter", "i32", []string{"i64", "i64"}},
		{"jc_localdate_isEqual", "i32", []string{"i64", "i64"}},
		{"jc_localdate_equals", "i32", []string{"i64", "i64"}},
		{"jc_localdate_hashCode", "i32", []string{"i64"}},
		{"jc_localdate_toString", "i64", []string{"i64"}},
		{"jc_localdate_atStartOfDay", "i64", []string{"i64"}},
		{"jc_localdate_atTime", "i64", []string{"i64", "i64"}},
		{"jc_localdate_atTime_hm", "i64", []string{"i64", "i32", "i32"}},
		{"jc_localdate_atTime_hms", "i64", []string{"i64", "i32", "i32", "i32"}},
		{"jc_localtime_now", "i64", nil},
		{"jc_localtime_of_hm", "i64", []string{"i32", "i32"}},
		{"jc_localtime_of_hms", "i64", []string{"i32", "i32", "i32"}},
		{"jc_localtime_of_hmsn", "i64", []string{"i32", "i32", "i32", "i32"}},
		{"jc_localtime_ofNanoOfDay", "i64", []string{"i64"}},
		{"jc_localtime_parse", "i64", []string{"i64"}},
		{"jc_localtime_toNanoOfDay", "i64", []string{"i64"}},
		{"jc_localtime_getHour", "i32", []string{"i64"}},
		{"jc_localtime_getMinute", "i32", []string{"i64"}},
		{"jc_localtime_getSecond", "i32", []string{"i64"}},
		{"jc_localtime_getNano", "i32", []string{"i64"}},
		{"jc_localtime_plusHours", "i64", []string{"i64", "i64"}},
		{"jc_localtime_plusMinutes", "i64", []string{"i64", "i64"}},
		{"jc_localtime_plusSeconds", "i64", []string{"i64", "i64"}},
		{"jc_localtime_plusNanos", "i64", []string{"i64", "i64"}},
		{"jc_localtime_minusHours", "i64", []string{"i64", "i64"}},
		{"jc_localtime_minusMinutes", "i64", []string{"i64", "i64"}},
		{"jc_localtime_minusSeconds", "i64", []string{"i64", "i64"}},
		{"jc_localtime_compareTo", "i32", []string{"i64", "i64"}},
		{"jc_localtime_isBefore", "i32", []string{"i64", "i64"}},
		{"jc_localtime_isAfter", "i32", []string{"i64", "i64"}},
		{"jc_localtime_equals", "i32", []string{"i64", "i64"}},
		{"jc_localtime_hashCode", "i32", []string{"i64"}},
		{"jc_localtime_toString", "i64", []string{"i64"}},
		{"jc_localdatetime_now", "i64", nil},
		{"jc_localdatetime_of", "i64", []string{"i64", "i64"}},
		{"jc_localdatetime_of_5", "i64", []string{"i32", "i32", "i32", "i32", "i32"}},
		{"jc_localdatetime_of_6", "i64", []string{"i32", "i32", "i32", "i32", "i32", "i32"}},
		{"jc_localdatetime_of_8", "i64", []string{"i32", "i32", "i32", "i32", "i32", "i32", "i32"}},
		{"jc_localdatetime_parse", "i64", []string{"i64"}},
		{"jc_localdatetime_toLocalDate", "i64", []string{"i64"}},
		{"jc_localdatetime_toLocalTime", "i64", []string{"i64"}},
		{"jc_localdatetime_getYear", "i32", []string{"i64"}},
		{"jc_localdatetime_getMonthValue", "i32", []string{"i64"}},
		{"jc_localdatetime_getDayOfMonth", "i32", []string{"i64"}},
		{"jc_localdatetime_getDayOfWeek", "i32", []string{"i64"}},
		{"jc_localdatetime_getDayOfWeekEnum", "i64", []string{"i64"}},
		{"jc_localdatetime_getHour", "i32", []string{"i64"}},
		{"jc_localdatetime_getMinute", "i32", []string{"i64"}},
		{"jc_localdatetime_getSecond", "i32", []string{"i64"}},
		{"jc_localdatetime_getNano", "i32", []string{"i64"}},
		{"jc_localdatetime_plusDays", "i64", []string{"i64", "i64"}},
		{"jc_localdatetime_plusWeeks", "i64", []string{"i64", "i64"}},
		{"jc_localdatetime_minusDays", "i64", []string{"i64", "i64"}},
		{"jc_localdatetime_plusHours", "i64", []string{"i64", "i64"}},
		{"jc_localdatetime_plusMinutes", "i64", []string{"i64", "i64"}},
		{"jc_localdatetime_plusSeconds", "i64", []string{"i64", "i64"}},
		{"jc_localdatetime_minusHours", "i64", []string{"i64", "i64"}},
		{"jc_localdatetime_compareTo", "i32", []string{"i64", "i64"}},
		{"jc_localdatetime_isBefore", "i32", []string{"i64", "i64"}},
		{"jc_localdatetime_isAfter", "i32", []string{"i64", "i64"}},
		{"jc_localdatetime_equals", "i32", []string{"i64", "i64"}},
		{"jc_localdatetime_toString", "i64", []string{"i64"}},
		{"jc_instant_now", "i64", nil},
		{"jc_instant_ofEpochSecond", "i64", []string{"i64"}},
		{"jc_instant_ofEpochSecondNano", "i64", []string{"i64", "i64"}},
		{"jc_instant_ofEpochMilli", "i64", []string{"i64"}},
		{"jc_instant_getEpochSecond", "i64", []string{"i64"}},
		{"jc_instant_getNano", "i32", []string{"i64"}},
		{"jc_instant_toEpochMilli", "i64", []string{"i64"}},
		{"jc_instant_plusSeconds", "i64", []string{"i64", "i64"}},
		{"jc_instant_plusMillis", "i64", []string{"i64", "i64"}},
		{"jc_instant_minusSeconds", "i64", []string{"i64", "i64"}},
		{"jc_instant_minusMillis", "i64", []string{"i64", "i64"}},
		{"jc_instant_compareTo", "i32", []string{"i64", "i64"}},
		{"jc_instant_isBefore", "i32", []string{"i64", "i64"}},
		{"jc_instant_isAfter", "i32", []string{"i64", "i64"}},
		{"jc_instant_equals", "i32", []string{"i64", "i64"}},
		{"jc_instant_toString", "i64", []string{"i64"}},
		{"jc_instant_parse", "i64", []string{"i64"}},
		{"jc_duration_ofSeconds", "i64", []string{"i64"}},
		{"jc_duration_ofMillis", "i64", []string{"i64"}},
		{"jc_duration_ofMinutes", "i64", []string{"i64"}},
		{"jc_duration_ofHours", "i64", []string{"i64"}},
		{"jc_duration_ofDays", "i64", []string{"i64"}},
		{"jc_duration_getSeconds", "i64", []string{"i64"}},
		{"jc_duration_getNano", "i32", []string{"i64"}},
		{"jc_duration_toMillis", "i64", []string{"i64"}},
		{"jc_duration_toSeconds", "i64", []string{"i64"}},
		{"jc_duration_plusSeconds", "i64", []string{"i64", "i64"}},
		{"jc_duration_plusMillis", "i64", []string{"i64", "i64"}},
		{"jc_duration_plusMinutes", "i64", []string{"i64", "i64"}},
		{"jc_duration_plusHours", "i64", []string{"i64", "i64"}},
		{"jc_duration_minusSeconds", "i64", []string{"i64", "i64"}},
		{"jc_duration_minusMillis", "i64", []string{"i64", "i64"}},
		{"jc_duration_isZero", "i32", []string{"i64"}},
		{"jc_duration_isNegative", "i32", []string{"i64"}},
		{"jc_duration_compareTo", "i32", []string{"i64", "i64"}},
		{"jc_duration_equals", "i32", []string{"i64", "i64"}},
		{"jc_duration_toString", "i64", []string{"i64"}},
		{"jc_month_of", "i64", []string{"i32"}},
		{"jc_month_getValue", "i32", []string{"i64"}},
		{"jc_month_name", "i64", []string{"i64"}},
		{"jc_month_compareTo", "i32", []string{"i64", "i64"}},
		{"jc_dow_of", "i64", []string{"i32"}},
		{"jc_dow_getValue", "i32", []string{"i64"}},
		{"jc_dow_name", "i64", []string{"i64"}},
		{"jc_dow_compareTo", "i32", []string{"i64", "i64"}},
		{"jc_dtf_ofPattern", "i64", []string{"i64"}},
		{"jc_dtf_iso_local_date", "i64", nil},
		{"jc_dtf_iso_local_time", "i64", nil},
		{"jc_dtf_iso_local_date_time", "i64", nil},
		{"jc_dtf_iso_instant", "i64", nil},
		{"jc_dtf_iso_date", "i64", nil},
		{"jc_dtf_format", "i64", []string{"i64", "i64"}},
		{"jc_dtf_toString", "i64", []string{"i64"}},
		{"jc_localdate_format", "i64", []string{"i64", "i64"}},
		{"jc_localtime_format", "i64", []string{"i64", "i64"}},
		{"jc_localdatetime_format", "i64", []string{"i64", "i64"}},
		{"jc_instant_format", "i64", []string{"i64", "i64"}},
		{"jc_date_init", "void", []string{"i64"}},
		{"jc_date_init_long", "void", []string{"i64", "i64"}},
		{"jc_date_getTime", "i64", []string{"i64"}},
		{"jc_date_setTime", "void", []string{"i64", "i64"}},
		{"jc_date_before", "i32", []string{"i64", "i64"}},
		{"jc_date_after", "i32", []string{"i64", "i64"}},
		{"jc_date_compareTo", "i32", []string{"i64", "i64"}},
		{"jc_date_equals", "i32", []string{"i64", "i64"}},
		{"jc_date_hashCode", "i32", []string{"i64"}},
		{"jc_date_toString", "i64", []string{"i64"}},
		{"jc_timezone_getDefault", "i64", nil},
		{"jc_timezone_getTimeZone", "i64", []string{"i64"}},
		{"jc_timezone_getID", "i64", []string{"i64"}},
		{"jc_timezone_getOffset", "i32", []string{"i64", "i64"}},
		{"jc_sdf_init", "void", []string{"i64", "i64"}},
		{"jc_sdf_init_locale", "void", []string{"i64", "i64", "i64"}},
		{"jc_sdf_setTimeZone", "void", []string{"i64", "i64"}},
		{"jc_sdf_getTimeZone", "i64", []string{"i64"}},
		{"jc_sdf_applyPattern", "void", []string{"i64", "i64"}},
		{"jc_sdf_format_date", "i64", []string{"i64", "i64"}},
		{"jc_sdf_format_obj", "i64", []string{"i64", "i64"}},
		{"jc_sdf_parse", "i64", []string{"i64", "i64"}},
		{"jc_df_init", "void", []string{"i64", "i64"}},
		{"jc_df_init_default", "void", []string{"i64"}},
		{"jc_df_init_percent", "void", []string{"i64"}},
		{"jc_df_format_double", "i64", []string{"i64", "i64"}},
		{"jc_df_format_long", "i64", []string{"i64", "i64"}},
		{"jc_df_format_obj", "i64", []string{"i64", "i64"}},
		{"jc_df_parse", "i64", []string{"i64", "i64"}},
		{"jc_numberformat_default", "i64", nil},
		{"jc_numberformat_percent", "i64", nil},
		{"jc_format_date_conv", "i64", []string{"i64", "i32"}},

		{"jc_pq_init", "void", []string{"i64"}},
		{"jc_pq_init_cmp", "void", []string{"i64", "i64"}},
		{"jc_pq_add", "i32", []string{"i64", "i64"}},
		{"jc_pq_peek", "i64", []string{"i64"}},
		{"jc_pq_poll", "i64", []string{"i64"}},
		{"jc_pq_remove_obj", "i32", []string{"i64", "i64"}},
		{"jc_pq_contains", "i32", []string{"i64", "i64"}},
		{"jc_pq_size", "i32", []string{"i64"}},
		{"jc_pq_isEmpty", "i32", []string{"i64"}},
		{"jc_pq_clear", "void", []string{"i64"}},
		{"jc_pq_iterator", "i64", []string{"i64"}},
		{"jc_pq_to_array", "i64", []string{"i64", "i64"}},
		{"jc_pq_to_string", "i64", []string{"i64"}},
		{"jc_coll_peek", "i64", []string{"i64"}},
		{"jc_coll_poll", "i64", []string{"i64"}},
		{"jc_coll_element", "i64", []string{"i64"}},
		{"jc_coll_remove_head", "i64", []string{"i64"}},
		{"jc_coll_size", "i32", []string{"i64"}},
		{"jc_coll_isEmpty", "i32", []string{"i64"}},
		{"jc_coll_add", "i32", []string{"i64", "i64"}},
		{"jc_coll_contains", "i32", []string{"i64", "i64"}},
		{"jc_coll_remove_obj", "i32", []string{"i64", "i64"}},
		{"jc_coll_clear", "void", []string{"i64"}},
		{"jc_coll_iterator", "i64", []string{"i64"}},
		{"jc_coll_to_array", "i64", []string{"i64", "i64"}},
		{"jc_coll_to_string", "i64", []string{"i64"}},
		{"jc_comparator_natural", "i64", nil},
		{"jc_natural_compare", "i32", []string{"i64", "i64"}},
		{"jc_comparator_compare", "i32", []string{"i64", "i64", "i64"}},
		{"jc_comparator_comparing", "i64", []string{"i64"}},
		{"jc_comparator_comparing_cmp", "i64", []string{"i64", "i64"}},
		{"jc_comparator_comparing_int", "i64", []string{"i64"}},
		{"jc_comparator_then_comparing", "i64", []string{"i64", "i64"}},
		{"jc_comparator_then_comparing_cmp", "i64", []string{"i64", "i64", "i64"}},
		{"jc_comparator_then_comparing_comparator", "i64", []string{"i64", "i64"}},
		{"jc_comparator_then_comparing_int", "i64", []string{"i64", "i64"}},
		{"jc_comparator_reversed_cmp", "i64", []string{"i64"}},
		{"jc_comparator_nulls_first", "i64", []string{"i64"}},
		{"jc_comparator_nulls_last", "i64", []string{"i64"}},

		{"jc_comparator_reverse", "i64", nil},
		{"jc_stream_source", "i64", []string{"i64"}},
		{"jc_stream_source_parallel", "i64", []string{"i64"}},
		{"jc_stream_parallel", "i64", []string{"i64"}},
		{"jc_stream_sequential", "i64", []string{"i64"}},
		{"jc_stream_isParallel", "i32", []string{"i64"}},

		{"jc_stream_of_array", "i64", []string{"i64"}},
		{"jc_stream_map", "i64", []string{"i64", "i64"}},
		{"jc_stream_reduce", "i64", []string{"i64", "i64", "i64"}},
		{"jc_stream_reduce_opt", "i64", []string{"i64", "i64"}},
		{"jc_stream_filter", "i64", []string{"i64", "i64"}},
		{"jc_stream_forEach", "void", []string{"i64", "i64"}},
		{"jc_stream_count", "i32", []string{"i64"}},
		{"jc_stream_sorted", "i64", []string{"i64"}},
		{"jc_stream_sorted_cmp", "i64", []string{"i64", "i64"}},
		{"jc_stream_distinct", "i64", []string{"i64"}},
		{"jc_stream_limit", "i64", []string{"i64", "i32"}},
		{"jc_stream_skip", "i64", []string{"i64", "i32"}},
		{"jc_stream_collect", "i64", []string{"i64", "i64"}},
		{"jc_stream_anyMatch", "i32", []string{"i64", "i64"}},
		{"jc_stream_allMatch", "i32", []string{"i64", "i64"}},
		{"jc_stream_noneMatch", "i32", []string{"i64", "i64"}},
		{"jc_stream_findFirst", "i64", []string{"i64"}},
		{"jc_stream_toArray", "i64", []string{"i64"}},
		{"jc_stream_toArray_fill", "i64", []string{"i64", "i64"}},
		{"jc_stream_mapToInt", "i64", []string{"i64", "i64"}},
		{"jc_intstream_range", "i64", []string{"i32", "i32", "i32"}},
		{"jc_intstream_of_array", "i64", []string{"i64"}},
		{"jc_intstream_map", "i64", []string{"i64", "i64"}},
		{"jc_intstream_sum", "i32", []string{"i64"}},
		{"jc_optint_isPresent", "i32", []string{"i64"}},
		{"jc_optint_get", "i32", []string{"i64"}},
		{"jc_optint_orElse", "i32", []string{"i64", "i32"}},
		{"jc_intstream_maxopt", "i64", []string{"i64"}},
		{"jc_intstream_minopt", "i64", []string{"i64"}},

		{"jc_intstream_max", "i32", []string{"i64"}},
		{"jc_intstream_min", "i32", []string{"i64"}},
		{"jc_intstream_boxed", "i64", []string{"i64"}},
		{"jc_intstream_toArray", "i64", []string{"i64"}},
		{"jc_collector_toList", "i64", nil},
		{"jc_collector_toSet", "i64", nil},
		{"jc_collector_joining", "i64", nil},
		{"jc_collector_joining_sep", "i64", []string{"i64"}},
		{"jc_collector_joining3", "i64", []string{"i64", "i64", "i64"}},
		{"jc_collector_counting", "i64", nil},

		{"jc_sb_insert_str", "void", []string{"i64", "i32", "i64"}},
		{"jc_list_remove_first", "i64", []string{"i64"}},
		{"jc_list_remove_last", "i64", []string{"i64"}},
		{"jc_list_peek_first", "i64", []string{"i64"}},
		{"jc_list_peek_last", "i64", []string{"i64"}},
		{"jc_list_get_first", "i64", []string{"i64"}},
		{"jc_list_get_last", "i64", []string{"i64"}},
		{"jc_list_push", "void", []string{"i64", "i64"}},
		{"jc_list_poll", "i64", []string{"i64"}},
		{"jc_list_pop", "i64", []string{"i64"}},
		{"jc_list_poll_last", "i64", []string{"i64"}},

		{"jc_sb_insert_char", "void", []string{"i64", "i32", "i32"}},
		{"jc_sb_delete_range", "void", []string{"i64", "i32", "i32"}},
		{"jc_sb_delete_char_at", "void", []string{"i64", "i32"}},
		{"jc_sb_set_char_at", "void", []string{"i64", "i32", "i32"}},
		{"jc_sb_char_at", "i32", []string{"i64", "i32"}},
		{"jc_sb_index_of_str", "i32", []string{"i64", "i64"}},
		{"jc_sb_index_of_str_from", "i32", []string{"i64", "i64", "i32"}},
		{"jc_sb_last_index_of_str", "i32", []string{"i64", "i64"}},
		{"jc_sb_capacity", "i32", []string{"i64"}},
		{"jc_sb_ensure_capacity", "void", []string{"i64", "i32"}},
		{"jc_sb_insert_int", "void", []string{"i64", "i32", "i32"}},
		{"jc_sb_insert_long", "void", []string{"i64", "i32", "i64"}},
		{"jc_sb_code_point_at", "i32", []string{"i64", "i32"}},
		{"jc_sb_append_seq", "void", []string{"i64", "i64"}},
		{"jc_sb_append_chars_range", "void", []string{"i64", "i64", "i32", "i32"}},

		{"jc_sb_substring", "i64", []string{"i64", "i32", "i32"}},
		{"jc_sb_substring_from", "i64", []string{"i64", "i32"}},
		{"jc_sb_insert_obj", "void", []string{"i64", "i32", "i64"}},
		{"jc_sb_replace_range", "void", []string{"i64", "i32", "i32", "i64"}},
		{"jc_sb_set_length", "void", []string{"i64", "i32"}},
		{"jc_sb_append_chars", "void", []string{"i64", "i64"}},
		{"jc_arrays_as_list", "i64", []string{"i64"}},
		{"jc_arrays_copy_of", "i64", []string{"i64", "i32"}},
		{"jc_arrays_copy_of_range", "i64", []string{"i64", "i32", "i32"}},
		{"jc_arrays_to_string_obj", "i64", []string{"i64"}},
		{"jc_arrays_to_string_int", "i64", []string{"i64"}},
		{"jc_arrays_to_string_long", "i64", []string{"i64"}},
		{"jc_arrays_to_string_char", "i64", []string{"i64"}},
		{"jc_arrays_to_string_byte", "i64", []string{"i64"}},
		{"jc_arrays_to_string_short", "i64", []string{"i64"}},
		{"jc_arrays_to_string_boolean", "i64", []string{"i64"}},
		{"jc_arrays_to_string_double", "i64", []string{"i64"}},
		{"jc_arrays_to_string_float", "i64", []string{"i64"}},
		{"jc_collections_min", "i64", []string{"i64"}},
		{"jc_collections_max", "i64", []string{"i64"}},
		{"jc_collections_min_cmp", "i64", []string{"i64", "i64"}},
		{"jc_collections_max_cmp", "i64", []string{"i64", "i64"}},
		{"jc_math_floorMod_i", "i32", []string{"i32", "i32"}},
		{"jc_math_floorMod_l", "i64", []string{"i64", "i64"}},
		{"jc_math_floorDiv_i", "i32", []string{"i32", "i32"}},
		{"jc_math_addExact_i", "i32", []string{"i32", "i32"}},
		{"jc_math_multiplyExact_i", "i32", []string{"i32", "i32"}},
		{"jc_math_toIntExact", "i32", []string{"i64"}},
		{"jc_math_sum_i", "i32", []string{"i32", "i32"}},
		{"jc_math_sum_l", "i64", []string{"i64", "i64"}},

		{"jc_require_nonnull", "i64", []string{"i64"}},
		{"jc_obj_isnull", "i32", []string{"i64"}},
		{"jc_obj_nonnull", "i32", []string{"i64"}},
		{"jc_str_init_bytes", "void", []string{"i64", "i64"}},
		{"jc_str_init_bytes_charset", "void", []string{"i64", "i64", "i64"}},
		{"jc_str_getbytes_utf8", "i64", []string{"i64"}},
		{"jc_str_getbytes_charset", "i64", []string{"i64", "i64"}},
		{"jc_format", "i64", []string{"i64", "i64"}},
		{"jc_format_locale", "i64", []string{"i64", "i64", "i64"}},
		{"jc_system_getProperty", "i64", []string{"i64"}},
		{"jc_system_getPropertyOr", "i64", []string{"i64", "i64"}},
		{"jc_system_setProperty", "i64", []string{"i64", "i64"}},
		{"jc_system_clearProperty", "i64", []string{"i64"}},
		{"jc_system_getProperties", "i64", nil},
		{"jc_system_getenv", "i64", []string{"i64"}},
		{"jc_map_init_identity", "void", []string{"i64", "i32"}},
		{"jc_map_init_identity_f", "void", []string{"i64", "i32", "i64"}},
		{"jc_map_init_access_f", "void", []string{"i64", "i32", "i64", "i32"}},
		{"jc_map_init_weak", "void", []string{"i64", "i32"}},
		{"jc_map_init_weak_f", "void", []string{"i64", "i32", "i64"}},
		{"jc_map_init_copy_flags", "void", []string{"i64", "i64", "i32"}},
		{"jc_map_init_cap_f", "void", []string{"i64", "i32", "i64"}},
		{"jc_map_clone", "i64", []string{"i64"}},
		{"jc_map_equals", "i32", []string{"i64", "i64"}},
		{"jc_map_hashCode", "i32", []string{"i64"}},
		{"jc_list_equals", "i32", []string{"i64", "i64"}},
		{"jc_list_hashCode", "i32", []string{"i64"}},
		{"jc_set_equals", "i32", []string{"i64", "i64"}},
		{"jc_set_hashCode", "i32", []string{"i64"}},
		{"jc_list_init_coll", "void", []string{"i64", "i64"}},
		{"jc_list_remove_last_obj", "i32", []string{"i64", "i64"}},
		{"jc_list_descending_iterator", "i64", []string{"i64"}},
		{"jc_coll_addAll", "i32", []string{"i64", "i64"}},
		{"jc_coll_removeAll", "i32", []string{"i64", "i64"}},
		{"jc_coll_retainAll", "i32", []string{"i64", "i64"}},
		{"jc_coll_containsAll", "i32", []string{"i64", "i64"}},
		{"jc_collections_unmodifiable_collection", "i64", []string{"i64", "i32"}},
		{"jc_collections_synchronized_list", "i64", []string{"i64"}},
		{"jc_collections_synchronized_map", "i64", []string{"i64"}},
		{"jc_collections_synchronized_set", "i64", []string{"i64"}},
		{"jc_collections_synchronized_collection", "i64", []string{"i64", "i32"}},
		{"jc_collections_unmodifiable_sorted_set", "i64", []string{"i64"}},
		{"jc_collections_unmodifiable_navigable_set", "i64", []string{"i64"}},
		{"jc_collections_unmodifiable_sorted_map", "i64", []string{"i64"}},
		{"jc_collections_unmodifiable_navigable_map", "i64", []string{"i64"}},
		{"jc_collections_synchronized_sorted_set", "i64", []string{"i64"}},
		{"jc_collections_synchronized_navigable_set", "i64", []string{"i64"}},
		{"jc_collections_synchronized_sorted_map", "i64", []string{"i64"}},
		{"jc_collections_synchronized_navigable_map", "i64", []string{"i64"}},
		{"jc_enummap_init_class", "void", []string{"i64", "i64"}},
		{"jc_enummap_init_copy", "void", []string{"i64", "i64"}},
		{"jc_enummap_init_map", "void", []string{"i64", "i64"}},
		{"jc_enumset_allOf", "i64", []string{"i64"}},
		{"jc_enumset_noneOf", "i64", []string{"i64"}},
		{"jc_enumset_of_1", "i64", []string{"i64"}},
		{"jc_enumset_of_2", "i64", []string{"i64", "i64"}},
		{"jc_enumset_of_3", "i64", []string{"i64", "i64", "i64"}},
		{"jc_enumset_of_4", "i64", []string{"i64", "i64", "i64", "i64"}},
		{"jc_enumset_of_5", "i64", []string{"i64", "i64", "i64", "i64", "i64"}},
		{"jc_enumset_of_varargs", "i64", []string{"i64", "i64"}},
		{"jc_enumset_copyOf_set", "i64", []string{"i64"}},
		{"jc_enumset_copyOf_coll", "i64", []string{"i64"}},
		{"jc_enumset_complementOf", "i64", []string{"i64"}},
		{"jc_enumset_range", "i64", []string{"i64", "i64"}},
		{"jc_enumset_clone", "i64", []string{"i64"}},
		{"jc_bitset_init", "void", []string{"i64", "i32"}},
		{"jc_bitset_set", "void", []string{"i64", "i32"}},
		{"jc_bitset_set_value", "void", []string{"i64", "i32", "i32"}},
		{"jc_bitset_set_range", "void", []string{"i64", "i32", "i32"}},
		{"jc_bitset_set_range_value", "void", []string{"i64", "i32", "i32", "i32"}},
		{"jc_bitset_clear", "void", []string{"i64"}},
		{"jc_bitset_clear_bit", "void", []string{"i64", "i32"}},
		{"jc_bitset_clear_range", "void", []string{"i64", "i32", "i32"}},
		{"jc_bitset_flip", "void", []string{"i64", "i32"}},
		{"jc_bitset_flip_range", "void", []string{"i64", "i32", "i32"}},
		{"jc_bitset_get", "i32", []string{"i64", "i32"}},
		{"jc_bitset_get_range", "i64", []string{"i64", "i32", "i32"}},
		{"jc_bitset_cardinality", "i32", []string{"i64"}},
		{"jc_bitset_size", "i32", []string{"i64"}},
		{"jc_bitset_length", "i32", []string{"i64"}},
		{"jc_bitset_isEmpty", "i32", []string{"i64"}},
		{"jc_bitset_nextSetBit", "i32", []string{"i64", "i32"}},
		{"jc_bitset_nextClearBit", "i32", []string{"i64", "i32"}},
		{"jc_bitset_previousSetBit", "i32", []string{"i64", "i32"}},
		{"jc_bitset_previousClearBit", "i32", []string{"i64", "i32"}},
		{"jc_bitset_intersects", "i32", []string{"i64", "i64"}},
		{"jc_bitset_and", "void", []string{"i64", "i64"}},
		{"jc_bitset_or", "void", []string{"i64", "i64"}},
		{"jc_bitset_xor", "void", []string{"i64", "i64"}},
		{"jc_bitset_andNot", "void", []string{"i64", "i64"}},
		{"jc_bitset_equals", "i32", []string{"i64", "i64"}},
		{"jc_bitset_hashCode", "i32", []string{"i64"}},
		{"jc_bitset_toString", "i64", []string{"i64"}},
		{"jc_bitset_toLongArray", "i64", []string{"i64"}},
		{"jc_bitset_toByteArray", "i64", []string{"i64"}},
		{"jc_bitset_valueOf_long", "i64", []string{"i64"}},
		{"jc_bitset_valueOf_byte", "i64", []string{"i64"}},
		{"jc_bitset_clone", "i64", []string{"i64"}},
		{"jc_bitset_stream", "i64", []string{"i64"}},

		// W3 java.io breadth
		{"jc_reader_wrap_size", "void", []string{"i64", "i64", "i32"}},
		{"jc_reader_open_fd", "void", []string{"i64", "i64"}},
		{"jc_reader_wrap_stream_charset", "void", []string{"i64", "i64", "i64"}},
		{"jc_reader_ready", "i32", []string{"i64"}},
		{"jc_reader_markSupported", "i32", []string{"i64"}},
		{"jc_reader_transferTo", "i64", []string{"i64", "i64"}},
		{"jc_reader_encoding", "i64", []string{"i64"}},
		{"jc_reader_lines", "i64", []string{"i64"}},
		{"jc_reader_null", "i64", nil},
		{"jc_filter_reader_init", "void", []string{"i64", "i64"}},
		{"jc_pushback_reader_init", "void", []string{"i64", "i64", "i32"}},
		{"jc_pushback_reader_unread1", "void", []string{"i64", "i32"}},
		{"jc_pushback_reader_unread_chars", "void", []string{"i64", "i64", "i32", "i32"}},
		{"jc_line_reader_setLineNumber", "void", []string{"i64", "i32"}},
		{"jc_line_reader_getLineNumber", "i32", []string{"i64"}},
		{"jc_piped_reader_init", "void", []string{"i64", "i32"}},
		{"jc_piped_reader_init_writer", "void", []string{"i64", "i64", "i32"}},
		{"jc_piped_reader_connect", "void", []string{"i64", "i64"}},
		{"jc_piped_reader_ready", "i32", []string{"i64"}},
		{"jc_piped_writer_init", "void", []string{"i64"}},
		{"jc_piped_writer_init_reader", "void", []string{"i64", "i64"}},
		{"jc_piped_writer_connect", "void", []string{"i64", "i64"}},
		{"jc_writer_stream_init_flush", "void", []string{"i64", "i64", "i32"}},
		{"jc_writer_fd_init", "void", []string{"i64", "i64", "i32"}},
		{"jc_writer_wrap_size", "void", []string{"i64", "i64", "i32"}},
		{"jc_writer_wrap_flush", "void", []string{"i64", "i64", "i32"}},
		{"jc_writer_write_bytes", "void", []string{"i64", "ptr", "i32"}},
		{"jc_writer_newLine", "void", []string{"i64"}},
		{"jc_writer_append_seq", "void", []string{"i64", "i64"}},
		{"jc_writer_append_seq_range", "void", []string{"i64", "i64", "i32", "i32"}},
		{"jc_writer_append_char", "void", []string{"i64", "i32"}},
		{"jc_writer_flush_auto", "void", []string{"i64"}},
		{"jc_stringwriter_getBuffer", "i64", []string{"i64"}},
		{"jc_is_init_fd", "void", []string{"i64", "i64"}},
		{"jc_is_getFD", "i64", []string{"i64"}},
		{"jc_is_mark", "void", []string{"i64", "i32"}},
		{"jc_is_reset", "void", []string{"i64"}},
		{"jc_is_markSupported", "i32", []string{"i64"}},
		{"jc_is_read_all_bytes", "i64", []string{"i64"}},
		{"jc_is_read_nbytes", "i64", []string{"i64", "i32"}},
		{"jc_is_read_nbytes_arr", "i32", []string{"i64", "i64", "i32", "i32"}},
		{"jc_is_transferTo", "i64", []string{"i64", "i64"}},
		{"jc_is_skipNBytes", "void", []string{"i64", "i64"}},
		{"jc_os_init_fd", "void", []string{"i64", "i64"}},
		{"jc_os_getFD", "i64", []string{"i64"}},
		{"jc_out_write_bytes_any", "void", []string{"i64", "ptr", "i32"}},
		{"jc_filter_in_init", "void", []string{"i64", "i64"}},
		{"jc_filter_out_init", "void", []string{"i64", "i64"}},
		{"jc_pushback_in_init", "void", []string{"i64", "i64", "i32"}},
		{"jc_pushback_in_unread1", "void", []string{"i64", "i32"}},
		{"jc_pushback_in_unread_arr", "void", []string{"i64", "i64", "i32", "i32"}},
		{"jc_sequence_in_init2", "void", []string{"i64", "i64", "i64"}},
		{"jc_sequence_in_init_enum", "void", []string{"i64", "i64"}},
		{"jc_piped_in_init", "void", []string{"i64", "i32"}},
		{"jc_piped_in_init_out", "void", []string{"i64", "i64", "i32"}},
		{"jc_piped_in_connect", "void", []string{"i64", "i64"}},
		{"jc_piped_out_init", "void", []string{"i64"}},
		{"jc_piped_out_init_in", "void", []string{"i64", "i64"}},
		{"jc_piped_out_connect", "void", []string{"i64", "i64"}},
		{"jc_fd_init", "void", []string{"i64"}},
		{"jc_fd_valid", "i32", []string{"i64"}},
		{"jc_fd_sync", "void", []string{"i64"}},
		{"jc_fd_in", "i64", nil},
		{"jc_fd_out", "i64", nil},
		{"jc_fd_err", "i64", nil},
		{"jc_ps_print_chars", "void", []string{"i64", "i64"}},
		{"jc_ps_println_chars", "void", []string{"i64", "i64"}},
		{"jc_ps_printf_locale", "void", []string{"i64", "i64", "i64", "i64"}},
		{"jc_ps_append_range", "void", []string{"i64", "i64", "i32", "i32"}},
		{"jc_ps_checkError", "void", []string{"i64"}},
		{"jc_ps_checkError_r", "i32", []string{"i64"}},
		{"jc_ps_writeBytes", "void", []string{"i64", "i64"}},
		{"jc_ps_init_stream_flush", "void", []string{"i64", "i64", "i32"}},
		{"jc_ps_charset", "i64", []string{"i64"}},
		{"jc_pw_print_chars", "void", []string{"i64", "i64"}},
		{"jc_pw_println_chars", "void", []string{"i64", "i64"}},
		{"jc_pw_printf_locale", "void", []string{"i64", "i64", "i64", "i64"}},
		{"jc_pw_append_seq", "void", []string{"i64", "i64"}},
		{"jc_pw_append_range", "void", []string{"i64", "i64", "i32", "i32"}},
		{"jc_pw_checkError_r", "i32", []string{"i64"}},
		{"jc_ps_init_stream_flush_cs", "void", []string{"i64", "i64", "i32", "i64"}},
		{"jc_ps_init_file_cs", "void", []string{"i64", "i64", "i64"}},
		{"jc_ps_init_file_obj_cs", "void", []string{"i64", "i64", "i64"}},
		{"jc_writer_stream_init_charset", "void", []string{"i64", "i64", "i64"}},
		{"jc_writer_stream_init_flush_cs", "void", []string{"i64", "i64", "i32", "i64"}},
		{"jc_writer_file_init_cs0", "void", []string{"i64", "i64", "i64"}},
		{"jc_writer_file_init_cs", "void", []string{"i64", "i64", "i64", "i32"}},
		{"jc_writer_file_init_obj_cs0", "void", []string{"i64", "i64", "i64"}},
		{"jc_writer_file_init_obj_cs", "void", []string{"i64", "i64", "i64", "i32"}},
		{"jc_reader_open_file_cs", "void", []string{"i64", "i64", "i64"}},
		{"jc_reader_open_file_obj_cs", "void", []string{"i64", "i64", "i64"}},
		{"jc_system_console", "i64", nil},
		{"jc_st_init_reader", "void", []string{"i64", "i64"}},
		{"jc_st_init_stream", "void", []string{"i64", "i64"}},
		{"jc_st_resetSyntax", "void", []string{"i64"}},
		{"jc_st_wordChars", "void", []string{"i64", "i32", "i32"}},
		{"jc_st_whitespaceChars", "void", []string{"i64", "i32", "i32"}},
		{"jc_st_ordinaryChars", "void", []string{"i64", "i32", "i32"}},
		{"jc_st_ordinaryChar", "void", []string{"i64", "i32"}},
		{"jc_st_commentChar", "void", []string{"i64", "i32"}},
		{"jc_st_quoteChar", "void", []string{"i64", "i32"}},
		{"jc_st_parseNumbers", "void", []string{"i64"}},
		{"jc_st_eolIsSignificant", "void", []string{"i64", "i32"}},
		{"jc_st_slashStarComments", "void", []string{"i64", "i32"}},
		{"jc_st_slashSlashComments", "void", []string{"i64", "i32"}},
		{"jc_st_lowerCaseMode", "void", []string{"i64", "i32"}},
		{"jc_st_nextToken", "i32", []string{"i64"}},
		{"jc_st_pushBack", "void", []string{"i64"}},
		{"jc_st_lineno", "i32", []string{"i64"}},
		{"jc_st_toString", "i64", []string{"i64"}},
		{"jc_console_writer", "i64", []string{"i64"}},
		{"jc_console_reader", "i64", []string{"i64"}},
		{"jc_console_format", "i64", []string{"i64", "i64", "i64"}},
		{"jc_console_printf", "i64", []string{"i64", "i64", "i64"}},
		{"jc_console_readLine_prompt", "i64", []string{"i64", "i64", "i64"}},
		{"jc_console_readLine", "i64", []string{"i64"}},
		{"jc_console_readPassword_prompt", "i64", []string{"i64", "i64", "i64"}},
		{"jc_console_readPassword", "i64", []string{"i64"}},
		{"jc_console_flush", "void", []string{"i64"}},
		{"jc_console_charset", "i64", []string{"i64"}},
		{"jc_baos_write_raw", "void", []string{"i64", "ptr", "i32"}},
		{"jc_zipout_write_raw", "void", []string{"i64", "ptr", "i32"}},
		{"jc_zipout_flush", "void", []string{"i64"}},
	}
	// W2 concurrency utility surface.
	list = append(list,
		fn{"jc_phaser_init", "void", []string{"i64", "i32"}},
		fn{"jc_phaser_init_parent", "void", []string{"i64", "i64", "i32"}},
		fn{"jc_phaser_register", "i32", []string{"i64"}},
		fn{"jc_phaser_bulkRegister", "i32", []string{"i64", "i32"}},
		fn{"jc_phaser_arrive", "i32", []string{"i64"}},
		fn{"jc_phaser_arriveAndDeregister", "i32", []string{"i64"}},
		fn{"jc_phaser_arriveAndAwaitAdvance", "i32", []string{"i64"}},
		fn{"jc_phaser_awaitAdvance", "i32", []string{"i64", "i32"}},
		fn{"jc_phaser_awaitAdvanceInterruptibly", "i32", []string{"i64", "i32"}},
		fn{"jc_phaser_awaitAdvanceInterruptibly_timeout", "i32", []string{"i64", "i32", "i64", "i64"}},
		fn{"jc_phaser_getPhase", "i32", []string{"i64"}},
		fn{"jc_phaser_getRegisteredParties", "i32", []string{"i64"}},
		fn{"jc_phaser_getArrivedParties", "i32", []string{"i64"}},
		fn{"jc_phaser_getUnarrivedParties", "i32", []string{"i64"}},
		fn{"jc_phaser_forceTermination", "void", []string{"i64"}},
		fn{"jc_phaser_isTerminated", "i32", []string{"i64"}},
		fn{"jc_phaser_getParent", "i64", []string{"i64"}},
		fn{"jc_phaser_toString", "i64", []string{"i64"}},
		fn{"jc_exchanger_init", "void", []string{"i64"}},
		fn{"jc_exchanger_exchange", "i64", []string{"i64", "i64"}},
		fn{"jc_exchanger_exchange_timeout", "i64", []string{"i64", "i64", "i64", "i64"}},
		fn{"jc_ltq_init", "void", []string{"i64"}},
		fn{"jc_ltq_init_coll", "void", []string{"i64", "i64"}},
		fn{"jc_ltq_add", "i32", []string{"i64", "i64"}},
		fn{"jc_ltq_offer", "i32", []string{"i64", "i64"}},
		fn{"jc_ltq_offer_timeout", "i32", []string{"i64", "i64", "i64", "i64"}},
		fn{"jc_ltq_put", "void", []string{"i64", "i64"}},
		fn{"jc_ltq_transfer", "void", []string{"i64", "i64"}},
		fn{"jc_ltq_tryTransfer", "i32", []string{"i64", "i64"}},
		fn{"jc_ltq_tryTransfer_timeout", "i32", []string{"i64", "i64", "i64", "i64"}},
		fn{"jc_ltq_take", "i64", []string{"i64"}},
		fn{"jc_ltq_poll", "i64", []string{"i64"}},
		fn{"jc_ltq_poll_timeout", "i64", []string{"i64", "i64", "i64"}},
		fn{"jc_ltq_peek", "i64", []string{"i64"}},
		fn{"jc_ltq_size", "i32", []string{"i64"}},
		fn{"jc_ltq_isEmpty", "i32", []string{"i64"}},
		fn{"jc_ltq_contains", "i32", []string{"i64", "i64"}},
		fn{"jc_ltq_remove", "i32", []string{"i64", "i64"}},
		fn{"jc_ltq_clear", "void", []string{"i64"}},
		fn{"jc_ltq_remaining", "i32", []string{"i64"}},
		fn{"jc_ltq_iterator", "i64", []string{"i64"}},
		fn{"jc_ltq_to_string", "i64", []string{"i64"}},
		fn{"jc_ltq_drainTo", "i64", []string{"i64", "i64", "i32"}},
		fn{"jc_delay_init", "void", []string{"i64"}},
		fn{"jc_delay_init_coll", "void", []string{"i64", "i64"}},
		fn{"jc_delay_add", "i32", []string{"i64", "i64"}},
		fn{"jc_delay_offer", "i32", []string{"i64", "i64"}},
		fn{"jc_delay_offer_timeout", "i32", []string{"i64", "i64", "i64", "i64"}},
		fn{"jc_delay_put", "void", []string{"i64", "i64"}},
		fn{"jc_delay_take", "i64", []string{"i64"}},
		fn{"jc_delay_poll", "i64", []string{"i64"}},
		fn{"jc_delay_poll_timeout", "i64", []string{"i64", "i64", "i64"}},
		fn{"jc_delay_peek", "i64", []string{"i64"}},
		fn{"jc_delay_size", "i32", []string{"i64"}},
		fn{"jc_delay_isEmpty", "i32", []string{"i64"}},
		fn{"jc_delay_contains", "i32", []string{"i64", "i64"}},
		fn{"jc_delay_remove", "i32", []string{"i64", "i64"}},
		fn{"jc_delay_clear", "void", []string{"i64"}},
		fn{"jc_delay_remaining", "i32", []string{"i64"}},
		fn{"jc_delay_iterator", "i64", []string{"i64"}},
		fn{"jc_delay_to_string", "i64", []string{"i64"}},
		fn{"jc_delay_drainTo", "i64", []string{"i64", "i64", "i32"}},
		fn{"jc_sched_new_fixed", "i64", []string{"i32"}},
		fn{"jc_sched_new_single", "i64", nil},
		fn{"jc_sched_schedule_runnable", "i64", []string{"i64", "i64", "i64", "i64"}},
		fn{"jc_sched_schedule_callable", "i64", []string{"i64", "i64", "i64", "i64"}},
		fn{"jc_sched_schedule_at_fixed_rate", "i64", []string{"i64", "i64", "i64", "i64", "i64"}},
		fn{"jc_sched_schedule_with_fixed_delay", "i64", []string{"i64", "i64", "i64", "i64", "i64"}},
		fn{"jc_ecs_init", "void", []string{"i64", "i64"}},
		fn{"jc_ecs_init_queue", "void", []string{"i64", "i64", "i64"}},
		fn{"jc_ecs_submit_callable", "i64", []string{"i64", "i64"}},
		fn{"jc_ecs_submit_runnable_result", "i64", []string{"i64", "i64", "i64"}},
		fn{"jc_ecs_take", "i64", []string{"i64"}},
		fn{"jc_ecs_poll", "i64", []string{"i64"}},
		fn{"jc_ecs_poll_timeout", "i64", []string{"i64", "i64", "i64"}},
		fn{"jc_skipmap_init", "void", []string{"i64"}},
		fn{"jc_skipmap_init_cmp", "void", []string{"i64", "i64"}},
		fn{"jc_skipmap_put", "i64", []string{"i64", "i64", "i64"}},
		fn{"jc_skipmap_get", "i64", []string{"i64", "i64"}},
		fn{"jc_skipmap_get_or", "i64", []string{"i64", "i64", "i64"}},
		fn{"jc_skipmap_putIfAbsent", "i64", []string{"i64", "i64", "i64"}},
		fn{"jc_skipmap_remove", "i64", []string{"i64", "i64"}},
		fn{"jc_skipmap_remove_kv", "i32", []string{"i64", "i64", "i64"}},
		fn{"jc_skipmap_contains", "i32", []string{"i64", "i64"}},
		fn{"jc_skipmap_contains_value", "i32", []string{"i64", "i64"}},
		fn{"jc_skipmap_replace", "i64", []string{"i64", "i64", "i64"}},
		fn{"jc_skipmap_replace_kvv", "i32", []string{"i64", "i64", "i64", "i64"}},
		fn{"jc_skipmap_size", "i32", []string{"i64"}},
		fn{"jc_skipmap_isEmpty", "i32", []string{"i64"}},
		fn{"jc_skipmap_clear", "void", []string{"i64"}},
		fn{"jc_skipmap_comparator", "i64", []string{"i64"}},
		fn{"jc_skipmap_firstKey", "i64", []string{"i64"}},
		fn{"jc_skipmap_lastKey", "i64", []string{"i64"}},
		fn{"jc_skipmap_ceilingKey", "i64", []string{"i64", "i64"}},
		fn{"jc_skipmap_floorKey", "i64", []string{"i64", "i64"}},
		fn{"jc_skipmap_higherKey", "i64", []string{"i64", "i64"}},
		fn{"jc_skipmap_lowerKey", "i64", []string{"i64", "i64"}},
		fn{"jc_skipmap_firstEntry", "i64", []string{"i64"}},
		fn{"jc_skipmap_lastEntry", "i64", []string{"i64"}},
		fn{"jc_skipmap_ceilingEntry", "i64", []string{"i64", "i64"}},
		fn{"jc_skipmap_floorEntry", "i64", []string{"i64", "i64"}},
		fn{"jc_skipmap_higherEntry", "i64", []string{"i64", "i64"}},
		fn{"jc_skipmap_lowerEntry", "i64", []string{"i64", "i64"}},
		fn{"jc_skipmap_pollFirstEntry", "i64", []string{"i64"}},
		fn{"jc_skipmap_pollLastEntry", "i64", []string{"i64"}},
		fn{"jc_skipmap_keySet", "i64", []string{"i64"}},
		fn{"jc_skipmap_entrySet", "i64", []string{"i64"}},
		fn{"jc_skipmap_values", "i64", []string{"i64"}},
		fn{"jc_skipmap_to_string", "i64", []string{"i64"}},
		fn{"jc_skipmap_putAll", "void", []string{"i64", "i64"}},
		fn{"jc_skipmap_forEach", "void", []string{"i64", "i64"}},
		fn{"jc_skipmap_replaceAll", "void", []string{"i64", "i64"}},
		fn{"jc_skipmap_computeIfAbsent", "i64", []string{"i64", "i64", "i64"}},
		fn{"jc_skipmap_computeIfPresent", "i64", []string{"i64", "i64", "i64"}},
		fn{"jc_skipmap_compute", "i64", []string{"i64", "i64", "i64"}},
		fn{"jc_skipmap_merge", "i64", []string{"i64", "i64", "i64", "i64"}},
		fn{"jc_skipmap_descendingMap", "i64", []string{"i64"}},
		fn{"jc_skipmap_descendingKeySet", "i64", []string{"i64"}},
		fn{"jc_skipmap_headMap", "i64", []string{"i64", "i64", "i32"}},
		fn{"jc_skipmap_tailMap", "i64", []string{"i64", "i64", "i32"}},
		fn{"jc_skipmap_subMap", "i64", []string{"i64", "i64", "i32", "i64", "i32"}},
		fn{"jc_skipset_init", "void", []string{"i64"}},
		fn{"jc_skipset_init_cmp", "void", []string{"i64", "i64"}},
		fn{"jc_skipset_init_coll", "void", []string{"i64", "i64"}},
		fn{"jc_skipset_add", "i32", []string{"i64", "i64"}},
		fn{"jc_skipset_remove", "i32", []string{"i64", "i64"}},
		fn{"jc_skipset_contains", "i32", []string{"i64", "i64"}},
		fn{"jc_skipset_size", "i32", []string{"i64"}},
		fn{"jc_skipset_isEmpty", "i32", []string{"i64"}},
		fn{"jc_skipset_clear", "void", []string{"i64"}},
		fn{"jc_skipset_comparator", "i64", []string{"i64"}},
		fn{"jc_skipset_first", "i64", []string{"i64"}},
		fn{"jc_skipset_last", "i64", []string{"i64"}},
		fn{"jc_skipset_ceiling", "i64", []string{"i64", "i64"}},
		fn{"jc_skipset_floor", "i64", []string{"i64", "i64"}},
		fn{"jc_skipset_higher", "i64", []string{"i64", "i64"}},
		fn{"jc_skipset_lower", "i64", []string{"i64", "i64"}},
		fn{"jc_skipset_pollFirst", "i64", []string{"i64"}},
		fn{"jc_skipset_pollLast", "i64", []string{"i64"}},
		fn{"jc_skipset_iterator", "i64", []string{"i64"}},
		fn{"jc_skipset_descendingIterator", "i64", []string{"i64"}},
		fn{"jc_skipset_to_array", "i64", []string{"i64", "i64"}},
		fn{"jc_skipset_to_string", "i64", []string{"i64"}},
		fn{"jc_cow_list_init", "void", []string{"i64"}},
		fn{"jc_cow_list_init_coll", "void", []string{"i64", "i64"}},
		fn{"jc_cow_list_init_array", "void", []string{"i64", "i64"}},
		fn{"jc_cow_list_add", "i32", []string{"i64", "i64"}},
		fn{"jc_cow_list_add_if_absent", "i32", []string{"i64", "i64"}},
		fn{"jc_cow_list_add_at", "void", []string{"i64", "i32", "i64"}},
		fn{"jc_cow_list_set", "i64", []string{"i64", "i32", "i64"}},
		fn{"jc_cow_list_get", "i64", []string{"i64", "i32"}},
		fn{"jc_cow_list_remove_at", "i64", []string{"i64", "i32"}},
		fn{"jc_cow_list_remove_obj", "i32", []string{"i64", "i64"}},
		fn{"jc_cow_list_addAll", "i32", []string{"i64", "i64"}},
		fn{"jc_cow_list_addAll_at", "i32", []string{"i64", "i32", "i64"}},
		fn{"jc_cow_list_addAllAbsent", "i32", []string{"i64", "i64"}},
		fn{"jc_cow_list_removeAll", "i32", []string{"i64", "i64"}},
		fn{"jc_cow_list_retainAll", "i32", []string{"i64", "i64"}},
		fn{"jc_cow_list_containsAll", "i32", []string{"i64", "i64"}},
		fn{"jc_cow_list_size", "i32", []string{"i64"}},
		fn{"jc_cow_list_isEmpty", "i32", []string{"i64"}},
		fn{"jc_cow_list_contains", "i32", []string{"i64", "i64"}},
		fn{"jc_cow_list_indexOf", "i32", []string{"i64", "i64"}},
		fn{"jc_cow_list_lastIndexOf", "i32", []string{"i64", "i64"}},
		fn{"jc_cow_list_to_array", "i64", []string{"i64", "i64"}},
		fn{"jc_cow_list_clear", "void", []string{"i64"}},
		fn{"jc_cow_list_iterator", "i64", []string{"i64"}},
		fn{"jc_cow_list_to_string", "i64", []string{"i64"}},
		fn{"jc_cow_list_snapshot", "i64", []string{"i64"}},
		fn{"jc_cow_set_init", "void", []string{"i64"}},
		fn{"jc_cow_set_init_coll", "void", []string{"i64", "i64"}},
		fn{"jc_cow_set_add", "i32", []string{"i64", "i64"}},
		fn{"jc_cow_set_remove", "i32", []string{"i64", "i64"}},
		fn{"jc_cow_set_contains", "i32", []string{"i64", "i64"}},
		fn{"jc_cow_set_size", "i32", []string{"i64"}},
		fn{"jc_cow_set_isEmpty", "i32", []string{"i64"}},
		fn{"jc_cow_set_clear", "void", []string{"i64"}},
		fn{"jc_cow_set_iterator", "i64", []string{"i64"}},
		fn{"jc_cow_set_to_string", "i64", []string{"i64"}},
		fn{"jc_cow_set_addAll", "i32", []string{"i64", "i64"}},
		fn{"jc_cow_set_addAllAbsent", "i32", []string{"i64", "i64"}},
		fn{"jc_timeunit_convert", "i64", []string{"i64", "i64", "i64"}},
		fn{"jc_timeunit_toNanos", "i64", []string{"i64", "i64"}},
		fn{"jc_timeunit_toMicros", "i64", []string{"i64", "i64"}},
		fn{"jc_timeunit_toSeconds", "i64", []string{"i64", "i64"}},
		fn{"jc_timeunit_toMinutes", "i64", []string{"i64", "i64"}},
		fn{"jc_timeunit_toHours", "i64", []string{"i64", "i64"}},
		fn{"jc_timeunit_toDays", "i64", []string{"i64", "i64"}},
		fn{"jc_timeunit_sleep", "void", []string{"i64", "i64"}},
		fn{"jc_future_isCancelled", "i32", []string{"i64"}},
		fn{"jc_future_getDelay", "i64", []string{"i64", "i64"}},
		fn{"jc_exec_submit_runnable_result", "i64", []string{"i64", "i64", "i64"}},
		fn{"jc_exec_awaitTermination", "i32", []string{"i64", "i64", "i64"}},
		fn{"jc_exec_isTerminated", "i32", []string{"i64"}},
		fn{"jc_bq_offer_timeout", "i32", []string{"i64", "i64", "i64", "i64"}},
		fn{"jc_bq_poll_timeout", "i64", []string{"i64", "i64", "i64"}},
		fn{"jc_ltq_hasWaitingConsumer", "i32", []string{"i64"}},
		fn{"jc_ltq_waitingConsumerCount", "i32", []string{"i64"}},
		fn{"jc_sched_init", "void", []string{"i64", "i32"}},
		fn{"jc_sched_init_tf", "void", []string{"i64", "i32", "i64"}},
		fn{"jc_sched_new_fixed_tf", "i64", []string{"i32", "i64"}},
		fn{"jc_sched_new_single_tf", "i64", []string{"i64"}},
		fn{"jc_cow_set_removeAll", "i32", []string{"i64", "i64"}},
		fn{"jc_cow_set_retainAll", "i32", []string{"i64", "i64"}},
		fn{"jc_cow_set_containsAll", "i32", []string{"i64", "i64"}},
	)

	// Math runtime intrinsics (runtime/jc_big.c)
	list = append(list, []fn{
		{"jc_bigint_init", "void", []string{"i64", "i64"}},
		{"jc_bigint_init_radix", "void", []string{"i64", "i64", "i32"}},
		{"jc_bigint_init_bytes", "void", []string{"i64", "i64"}},
		{"jc_bigint_init_sign_bytes", "void", []string{"i64", "i32", "i64"}},
		{"jc_bigint_valueOf", "i64", []string{"i64"}},
		{"jc_bigint_bitLength", "i64", []string{"i64"}},
		{"jc_bigint_bitCount", "i32", []string{"i64"}},
		{"jc_bigint_getLowestSetBit", "i32", []string{"i64"}},
		{"jc_bigint_intValue", "i32", []string{"i64"}},
		{"jc_bigint_longValue", "i64", []string{"i64"}},
		{"jc_bigint_shortValue", "i32", []string{"i64"}},
		{"jc_bigint_byteValue", "i32", []string{"i64"}},
		{"jc_bigint_doubleValue", "i64", []string{"i64"}},
		{"jc_bigint_floatValue", "i64", []string{"i64"}},
		{"jc_bigint_toString", "i64", []string{"i64"}},
		{"jc_bigint_toString_radix", "i64", []string{"i64", "i32"}},
		{"jc_bigint_add", "i64", []string{"i64", "i64"}},
		{"jc_bigint_subtract", "i64", []string{"i64", "i64"}},
		{"jc_bigint_multiply", "i64", []string{"i64", "i64"}},
		{"jc_bigint_divide", "i64", []string{"i64", "i64"}},
		{"jc_bigint_remainder", "i64", []string{"i64", "i64"}},
		{"jc_bigint_mod", "i64", []string{"i64", "i64"}},
		{"jc_bigint_divideAndRemainder", "i64", []string{"i64", "i64"}},
		{"jc_bigint_pow", "i64", []string{"i64", "i32"}},
		{"jc_bigint_gcd", "i64", []string{"i64", "i64"}},
		{"jc_bigint_negate", "i64", []string{"i64"}},
		{"jc_bigint_abs", "i64", []string{"i64"}},
		{"jc_bigint_signum", "i32", []string{"i64"}},
		{"jc_bigint_compareTo", "i32", []string{"i64", "i64"}},
		{"jc_bigint_equals", "i32", []string{"i64", "i64"}},
		{"jc_bigint_hashCode", "i32", []string{"i64"}},
		{"jc_bigint_modPow", "i64", []string{"i64", "i64", "i64"}},
		{"jc_bigint_modInverse", "i64", []string{"i64", "i64"}},
		{"jc_bigint_shiftLeft", "i64", []string{"i64", "i32"}},
		{"jc_bigint_shiftRight", "i64", []string{"i64", "i32"}},
		{"jc_bigint_and", "i64", []string{"i64", "i64"}},
		{"jc_bigint_or", "i64", []string{"i64", "i64"}},
		{"jc_bigint_xor", "i64", []string{"i64", "i64"}},
		{"jc_bigint_not", "i64", []string{"i64"}},
		{"jc_bigint_andNot", "i64", []string{"i64", "i64"}},
		{"jc_bigint_testBit", "i32", []string{"i64", "i32"}},
		{"jc_bigint_setBit", "i64", []string{"i64", "i32"}},
		{"jc_bigint_clearBit", "i64", []string{"i64", "i32"}},
		{"jc_bigint_flipBit", "i64", []string{"i64", "i32"}},
		{"jc_bigint_toByteArray", "i64", []string{"i64"}},
		{"jc_bigint_intValueExact", "i32", []string{"i64"}},
		{"jc_bigint_longValueExact", "i64", []string{"i64"}},
		{"jc_bigint_shortValueExact", "i32", []string{"i64"}},
		{"jc_bigint_byteValueExact", "i32", []string{"i64"}},
		{"jc_bigint_min", "i64", []string{"i64", "i64"}},
		{"jc_bigint_max", "i64", []string{"i64", "i64"}},
		{"jc_bigint_zero", "i64", nil},
		{"jc_bigint_one", "i64", nil},
		{"jc_bigint_two", "i64", nil},
		{"jc_bigint_ten", "i64", nil},
		{"jc_bigdec_init", "void", []string{"i64", "i64"}},
		{"jc_bigdec_init_mc", "void", []string{"i64", "i64", "i64"}},
		{"jc_bigdec_init_double", "void", []string{"i64", "i64"}},
		{"jc_bigdec_init_bigint", "void", []string{"i64", "i64"}},
		{"jc_bigdec_init_bigint_scale", "void", []string{"i64", "i64", "i32"}},
		{"jc_bigdec_init_bigint_scale_mc", "void", []string{"i64", "i64", "i32", "i64"}},
		{"jc_bigdec_set_long", "void", []string{"i64", "i64"}},
		{"jc_bigdec_add", "i64", []string{"i64", "i64"}},
		{"jc_bigdec_add_mc", "i64", []string{"i64", "i64", "i64"}},
		{"jc_bigdec_subtract", "i64", []string{"i64", "i64"}},
		{"jc_bigdec_subtract_mc", "i64", []string{"i64", "i64", "i64"}},
		{"jc_bigdec_multiply", "i64", []string{"i64", "i64"}},
		{"jc_bigdec_multiply_mc", "i64", []string{"i64", "i64", "i64"}},
		{"jc_bigdec_divide", "i64", []string{"i64", "i64", "i32", "i32"}},
		{"jc_bigdec_divide_rm_scale", "i64", []string{"i64", "i64", "i32", "i64"}},
		{"jc_bigdec_divide_rm", "i64", []string{"i64", "i64", "i64"}},
		{"jc_bigdec_divide_mode", "i64", []string{"i64", "i64", "i32"}},
		{"jc_bigdec_divide_mc", "i64", []string{"i64", "i64", "i64"}},
		{"jc_bigdec_divide_exact", "i64", []string{"i64", "i64"}},
		{"jc_bigdec_divideToIntegralValue", "i64", []string{"i64", "i64"}},
		{"jc_bigdec_divideToIntegralValue_mc", "i64", []string{"i64", "i64", "i64"}},
		{"jc_bigdec_remainder", "i64", []string{"i64", "i64"}},
		{"jc_bigdec_remainder_mc", "i64", []string{"i64", "i64", "i64"}},
		{"jc_bigdec_divideAndRemainder", "i64", []string{"i64", "i64"}},
		{"jc_bigdec_divideAndRemainder_mc", "i64", []string{"i64", "i64", "i64"}},
		{"jc_bigdec_pow", "i64", []string{"i64", "i32"}},
		{"jc_bigdec_pow_mc", "i64", []string{"i64", "i32", "i64"}},
		{"jc_bigdec_sqrt", "i64", []string{"i64", "i64"}},
		{"jc_bigdec_negate", "i64", []string{"i64"}},
		{"jc_bigdec_negate_mc", "i64", []string{"i64", "i64"}},
		{"jc_bigdec_abs", "i64", []string{"i64"}},
		{"jc_bigdec_abs_mc", "i64", []string{"i64", "i64"}},
		{"jc_bigdec_plus", "i64", []string{"i64"}},
		{"jc_bigdec_plus_mc", "i64", []string{"i64", "i64"}},
		{"jc_bigdec_round", "i64", []string{"i64", "i64"}},
		{"jc_bigdec_signum", "i32", []string{"i64"}},
		{"jc_bigdec_scale", "i32", []string{"i64"}},
		{"jc_bigdec_precision", "i32", []string{"i64"}},
		{"jc_bigdec_unscaledValue", "i64", []string{"i64"}},
		{"jc_bigdec_ulp", "i64", []string{"i64"}},
		{"jc_bigdec_setScale", "i64", []string{"i64", "i32"}},
		{"jc_bigdec_setScale_mode", "i64", []string{"i64", "i32", "i32"}},
		{"jc_bigdec_setScale_rm", "i64", []string{"i64", "i32", "i64"}},
		{"jc_bigdec_movePointLeft", "i64", []string{"i64", "i32"}},
		{"jc_bigdec_movePointRight", "i64", []string{"i64", "i32"}},
		{"jc_bigdec_scaleByPowerOfTen", "i64", []string{"i64", "i32"}},
		{"jc_bigdec_stripTrailingZeros", "i64", []string{"i64"}},
		{"jc_bigdec_toBigInteger", "i64", []string{"i64"}},
		{"jc_bigdec_toBigIntegerExact", "i64", []string{"i64"}},
		{"jc_bigdec_toString", "i64", []string{"i64"}},
		{"jc_bigdec_toPlainString", "i64", []string{"i64"}},
		{"jc_bigdec_toEngineeringString", "i64", []string{"i64"}},
		{"jc_bigdec_compareTo", "i32", []string{"i64", "i64"}},
		{"jc_bigdec_equals", "i32", []string{"i64", "i64"}},
		{"jc_bigdec_hashCode", "i32", []string{"i64"}},
		{"jc_bigdec_valueOf", "i64", []string{"i64"}},
		{"jc_bigdec_valueOf_scale", "i64", []string{"i64", "i32"}},
		{"jc_bigdec_valueOf_double", "i64", []string{"i64"}},
		{"jc_bigdec_double", "i64", []string{"i64"}},
		{"jc_bigdec_doubleValue", "i64", []string{"i64"}},
		{"jc_bigdec_floatValue", "i64", []string{"i64"}},
		{"jc_bigdec_intValue", "i64", []string{"i64"}},
		{"jc_bigdec_longValue", "i64", []string{"i64"}},
		{"jc_bigdec_shortValue", "i32", []string{"i64"}},
		{"jc_bigdec_byteValue", "i32", []string{"i64"}},
		{"jc_bigdec_intValueExact", "i32", []string{"i64"}},
		{"jc_bigdec_longValueExact", "i64", []string{"i64"}},
		{"jc_bigdec_shortValueExact", "i32", []string{"i64"}},
		{"jc_bigdec_byteValueExact", "i32", []string{"i64"}},
		{"jc_bigdec_min", "i64", []string{"i64", "i64"}},
		{"jc_bigdec_max", "i64", []string{"i64", "i64"}},
		{"jc_bigdec_zero", "i64", nil},
		{"jc_bigdec_one", "i64", nil},
		{"jc_bigdec_ten", "i64", nil},
		{"jc_bigdec_double_of", "i64", []string{"i64"}},
		{"jc_big_to_string_of", "i64", []string{"i64"}},
		{"jc_bigdec_to_string_of", "i64", []string{"i64"}},
		{"jc_roundingmode_of", "i64", []string{"i32"}},
		{"jc_roundingmode_valueOf", "i64", []string{"i64"}},
		{"jc_roundingmode_values", "i64", nil},
		{"jc_roundingmode_name", "i64", []string{"i64"}},
		{"jc_roundingmode_toString", "i64", []string{"i64"}},
		{"jc_roundingmode_ordinal", "i32", []string{"i64"}},
		{"jc_mathcontext_init_int", "void", []string{"i64", "i32"}},
		{"jc_mathcontext_init_rm", "void", []string{"i64", "i32", "i64"}},
		{"jc_mathcontext_init_str", "void", []string{"i64", "i64"}},
		{"jc_mathcontext_const", "i64", []string{"i32"}},
		{"jc_mathcontext_getPrecision", "i32", []string{"i64"}},
		{"jc_mathcontext_getRoundingMode", "i64", []string{"i64"}},
		{"jc_mathcontext_equals", "i32", []string{"i64", "i64"}},
		{"jc_mathcontext_hashCode", "i32", []string{"i64"}},
		{"jc_mathcontext_toString", "i64", []string{"i64"}},
	}...)
	for _, f := range list {
		m.Extern(f.name, f.ret, f.params, false)
	}
}

func (w *World) classIndex() map[string]int {
	idx := map[string]int{}
	for i, n := range w.Order {
		idx[n] = i
	}
	return idx
}

func (w *World) emitClassMeta(m *llvm.Module) {
	idx := w.classIndex()
	for _, name := range w.Order {
		ci := w.Classes[name]
		nameRef := fmt.Sprintf("@.name.%d", idx[name])
		super := "ptr null"
		if ci.Sup != nil {
			if _, ok := idx[ci.Sup.Name]; ok {
				super = "ptr @" + classSym(ci.Sup.Name)
			}
		}
		kind := 0
		size := ci.Size
		if ci.IsArray {
			kind = 1
			size = arrayHeaderSize
		}
		if ci.IsIface {
			kind = 0
			// Runtime-backed interface views (Iterator/Set) are allocated
			// as objects, so keep their declared layout size.
		}
		vtLen := len(ci.VTable)
		vt := "ptr null"
		if vtLen > 0 {
			vt = "ptr @" + vtableSym(name)
			var sb strings.Builder
			fmt.Fprintf(&sb, "@%s = internal global [%d x ptr] [", vtableSym(name), vtLen)
			for i, mi := range ci.VTable {
				if i > 0 {
					sb.WriteString(", ")
				}
				if mi == nil || !w.IsReached(mi.Sym) {
					sb.WriteString("ptr null")
				} else {
					sb.WriteString("ptr @" + mi.Sym)
				}
			}
			sb.WriteString("]")
			m.AddGlobal(sb.String())
		}
		comp := "ptr null"
		if ci.Elem != nil {
			if _, ok := idx[ci.Elem.Name]; ok {
				comp = "ptr @" + classSym(ci.Elem.Name)
			}
		}
		ifaces := "ptr null"
		ifCount := 0
		var maps []string
		for i, im := range ci.IfaceMaps {
			methods := fmt.Sprintf("@%s_%d", ifaceSym(name), i)
			var entries []string
			for _, mm := range im.Methods {
				if !w.IsReached(mm.Sym) {
					continue
				}
				entries = append(entries, fmt.Sprintf("%%jc_iface_method { ptr @raw.%d, ptr @raw.%d, ptr @%s }",
					w.RawID(mm.Name), w.RawID(mm.Desc), mm.Sym))
			}
			methodsPtr := "null"
			if len(entries) > 0 {
				methodsPtr = methods
				m.AddGlobal(fmt.Sprintf("%s = internal global [%d x %%jc_iface_method] [%s]",
					methods, len(entries), strings.Join(entries, ", ")))
			}
			maps = append(maps, fmt.Sprintf("%%jc_iface_map { ptr @%s, i32 %d, i32 0, ptr %s }",
				classSym(im.Iface.Name), len(entries), methodsPtr))
		}
		if len(maps) > 0 {
			ifaces = "ptr @" + ifaceSym(name)
			ifCount = len(maps)
			m.AddGlobal(fmt.Sprintf("@%s = internal global [%d x %%jc_iface_map] [%s]",
				ifaceSym(name), ifCount, strings.Join(maps, ", ")))
		}
		fin := "ptr null"
		if fm := w.resolveFinalizeMI(ci); fm != nil && w.IsReached(fm.Sym) {
			fin = "ptr @" + fm.Sym
		}
		fillSt := "ptr null"
		if fm := w.resolveFillInStackTraceMI(ci); fm != nil && w.IsReached(fm.Sym) {
			fillSt = "ptr @" + fm.Sym
		}
		sealed := 0
		permitted := "ptr null"
		permittedCount := 0
		if ci.CF != nil && ci.CF.Sealed {
			sealed = 1
			var entries []string
			for _, p := range ci.CF.Permitted {
				if _, ok := idx[p]; ok {
					entries = append(entries, "ptr @"+classSym(p))
				}
			}
			if len(entries) > 0 {
				permitted = "ptr @" + permittedSym(name)
				permittedCount = len(entries)
				m.AddGlobal(fmt.Sprintf("@%s = internal global [%d x ptr] [%s]",
					permittedSym(name), len(entries), strings.Join(entries, ", ")))
			}
		}
		initRef := "ptr null"
		if ci.CF != nil && w.InitSet[name] {
			initRef = "ptr @" + initBodySym(name)
		}
		// Reflection metadata: class modifiers, inner/enclosing details,
		// synthetic/bridge flags use the class-file access flags directly.
		rawName := func(s string) string {
			return "ptr @raw." + fmt.Sprint(w.RawID(s))
		}
		var selfInner *classfile.InnerClass
		if ci.CF != nil {
			for i := range ci.CF.InnerClasses {
				if ci.CF.InnerClasses[i].Inner == ci.Name {
					selfInner = &ci.CF.InnerClasses[i]
					break
				}
			}
		}
		accessFlags := uint32(0)
		switch {
		case ci.CF != nil:
			accessFlags = uint32(ci.CF.AccessFlags)
			if selfInner != nil {
				accessFlags = uint32(selfInner.AccessFlags) |
					(uint32(ci.CF.AccessFlags) & (classfile.AccInterface | classfile.AccAnnotation | classfile.AccEnum | classfile.AccSynthetic))
			}
		case ci.Synthetic:
			accessFlags = classfile.AccPublic | classfile.AccSynthetic | classfile.AccFinal
		default:
			accessFlags = classfile.AccPublic | classfile.AccFinal
		}
		if ci.CF == nil && ci.IsIface {
			accessFlags |= classfile.AccInterface | classfile.AccAbstract
		}
		hasInner := 0
		innerName := "ptr null"
		outerClass := "ptr null"
		if selfInner != nil {
			hasInner = 1
			innerName = rawName(selfInner.InnerName)
			if selfInner.Outer != "" {
				outerClass = rawName(selfInner.Outer)
			}
		}
		hasEnclosingMethod := 0
		enclosingClass := "ptr null"
		enclosingMethod := "ptr null"
		enclosingDesc := "ptr null"
		nestHost := "ptr null"
		if ci.CF != nil {
			if ci.CF.HasEnclosingMethod {
				hasEnclosingMethod = 1
			}
			if ci.CF.EnclosingClass != "" {
				enclosingClass = rawName(ci.CF.EnclosingClass)
			}
			if ci.CF.EnclosingMethodName != "" {
				enclosingMethod = rawName(ci.CF.EnclosingMethodName)
			}
			if ci.CF.EnclosingMethodDescriptor != "" {
				enclosingDesc = rawName(ci.CF.EnclosingMethodDescriptor)
			}
			if ci.CF.NestHost != "" {
				nestHost = rawName(ci.CF.NestHost)
			}
		}
		nestMembers := "ptr null"
		nestMemberCount := 0
		if ci.CF != nil {
			seen := map[string]bool{}
			var entries []string
			for _, n := range ci.CF.NestMembers {
				if n == "" || n == ci.Name || seen[n] {
					continue
				}
				seen[n] = true
				if _, ok := idx[n]; ok {
					entries = append(entries, "ptr @"+classSym(n))
				}
			}
			if len(entries) > 0 {
				nestMembers = "ptr @" + nestMembersSym(name)
				nestMemberCount = len(entries)
				m.AddGlobal(fmt.Sprintf("@%s = internal global [%d x ptr] [%s]",
					nestMembersSym(name), len(entries), strings.Join(entries, ", ")))
			}
		}
		declaredClasses := "ptr null"
		declaredClassCount := 0
		if ci.CF != nil {
			seen := map[string]bool{}
			var entries []string
			for _, ic := range ci.CF.InnerClasses {
				if ic.Outer != ci.Name || ic.Inner == "" || ic.InnerName == "" || ic.Inner == ci.Name || seen[ic.Inner] {
					continue
				}
				seen[ic.Inner] = true
				if _, ok := idx[ic.Inner]; ok {
					entries = append(entries, "ptr @"+classSym(ic.Inner))
				}
			}
			if len(entries) > 0 {
				declaredClasses = "ptr @" + declaredClassesSym(name)
				declaredClassCount = len(entries)
				m.AddGlobal(fmt.Sprintf("@%s = internal global [%d x ptr] [%s]",
					declaredClassesSym(name), len(entries), strings.Join(entries, ", ")))
			}
		}
		m.AddGlobal(fmt.Sprintf("@%s = internal global %%jc_class { ptr %s, %s, i32 %d, i32 %d, i32 %d, i32 %d, %s, %s, %s, i32 %d, i32 0, %s, %s, i32 %d, i32 0, %s, %s, i32 %d, i32 %d, i32 %d, i32 0, %s, %s, %s, %s, %s, %s, %s, i32 %d, i32 0, %s, i32 %d, i32 0 }",
			classSym(name), nameRef, super, kind, size, vtLen, sealed, vt, comp, ifaces, ifCount, fin, permitted, permittedCount, initRef, fillSt,
			accessFlags, hasInner, hasEnclosingMethod, innerName, outerClass, enclosingClass, enclosingMethod, enclosingDesc, nestHost,
			nestMembers, nestMemberCount, declaredClasses, declaredClassCount))
	}
}

func (w *World) emitStatics(m *llvm.Module) {
	for _, name := range w.Order {
		ci := w.Classes[name]
		keys := make([]string, 0, len(ci.Statics))
		for k := range ci.Statics {
			keys = append(keys, k)
		}
		sort.Strings(keys)
		for _, k := range keys {
			sf := ci.Statics[k]
			m.AddGlobal(fmt.Sprintf("@%s = internal global i64 0", sf.Sym))
		}
	}
}

func (w *World) emitDataStrings(m *llvm.Module) {
	idx := w.classIndex()
	for _, name := range w.Order {
		m.AddGlobal(fmt.Sprintf("@.name.%d = private unnamed_addr constant %s",
			idx[name], cStringLit(name)))
	}
	for i, s := range w.RawOrder {
		m.AddGlobal(fmt.Sprintf("@raw.%d = private unnamed_addr constant %s", i, cStringLit(s)))
	}
	for i, s := range w.StrOrder {
		m.AddGlobal(fmt.Sprintf("@.strdata.%d = private unnamed_addr constant %s", i, cStringLit(s)))
		m.AddGlobal(fmt.Sprintf("@str.%d = internal global i64 0", i))
	}
}

func (w *World) emitClassTable(m *llvm.Module) {
	var sb strings.Builder
	fmt.Fprintf(&sb, "@jc_classes = internal global [%d x ptr] [", len(w.Order))
	for i, name := range w.Order {
		if i > 0 {
			sb.WriteString(", ")
		}
		sb.WriteString("ptr @" + classSym(name))
	}
	sb.WriteString("]")
	m.AddGlobal(sb.String())
}

func (w *World) emitProgramInit(m *llvm.Module) {
	fn := m.Function("jc_program_init", "void", nil)
	b := fn.Cur()
	for i, s := range w.StrOrder {
		v := b.Call("i64", "@jc_string_from_utf8", llvm.Arg{Type: "ptr", Val: fmt.Sprintf("@.strdata.%d", i)},
			llvm.Arg{Type: "i32", Val: fmt.Sprint(len(s))})
		b.Store("i64", v, fmt.Sprintf("@str.%d", i))
	}
	// Constant static fields (strings need the runtime).
	for _, name := range w.Order {
		ci := w.Classes[name]
		keys := make([]string, 0, len(ci.Statics))
		for k := range ci.Statics {
			keys = append(keys, k)
		}
		sort.Strings(keys)
		for _, k := range keys {
			sf := ci.Statics[k]
			if sf.Const == nil {
				continue
			}
			switch v := sf.Const.(type) {
			case int32:
				b.Store("i64", fmt.Sprint(int64(v)), "@"+sf.Sym)
			case int64:
				b.Store("i64", fmt.Sprint(v), "@"+sf.Sym)
			case float32:
				b.Store("i64", fmt.Sprint(int64(math.Float32bits(v))), "@"+sf.Sym)
			case float64:
				b.Store("i64", fmt.Sprint(int64(math.Float64bits(v))), "@"+sf.Sym)
			case string:
				id := w.StrID(v)
				b.Store("i64", b.Load("i64", fmt.Sprintf("@str.%d", id)), "@"+sf.Sym)
			}
		}
	}
	// Class initialisation is lazy: only the entry class is initialised here.
	if w.MainClassInfo != nil {
		b.CallVoid("@" + ensureSym(w.MainClassInfo.Name))
	}
	if w.Traces {
		b.CallVoid("@jc_enable_traces")
	}
	b.RetVoid()
}

// classInitOrder returns classes with superclasses and interfaces first.
func (w *World) classInitOrder() []*ClassInfo {
	var out []*ClassInfo
	seen := map[string]bool{}
	var visit func(ci *ClassInfo)
	visit = func(ci *ClassInfo) {
		if ci == nil || seen[ci.Name] {
			return
		}
		seen[ci.Name] = true
		visit(ci.Sup)
		for _, in := range ci.Ifaces {
			visit(in)
		}
		out = append(out, ci)
	}
	for _, name := range w.Order {
		visit(w.Classes[name])
	}
	return out
}

// emitClassInits emits one initialiser body per touched class plus a wrapper
// that delegates to the runtime state machine (concurrency, recursion,
// erroneous state and ExceptionInInitializerError wrapping).
func (w *World) emitClassInits(m *llvm.Module) {
	for _, name := range w.Order {
		ci := w.Classes[name]
		if ci.CF == nil || !w.InitSet[name] {
			continue
		}
		body := m.Function(initBodySym(name), "void", nil)
		b := body.Cur()
		if ci.Sup != nil && ci.Sup.CF != nil && w.InitSet[ci.Sup.Name] {
			b.CallVoid("@" + ensureSym(ci.Sup.Name))
		}
		for _, in := range w.defaultInitIfaces(ci) {
			if in.CF != nil && w.InitSet[in.Name] {
				b.CallVoid("@" + ensureSym(in.Name))
			}
		}
		if ci.Clinit != "" && w.IsReached(ci.Clinit) {
			b.CallVoid("@" + ci.Clinit)
		}
		b.RetVoid()
		fn := m.Function(ensureSym(name), "void", nil)
		eb := fn.Cur()
		eb.CallVoid("@jc_ensure_class", llvm.Arg{Type: "ptr", Val: "@" + classSym(name)})
		eb.RetVoid()
	}
}

func (w *World) emitMain(m *llvm.Module, runSym string, runCount int, reflectSym string, reflectCount int, serialSym string, serialCount int, resSym string, resCount int, proxySym string, proxyCount int, annoSym string, annoCount int) {
	main := w.MainClassInfo
	if main == nil || main.CF == nil {
		return
	}
	mi := main.Methods["main([Ljava/lang/String;)V"]
	if mi == nil || mi.Static == false || mi.M.Code == nil {
		return
	}
	fn := m.Function("main", "i32", []llvm.Arg{{Type: "i32"}, {Type: "ptr"}})
	b := fn.Cur()
	b.CallVoid("@jc_register_classes", llvm.Arg{Type: "ptr", Val: "@jc_classes"},
		llvm.Arg{Type: "i32", Val: fmt.Sprint(len(w.Order))})
	if reflectCount > 0 {
		b.CallVoid("@jc_register_reflection", llvm.Arg{Type: "ptr", Val: reflectSym},
			llvm.Arg{Type: "i32", Val: fmt.Sprint(reflectCount)})
	}
	if serialCount > 0 {
		b.CallVoid("@jc_register_serialization", llvm.Arg{Type: "ptr", Val: serialSym},
			llvm.Arg{Type: "i32", Val: fmt.Sprint(serialCount)})
	}
	if resCount > 0 {
		b.CallVoid("@jc_register_resources", llvm.Arg{Type: "ptr", Val: resSym},
			llvm.Arg{Type: "i32", Val: fmt.Sprint(resCount)})
	}
	if proxyCount > 0 {
		b.CallVoid("@jc_register_proxy_methods", llvm.Arg{Type: "ptr", Val: proxySym},
			llvm.Arg{Type: "i32", Val: fmt.Sprint(proxyCount)})
	}
	if annoCount > 0 {
		b.CallVoid("@jc_register_annotations", llvm.Arg{Type: "ptr", Val: annoSym},
			llvm.Arg{Type: "i32", Val: fmt.Sprint(annoCount)})
	}
	b.CallVoid("@jc_init")
	if runCount > 0 {
		b.CallVoid("@jc_register_run_entries", llvm.Arg{Type: "ptr", Val: runSym},
			llvm.Arg{Type: "i32", Val: fmt.Sprint(runCount)})
	}
	b.CallVoid("@jc_program_init")
	var argv llvm.Arg
	if len(mi.Sig.Params) == 1 {
		arr := "@" + classSym("[Ljava/lang/String;")
		if _, ok := w.Classes["[Ljava/lang/String;"]; ok {
			argv = llvm.Arg{Type: "i64", Val: b.Call("i64", "@jc_make_args",
				llvm.Arg{Type: "i32", Val: "%a0"}, llvm.Arg{Type: "ptr", Val: "%a1"},
				llvm.Arg{Type: "ptr", Val: arr})}
		} else {
			argv = llvm.Arg{Type: "i64", Val: "0"}
		}
	} else {
		argv = llvm.Arg{Type: "i64", Val: "0"}
	}
	b.CallVoid("@"+mi.Sym, argv)
	b.CallVoid("@jc_thread_shutdown")
	b.CallVoid("@jc_shutdown")
	b.Ret("i32", "0")
}

// cStringLit renders a NUL terminated LLVM constant string.
func cStringLit(s string) string {
	var sb strings.Builder
	sb.WriteString(fmt.Sprintf("c\"%s\\00\"", escapeIR(s)))
	return fmt.Sprintf("[%d x i8] %s", len(s)+1, sb.String())
}

func escapeIR(s string) string {
	var sb strings.Builder
	for i := 0; i < len(s); i++ {
		c := s[i]
		if c >= 0x20 && c < 0x7f && c != '"' && c != '\\' {
			sb.WriteByte(c)
			continue
		}
		sb.WriteString(fmt.Sprintf("\\%02X", c))
	}
	return sb.String()
}

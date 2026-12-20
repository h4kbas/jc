/* Code generated from JDK 21 module class metadata; keep in sync with jdktooling_data.go. */
#ifndef JC_TOOLING_DATA_H
#define JC_TOOLING_DATA_H

static const char *const jc_tool_enum_classes[] = {
	"jdk/internal/org/jline/terminal/Attributes$InputFlag",
	"jdk/internal/org/jline/terminal/Attributes$OutputFlag",
	"jdk/internal/org/jline/terminal/Attributes$ControlFlag",
	"jdk/internal/org/jline/terminal/Attributes$LocalFlag",
	"jdk/internal/org/jline/terminal/Attributes$ControlChar",
	"jdk/internal/org/jline/terminal/Terminal$Signal",
	"jdk/internal/org/jline/terminal/Terminal$MouseTracking",
	"jdk/internal/org/jline/reader/LineReader$Option",
	"jdk/internal/org/jline/reader/LineReader$RegionType",
	"jdk/internal/org/jline/reader/LineReader$SuggestionType",
	"jdk/internal/org/jline/utils/InfoCmp$Capability",
	"jdk/vm/ci/meta/JavaKind",
	"jdk/vm/ci/meta/DeoptimizationAction",
	"jdk/vm/ci/meta/DeoptimizationReason",
	"jdk/vm/ci/meta/TriState",
	"com/sun/tools/jconsole/JConsoleContext$ConnectionState",
	"jdk/internal/org/jline/reader/Parser$ParseContext",
};
static const char *const jc_tool_enum_names[] = {
	/* jdk/internal/org/jline/terminal/Attributes$InputFlag */
	"IGNBRK", "BRKINT", "IGNPAR", "PARMRK", "INPCK", "ISTRIP", "INLCR", "IGNCR", "ICRNL", "IXON", "IXOFF",
	"IXANY", "IMAXBEL", "IUTF8", "INORMEOL",
	/* jdk/internal/org/jline/terminal/Attributes$OutputFlag */
	"OPOST", "ONLCR", "OXTABS", "ONOEOT", "OCRNL", "ONOCR", "ONLRET", "OFILL", "NLDLY", "TABDLY", "CRDLY",
	"FFDLY", "BSDLY", "VTDLY", "OFDEL",
	/* jdk/internal/org/jline/terminal/Attributes$ControlFlag */
	"CIGNORE", "CS5", "CS6", "CS7", "CS8", "CSTOPB", "CREAD", "PARENB", "PARODD", "HUPCL", "CLOCAL",
	"CCTS_OFLOW", "CRTS_IFLOW", "CDTR_IFLOW", "CDSR_OFLOW", "CCAR_OFLOW",
	/* jdk/internal/org/jline/terminal/Attributes$LocalFlag */
	"ECHOKE", "ECHOE", "ECHOK", "ECHO", "ECHONL", "ECHOPRT", "ECHOCTL", "ISIG", "ICANON", "ALTWERASE", "IEXTEN",
	"EXTPROC", "TOSTOP", "FLUSHO", "NOKERNINFO", "PENDIN", "NOFLSH",
	/* jdk/internal/org/jline/terminal/Attributes$ControlChar */
	"VEOF", "VEOL", "VEOL2", "VERASE", "VWERASE", "VKILL", "VREPRINT", "VINTR", "VQUIT", "VSUSP", "VDSUSP",
	"VSTART", "VSTOP", "VLNEXT", "VDISCARD", "VMIN", "VTIME", "VSTATUS",
	/* jdk/internal/org/jline/terminal/Terminal$Signal */
	"INT", "QUIT", "TSTP", "CONT", "INFO", "WINCH",
	/* jdk/internal/org/jline/terminal/Terminal$MouseTracking */
	"Off", "Normal", "Button", "Any",
	/* jdk/internal/org/jline/reader/LineReader$Option */
	"COMPLETE_IN_WORD", "COMPLETE_MATCHER_CAMELCASE", "COMPLETE_MATCHER_TYPO", "DISABLE_EVENT_EXPANSION",
	"HISTORY_VERIFY", "HISTORY_IGNORE_SPACE", "HISTORY_IGNORE_DUPS", "HISTORY_REDUCE_BLANKS", "HISTORY_BEEP",
	"HISTORY_INCREMENTAL", "HISTORY_TIMESTAMPED", "AUTO_GROUP", "AUTO_MENU", "AUTO_LIST", "AUTO_MENU_LIST",
	"RECOGNIZE_EXACT", "GROUP", "GROUP_PERSIST", "CASE_INSENSITIVE", "LIST_AMBIGUOUS", "LIST_PACKED",
	"LIST_ROWS_FIRST", "GLOB_COMPLETE", "MENU_COMPLETE", "AUTO_FRESH_LINE", "DELAY_LINE_WRAP",
	"AUTO_PARAM_SLASH", "AUTO_REMOVE_SLASH", "USE_FORWARD_SLASH", "INSERT_TAB", "MOUSE", "DISABLE_HIGHLIGHTER",
	"BRACKETED_PASTE", "ERASE_LINE_ON_FINISH", "CASE_INSENSITIVE_SEARCH", "INSERT_BRACKET",
	"EMPTY_WORD_OPTIONS", "DISABLE_UNDO",
	/* jdk/internal/org/jline/reader/LineReader$RegionType */
	"NONE", "CHAR", "LINE", "PASTE",
	/* jdk/internal/org/jline/reader/LineReader$SuggestionType */
	"NONE", "HISTORY", "COMPLETER", "TAIL_TIP",
	/* jdk/internal/org/jline/utils/InfoCmp$Capability */
	"auto_left_margin", "auto_right_margin", "back_color_erase", "can_change", "ceol_standout_glitch",
	"col_addr_glitch", "cpi_changes_res", "cr_cancels_micro_mode", "dest_tabs_magic_smso", "eat_newline_glitch",
	"erase_overstrike", "generic_type", "hard_copy", "hard_cursor", "has_meta_key", "has_print_wheel",
	"has_status_line", "hue_lightness_saturation", "insert_null_glitch", "lpi_changes_res", "memory_above",
	"memory_below", "move_insert_mode", "move_standout_mode", "needs_xon_xoff", "no_esc_ctlc", "no_pad_char",
	"non_dest_scroll_region", "non_rev_rmcup", "over_strike", "prtr_silent", "row_addr_glitch",
	"semi_auto_right_margin", "status_line_esc_ok", "tilde_glitch", "transparent_underline", "xon_xoff",
	"columns", "init_tabs", "label_height", "label_width", "lines", "lines_of_memory", "magic_cookie_glitch",
	"max_attributes", "max_colors", "max_pairs", "maximum_windows", "no_color_video", "num_labels",
	"padding_baud_rate", "virtual_terminal", "width_status_line", "bit_image_entwining", "bit_image_type",
	"buffer_capacity", "buttons", "dot_horz_spacing", "dot_vert_spacing", "max_micro_address", "max_micro_jump",
	"micro_col_size", "micro_line_size", "number_of_pins", "output_res_char", "output_res_horz_inch",
	"output_res_line", "output_res_vert_inch", "print_rate", "wide_char_size", "acs_chars", "back_tab", "bell",
	"carriage_return", "change_char_pitch", "change_line_pitch", "change_res_horz", "change_res_vert",
	"change_scroll_region", "char_padding", "clear_all_tabs", "clear_margins", "clear_screen", "clr_bol",
	"clr_eol", "clr_eos", "column_address", "command_character", "create_window", "cursor_address",
	"cursor_down", "cursor_home", "cursor_invisible", "cursor_left", "cursor_mem_address", "cursor_normal",
	"cursor_right", "cursor_to_ll", "cursor_up", "cursor_visible", "define_char", "delete_character",
	"delete_line", "dial_phone", "dis_status_line", "display_clock", "down_half_line", "ena_acs",
	"enter_alt_charset_mode", "enter_am_mode", "enter_blink_mode", "enter_bold_mode", "enter_ca_mode",
	"enter_delete_mode", "enter_dim_mode", "enter_doublewide_mode", "enter_draft_quality", "enter_insert_mode",
	"enter_italics_mode", "enter_leftward_mode", "enter_micro_mode", "enter_near_letter_quality",
	"enter_normal_quality", "enter_protected_mode", "enter_reverse_mode", "enter_secure_mode",
	"enter_shadow_mode", "enter_standout_mode", "enter_subscript_mode", "enter_superscript_mode",
	"enter_underline_mode", "enter_upward_mode", "enter_xon_mode", "erase_chars", "exit_alt_charset_mode",
	"exit_am_mode", "exit_attribute_mode", "exit_ca_mode", "exit_delete_mode", "exit_doublewide_mode",
	"exit_insert_mode", "exit_italics_mode", "exit_leftward_mode", "exit_micro_mode", "exit_shadow_mode",
	"exit_standout_mode", "exit_subscript_mode", "exit_superscript_mode", "exit_underline_mode",
	"exit_upward_mode", "exit_xon_mode", "fixed_pause", "flash_hook", "flash_screen", "form_feed",
	"from_status_line", "goto_window", "hangup", "init_1string", "init_2string", "init_3string", "init_file",
	"init_prog", "initialize_color", "initialize_pair", "insert_character", "insert_line", "insert_padding",
	"key_a1", "key_a3", "key_b2", "key_backspace", "key_beg", "key_btab", "key_c1", "key_c3", "key_cancel",
	"key_catab", "key_clear", "key_close", "key_command", "key_copy", "key_create", "key_ctab", "key_dc",
	"key_dl", "key_down", "key_eic", "key_end", "key_enter", "key_eol", "key_eos", "key_exit", "key_f0",
	"key_f1", "key_f10", "key_f11", "key_f12", "key_f13", "key_f14", "key_f15", "key_f16", "key_f17", "key_f18",
	"key_f19", "key_f2", "key_f20", "key_f21", "key_f22", "key_f23", "key_f24", "key_f25", "key_f26", "key_f27",
	"key_f28", "key_f29", "key_f3", "key_f30", "key_f31", "key_f32", "key_f33", "key_f34", "key_f35", "key_f36",
	"key_f37", "key_f38", "key_f39", "key_f4", "key_f40", "key_f41", "key_f42", "key_f43", "key_f44", "key_f45",
	"key_f46", "key_f47", "key_f48", "key_f49", "key_f5", "key_f50", "key_f51", "key_f52", "key_f53", "key_f54",
	"key_f55", "key_f56", "key_f57", "key_f58", "key_f59", "key_f6", "key_f60", "key_f61", "key_f62", "key_f63",
	"key_f7", "key_f8", "key_f9", "key_find", "key_help", "key_home", "key_ic", "key_il", "key_left", "key_ll",
	"key_mark", "key_message", "key_move", "key_next", "key_npage", "key_open", "key_options", "key_ppage",
	"key_previous", "key_print", "key_redo", "key_reference", "key_refresh", "key_replace", "key_restart",
	"key_resume", "key_right", "key_save", "key_sbeg", "key_scancel", "key_scommand", "key_scopy",
	"key_screate", "key_sdc", "key_sdl", "key_select", "key_send", "key_seol", "key_sexit", "key_sf",
	"key_sfind", "key_shelp", "key_shome", "key_sic", "key_sleft", "key_smessage", "key_smove", "key_snext",
	"key_soptions", "key_sprevious", "key_sprint", "key_sr", "key_sredo", "key_sreplace", "key_sright",
	"key_srsume", "key_ssave", "key_ssuspend", "key_stab", "key_sundo", "key_suspend", "key_undo", "key_up",
	"keypad_local", "keypad_xmit", "lab_f0", "lab_f1", "lab_f10", "lab_f2", "lab_f3", "lab_f4", "lab_f5",
	"lab_f6", "lab_f7", "lab_f8", "lab_f9", "label_format", "label_off", "label_on", "meta_off", "meta_on",
	"micro_column_address", "micro_down", "micro_left", "micro_right", "micro_row_address", "micro_up",
	"newline", "order_of_pins", "orig_colors", "orig_pair", "pad_char", "parm_dch", "parm_delete_line",
	"parm_down_cursor", "parm_down_micro", "parm_ich", "parm_index", "parm_insert_line", "parm_left_cursor",
	"parm_left_micro", "parm_right_cursor", "parm_right_micro", "parm_rindex", "parm_up_cursor",
	"parm_up_micro", "pkey_key", "pkey_local", "pkey_xmit", "plab_norm", "print_screen", "prtr_non", "prtr_off",
	"prtr_on", "pulse", "quick_dial", "remove_clock", "repeat_char", "req_for_input", "reset_1string",
	"reset_2string", "reset_3string", "reset_file", "restore_cursor", "row_address", "save_cursor",
	"scroll_forward", "scroll_reverse", "select_char_set", "set_attributes", "set_background",
	"set_bottom_margin", "set_bottom_margin_parm", "set_clock", "set_color_pair", "set_foreground",
	"set_left_margin", "set_left_margin_parm", "set_right_margin", "set_right_margin_parm", "set_tab",
	"set_top_margin", "set_top_margin_parm", "set_window", "start_bit_image", "start_char_set_def",
	"stop_bit_image", "stop_char_set_def", "subscript_characters", "superscript_characters", "tab",
	"these_cause_cr", "to_status_line", "tone", "underline_char", "up_half_line", "user0", "user1", "user2",
	"user3", "user4", "user5", "user6", "user7", "user8", "user9", "wait_tone", "xoff_character",
	"xon_character", "zero_motion", "alt_scancode_esc", "bit_image_carriage_return", "bit_image_newline",
	"bit_image_repeat", "char_set_names", "code_set_init", "color_names", "define_bit_image_region",
	"device_type", "display_pc_char", "end_bit_image_region", "enter_pc_charset_mode", "enter_scancode_mode",
	"exit_pc_charset_mode", "exit_scancode_mode", "get_mouse", "key_mouse", "mouse_info", "pc_term_options",
	"pkey_plab", "req_mouse_pos", "scancode_escape", "set0_des_seq", "set1_des_seq", "set2_des_seq",
	"set3_des_seq", "set_a_background", "set_a_foreground", "set_color_band", "set_lr_margin",
	"set_page_length", "set_tb_margin", "enter_horizontal_hl_mode", "enter_left_hl_mode", "enter_low_hl_mode",
	"enter_right_hl_mode", "enter_top_hl_mode", "enter_vertical_hl_mode", "set_a_attributes", "set_pglen_inch",
	/* jdk/vm/ci/meta/JavaKind */
	"Boolean", "Byte", "Short", "Char", "Int", "Float", "Long", "Double", "Object", "Void", "Illegal",
	/* jdk/vm/ci/meta/DeoptimizationAction */
	"None", "RecompileIfTooManyDeopts", "InvalidateReprofile", "InvalidateRecompile", "InvalidateStopCompiling",
	/* jdk/vm/ci/meta/DeoptimizationReason */
	"None", "NullCheckException", "BoundsCheckException", "ClassCastException", "ArrayStoreException",
	"UnreachedCode", "TypeCheckedInliningViolated", "OptimizedTypeCheckViolated", "NotCompiledExceptionHandler",
	"Unresolved", "JavaSubroutineMismatch", "ArithmeticException", "RuntimeConstraint", "LoopLimitCheck",
	"Aliasing", "TransferToInterpreter",
	/* jdk/vm/ci/meta/TriState */
	"TRUE", "FALSE", "UNKNOWN",
	/* com/sun/tools/jconsole/JConsoleContext$ConnectionState */
	"CONNECTED", "DISCONNECTED", "CONNECTING",
	/* jdk/internal/org/jline/reader/Parser$ParseContext */
	"UNSPECIFIED", "ACCEPT_LINE", "SPLIT_LINE", "COMPLETE", "SECONDARY_PROMPT",
};
static const int jc_tool_enum_counts[] = {
	15,
	15,
	16,
	17,
	18,
	6,
	4,
	38,
	4,
	4,
	464,
	11,
	5,
	16,
	3,
	3,
	5,
};
static const int jc_tool_enum_offsets[] = {
	0,
	15,
	30,
	46,
	63,
	81,
	87,
	91,
	129,
	133,
	137,
	601,
	612,
	617,
	633,
	636,
	639,
};

static const char *const jc_tool_strings[] = {
	"dumb", /* jdk/internal/org/jline/terminal/Terminal.TYPE_DUMB */
	"dumb-color", /* jdk/internal/org/jline/terminal/Terminal.TYPE_DUMB_COLOR */
	"org.jline.terminal.encoding", /* jdk/internal/org/jline/terminal/TerminalBuilder.PROP_ENCODING */
	"org.jline.terminal.codepage", /* jdk/internal/org/jline/terminal/TerminalBuilder.PROP_CODEPAGE */
	"org.jline.terminal.type", /* jdk/internal/org/jline/terminal/TerminalBuilder.PROP_TYPE */
	"org.jline.terminal.provider", /* jdk/internal/org/jline/terminal/TerminalBuilder.PROP_PROVIDER */
	"org.jline.terminal.providers", /* jdk/internal/org/jline/terminal/TerminalBuilder.PROP_PROVIDERS */
	"ffm", /* jdk/internal/org/jline/terminal/TerminalBuilder.PROP_PROVIDER_FFM */
	"jni", /* jdk/internal/org/jline/terminal/TerminalBuilder.PROP_PROVIDER_JNI */
	"jansi", /* jdk/internal/org/jline/terminal/TerminalBuilder.PROP_PROVIDER_JANSI */
	"jna", /* jdk/internal/org/jline/terminal/TerminalBuilder.PROP_PROVIDER_JNA */
	"exec", /* jdk/internal/org/jline/terminal/TerminalBuilder.PROP_PROVIDER_EXEC */
	"dumb", /* jdk/internal/org/jline/terminal/TerminalBuilder.PROP_PROVIDER_DUMB */
	"org.jline.terminal.ffm", /* jdk/internal/org/jline/terminal/TerminalBuilder.PROP_FFM */
	"org.jline.terminal.jni", /* jdk/internal/org/jline/terminal/TerminalBuilder.PROP_JNI */
	"org.jline.terminal.jansi", /* jdk/internal/org/jline/terminal/TerminalBuilder.PROP_JANSI */
	"org.jline.terminal.jna", /* jdk/internal/org/jline/terminal/TerminalBuilder.PROP_JNA */
	"org.jline.terminal.exec", /* jdk/internal/org/jline/terminal/TerminalBuilder.PROP_EXEC */
	"org.jline.terminal.dumb", /* jdk/internal/org/jline/terminal/TerminalBuilder.PROP_DUMB */
	"org.jline.terminal.dumb.color", /* jdk/internal/org/jline/terminal/TerminalBuilder.PROP_DUMB_COLOR */
	"org.jline.terminal.output", /* jdk/internal/org/jline/terminal/TerminalBuilder.PROP_OUTPUT */
	"out", /* jdk/internal/org/jline/terminal/TerminalBuilder.PROP_OUTPUT_OUT */
	"err", /* jdk/internal/org/jline/terminal/TerminalBuilder.PROP_OUTPUT_ERR */
	"out-err", /* jdk/internal/org/jline/terminal/TerminalBuilder.PROP_OUTPUT_OUT_ERR */
	"err-out", /* jdk/internal/org/jline/terminal/TerminalBuilder.PROP_OUTPUT_ERR_OUT */
	"forced-out", /* jdk/internal/org/jline/terminal/TerminalBuilder.PROP_OUTPUT_FORCED_OUT */
	"forced-err", /* jdk/internal/org/jline/terminal/TerminalBuilder.PROP_OUTPUT_FORCED_ERR */
	"org.jline.terminal.pty.nonBlockingReads", /* jdk/internal/org/jline/terminal/TerminalBuilder.PROP_NON_BLOCKING_READS */
	"org.jline.utils.colorDistance", /* jdk/internal/org/jline/terminal/TerminalBuilder.PROP_COLOR_DISTANCE */
	"org.jline.utils.disableAlternateCharset", /* jdk/internal/org/jline/terminal/TerminalBuilder.PROP_DISABLE_ALTERNATE_CHARSET */
	"org.jline.terminal.pty.fileDescriptorCreationMode", /* jdk/internal/org/jline/terminal/TerminalBuilder.PROP_FILE_DESCRIPTOR_CREATION_MODE */
	"native", /* jdk/internal/org/jline/terminal/TerminalBuilder.PROP_FILE_DESCRIPTOR_CREATION_MODE_NATIVE */
	"reflection", /* jdk/internal/org/jline/terminal/TerminalBuilder.PROP_FILE_DESCRIPTOR_CREATION_MODE_REFLECTION */
	"org.jline.terminal.exec.redirectPipeCreationMode", /* jdk/internal/org/jline/terminal/TerminalBuilder.PROP_REDIRECT_PIPE_CREATION_MODE */
	"native", /* jdk/internal/org/jline/terminal/TerminalBuilder.PROP_REDIRECT_PIPE_CREATION_MODE_NATIVE */
	"reflection", /* jdk/internal/org/jline/terminal/TerminalBuilder.PROP_REDIRECT_PIPE_CREATION_MODE_REFLECTION */
	"org.jline.terminal.disableDeprecatedProviderWarning", /* jdk/internal/org/jline/terminal/TerminalBuilder.PROP_DISABLE_DEPRECATED_PROVIDER_WARNING */
	"org.jline.reader.support.parsedline", /* jdk/internal/org/jline/reader/LineReader.PROP_SUPPORT_PARSEDLINE */
	"callback-init", /* jdk/internal/org/jline/reader/LineReader.CALLBACK_INIT */
	"callback-finish", /* jdk/internal/org/jline/reader/LineReader.CALLBACK_FINISH */
	"callback-keymap", /* jdk/internal/org/jline/reader/LineReader.CALLBACK_KEYMAP */
	"accept-and-infer-next-history", /* jdk/internal/org/jline/reader/LineReader.ACCEPT_AND_INFER_NEXT_HISTORY */
	"accept-and-hold", /* jdk/internal/org/jline/reader/LineReader.ACCEPT_AND_HOLD */
	"accept-line", /* jdk/internal/org/jline/reader/LineReader.ACCEPT_LINE */
	"accept-line-and-down-history", /* jdk/internal/org/jline/reader/LineReader.ACCEPT_LINE_AND_DOWN_HISTORY */
	"argument-base", /* jdk/internal/org/jline/reader/LineReader.ARGUMENT_BASE */
	"backward-char", /* jdk/internal/org/jline/reader/LineReader.BACKWARD_CHAR */
	"backward-delete-char", /* jdk/internal/org/jline/reader/LineReader.BACKWARD_DELETE_CHAR */
	"backward-delete-word", /* jdk/internal/org/jline/reader/LineReader.BACKWARD_DELETE_WORD */
	"backward-kill-line", /* jdk/internal/org/jline/reader/LineReader.BACKWARD_KILL_LINE */
	"backward-kill-word", /* jdk/internal/org/jline/reader/LineReader.BACKWARD_KILL_WORD */
	"backward-word", /* jdk/internal/org/jline/reader/LineReader.BACKWARD_WORD */
	"beep", /* jdk/internal/org/jline/reader/LineReader.BEEP */
	"beginning-of-buffer-or-history", /* jdk/internal/org/jline/reader/LineReader.BEGINNING_OF_BUFFER_OR_HISTORY */
	"beginning-of-history", /* jdk/internal/org/jline/reader/LineReader.BEGINNING_OF_HISTORY */
	"beginning-of-line", /* jdk/internal/org/jline/reader/LineReader.BEGINNING_OF_LINE */
	"beginning-of-line-hist", /* jdk/internal/org/jline/reader/LineReader.BEGINNING_OF_LINE_HIST */
	"capitalize-word", /* jdk/internal/org/jline/reader/LineReader.CAPITALIZE_WORD */
	"character-search", /* jdk/internal/org/jline/reader/LineReader.CHARACTER_SEARCH */
	"character-search-backward", /* jdk/internal/org/jline/reader/LineReader.CHARACTER_SEARCH_BACKWARD */
	"clear", /* jdk/internal/org/jline/reader/LineReader.CLEAR */
	"clear-screen", /* jdk/internal/org/jline/reader/LineReader.CLEAR_SCREEN */
	"complete-prefix", /* jdk/internal/org/jline/reader/LineReader.COMPLETE_PREFIX */
	"complete-word", /* jdk/internal/org/jline/reader/LineReader.COMPLETE_WORD */
	"copy-prev-word", /* jdk/internal/org/jline/reader/LineReader.COPY_PREV_WORD */
	"copy-region-as-kill", /* jdk/internal/org/jline/reader/LineReader.COPY_REGION_AS_KILL */
	"delete-char", /* jdk/internal/org/jline/reader/LineReader.DELETE_CHAR */
	"delete-char-or-list", /* jdk/internal/org/jline/reader/LineReader.DELETE_CHAR_OR_LIST */
	"delete-word", /* jdk/internal/org/jline/reader/LineReader.DELETE_WORD */
	"digit-argument", /* jdk/internal/org/jline/reader/LineReader.DIGIT_ARGUMENT */
	"do-lowercase-version", /* jdk/internal/org/jline/reader/LineReader.DO_LOWERCASE_VERSION */
	"down-case-word", /* jdk/internal/org/jline/reader/LineReader.DOWN_CASE_WORD */
	"down-history", /* jdk/internal/org/jline/reader/LineReader.DOWN_HISTORY */
	"down-line", /* jdk/internal/org/jline/reader/LineReader.DOWN_LINE */
	"down-line-or-history", /* jdk/internal/org/jline/reader/LineReader.DOWN_LINE_OR_HISTORY */
	"down-line-or-search", /* jdk/internal/org/jline/reader/LineReader.DOWN_LINE_OR_SEARCH */
	"edit-and-execute-command", /* jdk/internal/org/jline/reader/LineReader.EDIT_AND_EXECUTE_COMMAND */
	"emacs-backward-word", /* jdk/internal/org/jline/reader/LineReader.EMACS_BACKWARD_WORD */
	"emacs-editing-mode", /* jdk/internal/org/jline/reader/LineReader.EMACS_EDITING_MODE */
	"emacs-forward-word", /* jdk/internal/org/jline/reader/LineReader.EMACS_FORWARD_WORD */
	"end-of-buffer-or-history", /* jdk/internal/org/jline/reader/LineReader.END_OF_BUFFER_OR_HISTORY */
	"end-of-history", /* jdk/internal/org/jline/reader/LineReader.END_OF_HISTORY */
	"end-of-line", /* jdk/internal/org/jline/reader/LineReader.END_OF_LINE */
	"end-of-line-hist", /* jdk/internal/org/jline/reader/LineReader.END_OF_LINE_HIST */
	"exchange-point-and-mark", /* jdk/internal/org/jline/reader/LineReader.EXCHANGE_POINT_AND_MARK */
	"execute-named-cmd", /* jdk/internal/org/jline/reader/LineReader.EXECUTE_NAMED_CMD */
	"expand-history", /* jdk/internal/org/jline/reader/LineReader.EXPAND_HISTORY */
	"expand-or-complete", /* jdk/internal/org/jline/reader/LineReader.EXPAND_OR_COMPLETE */
	"expand-or-complete-prefix", /* jdk/internal/org/jline/reader/LineReader.EXPAND_OR_COMPLETE_PREFIX */
	"expand-word", /* jdk/internal/org/jline/reader/LineReader.EXPAND_WORD */
	"fresh-line", /* jdk/internal/org/jline/reader/LineReader.FRESH_LINE */
	"forward-char", /* jdk/internal/org/jline/reader/LineReader.FORWARD_CHAR */
	"forward-word", /* jdk/internal/org/jline/reader/LineReader.FORWARD_WORD */
	"history-beginning-search-backward", /* jdk/internal/org/jline/reader/LineReader.HISTORY_BEGINNING_SEARCH_BACKWARD */
	"history-beginning-search-forward", /* jdk/internal/org/jline/reader/LineReader.HISTORY_BEGINNING_SEARCH_FORWARD */
	"history-incremental-pattern-search-backward", /* jdk/internal/org/jline/reader/LineReader.HISTORY_INCREMENTAL_PATTERN_SEARCH_BACKWARD */
	"history-incremental-pattern-search-forward", /* jdk/internal/org/jline/reader/LineReader.HISTORY_INCREMENTAL_PATTERN_SEARCH_FORWARD */
	"history-incremental-search-backward", /* jdk/internal/org/jline/reader/LineReader.HISTORY_INCREMENTAL_SEARCH_BACKWARD */
	"history-incremental-search-forward", /* jdk/internal/org/jline/reader/LineReader.HISTORY_INCREMENTAL_SEARCH_FORWARD */
	"history-search-backward", /* jdk/internal/org/jline/reader/LineReader.HISTORY_SEARCH_BACKWARD */
	"history-search-forward", /* jdk/internal/org/jline/reader/LineReader.HISTORY_SEARCH_FORWARD */
	"insert-close-curly", /* jdk/internal/org/jline/reader/LineReader.INSERT_CLOSE_CURLY */
	"insert-close-paren", /* jdk/internal/org/jline/reader/LineReader.INSERT_CLOSE_PAREN */
	"insert-close-square", /* jdk/internal/org/jline/reader/LineReader.INSERT_CLOSE_SQUARE */
	"infer-next-history", /* jdk/internal/org/jline/reader/LineReader.INFER_NEXT_HISTORY */
	"insert-comment", /* jdk/internal/org/jline/reader/LineReader.INSERT_COMMENT */
	"insert-last-word", /* jdk/internal/org/jline/reader/LineReader.INSERT_LAST_WORD */
	"kill-buffer", /* jdk/internal/org/jline/reader/LineReader.KILL_BUFFER */
	"kill-line", /* jdk/internal/org/jline/reader/LineReader.KILL_LINE */
	"kill-region", /* jdk/internal/org/jline/reader/LineReader.KILL_REGION */
	"kill-whole-line", /* jdk/internal/org/jline/reader/LineReader.KILL_WHOLE_LINE */
	"kill-word", /* jdk/internal/org/jline/reader/LineReader.KILL_WORD */
	"list-choices", /* jdk/internal/org/jline/reader/LineReader.LIST_CHOICES */
	"list-expand", /* jdk/internal/org/jline/reader/LineReader.LIST_EXPAND */
	"magic-space", /* jdk/internal/org/jline/reader/LineReader.MAGIC_SPACE */
	"menu-expand-or-complete", /* jdk/internal/org/jline/reader/LineReader.MENU_EXPAND_OR_COMPLETE */
	"menu-complete", /* jdk/internal/org/jline/reader/LineReader.MENU_COMPLETE */
	"menu-select", /* jdk/internal/org/jline/reader/LineReader.MENU_SELECT */
	"neg-argument", /* jdk/internal/org/jline/reader/LineReader.NEG_ARGUMENT */
	"overwrite-mode", /* jdk/internal/org/jline/reader/LineReader.OVERWRITE_MODE */
	"put-replace-selection", /* jdk/internal/org/jline/reader/LineReader.PUT_REPLACE_SELECTION */
	"quoted-insert", /* jdk/internal/org/jline/reader/LineReader.QUOTED_INSERT */
	"read-command", /* jdk/internal/org/jline/reader/LineReader.READ_COMMAND */
	"recursive-edit", /* jdk/internal/org/jline/reader/LineReader.RECURSIVE_EDIT */
	"redisplay", /* jdk/internal/org/jline/reader/LineReader.REDISPLAY */
	"redraw-line", /* jdk/internal/org/jline/reader/LineReader.REDRAW_LINE */
	"redo", /* jdk/internal/org/jline/reader/LineReader.REDO */
	"reverse-menu-complete", /* jdk/internal/org/jline/reader/LineReader.REVERSE_MENU_COMPLETE */
	"self-insert", /* jdk/internal/org/jline/reader/LineReader.SELF_INSERT */
	"self-insert-unmeta", /* jdk/internal/org/jline/reader/LineReader.SELF_INSERT_UNMETA */
	"abort", /* jdk/internal/org/jline/reader/LineReader.SEND_BREAK */
	"set-local-history", /* jdk/internal/org/jline/reader/LineReader.SET_LOCAL_HISTORY */
	"set-mark-command", /* jdk/internal/org/jline/reader/LineReader.SET_MARK_COMMAND */
	"spell-word", /* jdk/internal/org/jline/reader/LineReader.SPELL_WORD */
	"split-undo", /* jdk/internal/org/jline/reader/LineReader.SPLIT_UNDO */
	"transpose-chars", /* jdk/internal/org/jline/reader/LineReader.TRANSPOSE_CHARS */
	"transpose-words", /* jdk/internal/org/jline/reader/LineReader.TRANSPOSE_WORDS */
	"undefined-key", /* jdk/internal/org/jline/reader/LineReader.UNDEFINED_KEY */
	"undo", /* jdk/internal/org/jline/reader/LineReader.UNDO */
	"universal-argument", /* jdk/internal/org/jline/reader/LineReader.UNIVERSAL_ARGUMENT */
	"up-case-word", /* jdk/internal/org/jline/reader/LineReader.UP_CASE_WORD */
	"up-history", /* jdk/internal/org/jline/reader/LineReader.UP_HISTORY */
	"up-line", /* jdk/internal/org/jline/reader/LineReader.UP_LINE */
	"up-line-or-history", /* jdk/internal/org/jline/reader/LineReader.UP_LINE_OR_HISTORY */
	"up-line-or-search", /* jdk/internal/org/jline/reader/LineReader.UP_LINE_OR_SEARCH */
	"vi-add-eol", /* jdk/internal/org/jline/reader/LineReader.VI_ADD_EOL */
	"vi-add-next", /* jdk/internal/org/jline/reader/LineReader.VI_ADD_NEXT */
	"vi-backward-blank-word", /* jdk/internal/org/jline/reader/LineReader.VI_BACKWARD_BLANK_WORD */
	"vi-backward-blank-word-end", /* jdk/internal/org/jline/reader/LineReader.VI_BACKWARD_BLANK_WORD_END */
	"vi-backward-char", /* jdk/internal/org/jline/reader/LineReader.VI_BACKWARD_CHAR */
	"vi-backward-delete-char", /* jdk/internal/org/jline/reader/LineReader.VI_BACKWARD_DELETE_CHAR */
	"vi-backward-kill-word", /* jdk/internal/org/jline/reader/LineReader.VI_BACKWARD_KILL_WORD */
	"vi-backward-word", /* jdk/internal/org/jline/reader/LineReader.VI_BACKWARD_WORD */
	"vi-backward-word-end", /* jdk/internal/org/jline/reader/LineReader.VI_BACKWARD_WORD_END */
	"vi-beginning-of-line", /* jdk/internal/org/jline/reader/LineReader.VI_BEGINNING_OF_LINE */
	"vi-change-to", /* jdk/internal/org/jline/reader/LineReader.VI_CHANGE */
	"vi-change-eol", /* jdk/internal/org/jline/reader/LineReader.VI_CHANGE_EOL */
	"vi-change-whole-line", /* jdk/internal/org/jline/reader/LineReader.VI_CHANGE_WHOLE_LINE */
	"vi-cmd-mode", /* jdk/internal/org/jline/reader/LineReader.VI_CMD_MODE */
	"vi-delete", /* jdk/internal/org/jline/reader/LineReader.VI_DELETE */
	"vi-delete-char", /* jdk/internal/org/jline/reader/LineReader.VI_DELETE_CHAR */
	"vi-digit-or-beginning-of-line", /* jdk/internal/org/jline/reader/LineReader.VI_DIGIT_OR_BEGINNING_OF_LINE */
	"vi-down-line-or-history", /* jdk/internal/org/jline/reader/LineReader.VI_DOWN_LINE_OR_HISTORY */
	"vi-end-of-line", /* jdk/internal/org/jline/reader/LineReader.VI_END_OF_LINE */
	"vi-fetch-history", /* jdk/internal/org/jline/reader/LineReader.VI_FETCH_HISTORY */
	"vi-find-next-char", /* jdk/internal/org/jline/reader/LineReader.VI_FIND_NEXT_CHAR */
	"vi-find-next-char-skip", /* jdk/internal/org/jline/reader/LineReader.VI_FIND_NEXT_CHAR_SKIP */
	"vi-find-prev-char", /* jdk/internal/org/jline/reader/LineReader.VI_FIND_PREV_CHAR */
	"vi-find-prev-char-skip", /* jdk/internal/org/jline/reader/LineReader.VI_FIND_PREV_CHAR_SKIP */
	"vi-first-non-blank", /* jdk/internal/org/jline/reader/LineReader.VI_FIRST_NON_BLANK */
	"vi-forward-blank-word", /* jdk/internal/org/jline/reader/LineReader.VI_FORWARD_BLANK_WORD */
	"vi-forward-blank-word-end", /* jdk/internal/org/jline/reader/LineReader.VI_FORWARD_BLANK_WORD_END */
	"vi-forward-char", /* jdk/internal/org/jline/reader/LineReader.VI_FORWARD_CHAR */
	"vi-forward-word", /* jdk/internal/org/jline/reader/LineReader.VI_FORWARD_WORD */
	"vi-forward-word-end", /* jdk/internal/org/jline/reader/LineReader.VI_FORWARD_WORD_END */
	"vi-goto-column", /* jdk/internal/org/jline/reader/LineReader.VI_GOTO_COLUMN */
	"vi-history-search-backward", /* jdk/internal/org/jline/reader/LineReader.VI_HISTORY_SEARCH_BACKWARD */
	"vi-history-search-forward", /* jdk/internal/org/jline/reader/LineReader.VI_HISTORY_SEARCH_FORWARD */
	"vi-insert", /* jdk/internal/org/jline/reader/LineReader.VI_INSERT */
	"vi-insert-bol", /* jdk/internal/org/jline/reader/LineReader.VI_INSERT_BOL */
	"vi-insert-comment", /* jdk/internal/org/jline/reader/LineReader.VI_INSERT_COMMENT */
	"vi-join", /* jdk/internal/org/jline/reader/LineReader.VI_JOIN */
	"vi-kill-eol", /* jdk/internal/org/jline/reader/LineReader.VI_KILL_EOL */
	"vi-kill-line", /* jdk/internal/org/jline/reader/LineReader.VI_KILL_LINE */
	"vi-match-bracket", /* jdk/internal/org/jline/reader/LineReader.VI_MATCH_BRACKET */
	"vi-open-line-above", /* jdk/internal/org/jline/reader/LineReader.VI_OPEN_LINE_ABOVE */
	"vi-open-line-below", /* jdk/internal/org/jline/reader/LineReader.VI_OPEN_LINE_BELOW */
	"vi-oper-swap-case", /* jdk/internal/org/jline/reader/LineReader.VI_OPER_SWAP_CASE */
	"vi-put-after", /* jdk/internal/org/jline/reader/LineReader.VI_PUT_AFTER */
	"vi-put-before", /* jdk/internal/org/jline/reader/LineReader.VI_PUT_BEFORE */
	"vi-quoted-insert", /* jdk/internal/org/jline/reader/LineReader.VI_QUOTED_INSERT */
	"vi-repeat-change", /* jdk/internal/org/jline/reader/LineReader.VI_REPEAT_CHANGE */
	"vi-repeat-find", /* jdk/internal/org/jline/reader/LineReader.VI_REPEAT_FIND */
	"vi-repeat-search", /* jdk/internal/org/jline/reader/LineReader.VI_REPEAT_SEARCH */
	"vi-replace", /* jdk/internal/org/jline/reader/LineReader.VI_REPLACE */
	"vi-replace-chars", /* jdk/internal/org/jline/reader/LineReader.VI_REPLACE_CHARS */
	"vi-rev-repeat-find", /* jdk/internal/org/jline/reader/LineReader.VI_REV_REPEAT_FIND */
	"vi-rev-repeat-search", /* jdk/internal/org/jline/reader/LineReader.VI_REV_REPEAT_SEARCH */
	"vi-set-buffer", /* jdk/internal/org/jline/reader/LineReader.VI_SET_BUFFER */
	"vi-substitute", /* jdk/internal/org/jline/reader/LineReader.VI_SUBSTITUTE */
	"vi-swap-case", /* jdk/internal/org/jline/reader/LineReader.VI_SWAP_CASE */
	"vi-undo-change", /* jdk/internal/org/jline/reader/LineReader.VI_UNDO_CHANGE */
	"vi-up-line-or-history", /* jdk/internal/org/jline/reader/LineReader.VI_UP_LINE_OR_HISTORY */
	"vi-yank", /* jdk/internal/org/jline/reader/LineReader.VI_YANK */
	"vi-yank-eol", /* jdk/internal/org/jline/reader/LineReader.VI_YANK_EOL */
	"vi-yank-whole-line", /* jdk/internal/org/jline/reader/LineReader.VI_YANK_WHOLE_LINE */
	"visual-line-mode", /* jdk/internal/org/jline/reader/LineReader.VISUAL_LINE_MODE */
	"visual-mode", /* jdk/internal/org/jline/reader/LineReader.VISUAL_MODE */
	"what-cursor-position", /* jdk/internal/org/jline/reader/LineReader.WHAT_CURSOR_POSITION */
	"yank", /* jdk/internal/org/jline/reader/LineReader.YANK */
	"yank-pop", /* jdk/internal/org/jline/reader/LineReader.YANK_POP */
	"mouse", /* jdk/internal/org/jline/reader/LineReader.MOUSE */
	"terminal-focus-in", /* jdk/internal/org/jline/reader/LineReader.FOCUS_IN */
	"terminal-focus-out", /* jdk/internal/org/jline/reader/LineReader.FOCUS_OUT */
	"begin-paste", /* jdk/internal/org/jline/reader/LineReader.BEGIN_PASTE */
	"vicmd", /* jdk/internal/org/jline/reader/LineReader.VICMD */
	"viins", /* jdk/internal/org/jline/reader/LineReader.VIINS */
	"viopp", /* jdk/internal/org/jline/reader/LineReader.VIOPP */
	"visual", /* jdk/internal/org/jline/reader/LineReader.VISUAL */
	"main", /* jdk/internal/org/jline/reader/LineReader.MAIN */
	"emacs", /* jdk/internal/org/jline/reader/LineReader.EMACS */
	".safe", /* jdk/internal/org/jline/reader/LineReader.SAFE */
	"dumb", /* jdk/internal/org/jline/reader/LineReader.DUMB */
	"menu", /* jdk/internal/org/jline/reader/LineReader.MENU */
	"bind-tty-special-chars", /* jdk/internal/org/jline/reader/LineReader.BIND_TTY_SPECIAL_CHARS */
	"comment-begin", /* jdk/internal/org/jline/reader/LineReader.COMMENT_BEGIN */
	"bell-style", /* jdk/internal/org/jline/reader/LineReader.BELL_STYLE */
	"prefer-visible-bell", /* jdk/internal/org/jline/reader/LineReader.PREFER_VISIBLE_BELL */
	"list-max", /* jdk/internal/org/jline/reader/LineReader.LIST_MAX */
	"menu-list-max", /* jdk/internal/org/jline/reader/LineReader.MENU_LIST_MAX */
	"disable-history", /* jdk/internal/org/jline/reader/LineReader.DISABLE_HISTORY */
	"disable-completion", /* jdk/internal/org/jline/reader/LineReader.DISABLE_COMPLETION */
	"editing-mode", /* jdk/internal/org/jline/reader/LineReader.EDITING_MODE */
	"keymap", /* jdk/internal/org/jline/reader/LineReader.KEYMAP */
	"blink-matching-paren", /* jdk/internal/org/jline/reader/LineReader.BLINK_MATCHING_PAREN */
	"WORDCHARS", /* jdk/internal/org/jline/reader/LineReader.WORDCHARS */
	"REMOVE_SUFFIX_CHARS", /* jdk/internal/org/jline/reader/LineReader.REMOVE_SUFFIX_CHARS */
	"search-terminators", /* jdk/internal/org/jline/reader/LineReader.SEARCH_TERMINATORS */
	"errors", /* jdk/internal/org/jline/reader/LineReader.ERRORS */
	"OTHERS_GROUP_NAME", /* jdk/internal/org/jline/reader/LineReader.OTHERS_GROUP_NAME */
	"ORIGINAL_GROUP_NAME", /* jdk/internal/org/jline/reader/LineReader.ORIGINAL_GROUP_NAME */
	"COMPLETION_STYLE_GROUP", /* jdk/internal/org/jline/reader/LineReader.COMPLETION_STYLE_GROUP */
	"COMPLETION_STYLE_LIST_GROUP", /* jdk/internal/org/jline/reader/LineReader.COMPLETION_STYLE_LIST_GROUP */
	"COMPLETION_STYLE_SELECTION", /* jdk/internal/org/jline/reader/LineReader.COMPLETION_STYLE_SELECTION */
	"COMPLETION_STYLE_LIST_SELECTION", /* jdk/internal/org/jline/reader/LineReader.COMPLETION_STYLE_LIST_SELECTION */
	"COMPLETION_STYLE_DESCRIPTION", /* jdk/internal/org/jline/reader/LineReader.COMPLETION_STYLE_DESCRIPTION */
	"COMPLETION_STYLE_LIST_DESCRIPTION", /* jdk/internal/org/jline/reader/LineReader.COMPLETION_STYLE_LIST_DESCRIPTION */
	"COMPLETION_STYLE_STARTING", /* jdk/internal/org/jline/reader/LineReader.COMPLETION_STYLE_STARTING */
	"COMPLETION_STYLE_LIST_STARTING", /* jdk/internal/org/jline/reader/LineReader.COMPLETION_STYLE_LIST_STARTING */
	"COMPLETION_STYLE_BACKGROUND", /* jdk/internal/org/jline/reader/LineReader.COMPLETION_STYLE_BACKGROUND */
	"COMPLETION_STYLE_LIST_BACKGROUND", /* jdk/internal/org/jline/reader/LineReader.COMPLETION_STYLE_LIST_BACKGROUND */
	"secondary-prompt-pattern", /* jdk/internal/org/jline/reader/LineReader.SECONDARY_PROMPT_PATTERN */
	"line-offset", /* jdk/internal/org/jline/reader/LineReader.LINE_OFFSET */
	"ambiguous-binding", /* jdk/internal/org/jline/reader/LineReader.AMBIGUOUS_BINDING */
	"history-ignore", /* jdk/internal/org/jline/reader/LineReader.HISTORY_IGNORE */
	"history-file", /* jdk/internal/org/jline/reader/LineReader.HISTORY_FILE */
	"history-size", /* jdk/internal/org/jline/reader/LineReader.HISTORY_SIZE */
	"history-file-size", /* jdk/internal/org/jline/reader/LineReader.HISTORY_FILE_SIZE */
	"indentation", /* jdk/internal/org/jline/reader/LineReader.INDENTATION */
	"features-max-buffer-size", /* jdk/internal/org/jline/reader/LineReader.FEATURES_MAX_BUFFER_SIZE */
	"suggestions-min-buffer-size", /* jdk/internal/org/jline/reader/LineReader.SUGGESTIONS_MIN_BUFFER_SIZE */
	"max-repeat-count", /* jdk/internal/org/jline/reader/LineReader.MAX_REPEAT_COUNT */
	"tab-width", /* jdk/internal/org/jline/reader/LineReader.TAB_WIDTH */
	"input-rc-file-name", /* jdk/internal/org/jline/reader/LineReader.INPUT_RC_FILE_NAME */
	"system-property-prefix", /* jdk/internal/org/jline/reader/LineReader.SYSTEM_PROPERTY_PREFIX */
	"[a-zA-Z_]+[a-zA-Z0-9_-]*", /* jdk/internal/org/jline/reader/Parser.REGEX_VARIABLE */
	"[:]?[a-zA-Z]+[a-zA-Z0-9_-]*", /* jdk/internal/org/jline/reader/Parser.REGEX_COMMAND */
	"connectionState", /* com/sun/tools/jconsole/JConsoleContext.CONNECTION_STATE_PROPERTY */
};
static const int jc_tool_string_count = 268;

#endif

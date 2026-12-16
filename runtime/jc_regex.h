#ifndef JC_REGEX_H
#define JC_REGEX_H

#include <stdint.h>

int64_t jc_pattern_compile(int64_t pat);
int64_t jc_pattern_compile_flags(int64_t pat, int32_t flags);
int64_t jc_pattern_matcher(int64_t pat, int64_t seq);
int64_t jc_pattern_source(int64_t pat);
int32_t jc_pattern_flags(int64_t pat);
int32_t jc_pattern_matches(int64_t pat, int64_t seq);
int64_t jc_pattern_quote(int64_t s);
int64_t jc_quote_replacement(int64_t s);
int64_t jc_pattern_split(int64_t pat, int64_t seq);
int64_t jc_pattern_split_limit(int64_t pat, int64_t seq, int32_t limit);

int32_t jc_matcher_matches(int64_t m);
int32_t jc_matcher_lookingAt(int64_t m);
int32_t jc_matcher_find(int64_t m);
int32_t jc_matcher_find_from(int64_t m, int32_t from);
int64_t jc_matcher_group(int64_t m);
int64_t jc_matcher_group_i(int64_t m, int32_t i);
int64_t jc_matcher_group_name(int64_t m, int64_t name);
int32_t jc_matcher_groupCount(int64_t m);
int32_t jc_matcher_start(int64_t m);
int32_t jc_matcher_end(int64_t m);
int32_t jc_matcher_start_i(int64_t m, int32_t i);
int32_t jc_matcher_end_i(int64_t m, int32_t i);
int32_t jc_matcher_start_name(int64_t m, int64_t name);
int32_t jc_matcher_end_name(int64_t m, int64_t name);
int64_t jc_matcher_pattern(int64_t m);
void jc_matcher_reset(int64_t m);
void jc_matcher_reset_seq(int64_t m, int64_t seq);
int64_t jc_matcher_replaceAll(int64_t m, int64_t repl);
int64_t jc_matcher_replaceFirst(int64_t m, int64_t repl);

int32_t jc_string_matches(int64_t s, int64_t pat);
int64_t jc_string_replaceAll(int64_t s, int64_t pat, int64_t repl);
int64_t jc_string_replaceFirst(int64_t s, int64_t pat, int64_t repl);
int64_t jc_string_split(int64_t s, int64_t pat);
int64_t jc_string_split_limit(int64_t s, int64_t pat, int32_t limit);

#endif

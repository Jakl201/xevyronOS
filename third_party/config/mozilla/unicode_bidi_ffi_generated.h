/* The C++ side of intl/bidi/rust/unicode-bidi-ffi of Firefox, which is written in Rust. Mozilla's build makes this header with the program cbindgen;
   this one is written by hand for tools/mozilla.py and has to follow the source when the version changes. */
#ifndef mozilla_intl_unicode_bidi_ffi_generated_h
#define mozilla_intl_unicode_bidi_ffi_generated_h

#include <stddef.h>
#include <stdint.h>

namespace mozilla::intl::ffi {
struct UnicodeBidi;
using Level = uint8_t;
struct LevelRun {
  uint32_t start;
  uint32_t length;
  uint8_t level;
};

extern "C" {
UnicodeBidi* bidi_new(const uint16_t* text, uintptr_t length, uint8_t level);
void bidi_destroy(UnicodeBidi* bidi);
int32_t bidi_get_length(const UnicodeBidi* bidi);
int8_t bidi_get_direction(const UnicodeBidi* bidi);
uint8_t bidi_get_paragraph_level(const UnicodeBidi* bidi);
int32_t bidi_count_runs(UnicodeBidi* bidi);
const Level* bidi_get_levels(UnicodeBidi* bidi);
LevelRun bidi_get_visual_run(UnicodeBidi* bidi, uint32_t run_index);
void bidi_reorder_visual(const uint8_t* levels, uintptr_t length, int32_t* index_map);
int8_t bidi_get_base_direction(const uint16_t* text, uintptr_t length, bool first_paragraph);
}
}  // namespace mozilla::intl::ffi

#endif

/* The C++ side of js/src/builtin/intl/locale_glue of Firefox, which is written in Rust. Mozilla's build makes this header with the program cbindgen;
   this one is written by hand for tools/mozilla.py and has to follow the source when the version changes. */
#ifndef js_builtin_intl_glue_Locale_h
#define js_builtin_intl_glue_Locale_h

#include <stddef.h>
#include <stdint.h>

namespace js::intl {
enum class TextDirection : uint8_t { Unknown = 0, LeftToRight = 1, RightToLeft = 2 };

extern "C" TextDirection locale_text_direction_of(const char* languageId, size_t languageIdLen);
}  // namespace js::intl

#endif

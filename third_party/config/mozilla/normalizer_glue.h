/* The C++ side of js/src/builtin/normalizer_glue of Firefox, which is written in Rust. Mozilla's build makes this header with the program cbindgen;
   this one is written by hand for tools/mozilla.py and has to follow the source when the version changes. */
#ifndef js_normalizer_glue_h
#define js_normalizer_glue_h

#include <stddef.h>
#include <stdint.h>

struct JSContext;
struct JSLinearString;

enum class NormalizationForm { NFC = 0, NFKC = 1, NFD = 2, NFKD = 3 };

extern "C" {
JSLinearString* js_normalize(JSContext* cx, NormalizationForm form, JSLinearString* in_string, bool latin1);
bool js_normalize_utf16(NormalizationForm form, const uint16_t* ptr, uintptr_t len, void* buffer);
bool js_normalize_latin1(NormalizationForm form, const uint8_t* ptr, uintptr_t len, void* buffer);
uint32_t mozilla_canonical_composition(uint32_t a, uint32_t b);
uint8_t mozilla_canonical_combining_class(uint32_t c);
}

#endif

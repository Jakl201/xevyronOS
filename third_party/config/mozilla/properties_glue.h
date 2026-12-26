/* The C++ side of js/src/irregexp/properties_glue of Firefox, which is written in Rust. Mozilla's build makes this header with the program cbindgen;
   this one is written by hand for tools/mozilla.py and has to follow the source when the version changes. */
#ifndef js_properties_glue_h
#define js_properties_glue_h

#include <stddef.h>
#include <stdint.h>

extern "C" bool mozilla_properties_glue_add_property_ranges(void* list, void* zone, const char* name, bool negate, bool needs_case_folding);

#endif

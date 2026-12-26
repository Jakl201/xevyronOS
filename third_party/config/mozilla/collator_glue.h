/* The C++ side of js/src/builtin/intl/collator_glue of Firefox, which is written in Rust. Mozilla's build makes this header with the program cbindgen;
   this one is written by hand for tools/mozilla.py and has to follow the source when the version changes. */
#ifndef mozilla_intl_collator_glue_h
#define mozilla_intl_collator_glue_h

#include <stddef.h>
#include <stdint.h>
#include "mozilla/intl/CollatorForwards.h"

namespace mozilla::intl {
enum class CollatorSensitivity : uint8_t { Variant = 0, Case = 1, Accent = 2, Base = 3 };
enum class CollatorCaseFirst : uint8_t { Locale = 0, Upper = 1, Lower = 2, False = 3 };
enum class CollatorIgnorePunctuation : uint8_t { Locale = 0, On = 1, Off = 2 };
enum class CollatorNumeric : uint8_t { Locale = 0, On = 1, Off = 2 };
struct CollatorOptions {
  CollatorSensitivity sensitivity;
  CollatorCaseFirst caseFirst;
  CollatorIgnorePunctuation ignorePunctuation;
  CollatorNumeric numeric;
};

extern "C" {
Collator* mozilla_collator_glue_collator_try_new(const char* aLocale, uintptr_t aLocaleLen, CollatorOptions aOptions);
void mozilla_collator_glue_collator_free(Collator* aCollator);
CollatorOptions mozilla_collator_glue_collator_resolved_options(const Collator* aCollator);
int32_t mozilla_collator_glue_collator_compare_utf16(const Collator* aCollator, const uint16_t* aLeft, uintptr_t aLeftLen, const uint16_t* aRight, uintptr_t aRightLen);
int32_t mozilla_collator_glue_collator_compare_latin1(const Collator* aCollator, const uint8_t* aLeft, uintptr_t aLeftLen, const uint8_t* aRight, uintptr_t aRightLen);
int32_t mozilla_collator_glue_collator_compare_latin1_utf16(const Collator* aCollator, const uint8_t* aLeft, uintptr_t aLeftLen, const uint16_t* aRight, uintptr_t aRightLen);
bool mozilla_collator_glue_is_supported_collation(const uint8_t* aLocale, uintptr_t aLocaleLen, const uint8_t* aCollation, uintptr_t aCollationLen);
CollatorLocaleList* mozilla_collator_glue_locale_list_new();
const char* mozilla_collator_glue_locale_list_item(CollatorLocaleList* aList, uintptr_t aIndex, uintptr_t* aLen);
uintptr_t mozilla_collator_glue_locale_list_len(CollatorLocaleList* aList);
void mozilla_collator_glue_locale_list_free(CollatorLocaleList* aList);
CollationList* mozilla_collator_glue_collation_list_new();
const char* mozilla_collator_glue_collation_list_item(CollationList* aList, uintptr_t aIndex, uintptr_t* aLen);
uintptr_t mozilla_collator_glue_collation_list_len(CollationList* aList);
void mozilla_collator_glue_collation_list_free(CollationList* aList);
}
}  // namespace mozilla::intl

#endif

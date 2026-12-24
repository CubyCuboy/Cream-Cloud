#pragma once
#include <stdbool.h>
/* UI-only text catalog. Never translate storage paths, peer identifiers, or wire values. */
typedef enum { CC_LANG_SYSTEM=0, CC_LANG_ENGLISH=1, CC_LANG_SPANISH=2 } CcLanguageMode;
void cc_language_init(const char *mount);
CcLanguageMode cc_language_mode(void);
bool cc_language_english(void);
bool cc_language_set(CcLanguageMode mode);
bool cc_language_cycle(void);
const char *cc_language_caption(void);
/* Explicit numeric IDs are stable across catalogue order and locale changes. */
typedef enum {
    CC_TX_EMPTY=0,
#define CC_ITEM(id, number, es, en) id=number,
#include "localization_catalog.inc"
#undef CC_ITEM
    CC_TX_COUNT=3200
} CcTextId;
/* Direct indexed lookup for every built-in presentation string. */
const char *cc_text(CcTextId id);
/* Endonyms and invitations on the language chooser keep their own language. */
const char *cc_text_in(CcTextId id,CcLanguageMode locale);
CcLanguageMode cc_system_language(void);
bool cc_system_language_supported(void);
/* Canonical label for the shortcut semantic parser, not a translated display. */
const char *cc_source(CcTextId id);
/* Only for externally provided/historical status strings; unknowns pass through. */
const char *cc_tr(const char *spanish);

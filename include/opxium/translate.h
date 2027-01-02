#ifndef OPXIUM_TRANSLATE_H
#define OPXIUM_TRANSLATE_H

#include <stdbool.h>

// The words of a game in more than one language. Each language is a file in assets/lang/ that
// gives the text for each key, and the code asks for keys:
//
//   // assets/lang/fr.json
//   { "menu.play": "Jouer", "coins": "{0} pièces sur {1}" }
//
//   opx_language(engine, "fr");
//   opx_ui_button(opx_tr("menu.play"));                 // Jouer
//   opx_ui_text("%s", opx_trf("coins", "3", "10"));     // 3 pièces sur 10
//
// A key the language does not have gives the text of the language loaded before it as a fallback
// (load "en" first, then the player's), and then the key itself, so nothing is ever blank.

struct OpxiumEngine;

// assets/lang/<language>.json, over what is loaded. False if it cannot be read.
bool opx_language(struct OpxiumEngine* engine, const char* language);
bool opx_language_file(const char* path);
// Text from JSON in memory, for tests and for languages made in code
bool opx_language_text(const char* json);
void opx_language_set(const char* key, const char* text);
const char* opx_language_name(void);   // the last one loaded, "" before any
void opx_language_clear(void);

// The text for a key
const char* opx_tr(const char* key);
// The same with {0}, {1}, ... replaced by the words given (up to ten; a {n} with no word given is
// left empty). Valid until four more calls have been made.
#define opx_trf(...) opx_trf_(__VA_ARGS__, (const char*)0)
const char* opx_trf_(const char* key, ...);   // the words end with NULL
bool        opx_tr_has(const char* key);

// For a number of things. The key has a text for each form the language has:
//   "wolves": { "one": "{0} wolf", "other": "{0} wolves" }              in English
//   "wolves": { "one": "{0} волк", "few": "{0} волка", "many": "{0} волков" }
//   opx_trn("wolves", n)           {0} is the number, {1} and on the words given after it
// Forms: zero, one, two, few, many, other, as Unicode's CLDR names them. One that is missing is taken from
// other, then from any there is. Languages it has no rule for have one and other, as English.
#define opx_trn(...) opx_trn_(__VA_ARGS__, (const char*)0)
const char* opx_trn_(const char* key, int n, ...);
const char* opx_plural_form(const char* language, int n);   // "one", "few"..., for "pl" or "pt-BR"

#endif

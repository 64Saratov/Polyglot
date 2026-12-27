Scriptname TranslationFramework Hidden
{In-Game Translation Framework - Papyrus API. Soft dependency: check Game.GetModByName / SKSE.GetPluginVersion("TranslationFramework") > 0 first.
 Language changes arrive as ModEvent "TF_LanguageChanged" (strArg = mod name) - RegisterForModEvent("TF_LanguageChanged", "OnTFLanguage").}

; announce your mod; restartParts: what changes only after a restart, e.g. "MCM page" ("" = everything live)
bool Function Register(string modName, string displayName, string restartParts = "") global native
; the translation from the framework's file for this mod, or "" (then use your own text / English)
string Function Translate(string modName, string english) global native
; the language in effect for this mod: a code like "GERMAN", "ENGLISH", or "OFF" (master switch off)
string Function GetLanguage(string modName) global native
; set a mod's language: "AUTO", "ENGLISH" or a code; modName "" = all mods
bool Function SetLanguage(string modName, string setting) global native
bool Function IsEnabled() global native
Function SetEnabled(bool on) global native

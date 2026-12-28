Scriptname Polyglot Hidden
{Polyglot - In-Game Translation Framework - Papyrus API. Soft dependency: check Game.GetModByName / SKSE.GetPluginVersion("Polyglot") > 0 first.
 Language changes arrive as ModEvent "Polyglot_LanguageChanged" (strArg = mod name) - RegisterForModEvent("Polyglot_LanguageChanged", "OnTFLanguage").}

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

; ---- for language menus in Papyrus (1.0.1+) ----
; internal names of all mods that registered or brought translation files
string[] Function GetMods() global native
; the name shown for a mod ("... (not running)" if it brought files but did not register)
string Function GetDisplayName(string modName) global native
; the setting for a mod: "AUTO", "ENGLISH" or a code; modName "" = the setting for all mods
string Function GetSetting(string modName) global native
; language codes with a translation file for this mod; modName "" = any mod
string[] Function GetLanguages(string modName) global native
; the name of a language in that language ("Deutsch" for "GERMAN")
string Function GetLanguageName(string code) global native
; "Restart required for: My Mod (MCM page)" after a switch, else ""
string Function GetRestartNote() global native
Function ClearRestartNote() global native
; read the translation files again
Function ReloadFiles() global native

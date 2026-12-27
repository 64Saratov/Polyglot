#pragma once
#include "TranslationFrameworkAPI.h"

// In-Game Translation Framework core: translation files, settings, the language in effect per mod, the C++ API.
namespace TF
{
	struct LangView
	{
		std::string code, name;  // "GERMAN", "Deutsch"
	};
	struct ModView
	{
		std::string name, display, setting, effective, restart, note, by;
		bool        registered = false, ownSetting = false;
		size_t      count = 0;  // entries in the table in effect
		std::vector<LangView> langs;
	};

	void Init();          // SKSEPluginLoad: main thread, settings
	void OnDataLoaded();  // CJK detection, languages in effect again
	void OnGameLoaded();  // first load / new game: CJK detection once more (names of mods that load late)

	TranslationFramework::IV1* Api();

	// for the menu and Papyrus (any thread)
	std::vector<ModView>  Mods();
	std::vector<LangView> AllLanguages();
	std::string           DefaultSetting();
	std::string           LanguageName(const std::string& code);
	bool                  Enabled();
	void                  SetEnabled(bool on);
	bool                  SetLanguage(const char* mod, const char* setting);
	void                  Reload();  // read the translation files again
	std::string           RestartNote();  // "Restart required for: A (MCM page), B (...)" after a switch, else ""
	void                  ClearRestartNote();
	bool                  RegisterScript(const std::string& mod, const std::string& display, const std::string& restart);
}

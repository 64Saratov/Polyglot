// Example client of the In-Game Translation Framework - the smallest useful mod. MIT License, copy freely.
// What it shows:
//   1. soft dependency: TranslationFramework::Get() at kPostLoad; nullptr = framework missing -> plain English
//   2. Register with what needs a restart, and a callback that reloads texts on the main thread
//   3. lookup order: own/external translation -> framework -> English
//   4. a {name} placeholder filled in after translating, and a gender choice {his|her}
// Log: My Games\Skyrim Special Edition\SKSE\TFExample.log
#include "TranslationFrameworkAPI.h"

namespace
{
	constexpr const char* kMod = "TFExample";
	TranslationFramework::IV1* g_tf = nullptr;

	// 1) your own / external translation would be checked here first (e.g. a translation.json your mod always had)
	const char* OwnTranslation(const char*) { return nullptr; }

	// lookup order of the spec: own/external -> framework -> English
	std::string T(const char* english)
	{
		if (auto own = OwnTranslation(english)) return own;
		if (g_tf)
			if (auto t = g_tf->Translate(kMod, english)) return t;
		return english;
	}

	std::string Fill(std::string s, const std::string& key, const std::string& value)
	{
		for (size_t p; (p = s.find(key)) != std::string::npos;) s.replace(p, key.size(), value);
		return s;
	}
	std::string Gender(std::string s, bool female)  // {male|female} -> one of them
	{
		for (size_t a; (a = s.find('{')) != std::string::npos;) {
			auto b = s.find('}', a), bar = s.find('|', a);
			if (b == std::string::npos || bar == std::string::npos || bar > b) break;
			s.replace(a, b - a + 1, female ? s.substr(bar + 1, b - bar - 1) : s.substr(a + 1, bar - a - 1));
		}
		return s;
	}

	void ShowTexts(const char* why)
	{
		logger::info("--- texts ({}) - language {} ---", why, g_tf ? g_tf->GetLanguage(kMod) : "no framework");
		logger::info("{}", T("Hello from the example mod!"));
		logger::info("{}", Fill(T("Welcome back, {name}."), "{name}", "Dragonborn"));
		logger::info("{}", Gender(T("The guard lowers {his|her} spear."), true));
		logger::info("{}", T("This text has no translation."));
	}

	// 2) main thread: once right after Register, then on every change (also OFF and back on)
	void OnLanguage(const char*, const char* language, void*)
	{
		logger::info("language callback: {}", language);
		ShowTexts("callback");
	}

	void OnMessage(SKSE::MessagingInterface::Message* m)
	{
		if (m->type == SKSE::MessagingInterface::kPostLoad) {
			g_tf = TranslationFramework::Get();
			if (!g_tf) {
				logger::info("Translation Framework not installed: English only");
				ShowTexts("no framework");
				return;
			}
			g_tf->Register(kMod, "Example Mod", "plugin texts", OnLanguage, nullptr);
		}
	}
}

SKSEPluginLoad(const SKSE::LoadInterface* skse)
{
	SKSE::Init(skse);
	if (auto path = SKSE::log::log_directory()) {
		auto sink = std::make_shared<spdlog::sinks::basic_file_sink_mt>((*path / "TFExample.log").string(), true);
		auto log = std::make_shared<spdlog::logger>("TFExample", sink);
		log->set_pattern("[%H:%M:%S.%e] %v");
		log->flush_on(spdlog::level::info);
		spdlog::set_default_logger(log);
	}
	SKSE::GetMessagingInterface()->RegisterListener(OnMessage);
	return true;
}

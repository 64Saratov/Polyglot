// Polyglot - In-Game Translation Framework: SKSE entry, API hand-out (SKSE message 'PGRQ'), Papyrus functions, F1 menu.
// Log: My Games\Skyrim Special Edition\SKSE\Polyglot.log
#include "core.h"

#include "SKSEMenuFramework.h"

using namespace ImGuiMCP;

namespace
{
	// ---------- this menu's own texts: Polyglot registers itself as mod "Polyglot" (file Polyglot\Polyglot\<LANG>.txt) ----------
	constexpr const char* kSelf = "Polyglot";
	const char* T(const char* en)
	{
		auto t = TF::Api()->Translate(kSelf, en);
		return t && *t ? t : en;
	}
	// T() with {0} replaced
	std::string T(const char* en, const std::string& a0)
	{
		std::string s = T(en);
		if (auto p = s.find("{0}"); p != std::string::npos) s.replace(p, 3, a0);
		return s;
	}

	// ---------- API hand-out: Polyglot::Get() sends kRequest to us, we fill in the pointer ----------
	void OnAnyMessage(SKSE::MessagingInterface::Message* m)
	{
		if (!m || m->type != Polyglot::kRequest || !m->data || m->dataLen < sizeof(Polyglot::Request)) return;
		auto* r = static_cast<Polyglot::Request*>(m->data);
		if (r->version <= Polyglot::kVersion) r->result = TF::Api();
		logger::info("API version {} handed to {}{}", r->version, m->sender ? m->sender : "?", r->result ? "" : " (refused: too new)");
	}

	// ---------- Papyrus ----------
	bool PRegister(RE::StaticFunctionTag*, RE::BSFixedString mod, RE::BSFixedString display, RE::BSFixedString restart)
	{
		return TF::RegisterScript(mod.c_str(), display.c_str(), restart.c_str());
	}
	RE::BSFixedString PTranslate(RE::StaticFunctionTag*, RE::BSFixedString mod, RE::BSFixedString english)
	{
		auto t = TF::Api()->Translate(mod.c_str(), english.c_str());
		return t ? t : "";
	}
	RE::BSFixedString PGetLanguage(RE::StaticFunctionTag*, RE::BSFixedString mod) { return TF::Api()->GetLanguage(mod.c_str()); }
	bool PSetLanguage(RE::StaticFunctionTag*, RE::BSFixedString mod, RE::BSFixedString setting) { return TF::SetLanguage(mod.c_str(), setting.c_str()); }
	bool PIsEnabled(RE::StaticFunctionTag*) { return TF::Enabled(); }
	void PSetEnabled(RE::StaticFunctionTag*, bool on) { TF::SetEnabled(on); }
	// for menus in Papyrus (Polyglot's own MCM page: SE, AE and VR, where SKSE Menu Framework is missing)
	std::vector<RE::BSFixedString> PGetMods(RE::StaticFunctionTag*)
	{
		std::vector<RE::BSFixedString> r;
		for (auto& m : TF::Mods()) r.emplace_back(m.name);
		return r;
	}
	RE::BSFixedString PGetDisplayName(RE::StaticFunctionTag*, RE::BSFixedString mod)
	{
		for (auto& m : TF::Mods())
			if (_stricmp(m.name.c_str(), mod.c_str()) == 0) return m.registered ? m.display : m.display + " (not running)";
		return mod;
	}
	RE::BSFixedString PGetSetting(RE::StaticFunctionTag*, RE::BSFixedString mod)
	{
		if (mod.empty()) return TF::DefaultSetting();
		auto s = TF::Api()->GetSetting(mod.c_str());
		return s ? s : "AUTO";
	}
	std::vector<RE::BSFixedString> PGetLanguages(RE::StaticFunctionTag*, RE::BSFixedString mod)
	{
		std::vector<RE::BSFixedString> r;
		if (mod.empty()) {
			for (auto& l : TF::AllLanguages()) r.emplace_back(l.code);
			return r;
		}
		for (auto& m : TF::Mods())
			if (_stricmp(m.name.c_str(), mod.c_str()) == 0)
				for (auto& l : m.langs) r.emplace_back(l.code);
		return r;
	}
	RE::BSFixedString PGetLanguageName(RE::StaticFunctionTag*, RE::BSFixedString code) { return TF::LanguageName(code.c_str()); }
	RE::BSFixedString PGetRestartNote(RE::StaticFunctionTag*) { return TF::RestartNote(); }
	void PClearRestartNote(RE::StaticFunctionTag*) { TF::ClearRestartNote(); }
	void PReloadFiles(RE::StaticFunctionTag*) { TF::Reload(); }

	bool RegisterFuncs(RE::BSScript::IVirtualMachine* vm)
	{
		constexpr auto s = "Polyglot";
		vm->RegisterFunction("Register", s, PRegister);
		vm->RegisterFunction("Translate", s, PTranslate);
		vm->RegisterFunction("GetLanguage", s, PGetLanguage);
		vm->RegisterFunction("SetLanguage", s, PSetLanguage);
		vm->RegisterFunction("IsEnabled", s, PIsEnabled);
		vm->RegisterFunction("SetEnabled", s, PSetEnabled);
		vm->RegisterFunction("GetMods", s, PGetMods);
		vm->RegisterFunction("GetDisplayName", s, PGetDisplayName);
		vm->RegisterFunction("GetSetting", s, PGetSetting);
		vm->RegisterFunction("GetLanguages", s, PGetLanguages);
		vm->RegisterFunction("GetLanguageName", s, PGetLanguageName);
		vm->RegisterFunction("GetRestartNote", s, PGetRestartNote);
		vm->RegisterFunction("ClearRestartNote", s, PClearRestartNote);
		vm->RegisterFunction("ReloadFiles", s, PReloadFiles);
		return true;
	}

	// ---------- F1 menu (SKSE Menu Framework, render thread) ----------
	std::vector<TF::ModView>  g_view;
	std::vector<TF::LangView> g_all;
	std::string               g_default, g_note;
	bool                      g_enabled = true;
	int                       g_frames = 0;

	void Refresh()
	{
		g_view = TF::Mods();
		g_all = TF::AllLanguages();
		g_default = TF::DefaultSetting();
		g_enabled = TF::Enabled();
		g_note = TF::RestartNote();
	}

	std::string Shown(const std::string& code, const std::vector<TF::LangView>& langs)
	{
		if (code == "AUTO") return T("Automatic");
		if (code == "ENGLISH") return T("English");
		if (code == "OFF") return T("Off");
		for (auto& l : langs)
			if (l.code == code) return l.name == l.code ? l.code : std::format("{} ({})", l.name, l.code);
		return code;
	}

	// a combo with Automatic, English and the languages; returns the picked code or ""
	std::string LangCombo(const char* id, const std::string& setting, const std::vector<TF::LangView>& langs)
	{
		std::string pick;
		if (BeginCombo(id, Shown(setting, langs).c_str())) {
			if (Selectable(T("Automatic"), setting == "AUTO")) pick = "AUTO";
			if (Selectable(T("English"), setting == "ENGLISH")) pick = "ENGLISH";
			for (auto& l : langs) {
				auto label = Shown(l.code, langs);
				if (Selectable(label.c_str(), setting == l.code)) pick = l.code;
			}
			EndCombo();
		}
		return pick;
	}

	void __stdcall Render()
	{
		if (g_frames++ % 30 == 0) Refresh();  // twice a second is plenty; an action refreshes at once

		bool on = g_enabled;
		if (Checkbox(T("Translations by this framework"), &on)) {
			TF::SetEnabled(on);
			Refresh();
		}
		TextWrapped("%s", on ? T("On: every mod below shows the language picked here, if a translation file for it exists.")
		                     : T("Off: every mod works exactly as without this framework (English, or its own translation files)."));
		TextDisabled("%s", T("A translation a mod brings itself always wins. SkyUI MCM texts ($ keys), plugin (ESP) texts and voice files change only after a restart."));

		if (!g_note.empty()) {
			constexpr std::string_view pre = "Restart required for: ";
			auto note = g_note.starts_with(pre) ? T("Restart required for: {0}", g_note.substr(pre.size())) : g_note;
			TextColored(ImVec4(1.0f, 0.75f, 0.3f, 1.0f), "%s", note.c_str());
			if (SmallButton("OK##note")) {
				TF::ClearRestartNote();
				Refresh();
			}
		}

		SeparatorText(T("All mods"));
		if (auto p = LangCombo("##all", g_default, g_all); !p.empty()) {
			TF::SetLanguage(nullptr, p.c_str());
			Refresh();
		}
		SameLine();
		if (Button(T("Reload files"))) {
			TF::Reload();
			Refresh();
		}

		SeparatorText(T("Each mod"));
		if (g_view.empty()) {
			TextWrapped("%s", T("No mod has registered or brought translation files yet (Data\\SKSE\\Plugins\\Polyglot\\<Mod>\\)."));
			return;
		}
		if (BeginTable("mods", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
			TableSetupColumn(T("Mod"), 0, 1.2f);
			TableSetupColumn(T("Language"), 0, 1.0f);
			TableSetupColumn(T("Now"), 0, 1.6f);
			for (auto& m : g_view) {
				TableNextRow();
				TableSetColumnIndex(0);
				if (m.registered) Text("%s", m.display.c_str());
				else TextDisabled("%s", T("{0} (not running)", m.display).c_str());
				TableSetColumnIndex(1);
				PushID(m.name.c_str());
				if (auto p = LangCombo("##lang", m.setting, m.langs); !p.empty()) {
					TF::SetLanguage(m.name.c_str(), p.c_str());
					Refresh();
				}
				PopID();
				TableSetColumnIndex(2);
				auto now = Shown(m.effective, m.langs);
				if (m.count) now += T(", {0} texts", std::to_string(m.count));
				if (!m.by.empty()) now += T(" by {0}", m.by);
				if (m.langs.empty()) now += T(" - no translation files");
				Text("%s", now.c_str());
				if (!m.note.empty()) TextDisabled("%s", m.note.c_str());
			}
			EndTable();
		}
	}

	void __stdcall OnMenuEvent(SKSEMenuFramework::Model::EventType t)
	{
		if (t == SKSEMenuFramework::Model::kCloseMenu) TF::ClearRestartNote();
		else g_frames = 0;
	}

	// ---------- SKSE ----------
	void OnSkseMessage(SKSE::MessagingInterface::Message* m)
	{
		switch (m->type) {
		case SKSE::MessagingInterface::kDataLoaded:
			TF::OnDataLoaded();
			if (SKSEMenuFramework::IsInstalled()) {
				SKSEMenuFramework::SetSection("Polyglot");
				SKSEMenuFramework::AddSectionItem(T("Languages"), Render);  // fixed until the next start
				SKSEMenuFramework::AddEvent(OnMenuEvent, 0.0f);
				logger::info("menu: F1 > Polyglot");
			} else
				logger::warn("SKSE Menu Framework not installed: no in-game menu (the API and Papyrus still work)");
			break;
		case SKSE::MessagingInterface::kPostLoadGame:
		case SKSE::MessagingInterface::kNewGame:
			TF::OnGameLoaded();
			break;
		default:
			break;
		}
	}

	void SetupLog()
	{
		auto path = SKSE::log::log_directory();
		if (!path) return;
		*path /= "Polyglot.log";
		auto sink = std::make_shared<spdlog::sinks::basic_file_sink_mt>(path->string(), true);
		auto log = std::make_shared<spdlog::logger>("TF", sink);
		log->set_pattern("[%H:%M:%S.%e] [%l] %v");
		log->set_level(spdlog::level::info);
		log->flush_on(spdlog::level::info);
		spdlog::set_default_logger(log);
	}
}

namespace { std::atomic<bool> g_ready{ false }; }

// API hand-out for every plugin, whatever its load order: PolyglotAPI.h::Get() asks this export first.
// (SKSE delivers the kRequest message only from plugins loaded before Polyglot.dll.)
extern "C" __declspec(dllexport) void* Polyglot_GetInterface(std::uint32_t version)
{
	if (!g_ready || version > Polyglot::kVersion) return nullptr;
	return TF::Api();
}

SKSEPluginLoad(const SKSE::LoadInterface* skse)
{
	SKSE::Init(skse);
	SetupLog();
	logger::info("Polyglot - In-Game Translation Framework {} (API version {})", SKSE::PluginDeclaration::GetSingleton()->GetVersion().string("."), Polyglot::kVersion);
	TF::Init();
	g_ready = true;
	TF::Api()->Register(kSelf, "Polyglot (this menu)", "F1 menu item name", nullptr, nullptr);  // the menu reads its texts every frame
	auto msg = SKSE::GetMessagingInterface();
	msg->RegisterListener(OnSkseMessage);            // from SKSE
	msg->RegisterListener(nullptr, OnAnyMessage);    // API requests from any plugin
	SKSE::GetPapyrusInterface()->Register(RegisterFuncs);
	return true;
}

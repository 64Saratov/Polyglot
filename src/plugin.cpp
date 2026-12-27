// In-Game Translation Framework: SKSE entry, API hand-out (SKSE message 'TFRQ'), Papyrus functions, F1 menu.
// Log: My Games\Skyrim Special Edition\SKSE\TranslationFramework.log
#include "core.h"

#include "SKSEMenuFramework.h"

using namespace ImGuiMCP;

namespace
{
	// ---------- API hand-out: TranslationFramework::Get() sends kRequest to us, we fill in the pointer ----------
	void OnAnyMessage(SKSE::MessagingInterface::Message* m)
	{
		if (!m || m->type != TranslationFramework::kRequest || !m->data || m->dataLen < sizeof(TranslationFramework::Request)) return;
		auto* r = static_cast<TranslationFramework::Request*>(m->data);
		if (r->version <= TranslationFramework::kVersion) r->result = TF::Api();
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

	bool RegisterFuncs(RE::BSScript::IVirtualMachine* vm)
	{
		constexpr auto s = "TranslationFramework";
		vm->RegisterFunction("Register", s, PRegister);
		vm->RegisterFunction("Translate", s, PTranslate);
		vm->RegisterFunction("GetLanguage", s, PGetLanguage);
		vm->RegisterFunction("SetLanguage", s, PSetLanguage);
		vm->RegisterFunction("IsEnabled", s, PIsEnabled);
		vm->RegisterFunction("SetEnabled", s, PSetEnabled);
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
		if (code == "AUTO") return "Automatic";
		if (code == "ENGLISH") return "English";
		if (code == "OFF") return "Off";
		for (auto& l : langs)
			if (l.code == code) return l.name == l.code ? l.code : std::format("{} ({})", l.name, l.code);
		return code;
	}

	// a combo with Automatic, English and the languages; returns the picked code or ""
	std::string LangCombo(const char* id, const std::string& setting, const std::vector<TF::LangView>& langs)
	{
		std::string pick;
		if (BeginCombo(id, Shown(setting, langs).c_str())) {
			if (Selectable("Automatic", setting == "AUTO")) pick = "AUTO";
			if (Selectable("English", setting == "ENGLISH")) pick = "ENGLISH";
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
		if (Checkbox("Translations by this framework", &on)) {
			TF::SetEnabled(on);
			Refresh();
		}
		TextWrapped(on ? "On: every mod below shows the language picked here, if a translation file for it exists."
		               : "Off: every mod works exactly as without this framework (English, or its own translation files).");
		TextDisabled("A translation a mod brings itself always wins. SkyUI MCM texts ($ keys), plugin (ESP) texts and voice files change only after a restart.");

		if (!g_note.empty()) {
			TextColored(ImVec4(1.0f, 0.75f, 0.3f, 1.0f), "%s", g_note.c_str());
			if (SmallButton("OK##note")) {
				TF::ClearRestartNote();
				Refresh();
			}
		}

		SeparatorText("All mods");
		if (auto p = LangCombo("##all", g_default, g_all); !p.empty()) {
			TF::SetLanguage(nullptr, p.c_str());
			Refresh();
		}
		SameLine();
		if (Button("Reload files")) {
			TF::Reload();
			Refresh();
		}

		SeparatorText("Each mod");
		if (g_view.empty()) {
			TextWrapped("No mod has registered or brought translation files yet (Data\\SKSE\\Plugins\\TranslationFramework\\<Mod>\\).");
			return;
		}
		if (BeginTable("mods", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
			TableSetupColumn("Mod", 0, 1.2f);
			TableSetupColumn("Language", 0, 1.0f);
			TableSetupColumn("Now", 0, 1.6f);
			for (auto& m : g_view) {
				TableNextRow();
				TableSetColumnIndex(0);
				if (m.registered) Text("%s", m.display.c_str());
				else TextDisabled("%s (not running)", m.display.c_str());
				TableSetColumnIndex(1);
				PushID(m.name.c_str());
				if (auto p = LangCombo("##lang", m.setting, m.langs); !p.empty()) {
					TF::SetLanguage(m.name.c_str(), p.c_str());
					Refresh();
				}
				PopID();
				TableSetColumnIndex(2);
				auto now = Shown(m.effective, m.langs);
				if (m.count) now += std::format(", {} texts", m.count);
				if (!m.by.empty()) now += " by " + m.by;
				if (m.langs.empty()) now += " - no translation files";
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
				SKSEMenuFramework::SetSection("In-Game Translation Framework");
				SKSEMenuFramework::AddSectionItem("Languages", Render);
				SKSEMenuFramework::AddEvent(OnMenuEvent, 0.0f);
				logger::info("menu: F1 > In-Game Translation Framework");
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
		*path /= "TranslationFramework.log";
		auto sink = std::make_shared<spdlog::sinks::basic_file_sink_mt>(path->string(), true);
		auto log = std::make_shared<spdlog::logger>("TF", sink);
		log->set_pattern("[%H:%M:%S.%e] [%l] %v");
		log->set_level(spdlog::level::info);
		log->flush_on(spdlog::level::info);
		spdlog::set_default_logger(log);
	}
}

SKSEPluginLoad(const SKSE::LoadInterface* skse)
{
	SKSE::Init(skse);
	SetupLog();
	logger::info("In-Game Translation Framework {} (API version {})", SKSE::PluginDeclaration::GetSingleton()->GetVersion().string("."), TranslationFramework::kVersion);
	TF::Init();
	auto msg = SKSE::GetMessagingInterface();
	msg->RegisterListener(OnSkseMessage);            // from SKSE
	msg->RegisterListener(nullptr, OnAnyMessage);    // API requests from any plugin
	SKSE::GetPapyrusInterface()->Register(RegisterFuncs);
	return true;
}

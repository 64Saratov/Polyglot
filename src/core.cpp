// Polyglot - In-Game Translation Framework core. Spec: Skyrim-Slot\Translation-Framework-Spec.md
//
// Files   : Data\SKSE\Plugins\Polyglot\<Mod>\<LANG>.json|.txt (English -> translation; .txt wins)
// Settings: <My Games>\Skyrim Special Edition\SKSE\Polyglot\Settings.ini
// Threads : every API function locks g_lock briefly; callbacks and ModEvents always run on the main thread, never
//           under the lock. Loaded tables and returned strings are never freed (pointers stay valid all session).
#include "core.h"

#include <nlohmann/json.hpp>

#include <fstream>
#include <regex>
#include <set>
#include <thread>
#include <unordered_map>

namespace TF
{
	namespace
	{
		using namespace Polyglot;
		using json = nlohmann::json;

		constexpr const char* kAuto = "AUTO";
		constexpr const char* kEnglish = "ENGLISH";
		constexpr const char* kOff = "OFF";
		constexpr const char* kModEvent = "Polyglot_LanguageChanged";

		struct CaseLess
		{
			bool operator()(const std::string& a, const std::string& b) const { return _stricmp(a.c_str(), b.c_str()) < 0; }
		};

		struct Table
		{
			std::unordered_map<std::string, std::string> map;
			std::string json = "{}";
			std::string name, by;  // _name, _by
			size_t      dropped = 0;
		};

		struct Mod
		{
			std::string      name, display, restart, note;
			LanguageCallback cb = nullptr;
			void*            user = nullptr;
			bool             registered = false;
			std::map<std::string, const Table*> tables;  // code -> table
			std::string  effective = kEnglish;
			std::string  lastSetting;  // the setting the mod was last told about (a menu that shows it needs the change too)
			const Table* cur = nullptr;
		};

		std::mutex                         g_lock;
		std::map<std::string, Mod, CaseLess> g_mods;
		std::deque<std::unique_ptr<Table>> g_tables;  // never freed
		std::set<std::string>              g_pool;    // interned strings handed out, never freed
		bool                               g_enabled = true;
		std::string                        g_default = kAuto;
		std::map<std::string, std::string, CaseLess> g_modSetting;
		std::string                        g_cjk;
		bool                               g_scanned = false, g_gameLoaded = false;
		std::thread::id                    g_main;
		std::vector<std::string>           g_restart;  // "Heartbound (MCM page)"

		const char* Intern(const std::string& s) { return g_pool.insert(s).first->c_str(); }

		std::string Upper(std::string s)
		{
			for (auto& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
			return s;
		}
		std::string Trim(std::string s)
		{
			if (s.size() >= 3 && static_cast<unsigned char>(s[0]) == 0xEF && static_cast<unsigned char>(s[1]) == 0xBB && static_cast<unsigned char>(s[2]) == 0xBF) s.erase(0, 3);
			auto sp = [](char c) { return std::isspace(static_cast<unsigned char>(c)) != 0; };
			while (!s.empty() && sp(s.back())) s.pop_back();
			size_t i = 0;
			while (i < s.size() && sp(s[i])) ++i;
			return s.substr(i);
		}
		bool ValidName(const std::string& s)
		{
			if (s.empty() || s.size() > 64) return false;
			return std::all_of(s.begin(), s.end(), [](unsigned char c) { return std::isalnum(c) || c == '_' || c == '-'; });
		}
		// AUTO, ENGLISH or a code (letters, digits, _ and -); "" for anything else
		std::string NormalizeSetting(const char* s)
		{
			auto v = Upper(Trim(s ? s : ""));
			if (v.empty()) return kAuto;
			return ValidName(v) && v != kOff ? v : std::string();
		}

		std::filesystem::path Root() { return std::filesystem::path("Data") / "SKSE" / "Plugins" / "Polyglot"; }
		std::filesystem::path SettingsPath()
		{
			auto d = SKSE::log::log_directory();
			return (d ? *d : std::filesystem::path(".")) / "Polyglot" / "Settings.ini";
		}

		// ---------- settings ----------
		void LoadSettings()
		{
			std::ifstream f(SettingsPath());
			std::string   line, sec;
			while (std::getline(f, line)) {
				if (auto c = line.find(';'); c != std::string::npos) line.erase(c);
				line = Trim(line);
				if (line.empty()) continue;
				if (line.front() == '[') {
					sec = Upper(line.substr(1, line.find(']') - 1));
					continue;
				}
				auto eq = line.find('=');
				if (eq == std::string::npos) continue;
				auto k = Trim(line.substr(0, eq)), v = Trim(line.substr(eq + 1));
				if (sec == "GENERAL" && _stricmp(k.c_str(), "Enabled") == 0) g_enabled = v != "0" && _stricmp(v.c_str(), "false") != 0;
				else if (sec == "GENERAL" && _stricmp(k.c_str(), "Default") == 0) {
					if (auto n = NormalizeSetting(v.c_str()); !n.empty()) g_default = n;
				} else if (sec == "MODS" && ValidName(k)) {
					if (auto n = NormalizeSetting(v.c_str()); !n.empty()) g_modSetting[k] = n;
				}
			}
			logger::info("settings: enabled {}, default {}, {} mod choice(s)", g_enabled, g_default, g_modSetting.size());
		}
		void SaveSettings()  // under g_lock
		{
			std::error_code ec;
			std::filesystem::create_directories(SettingsPath().parent_path(), ec);
			std::ofstream f(SettingsPath(), std::ios::trunc);
			f << "; Polyglot - In-Game Translation Framework - written by the game (F1 > Polyglot)\n";
			f << "[General]\nEnabled = " << (g_enabled ? 1 : 0) << "\nDefault = " << g_default << "\n[Mods]\n";
			for (auto& [k, v] : g_modSetting) f << k << " = " << v << "\n";
		}

		// ---------- files ----------
		std::string ReadText(const std::filesystem::path& p)
		{
			std::ifstream in(p, std::ios::binary);
			std::string   raw((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
			auto          u = [&](size_t i) { return static_cast<unsigned char>(raw[i]); };
			if (raw.size() >= 2 && ((u(0) == 0xFF && u(1) == 0xFE) || (u(0) == 0xFE && u(1) == 0xFF))) {
				const bool   be = u(0) == 0xFE;
				std::wstring w;
				for (size_t i = 2; i + 1 < raw.size(); i += 2) w += static_cast<wchar_t>(be ? (u(i) << 8 | u(i + 1)) : (u(i + 1) << 8 | u(i)));
				int         n = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
				std::string o(static_cast<size_t>(n), '\0');
				WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), o.data(), n, nullptr, nullptr);
				return o;
			}
			if (raw.size() >= 3 && u(0) == 0xEF && u(1) == 0xBB && u(2) == 0xBF) raw.erase(0, 3);
			return raw;
		}

		// same rules as Skyrim-Slot\check_translations.py
		const std::regex kNamed(R"(\{[^{}|:][^{}|]*\})");  // {0} {n} {he}; not {} {:.1f} {a|b}
		const std::regex kChoice(R"(\{[^{}]*\|[^{}]*\})");
		// printf: no space flag, so "20 % less" is text; fmt {} and {:...}. A text with fmt placeholders has no printf ones (% is text in fmt).
		const std::regex kPrintf(R"(%[-+#0]*[0-9*]*(?:\.[0-9*]+)?[a-zA-Z%])");
		const std::regex kFmt(R"(\{(?::[^{}]*)?\})");

		std::vector<std::string> All(const std::string& s, const std::regex& r)
		{
			std::vector<std::string> o;
			for (std::sregex_iterator i(s.begin(), s.end(), r), e; i != e; ++i) o.push_back(i->str());
			return o;
		}
		// "" = fine, else what is wrong
		std::string Check(const std::string& en, const std::string& tr)
		{
			auto noChoice = [](const std::string& s) { return std::regex_replace(s, kChoice, ""); };
			auto nk = All(noChoice(en), kNamed), nv = All(noChoice(tr), kNamed);
			std::sort(nk.begin(), nk.end());
			std::sort(nv.begin(), nv.end());
			auto ck = All(en, kChoice), cv = All(tr, kChoice);
			if (nk != nv) {
				// a pronoun ({he} {him} {his} …) may be left out or become a gender choice like {ihn|sie}: languages with cases need that
				static const std::set<std::string> kPronoun{ "{he}", "{He}", "{him}", "{Him}", "{his}", "{His}", "{himself}", "{Himself}" };
				std::vector<std::string> lost, added;
				std::set_difference(nk.begin(), nk.end(), nv.begin(), nv.end(), std::back_inserter(lost));
				std::set_difference(nv.begin(), nv.end(), nk.begin(), nk.end(), std::back_inserter(added));
				bool pronounsOnly = std::all_of(lost.begin(), lost.end(), [](auto& x) { return kPronoun.contains(x); });
				if (!added.empty() || !pronounsOnly) return "named placeholders differ";
			}
			auto ordered = [](const std::string& x) { auto f = All(x, kFmt); return f.empty() ? All(x, kPrintf) : f; };
			if (ordered(en) != ordered(tr)) return "%/{} placeholders differ or changed order";
			if (cv.size() < ck.size()) return "gender choices differ";  // more is fine: a language may need one where English needs none
			for (auto& c : cv)
				if (std::count(c.begin(), c.end(), '|') != 1) return "gender choice needs exactly two parts";
			return {};
		}

		std::string Unescape(std::string s)
		{
			for (size_t p = 0; (p = s.find("\\n", p)) != std::string::npos;) s.replace(p, 2, "\n"), ++p;
			return s;
		}

		std::unique_ptr<Table> LoadTable(const std::filesystem::path& p, const std::string& mod)
		{
			auto t = std::make_unique<Table>();
			std::vector<std::pair<std::string, std::string>> raw;
			const auto text = ReadText(p);
			const bool isJson = _stricmp(p.extension().string().c_str(), ".json") == 0;
			if (isJson) {
				try {
					auto j = json::parse(text, nullptr, true, true);
					if (!j.is_object()) throw std::runtime_error("not a flat JSON object");
					for (auto& [k, v] : j.items())
						if (v.is_string()) raw.emplace_back(k, v.get<std::string>());
				} catch (const std::exception& e) {
					logger::error("{}\\{}: cannot read: {}", mod, p.filename().string(), e.what());
					return t;
				}
			} else {
				std::istringstream in(text);
				std::string        line;
				while (std::getline(in, line)) {
					if (!line.empty() && line.back() == '\r') line.pop_back();
					if (line.empty() || line[0] == '#') continue;
					auto tab = line.find('\t');
					if (tab == std::string::npos) continue;
					raw.emplace_back(Unescape(line.substr(0, tab)), Unescape(line.substr(tab + 1)));
				}
			}
			json out = json::object();
			for (auto& [k, v] : raw) {
				if (k == "_name") t->name = v;
				else if (k == "_by") t->by = v;
				if (k.empty() || k[0] == '_' || v.empty()) continue;
				if (auto why = Check(k, v); !why.empty()) {
					if (++t->dropped <= 20) logger::warn("{}\\{}: skipped \"{}\": {}", mod, p.filename().string(), k.substr(0, 80), why);
					continue;
				}
				t->map[k] = v;
				out[k] = v;
			}
			t->json = out.dump(-1, ' ', false, json::error_handler_t::replace);
			logger::info("{}\\{}: {} entries{}", mod, p.filename().string(), t->map.size(), t->dropped ? std::format(", {} skipped", t->dropped) : "");
			return t;
		}

		void Scan()  // under g_lock
		{
			g_scanned = true;
			for (auto& [n, m] : g_mods) m.tables.clear();
			std::error_code ec;
			for (auto& d : std::filesystem::directory_iterator(Root(), ec)) {
				if (!d.is_directory()) continue;
				const auto name = d.path().filename().string();
				if (!ValidName(name)) continue;
				auto& m = g_mods[name];
				if (m.name.empty()) m.name = m.display = name;
				std::map<std::string, std::filesystem::path> files;  // code -> file; .txt wins over .json
				for (auto& f : std::filesystem::directory_iterator(d.path(), ec)) {
					const auto ext = Upper(f.path().extension().string());
					if (ext != ".TXT" && ext != ".JSON") continue;
					const auto code = Upper(f.path().stem().string());
					if (!ValidName(code) || code == kEnglish || code == kAuto || code == kOff) continue;
					if (ext == ".TXT" || !files.contains(code)) files[code] = f.path();
				}
				for (auto& [code, path] : files) {
					auto t = LoadTable(path, name);
					m.tables[code] = t.get();
					g_tables.push_back(std::move(t));
				}
			}
			logger::info("translation files: {} mod folder(s) in {}", g_mods.size(), Root().string());
		}
		void EnsureScanned()  // under g_lock
		{
			if (!g_scanned) Scan();
		}

		std::string GameLanguage()
		{
			if (auto ini = RE::INISettingCollection::GetSingleton())
				if (auto st = ini->GetSetting("sLanguage:General"); st && st->GetType() == RE::Setting::Type::kString && st->GetString())
					return Upper(Trim(st->GetString()));
			return kEnglish;
		}

		std::string SettingOf(const Mod& m)
		{
			auto it = g_modSetting.find(m.name);
			return it != g_modSetting.end() ? it->second : g_default;
		}

		std::string EffectiveOf(const Mod& m)  // under g_lock
		{
			if (!g_enabled) return kOff;
			const auto s = SettingOf(m);
			auto       has = [&](const std::string& c) { return m.tables.contains(c); };
			if (s == kEnglish) return kEnglish;
			if (s != kAuto) return has(s) ? s : std::string(kEnglish);  // a fixed language without a file: the mod's own way
			if (auto g = GameLanguage(); has(g)) return g;
			if (!g_cjk.empty() && has(g_cjk)) return g_cjk;
			return kEnglish;
		}

		// ---------- callbacks ----------
		struct Call
		{
			LanguageCallback cb;
			const char*      mod;
			const char*      lang;
			void*            user;
		};

		void Fire(std::vector<Call> calls, std::string hud)
		{
			if (calls.empty() && hud.empty()) return;
			auto run = [calls = std::move(calls), hud = std::move(hud)] {
				for (auto& c : calls) {
					if (c.cb) {
						try {
							c.cb(c.mod, c.lang, c.user);
						} catch (...) {
							logger::error("{}: its language callback threw", c.mod);
						}
					}
					SKSE::ModCallbackEvent ev{ RE::BSFixedString(kModEvent), RE::BSFixedString(c.mod), 0.0f, nullptr };
					SKSE::GetModCallbackEventSource()->SendEvent(&ev);
				}
				if (!hud.empty()) Notify(hud.c_str());
			};
			if (std::this_thread::get_id() == g_main) run();
			else SKSE::GetTaskInterface()->AddTask(std::move(run));
		}

		// languages in effect again; returns the calls for mods whose language changed (or all registered ones: force)
		std::vector<Call> Recompute(bool userAction, bool force, std::string* hud)  // under g_lock
		{
			std::vector<Call>        calls;
			std::vector<std::string> restart;
			for (auto& [n, m] : g_mods) {
				const auto e = EffectiveOf(m);
				const auto* t = e == kOff || e == kEnglish ? nullptr : m.tables.at(e);
				const bool changed = e != m.effective;
				const auto setting = SettingOf(m);
				const bool settingChanged = setting != m.lastSetting;
				if (changed) logger::info("{}: {} -> {}", m.name, m.effective, e);
				m.effective = e;
				m.lastSetting = setting;
				m.cur = t;
				if (m.registered && (changed || settingChanged || force)) calls.push_back({ m.cb, Intern(m.name), Intern(e), m.user });
				if (userAction && changed && m.registered && !m.restart.empty()) restart.push_back(std::format("{} ({})", m.display, m.restart));
			}
			if (!restart.empty()) {
				for (auto& r : restart)
					if (std::find(g_restart.begin(), g_restart.end(), r) == g_restart.end()) g_restart.push_back(r);
				std::string s = "Restart required for: ";
				for (size_t i = 0; i < restart.size(); ++i) s += (i ? ", " : "") + restart[i];
				logger::info("{}", s);
				if (hud) *hud = s;
			}
			return calls;
		}

		Mod* Find(const char* mod)  // under g_lock
		{
			if (!mod) return nullptr;
			auto it = g_mods.find(mod);
			return it == g_mods.end() ? nullptr : &it->second;
		}

		bool DoRegister(const char* mod, const char* display, const char* restart, LanguageCallback cb, void* user, bool keepCallback)
		{
			if (!mod || !ValidName(mod)) {
				logger::error("Register: invalid mod name '{}' (letters, digits, _ and - only)", mod ? mod : "(null)");
				return false;
			}
			std::vector<Call> calls;
			{
				std::scoped_lock l(g_lock);
				EnsureScanned();
				auto& m = g_mods[mod];
				if (m.name.empty()) m.name = mod;
				if (keepCallback && m.registered) return true;  // a script asks again; the DLL's registration stays
				m.display = display && *display ? display : mod;
				m.restart = restart ? Trim(restart) : "";
				m.cb = cb;
				m.user = user;
				m.registered = true;
				m.effective = EffectiveOf(m);
				m.lastSetting = SettingOf(m);
				m.cur = m.effective == kOff || m.effective == kEnglish ? nullptr : m.tables.at(m.effective);
				logger::info("registered: {} ('{}'), language {}{}", m.name, m.display, m.effective, m.restart.empty() ? "" : ", restart needed for: " + m.restart);
				calls.push_back({ m.cb, Intern(m.name), Intern(m.effective), m.user });
			}
			Fire(std::move(calls), {});
			return true;
		}

		void DetectCJK()
		{
			auto dh = RE::TESDataHandler::GetSingleton();
			if (!dh) return;
			size_t total = 0, kana = 0, han = 0;
			auto   look = [&](const char* s) {
                if (!s || !*s) return;
                ++total;
                bool k = false, h = false;
                for (auto p = reinterpret_cast<const unsigned char*>(s); *p;) {
                    std::uint32_t c = *p;
                    int           n = c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : (c >> 3) == 30 ? 4 : 1;
                    if (n == 3 && p[1] && p[2]) c = (c & 0x0F) << 12 | (p[1] & 0x3F) << 6 | (p[2] & 0x3F);
                    if (c >= 0x3040 && c <= 0x30FF) k = true;
                    else if (c >= 0x4E00 && c <= 0x9FFF) h = true;
                    for (int i = 0; i < n && *p; ++i) ++p;
                }
                kana += k;
                han += h;
			};
			for (auto r : dh->GetFormArray<RE::TESRace>())
				if (r) look(r->GetName());
			for (auto n : dh->GetFormArray<RE::TESNPC>())
				if (n) look(n->GetName());
			std::string cjk;
			if (total && kana * 10 >= total) cjk = "JAPANESE";  // at least 10 % of the names with kana
			else if (total && han * 10 >= total * 3) cjk = "CHINESE";  // at least 30 % with Han characters
			logger::info("CJK check: {} names, {} with kana, {} with Han -> {}", total, kana, han, cjk.empty() ? "none" : cjk);
			std::scoped_lock l(g_lock);
			g_cjk = cjk;
		}

		// ---------- the C++ interface ----------
		class Interface final : public IV1
		{
		public:
			std::uint32_t Version() const override { return kVersion; }
			bool Register(const char* mod, const char* displayName, const char* restartParts, LanguageCallback cb, void* user) override
			{
				return DoRegister(mod, displayName, restartParts, cb, user, false);
			}
			const char* Translate(const char* mod, const char* english) override
			{
				if (!english) return nullptr;
				std::scoped_lock l(g_lock);
				auto*            m = Find(mod);
				if (!m || !m->cur || !g_enabled) return nullptr;
				auto it = m->cur->map.find(english);
				return it == m->cur->map.end() ? nullptr : it->second.c_str();
			}
			const char* GetLanguage(const char* mod) override
			{
				std::scoped_lock l(g_lock);
				EnsureScanned();
				if (!g_enabled) return kOff;
				auto* m = Find(mod);
				return Intern(m ? m->effective : std::string(kEnglish));
			}
			const char* GetSetting(const char* mod) override
			{
				std::scoped_lock l(g_lock);
				auto*            m = Find(mod);
				if (m) return Intern(SettingOf(*m));
				auto it = mod ? g_modSetting.find(mod) : g_modSetting.end();
				return Intern(it != g_modSetting.end() ? it->second : g_default);
			}
			bool SetLanguage(const char* mod, const char* setting) override { return TF::SetLanguage(mod, setting); }
			void GetAvailable(const char* mod, EnumCallback cb, void* user) override
			{
				if (!cb) return;
				std::vector<LangView> list;
				if (mod) {
					for (auto& v : Mods())
						if (_stricmp(v.name.c_str(), mod) == 0) list = v.langs;
				} else
					list = AllLanguages();
				for (auto& l : list) cb(l.code.c_str(), l.name.c_str(), user);
			}
			const char* GetTableJson(const char* mod) override
			{
				std::scoped_lock l(g_lock);
				auto*            m = Find(mod);
				return m && m->cur && g_enabled ? m->cur->json.c_str() : "{}";
			}
			bool IsEnabled() const override
			{
				std::scoped_lock l(g_lock);
				return g_enabled;
			}
			void SetExternalNote(const char* mod, const char* note) override
			{
				if (!mod || !ValidName(mod)) return;
				std::scoped_lock l(g_lock);
				auto&            m = g_mods[mod];
				if (m.name.empty()) m.name = m.display = mod;
				m.note = note ? note : "";
			}
			const char* GetRestartParts(const char* mod) override
			{
				std::scoped_lock l(g_lock);
				auto*            m = Find(mod);
				return Intern(m ? m->restart : std::string());
			}
		} g_api;

		std::string NameFromCode(const std::string& code)
		{
			static const std::map<std::string, std::string> known{
				{ "GERMAN", "Deutsch" }, { "FRENCH", "Français" }, { "SPANISH", "Español" }, { "ITALIAN", "Italiano" },
				{ "POLISH", "Polski" }, { "RUSSIAN", "Русский" }, { "CHINESE", "中文" }, { "JAPANESE", "日本語" },
				{ "CZECH", "Čeština" }, { "PORTUGUESE", "Português" }, { "KOREAN", "한국어" }, { "TURKISH", "Türkçe" },
				{ "DUTCH", "Nederlands" }, { "SWEDISH", "Svenska" }, { "UKRAINIAN", "Українська" }, { "HUNGARIAN", "Magyar" }
			};
			if (auto it = known.find(code); it != known.end()) return it->second;
			std::string s = code;
			for (size_t i = 1; i < s.size(); ++i) s[i] = static_cast<char>(std::tolower(static_cast<unsigned char>(s[i])));
			return s;
		}
	}

	// ================= public =================
	void Init()
	{
		g_main = std::this_thread::get_id();
		std::scoped_lock l(g_lock);
		LoadSettings();
	}

	void OnDataLoaded()
	{
		DetectCJK();
		std::vector<Call> calls;
		{
			std::scoped_lock l(g_lock);
			EnsureScanned();
			calls = Recompute(false, false, nullptr);
		}
		Fire(std::move(calls), {});
	}

	void OnGameLoaded()
	{
		if (g_gameLoaded) return;
		g_gameLoaded = true;
		DetectCJK();
		std::vector<Call> calls;
		{
			std::scoped_lock l(g_lock);
			calls = Recompute(false, false, nullptr);
		}
		Fire(std::move(calls), {});
	}

	Polyglot::IV1* Api() { return &g_api; }

	std::vector<ModView> Mods()
	{
		std::scoped_lock l(g_lock);
		EnsureScanned();
		std::vector<ModView> out;
		for (auto& [n, m] : g_mods) {
			ModView v;
			v.name = m.name;
			v.display = m.display;
			v.setting = SettingOf(m);
			v.ownSetting = g_modSetting.contains(m.name);
			v.effective = g_enabled ? m.effective : kOff;
			v.restart = m.restart;
			v.note = m.note;
			v.registered = m.registered;
			v.count = m.cur ? m.cur->map.size() : 0;
			if (m.cur) v.by = m.cur->by;
			for (auto& [code, t] : m.tables) v.langs.push_back({ code, t->name.empty() ? NameFromCode(code) : t->name });
			out.push_back(std::move(v));
		}
		return out;
	}

	std::vector<LangView> AllLanguages()
	{
		std::map<std::string, std::string> all;
		for (auto& m : Mods())
			for (auto& l : m.langs) all.emplace(l.code, l.name);
		std::vector<LangView> out;
		for (auto& [c, n] : all) out.push_back({ c, n });
		return out;
	}

	std::string LanguageName(const std::string& code)
	{
		if (code == kEnglish) return "English";
		if (code == kAuto) return "Automatic";
		if (code == kOff) return "Off";
		for (auto& l : AllLanguages())
			if (l.code == code) return l.name;
		return NameFromCode(code);
	}

	std::string DefaultSetting()
	{
		std::scoped_lock l(g_lock);
		return g_default;
	}

	bool Enabled()
	{
		std::scoped_lock l(g_lock);
		return g_enabled;
	}

	void SetEnabled(bool on)
	{
		std::vector<Call> calls;
		std::string       hud;
		{
			std::scoped_lock l(g_lock);
			if (g_enabled == on) return;
			g_enabled = on;
			SaveSettings();
			logger::info("master switch: {}", on ? "on" : "off");
			calls = Recompute(true, false, &hud);
		}
		Fire(std::move(calls), std::move(hud));
	}

	bool SetLanguage(const char* mod, const char* setting)
	{
		const auto s = NormalizeSetting(setting);
		if (s.empty() || (mod && *mod && !ValidName(mod))) {
			logger::warn("SetLanguage: refused '{}' for '{}'", setting ? setting : "", mod ? mod : "all");
			return false;
		}
		std::vector<Call> calls;
		std::string       hud;
		{
			std::scoped_lock l(g_lock);
			EnsureScanned();
			if (!mod || !*mod) {
				g_default = s;
				g_modSetting.clear();
			} else
				g_modSetting[mod] = s;
			SaveSettings();
			logger::info("setting: {} = {}", mod && *mod ? mod : "all mods", s);
			calls = Recompute(true, false, &hud);
		}
		Fire(std::move(calls), std::move(hud));
		return true;
	}

	void Reload()
	{
		std::vector<Call> calls;
		{
			std::scoped_lock l(g_lock);
			Scan();
			calls = Recompute(false, true, nullptr);
		}
		Fire(std::move(calls), {});
	}

	std::string RestartNote()
	{
		std::scoped_lock l(g_lock);
		if (g_restart.empty()) return {};
		std::string s = "Restart required for: ";
		for (size_t i = 0; i < g_restart.size(); ++i) s += (i ? ", " : "") + g_restart[i];
		return s;
	}

	void ClearRestartNote()
	{
		std::scoped_lock l(g_lock);
		g_restart.clear();
	}

	bool RegisterScript(const std::string& mod, const std::string& display, const std::string& restart)
	{
		return DoRegister(mod.c_str(), display.c_str(), restart.c_str(), nullptr, nullptr, true);
	}
}

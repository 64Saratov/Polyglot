# In-Game Translation Framework (working title)

An SKSE plugin for Skyrim SE/AE: mods register with it, and the player switches each mod's language in game.
The switch is in the SKSE Menu Framework (F1 > Translation Framework), per mod or for all mods at once.

- Translation files live in `Data\SKSE\Plugins\TranslationFramework\<Mod>\<LANGUAGE>.txt|.json`.
- The C++ API is one MIT header (`include/TranslationFrameworkAPI.h`), with a soft dependency.
- Script-only mods get a Papyrus API (`papyrus/TranslationFramework.psc`).
- A translation a mod brings itself always wins. With the master switch off, every mod works as without the framework.
- After a switch, a notice names every part that changes only after a restart.

Guide for mod authors: [docs/MOD-AUTHORS.md](docs/MOD-AUTHORS.md). Example client: `example/plugin.cpp`.

License: GPL-3.0 (uses CommonLibSSE-NG). `include/TranslationFrameworkAPI.h` and `example/` are MIT.

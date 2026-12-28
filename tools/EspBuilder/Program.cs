// Polyglot - builds Polyglot.esp (ESL-flagged ESP) from scratch with Mutagen. Never edit the plugin by hand: change this file and rebuild.
// The plugin holds only the MCM page (language switch for SkyUI / SkyUI VR); the framework itself is Polyglot.dll.
// usage: EspBuilder <out folder>
//   0x800 Polyglot_MCMQuest   start-game-enabled, script Polyglot_MCM (extends SKI_ConfigBase),
//                             alias 0 "Player" with SKI_PlayerLoadGameAlias (SkyUI re-registers the page on every load)
using Mutagen.Bethesda;
using Mutagen.Bethesda.Plugins;
using Mutagen.Bethesda.Skyrim;

if (args.Length < 1) { Console.WriteLine("usage: EspBuilder <out folder>"); return 1; }
Directory.CreateDirectory(args[0]);
var key = ModKey.FromNameAndExtension("Polyglot.esp");
var mod = new SkyrimMod(key, SkyrimRelease.SkyrimSE);
mod.ModHeader.Flags |= SkyrimModHeader.HeaderFlag.Small;
mod.ModHeader.Author = "LencevioX";
mod.ModHeader.Description = "Polyglot - In-Game Translation Framework: MCM page for the language switch (needs Polyglot.dll; the page needs SkyUI)";

var playerRef = new FormKey(ModKey.FromNameAndExtension("Skyrim.esm"), 0x000014);
var quest = new Quest(new FormKey(key, 0x800), SkyrimRelease.SkyrimSE)
{
    EditorID = "Polyglot_MCMQuest", Priority = 0, Flags = Quest.Flag.StartGameEnabled, Type = Quest.TypeEnum.None,
};
quest.Aliases.Add(new QuestAlias { ID = 0, Name = "Player", ForcedReference = new FormLinkNullable<IPlacedGetter>(playerRef), Flags = QuestAlias.Flag.AllowReserved });
quest.VirtualMachineAdapter = new QuestAdapter
{
    Scripts = { new ScriptEntry { Name = "Polyglot_MCM" } },
    Aliases = { new QuestFragmentAlias { Property = new ScriptObjectProperty { Object = quest.ToLink<ISkyrimMajorRecordGetter>(), Alias = 0 }, Scripts = { new ScriptEntry { Name = "SKI_PlayerLoadGameAlias" } } } },
};
mod.Quests.Add(quest);

mod.ModHeader.Stats.NextFormID = 0x801;
mod.ModHeader.Stats.Version = 1.7f;  // header 1.70: 1.5.97 skips 1.71 plugins without BEES; all ids are >= 0x800
var outPath = Path.Combine(args[0], "Polyglot.esp");
mod.WriteToBinary(outPath);
Console.WriteLine($"wrote {outPath}");
return 0;

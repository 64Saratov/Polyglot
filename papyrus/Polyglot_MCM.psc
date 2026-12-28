Scriptname Polyglot_MCM extends SKI_ConfigBase
{Polyglot - In-Game Translation Framework: language switch as an MCM page (SkyUI). Works in SE, AE and VR (SkyUI VR),
 where the F1 menu (SKSE Menu Framework) is missing. Same settings as the F1 menu. Texts through Polyglot itself.}

int oidEnabled = -1
int oidNote = -1
int oidAll = -1
int oidReload = -1
int[] oidMod
string[] mods
string[] menuCodes   ; codes of the menu that is open right now
int menuFor = -2     ; -1 = all mods, 0.. = index into mods

int Function GetVersion()
	return 1
EndFunction

Event OnConfigInit()
	ModName = "Polyglot"
EndEvent

string Function T(string en)
	string r = Polyglot.Translate("Polyglot", en)
	if r == ""
		return en
	endif
	return r
EndFunction

; "Restart required for: {0}" -> with the text put in
; Note: no parameter may be called modName, Papyrus would read SKI_ConfigBase's property ModName instead.
string Function T1(string en, string a)
	string s = T(en)
	int p = StringUtil.Find(s, "{0}")
	if p < 0
		return s + " " + a
	endif
	; Substring with length 0 means "to the end", so the part before {0} needs its own case
	string head = ""
	if p > 0
		head = StringUtil.Substring(s, 0, p)
	endif
	string rest = ""
	if p + 3 < StringUtil.GetLength(s)
		rest = StringUtil.Substring(s, p + 3)
	endif
	return head + a + rest
EndFunction

string Function Shown(string code)
	if code == "AUTO"
		return T("Automatic")
	elseif code == "ENGLISH"
		return T("English")
	elseif code == "OFF"
		return T("Off")
	endif
	string n = Polyglot.GetLanguageName(code)
	if n == "" || n == code
		return code
	endif
	return n + " (" + code + ")"
EndFunction

string Function NoteText()
	string note = Polyglot.GetRestartNote()
	string pre = "Restart required for: "
	if StringUtil.Find(note, pre) == 0
		return T1("Restart required for: {0}", StringUtil.Substring(note, StringUtil.GetLength(pre)))
	endif
	return note
EndFunction

string Function ModLabel(string which)
	string d = Polyglot.GetDisplayName(which)
	string tail = " (not running)"
	int n = StringUtil.GetLength(d) - StringUtil.GetLength(tail)
	if n > 0 && StringUtil.Substring(d, n) == tail
		return T1("{0} (not running)", StringUtil.Substring(d, 0, n))
	endif
	return d
EndFunction

Event OnPageReset(string page)
	SetCursorFillMode(TOP_TO_BOTTOM)
	oidNote = -1
	AddHeaderOption("Polyglot")
	oidEnabled = AddToggleOption(T("Translations by this framework"), Polyglot.IsEnabled())
	string note = NoteText()
	if note != ""
		oidNote = AddTextOption(note, T("OK"))
	endif
	AddEmptyOption()

	AddHeaderOption(T("All mods"))
	oidAll = AddMenuOption(T("Language"), Shown(Polyglot.GetSetting("")))
	oidReload = AddTextOption(T("Reload files"), "")

	SetCursorPosition(1)
	AddHeaderOption(T("Each mod"))
	mods = Polyglot.GetMods()
	oidMod = Utility.CreateIntArray(mods.Length, -1)
	if mods.Length == 0
		AddTextOption(T("No mod has registered yet."), "", OPTION_FLAG_DISABLED)
	endif
	int i = 0
	while i < mods.Length && i < 100
		oidMod[i] = AddMenuOption(ModLabel(mods[i]), Shown(Polyglot.GetSetting(mods[i])))
		i += 1
	endwhile
EndEvent

Event OnOptionSelect(int option)
	if option == oidEnabled
		Polyglot.SetEnabled(!Polyglot.IsEnabled())
		SetToggleOptionValue(oidEnabled, Polyglot.IsEnabled())
		ForcePageReset()
	elseif option == oidNote
		Polyglot.ClearRestartNote()
		ForcePageReset()
	elseif option == oidReload
		Polyglot.ReloadFiles()
		ForcePageReset()
	endif
EndEvent

; menu: Automatic, English, then every language with a file
Function OpenMenu(string which, string current)
	string[] langs = Polyglot.GetLanguages(which)
	menuCodes = Utility.CreateStringArray(langs.Length + 2)
	string[] labels = Utility.CreateStringArray(langs.Length + 2)
	menuCodes[0] = "AUTO"
	menuCodes[1] = "ENGLISH"
	int i = 0
	while i < langs.Length
		menuCodes[i + 2] = langs[i]
		i += 1
	endwhile
	int start = 0
	i = 0
	while i < menuCodes.Length
		labels[i] = Shown(menuCodes[i])
		if menuCodes[i] == current
			start = i
		endif
		i += 1
	endwhile
	SetMenuDialogOptions(labels)
	SetMenuDialogStartIndex(start)
	SetMenuDialogDefaultIndex(0)
EndFunction

int Function ModIndex(int option)
	int i = 0
	while i < mods.Length && i < oidMod.Length
		if oidMod[i] == option
			return i
		endif
		i += 1
	endwhile
	return -1
EndFunction

Event OnOptionMenuOpen(int option)
	if option == oidAll
		menuFor = -1
		OpenMenu("", Polyglot.GetSetting(""))
		return
	endif
	int m = ModIndex(option)
	menuFor = m
	if m >= 0
		OpenMenu(mods[m], Polyglot.GetSetting(mods[m]))
	endif
EndEvent

Event OnOptionMenuAccept(int option, int index)
	if index < 0 || index >= menuCodes.Length
		return
	endif
	string code = menuCodes[index]
	if option == oidAll && menuFor == -1
		Polyglot.SetLanguage("", code)
	else
		int m = ModIndex(option)
		if m < 0
			return
		endif
		Polyglot.SetLanguage(mods[m], code)
	endif
	ForcePageReset()  ; every row, the restart note and this page's own texts follow the switch
EndEvent

Event OnOptionDefault(int option)
	if option == oidAll
		Polyglot.SetLanguage("", "AUTO")
		ForcePageReset()
		return
	endif
	int m = ModIndex(option)
	if m >= 0
		Polyglot.SetLanguage(mods[m], "AUTO")
		ForcePageReset()
	endif
EndEvent

Event OnOptionHighlight(int option)
	if option == oidEnabled
		SetInfoText(T("Off: every mod works exactly as without this framework (English, or its own translation files)."))
	elseif option == oidAll
		SetInfoText(T("One language for every mod. This also sets every row on the right to it."))
	elseif option == oidReload
		SetInfoText(T("Reads the translation files again (new or changed files) without leaving the game."))
	elseif option == oidNote
		SetInfoText(T("These parts change only after a restart. Everything else has changed already."))
	elseif ModIndex(option) >= 0
		SetInfoText(T("A translation a mod brings itself always wins. SkyUI MCM texts ($ keys), plugin (ESP) texts and voice files change only after a restart."))
	endif
EndEvent

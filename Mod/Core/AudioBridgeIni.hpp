#pragma once

#include <string>

// RSMods.ini values Rocksmith Audio Bridge writes while the game runs. Every write goes through upstream's SettingEdits:
// while the RSMods app runs it owns the file and rewrites it whole from memory, so a direct WritePrivateProfileString
// would be undone by its next save. SettingEdits hands the value to the app instead, or patches the file when there is
// no app.
//
// Values, sections and names must be ASCII (endpoint IDs, numbers, on/off): SettingEdits sends UTF-8 and the RSMods app
// and the file reader take the bytes as ANSI. SettingEdits writes RSMods.ini in the current directory, which is the
// game folder Read uses.
namespace AudioBridge::Ini
{
	// Any thread; returns at once and saves in the background. A declared setting (mods.manifest.json) also changes the
	// game's in-memory value; any other key is ours alone. There is no delete: an empty value stands for "not set", so
	// read such keys with an empty default.
	void Save(const std::wstring& section, const std::wstring& name, const std::wstring& value, const char* label);

	// The value from RSMods.ini, or the one Save just wrote if it may not have reached the file yet.
	std::wstring Read(const std::wstring& section, const std::wstring& name, const std::wstring& fallback);
}

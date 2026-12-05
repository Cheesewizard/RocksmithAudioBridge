// Not Ini.cpp or Settings.cpp: external mods build into the framework DLL's one object folder, where a file named like
// one of upstream's would overwrite its object.
#include "AudioBridgeIni.hpp"

#include "Text.hpp"

#include "SettingEdits.hpp"

#include <Windows.h>

#include <array>
#include <filesystem>
#include <string_view>

namespace AudioBridge::Ini
{
	namespace
	{
		struct DeclaredSetting
		{
			std::string_view iniName;
			std::string_view key;
		};

		// [Mod Settings] values our engine saves that a mod also declares (all Int). Writing them under the declared key
		// keeps the game's in-memory value and the RSMods app's field in step with the file.
		constexpr std::array<DeclaredSetting, 13> kDeclaredInts = { {
			{ "AsioInputGain", "AudioBridgeInputGain" },
			{ "CompressorStrength", "AudioBridgeCompressorStrength" },
			{ "RocksmithGateOverride", "AudioBridgeRocksmithGateOverride" },
			{ "RocksmithGateThreshold", "AudioBridgeRocksmithGateThreshold" },
			{ "AudioBridgeLimiter", "AudioBridgeLimiter" },
			{ "AudioBridgeLimiterLevel", "AudioBridgeLimiterLevel" },
			{ "AudioBridgeLoudnessMatch", "AudioBridgeLoudnessMatch" },
			{ "AudioBridgeLoudnessTarget", "AudioBridgeLoudnessTarget" },
			{ "NoiseGateThreshold", "AudioBridgeNoiseGateThreshold" },
			{ "NoiseGateLastThreshold", "AudioBridgeNoiseGateLastThreshold" },
			{ "NoiseGateDecay", "AudioBridgeNoiseGateDecay" },
			{ "NoiseGateReduction", "AudioBridgeNoiseGateReduction" },
			{ "NoiseGateAttack", "AudioBridgeNoiseGateAttack" },
		} };

		const DeclaredSetting* FindDeclared(const std::string& section, const std::string& name)
		{
			if (section != "Mod Settings") return nullptr;

			for (const DeclaredSetting& setting : kDeclaredInts)
			{
				if (setting.iniName == name) return &setting;
			}
			return nullptr;
		}

		// SettingEdits keys its pending values (and the in-memory copy) by key. A value no mod declares gets a key no
		// declared setting can have, so it never overwrites one.
		std::string KeyFor(const std::string& section, const std::string& name)
		{
			if (const DeclaredSetting* declared = FindDeclared(section, name)) return std::string(declared->key);
			return "AudioBridgeIni[" + section + "]" + name;
		}

		std::wstring IniPath()
		{
			wchar_t executable[MAX_PATH]{};
			GetModuleFileNameW(nullptr, executable, MAX_PATH);
			return (std::filesystem::path(executable).parent_path() / L"RSMods.ini").wstring();
		}
	}

	void Save(const std::wstring& section, const std::wstring& name, const std::wstring& value, const char* label)
	{
		const std::string narrowSection = Text::Utf8(section);
		const std::string narrowName = Text::Utf8(name);

		SettingEdits::Edit edit;
		edit.key = KeyFor(narrowSection, narrowName);
		edit.section = narrowSection;
		edit.name = narrowName;
		edit.value = Text::Utf8(value);
		edit.label = label;
		edit.isInt = FindDeclared(narrowSection, narrowName) != nullptr;
		SettingEdits::Apply(std::move(edit));
	}

	std::wstring Read(const std::wstring& section, const std::wstring& name, const std::wstring& fallback)
	{
		const std::string key = KeyFor(Text::Utf8(section), Text::Utf8(name));
		if (const auto pending = SettingEdits::PendingValue(key)) return Text::Wide(*pending);

		std::wstring value(2048, L'\0');
		const DWORD length = GetPrivateProfileStringW(section.c_str(), name.c_str(), fallback.c_str(), value.data(),
			static_cast<DWORD>(value.size()), IniPath().c_str());
		value.resize(length);
		return value;
	}
}

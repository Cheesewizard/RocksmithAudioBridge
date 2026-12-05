#pragma once

#include <string>

namespace AudioBridge::KeyNames
{
	// The RSMods.ini name for a virtual-key code ("VK_INSERT", "A"): one that Framework::VirtualKeyFromName maps back to
	// the same code, or empty when there is none. The reverse of VirtualKeyFromName, for a key binding captured in game.
	std::string NameFromVirtualKey(unsigned int vk);
}

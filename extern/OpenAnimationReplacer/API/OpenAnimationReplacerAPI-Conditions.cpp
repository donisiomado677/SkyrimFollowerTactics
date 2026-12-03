#include "OpenAnimationReplacerAPI-Conditions.h"

#include <REX/W32/KERNEL32.h> // Follower Tactics

OAR_API::Conditions::IConditionsInterface* g_oarConditionsInterface = nullptr;

namespace OAR_API::Conditions
{
	IConditionsInterface* GetAPI(const InterfaceVersion a_interfaceVersion /*= InterfaceVersion::Latest*/)
	{
		if (g_oarConditionsInterface) {
			return g_oarConditionsInterface;
		}

		// Follower Tactics: CommonLibSSE-NG's REX::W32 rather than <Windows.h>,
		// which the plugin does not include; and the A forms, the plugin
		// being built with UNICODE. No OAR loaded, no API.
		const auto pluginHandle = REX::W32::GetModuleHandleA("OpenAnimationReplacer.dll");
		if (!pluginHandle) {
			return nullptr;
		}
		const auto requestAPIFunction = reinterpret_cast<_RequestPluginAPI_Conditions>(REX::W32::GetProcAddress(pluginHandle, "RequestPluginAPI_Conditions"));
		if (!requestAPIFunction) {
			return nullptr;
		}

		const auto plugin = SKSE::PluginDeclaration::GetSingleton();
		g_oarConditionsInterface = requestAPIFunction(a_interfaceVersion, plugin->GetName().data(), plugin->GetVersion());
		return g_oarConditionsInterface;
	}
}

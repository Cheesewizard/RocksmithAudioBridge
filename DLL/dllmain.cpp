#include "stdafx.h"
#include "Main.hpp"
#include "NoteByNote/Controller/NoteByNoteNativeScoring.hpp"
#include "NoteByNote/Host/NoteByNoteHostServices.hpp"
#include "AudioBridge/Input/RocksmithGate.hpp"
#include "NoteByNote/Host/ControllerBridge.hpp"
#include "NoteByNote/Ml/MlServiceLauncher.hpp"
#include "Recorder/GameAudioRecorder.hpp"
#include "AudioBridge/Engine/AudioBridgeEngine.hpp"
#include "Recorder/TakeRecorder.hpp"
#include "AudioBridge/Driver/BridgeDriverRegistration.hpp"
#include "AudioBridge/Diagnostics/AudioLifecycleTrace.hpp"
#include "ExternalAmp/ExternalAmp.hpp"
#include "Shared/ProductVersion.hpp"
#include "Overlay/OverlayInputCapture.hpp"
#include "Core/Extensions.hpp"

#include <io.h>
#include <share.h>

#if defined(_DEBUG) || defined(_WWISE_LOGS)
bool debug = true;
#else
bool debug = false;
#endif

#ifdef _WWISE_LOGS
bool wwiseLogging = true;
#else
bool wwiseLogging = false;
#endif

/// <summary>
/// Handle Force Enumeration
/// </summary>
/// <returns>NULL. Loops while game is open.</returns>
unsigned WINAPI EnumerationThread() {
	while (!GameState::GameLoaded)
		Sleep(5000);

	int oldDLCCount = Enumeration::GetCurrentDLCCount();
	int newDLCCount = oldDLCCount;

	while (!GameState::GameClosing) {
		if (Settings::ReturnSettingValue("ForceReEnumerationEnabled") == "automatic") {
			oldDLCCount = newDLCCount;
			newDLCCount = Enumeration::GetCurrentDLCCount();

			if (oldDLCCount != newDLCCount)
				Enumeration::ForceEnumeration();
		}

		Sleep(Settings::GetModSetting("CheckForNewSongsInterval"));
	}

	return 0;
}

/// <summary>
/// Send Midi Data Async. Only really used in debug builds to test MIDI commands.
/// Secondary purpose of remaking D3D textures every 32 ticks (~ 1 second).
/// </summary>
/// <returns>NULL. Loops while game is open.</returns>
unsigned WINAPI MidiThread() {
	// Initial some values.
	int currentCount = 0;

	while (!GameState::GameClosing) {
		// If this is the 32nd loop, remake the D3D textures.
		// This allows us to have real-time updates to textures.
		if (currentCount == 31) {
			currentCount = 0;
			D3DHooks::RecreateTextureTimer = true;
		}

		// If we have sent a Midi PC/CC value to this thread, send the Midi value.
		if (Midi::sendPC)
			Midi::SendProgramChange(Midi::dataToSendPC);

		if (Midi::sendCC)
			Midi::SendControlChange(Midi::dataToSendCC);

		Sleep(Midi::sleepFor);
		currentCount++;
	}

	return 0;
}

unsigned WINAPI RiffRepeaterThread() {
	// Wait for the game to enter the main menu before attempting to read the current song info, in order to prevent crashes
	while (!GameState::GameLoaded)
		Sleep(5000);

	std::string previousSongKey = "";

	// We can only user Riff Repeater while the game is open, so verify it's open. Runs every 100 ms.
	while (!GameState::GameClosing) {
		Sleep(100);

		const auto songKey = GameState::GetSongKey();
		if (songKey != previousSongKey) {
			previousSongKey = songKey;

			RiffRepeater::HandleSongChange(previousSongKey);
		}

		RiffRepeater::SaveSpeedToFileOnChange();

		// Retire Note by Note when the player leaves the song / Riff Repeater context, so it
		// does not persist onto results, song select, or the main menu (per-song lifecycle).
		NoteByNoteProbe::TickLifecycle();
	}

	return 0;
}

const bool ensureForcedTopMode = false;

namespace
{
	// The VST host (Tone designer's plugin windows) is its own process, so clicking a plugin's window moves Windows'
	// focus away from Rocksmith. The game stops its sound when it loses focus (seen in Learn & Play's menus: its log
	// shows the game's stream stopped on each click), so changing an amp in AmpliTube silenced everything until the
	// overlay was hidden. Focus handed to our own host is not the player leaving the game: the deactivation is passed on as an
	// activation, as PreventMidSongPause does in songs. Any other program taking focus behaves as before.
	bool IsOurHostProcess(DWORD pid)
	{
		static DWORD lastPid = 0;
		static bool lastResult = false;
		if (!pid || pid == GetCurrentProcessId()) return false;
		if (pid == lastPid) return lastResult;
		bool result = false;
		if (HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid))
		{
			wchar_t path[MAX_PATH] = {};
			DWORD size = MAX_PATH;
			if (QueryFullProcessImageNameW(process, 0, path, &size))
			{
				const wchar_t* name = wcsrchr(path, L'\\');
				result = _wcsicmp(name ? name + 1 : path, L"RocksmithAudioBridgeVstHost.exe") == 0;
			}
			CloseHandle(process);
		}
		lastPid = pid;
		lastResult = result;
		return result;
	}

	bool IsOurHostWindow(HWND window)
	{
		DWORD pid = 0;
		if (window) GetWindowThreadProcessId(window, &pid);
		return IsOurHostProcess(pid);
	}

	// Is this message the game losing focus to one of our host's windows?
	bool LosingFocusToOurHost(UINT msg, WPARAM wParam, LPARAM lParam)
	{
		switch (msg)
		{
		case WM_ACTIVATEAPP:   // lParam: the thread of the program being activated
		{
			if (wParam) return false;
			const DWORD thread = static_cast<DWORD>(lParam);
			DWORD pid = 0;
			if (HANDLE handle = OpenThread(THREAD_QUERY_LIMITED_INFORMATION, FALSE, thread)) { pid = GetProcessIdOfThread(handle); CloseHandle(handle); }
			return IsOurHostProcess(pid);
		}
		case WM_ACTIVATE:      // lParam: the window being activated (may be null across threads)
			if (LOWORD(wParam) != WA_INACTIVE) return false;
			return IsOurHostWindow(lParam ? reinterpret_cast<HWND>(lParam) : GetForegroundWindow());
		case WM_NCACTIVATE:
			if (wParam) return false;
			return IsOurHostWindow(GetForegroundWindow());
		case WM_KILLFOCUS:     // wParam: the window receiving focus (null across threads)
			return IsOurHostWindow(wParam ? reinterpret_cast<HWND>(wParam) : GetForegroundWindow());
		default:
			return false;
		}
	}
}

/// <summary>
/// Handle Keypress Inputs. Used to toggle mods on / off. WARNING: RUNS (almost) EVERY FRAME
/// </summary>
/// <param name="hWnd"> - ID of Rocksmith</param>
/// <param name="msg"> - Reason Function was called. KEYUP = Keypress | COPYDATA = Settings Update | CLOSE = Game Closing.</param>
/// <param name="keyPressed"> - Virtual Key of the key pressed. Reference here: https://docs.microsoft.com/en-us/windows/win32/inputdev/virtual-key-codes </param>
/// <param name="lParam"> - Data Sent</param>
/// <returns>Verification that message was sent.</returns>
LRESULT WINAPI WndProc(HWND hWnd, UINT msg, WPARAM keyPressed, LPARAM lParam) {
	// Overlay key picker: every key goes to the picker (none reaches the game or fires a hotkey) until one is
	// released. Closing the overlay cancels it.
	if (Keybindings::IsCapturingKey()) {
		if (!Menu::audioBridgeMenuEnabled) Keybindings::CancelKeyCapture();
		else if (msg == WM_KEYDOWN || msg == WM_KEYUP || msg == WM_SYSKEYDOWN || msg == WM_SYSKEYUP || msg == WM_CHAR) {
			if (msg == WM_KEYUP || msg == WM_SYSKEYUP) Keybindings::CaptureKey(keyPressed);
			return true;
		}
	}
	// The overlay toggle is owned by RSModsPlus. Consume it before ImGui's general keyboard capture so
	// keyboard navigation inside the focused panel cannot prevent the same key from closing the panel.
	if (GameState::GameLoaded && keyPressed == VK_OEM_5 && (msg == WM_KEYDOWN || msg == WM_KEYUP)) {
		Keybindings::HandleOverlayKey(msg, lParam);
		if (msg == WM_KEYUP) Keybindings::HandleKeyUp(keyPressed);
		return true;
	}
	if (GameState::GameLoaded && msg == WM_CHAR && keyPressed == 0x5C) // backslash '\'
		return true;

	// Keep ImGui's input state synchronized even while its panels are closed. It must see a button release or
	// focus-loss event that occurs after a panel closes; otherwise MouseDown remains latched and the next open
	// panel stops accepting input.
	if (Menu::ImGuiInit)
		ImGui_ImplWin32_WndProcHandler(hWnd, msg, keyPressed, lParam);

	// When a panel is open, swallow only what it owns: mouse events while the
	// cursor is over a panel, and keyboard navigation while the panel owns it. This lets sliders and
	// buttons work over exclusive-fullscreen Rocksmith without the clicks also driving the game, while leaving
	// gameplay input live when the cursor is outside the panel.
	if (Menu::menuEnabled || Menu::audioBridgeMenuEnabled) {
		const ImGuiIO& io = ImGui::GetIO();
		OverlayInputCapture::SetMouseCapture(io.WantCaptureMouse);
		const bool isMouse = (msg >= WM_MOUSEFIRST && msg <= WM_MOUSELAST);
		const bool isKey = (msg == WM_KEYDOWN || msg == WM_KEYUP || msg == WM_SYSKEYDOWN || msg == WM_SYSKEYUP || msg == WM_CHAR);
		if ((io.WantCaptureMouse && isMouse) || (io.WantCaptureKeyboard && isKey))
			return true;
	}

	// Focus handed to a Tone designer plugin window: the game stays "in front", so its sound keeps playing.
	if (LosingFocusToOurHost(msg, keyPressed, lParam)) {
		if (msg == WM_ACTIVATEAPP) LOG_INFO("(FOCUS) A plugin window took focus; the game keeps playing" << std::endl);
		switch (msg) {
			case WM_NCACTIVATE:
			case WM_ACTIVATEAPP:
			case WM_ACTIVATE:
				return CallWindowProc(D3DHooks::oWndProc, hWnd, msg, TRUE, lParam);
			case WM_KILLFOCUS:
				return false;
		}
	}

	if (Settings::ReturnSettingValue("PreventMidSongPause") == "on" && D3DHooks::cachedIsInSong) {
		switch (msg) {
			case WM_NCACTIVATE:
			case WM_ACTIVATEAPP:
			case WM_ACTIVATE:
				return CallWindowProc(D3DHooks::oWndProc, hWnd, msg, TRUE, lParam);
			case WM_KILLFOCUS:
				return false;
		}
	}

	switch (msg) {
		case WM_SYSCOMMAND:
			// Makes ALT + ENTER cause F11 to be pressed.
			// This is mainly so a user can use a common shortcut, that works in most games now-a-days.
			if (keyPressed == SC_KEYMENU && lParam == VK_RETURN) {
				WndProc(hWnd, WM_KEYUP, VK_F11, 0);
				return true;
			}

			// Prevent a weird bug when trying to play Guitarcade or Score Attack with a key combination.
			if (keyPressed == SC_MOVE + 0x2 && GameState::Menus::IsInOnlineModes()) {
				return true;
			}

			break;
		case WM_KEYUP:
			// Note by Note: RIGHT ARROW while a note is frozen skips it (the controller ignores the press
			// unless it holds a note). Only while a song plays, not in the pause menu; the key still
			// reaches the game, which has no in-song use for it.
			if ((keyPressed == VK_RIGHT || keyPressed == VK_LEFT) && GameState::Menus::IsInLASPlayingModes()
				&& NoteByNoteProbe::IsAutomaticEnabled())
				NoteByNoteHostServices::QueueNoteNavigation(keyPressed == VK_RIGHT ? 1 : -1);
			if (Extensions::KeyUp(static_cast<uint32_t>(keyPressed))) return 0;
			Keybindings::HandleKeyUp(keyPressed);
			break;
		case WM_KEYDOWN:
			Keybindings::HandleKeyDown(keyPressed);
			break;
		case WM_CLOSE:
			GameState::GameClosing = true;
			// Finish recordings before the process goes away: stop a take that is still open (as the Record toggle
			// would, video included), then let the dry take's background normalization complete. Otherwise quitting
			// mid-take or just after Stop leaves an un-normalized or half-rewritten dry WAV. Normally nothing is pending.
			if (Audio::SharedOutput::HasTake()) Audio::Takes::Toggle(false);
			if (!Audio::GameAudioRecorder::WaitForPendingCloses(10000))
				LOG_WARNING("(AUDIO ROUTING) Game closing while a dry take was still being finalized" << std::endl);
			break;
		case WM_COPYDATA:
			Keybindings::UpdateSettingsOnGUIChange(lParam);
			break;

		default:
			POINT mPos;
			GetCursorPos(&mPos);
			ScreenToClient(hWnd, &mPos);
			ImGui::GetIO().MousePos.x = mPos.x;
			ImGui::GetIO().MousePos.y = mPos.y;
			break;
	}

	return CallWindowProc(D3DHooks::oWndProc, hWnd, msg, keyPressed, lParam);
}

void UpdateGameWindowStacking() {
	if (Settings::ReturnSettingValue("PreventMidSongPause") == "on") {
		bool actuallyInSong = GameState::IsInSong();

		if (ensureForcedTopMode) {
			static bool lastState = false;
			if (actuallyInSong != lastState) {
				HWND position = actuallyInSong ? HWND_TOPMOST : HWND_NOTOPMOST;

				SetWindowPos(D3DHooks::GetGameWindow(), position, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE);

				lastState = actuallyInSong;
			}
		}
	
		D3DHooks::cachedIsInSong = actuallyInSong;
	}
}

/// <summary>
/// Hook on game boot. Initialize all our own UI elements (text on screen, and ImGUI).
/// </summary>
/// <param name="pDevice"> - Device Pointer</param>
/// <returns>HRESULT of the official EndScene</returns>
HRESULT APIENTRY D3DHooks::Hook_EndScene(IDirect3DDevice9* pDevice) {
	HRESULT originalReturn = oEndScene(pDevice);
	if (Menu::IsOverlayCall()) {
		return originalReturn;
	}
	D3DHooks::FinishNoteByNoteRenderFrame();

	// Re-assert the manual Rocksmith gate override (P1_NoiseFloor) every presented frame while it is on,
	// so it survives the game rewriting that RTPC on calibration and song transitions. No-op when off.
	RocksmithGate::ApplyPerFrame();

	// Don't draw our overlay onto a lost / not-yet-reset device (e.g. mid Alt+Tab out of exclusive fullscreen).
	if (FAILED(pDevice->TestCooperativeLevel())) {
		return originalReturn;
	}

	Menu::Init(pDevice, (LONG_PTR)WndProc);
	// Patches dinput8's shared mouse vtable so overlay clicks never reach the game. Once, on the render thread.
	static const bool inputCaptureInstalled = OverlayInputCapture::Install();
	(void)inputCaptureInstalled;
	Menu::RenderImGuiMenu();
	OverlayInputCapture::SetMouseCapture((Menu::menuEnabled || Menu::audioBridgeMenuEnabled) && ImGui::GetIO().WantCaptureMouse);
	// Keyboard: only while a text field is being typed into, not whenever a panel has focus, so gameplay keys keep
	// working with the overlay open. The capture holds until every key is released, so the Enter / Escape that
	// closes the field does not leak its key-up into the game.
	{
		static bool keyboardCaptured = false;
		const ImGuiIO& io = ImGui::GetIO();
		bool anyKeyDown = false;
		for (bool down : io.KeysDown) anyKeyDown |= down;
		keyboardCaptured = ((Menu::menuEnabled || Menu::audioBridgeMenuEnabled) && io.WantTextInput) || (keyboardCaptured && anyKeyDown);
		OverlayInputCapture::SetKeyboardCapture(keyboardCaptured);
	}
	Menu::UpdateStringTextures(pDevice);
	UpdateGameWindowStacking();
	GameOverlay::RenderOverlay(pDevice);
	D3DHooks::RegenerateTwitchNoteColors(pDevice);
	
	return originalReturn;
}

/// <summary>
/// Manage Queue of Twitch Effects.
/// </summary>
/// <returns>NULL. Loops while game is open.</returns>
unsigned WINAPI HandleEffectQueueThread() {
	while (!GameState::GameClosing) {
		if (Twitch::effectQueue.empty() && GameState::IsInSong()) {
			Twitch::ParseEffectQueue();
		}

		Sleep(250);
	}
	return 0;
}

/// <summary>
/// Main Thread where we trigger the mods to startup.
/// </summary>
/// <returns>NULL. Loops while game is open.</returns>
unsigned WINAPI MainThread() {
	// First: make sure RS_ASIO will resolve the bridge driver to the right DLL. RS_ASIO enumerates ~30 s into
	// boot; a stale entry there leaves the game with no audio device at all. See AsioProxyRegistration.hpp.
	AsioProxyRegistration::Heal();

	LOG_NOHEAD(ProductVersion::DISPLAY_NAME
		<< " (based on RSMods " << ProductVersion::UPSTREAM_VERSION << "). DEBUG: "
		<< std::boolalpha << debug << ". Wwise Logs: " << std::boolalpha << wwiseLogging << "."
		<< std::endl);

	GameLoopState loopState = {};

	Keybindings::InitializeCommands();
	ModManager::InitializeConfiguration();
	ModManager::InitializeMods(debug);
	// There is no desktop Audio Bridge window: the in-game overlay (\) does everything while playing, and
	// game-closed setup lives on the RSMods Rocksmith Audio Bridge page.
	ModManager::ApplyStartupMods();

	// Note by Note must initialize in every configuration: its Riff Repeater menu item
	// renders unconditionally, and without its backing state the rocker is dead. The probe
	// host lives inside ResearchBridge, so the bridge initializes in Release too.
	if (!ModManager::IsHookGroupSkipped("nbn")) {
		ResearchBridge::Initialize();
		NoteByNoteProbe::Initialize();
		NoteByNoteMenu::Initialize();
		NoteByNoteHudLabel::Initialize();
	}

	// The game's own tone readout names the Tone designer's tone while it plays (no-op until a name is set).
	ToneSwitchPopup::Initialize();

	// The FretNet ML string/fret companion (bound to this game's lifetime) is what Note-by-Note reads for
	// its ML "stuck hold" rescue. It is a separate process with the model loaded, so it starts only the first
	// time Note by Note is on or the Riff Repeater menus are open (so it is warm before the first note),
	// then stays up for the session. The reader reconnects on its own once the service appears.
	bool mlServiceWanted = false;

	while (!GameState::GameClosing) {
		Sleep(250);
#if defined(RSMODS_AUDIO_LIFECYCLE_TRACE)
		Audio::LifecycleTrace::Poll();
#endif

		if (GameState::GameLoaded) {
			ModManager::HandlePostGameLoadedMods(loopState);
		}
		else {
			ModManager::UpdateGameLoadingState(loopState);
		}

		// currentMenu is written by the ModManager calls above, on this thread.
		if (!mlServiceWanted && GameState::GameLoaded
			&& (NoteByNoteProbe::IsAutomaticEnabledFast() || GameState::Menus::IsInRiffRepeaterMenus()))
			mlServiceWanted = true;
		MlServiceLauncher::Poll(mlServiceWanted);
	}

	MlServiceLauncher::Shutdown();
	ResearchBridge::Shutdown();
#if defined(RSMODS_AUDIO_LIFECYCLE_TRACE)
	Audio::LifecycleTrace::Poll();
#endif

	return 0;
}

/// <summary>
/// Unhook all threads to take advantage of multi-threading.
/// </summary>
void Initialize() {
	LogSettings::startupTime = clock();

	Wwise::Exports::Initialize();
	// OverlayInputCapture::Install() runs on the first EndScene instead: it creates a DirectInput object, which
	// must not happen here under the loader lock.

	// Read before any thread is spawned. Every mod thread reads these maps, so
	// rebuilding them later frees the strings a reader is still holding.
	Settings::ReadKeyBinds();
	Settings::ReadModSettings();

	std::thread(MainThread).detach(); // Mod Toggle based on menus
	std::thread(EnumerationThread).detach(); // Force Enumeration
	std::thread(HandleEffectQueueThread).detach(); // Twitch Effects
	std::thread(MidiThread).detach(); // MIDI Auto Tuning / True Tuning
	std::thread(RiffRepeaterThread).detach(); // RR Speed Above 100% Log
	ExternalAmp::Start(); // External amp: mutes the game's guitar while an amp sim plays through the bridge
}

void SetupLogging() {
	// Opt-in: only log to file if RSMods_debug.txt already exists (same as before).
	const bool debugLogPresent = std::ifstream("RSMods_debug.txt").good();

	// Keep the previous launch's evidence. The game truncates audiodump.txt when its audio
	// initialises (after this DLL loads) and RSMods_debug.txt is truncated below, which would
	// otherwise erase the log that explains a "no sound / no cable" launch.
	if (debugLogPresent) CopyFileA("RSMods_debug.txt", "RSMods_debug.previous.txt", FALSE);
	CopyFileA("audiodump.txt", "audiodump.previous.txt", FALSE);

	if (debug) {
		AllocConsole();

		// Quick-edit mode freezes the WHOLE GAME on a stray click: selecting text
		// in the console blocks WriteFile on stdout, and the log writes are
		// synchronous on the main thread, so the game hangs until the selection
		// is cleared. Selection stays available through right-click > Mark.
		HANDLE consoleInput = GetStdHandle(STD_INPUT_HANDLE);
		DWORD consoleMode = 0;
		if (consoleInput != INVALID_HANDLE_VALUE && GetConsoleMode(consoleInput, &consoleMode)) {
			SetConsoleMode(consoleInput, (consoleMode | ENABLE_EXTENDED_FLAGS) & ~ENABLE_QUICK_EDIT_MODE);
		}

		// Connect stdin, stdout to the debug console.
		FILE* streamRead = nullptr;
		FILE* streamConsole = nullptr;
		freopen_s(&streamRead, "CONIN$", "r", stdin);
		freopen_s(&streamConsole, "CONOUT$", "w", stdout);
	}

	// Create log file to both help with debugging release builds,
	// and allow the user to examine their debug logs after a crash.
	if (debugLogPresent) {
		// Upstream 1.2.8.4 opened the file with _fsopen and pointed stderr's descriptor at it with _dup2.
		// The game has no console, so stderr has no valid descriptor and _dup2 fails: 4.1 testing produced an
		// empty RSMods_debug.txt. freopen re-binds the stderr stream itself, and plain freopen (not freopen_s,
		// whose _SH_SECURE denies other readers) shares read/write, so the log can be tailed while the game runs.
#pragma warning(suppress: 4996)
		freopen("RSMods_debug.txt", "w", stderr);
	}
}

/// <summary>
/// Hook into the game for us to run our own code. **DISPLAYS DEBUG CONSOLE ON DEBUG BUILD**
/// </summary>
/// <param name="hModule"></param>
/// <param name="dwReason"></param>
/// <param name="lpReserved"></param>
/// <returns>Always returns TRUE</returns>
BOOL APIENTRY DllMain(HMODULE hModule, uint32_t dwReason, LPVOID lpReserved) {
	switch (dwReason) {
		case DLL_PROCESS_ATTACH:
			SetupLogging();
			DisableThreadLibraryCalls(hModule); // Disables the DLL_THREAD_ATTACH and DLL_THREAD_DETACH notifications. | https://docs.microsoft.com/en-us/windows/win32/api/libloaderapi/nf-libloaderapi-disablethreadlibrarycalls
			Proxy::Init(); // Proxy all real XInput commands to the actual xinput1_3.dll.
			Initialize(); // Inject our mod code.
			return TRUE;
		case DLL_PROCESS_DETACH:
			OverlayInputCapture::Shutdown();
			Proxy::Shutdown(); // Kill Proxy to xinput1_3.dll

			if (Menu::ImGuiInit)
			{
				ImGui_ImplWin32_Shutdown();
				ImGui_ImplDX9_Shutdown();
				ImGui::DestroyContext();
			}
			return TRUE;
		default:
			// Should never happen, but handle gracefully
			break;
	}
	
	return TRUE;
}

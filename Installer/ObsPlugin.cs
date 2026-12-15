using System;
using System.Collections.Generic;
using System.IO;
using Microsoft.Win32;

namespace RS2014_Mod_Installer
{
	// The OBS plugin (ObsPlugin/): the "Rocksmith Game Mix" source. Installed into OBS's per-machine plugin folder,
	// %ProgramData%\obs-studio\plugins\rocksmith-audio-bridge (read by OBS 30 and later, no admin rights needed), and
	// only when OBS is on this PC. The whole folder is ours, so Remove deletes it.
	internal static class ObsPlugin
	{
		private const string ModuleName = "rocksmith-audio-bridge";

		public static string PluginFolder => Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.CommonApplicationData), "obs-studio", "plugins", ModuleName);

		// The installer's registry key, or OBS's settings folder (OBS has been run, e.g. the Steam or portable build).
		public static bool IsObsPresent()
		{
			try
			{
				using (var key = RegistryKey.OpenBaseKey(RegistryHive.LocalMachine, RegistryView.Registry64).OpenSubKey(@"SOFTWARE\OBS Studio"))
					if (key != null) return true;
			}
			catch { }
			return Directory.Exists(Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData), "obs-studio"));
		}

		// Null when it is installed or OBS is not on this PC; otherwise why it could not be written.
		public static string Install()
		{
			if (!IsObsPresent()) return null;
			try
			{
				var binFolder = Path.Combine(PluginFolder, "bin", "64bit");
				var dataFolder = Path.Combine(PluginFolder, "data");
				Directory.CreateDirectory(binFolder);
				Directory.CreateDirectory(dataFolder);
				File.WriteAllBytes(Path.Combine(binFolder, ModuleName + ".dll"), Properties.Resources.ObsPlugin);
				// The plugin links libobs (GPL v2 or later); its licence travels with it.
				File.WriteAllText(Path.Combine(dataFolder, "LICENSE.txt"), Properties.Resources.ObsPluginLicense);
				return null;
			}
			catch (IOException) { return "OBS is open. Close OBS and run this installer again"; }
			catch (UnauthorizedAccessException ex) { return ex.Message; }
		}

		public static List<string> Remove()
		{
			var failed = new List<string>();
			try { if (Directory.Exists(PluginFolder)) Directory.Delete(PluginFolder, true); }
			catch { failed.Add(PluginFolder); }
			return failed;
		}
	}
}

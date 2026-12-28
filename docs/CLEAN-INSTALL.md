# Clean install

## The game does not start?
Press **Repair Gorilla Tag** on the **Clean install** page. It takes the in-game guard out, puts back game files from quarantine and lets Steam
repair what is damaged. Settings stay.

Without the checker: in Steam, right-click Gorilla Tag > Manage > Browse local files, and delete `winhttp.dll`. The game does not need that file.
Checkers 3.0.0 and 3.0.1 carried a mod loader that crashes Unity 6 games at start, and left it in the game folder.

## Removing and reinstalling

The **Clean install** page removes Gorilla Tag, SteamVR or both, and can have Steam install a fresh copy.

1. Tick what to remove and press **Show what will be removed**. Nothing is deleted yet.
2. Close Gorilla Tag and SteamVR, press **Deep uninstall and reinstall** and confirm.
3. Confirm the uninstall in Steam. The leftovers are removed only after Steam's own install record is gone.
4. Press **Install** in the Steam window. When it is done, the new files are compared with Steam's list.

| Removed | Gorilla Tag | SteamVR |
|---|---|---|
| Install folder, including mods, BepInEx and added drivers | yes | yes |
| Shader cache, unfinished downloads, Workshop items | yes | yes |
| Settings | the game's own settings on this PC | settings, room setup, bindings, base station data, list of added drivers (signed headset drivers stay connected) |

**It cannot be undone.** Files do not go to the Recycle Bin.

**What stays:** Steam Cloud data, Steam's logs, other games, Windows' own records, USB drivers and headset programs. Links are removed, never what they point to.

**The record.** Before anything is removed, the checker writes down what was in the folder, with the SHA-256 of every file that did not come from Steam,
and copies small settings and log files to `%LocalAppData%\AnarchyChecker\clean-installs`. The clean install also appears under Events and in the deep scan,
so it cannot be used to hide mods before a check without leaving a trace.

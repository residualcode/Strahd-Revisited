# Upgrading from Beta 1 and going back

**Before first launch, quit all copies of MistEngine and back up your complete 0.3 folder to a separate safe location. Keep the Beta 1 application or extracted player folder intact.** A new save, a journal update or a change to defaults can matter. Keep a second copy even if you have never played Strahd.

## Find your data

| System | Data root |
| --- | --- |
| macOS | `~/Library/Application Support/MistEngine/0.3` |
| Windows | `%APPDATA%\MistEngine\0.3` |

Paste the path into Finder’s **Go → Go to Folder** or the Windows Explorer address bar. If you have been using `--engine-root PATH`, that path replaces the entire data root shown here. Use the same root when upgrading. Keep game installations and ROMs outside it.

Within each title, copy **Saves** and **Settings** together. Strahd slots have names like `slot-1.strahd`. The journal and longer map notes can live in matching `.book` and `.book.previous` files. Each generation belongs to a particular save payload. A different slot or another generation can leave you with missing or older text. Keep all of them, including hidden files. Preserve the entire automap, preferences and any other supporting files. Compare the backup’s files and sizes against the original before continuing.

## First launch

Leave room for two extra copies of the old title saves and settings, plus working space. Extract the new player separately. Start it with both the old game and any other copies closed.

Beta 2 copies existing title Saves and Settings into **Beta2/Original** and into separate working folders. It checks the files during copying and completes the new folder before play. The old title folders stay where they were. The snapshot records the previous version as unknown when it only knows the 0.3 location. Leave **Snapshot.txt** in place. This happens once per data root. Later changes on either side stay separate.

Paths below are relative to the data root. Each working folder has its own Saves and Settings.

| Adventure | Beta 1 | Original copy if present | Beta 2 working folder |
| --- | --- | --- | --- |
| Strahd · Classic and Enhanced | `strahd` | `Beta2/Original/strahd` | `Beta2/strahd` |
| Stone Prophet | `stone` | `Beta2/Original/stone` | `Beta2/stone` |
| Menzoberranzan | `men` | `Beta2/Original/men` | `Beta2/men` |
| Strahd · The Old Ways | None | None | `Beta2/old-ways` |

Choose your ordinary Strahd experience in Setup. Load an existing campaign and inspect the party, map, journal and settings. Write to an empty slot, quit, reopen and inspect it again. If there is no free slot, preserve another full copy before replacing anything. Both secondary titles have only one quick-save each. Check the right adventure before using F5.

**If preparation fails**, play is cancelled. Close every copy. Check free space, write access and that the title folders contain ordinary files and directories. Preserve any unfinished `Beta2.partial` outside the data root, moving it intact before a retry. If a `Beta2` folder already exists, preserve it including any later progress. Never merge folders, manufacture a completion marker or replace a working installation with a partial one. If in doubt, keep the backup and [report the problem](README.md#reporting-problems).

## Why new saves can fail in Beta 1

The older ordinary Strahd reader handles formats 1–19. Tested exchanges included 11 and 14. A timed ward or a one-time event can require format 20. A retained attack score after level drain can require 21. Beta 1 rejects both, and newer preference records can invalidate older settings. An apparently ordinary party can still need a newer format. There is no general downgrade.

## Roll back safely

1. Close both players. Back up the entire current data root under a fresh name, including **Beta2**, **Original**, working saves, journals and settings. Keep the pre-upgrade backup as well.
2. If the old title folders are intact, simply reopen the retained Beta 1 player with its old data root. Its original title folders remain separate. If needed, extract your original Beta 1 player archive into another fresh folder.
3. If an old title folder needs restoration, keep the players closed. Move that title’s current old folder outside the root intact, especially if you played Beta 1 again. Copy the complete matching title folder from your pre-upgrade backup to the now unused original path. If you only need the saved bank and settings, the matching snapshot folder can supply them. For example, copy `Beta2/Original/strahd` to an absent `strahd` at the root. Repeat for affected titles. Leave `Beta2` itself alone.
4. Verify the restored files against their source, then open Beta 1 and check party, map, journal and settings before saving. Later Beta 2 progress remains available by reopening Beta 2. Neither version merges changes made in the other.

## Keep earlier experimental campaigns separate

[The Old Ways](THE-OLD-WAYS.md) must be selected explicitly in Strahd Setup each session. No earlier experimental bank is imported. Ordinary Classic and Enhanced cannot read Bard or Druid campaigns. Even a stock party made under The Old Ways belongs in its own folder.

To test a compatible earlier experiment, keep its original application, whole bank, notebooks and settings intact. Use a fresh separate Beta 2 data root for the test. From a terminal, pass `--engine-root PATH` as the first arguments to the executable, replacing PATH with a quoted, unused, writable directory path. Always use that same test root when reopening the experiment.

1. Open that test root once to initialise storage, then close every player. Confirm `Beta2/old-ways/Saves` in the test root is empty. Stop if it holds progress.
2. Copy the complete contents of the old experimental Saves folder, including every notebook generation, into that empty destination. Leave Beta 2’s own experimental Settings in place. Compare file lists and checksums before launch.
3. Choose The Old Ways, inspect each desired slot and notebook, then try saving in an empty slot. Quit, reselect The Old Ways and check **Continue**. On refusal, missing notes or an unexpected party, stop and return to the preserved original. Keep any later progress in this test root. Never copy it back over the source bank.

[Installation](INSTALL.md) · [Known issues](KNOWN-ISSUES.md) · [Start here](README.md)

<p align="center">
  <img src="docs/images/mistengine.png" width="220" alt="MistEngine emblem: bats crossing a golden moon above misty pine trees">
</p>

<h1 align="center">MistEngine · The Three Adventures</h1>

<p align="center"><strong>v0.3.0-alpha</strong> · <a href="#downloads">Downloads</a> · <a href="#start-here">First launch</a> · <a href="#strahd-controls">Controls</a> · <a href="#screenshots">Screenshots</a> · <a href="RELEASE-NOTES.md">Release notes</a></p>

MistEngine runs three classic DOS role-playing games in one native application. Choose an adventure in **Setup**, point it to your original game files, and select **Classic** or **Enhanced**. Each game keeps its own settings and saves.

| Adventure | Alpha status |
| --- | --- |
| **Ravenloft: Strahd’s Possession** | Primary supported game. Quick Start and created parties have reached the credits in both presentation modes. |
| **Ravenloft: Stone Prophet** | Experimental. Both endings pass controlled tests. A full victory through ordinary campaign play remains unverified. |
| **Menzoberranzan** | Experimental. Native play has reached both ending films. Complete DOS parity remains unverified. |

## Downloads

You need your own supported DOS installation for each game you want to play. The player ZIPs contain the engine and its runtime dependencies. Game data, disc images and Roland ROMs are excluded.

| Package | Download | Verify | Status |
| --- | --- | --- |
| macOS 27+ · Apple silicon | [ARM64 ZIP](https://github.com/residualcode/Strahd-Revisited/releases/download/v0.3.0-alpha/MistEngine-v0.3.0-alpha-macos-arm64.zip) | [SHA-256](https://github.com/residualcode/Strahd-Revisited/releases/download/v0.3.0-alpha/MistEngine-v0.3.0-alpha-macos-arm64.zip.sha256) | All three games launched natively. The app is ad hoc signed and unnotarized. |
| Windows · 64-bit | [x64 ZIP](https://github.com/residualcode/Strahd-Revisited/releases/download/v0.3.0-alpha/MistEngine-v0.3.0-alpha-windows-x64.zip) | [SHA-256](https://github.com/residualcode/Strahd-Revisited/releases/download/v0.3.0-alpha/MistEngine-v0.3.0-alpha-windows-x64.zip.sha256) | Cross-compiled and linked. Package checks passed. Native Windows execution remains unverified. |
| Source for both builds | [Source ZIP](https://github.com/residualcode/Strahd-Revisited/releases/download/v0.3.0-alpha/MistEngine-v0.3.0-alpha-source.zip) | [SHA-256](https://github.com/residualcode/Strahd-Revisited/releases/download/v0.3.0-alpha/MistEngine-v0.3.0-alpha-source.zip.sha256) | [Build instructions](native/BUILDING.md) · [Matching tag](https://github.com/residualcode/Strahd-Revisited/tree/v0.3.0-alpha) |

## Start here

1. Compare the ZIP’s SHA-256 with the matching checksum above, then extract the entire archive.
2. On macOS, open `MistEngine.app`. On Windows, run `Play.cmd` and keep `SDL3.dll` beside `MistEngine.exe`.
3. In **Setup**, choose the game and its installed DOS folder. Check the files, select a presentation mode and continue. For a first visit to Strahd, try **Quick Start**.

See [installation and required files](INSTALL.md) for supported editions, CD requirements and save locations. **Back up existing saves before testing.** Older save banks are never imported automatically.

## What changed in Strahd

- Enhanced dialogue uses a clearer serif font. Classic retains the original lettering.
- Wildlife uses the available animation frames. Furniture components now share a consistent viewing direction.
- Loose items in Svalich Woods and the room beneath the hatch can be collected again. Pickup distance, collision and quest requirements are unchanged.
- The optimized renderer retains a software fallback. The experimental Metal forest renderer remains disabled.

Strahd uses AdLib music by default. For optional **Roland MT-32 or CM-32L** playback, select the device in Setup and provide your own matching ROMs and a compatible Munt library. See the [installation guide](INSTALL.md) for audio setup.

## Strahd controls

**Classic** uses the original-style 4:3 interface. **Enhanced** adds widescreen and mouselook. Press **F8** to switch profiles. Use **P** to pause in Classic or **Esc** in Enhanced.

| Action | Controls |
| --- | --- |
| Move and strafe | **W / S** and **A / D** |
| Interact with a nearby door | **E** |
| Open inventory | **I** |
| Attack with the right or left hand | **Z / X** |
| Open save or load slots | **F5 / F9** |
| Toggle sound effects or music | **F6 / F7** |
| Show help | **F1** |

### Prepare and cast a spell

1. Press **B** for the spellbook. Select a party member with the number keys. In the Quick Start party, **1** selects the mage and **2** the cleric.
2. Use **←** and **→** to change tiers. Click **+** on the spell’s row to plan a copy. Use **−** to remove a planned copy.
3. Press **R** somewhere safe to rest. Check the **Ready** count. If rest is interrupted, move away from enemies and try again.
4. When a copy is ready and the casting delay has passed, click the spell name or **Cast**.
5. For **Cure Light Wounds** or **Armor**, click a party member’s name or press their number. For **Magic Missile**, click a visible enemy in Classic. In Enhanced, click inside the view to capture the mouse if needed, aim the crosshair at the enemy and left-click. **Esc** cancels targeting.

### Pick up floor items

| Mode | Action |
| --- | --- |
| Classic | Click the item, then click a character portrait with space in the pack. |
| Enhanced | Capture the mouse, look down, center the crosshair on the item and left-click or press **F**. |

If an item falls below the view, step back and adjust your angle. **G** switches between grid and smooth movement. **Tab** toggles mouse capture.

## Screenshots

Six frames from the v0.2.1-alpha Enhanced campaign and graphics tests. Click any image for the full 960 × 600 capture. Some show optional graphics or larger dialogue text.

<table>
  <tr>
    <td align="center" width="50%"><a href="docs/images/screenshots/assassin.png"><img src="docs/images/screenshots/assassin.png" alt="The assassin stands with his blade drawn between orange trees."></a><br><strong>One voxel assassin</strong></td>
    <td align="center" width="50%"><a href="docs/images/screenshots/svalich.png"><img src="docs/images/screenshots/svalich.png" alt="Mist hangs over a stand of trees in Svalich Woods."></a><br><strong>On the other side of the mist</strong></td>
  </tr>
  <tr>
    <td align="center" width="50%"><a href="docs/images/screenshots/moonrise.png"><img src="docs/images/screenshots/moonrise.png" alt="A moon hangs over a dark mountain ridge and low clouds."></a><br><strong>The experimental night sky</strong></td>
    <td align="center" width="50%"><a href="docs/images/screenshots/worg.png"><img src="docs/images/screenshots/worg.png" alt="A worg charges the party on a foggy road."></a><br><strong>There goes the quiet evening</strong></td>
  </tr>
  <tr>
    <td align="center" width="50%"><a href="docs/images/screenshots/brigand.png"><img src="docs/images/screenshots/brigand.png" alt="A wounded brigand raises a hand and offers information in exchange for his life."></a><br><strong>Terms of surrender · larger dialogue text</strong></td>
    <td align="center" width="50%"><a href="docs/images/screenshots/underground.png"><img src="docs/images/screenshots/underground.png" alt="A robed figure stands in a low chamber lit by torches."></a><br><strong>Below Barovia</strong></td>
  </tr>
</table>

*Captured with separately installed game data. Original artwork belongs to its respective owners.*

## Known limitations

- Wildlife movement and disappearance remain approximate. Furniture still changes between discrete viewing angles. Floor-item coverage outside the tested areas is incomplete.
- Stone Prophet and Menzoberranzan lack some of Strahd’s interface and Escape-menu options. Each has one quick-save file. Use **F5** to save and **F9** to restore.
- Menzoberranzan combat timing after reload, companion abilities and spell defenses still need comparison with DOS.

[Report an issue](CONTRIBUTING.md) · [Release notes](RELEASE-NOTES.md) · [Build from source](native/BUILDING.md) · [Third-party notices](THIRD-PARTY-NOTICES.md) · [License](LICENSE)

MistEngine is an unofficial engine. Rights to the original games and trademarks remain with their respective owners.

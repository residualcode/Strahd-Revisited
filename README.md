# MistEngine v0.3.0-alpha · The Three Adventures

One native application runs three DOS role-playing games on Apple silicon and Windows x64. **Ravenloft: Strahd’s Possession** is the primary supported game. **Ravenloft: Stone Prophet** and **Menzoberranzan** are experimental.

## Start playing

1. Verify the player ZIP against its SHA-256 and extract the whole archive.
2. Open MistEngine.app on macOS 27 or later, or run Play.cmd on Windows x64.
3. Choose a game, select your installed DOS directory and check the files. Select Classic or Enhanced and continue. Repeat for each game you own.

See [installation and game files](INSTALL.md) for editions, optional Roland music and save locations. Keep backups. Game files and Roland ROMs are never included.

## Strahd controls

Press **B** to open the spellbook. Select a party member with the number keys and a spell tier with the left and right arrows. Click **+** on a spell row to plan a copy. Press **R** in a safe place to prepare it. When **Ready** is positive and the casting delay has passed, click the name or **Cast**. Choose a party member by name or number for a friendly spell. For an attack, click a visible enemy in Classic. In Enhanced, capture the mouse if needed, aim the crosshair and left-click. **Esc** cancels targeting.

In Classic, click the visible item and then a portrait with room in the pack. In Enhanced, capture the mouse, look down, center the crosshair on the item and left-click or press **F**. Step back if the item is below the picture. **G** switches between grid and smooth movement.

## Known limitations

- Strahd wildlife animates in place. Movement and disappearance remain approximate. Furniture changes between discrete viewing angles. The experimental Metal forest renderer is disabled.
- Stone Prophet implements both endings and exercises them with test fixtures. A legitimate campaign victory remains unverified.
- Menzoberranzan has reached both ending films in native testing. Complete DOS parity remains unverified.
- Both experimental games lack parts of Strahd's interface and Escape menu.
- Floor-item coverage outside the tested areas is incomplete. Some props are scenery.

See [release notes](RELEASE-NOTES.md), [building](native/BUILDING.md) and [third-party notices](THIRD-PARTY-NOTICES.md). This unofficial engine does not grant rights to the games or their trademarks.

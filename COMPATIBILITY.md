# Compatibility and known issues

- Both Classic and Enhanced have an automated route from a newly created party to the credits. Coverage includes changes to the party roster and both final decisions. Quick Start uses the stock party. Alternate routes, quest sequences and party combinations can still fail.
- Character creation, melee, spells, equipment, NPCs and dialogue cover a subset. Timing, movement and presentation can differ from DOS. The six pause actions are engine controls. Rest, Pray and Memorize are outside this pause menu.
- Classic uses the original dialogue panels and compact font. Enhanced offers optional spacing and a larger dialogue style. Portraits use still images. Voice timing, animated overlays and exact DOS pagination are incomplete. You start with two heroes. Recruitment and dismissal can change the roster as you travel.
- MT-32 can report an unmapped rhythm key 82 in the supplied music. That percussion hit may be silent. CM-32L handled the sampled passage without this warning.
- Directional props can change view as the camera turns in place. The original screen-position correction is approximated at the edges of the wider view. Linked props, trees and animated sprites have separate rules.
- Six native slots share campaign progress across both profiles. Keep backups of older saves and use an empty slot when upgrading. Older builds may reject saves with additional party members. DOS save import and export are unsupported. Quick Start reads stock DOS records. Loading a native save checks resource identity.
- Automated tests do not establish physical display, focus, picker or listening quality. Test the build on your own hardware before relying on it.
- Use trusted original files only. Do not mix editions or replace originals with generated files.

- Title creation uses the original artwork and prompts, with a native two-hero selection and review flow. The clock, navigation, multiclass labels and portrait controls are approximations. The original slot screen, all card transitions and audio cues are incomplete. Title music continues. Direct `--new-party` uses the quick builder. No fortune effects are added.
- The inspection camera can bypass progression. Developer saves are unsuitable for regular play. Other map names, every viewing angle, display scaling and every device/firmware combination have not been verified.

## Limits of this alpha

- Classic controls, including WASD movement, differ from DOS. Some spell and class actions, general ranged combat, resurrection, enemy spellcasting and the duration or removal of some conditions remain incomplete.
- The experimental voxel assassin turns in steps and can look flat at steep angles. The experimental Enhanced outdoor sky uses approximate masks at the horizon. Some original skies are flat by design. More natural boundaries, vegetation and further renderer polish are deferred.
- Voices require matching CD data. Some cues can interrupt one another. Slow rendering can cause audio gaps. Synthesis, mix, timing and playback on physical hardware can differ from the original.
- Save Defaults can write new graphics settings that older versions cannot read. Keep a separate settings backup. Choosing Reset Graphics and then Save Defaults clears the experimental selections. Dialogue style and stereo width last for one launch.

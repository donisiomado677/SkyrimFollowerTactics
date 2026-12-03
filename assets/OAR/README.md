# Open Animation Replacer folder

`tools\package.ps1` copies `FollowerTactics\` to
`meshes\actors\character\animations\OpenAnimationReplacer\FollowerTactics\`
in the zip.

`HandOver\GPMAOffsetAnimation.hkx` is the hand-over clip: vanilla
`mt_pointclose.hkx`, cut and edited to 45 frames at 30 fps -- the arm all
the way out on frame 20, down from frame 30, the index finger curled. It
has GP Offset Movement Animation's slot name, so OAR puts it in that slot,
and only for an actor the `FT_HandingOverPotion` condition says yes to
(src/game/OarCondition.h). `[Gesture] frames` and `handFrame` in the ini
are this clip's: change the clip, change them.

Without OAR the condition is never registered and FT gives potions at once,
with no gesture; without GP Offset Movement Animation the graph has no
offset layer (`bGPMAInstalled` false) and the same holds. Either way this
folder does nothing.

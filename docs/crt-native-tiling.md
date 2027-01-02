# CRT // native layout unit

The daily CRT previously owned two independent floating toplevels at the
same workspace center. Sway could not tile them, so repeated launches
overlapped. The explicit, runtime-only `stage_director_crt` operation
admits an exact already-mapped native chassis and Kitty actor only when
their native XDG credentials, PID, token, title/app identity and workspace
agree. It does not reuse the Social/Company authority or add a public
Wayland embedding protocol.

The two actors become the two children of a single ordinary Sway tiling
container. The CRT owner supplies the outer slot, pending configure and
scene arrangement use the same integer aperture geometry, and ordinary
workspace layout moves/resizes the unit. Each native leaf retains actual
input and focus. Child geometry commands address the outer unit; broad
criteria cannot operate twice on its two leaves. A new ordinary view is
inserted beside the unit, never into its private internal layout. Moving
to an empty workspace and normal tree squashing preserve the CRT group.
View/container destruction revokes the exact pair before pointers retire.

The paired CRT-TV launcher must negotiate the capability and maintain its
existing first-PTY admission until both exact native committed rectangles
and the actual Kitty receipt match. Older compositor builds retain the
explicit fixed-floating compatibility behavior. This patch is not a
standalone launcher deployment and does not alter the live compositor.

Private native staged SwayPX on the operator's actual Company-aware build:
two headless outputs 2560×1440 and 1360×768; actual installed autotiling,
two real CRT/Pretty Kitty/Zellij sessions and an ordinary tiled neighbor.
Each output passed nonoverlap, native aperture rectangles, first/final PTY
receipt, the group moving together to an empty other-output workspace and
explicit retained-session reattach there, ordinary neighbor retained.
The companion CRT-TV native test is the executable integration witness.

# Projector launch custody (A1)

One compositor-owned `wl_client` reservation, one explicit Projector purpose, and
a nonreusable epoch. An ordinary client cannot match it, even at the same UID.
Both socket ends are close-on-exec until a future reviewed launcher deliberately
passes the child end. Disconnect/retirement revokes the connection; reallocation
does not restore an old epoch. The optional source build is default-off.

This increment has **no caller, child process launch, role/geometry grant, public
Wayland global, IPC or input hook**. It leaves the existing startup untouched.
In particular, using this source in CI does not start Quickshell or alter its
keyboard policy. Keep Projector release-only.

Next: reviewed Qt bridge entry installed with matching Qt/Quickshell ABI,
compositor-supervised launch inheriting this FD on the same QPA connection, and
exact validated Projector layer/root binding. Never admit on UID, advertised
name, or borrowed PID. The later Super gesture will need its own opt-in, real
isolated qualification, and settled native popup focus policy.

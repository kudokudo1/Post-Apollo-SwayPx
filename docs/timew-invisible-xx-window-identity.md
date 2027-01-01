# Invisible TimeW window identity: Chromium 152 native XX trial

Brave 1.94.121 embeds Chromium 152.0.7977.83. This release contains
experimental XX session management in Ozone, behind the default-off
`WaylandSessionManagement` feature. It stores a compositor-provided
session ID in its existing session serialization. On restoration it sends
the prior browser window ID to the real xdg_toplevel before first commit;
on first configure it removes the prior protocol object and adds a fresh
runtime window number. No app tab, title, URL, marker, extension or browser
profile parser is needed.

Sources (exact release):
- https://brave.com/latest/release-1_94_121/
- https://github.com/chromium/chromium/blob/152.0.7977.83/ui/base/ui_base_features.cc
- https://github.com/chromium/chromium/blob/152.0.7977.83/chrome/browser/sessions/session_service_base.cc
- https://github.com/chromium/chromium/blob/152.0.7977.83/ui/ozone/platform/wayland/host/wayland_toplevel_window.cc
- https://github.com/chromium/chromium/blob/152.0.7977.83/third_party/wayland-protocols/unstable/session-management/xx-session-management-v1.xml
  Vendored unchanged, SHA256 44598db2469011d2457d88c6e2f7c48fef4f79c71ce7764b0d14de8ab981cf03, original MIT-style notice retained.

This is a **default-off, explicit, exact-browser, identity-only trial**.
No geometry, position, focus, launch, tab/session-content or grant operation
is implemented. No claim of full XDG session management. The protocol global
is advertised only when the operator supplied private state directory,
exact admitted installed executable and app ID and enabled the trial.
A Linux SO_PEERPIDFD liveness witness plus Unix peer UID and executable
inode/path check gates discovery, bind, requests and mapped readback;
unsupported kernel/peer refuses. Only the native xdg_toplevel on that exact
connection may obtain a receipt. It is not a protected UC grant.
On restore/rekey an opaque identity may transfer only through that same
actual initial unmapped surface, after removal of the old name, and only
once. Unrelated windows, reused numeric names, missing old records and
dummy removal-only surfaces never substitute an identity. No WM state
restore event is emitted because this trial does not apply geometry.

Persistent data is bounded, owner-only and locked against concurrent
compositors in a deliberate private directory. It contains the registered
browser executable/app scope, opaque random session and window tokens and
numeric browser window names; no addresses, titles, tabs or profile
paths. Atomic replace and fsync; corruption refuses. The raw browser-side
session token is not exposed in get_tree. Only an opaque per-window
identity appears on the currently mapped exact xdg_shell view.
Explicit session/window removal revokes stored identity; compositor or
connection teardown retires native associations. Ordinary program-driven
toplevel destruction follows the XX protocol removal semantics and may
remove continuity. The exact packaged client and graceful-vs-crash/logout
lifecycle remain qualification questions, not assumptions.

The focused CI builds the actual private compositor, drives an independent
native XX client across two compositor boots and first-configure rekey,
then uses the exact official Brave 1.94.121 package (pinned published
SHA256 and official keyring dependency 1.20 pinned to its published SHA256)
with committed synthetic loopback pages and a clean Linux browser end-session
before the private compositor restart. The earlier compositor-first trial
proved two receipts on real Brave SAVE and both persisted in the owner, but
Brave opened only one fresh window and sent no restore request after the
crash. Chromium 152 explicitly blocks automatic post-crash session restore
even with `--restore-last-session`; it handles Linux SIGTERM through
`chrome::SessionEnding` to flush its own session and terminate. See:
- https://github.com/chromium/chromium/blob/152.0.7977.83/chrome/common/chrome_switches.cc
- https://github.com/chromium/chromium/blob/152.0.7977.83/chrome/browser/chrome_browser_main_posix.cc
- https://github.com/chromium/chromium/blob/152.0.7977.83/chrome/browser/lifetime/application_lifetime_desktop.cc

The private trial uses that browser-owned clean end-session route; no
production logout ordering or browser flag is changed here.
No user profile, running desktop, live flags, browser modification or
automatic Time Machine action. Only after qualified evidence and a
separate explicit integration decision should TimeW consume the opaque
receipt. Newer Chromium uses the staging xdg-session-management protocol
and fresh-session migration; that is a separate compatibility target.

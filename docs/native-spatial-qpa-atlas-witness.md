# Stage Director exact QPA-to-Atlas fixture (dependent on native witness #247)

Uses the pinned SwayPX Nix Qt/Quickshell runtime and matching private QPA build
headers (checks exact build/runtime Qt version, not a claim about a Fedora
installation). The QML fixture borrows the actual QQuickWindow's wl_surface
and Qt-owned display, verifies exact item/window and private launcher peer
credentials, and sends only its native root ID over the inherited control
socket. The compositor resolves the layer role internally on the exact
prequalified client. No namespace discovery, movement binding, focus or
execution authority. A same-client sibling's QQuickItem is refused.

The actual Post Apollo Atlas component and validation policy are checked out at
`7e732834f75a540d4c44984ffee8a59ae86f6fc3` (separate core draft projection). The reserved top strip makes
native configured y differ from requested y. The fixture requires the real
native receipt, the actual Atlas text for configured/committed/unverified,
retirement after native unmap, stale-generation refusal after remap, and
fresh-generation admission. A transport failure is not accepted as revocation.

This is a disposable test port, not a production protocol. It uses inherited
launcher sockets and no new Wayland global. Production integration still
requires a same-client owner-admitted read-only transport and a trusted session
lifetime service, not this fixture. No host dependency install, active
compositor changes, runtime placement/writer changes or merge.

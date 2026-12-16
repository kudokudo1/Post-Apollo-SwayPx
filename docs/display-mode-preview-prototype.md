# Display mode preview prototype

This internal primitive is deliberately **not linked into the installed
compositor and not reachable through IPC or Wayland**. The native test uses
a real libwayland compositor-side event loop and an injected output backend
fixture, not a production compositor session or a live monitor. There are no
Sway config writes. The 15-second production interval is overridden only when
compiling the fixture.

## Native boundary before enabling Preview

- One compositor owns one guard and the monotonic rollback timer. Disappearing
  UI clients cannot cancel the timer. Keep/Revert consume the token; it is
  an internal sequence, not authentication. A future narrow typed ingress
  must bind Keep/Revert to the original session and authorized caller.
- Read a nonzero compositor session generation and a non-reused output lifetime
  identity. Exact advertised resolution/refresh tuple only on a live powered
  physical output; reject duplicates, custom modes, virtual outputs and
  unresolved display policy. Generations advance on external hotplug, policy,
  power and layout changes (including a change away and back), not cursor/input
  events. The backend must guard test and synchronously re-check in its apply
  operation, with no nested event-loop dispatch.
- Test and apply through a single-output mode-only path. Do not reuse the
  generic output-management full-config replay: it stores explicit x/y and can
  turn an automatic layout into a pinned one. Also do not inherit automatic
  scale recalculation or accept an alternative mode after a failed exact test.
  Preserve other attributes, and keep auto-position policies intact while
  allowing naturally recomputed positions if the new size calls for it.
- Commit distinguishes known refusal (no write) from unknown outcome; the
  latter never guesses ownership. Readback must come from the exact successful
  commit and confirm both selected mode and unchanged policy. Rollback must
  compare with that committed generation and not overwrite external changes.
  Keep changes only the active session; compositor exit does not save settings.
- Qualify the backend in a disposable compositor with synthetic **advertised**
  modes (stock headless custom modes do not qualify). Cover untouched fixed and
  automatic position policies, scaling, transform, power and adaptive sync;
  stale generation, display removal/replug, external mode/power changes,
  unrelated external changes, timeout, UI death, failed/ambiguous commit,
  and state readback. Leave CPU++ Preview disabled until that end-to-end proof.

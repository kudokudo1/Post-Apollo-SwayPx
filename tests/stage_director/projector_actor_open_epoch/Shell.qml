import QtQuick
import Quickshell
import Quickshell.Wayland
import PrivateProof 1.0
import "widgets"
ShellRoot {
 Witness { id: proof }
 ProjectorW {
  id: first
  menuOpen: true
  WlrLayershell.namespace: "pa-qualification-projector"
 }
 PanelWindow {
  visible: true; color: "#55cc5a"; implicitWidth: 180; implicitHeight: 100
  anchors { bottom: true; right: true }
  WlrLayershell.layer: WlrLayer.Overlay
  WlrLayershell.namespace: "pa-qualification-projector-sibling"
  Item { id: siblingSurfaceItem; anchors.fill: parent }
 }
 PanelWindow {
  id: reserve
  visible: true; color: "#232323"; implicitHeight: 36; exclusiveZone: 36
  anchors { top: true; left: true; right: true }
  WlrLayershell.layer: WlrLayer.Top
  WlrLayershell.namespace: "pa-qualification-reserved"
 }
 Timer {
  interval: 50; running: true; repeat: true
  property int ticks: 0
  onTriggered: {
    ++ticks; var resourceIds = ticks <= 10 ? proof.report(first.contentItem, siblingSurfaceItem) : [];
    if (resourceIds.length === 2) {
      if (ticks <= 10) console.info("PROJECTOR_REAL_QWINDOW", resourceIds[0], resourceIds[1]);
    }
    if (ticks === 55) { first.menuOpen = false; if (proof.closeEpoch()) console.info("ACTUAL_PROJECTOR_CLOSED_MAPPED", first.visible, first.menuOpen); }
    if (ticks === 60 && proof.oldLeaseRejected()) console.info("ACTUAL_PROJECTOR_CLOSED_EPOCH_STALE");
    if (ticks === 90) first.menuOpen = true;
    if (ticks === 96 && proof.reopenNewEpoch()) console.info("ACTUAL_PROJECTOR_REOPENED_NEW_EPOCH");
    if (ticks === 56) { reserve.exclusiveZone = 56; reserve.implicitHeight = 56; console.info("PROJECTOR_WORKAREA_EXPANDED"); }
    if (ticks === 120) { first.visible = false; console.info("PROJECTOR_HIDE"); }
    if (ticks === 145) { first.visible = true; console.info("PROJECTOR_REMAP"); }
    if (ticks === 155 && proof.latestLeaseRejected()) console.info("PROJECTOR_ACTOR_OLD_LEASE_REFUSED");
    if (ticks >= 230) Qt.quit();
  }
 }
}
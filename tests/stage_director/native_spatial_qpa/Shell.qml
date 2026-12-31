import QtQuick
import Quickshell
import Quickshell.Wayland
import NativeSpatialProbe 1.0
import "core/services/tesseract/NativeSpatialObservationPolicy.js" as NativePolicy
import "core/services/tesseract/SpatialWidgetRegistryPolicy.js" as RegistryPolicy
import "core/widgets" as CoreWidgets

ShellRoot {
    id: fixture
    property int step: 0
    property int ticks: 0
    property var gate: null
    property var first: null
    property var row: null
    property bool began: false
    function require(ok,label) {
        if (!ok) { console.error("SD_QPA_SPATIAL_FAIL",label); Qt.exit(1); }
        return ok;
    }
    function requested() { return RegistryPolicy.observe("fixture-widget","FIXTURE WIDGET",target,"layer"); }
    function find(item, name) {
        if (!item) return null;
        if (item.objectName===name) return item;
        for (const child of item.children || []) {
            const result=find(child,name);
            if (result) return result;
        }
        return null;
    }
    PanelWindow {
        id: reservation
        visible: true; color: "#303030"
        implicitHeight: 36
        anchors { top: true; left: true; right: true }
        exclusiveZone: 36
        WlrLayershell.layer: WlrLayer.Top
        WlrLayershell.namespace: "ci-qpa-spatial-reservation"
    }
    PanelWindow {
        id: target
        property bool menuOpen: visible
        visible: false; color: "#406070"
        implicitWidth: 320; implicitHeight: 240
        anchors { top: true; left: true }
        margins { top: 41; left: 53 }
        exclusiveZone: 0
        WlrLayershell.layer: WlrLayer.Overlay
        WlrLayershell.namespace: "ci-qpa-spatial-same-namespace"
        Item { id: exactTarget; anchors.fill: parent }
    }
    PanelWindow {
        id: atlasWindow
        visible: true; color: "#202020"; implicitWidth: 480; implicitHeight: 420
        anchors { bottom: true; right: true }
        exclusiveZone: 0
        WlrLayershell.layer: WlrLayer.Overlay
        WlrLayershell.namespace: "ci-qpa-spatial-same-namespace"
        Item {
            id: sibling
            anchors.fill: parent
            CoreWidgets.PrismWidgetAtlas {
                id: atlas; width: parent.width
                rows: fixture.row ? [fixture.row] : []
            }
        }
    }
    NativeProbe { id: probe; owner: exactTarget }
    Timer {
        interval: 100; repeat: true; running: true
        onTriggered: {
            if (++fixture.ticks > 180) { fixture.require(false,"deadline step "+fixture.step); return; }
            if (fixture.step===0) {
                if (fixture.ticks<6) return;
                target.visible=true; fixture.step=1;
            } else if (fixture.step===1) {
                const receipt=probe.read(exactTarget);
                if (!receipt.state) return;
                const req=fixture.requested();
                if (!req.rect || !fixture.require(req.output===receipt.outputName &&
                        receipt.configuredGlobalRect.x===53 && receipt.configuredGlobalRect.y===77 &&
                        req.rect.y===41 && receipt.configuredGlobalRect.width===320 &&
                        receipt.configuredGlobalRect.height===240 &&
                        receipt.committedClientSize.width===320 && receipt.committedClientSize.height===240,
                        "actual native geometry differs from requested due top reservation: "+JSON.stringify([req,receipt]))) return;
                if (!fixture.require(!probe.read(sibling).state,"same-client sibling refused")) return;
                fixture.first=receipt;
                fixture.gate=NativePolicy.createGate(probe,exactTarget,"fixture-widget",
                    receipt.compositorSession,receipt.mountGeneration,receipt.outputName);
                if (!fixture.require(fixture.gate && fixture.gate.read(probe,exactTarget,receipt),"receipt admission")) return;
                fixture.row=fixture.gate.project(exactTarget,req);
                console.info("SD_QPA_SPATIAL_RECEIPT",JSON.stringify(receipt));
                fixture.step=2;
            } else if (fixture.step===2) {
                const text=fixture.find(atlas,"nativeSpatialAtlasReceipt");
                if (!text || !text.visible) return;
                if (!fixture.require(text.text.includes("NATIVE CONFIGURED // X 53 / Y 77") &&
                        text.text.includes("CLIENT COMMITTED // 320") &&
                        text.text.includes("PRESENTATION UNVERIFIED") &&
                        fixture.row.rect.y===41,"actual Atlas display")) return;
                target.visible=false; fixture.step=3;
            } else if (fixture.step===3) {
                const revoked=probe.hiddenRevocation(exactTarget);
                if (!revoked.state) return;
                if (!fixture.require(fixture.gate.read(probe,exactTarget,revoked) &&
                        !fixture.gate.snapshot() && probe.oldRefused(),"native unmap revoked exact receipt")) return;
                fixture.row=fixture.gate.project(exactTarget,fixture.requested());
                fixture.step=4;
            } else if (fixture.step===4) {
                const text=fixture.find(atlas,"nativeSpatialAtlasReceipt");
                if (!fixture.require(!fixture.row.nativeConfiguredRect && (!text || !text.visible),
                        "Atlas removed stale configured geometry")) return;
                target.visible=true; fixture.step=5;
            } else if (fixture.step===5) {
                const receipt=probe.read(exactTarget);
                if (!receipt.state) return;
                if (!fixture.require(receipt.mountGeneration!==fixture.first.mountGeneration &&
                        probe.oldRefused() && !fixture.gate.read(probe,exactTarget,receipt),
                        "old generation rejected after actual QPA remap")) return;
                const gate=NativePolicy.createGate(probe,exactTarget,"fixture-widget",
                    receipt.compositorSession,receipt.mountGeneration,receipt.outputName);
                if (!fixture.require(gate && gate.read(probe,exactTarget,receipt),"fresh native generation")) return;
                fixture.gate=gate; fixture.row=gate.project(exactTarget,fixture.requested());fixture.step=6;
            } else if (fixture.step===6) {
                const text=fixture.find(atlas,"nativeSpatialAtlasReceipt");
                if (!text || !text.visible) return;
                console.info("SD_QPA_SPATIAL_ATLAS_PASS actual_qpa=1 native_geometry=1 requested_separate=1 sibling_refused=1 unmap_revoked=1 fresh_generation=1 authority=NONE");
                Qt.quit();
            }
        }
    }
}

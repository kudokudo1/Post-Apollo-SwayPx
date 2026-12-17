#include <QGuiApplication>
#include <QQuickItem>
#include <QQuickWindow>
#include <QQmlExtensionPlugin>
#include <QtQml>
#include <qpa/qplatformnativeinterface.h>
#include <wayland-client.h>
#include <sys/socket.h>
#include <unistd.h>
#include <cstring>

#if QT_VERSION != QT_VERSION_CHECK(6, 11, 2)
#error "This disposable witness requires the exact Qt 6.11.2 QPA headers"
#endif

namespace {
struct SurfaceHandle {
    wl_display *display;
    wl_surface *surface;
};

// This returns a borrowed object. It is valid only on the GUI thread during
// the call. Never store the pointer across exposure/map generation changes.
SurfaceHandle surfaceFor(QQuickWindow *window) {
    if (!window || !window->isExposed() || QGuiApplication::platformName() != "wayland")
        return {};
    auto *native = qGuiApp->nativeInterface<QNativeInterface::QWaylandApplication>();
    auto *qpa = QGuiApplication::platformNativeInterface();
    if (!native || !qpa || !native->display())
        return {};
    auto *display = native->display();
    if (qpa->nativeResourceForWindow("display", window) != display)
        return {};
    auto *surface = static_cast<wl_surface *>(qpa->nativeResourceForWindow("surface", window));
    if (!surface || std::strcmp(wl_proxy_get_class(reinterpret_cast<wl_proxy *>(surface)), "wl_surface"))
        return {};
    return {display, surface};
}

class ExactWindow final {
    QPointer<QQuickItem> owner_;
    QPointer<QQuickWindow> window_;
public:
    explicit ExactWindow(QQuickItem &owner) : owner_(&owner), window_(owner.window()) {}
    SurfaceHandle resolve(QQuickItem *candidate) const {
        if (!owner_ || !window_ || candidate != owner_ || owner_->window() != window_)
            return {};
        return surfaceFor(window_);
    }
};
}

class Witness : public QObject {
    Q_OBJECT
public:
    using QObject::QObject;
    Q_INVOKABLE QVariantList report(QQuickItem *primary, QQuickItem *sibling) {
        // The disposable launcher has already checked parent provenance and
        // the actual inherited socket. PID here verifies the private harness;
        // it is not authorization or a product registration credential.
        if (std::strcmp(qVersion(), QT_VERSION_STR) ||
            !primary || !sibling || primary->window() == sibling->window())
            return {};
        ExactWindow endpoint(*primary);
        const auto a = endpoint.resolve(primary);
        if (endpoint.resolve(sibling).surface)
            qFatal("Exactly scoped endpoint returned a sibling surface");
        if (!a.surface)
            return {};
        struct ucred peer{};
        socklen_t len = sizeof(peer);
        if (getsockopt(wl_display_get_fd(a.display), SOL_SOCKET, SO_PEERCRED, &peer, &len) ||
            peer.uid != getuid() || peer.pid != qEnvironmentVariableIntValue("PA_PROJECTOR_PRIVATE_PID"))
            return {};
        // Observation only: log actual second surface to match native Wayland
        // protocol roles. The endpoint just proved it refused this sibling.
        const auto b = surfaceFor(sibling->window());
        if (b.display != a.display || !b.surface || a.surface == b.surface)
            return {};
        return {QVariant(wl_proxy_get_id(reinterpret_cast<wl_proxy *>(a.surface))),
                QVariant(wl_proxy_get_id(reinterpret_cast<wl_proxy *>(b.surface)))};
    }
};

class Plugin : public QQmlExtensionPlugin {
    Q_OBJECT
    Q_PLUGIN_METADATA(IID "org.qt-project.Qt.QQmlExtensionInterface")
    void registerTypes(const char *uri) override { qmlRegisterType<Witness>(uri, 1, 0, "Witness"); }
};
#include "Witness.moc"

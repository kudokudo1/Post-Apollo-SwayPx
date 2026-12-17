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
#include <cstdint>
#include <sys/time.h>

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

static std::uint32_t registerCall(int fd, std::uint32_t op, std::uint32_t sid, std::uint32_t epoch=1) {
    const std::uint32_t frame[4] = {1, op, sid, epoch};
    std::uint32_t response = 0;
    if (send(fd, frame, sizeof frame, MSG_NOSIGNAL) != sizeof frame ||
        recv(fd, &response, sizeof response, MSG_TRUNC) != sizeof response)
        return 0;
    return response;
}

class Witness : public QObject {
    Q_OBJECT
public:
    using QObject::QObject;
    Q_INVOKABLE bool closeEpoch() {
        const int fd=qEnvironmentVariableIntValue("PA_PROJECTOR_NATIVE_REGISTRATION");
        return oldSurfaceId_ && fd>=3 && registerCall(fd,3,oldSurfaceId_,1)==1;
    }
    Q_INVOKABLE bool reopenNewEpoch() {
        const int fd=qEnvironmentVariableIntValue("PA_PROJECTOR_NATIVE_REGISTRATION");
        return oldSurfaceId_ && fd>=3 &&
            registerCall(fd,1,oldSurfaceId_,1)==5 &&
            registerCall(fd,1,oldSurfaceId_,2)==1 &&
            registerCall(fd,2,oldSurfaceId_,1)==5 &&
            registerCall(fd,2,oldSurfaceId_,2)==1;
    }
    Q_INVOKABLE bool latestLeaseRejected() {
        const int fd=qEnvironmentVariableIntValue("PA_PROJECTOR_NATIVE_REGISTRATION");
        return oldSurfaceId_ && fd>=3 && registerCall(fd,2,oldSurfaceId_,2)==5;
    }
    Q_INVOKABLE bool oldLeaseAccepted() {
        const int fd=qEnvironmentVariableIntValue("PA_PROJECTOR_NATIVE_REGISTRATION");
        return oldSurfaceId_ && fd>=3 && registerCall(fd,2,oldSurfaceId_)==1;
    }
    Q_INVOKABLE bool oldLeaseRejected() {
        const int fd=qEnvironmentVariableIntValue("PA_PROJECTOR_NATIVE_REGISTRATION");
        return oldSurfaceId_ && fd>=3 && registerCall(fd,2,oldSurfaceId_)==5;
    }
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
        const int fd = qEnvironmentVariableIntValue("PA_PROJECTOR_NATIVE_REGISTRATION");
        struct ucred registrationPeer{};
        len = sizeof(registrationPeer);
        if (fd < 3 || getsockopt(fd, SOL_SOCKET, SO_PEERCRED, &registrationPeer, &len) ||
            registrationPeer.pid != peer.pid || registrationPeer.uid != peer.uid)
            return {};
        const timeval deadline{2, 0};
        if (setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &deadline, sizeof(deadline)))
            return {};
        const auto aid=wl_proxy_get_id(reinterpret_cast<wl_proxy *>(a.surface));
        const auto bid=wl_proxy_get_id(reinterpret_cast<wl_proxy *>(b.surface));
        if (registerCall(fd,1,aid)!=1)
            return {};
        if (registerCall(fd,1,bid)!=4 || registerCall(fd,2,aid)!=1)
            qFatal("Private native registration failed sibling or exact verify gate");
        oldSurfaceId_=aid; qInfo("PROJECTOR_ACTOR_SIDECHANNEL_ACCEPTED");
        return {QVariant(wl_proxy_get_id(reinterpret_cast<wl_proxy *>(a.surface))),
                QVariant(wl_proxy_get_id(reinterpret_cast<wl_proxy *>(b.surface)))};
    }
private:
    std::uint32_t oldSurfaceId_ = 0;
};

class Plugin : public QQmlExtensionPlugin {
    Q_OBJECT
    Q_PLUGIN_METADATA(IID "org.qt-project.Qt.QQmlExtensionInterface")
    void registerTypes(const char *uri) override { qmlRegisterType<Witness>(uri, 1, 0, "Witness"); }
};
#include "Witness.moc"

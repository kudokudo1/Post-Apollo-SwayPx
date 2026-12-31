#include <QGuiApplication>
#include <QQuickItem>
#include <QQuickWindow>
#include <QQmlExtensionPlugin>
#include <QtQml/qqml.h>
#include <QPointer>
#include <QVariantMap>
#include <qpa/qplatformnativeinterface.h>
#include <wayland-client.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#include <cstring>
#include <cstdint>

struct Request { uint32_t op, client, root, role; uint64_t generation; };
struct Sample {
    uint32_t status, revision;
    uint64_t generation;
    int32_t x,y,width,height,committed_width,committed_height;
    char output[64];
};
static_assert(sizeof(Request)==24 && sizeof(Sample)==104);
class NativeProbe : public QObject {
    Q_OBJECT
    Q_PROPERTY(QQuickItem *owner READ owner WRITE setOwner NOTIFY ownerChanged)
    QPointer<QQuickItem> owner_;
    QPointer<QQuickWindow> boundWindow_;
    uint32_t root_=0, oldRoot_=0, lastRevision_=0;
    uint64_t generation_=0, oldGeneration_=0;
    QString output_;
    QString session_=qEnvironmentVariable("SD_QPA_SPATIAL_SESSION");
    int fd_=qEnvironmentVariableIntValue("SD_QPA_SPATIAL_CONTROL");
    mutable bool transportFailed_=false;
    int peer_=qEnvironmentVariableIntValue("SD_QPA_SPATIAL_PEER");
    bool peerMatches(int fd) const {
        struct ucred cred{};
        socklen_t len=sizeof cred;
        return fd>=3 && peer_>1 && !getsockopt(fd,SOL_SOCKET,SO_PEERCRED,&cred,&len)
            && cred.pid==peer_ && cred.uid==getuid() && cred.gid==getgid();
    }
    bool enabled() const {
        return !transportFailed_ && qEnvironmentVariable("CI")=="true" && qEnvironmentVariable("GITHUB_ACTIONS")=="true"
            && qEnvironmentVariable("SD_QPA_SPATIAL")=="1" && !session_.isEmpty()
            && !std::strcmp(qVersion(),QT_VERSION_STR) && peerMatches(fd_);
    }
    uint32_t surfaceId(QQuickItem *item) const {
        if (!enabled() || !owner_ || item!=owner_ || !owner_->window()
                || !owner_->window()->isExposed() || QGuiApplication::platformName()!="wayland")
            return 0;
        auto *window=owner_->window();
        auto *native=qGuiApp->nativeInterface<QNativeInterface::QWaylandApplication>();
        auto *qpa=QGuiApplication::platformNativeInterface();
        if(!native || !qpa || !native->display() ||
           qpa->nativeResourceForWindow("display",window)!=native->display() ||
           !peerMatches(wl_display_get_fd(native->display()))) return 0;
        auto *surface=static_cast<wl_surface *>(qpa->nativeResourceForWindow("surface",window));
        if(!surface || std::strcmp(wl_proxy_get_class(reinterpret_cast<wl_proxy *>(surface)),"wl_surface"))
            return 0;
        return wl_proxy_get_id(reinterpret_cast<wl_proxy *>(surface));
    }
    Sample call(uint32_t op,uint32_t root,uint64_t generation,bool *delivered=nullptr) const {
        Sample result{};
        if (delivered) *delivered=false;
        if(!enabled() || !root) return result;
        timeval deadline{0,500000};
        if(setsockopt(fd_,SOL_SOCKET,SO_RCVTIMEO,&deadline,sizeof deadline)) { transportFailed_=true; return result; }
        // The exact same-client root is all QPA knows. The compositor derives role.
        Request request{op,0,root,0,generation};
        if(send(fd_,&request,sizeof request,MSG_NOSIGNAL)!=sizeof request ||
           recv(fd_,&result,sizeof result,MSG_TRUNC)!=sizeof result) { transportFailed_=true; return {}; }
        if (delivered) *delivered=true;
        return result;
    }
    QVariantMap envelope(uint64_t generation,uint32_t revision,const QString &output,const QString &state) const {
        return {{"widgetMountId","fixture-widget"},{"compositorSession",session_},
            {"mountGeneration",QString("native-%1").arg(static_cast<qulonglong>(generation))},{"outputName",output},
            {"geometryRevision",revision},{"state",state}};
    }
public:
    using QObject::QObject;
    QQuickItem *owner() const { return owner_; }
    void setOwner(QQuickItem *item) {
        if(!owner_ && !generation_ && !oldGeneration_ && item) { owner_=item; emit ownerChanged(); }
    }
    Q_SIGNAL void ownerChanged();
    Q_INVOKABLE QVariantMap read(QQuickItem *item) {
        const auto id=surfaceId(item);
        if(!id || (generation_ && (id!=root_ || item->window()!=boundWindow_))) return {};
        const Sample s=call(generation_?2:1,id,generation_);
        if(s.status!=1 || !s.generation || !s.revision || !std::memchr(s.output,0,sizeof s.output)) return {};
        if(generation_ && (s.generation!=generation_ || s.revision<=lastRevision_)) return {};
        generation_=s.generation; root_=id; lastRevision_=s.revision; boundWindow_=item->window();
        output_=QString::fromUtf8(s.output);
        auto receipt=envelope(generation_,lastRevision_,output_,"MAPPED_CONFIGURED");
        receipt["configuredGlobalRect"]=QVariantMap{{"x",s.x},{"y",s.y},{"width",s.width},{"height",s.height}};
        receipt["committedClientSize"]=QVariantMap{{"width",s.committed_width},{"height",s.committed_height}};
        return receipt;
    }
    Q_INVOKABLE QVariantMap hiddenRevocation(QQuickItem *item) {
        if(!enabled() || item!=owner_ || !generation_ || !lastRevision_ ||
            (item->window() && item->window()->isExposed())) return {};
        bool delivered=false;
        if(call(2,root_,generation_,&delivered).status!=0 || !delivered) return {};
        auto receipt=envelope(generation_,lastRevision_+1,output_,"REVOKED");
        oldGeneration_=generation_; oldRoot_=root_;
        generation_=0; root_=0; lastRevision_=0; boundWindow_=nullptr;
        return receipt;
    }
    Q_INVOKABLE bool oldRefused() const {
        bool delivered=false;
        return oldGeneration_ && oldRoot_ && call(2,oldRoot_,oldGeneration_,&delivered).status==0 && delivered;
    }
};
class NativeProbePlugin : public QQmlExtensionPlugin {
    Q_OBJECT
    Q_PLUGIN_METADATA(IID QQmlExtensionInterface_iid)
    void registerTypes(const char *uri) override { qmlRegisterType<NativeProbe>(uri,1,0,"NativeProbe"); }
};
#include "NativeProbe.moc"

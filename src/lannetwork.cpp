#include "lannetwork.h"

#include <QHostAddress>
#include <QJsonDocument>
#include <QNetworkAddressEntry>
#include <QNetworkInterface>
#include <QRandomGenerator>
#include <algorithm>

namespace {
const char* const kAlphabet = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";
const QByteArray kPingLine = "{\"type\":\"ping\"}\n";
}  // namespace

const char* LanNetwork::codeAlphabet() { return kAlphabet; }

LanNetwork::LanNetwork(QObject* parent) : QObject(parent) {
    clock_.start();

    connectTimer_.setSingleShot(true);
    connect(&connectTimer_, &QTimer::timeout, this, [this]() {
        if (isHost || isConnected || !client_) return;
        postStatus(QStringLiteral("No answer from ") + tryAddresses_.value(tryIdx_));
        lastError = QStringLiteral("HOST NOT RESPONDING");
        ++tryIdx_;
        tryNextAddress();
    });

    heartbeatTimer_.setInterval(1000);
    connect(&heartbeatTimer_, &QTimer::timeout, this, &LanNetwork::onHeartbeatTick);

    beaconTimer_.setInterval(1000);
    connect(&beaconTimer_, &QTimer::timeout, this, &LanNetwork::sendBeaconPacket);
}

LanNetwork::~LanNetwork() {
    disconnectAll();
    stopBeacon();
    stopListen();
}

QString LanNetwork::codeFromIp(const QString& ip) {
    const QStringList p = ip.split(QLatin1Char('.'));
    if (p.size() != 4) return QString();
    bool okC = false, okD = false;
    const int c = p[2].toInt(&okC);
    const int d = p[3].toInt(&okD);
    if (!okC || !okD) return QString();
    int v = (c & 255) * 256 + (d & 255);
    QString out(4, QLatin1Char('A'));
    for (int i = 3; i >= 0; --i) {
        out[i] = QLatin1Char(kAlphabet[v % 32]);
        v /= 32;
    }
    return out;
}

QString LanNetwork::ipFromCode(const QString& code, const QString& myIp) {
    if (code.size() != 4) return QString();
    int v = 0;
    const QString up = code.toUpper();
    const QString alpha = QString::fromLatin1(kAlphabet);
    for (QChar ch : up) {
        const int idx = alpha.indexOf(ch);
        if (idx < 0) return QString();
        v = v * 32 + idx;
    }
    if (v > 65535) return QString();
    const QStringList p = myIp.split(QLatin1Char('.'));
    if (p.size() != 4) return QString();
    return QStringLiteral("%1.%2.%3.%4").arg(p[0], p[1]).arg(v / 256).arg(v % 256);
}

void LanNetwork::postStatus(const QString& msg) {
    statusMessage = msg;
}

int LanNetwork::maxRemote() const {
    return std::min(MAX_PEERS, std::max(1, maxPlayers - 1));
}

QString LanNetwork::randomCode() const {
    QString sb;
    sb.reserve(4);
    for (int i = 0; i < 4; ++i) {
        sb.append(QLatin1Char(kAlphabet[QRandomGenerator::global()->bounded(32)]));
    }
    return sb;
}

void LanNetwork::pushEvent(const QString& type, int peerId, const QString& reason) {
    QJsonObject o;
    o.insert(QStringLiteral("type"), type);
    o.insert(QStringLiteral("_peerId"), peerId);
    if (!reason.isEmpty()) o.insert(QStringLiteral("reason"), reason);
    incoming_.enqueue(o);
}

void LanNetwork::sendRaw(QTcpSocket* sock, const QByteArray& line, bool droppable) {
    if (!sock || sock->state() != QAbstractSocket::ConnectedState) return;
    if (droppable && sock->bytesToWrite() > 8192) return;
    sock->write(line);
}

bool LanNetwork::startHost(int port) {
    disconnectAll();
    server_ = new QTcpServer(this);
    connect(server_, &QTcpServer::newConnection, this, &LanNetwork::handleAccept);
    if (!server_->listen(QHostAddress::AnyIPv4, static_cast<quint16>(port))) {
        lastError = server_->errorString();
        postStatus(QStringLiteral("Failed to host: ") + lastError);
        delete server_;
        server_ = nullptr;
        isHost = false;
        return false;
    }
    isHost = true;
    localPlayerId = 0;
    lastError.clear();
    const QString myIp = getLocalIpAddress();
    const QString c = myIp.isEmpty() ? QString() : codeFromIp(myIp);
    hostCode = c.isEmpty() ? randomCode() : c;
    postStatus(QStringLiteral("Hosting on %1:%2  code %3").arg(myIp.isEmpty() ? QStringLiteral("?") : myIp).arg(port).arg(hostCode));
    heartbeatTimer_.start();
    return true;
}

void LanNetwork::handleAccept() {
    while (server_ && server_->hasPendingConnections()) {
        QTcpSocket* sock = server_->nextPendingConnection();
        if (!sock) continue;
        sock->setSocketOption(QAbstractSocket::LowDelayOption, 1);

        if (peers_.size() >= maxRemote()) {
            QJsonObject rej;
            rej.insert(QStringLiteral("type"), QStringLiteral("reject"));
            rej.insert(QStringLiteral("reason"), QStringLiteral("ROOM IS FULL"));
            sock->write(QJsonDocument(rej).toJson(QJsonDocument::Compact) + "\n");
            sock->flush();
            sock->disconnectFromHost();
            sock->deleteLater();
            continue;
        }

        int id = 1;
        while (id <= MAX_PEERS && peers_.contains(id)) ++id;
        auto* peer = new PeerConn;
        peer->id = id;
        peer->sock = sock;
        peer->lastRxMs = clock_.elapsed();
        peers_.insert(id, peer);

        const int g = gen_;
        connect(sock, &QTcpSocket::readyRead, this, [this, id, g]() {
            if (g == gen_) onPeerReadyRead(id);
        });
        connect(sock, &QTcpSocket::disconnected, this, [this, id, g]() {
            if (g == gen_) onPeerDisconnected(id);
        });

        QJsonObject welcome;
        welcome.insert(QStringLiteral("type"), QStringLiteral("welcome"));
        welcome.insert(QStringLiteral("playerId"), id);
        welcome.insert(QStringLiteral("protocol"), PROTOCOL_VERSION);
        sendRaw(sock, QJsonDocument(welcome).toJson(QJsonDocument::Compact) + "\n", false);

        pushEvent(QStringLiteral("_joined"), id);
        postStatus(QStringLiteral("Player %1 connected").arg(id + 1));
    }
}

void LanNetwork::onPeerReadyRead(int peerId) {
    PeerConn* peer = peers_.value(peerId, nullptr);
    if (!peer || !peer->sock) return;
    peer->lastRxMs = clock_.elapsed();
    peer->rxBuf.append(peer->sock->readAll());
    while (true) {
        const int nl = peer->rxBuf.indexOf('\n');
        if (nl < 0) break;
        const QByteArray line = peer->rxBuf.left(nl).trimmed();
        peer->rxBuf.remove(0, nl + 1);
        if (line.isEmpty()) continue;
        QJsonParseError err;
        const QJsonDocument doc = QJsonDocument::fromJson(line, &err);
        if (err.error != QJsonParseError::NoError || !doc.isObject()) continue;
        QJsonObject obj = doc.object();
        if (obj.value(QStringLiteral("type")).toString() == QLatin1String("ping")) continue;
        obj.insert(QStringLiteral("_peerId"), peer->id);
        incoming_.enqueue(obj);
    }
}

void LanNetwork::onPeerDisconnected(int peerId) {
    PeerConn* peer = peers_.take(peerId);
    if (!peer) return;
    if (peer->sock) peer->sock->deleteLater();
    delete peer;
    if (isHost) {
        pushEvent(QStringLiteral("_left"), peerId, QStringLiteral("connection lost"));
        postStatus(QStringLiteral("Player %1 disconnected").arg(peerId + 1));
    }
}

void LanNetwork::joinHost(const QString& address, int port) {
    joinHost(QStringList{address}, port);
}

void LanNetwork::joinHost(const QStringList& addresses, int port) {
    disconnectAll();
    isHost = false;
    localPlayerId = 1;
    lastError.clear();
    tryAddresses_ = addresses;
    tryPort_ = port;
    tryIdx_ = 0;
    postStatus(QStringLiteral("Connecting to ") + addresses.join(QStringLiteral(" / ")));
    tryNextAddress();
}

void LanNetwork::tryNextAddress() {
    if (client_) {
        client_->sock->abort();
        client_->sock->deleteLater();
        delete client_;
        client_ = nullptr;
    }
    if (tryIdx_ >= tryAddresses_.size()) {
        const QString reason = lastError.isEmpty() ? QStringLiteral("COULD NOT CONNECT") : lastError;
        postStatus(reason);
        pushEvent(QStringLiteral("_lost"), 0, reason);
        return;
    }

    const QString addr = tryAddresses_[tryIdx_];
    auto* sock = new QTcpSocket(this);
    sock->setSocketOption(QAbstractSocket::LowDelayOption, 1);
    client_ = new PeerConn;
    client_->id = 0;
    client_->sock = sock;
    client_->lastRxMs = clock_.elapsed();

    const int g = gen_;
    connect(sock, &QTcpSocket::connected, this, [this, g]() {
        if (g == gen_) onClientConnected();
    });
    connect(sock, &QTcpSocket::readyRead, this, [this, g]() {
        if (g == gen_) onClientReadyRead();
    });
    connect(sock, &QTcpSocket::disconnected, this, [this, g]() {
        if (g == gen_ && isConnected) {
            isConnected = false;
            heartbeatTimer_.stop();
            if (client_) {
                if (client_->sock) client_->sock->deleteLater();
                delete client_;
                client_ = nullptr;
            }
            const QString r = lastError.isEmpty() ? QStringLiteral("CONNECTION LOST") : lastError;
            postStatus(r);
            pushEvent(QStringLiteral("_lost"), 0, r);
        }
    });
    connect(sock, &QTcpSocket::errorOccurred, this, [this, g](QAbstractSocket::SocketError) {
        if (g == gen_) onClientError();
    });

    connectTimer_.start(2500);
    sock->connectToHost(addr, static_cast<quint16>(tryPort_));
}

void LanNetwork::onClientConnected() {
    connectTimer_.stop();
    if (!client_ || !client_->sock) return;
    isConnected = true;
    client_->lastRxMs = clock_.elapsed();
    postStatus(QStringLiteral("Connected. Handshaking..."));

    QJsonObject hello;
    hello.insert(QStringLiteral("type"), QStringLiteral("hello"));
    hello.insert(QStringLiteral("protocol"), PROTOCOL_VERSION);
    sendRaw(client_->sock, QJsonDocument(hello).toJson(QJsonDocument::Compact) + "\n", false);
    heartbeatTimer_.start();
}

void LanNetwork::onClientReadyRead() {
    if (!client_ || !client_->sock) return;
    client_->lastRxMs = clock_.elapsed();
    client_->rxBuf.append(client_->sock->readAll());
    while (true) {
        const int nl = client_->rxBuf.indexOf('\n');
        if (nl < 0) break;
        const QByteArray line = client_->rxBuf.left(nl).trimmed();
        client_->rxBuf.remove(0, nl + 1);
        if (line.isEmpty()) continue;
        QJsonParseError err;
        const QJsonDocument doc = QJsonDocument::fromJson(line, &err);
        if (err.error != QJsonParseError::NoError || !doc.isObject()) continue;
        const QJsonObject obj = doc.object();
        const QString type = obj.value(QStringLiteral("type")).toString();
        if (type == QLatin1String("ping")) continue;
        if (type == QLatin1String("welcome")) {
            localPlayerId = obj.value(QStringLiteral("playerId")).toInt(1);
            postStatus(QStringLiteral("Joined as Player %1").arg(localPlayerId + 1));
        } else if (type == QLatin1String("reject")) {
            lastError = obj.value(QStringLiteral("reason")).toString(QStringLiteral("HOST REJECTED"));
        }
        incoming_.enqueue(obj);
    }
}

void LanNetwork::onClientError() {
    if (!client_ || !client_->sock) return;
    if (!isConnected) {
        connectTimer_.stop();
        lastError = client_->sock->errorString();
        postStatus(QStringLiteral("No answer from ") + tryAddresses_.value(tryIdx_));
        ++tryIdx_;
        tryNextAddress();
    } else {
        lastError = client_->sock->errorString();
    }
}

void LanNetwork::onHeartbeatTick() {
    const qint64 now = clock_.elapsed();
    if (isHost) {
        const QList<int> ids = peers_.keys();
        for (int id : ids) {
            PeerConn* p = peers_.value(id, nullptr);
            if (!p || !p->sock) continue;
            if (now - p->lastRxMs > 8500) {
                p->sock->abort();
                onPeerDisconnected(id);
            } else {
                sendRaw(p->sock, kPingLine, true);
            }
        }
    } else if (isConnected && client_ && client_->sock) {
        if (now - client_->lastRxMs > 8500) {
            lastError = QStringLiteral("HOST NOT RESPONDING");
            client_->sock->abort();
        } else {
            sendRaw(client_->sock, kPingLine, true);
        }
    }
}

void LanNetwork::sendMessage(const QJsonObject& msg, bool droppable) {
    const QByteArray line = QJsonDocument(msg).toJson(QJsonDocument::Compact) + "\n";
    if (isHost) {
        for (PeerConn* p : peers_) {
            if (p && p->sock) sendRaw(p->sock, line, droppable);
        }
    } else if (isConnected && client_ && client_->sock) {
        sendRaw(client_->sock, line, droppable);
    }
}

void LanNetwork::sendMessageToPeer(int peerId, const QJsonObject& msg, bool droppable) {
    if (!isHost) return;
    PeerConn* p = peers_.value(peerId, nullptr);
    if (!p || !p->sock) return;
    sendRaw(p->sock, QJsonDocument(msg).toJson(QJsonDocument::Compact) + "\n", droppable);
}

QList<QJsonObject> LanNetwork::pollMessages() {
    QList<QJsonObject> out;
    while (!incoming_.isEmpty()) out.append(incoming_.dequeue());
    return out;
}

int LanNetwork::peerCount() const {
    return isHost ? peers_.size() : (isConnected ? 1 : 0);
}

QList<int> LanNetwork::connectedPeerIds() const {
    QList<int> ids = peers_.keys();
    std::sort(ids.begin(), ids.end());
    return ids;
}

void LanNetwork::disconnectAll() {
    ++gen_;
    isHost = false;
    isConnected = false;
    connectTimer_.stop();
    heartbeatTimer_.stop();
    if (server_) {
        server_->close();
        server_->deleteLater();
        server_ = nullptr;
    }
    for (PeerConn* p : peers_) {
        if (p) {
            if (p->sock) {
                p->sock->abort();
                p->sock->deleteLater();
            }
            delete p;
        }
    }
    peers_.clear();
    if (client_) {
        if (client_->sock) {
            client_->sock->abort();
            client_->sock->deleteLater();
        }
        delete client_;
        client_ = nullptr;
    }
    incoming_.clear();
}

QString LanNetwork::getLocalIpAddress() const {
    QString fallback;
    const auto ifaces = QNetworkInterface::allInterfaces();
    for (const QNetworkInterface& intf : ifaces) {
        const auto flags = intf.flags();
        if (!flags.testFlag(QNetworkInterface::IsUp) || flags.testFlag(QNetworkInterface::IsLoopBack)) continue;
        const QString n = intf.name();
        if (n.startsWith(QLatin1String("rmnet")) || n.startsWith(QLatin1String("ccmni")) ||
            n.startsWith(QLatin1String("v4-"))   || n.startsWith(QLatin1String("tun"))   ||
            n.startsWith(QLatin1String("utun"))  || n.startsWith(QLatin1String("dummy")) ||
            n.startsWith(QLatin1String("ppp"))   || n.startsWith(QLatin1String("p2p"))   ||
            n.startsWith(QLatin1String("awdl"))) {
            continue;
        }
        for (const QNetworkAddressEntry& entry : intf.addressEntries()) {
            const QHostAddress addr = entry.ip();
            if (addr.protocol() == QAbstractSocket::IPv4Protocol && !addr.isLoopback()) {
                const QString host = addr.toString();
                if (n.startsWith(QLatin1String("wlan")) || n.startsWith(QLatin1String("ap")) ||
                    n.startsWith(QLatin1String("swlan")) || n.startsWith(QLatin1String("softap")) ||
                    n.startsWith(QLatin1String("eth")) || n.startsWith(QLatin1String("en"))) {
                    return host;
                }
                if (fallback.isEmpty()) fallback = host;
            }
        }
    }
    return fallback;
}

void LanNetwork::startBeacon(const QString& playerName, int playerCount) {
    stopBeacon();
    beaconName_ = playerName;
    beaconCount_ = playerCount;
    beaconSock_ = new QUdpSocket(this);
    sendBeaconPacket();
    beaconTimer_.start();
}

void LanNetwork::updateBeacon(const QString& playerName, int playerCount) {
    beaconName_ = playerName;
    beaconCount_ = playerCount;
}

void LanNetwork::stopBeacon() {
    beaconTimer_.stop();
    if (beaconSock_) {
        beaconSock_->close();
        beaconSock_->deleteLater();
        beaconSock_ = nullptr;
    }
}

void LanNetwork::sendBeaconPacket() {
    if (!beaconSock_) return;
    QString nm = beaconName_;
    nm.remove(QLatin1Char('|'));
    nm = nm.left(10);
    const QByteArray data = QStringLiteral("FB94|%1|%2|%3|%4|%5")
        .arg(nm)
        .arg(beaconCount_)
        .arg(maxPlayers)
        .arg(DEFAULT_PORT)
        .arg(hostCode)
        .toUtf8();

    beaconSock_->writeDatagram(data, QHostAddress::Broadcast, DISCOVERY_PORT);
    const auto ifaces = QNetworkInterface::allInterfaces();
    for (const QNetworkInterface& intf : ifaces) {
        const auto flags = intf.flags();
        if (!flags.testFlag(QNetworkInterface::IsUp) || flags.testFlag(QNetworkInterface::IsLoopBack)) continue;
        for (const QNetworkAddressEntry& entry : intf.addressEntries()) {
            const QHostAddress b = entry.broadcast();
            if (!b.isNull() && b.protocol() == QAbstractSocket::IPv4Protocol) {
                beaconSock_->writeDatagram(data, b, DISCOVERY_PORT);
            }
        }
    }
}

void LanNetwork::startListen() {
    stopListen();
    found_.clear();
    listenSock_ = new QUdpSocket(this);
    if (listenSock_->bind(QHostAddress::AnyIPv4, DISCOVERY_PORT, QUdpSocket::ShareAddress | QUdpSocket::ReuseAddressHint)) {
        connect(listenSock_, &QUdpSocket::readyRead, this, &LanNetwork::onDiscoveryReadyRead);
    }
}

void LanNetwork::stopListen() {
    if (listenSock_) {
        listenSock_->close();
        listenSock_->deleteLater();
        listenSock_ = nullptr;
    }
}

void LanNetwork::onDiscoveryReadyRead() {
    while (listenSock_ && listenSock_->hasPendingDatagrams()) {
        QByteArray buf;
        buf.resize(static_cast<int>(listenSock_->pendingDatagramSize()));
        QHostAddress sender;
        quint16 senderPort = 0;
        listenSock_->readDatagram(buf.data(), buf.size(), &sender, &senderPort);
        const QString s = QString::fromUtf8(buf);
        const QStringList parts = s.split(QLatin1Char('|'));
        if (parts.size() >= 5 && parts[0] == QLatin1String("FB94")) {
            bool ok = false;
            const QHostAddress v4(sender.toIPv4Address(&ok));
            const QString ip = ok ? v4.toString() : sender.toString();
            if (!ip.isEmpty()) {
                HostInfo hi;
                hi.ip = ip;
                hi.name = parts[1];
                hi.players = std::max(1, parts[2].toInt());
                hi.max = std::max(2, parts[3].toInt());
                hi.port = parts[4].toInt() > 0 ? parts[4].toInt() : DEFAULT_PORT;
                hi.code = (parts.size() >= 6) ? parts[5] : QString();
                hi.seenMs = clock_.elapsed();
                found_.insert(ip, hi);
            }
        }
    }
}

QList<LanNetwork::HostInfo> LanNetwork::foundHosts() const {
    const qint64 now = clock_.elapsed();
    QList<HostInfo> out;
    for (const HostInfo& h : found_) {
        if (now - h.seenMs < 4000) out.append(h);
    }
    std::sort(out.begin(), out.end(), [](const HostInfo& a, const HostInfo& b) {
        return a.name < b.name;
    });
    return out;
}

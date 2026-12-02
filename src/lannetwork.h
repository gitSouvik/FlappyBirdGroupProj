#pragma once

#include <QByteArray>
#include <QElapsedTimer>
#include <QHash>
#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QQueue>
#include <QString>
#include <QStringList>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>
#include <QUdpSocket>

class LanNetwork : public QObject {
    Q_OBJECT
public:
    static constexpr int DEFAULT_PORT = 45454;
    static constexpr int DISCOVERY_PORT = 45455;
    static constexpr int MAX_PEERS = 7;
    static constexpr int PROTOCOL_VERSION = 3;
    static const char* codeAlphabet();

    struct HostInfo {
        QString ip;
        QString name;
        int players = 1;
        int max = 2;
        int port = DEFAULT_PORT;
        QString code;
        qint64 seenMs = 0;
    };

    explicit LanNetwork(QObject* parent = nullptr);
    ~LanNetwork() override;

    static QString codeFromIp(const QString& ip);
    static QString ipFromCode(const QString& code, const QString& myIp);

    bool isHost = false;
    bool isConnected = false;
    int localPlayerId = 0;
    QString statusMessage = QStringLiteral("Ready");
    QString lastError;
    int maxPlayers = 2;
    QString hostCode = QStringLiteral("----");

    bool startHost(int port = DEFAULT_PORT);
    void joinHost(const QString& address, int port = DEFAULT_PORT);
    void joinHost(const QStringList& addresses, int port = DEFAULT_PORT);

    void sendMessage(const QJsonObject& msg, bool droppable = false);
    void sendMessageToPeer(int peerId, const QJsonObject& msg, bool droppable = false);
    QList<QJsonObject> pollMessages();

    int peerCount() const;
    QList<int> connectedPeerIds() const;
    void disconnectAll();

    QString getLocalIpAddress() const;

    void startBeacon(const QString& playerName, int playerCount);
    void updateBeacon(const QString& playerName, int playerCount);
    void stopBeacon();

    void startListen();
    void stopListen();
    QList<HostInfo> foundHosts() const;

private:
    struct PeerConn {
        int id = 0;
        QTcpSocket* sock = nullptr;
        QByteArray rxBuf;
        qint64 lastRxMs = 0;
    };

    void postStatus(const QString& msg);
    int maxRemote() const;
    QString randomCode() const;
    void pushEvent(const QString& type, int peerId, const QString& reason = QString());
    void sendRaw(QTcpSocket* sock, const QByteArray& line, bool droppable);
    void handleAccept();
    void onPeerReadyRead(int peerId);
    void onPeerDisconnected(int peerId);
    void tryNextAddress();
    void onClientConnected();
    void onClientReadyRead();
    void onClientError();
    void onHeartbeatTick();
    void sendBeaconPacket();
    void onDiscoveryReadyRead();

    QTcpServer* server_ = nullptr;
    QHash<int, PeerConn*> peers_;
    PeerConn* client_ = nullptr;
    QQueue<QJsonObject> incoming_;
    int gen_ = 0;

    QStringList tryAddresses_;
    int tryPort_ = DEFAULT_PORT;
    int tryIdx_ = 0;
    QTimer connectTimer_;
    QTimer heartbeatTimer_;
    QElapsedTimer clock_;

    QUdpSocket* beaconSock_ = nullptr;
    QTimer beaconTimer_;
    QString beaconName_;
    int beaconCount_ = 1;

    QUdpSocket* listenSock_ = nullptr;
    QHash<QString, HostInfo> found_;
};

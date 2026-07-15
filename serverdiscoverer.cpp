#include "serverdiscoverer.h"
#include "protocol.h"
#include <QNetworkInterface>
#include <QDebug>

serverdiscoverer::serverdiscoverer(QObject *parent)
    : QObject(parent)
    , m_timer(new QTimer(this))
    , m_currentIp(1)
{
    connect(m_timer, &QTimer::timeout,
            this, &serverdiscoverer::scanNextIp);
}

void serverdiscoverer::startSearching()
{
    QString localIp = getLocalIp();
    qDebug() << "Локальный IP:" << localIp;

    if (localIp.isEmpty()) {
        qDebug() << "Не удалось определить локальный IP";
        return;
    }

    int lastDot = localIp.lastIndexOf('.');
    m_subnet = localIp.left(lastDot + 1);
    m_currentIp = 1;

    qDebug() << "Сканирую подсеть:" << m_subnet;

    // Запускаем 20 параллельных сканирований сразу
    for (int i = 0; i < 200 && m_currentIp <= 254; i++) {
        scanNextIp();
    }

    m_timer->start(50); // каждые 50мс запускаем новый
}

void serverdiscoverer::stopSearching()
{
    m_timer->stop();
    for (QTcpSocket *s : m_activeSockets) {
        s->abort();
        s->deleteLater();
    }
    m_activeSockets.clear();
    qDebug() << "Поиск остановлен.";
}

void serverdiscoverer::scanNextIp()
{
    if (m_currentIp > 254) {
        m_timer->stop();
        if (m_activeSockets.isEmpty()) {
            qDebug() << "Сканирование завершено.";
        }
        return;
    }

    QString ip = m_subnet + QString::number(m_currentIp);
    m_currentIp++;

    QTcpSocket *socket = new QTcpSocket(this);
    m_activeSockets.append(socket);
    socket->connectToHost(ip, Protocol::Ports::CLIENT_CONNECTION);

    // Таймаут 300мс — достаточно для локальной сети
    QTimer *timeout = new QTimer(socket);
    timeout->setSingleShot(true);
    timeout->start(300);

    connect(timeout, &QTimer::timeout, this, [this, socket]() {
        m_activeSockets.removeOne(socket);
        socket->abort();
        socket->deleteLater();
    });

    connect(socket, &QTcpSocket::connected, this,
            [this, socket, ip, timeout]() {
                timeout->stop();
                qDebug() << "Найден сервер LibreOffice:" << ip;
                emit serverFound("LibreOffice Impress", ip,
                                 Protocol::Ports::CLIENT_CONNECTION);
                m_activeSockets.removeOne(socket);
                socket->disconnectFromHost();
                socket->deleteLater();
            });

    connect(socket, &QAbstractSocket::errorOccurred,
            this, [this, socket, timeout]() {
                timeout->stop();
                m_activeSockets.removeOne(socket);
                socket->deleteLater();
            });
}

QString serverdiscoverer::getLocalIp()
{
    for (const QNetworkInterface &iface : QNetworkInterface::allInterfaces()) {
        if (!iface.flags().testFlag(QNetworkInterface::IsUp)) continue;
        if (!iface.flags().testFlag(QNetworkInterface::IsRunning)) continue;
        if (iface.flags().testFlag(QNetworkInterface::IsLoopBack)) continue;

        QString name = iface.name();
        if (name.startsWith("docker") || name.startsWith("br-") ||
            name.startsWith("veth") || name.startsWith("virbr")) continue;

        for (const QNetworkAddressEntry &entry : iface.addressEntries()) {
            if (entry.ip().protocol() == QAbstractSocket::IPv4Protocol) {
                qDebug() << "Используем интерфейс:" << name
                         << "IP:" << entry.ip().toString();
                return entry.ip().toString();
            }
        }
    }
    return QString();
}


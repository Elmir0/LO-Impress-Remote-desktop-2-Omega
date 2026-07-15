#pragma once
#include <QObject>
#include <QTimer>
#include <QTcpSocket>
#include <QNetworkInterface>
#include <QList>

class serverdiscoverer : public QObject {
    Q_OBJECT
public:
    explicit serverdiscoverer(QObject *parent = nullptr);
    void startSearching();
    void stopSearching();

signals:
    void serverFound(const QString &name, const QString &ip, quint16 port);

private slots:
    void scanNextIp();

private:
    QTimer *m_timer;
    QString m_subnet;
    int m_currentIp;
    QList<QTcpSocket*> m_activeSockets;
    QString getLocalIp();

};

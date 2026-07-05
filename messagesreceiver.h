#ifndef MESSAGESRECEIVER_H
#define MESSAGESRECEIVER_H
#include <QObject>
#include <QByteArray>
#include <QStringList>
#include "TcpServerConnection.h"

class MessagesReceiver : public QObject
{
    Q_OBJECT
public:
    explicit MessagesReceiver(TcpServerConnection* aServerConnection, QObject* parent = nullptr);

private slots:
    void onReadyRead();

private:
    QIODevice* mMessagesReader;
    QByteArray mBuffer;

    void tryExtractMessages();
    void parseMessage(const QStringList& aMessage);
    int parseSlidesCount(const QStringList& aMessage, int idx);
    int parseSlideIndex(const QStringList& aMessage, int idx);
    QByteArray parseSlidePreview(const QStringList& aMessage, int idx);
    QString parseSlideNotes(const QStringList& aMessage, int idx);

signals:
    void pinValidationRequired(const QString& pin);
    void pairingSuccessful();
    void slideShowStarted(int slidesCount, int currentSlide);
    void slideShowFinished();
    void slideChanged(int currentSlide);
    void slidePreviewReceived(int slideIndex, const QByteArray& preview);
    void slideNotesReceived(int slideIndex, const QString& notes);
    void connectionError(const QString& error);
};
#endif // MESSAGESRECEIVER_H

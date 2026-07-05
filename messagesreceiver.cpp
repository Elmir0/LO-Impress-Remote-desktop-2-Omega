#include "messagesreceiver.h"
#include "protocol.h"
#include <QDebug>

MessagesReceiver::MessagesReceiver(TcpServerConnection* aServerConnection, QObject* parent)
    : QObject(parent)
    , mMessagesReader(aServerConnection->buildMessagesStream())
{
    qDebug() << "MessagesReceiver: Инициализация в асинхронном событийном режиме.";

    if (mMessagesReader) {
        // Подключаем сигнал readyRead сокета к нашему обработчику буфера
        connect(mMessagesReader, &QIODevice::readyRead, this, &MessagesReceiver::onReadyRead);

        // На случай, если данные в операционный буфер сокета успели упасть до вызова connect
        if (mMessagesReader->bytesAvailable() > 0) {
            onReadyRead();
        }
    } else {
        qWarning() << "MessagesReceiver: КРИТИЧЕСКАЯ ОШИБКА: MessagesStream (сокет) равен nullptr!";
    }
}


void MessagesReceiver::onReadyRead()
{
    // Считываем абсолютно всё, что пришло в сетевой стек, и аккумулируем в буфере
    mBuffer.append(mMessagesReader->readAll());

    // Пытаемся распарсить накопившиеся данные
    tryExtractMessages();
}

void MessagesReceiver::tryExtractMessages()
{
    int sepIndex;
    // Протокол LibreOffice Impress Remote разделяет команды двойным переносом строки "\n\n"
    while ((sepIndex = mBuffer.indexOf("\n\n")) != -1) {
        // Вырезаем сырой пакет данных сообщения (без терминатора \n\n)
        QByteArray rawMessage = mBuffer.left(sepIndex);

        // Удаляем из буфера обработанную часть вместе с разделителем
        mBuffer.remove(0, sepIndex + 2);

        if (rawMessage.isEmpty()) {
            continue;
        }

        // Переводим массив байт в строку UTF-8
        QString messageStr = QString::fromUtf8(rawMessage);

        QStringList parts = messageStr.split('\n');

        if (!parts.isEmpty()) {
            parseMessage(parts);
        }
    }
}

void MessagesReceiver::parseMessage(const QStringList& aMessage)
{
    if (aMessage.isEmpty()) return;

    // Первым параметром всегда идет имя команды (события)
    QString command = aMessage.at(0);

    if (command == Protocol::Messages::PAIRED) {
        emit pairingSuccessful();
    }
    else if (command == Protocol::Messages::VALIDATING) {
        QString pin = (aMessage.size() > 1) ? aMessage.at(1) : "";
        emit pinValidationRequired(pin);
    }
    else if (command == Protocol::Messages::SLIDE_SHOW_STARTED) {
        // Формат: slideshow_started \n количество_слайдов \n индекс_текущего
        int slidesCount = parseSlidesCount(aMessage, 1);
        int currentSlide = parseSlideIndex(aMessage, 2);
        emit slideShowStarted(slidesCount, currentSlide);
    }
    else if (command == Protocol::Messages::SLIDE_SHOW_FINISHED) {
        emit slideShowFinished();
    }
    else if (command == Protocol::Messages::SLIDE_UPDATED) {
        // Формат: slide_updated \n индекс_нового_слайда
        int currentSlide = parseSlideIndex(aMessage, 1);
        emit slideChanged(currentSlide);
    }
    else if (command == Protocol::Messages::SLIDE_PREVIEW) {
        // Формат: slide_preview \n индекс_слайда \n данные_картинки_в_Base64
        int slideIndex = parseSlideIndex(aMessage, 1);
        QByteArray preview = parseSlidePreview(aMessage, 2);
        emit slidePreviewReceived(slideIndex, preview);
    }
    else if (command == Protocol::Messages::SLIDE_NOTES) {
        // Формат: slide_notes \n индекс_слайда \n текст_заметок
        int slideIndex = parseSlideIndex(aMessage, 1);
        QString notes = parseSlideNotes(aMessage, 2);
        emit slideNotesReceived(slideIndex, notes);
    }
}

int MessagesReceiver::parseSlidesCount(const QStringList& aMessage, int aMessageParameterIndex)
{
    if (aMessage.size() > aMessageParameterIndex) {
        return aMessage.at(aMessageParameterIndex).toInt();
    }
    return 0;
}

int MessagesReceiver::parseSlideIndex(const QStringList& aMessage, int aMessageParameterIndex)
{
    if (aMessage.size() > aMessageParameterIndex) {
        return aMessage.at(aMessageParameterIndex).toInt();
    }
    return 0;
}

QByteArray MessagesReceiver::parseSlidePreview(const QStringList& aMessage, int aMessageParameterIndex)
{
    if (aMessage.size() > aMessageParameterIndex) {
        QString base64Data = aMessage.at(aMessageParameterIndex);
        // Декодируем текстовый Base64 обратно в бинарный массив (PNG-картинку)
        return QByteArray::fromBase64(base64Data.toUtf8());
    }
    return QByteArray();
}


QString MessagesReceiver::parseSlideNotes(const QStringList& aMessage, int aMessageParameterIndex)
{
    if (aMessage.size() > aMessageParameterIndex) {
        return aMessage.at(aMessageParameterIndex);
    }
    return "";
}

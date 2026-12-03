#ifndef VOICECONTROLLER_H
#define VOICECONTROLLER_H

#include <QObject>
#include <QProcess>
#include <QString>

// Запускает voice/voice_control.py как отдельный процесс и
// превращает его вывод (строки READY / HEARD / CMD / INFO / ERROR) в сигналы Qt.
class VoiceController : public QObject
{
    Q_OBJECT

public:
    explicit VoiceController(QObject *parent = nullptr);
    ~VoiceController() override;

    void start();
    void stop();
    bool isRunning() const;

signals:
    void ready();                                         // микрофон слушается
    void commandRecognized(const QString &command);       // NEXT, PREV, START ...
    void phraseHeard(const QString &text, double conf);   // что услышано
    void statusMessage(const QString &message);           // служебные сообщения
    void errorOccurred(const QString &message);           // ошибка запуска/работы
    void stopped();                                       // процесс завершился

private slots:
    void onReadyReadStdout();
    void onReadyReadStderr();
    void onProcessError(QProcess::ProcessError error);
    void onProcessFinished(int exitCode, QProcess::ExitStatus status);

private:
    QString findScript() const;
    QString findPython(const QString &scriptDir) const;
    void handleLine(const QString &line);

    QProcess *m_process;
    bool m_stopRequested = false;
    bool m_errorReported = false;
};

#endif // VOICECONTROLLER_H

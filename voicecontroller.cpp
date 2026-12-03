#include "voicecontroller.h"

#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QFileInfo>
#include <QProcessEnvironment>
#include <QStandardPaths>

#ifndef VOICE_SOURCE_DIR
#define VOICE_SOURCE_DIR ""
#endif

VoiceController::VoiceController(QObject *parent)
    : QObject(parent)
    , m_process(new QProcess(this))
{
    connect(m_process, &QProcess::readyReadStandardOutput, this, &VoiceController::onReadyReadStdout);
    connect(m_process, &QProcess::readyReadStandardError, this, &VoiceController::onReadyReadStderr);
    connect(m_process, &QProcess::errorOccurred, this, &VoiceController::onProcessError);
    connect(m_process, qOverload<int, QProcess::ExitStatus>(&QProcess::finished),
            this, &VoiceController::onProcessFinished);
}

VoiceController::~VoiceController()
{
    stop();
}

bool VoiceController::isRunning() const
{
    return m_process->state() != QProcess::NotRunning;
}

// Ищем скрипт: сначала в папке voice рядом с программой, потом в исходниках проекта.
QString VoiceController::findScript() const
{
    const QStringList dirs = {
        QCoreApplication::applicationDirPath() + "/voice",
        QString::fromUtf8(VOICE_SOURCE_DIR),
    };
    for (const QString &dir : dirs) {
        if (dir.isEmpty())
            continue;
        QFileInfo script(dir + "/voice_control.py");
        if (script.exists())
            return script.absoluteFilePath();
    }
    return QString();
}

// Python из виртуального окружения voice/.venv, если оно есть, иначе системный.
QString VoiceController::findPython(const QString &scriptDir) const
{
#ifdef Q_OS_WIN
    const QString venvPython = scriptDir + "/.venv/Scripts/python.exe";
    const QStringList candidates = {"python", "py"};
#else
    const QString venvPython = scriptDir + "/.venv/bin/python";
    const QStringList candidates = {"python3", "python"};
#endif
    if (QFileInfo::exists(venvPython))
        return venvPython;
    for (const QString &name : candidates) {
        const QString path = QStandardPaths::findExecutable(name);
        if (!path.isEmpty())
            return path;
    }
    return QString();
}

void VoiceController::start()
{
    if (isRunning())
        return;

    const QString script = findScript();
    if (script.isEmpty()) {
        emit errorOccurred("Не найден voice/voice_control.py");
        emit stopped();
        return;
    }
    const QString scriptDir = QFileInfo(script).absolutePath();
    const QString python = findPython(scriptDir);
    if (python.isEmpty()) {
        emit errorOccurred("Не найден Python");
        emit stopped();
        return;
    }

    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert("PYTHONIOENCODING", "utf-8");
    env.insert("PYTHONUNBUFFERED", "1");
    m_process->setProcessEnvironment(env);
    m_process->setWorkingDirectory(scriptDir);

    m_stopRequested = false;
    m_errorReported = false;

    QStringList args;
    args << "-u" << script << "--qt";
    qDebug() << "Голос: запуск" << python << args;
    emit statusMessage("Загрузка модели...");
    m_process->start(python, args);
}

void VoiceController::stop()
{
    if (!isRunning())
        return;
    m_stopRequested = true;
    m_process->terminate();
    if (!m_process->waitForFinished(1500)) {
        m_process->kill();
        m_process->waitForFinished(1000);
    }
}

void VoiceController::onReadyReadStdout()
{
    while (m_process->canReadLine()) {
        const QString line = QString::fromUtf8(m_process->readLine()).trimmed();
        if (!line.isEmpty())
            handleLine(line);
    }
}

void VoiceController::onReadyReadStderr()
{
    const QString text = QString::fromUtf8(m_process->readAllStandardError()).trimmed();
    if (text.isEmpty())
        return;
    qDebug() << "Голос (stderr):" << text;
    // Строка ERROR от скрипта может прийти и сюда.
    for (const QString &line : text.split('\n')) {
        if (line.startsWith("ERROR ")) {
            m_errorReported = true;
            emit errorOccurred(line.mid(6).trimmed());
        }
    }
}

void VoiceController::handleLine(const QString &line)
{
    const int space = line.indexOf(' ');
    const QString kind = space < 0 ? line : line.left(space);
    const QString rest = space < 0 ? QString() : line.mid(space + 1).trimmed();

    if (kind == "READY") {
        emit ready();
    } else if (kind == "CMD") {
        qDebug() << "Голос: команда" << rest;
        emit commandRecognized(rest);
    } else if (kind == "HEARD") {
        // формат: HEARD <уверенность> <текст>
        const int sp = rest.indexOf(' ');
        const double conf = rest.left(sp).toDouble();
        emit phraseHeard(rest.mid(sp + 1), conf);
    } else if (kind == "INFO") {
        emit statusMessage(rest);
    } else if (kind == "ERROR") {
        m_errorReported = true;
        emit errorOccurred(rest);
    } else {
        qDebug() << "Голос:" << line;
    }
}

void VoiceController::onProcessError(QProcess::ProcessError error)
{
    if (m_stopRequested)
        return;
    if (error == QProcess::FailedToStart) {
        m_errorReported = true;
        emit errorOccurred("Не удалось запустить Python: " + m_process->errorString());
        emit stopped();
    }
}

void VoiceController::onProcessFinished(int exitCode, QProcess::ExitStatus status)
{
    onReadyReadStdout(); // дочитать то, что осталось в буфере
    if (!m_stopRequested && !m_errorReported && (status == QProcess::CrashExit || exitCode != 0))
        emit errorOccurred(QString("Голосовой модуль завершился с кодом %1").arg(exitCode));
    emit stopped();
}

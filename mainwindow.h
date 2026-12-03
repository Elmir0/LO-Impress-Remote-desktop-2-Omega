#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
#include <QTcpSocket>
#include "server.h"
#include "TcpServerConnection.h"
#include "commandstransmitter.h"
#include "communicationservice.h"
#include "pairingprovider.h"
#include <QTimer>
#include <QElapsedTimer>
#include "serverdiscoverer.h"
#include "voicecontroller.h"
QT_BEGIN_NAMESPACE
namespace Ui { class MainWindow; }
QT_END_NAMESPACE

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    MainWindow(QWidget *parent = nullptr);
    ~MainWindow();


private slots:
    //  ОСНОВНЫЕ КОМАНДЫ ДЛЯ КНОПОК:
    void on_connectButton_clicked();           //  Подключение
    void on_disconnectButton_clicked();        //  Отключение
    void on_prevSlideButton_2_clicked();         // НАЗАД (главная команда)
    void on_nextSlideButton_clicked();         //  ВПЕРЕД (главная команда)
    void on_startPresentationButton_clicked(); //  Начать презентацию
    void on_stopPresentationButton_clicked();  //  Остановить презентацию
    void on_blankScreenButton_clicked();       // Пустой экран
    void on_laser_Button_clicked();         // лазерная указка

    // Обработчики состояния подключения
    void onSocketConnected();
    void onSocketDisconnected();
    void onSocketError(const QString& error);

    void onPinValidationRequired(const QString& pin);
    void onPairingSuccessful();
    void onSlideShowStarted(int slidesCount, int currentSlide);
    void onSlideChanged(int currentSlide);
    void onSlidePreviewReceived(int slideIndex, const QByteArray& preview);
    void onSlideNotesReceived(int slideIndex, const QString& notes);

    // вспомогательный метод:
    void updateSlideDisplay(int slideIndex);
    void updateNextSlidesList(int currentSlide);
    void on_pushButton_clicked();
    void on_toggleSearchButton_clicked();
    void on_connectButton_3_clicked();
    void on_slideshouButton_clicked(bool checked);
    void onServerFound(const QString &name, const QString &ip, quint16 port);

    void on_gotoSlideButton_clicked();
    void on_resumePresentationButton_clicked();

    // Пульт докладчика
    void on_settingsButton_toggled(bool checked);
    void updateClock();

    // Голосовое управление
    void onVoiceButtonToggled(bool checked);
    void executeVoiceCommand(const QString &command);

private:
    Ui::MainWindow *ui;

    CommunicationService* m_communicationService;
    CommandsTransmitter* m_commands;


    void setupConnections();
    void updateUIState(bool connected);
    int m_errorMessageCount;  // Счетчик сообщений об ошибках
    QString m_currentPin;  // Сохраняем текущий PIN
    slideshow* m_slideShow;
    bool laserEnabled=false;
    void resetLaserButtonState();  // Сброс состояния указки
    QTimer*autoStartTimer;
    serverdiscoverer *m_discoverer;
    bool m_isSearching; // Флаг для отслеживания состояния поиска
    VoiceController *m_voice; // голосовое управление (Python + Vosk)
    QTimer *m_clockTimer = nullptr;  // обновляет часы показа раз в секунду
    QElapsedTimer m_showClock;       // время с начала показа
    void updateNextSlidePreview(int currentSlide);

protected:
     void keyPressEvent(QKeyEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    bool eventFilter(QObject *obj, QEvent *event) override;
    QRect slideImageRect() const;  // область картинки слайда в mainSlideLabel
};

#endif // MAINWINDOW_H

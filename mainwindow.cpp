#include "mainwindow.h"
#include "ui_mainwindow.h"
#include <QMessageBox>
#include <QDebug>
#include <stdexcept>
#include <QClipboard>
#include <QTimer>
#include <QKeyEvent>
#include <QShortcut>
#include <QMouseEvent>
#include <QEvent>
#include <QSignalBlocker>
#include <QRegularExpression>
#include <QStyle>
#include <QResizeEvent>

// Включает/выключает «активный» вид кнопки (красная подсветка из общей темы в mainwindow.ui)
static void setButtonActive(QWidget *button, bool active)
{
    button->setProperty("active", active);
    button->style()->unpolish(button);
    button->style()->polish(button);
}

//gggg
MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , ui(new Ui::MainWindow)
    , m_communicationService(nullptr)
    , m_commands(nullptr),
     m_errorMessageCount(0)//инициализирую
    , m_slideShow(nullptr),
    m_discoverer(nullptr),
    m_isSearching(false),
    m_voice(nullptr)
{
    ui->setupUi(this);
    ui->groupBox->setVisible(false);
    m_discoverer = new serverdiscoverer(this);
    // Связываем сигнал от класса поиска с нашим слотом
    connect(m_discoverer, &serverdiscoverer::serverFound,
            this, &MainWindow::onServerFound);
    // Часы показа: сколько времени идёт презентация
    m_clockTimer = new QTimer(this);
    connect(m_clockTimer, &QTimer::timeout, this, &MainWindow::updateClock);

    autoStartTimer = new QTimer(this);
    connect(autoStartTimer, &QTimer::timeout, this, [this](){
        if (!m_slideShow) return;

        int current = m_slideShow->getCurrentSlideIndex();
        int total   = m_slideShow->getSlidesCount();

        // Если уже на последнем слайде — останавливаем шоу
        if (total > 0 && current >= total - 1) {
            autoStartTimer->stop();
            QMessageBox::information(this,"Слайд-шоу","Спасибо за внимание");
            ui->slideshouButton->setChecked(false);
            ui->slideshouButton->setText("Слайд-шоу");
            return;
        }

        ui->nextSlideButton->click();
    });
    ui->groupBox->setVisible(false);

    // Подгоняем размер окна под компактный вид
    // Скрываем твой компонент с автопоиском при старте программы
    ui->groupBox->setVisible(false);

    // Подгоняем размер окна под компактный вид
    ui->mainSlideLabel->setMouseTracking(true);
    ui->mainSlideLabel->installEventFilter(this);
    QShortcut *right = new QShortcut(QKeySequence(Qt::Key_Right), this);
    connect(right, &QShortcut::activated, ui->nextSlideButton, &QPushButton::animateClick);

    // Клавиша Влево (замените pushButton_Left на имя вашей кнопки)
    QShortcut *left = new QShortcut(QKeySequence(Qt::Key_Left), this);
    connect(left, &QShortcut::activated, ui->prevSlideButton_2, &QPushButton::animateClick);

    qDebug() << "=== ИНИЦИАЛИЗАЦИЯ MAINWINDOW ===";

    // Проверка кнопок
    qDebug() << "Проверка кнопок:";
    qDebug() << "  Кнопка 'Назад' (prevSlideButton_2):" << (ui->prevSlideButton_2 ? "СУЩЕСТВУЕТ" : "НЕ СУЩЕСТВУЕТ");
    qDebug() << "  Кнопка 'Вперед' (nextSlideButton):" << (ui->nextSlideButton ? "СУЩЕСТВУЕТ" : "НЕ СУЩЕСТВУЕТ");
    qDebug() << "  Кнопка 'Подключить':" << (ui->connectButton ? "СУЩЕСТВУЕТ" : "НЕ СУЩЕСТВУЕТ");
    qDebug() << "=================================";

    // Инициализация CommunicationService
    m_communicationService = new CommunicationService(this);
     m_slideShow = new slideshow(this);

    //  ПОДКЛЮЧАЕМ СИГНАЛЫ ДЛЯ PIN КОДА
    connect(m_communicationService, &CommunicationService::pairingValidationRequired,
            this, &MainWindow::onPinValidationRequired);
    connect(m_communicationService, &CommunicationService::pairingSuccessful,
            this, &MainWindow::onPairingSuccessful);
    connect(m_communicationService, &CommunicationService::connectionFailed,
            this, [this]() {
                if (ui->connectionStatusLabel->text().contains("PIN")) {
                    qDebug() << " Разрыв соединения — ожидается при PIN";
                    return;
                }

                if (m_errorMessageCount < 2) {
                    m_errorMessageCount++;
                    QMessageBox::critical(this, "Ошибка",
                                          "Не удалось подключиться к серверу");
                }
            });
    connect(m_communicationService, &CommunicationService::slideShowStarted,
            this, &MainWindow::onSlideShowStarted);
    connect(m_communicationService, &CommunicationService::slideChanged,
            this, &MainWindow::onSlideChanged);
    connect(m_communicationService, &CommunicationService::slidePreviewReceived,
            this, &MainWindow::onSlidePreviewReceived);
    connect(m_communicationService, &CommunicationService::slideNotesReceived,
            this, &MainWindow::onSlideNotesReceived);
    // slideshouButton уже подключена автоматически по имени слота on_slideshouButton_clicked,
    // повторный connect вызывал слот дважды.

    // ГОЛОСОВОЕ УПРАВЛЕНИЕ
    m_voice = new VoiceController(this);
    connect(ui->voiceButton, &QPushButton::toggled, this, &MainWindow::onVoiceButtonToggled);
    connect(m_voice, &VoiceController::ready, this, [this]() {
        ui->voiceStatusLabel->setText("Голос: слушаю...\nСкажите «следующий слайд»");
    });
    connect(m_voice, &VoiceController::statusMessage, this, [this](const QString &msg) {
        ui->voiceStatusLabel->setText("Голос: " + msg);
    });
    connect(m_voice, &VoiceController::phraseHeard, this, [this](const QString &text, double conf) {
        ui->voiceStatusLabel->setText(QString("Услышано: «%1» (%2%)")
                                          .arg(text).arg(qRound(conf * 100)));
    });
    connect(m_voice, &VoiceController::commandRecognized, this, &MainWindow::executeVoiceCommand);
    connect(m_voice, &VoiceController::errorOccurred, this, [this](const QString &msg) {
        ui->voiceStatusLabel->setText("Голос: ошибка");
        QMessageBox::warning(this, "Голосовое управление", msg);
    });
    connect(m_voice, &VoiceController::stopped, this, [this]() {
        // процесс завершился сам (ошибка) — отжимаем кнопку
        QSignalBlocker blocker(ui->voiceButton);
        ui->voiceButton->setChecked(false);
        ui->voiceButton->setText("🎤 Голос");
        if (!ui->voiceStatusLabel->text().contains("ошибка"))
            ui->voiceStatusLabel->setText("Голос: выключен");
    });


    updateUIState(false);
}

MainWindow::~MainWindow()
{
    // Останавливаем Python-процесс до удаления интерфейса:
    // иначе сигнал stopped() обратился бы к уже удалённому ui.
    if (m_voice) {
        m_voice->disconnect(this);
        m_voice->stop();
    }
    delete ui;
    if (m_communicationService) {
        delete m_communicationService;
    }
}

void MainWindow::setupConnections()
{
    qDebug() << "=== НАСТРОЙКА ПОДКЛЮЧЕНИЙ СИГНАЛОВ ===";

    // ПОДКЛЮЧАЕМ КНОПКИ К КОМАНДАМ:
    bool connect1 = connect(ui->connectButton, &QPushButton::clicked, this, &MainWindow::on_connectButton_clicked);
    bool connect2 = connect(ui->disconnectButton, &QPushButton::clicked, this, &MainWindow::on_disconnectButton_clicked);
    bool connect3 = connect(ui->prevSlideButton_2, &QPushButton::clicked, this, &MainWindow::on_prevSlideButton_2_clicked);
    bool connect4 = connect(ui->nextSlideButton, &QPushButton::clicked, this, &MainWindow::on_nextSlideButton_clicked);
    bool connect5 = connect(ui->startPresentationButton, &QPushButton::clicked, this, &MainWindow::on_startPresentationButton_clicked);
    bool connect6 = connect(ui->stopPresentationButton, &QPushButton::clicked, this, &MainWindow::on_stopPresentationButton_clicked);
    bool connect7 = connect(ui->blankScreenButton, &QPushButton::clicked, this, &MainWindow::on_blankScreenButton_clicked);

    qDebug() << "Подключение сигналов:";
    qDebug() << "  Подключить:" << (connect1 ? "УСПЕХ" : "ОШИБКА");
    qDebug() << "  Отключить:" << (connect2 ? "УСПЕХ" : "ОШИБКА");
    qDebug() << "  Назад:" << (connect3 ? "УСПЕХ" : "ОШИБКА");
    qDebug() << "  Вперед:" << (connect4 ? "УСПЕХ" : "ОШИБКА");
    qDebug() << "  Старт презентации:" << (connect5 ? "УСПЕХ" : "ОШИБКА");
    qDebug() << "  Стоп презентации:" << (connect6 ? "УСПЕХ" : "ОШИБКА");
    qDebug() << "  Пустой экран:" << (connect7 ? "УСПЕХ" : "ОШИБКА");
    qDebug() << "=====================================";
}

//  МЕТОД ПОДКЛЮЧЕНИЯ (С PIN КОДОМ)
void MainWindow::on_connectButton_clicked()
{
    qDebug() << "\n=== НАЖАТА КНОПКА 'ПОДКЛЮЧИТЬ' ===";
    QString ipAddress = ui->ipAddressInput->text().trimmed();
    if (ipAddress.isEmpty()) {
        QMessageBox::warning(this, "Ошибка", "Введите IP адрес компьютера");
        return;
    }

    try {
        qDebug() << " Попытка подключения к IP:" << ipAddress;

        // Создаем сервер
        Server* server = Server::newTcpInstance(ipAddress, "Компьютер с LibreOffice");

        if (!server) {
            throw std::runtime_error("Не удалось создать сервер");
        }

        //  ИСПОЛЬЗУЕМ CommunicationService ДЛЯ ПОДКЛЮЧЕНИЯ
        m_communicationService->connectServer(server);

        qDebug() << " Подключение инициировано, ожидаю PIN код...";
        ui->currentSlideLabel->setText("Подключаемся... ожидайте PIN код");
        ui->connectionStatusLabel->setText("Статус: Ожидание аутентификации");

    } catch (const std::exception& e) {
        qDebug() << " ОШИБКА:" << e.what();
        if(m_errorMessageCount<2){
            m_errorMessageCount++;
            QMessageBox::critical(this, "Ошибка подключения",
                                  QString("Не удалось подключиться:\n%1").arg(e.what()));
        }else{
            qDebug() << "Превышен лимит сообщений об ошибках (2)";
            ui->currentSlideLabel->setText("Ошибка подключения (см. логи)");

        }
        ui->connectionStatusLabel->setText("Статус: Ошибка подключения");
        updateUIState(false);
    }
    ui->connectButton->setEnabled(false); // ← добавь эту строку

}

//  МЕТОД ДЛЯ ОБРАБОТКИ PIN КОДА
void MainWindow::onPinValidationRequired(const QString& pin)
{
    qDebug() << "\n=== ПОЛУЧЕН PIN ===";
    qDebug() << "PIN:" << pin;

    // PIN показываем крупно: докладчик переписывает его в LibreOffice
    QMessageBox box(QMessageBox::Information, "Подтверждение подключения",
                    QString("<p>Устройство: <b>%1</b></p>"
                            "<p>Введите этот PIN-код в LibreOffice Impress:</p>"
                            "<p align='center' style='font-size:32px; font-weight:bold; "
                            "letter-spacing:6px; color:#f1c40f;'>%2</p>")
                        .arg(PairingProvider::getPairingDeviceName().toHtmlEscaped(), pin),
                    QMessageBox::Ok, this);
    box.setTextFormat(Qt::RichText);
    box.exec();

    ui->currentSlideLabel->setText("Ожидаю подтверждения...");
    ui->connectionStatusLabel->setText("Статус: Введите PIN в LibreOffice");
}
//  МЕТОД ДЛЯ УСПЕШНОЙ АУТЕНТИФИКАЦИИ
void MainWindow::onPairingSuccessful()
{
    m_errorMessageCount = 0;

    m_commands = m_communicationService->getCommandsTransmitter();
    if (!m_commands) {
        qDebug() << "CommandsTransmitter == nullptr";
        return;
    }

    updateUIState(true);

    ui->currentSlideLabel->setText("Подключено!");
    ui->connectionStatusLabel->setText("Статус: Подключено");
    ui->settingsButton->setChecked(false);   // прячем панель подключения

    QMessageBox::information(this, "Успех",
                             " Подключение установлено!\n\n"
                             "Теперь вы можете управлять презентацией:\n"
                             "• «Вперёд» и «Назад» (или стрелки ← →) — переключение слайдов\n"
                             "• «Начать показ» — запуск демонстрации\n"
                             "• «Чёрный экран» — пауза, «Вернуть показ» — продолжить");
}
void MainWindow::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Right) {
        // Действие для стрелки Вправо
        ui->nextSlideButton->click();
    }
    else if (event->key() == Qt::Key_Left) {
        // Действие для стрелки Влево
        ui->prevSlideButton_2->click();
    }
    else {
        QMainWindow::keyPressEvent(event);
    }
}

//  МЕТОД ОТКЛЮЧЕНИЯ
void MainWindow::on_disconnectButton_clicked()
{
    qDebug() << "\n=== НАЖАТА КНОПКА 'ОТКЛЮЧИТЬ' ===";

    // СБРАСЫВАЕМ СТАТИЧЕСКИЙ ФЛАГ
    {
        static bool reset = false;
        if (!reset) {
            // Вызываем метод для сброса статического флага
            // (или используем другой механизм)
            reset = true;
        }
    }

    if (m_communicationService) {
        try {
            m_communicationService->disconnectServer();
            updateUIState(false);
            ui->currentSlideLabel->setText("Не подключено");
            ui->connectionStatusLabel->setText("Статус: Отключено");
            qDebug() << " Отключено успешно";

            m_commands = nullptr;
            m_errorMessageCount = 0;
            m_clockTimer->stop();
            ui->timerLabel->setText("00:00:00");
            ui->nextSlideLabel->setText("—");
            ui->settingsButton->setChecked(true);   // снова показываем панель подключения
        } catch (const std::exception& e) {
            qDebug() << "ОШИБКА ПРИ ОТКЛЮЧЕНИИ:" << e.what();
            QMessageBox::critical(this, "Ошибка",
                                  QString("Не удалось отключиться:\n%1").arg(e.what()));
        }
    }
}
//  КНОПКА "НАЗАД"
void MainWindow::on_prevSlideButton_2_clicked()
{
    if (m_communicationService) {
//        ui->prevSlideButton_2->setEnabled(false);
        m_communicationService->previousSlide();
        QTimer::singleShot(500, this, [this]() {
            if (m_commands) ui->prevSlideButton_2->setEnabled(true);
        });
    }
}

//  КНОПКА "ВПЕРЕД"
void MainWindow::on_nextSlideButton_clicked()
{
    if (m_communicationService) {
//        ui->nextSlideButton->setEnabled(false);
        m_communicationService->nextSlide();
        QTimer::singleShot(500, this, [this]() {
            if (m_commands) ui->nextSlideButton->setEnabled(true);
        });
    }
}

//  КНОПКА "СТАРТ ПРЕЗЕНТАЦИИ"
void MainWindow::on_startPresentationButton_clicked()
{

    qDebug() << "\n=== НАЖАТА КНОПКА 'СТАРТ ПРЕЗЕНТАЦИИ' ===";
    if (m_commands) {
        resetLaserButtonState();  // ← Сбрасываем указку
        m_commands->startPresentation();
    } else {
        QMessageBox::warning(this, "Ошибка", "Сначала подключитесь к компьютеру!");
    }


}


//  КНОПКА "СТОП ПРЕЗЕНТАЦИИ"
void MainWindow::on_stopPresentationButton_clicked()
{
    qDebug() << "\n=== НАЖАТА КНОПКА 'СТОП ПРЕЗЕНТАЦИИ' ===";

    if (m_commands) {
        m_commands->stopPresentation();
    } else {
        QMessageBox::warning(this, "Ошибка", "Сначала подключитесь к компьютеру!");
    }
}

//  КНОПКА "ПУСТОЙ ЭКРАН"
void MainWindow::on_blankScreenButton_clicked()
{
    qDebug() << "\n=== НАЖАТА КНОПКА 'ПУСТОЙ ЭКРАН' ===";

    if (m_commands) {
        m_commands->setUpBlankScreen();
    } else {
        QMessageBox::warning(this, "Ошибка", "Сначала подключитесь к компьютеру!");
    }

}

//  КНОПКА "ПРОДОЛЖИТЬ ПОКАЗ" (убрать пустой экран)
void MainWindow::on_resumePresentationButton_clicked()
{
    qDebug() << "\n=== НАЖАТА КНОПКА 'ПРОДОЛЖИТЬ ПОКАЗ' ===";
    if (m_commands) {
        m_commands->resumePresentation();
    } else {
        QMessageBox::warning(this, "Ошибка", "Сначала подключитесь к компьютеру!");
    }
}

//  КНОПКА "К СЛАЙДУ N" (в поле номер с 1, в протоколе goto_slide — с 0)
void MainWindow::on_gotoSlideButton_clicked()
{
    qDebug() << "\n=== НАЖАТА КНОПКА 'К СЛАЙДУ' ===";
    if (!m_commands) {
        QMessageBox::warning(this, "Ошибка", "Сначала подключитесь к компьютеру!");
        return;
    }
    const int slideNumber = ui->gotoSlideSpinBox->value();
    const int total = m_slideShow ? m_slideShow->getSlidesCount() : 0;
    if (total > 0 && slideNumber > total) {
        QMessageBox::warning(this, "К слайду",
                             QString("В презентации всего %1 слайдов").arg(total));
        return;
    }
    m_commands->setCurrentSlide(slideNumber - 1);
}

//  ОБНОВЛЕНИЕ ИНТЕРФЕЙСА
void MainWindow::updateUIState(bool connected)
{
    qDebug() << "\n=== ОБНОВЛЕНИЕ СОСТОЯНИЯ ИНТЕРФЕЙСА ===";
    qDebug() << "Новое состояние:" << (connected ? "ПОДКЛЮЧЕНО" : "ОТКЛЮЧЕНО");

    // Кнопки управления включаем только если есть CommandsTransmitter
    bool canControl = connected && m_commands != nullptr;

    ui->connectButton->setEnabled(!connected);
    ui->disconnectButton->setEnabled(connected);
    ui->ipAddressInput->setEnabled(!connected);

    ui->prevSlideButton_2->setEnabled(canControl);
    ui->nextSlideButton->setEnabled(canControl);
    ui->startPresentationButton->setEnabled(canControl);
    ui->stopPresentationButton->setEnabled(canControl);
    ui->blankScreenButton->setEnabled(canControl);
    ui->resumePresentationButton->setEnabled(canControl);
    ui->gotoSlideSpinBox->setEnabled(canControl);
    ui->gotoSlideButton->setEnabled(canControl);
    ui->laser_Button->setEnabled(canControl);
    if (!connected && laserEnabled) {
        laserEnabled = false;
        ui->laser_Button->setText("Указка");
        ui->labelCordinat->clear();
    }

    qDebug() << "Кнопка 'Назад':" << (ui->prevSlideButton_2->isEnabled() ? "ВКЛ" : "ВЫКЛ");
    qDebug() << "Кнопка 'Вперед':" << (ui->nextSlideButton->isEnabled() ? "ВКЛ" : "ВЫКЛ");
    qDebug() << "======================================\n";
}

// Пустые методы (можно реализовать позже)
void MainWindow::onSocketConnected() {}
void MainWindow::onSocketDisconnected() {}
void MainWindow::onSocketError(const QString& error) {
    qDebug() << "Ошибка сокета:" << error;
}

void MainWindow::onSlideShowStarted(int slidesCount, int currentSlide)
{
    m_slideShow->setSlidesCount(slidesCount);
    m_slideShow->setCurrentSlideIndex(currentSlide);
    m_slideShow->setRunning(true);
    ui->gotoSlideSpinBox->setMaximum(qMax(1, slidesCount));
    if (!m_clockTimer->isActive()) {
        m_showClock.start();
        m_clockTimer->start(1000);
        updateClock();
    }
    ui->currentSlideLabel->setText(
        QString("Слайд %1 / %2").arg(currentSlide + 1).arg(slidesCount));
}

void MainWindow::onSlideChanged(int currentSlide)
{
    m_slideShow->setCurrentSlideIndex(currentSlide);

    ui->currentSlideLabel->setText(
        QString("Слайд %1 / %2")
            .arg(currentSlide + 1)
            .arg(m_slideShow->getSlidesCount()));

    // Показываем заметки
    QString notes = m_slideShow->getSlideNotes(currentSlide);
    if (notes.isEmpty() || notes == "<html><body><br/></body></html>") {
        ui->notesContentLabel->setText("Нет заметок");
    } else {
        QString plainNotes = notes;
        plainNotes.remove(QRegularExpression("<[^>]*>"));
        plainNotes = plainNotes.trimmed();
        ui->notesContentLabel->setText(plainNotes.isEmpty() ? "Нет заметок" : plainNotes);
    }

    updateSlideDisplay(currentSlide);
    updateNextSlidesList(currentSlide);
    updateNextSlidePreview(currentSlide);
}

void MainWindow::onSlidePreviewReceived(int slideIndex, const QByteArray& preview)
{
    m_slideShow->setSlidePreviewBytes(slideIndex, preview);

    // Если это текущий слайд — сразу показываем
    if (slideIndex == m_slideShow->getCurrentSlideIndex()) {
        updateSlideDisplay(slideIndex);
    }
    // Обновляем список следующих слайдов
    updateNextSlidesList(m_slideShow->getCurrentSlideIndex());
    updateNextSlidePreview(m_slideShow->getCurrentSlideIndex());
}

void MainWindow::onSlideNotesReceived(int slideIndex, const QString& notes)
{
    m_slideShow->setSlideNotes(slideIndex, notes);

    // Если это текущий слайд - сразу показываем
    if (slideIndex == m_slideShow->getCurrentSlideIndex()) {
        if (notes.isEmpty() || notes == "<html><body><br/></body></html>") {
            ui->notesContentLabel->setText("Нет заметок");
        } else {
            QString plainNotes = notes;
            plainNotes.remove(QRegularExpression("<[^>]*>"));
            plainNotes = plainNotes.trimmed();
            ui->notesContentLabel->setText(plainNotes.isEmpty() ? "Нет заметок" : plainNotes);
        }
    }
}

void MainWindow::updateSlideDisplay(int slideIndex)
{
    QByteArray previewBytes = m_slideShow->getSlidePreviewBytes(slideIndex);
    if (previewBytes.isEmpty()) {
        ui->mainSlideLabel->setText("Загрузка слайда...");
        return;
    }

    QPixmap pixmap;
    if (pixmap.loadFromData(previewBytes)) {
        // Масштабируем под размер label с сохранением пропорций
        QPixmap scaled = pixmap.scaled(
            ui->mainSlideLabel->size(),
            Qt::KeepAspectRatio,
            Qt::SmoothTransformation
            );
        ui->mainSlideLabel->setPixmap(scaled);
        ui->mainSlideLabel->setText(""); // убираем текст
    } else {
        ui->mainSlideLabel->setText("Ошибка загрузки слайда");
    }
}

void MainWindow::updateNextSlidesList(int currentSlide)
{
    ui->nextSlidesList->clear();

    int totalSlides = m_slideShow->getSlidesCount();
    // Показываем следующие 5 слайдов
    for (int i = currentSlide + 1; i < qMin(currentSlide + 6, totalSlides); ++i) {
        QListWidgetItem* item = new QListWidgetItem();
        item->setText(QString("Слайд %1").arg(i + 1));

        QByteArray previewBytes = m_slideShow->getSlidePreviewBytes(i);
        if (!previewBytes.isEmpty()) {
            QPixmap pixmap;
            if (pixmap.loadFromData(previewBytes)) {
                QPixmap scaled = pixmap.scaled(160, 90,
                                               Qt::KeepAspectRatio, Qt::SmoothTransformation);
                item->setIcon(QIcon(scaled));
            }
        }
        ui->nextSlidesList->addItem(item);
    }

    // размер иконок
    ui->nextSlidesList->setIconSize(QSize(160, 90));
}

void MainWindow::on_pushButton_clicked()
{
    // Заглушка - кнопка не используется
    qDebug() << "ℹ️ pushButton нажата (не используется)";
}


void MainWindow::on_laser_Button_clicked()
{
    if(ui->laser_Button->text()=="Указка"){
        qDebug()<<"Лазерная указка включена";
        ui->laser_Button->setText("Отключить");
        laserEnabled =true;
        m_commands->startPointer(0.5f, 0.5f);  // центр слайда
        setButtonActive(ui->laser_Button, true);

    }else{
        ui->laser_Button->setText("Указка");
        qDebug()<<"Лазерная указка отключена";
        laserEnabled = false;
        ui->labelCordinat->clear();
        m_commands->stopPointer();

        // ✅ Возвращаем цвет
        setButtonActive(ui->laser_Button, false);
    }

}

bool MainWindow::eventFilter(QObject *obj, QEvent *event)
{
    if (obj == ui->mainSlideLabel && laserEnabled && m_commands) {
        if (event->type() == QEvent::MouseMove) {
            QMouseEvent *mouseEvent = static_cast<QMouseEvent*>(event);
            int x = mouseEvent->pos().x();
            int y = mouseEvent->pos().y();

            ui->labelCordinat->setText(QString("X: %1, Y: %2").arg(x).arg(y));

            // НОРМАЛИЗУЕМ КООРДИНАТЫ (0-1) ОТНОСИТЕЛЬНО ИЗОБРАЖЕНИЯ СЛАЙДА.
            // Картинка вписана в поле с сохранением пропорций и выровнена по центру,
            // поэтому по краям есть пустые поля — их нужно вычесть.
            const QRect imageRect = slideImageRect();
            if (imageRect.isValid() && imageRect.contains(mouseEvent->pos())) {
                float normX = float(x - imageRect.x()) / imageRect.width();
                float normY = float(y - imageRect.y()) / imageRect.height();
                m_commands->movePointer(normX, normY);  // ← отправка в LibreOffice
            }
            return true;
        }

        // ✅ КЛИК МЫШИ - следующий слайд
        if (event->type() == QEvent::MouseButtonPress) {
            m_commands->performNextTransition();
            return true;
        }
    }
    return QMainWindow::eventFilter(obj, event);
}

// Прямоугольник, который занимает изображение слайда внутри mainSlideLabel.
QRect MainWindow::slideImageRect() const
{
    const QPixmap pixmap = ui->mainSlideLabel->pixmap();
    if (pixmap.isNull())
        return QRect();
    const QSize imageSize = pixmap.deviceIndependentSize().toSize();
    return QStyle::alignedRect(ui->mainSlideLabel->layoutDirection(),
                               ui->mainSlideLabel->alignment(),
                               imageSize,
                               ui->mainSlideLabel->contentsRect());
}

void MainWindow::resetLaserButtonState()
{
    if (laserEnabled) {
        qDebug() << " Сбрасываем состояние указки";
        laserEnabled = false;
        ui->laser_Button->setText("Указка");
        ui->labelCordinat->clear();
        setButtonActive(ui->laser_Button, false);
    }
}
void MainWindow::on_connectButton_3_clicked()
{
    qDebug() << "=== on_connectButton_3_clicked вызван ===";

    QListWidgetItem *selectedItem = ui->listWidget->currentItem();
    if (!selectedItem) {
        QMessageBox::warning(this, "Подключение", "Выберите сервер из списка!");
        return;
    }

    QString ip = selectedItem->data(Qt::UserRole).toString();
    qDebug() << "IP из списка:" << ip;

    ui->ipAddressInput->setText(ip);
    on_connectButton_clicked();
}

void MainWindow::onServerFound(const QString &name, const QString &ip, quint16 port)
{
    QString displayText = QString("%1 (%2)").arg(name, ip);
    QListWidgetItem *item = new QListWidgetItem(displayText, ui->listWidget);

    item->setData(Qt::UserRole, ip);
    item->setData(Qt::UserRole + 1, port);
}
void MainWindow::on_toggleSearchButton_clicked()
{
    bool nowVisible = ui->groupBox->isVisible();
    ui->groupBox->setVisible(!nowVisible);

    if (!nowVisible) {
        ui->listWidget->clear(); // очищаем старый список
        m_discoverer->startSearching();
    } else {
        m_discoverer->stopSearching();
    }
}
void MainWindow::on_slideshouButton_clicked(bool checked)
{
    if (checked) {
        ui->slideshouButton->setText("Отключить");
        autoStartTimer->start(ui->doubleSpinBox->value() * 1000);
    } else {
        ui->slideshouButton->setText("Слайд-шоу");
        autoStartTimer->stop();
    }


}




// ===================== ГОЛОСОВОЕ УПРАВЛЕНИЕ =====================

void MainWindow::onVoiceButtonToggled(bool checked)
{
    if (checked) {
        ui->voiceButton->setText("🎤 Выключить голос");
        m_voice->start();
    } else {
        m_voice->stop();
    }
}

void MainWindow::executeVoiceCommand(const QString &command)
{
    if (!m_commands) {
        ui->voiceStatusLabel->setText("Команда «" + command + "» не выполнена:\nнет подключения");
        return;
    }

    QString description;
    if (command == "NEXT") {
        ui->nextSlideButton->click();
        description = "следующий слайд";
    } else if (command == "PREV") {
        ui->prevSlideButton_2->click();
        description = "предыдущий слайд";
    } else if (command == "FIRST") {
        m_commands->setCurrentSlide(0);
        description = "первый слайд";
    } else if (command == "LAST") {
        int total = m_slideShow ? m_slideShow->getSlidesCount() : 0;
        if (total <= 0) {
            ui->voiceStatusLabel->setText("Голос: число слайдов пока неизвестно");
            return;
        }
        m_commands->setCurrentSlide(total - 1);
        description = "последний слайд";
    } else if (command == "START") {
        on_startPresentationButton_clicked();
        description = "старт презентации";
    } else if (command == "STOP") {
        on_stopPresentationButton_clicked();
        description = "стоп презентации";
    } else if (command == "BLANK") {
        m_commands->setUpBlankScreen();
        description = "пустой экран";
    } else if (command == "RESUME") {
        m_commands->resumePresentation();
        description = "продолжить показ";
    } else {
        qDebug() << "Неизвестная голосовая команда:" << command;
        return;
    }

    ui->voiceStatusLabel->setText("✔ Команда: " + description);
}


// ===================== ПУЛЬТ ДОКЛАДЧИКА =====================

// Кнопка «⚙ Подключение» показывает/прячет панель подключения
void MainWindow::on_settingsButton_toggled(bool checked)
{
    ui->connectionPanel->setVisible(checked);
}

// Часы показа в верхней панели (ЧЧ:ММ:СС)
void MainWindow::updateClock()
{
    const qint64 seconds = m_showClock.elapsed() / 1000;
    ui->timerLabel->setText(QString("%1:%2:%3")
                                .arg(seconds / 3600, 2, 10, QChar('0'))
                                .arg((seconds / 60) % 60, 2, 10, QChar('0'))
                                .arg(seconds % 60, 2, 10, QChar('0')));
}

// Крупное превью следующего слайда в правой колонке
void MainWindow::updateNextSlidePreview(int currentSlide)
{
    const int next = currentSlide + 1;
    const int total = m_slideShow->getSlidesCount();
    if (total > 0 && next >= total) {
        ui->nextSlideLabel->setText("Конец презентации");
        return;
    }
    QPixmap pixmap;
    if (pixmap.loadFromData(m_slideShow->getSlidePreviewBytes(next))) {
        ui->nextSlideLabel->setPixmap(pixmap.scaled(ui->nextSlideLabel->size(),
                                                    Qt::KeepAspectRatio,
                                                    Qt::SmoothTransformation));
    } else {
        ui->nextSlideLabel->setText(QString("Слайд %1").arg(next + 1));
    }
}

// При изменении размера окна перемасштабируем картинки слайдов
void MainWindow::resizeEvent(QResizeEvent *event)
{
    QMainWindow::resizeEvent(event);
    if (m_slideShow && m_slideShow->getSlidesCount() > 0) {
        const int current = m_slideShow->getCurrentSlideIndex();
        updateSlideDisplay(current);
        updateNextSlidePreview(current);
    }
}

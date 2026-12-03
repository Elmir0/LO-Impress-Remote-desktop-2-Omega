# Голосовое управление

Офлайн-распознавание команд на Vosk. Qt-программа сама запускает
`voice_control.py` кнопкой «🎤 Голосовое управление» и читает команды из его вывода.

## Установка (Linux Mint / Ubuntu)

```bash
cd voice
sudo apt install libportaudio2 python3-venv
python3 -m venv .venv
.venv/bin/pip install vosk sounddevice
```

Скачать модель https://alphacephei.com/vosk/models/vosk-model-small-ru-0.22.zip
и распаковать сюда, чтобы получилось `voice/vosk-model-small-ru-0.22/`.

Проверка без Qt (покажет, что слышит микрофон):

```bash
.venv/bin/python voice_control.py
.venv/bin/python voice_control.py --list-devices   # если микрофон не тот
```

## Команды

| Фраза | Действие |
|---|---|
| «следующий слайд», «слайд вперёд» | вперёд |
| «предыдущий слайд», «слайд назад» | назад |
| «первый слайд» / «последний слайд» | переход к первому / последнему |
| «начать презентацию», «запустить презентацию» | старт показа |
| «остановить презентацию», «закончить презентацию» | стоп показа |
| «чёрный экран», «пустой экран» | пустой экран |
| «продолжить презентацию», «вернуть экран» | вернуть показ |

Новые фразы добавляются в словарь `COMMANDS` в `voice_control.py`,
новые действия добавляются в `MainWindow::executeVoiceCommand`.

## Как это устроено

```
микрофон → voice_control.py (Vosk) → stdout: "CMD NEXT"
        → QProcess в VoiceController → сигнал commandRecognized("NEXT")
        → MainWindow::executeVoiceCommand → CommandsTransmitter → LibreOffice Impress
```

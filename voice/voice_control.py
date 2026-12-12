"""
Голосовое управление презентацией (модуль для VKR / LO Impress Remote).

Работает офлайн на Vosk: распознаватель знает только фразы-команды из
словаря COMMANDS, всё остальное он помечает как [unk], и такие фразы
пропускаются.

Установка (Linux):
    sudo apt install libportaudio2 python3-venv
    python3 -m venv .venv
    .venv/bin/pip install vosk sounddevice
Установка (Windows):
    py -m pip install vosk sounddevice

Модель (один раз): скачать vosk-model-small-ru-0.22 с alphacephei.com/vosk/models
и распаковать в папку voice/ рядом с этим скриптом.

Запуск отдельно (для проверки микрофона):
    python3 voice_control.py                 # печатает распознанные команды
    python3 voice_control.py --list-devices  # список микрофонов
    python3 voice_control.py --device 2      # выбрать микрофон по номеру
    python3 voice_control.py --keys          # ещё и нажимать стрелки (нужен pyautogui)

Из Qt-программы скрипт запускается с флагом --qt. Тогда он пишет в stdout
строки машинного протокола, по одной на событие:
    READY                    модель загружена, микрофон слушается
    HEARD <уверенность> <текст>  что услышано (для отображения в интерфейсе)
    CMD <КОМАНДА>            распознана команда: NEXT, PREV, START, STOP, ...
    INFO <текст>             служебное сообщение
    ERROR <текст>            ошибка, после неё скрипт завершается
"""

import argparse
import json
import queue
import sys
import time
from pathlib import Path

SAMPLE_RATE = 16000
SCRIPT_DIR = Path(__file__).resolve().parent
DEFAULT_MODEL = "vosk-model-small-ru-0.22"

# Фраза -> команда. Писать через «е»: варианты с «ё» скрипт подберёт сам.
COMMANDS = {
    "следующий слайд": "NEXT",
    "слайд вперед": "NEXT",
    "предыдущий слайд": "PREV",
    "слайд назад": "PREV",
    "первый слайд": "FIRST",
    "последний слайд": "LAST",
    "начать презентацию": "START",
    "запустить презентацию": "START",
    "остановить презентацию": "STOP",
    "закончить презентацию": "STOP",
    "черный экран": "BLANK",
    "пустой экран": "BLANK",
    "продолжить презентацию": "RESUME",
    "вернуть экран": "RESUME",
}

MIN_CONFIDENCE = 0.70  # порог уверенности (0..1)
COOLDOWN_SEC = 1.5     # пауза после срабатывания, чтобы не было двойных переходов

QT_MODE = False


def normalize(text: str) -> str:
    return text.lower().replace("ё", "е").strip()


def emit(kind: str, message: str = "") -> None:
    """Вывод: в режиме --qt строки протокола, иначе понятный человеку текст."""
    if QT_MODE:
        print(f"{kind} {message}".rstrip(), flush=True)
        return
    labels = {
        "READY": "Слушаю... Скажи, например, «следующий слайд». Ctrl+C для выхода.",
        "CMD": f">>> КОМАНДА: {message}",
        "HEARD": f"Услышано: {message}",
        "INFO": f"  ({message})",
        "ERROR": f"ОШИБКА: {message}",
    }
    print(labels.get(kind, message), file=sys.stderr if kind == "ERROR" else sys.stdout, flush=True)


def fail(message: str) -> None:
    emit("ERROR", message)
    sys.exit(1)


def build_grammar(model) -> list:
    """Для каждой фразы выбирает написание (с «е» или «ё»), которое есть в словаре модели.

    Если слова нет в словаре, Vosk молча выкидывает фразу из грамматики,
    и команда никогда не срабатывает. Поэтому проверяем заранее.
    """
    variants_of = {
        "вперед": ["вперед", "вперёд"],
        "черный": ["черный", "чёрный"],
    }
    grammar = []
    for phrase in COMMANDS:
        options = [[]]
        for word in phrase.split():
            options = [o + [v] for o in options for v in variants_of.get(word, [word])]
        found = [" ".join(o) for o in options if all(model.vosk_model_find_word(w) != -1 for w in o)]
        if found:
            grammar.extend(found)
        else:
            emit("INFO", f"фразы «{phrase}» нет в словаре модели, она отключена")
    if not grammar:
        fail("ни одной фразы-команды нет в словаре модели")
    return grammar + ["[unk]"]


def press_keys(cmd: str) -> None:
    """Нажимает стрелку в активном окне (отдельный режим без Qt-программы)."""
    try:
        import pyautogui
    except ImportError:
        emit("INFO", "для --keys установи pyautogui")
        return
    pyautogui.FAILSAFE = False
    keys = {"NEXT": "right", "PREV": "left", "FIRST": "home", "LAST": "end"}
    if cmd in keys:
        pyautogui.press(keys[cmd])


def main() -> None:
    global QT_MODE

    parser = argparse.ArgumentParser(description="Голосовое управление презентацией")
    parser.add_argument("--model", default=DEFAULT_MODEL, help="папка модели Vosk")
    parser.add_argument("--device", type=int, default=None, help="номер микрофона")
    parser.add_argument("--qt", action="store_true", help="машинный вывод для Qt-программы")
    parser.add_argument("--keys", action="store_true", help="нажимать стрелки в активном окне")
    parser.add_argument("--list-devices", action="store_true")
    parser.add_argument("--min-conf", type=float, default=MIN_CONFIDENCE)
    parser.add_argument("--no-denoise", action="store_true", help="выключить шумоподавление")
    args = parser.parse_args()
    QT_MODE = args.qt

    # Чтобы кириллица не ломалась при чтении из QProcess (особенно в Windows).
    try:
        sys.stdout.reconfigure(encoding="utf-8")
        sys.stderr.reconfigure(encoding="utf-8")
    except AttributeError:
        pass

    try:
        import sounddevice as sd
    except OSError:
        fail("не найдена библиотека PortAudio (Linux: sudo apt install libportaudio2)")
    except ImportError:
        fail("не установлен модуль sounddevice (pip install sounddevice)")
    try:
        from vosk import KaldiRecognizer, Model, SetLogLevel
    except ImportError:
        fail("не установлен модуль vosk (pip install vosk)")

    if args.list_devices:
        print(sd.query_devices())
        return

    # Модель ищем сначала как указано, потом рядом со скриптом:
    # так скрипт работает при запуске из любой папки (в том числе из Qt).
    model_path = Path(args.model)
    if not model_path.is_absolute() and not model_path.exists():
        model_path = SCRIPT_DIR / args.model
    if not model_path.is_dir():
        fail(f"не найдена модель {model_path}. Скачай {DEFAULT_MODEL} и распакуй в {SCRIPT_DIR}")

    SetLogLevel(-1)
    try:
        model = Model(str(model_path))
    except Exception:
        fail(f"не удалось загрузить модель из {model_path}")

    grammar = build_grammar(model)
    recognizer = KaldiRecognizer(model, SAMPLE_RATE, json.dumps(grammar, ensure_ascii=False))
    recognizer.SetWords(True)
    phrase_to_cmd = {normalize(p): c for p, c in COMMANDS.items()}

    denoiser = None
    if not args.no_denoise:
        try:
            import numpy as np
            from dpdf_stream import DPDFNetStream
            denoiser = DPDFNetStream(str(SCRIPT_DIR / "baseline.onnx"))
            emit("INFO", "шумоподавление включено")
        except Exception as e:
            emit("INFO", f"шумоподавление недоступно ({e}), работаю без него")

    audio_q: "queue.Queue[bytes]" = queue.Queue()

    def callback(indata, frames, time_info, status):
        if status:
            emit("INFO", str(status))
        audio_q.put(bytes(indata))

    last_fired = 0.0
    try:
        stream = sd.RawInputStream(
            samplerate=SAMPLE_RATE,
            blocksize=4000,
            device=args.device,
            dtype="int16",
            channels=1,
            callback=callback,
        )
    except Exception as e:
        fail(f"не удалось открыть микрофон: {e}")

    with stream:
        emit("READY")
        try:
            while True:
                data = audio_q.get()
                if denoiser is not None:
                    pcm = np.frombuffer(data, dtype=np.int16).astype(np.float32) / 32768.0
                    clean = denoiser.process(pcm)
                    data = (np.clip(clean, -1, 1) * 32767).astype(np.int16).tobytes()
                if not recognizer.AcceptWaveform(data):
                    continue

                result = json.loads(recognizer.Result())
                text = normalize(result.get("text", ""))
                if not text or "[unk]" in text:
                    continue

                words = result.get("result", [])
                conf = min((w.get("conf", 0) for w in words), default=0)
                emit("HEARD", f"{conf:.2f} {text}" if QT_MODE else f"«{text}» ({conf:.2f})")

                cmd = phrase_to_cmd.get(text)
                if cmd is None:
                    # Иногда две команды склеиваются: «следующий слайд следующий слайд».
                    cmd = next((c for p, c in phrase_to_cmd.items() if text.startswith(p)), None)
                if cmd is None:
                    continue
                if conf < args.min_conf:
                    emit("INFO", f"отброшено «{text}»: уверенность {conf:.2f} < {args.min_conf}")
                    continue
                if time.time() - last_fired < COOLDOWN_SEC:
                    emit("INFO", f"пауза, «{text}» пропущено")
                    continue

                emit("CMD", cmd)
                if args.keys:
                    press_keys(cmd)
                last_fired = time.time()
        except KeyboardInterrupt:
            if not QT_MODE:
                print("\nВыход.")


if __name__ == "__main__":
    main()

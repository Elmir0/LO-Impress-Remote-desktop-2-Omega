"""
Потоковый шумодав DPDFNet (модель baseline.onnx, Ceva Inc.).
Нужно: numpy и onnxruntime.
"""
import numpy as np
import onnxruntime as ort


def vorbis_window(n=320):
    """Окно Ворбиса: плавно гасит края куска, чтобы не было щелчков (window_type = vorbis)."""
    i = np.arange(n)
    return np.sin(0.5 * np.pi * np.sin(np.pi * (i + 0.5) / n) ** 2).astype(np.float32)


class DPDFNetStream:
    HOP = 160   # hop_length: сдвиг 10 мс
    WIN = 320   # window_length: окно 20 мс

    def __init__(self, onnx_path, threads=1):
        # 1. Загружаем нейросеть через onnxruntime (на 1 ядре процессора)
        so = ort.SessionOptions()
        so.intra_op_num_threads = threads
        so.inter_op_num_threads = 1
        self.sess = ort.InferenceSession(onnx_path, so, providers=["CPUExecutionProvider"])

        # 2. Начальная «память» модели: числа из настроек внутри файла
        meta = self.sess.get_modelmeta().custom_metadata_map
        erb = np.array(meta["erb_norm_init"].split(","), dtype=np.float32)
        spec = np.array(meta["spec_norm_init"].split(","), dtype=np.float32)
        self.state = np.zeros(int(meta["state_size"]), np.float32)   # 38256 нулей
        self.state[:len(erb)] = erb                                  # первые 32 — erb_norm_init
        self.state[len(erb):len(erb) + len(spec)] = spec             # следующие 96 — spec_norm_init

        # 3. Буферы для потоковой обработки
        self.win = vorbis_window(self.WIN)
        self.prev = np.zeros(self.HOP, np.float32)     # предыдущие 10 мс звука
        self.pending = np.zeros(0, np.float32)         # остаток, не набравший 10 мс
        self.tail = np.zeros(self.HOP, np.float32)     # хвост прошлого куска для склейки

    def process(self, x):
        """x: звук float32 от -1 до 1, 16 кГц, любой длины. Возвращает очищенный звук."""
        self.pending = np.concatenate([self.pending, np.asarray(x, np.float32)])
        out = []
        while len(self.pending) >= self.HOP:              # пока есть целые 10 мс
            hop = self.pending[:self.HOP]
            self.pending = self.pending[self.HOP:]

            # а) 20 мс звука (прошлые 10 + новые 10) с плавными краями
            frame = np.concatenate([self.prev, hop]) * self.win
            self.prev = hop

            # б) раскладываем на 161 частоту -> форма [1, 1, 161, 2]
            c = np.fft.rfft(frame)
            spec = np.stack([c.real, c.imag], -1).astype(np.float32)[None, None]

            # в) нейросеть: частоты с шумом + память -> чистые частоты + новая память
            clean, self.state = self.sess.run(None, {"spec": spec, "state_in": self.state})

            # г) собираем из частот звук обратно
            c2 = clean[0, 0, :, 0] + 1j * clean[0, 0, :, 1]
            td = np.fft.irfft(c2, n=self.WIN).astype(np.float32) * self.win

            # д) склеиваем с хвостом прошлого куска (куски перекрываются на 10 мс)
            out.append(self.tail + td[:self.HOP])
            self.tail = td[self.HOP:].copy()
        return np.concatenate(out) if out else np.zeros(0, np.float32)

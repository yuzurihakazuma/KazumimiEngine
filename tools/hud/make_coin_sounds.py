"""コインが所持数に届いた時の音（コイン取得演出 企画書の案B：続けて取るほど音が高くなる）。

resources/ui/coin/se_coin_0.wav 〜 se_coin_7.wav を作る。番号が大きいほど高い（ドレミソラ…の音階で上がる）。
「チン」と短く鳴る鈴の音：短い前打ち（4 度下）→ 本音。倍音を少し混ぜ、すぐ減衰させる。

    python tools/hud/make_coin_sounds.py
"""
import math
import struct
import wave
from pathlib import Path

OUT = Path(__file__).resolve().parents[2] / 'project' / 'resources' / 'ui' / 'coin'
RATE = 44100
# 本音の高さ（Hz）：E6 から長調の五音音階で上がる（ミ・ソ#・シ・ド#・ミ…）
BASE = 1318.5
STEPS = [0, 4, 7, 9, 12, 16, 19, 21]  # 半音


def tone(freq, length, decay, gain):
    samples = []
    for i in range(int(RATE * length)):
        t = i / RATE
        env = math.exp(-t * decay) * min(1.0, t / 0.002)  # 2ms で立ち上がり、指数で減衰
        s = (math.sin(2 * math.pi * freq * t)
             + 0.35 * math.sin(2 * math.pi * freq * 2.0 * t)
             + 0.12 * math.sin(2 * math.pi * freq * 3.01 * t))
        samples.append(s * env * gain)
    return samples


def make(index):
    freq = BASE * 2 ** (STEPS[index] / 12)
    grace = tone(freq * 0.75, 0.045, 30.0, 0.45)       # 前打ち（短い）
    main = tone(freq, 0.32, 11.0, 0.55)                # 本音
    data = grace + main
    peak = max(abs(s) for s in data) or 1.0
    scale = 0.7 / peak
    path = OUT / f'se_coin_{index}.wav'
    with wave.open(str(path), 'wb') as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes(b''.join(struct.pack('<h', int(max(-1.0, min(1.0, s * scale)) * 32767)) for s in data))
    print('wrote', path)


if __name__ == '__main__':
    OUT.mkdir(parents=True, exist_ok=True)
    for i in range(len(STEPS)):
        make(i)

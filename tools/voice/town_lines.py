# THE TOWN'S LINES -> raw recordings (tools/voice/make_town.sh runs it): town_lines.py <town_voice.cpp> <raw dir> <models dir>
# <raw dir>/<voice>/<line number>.wav and <raw dir>/said.txt: what each was made from (a line is spoken again when that changes).
import json, os, re, sys
import soundfile as sf
from kokoro_onnx import Kokoro

src = open(sys.argv[1], encoding='utf-8').read()
raw, models = sys.argv[2], sys.argv[3]
body = src[src.index('lines[]{'):]
body = re.sub(r'//[^\n]*', '', body[:body.index('};')])
lines = [m.replace('\\"', '"') for m in re.findall(r'"((?:[^"\\]|\\.)*)"', body)]

# the game's voice names (town_voice.cpp kVoices): four women, four men; the model's voice and how fast it speaks
VOICES = {'w1': ('af_heart', 1.04), 'w2': ('bf_emma', 1.0), 'w3': ('af_bella', 1.03), 'w4': ('af_kore', 1.02),
          'm1': ('am_michael', 1.04), 'm2': ('bm_george', 1.05), 'm3': ('am_fenrir', 1.03), 'm4': ('am_puck', 1.03)}
book = os.path.join(raw, 'said.txt')
said = json.load(open(book)) if os.path.exists(book) else {}
todo = []
for v, (name, speed) in VOICES.items():
    os.makedirs(os.path.join(raw, v), exist_ok=True)
    for i, s in enumerate(lines):
        out = os.path.join(raw, v, f'{i}.wav')
        if s and (said.get(f'{v}/{i}') != [s, name, speed] or not os.path.exists(out)):
            todo.append((v, i, s, name, speed, out))
print(len(lines) - 1, 'lines,', len(todo), 'to speak')
if todo:
    k = Kokoro(os.path.join(models, 'kokoro-v1.0.onnx'), os.path.join(models, 'voices-v1.0.bin'))
    for v, i, s, name, speed, out in todo:
        a, sr = k.create(s, voice=name, speed=speed, lang='en-us' if name[0] == 'a' else 'en-gb')
        sf.write(out, a, sr)
        said[f'{v}/{i}'] = [s, name, speed]
    json.dump(said, open(book, 'w'), indent=0)

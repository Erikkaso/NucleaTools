"""Gate: room FA/h per time block + held-out voices recall (clean and mixed with room test-block noise)."""
import sys, json
from pathlib import Path
import numpy as np
sys.path.insert(0, 'train_models')
from train_multispeaker_v3 import feature, load_audio, predict_int8, tf
from hard_negative_mining import temporal_ranges
HIGH = .98
def confirmed(s, thr):
    ev, last = 0, -99
    for i in range(len(s)):
        if i - last < 12: continue  # 2 s at 160 ms
        w = s[max(0, i-2):i+1]
        if (w >= thr).sum() >= 2 and s[i] >= thr or (w.max() >= HIGH and (w >= .5).sum() >= 2 and s[i] >= .5):
            ev += 1; last = i
    return ev
def scores(ip, a, stride=2560):
    st = range(0, len(a)-16000, stride); out = []
    st = list(st)
    for i in range(0, len(st), 128): out += predict_int8(ip, np.array([feature(a[j:j+16000]) for j in st[i:i+128]])).tolist()
    return np.array(out)
room = load_audio(Path('dataset/background_room/sala_ambiente.wav')); r = temporal_ranges(len(room))
noise = room[r['test'][0]:r['test'][1]]
th = sorted(p for v in ('lara', 'ryam', 'gabriel') for p in Path('dataset/real').glob(f'wakeword_{v}/clean/*.wav'))  # never in training, any seed
rng = np.random.default_rng(0)
for m in sys.argv[1:]:
    d = Path(m).parent; thr = float(__import__('os').environ.get('THR') or json.load(open(d/'results.json'))['calibration']['threshold'])
    ip = tf.lite.Interpreter(model_path=m, num_threads=4); ip.allocate_tensors()
    row = {'model': d.name, 'thr': round(thr, 4)}
    for blk in ('train', 'validation', 'test'):
        lo, hi = r[blk]; s = scores(ip, room[lo:hi], 2560)
        row[blk + '_events_per_h'] = round(confirmed(s, thr) / ((hi-lo)/16000/3600), 1)
    clean = [load_audio(p) for p in th]; clean = [a[:16000] if len(a) >= 16000 else np.pad(a, (0, 16000-len(a))) for a in clean]
    for snr in (None, 20, 10):
        x = []
        for a in clean:
            if snr is not None:
                n = noise[(k := int(rng.integers(0, len(noise)-16000))):k+16000]
                a = a + n * (np.sqrt(np.mean(a**2)) / max(np.sqrt(np.mean(n**2)), 1e-8)) * 10**(-snr/20)
                a = a * min(1., .98 / max(np.abs(a).max(), 1e-8))
            x.append(feature(a.astype(np.float32)))
        row[f'heldout_snr{snr}'] = f'{int((predict_int8(ip, np.array(x)) >= thr).sum())}/{len(x)}'
    print(json.dumps(row), flush=True)

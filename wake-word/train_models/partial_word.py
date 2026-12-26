"""Train-only partial-word negatives cut from whole-word positives."""
import numpy as np

FRAME = 320  # 20 ms at 16 kHz
MIN_SPAN = 3200  # shorter voiced regions are too brief to cut meaningfully
FADE = 160  # 10 ms, avoids a click at the artificial cut


def word_span(audio: np.ndarray, floor_db: float = -50., relative_db: float = -30.):
    """Voiced region as (start, stop) samples, or None when there is too little."""
    audio = np.asarray(audio, dtype=np.float64)
    ac = audio - np.mean(audio)
    frames = ac[:len(ac) // FRAME * FRAME].reshape(-1, FRAME)
    db = 20 * np.log10(np.maximum(np.sqrt(np.mean(frames**2, axis=1)), 1e-10))
    active = np.flatnonzero(db > max(floor_db, float(db.max()) + relative_db))
    if len(active) < 6:
        return None
    start, stop = int(active[0]) * FRAME, (int(active[-1]) + 1) * FRAME
    return (start, stop) if stop - start >= MIN_SPAN else None


def partial_word_variants(audio: np.ndarray, rng: np.random.Generator,
                          fraction=(.25, .55)) -> dict[str, np.ndarray]:
    """Fragments covering a minority of the word ('Nu', '...clea', '...cl...').

    Each fragment is placed on a room-noise bed measured from the same clip.
    Head fragments tend to sit at the right edge and tail fragments at the left,
    as when the word is entering or leaving the sliding one-second window.
    """
    audio = np.asarray(audio, dtype=np.float32)
    span = word_span(audio)
    if span is None or len(audio) != 16000:
        return {}
    start, stop = span
    length = stop - start
    frames = (audio[:len(audio) // FRAME * FRAME] - audio.mean()).reshape(-1, FRAME)
    floor_rms = float(np.percentile(np.sqrt(np.mean(frames**2, axis=1)), 10))
    result = {}
    for name in ('head', 'tail', 'mid'):
        keep = int(length * rng.uniform(*fraction))
        if name == 'head':
            piece = audio[start:start + keep].copy()
            piece[-FADE:] *= np.linspace(1, 0, min(FADE, len(piece)), dtype=np.float32)
        elif name == 'tail':
            piece = audio[stop - keep:stop].copy()
            piece[:FADE] *= np.linspace(0, 1, min(FADE, len(piece)), dtype=np.float32)
        else:
            first = start + (length - keep) // 2
            piece = audio[first:first + keep].copy()
            piece[:FADE] *= np.linspace(0, 1, min(FADE, len(piece)), dtype=np.float32)
            piece[-FADE:] *= np.linspace(1, 0, min(FADE, len(piece)), dtype=np.float32)
        room = 16000 - len(piece)
        if name == 'head' and rng.random() < .7:
            offset = room - int(rng.integers(0, min(3200, room) + 1))
        elif name == 'tail' and rng.random() < .7:
            offset = int(rng.integers(0, min(3200, room) + 1))
        else:
            offset = int(rng.integers(0, room + 1))
        output = rng.normal(0, floor_rms, 16000).astype(np.float32)
        output[offset:offset + len(piece)] += piece
        output *= 10**(rng.uniform(-10, 3) / 20)
        output *= min(1., .98 / max(float(np.max(np.abs(output))), 1e-8))
        result[name] = output
    return result

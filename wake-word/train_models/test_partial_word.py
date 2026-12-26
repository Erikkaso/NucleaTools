import unittest

import numpy as np

from partial_word import partial_word_variants, word_span


def word(seed=0):
    rng = np.random.default_rng(seed)
    audio = rng.normal(0, .002, 16000).astype(np.float32)
    t = np.arange(8000)
    audio[4000:12000] += (.3 * np.sin(t * .15) * np.hanning(8000)).astype(np.float32)
    return audio


class PartialWordTests(unittest.TestCase):
    def test_span_finds_the_voiced_region(self):
        start, stop = word_span(word())
        self.assertLess(abs(start - 4000), 2400)
        self.assertLess(abs(stop - 12000), 2400)

    def test_silence_and_short_blips_have_no_span(self):
        self.assertIsNone(word_span(np.zeros(16000, dtype=np.float32)))
        blip = np.zeros(16000, dtype=np.float32)
        blip[8000:8400] = .5
        self.assertIsNone(word_span(blip))

    def test_variants_are_one_second_bounded_and_partial(self):
        audio = word()
        variants = partial_word_variants(audio, np.random.default_rng(1))
        self.assertEqual(set(variants), {'head', 'tail', 'mid'})
        for name, fragment in variants.items():
            self.assertEqual(len(fragment), 16000, name)
            self.assertLessEqual(float(np.max(np.abs(fragment))), .981, name)
            # A fragment holds less than the whole word's energy.
            self.assertLess(np.sum(fragment**2), np.sum(audio**2), name)

    def test_deterministic_for_a_seed_and_empty_for_unusable_audio(self):
        a = partial_word_variants(word(), np.random.default_rng(7))
        b = partial_word_variants(word(), np.random.default_rng(7))
        for name in a:
            np.testing.assert_array_equal(a[name], b[name])
        self.assertEqual(partial_word_variants(np.zeros(16000, dtype=np.float32),
                                               np.random.default_rng(1)), {})
        self.assertEqual(partial_word_variants(word()[:8000], np.random.default_rng(1)), {})


if __name__ == '__main__':
    unittest.main()

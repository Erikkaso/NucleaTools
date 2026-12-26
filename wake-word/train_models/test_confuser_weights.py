import unittest

import numpy as np

import train_multispeaker_v3 as trainer


def row(label, speaker, group, weight=1.):
    return {'label': label, 'speaker': speaker, 'group': group, 'weight': weight}


def share(rows, kind):
    values = trainer.weights_for(rows)
    return float(sum(v for v, r in zip(values, rows) if r['speaker'] == kind))


class ConfuserWeightTests(unittest.TestCase):
    def rows(self, with_confusers):
        rows = [row(1, 'eric', f'eric:{i}') for i in range(4)] + [row(1, 'gabriel', f'g:{i}') for i in range(4)]
        rows += [row(0, 'speech', f'voice:{i}') for i in range(6)] + [row(0, 'noise', f'n:{i}') for i in range(6)]
        if with_confusers:
            rows += [row(0, 'synthetic_confuser', 'c', .5) for _ in range(30)]
            rows += [row(0, 'partial_word', f'p:{i}') for i in range(12)]
        return rows

    def test_each_confuser_kind_gets_a_fixed_share_regardless_of_count(self):
        rows = self.rows(True)
        positives = sum(trainer.weights_for(rows)[i] for i, r in enumerate(rows) if r['label'])
        for kind in trainer.CONFUSER_KINDS:
            self.assertAlmostEqual(share(rows, kind) / positives, trainer.CONFUSER_SHARE, places=5)

    def test_without_confusers_other_negative_weights_are_unchanged(self):
        base = self.rows(False)
        self.assertAlmostEqual(share(base, 'speech') / share(base, 'noise'), .6 / .4, places=5)

    def test_confusers_do_not_dilute_speech_or_noise_targets(self):
        with_c, without = self.rows(True), self.rows(False)
        ratio = lambda rows: share(rows, 'speech') / share(rows, 'noise')
        self.assertAlmostEqual(ratio(with_c), ratio(without), places=5)


if __name__ == '__main__':
    unittest.main()

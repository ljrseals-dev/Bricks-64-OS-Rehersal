"""Top of the stack: the self-optimizing compiler and the only code path that writes weights."""
from __future__ import annotations
import json, os, random
from dataclasses import dataclass
from .core import Weights, SparseDelta, Base64Codec, save_weights, load_weights, canon, sha256, _atomic_write
from .adapters import AnchorError


class SparseCompiler:
    """Proposes k-sparse rewrites; the step size self-tunes from the critic's verdicts."""
    def __init__(self, k=8, scale=0.1, seed=0, min_scale=1e-4, max_scale=1.0):
        self.k, self.scale, self.min_scale, self.max_scale = k, scale, min_scale, max_scale
        self.rng = random.Random(seed)

    def propose(self, base: Weights) -> SparseDelta:
        sites = [(n, len(t)) for n, t in sorted(base.tensors.items())]
        total = sum(c for _, c in sites)
        picks = set()
        while len(picks) < min(self.k, total):
            r = self.rng.randrange(total)
            for n, c in sites:
                if r < c:
                    picks.add((n, r))
                    break
                r -= c
        values = {}
        for n, i in picks:
            values.setdefault(n, {})[i] = base.tensors[n][i] + self.rng.gauss(0, self.scale)
        return SparseDelta.from_values(values)

    def feedback(self, accepted: bool) -> None:
        self.scale = min(self.max_scale, self.scale * 1.25) if accepted else max(self.min_scale, self.scale * 0.8)


@dataclass(frozen=True)
class StepResult:
    accepted: bool
    reason: str
    score: float
    digest: str


class Pipeline:
    def __init__(self, path, compiler, critic, anchor, codec=None, reject_log=None):
        self.path, self.compiler, self.critic, self.anchor = path, compiler, critic, anchor
        self.codec = codec or Base64Codec()
        self.reject_log = reject_log
        self.base = load_weights(path, self.codec) if os.path.exists(path) else None

    def genesis(self, weights: Weights) -> None:
        if self.base is not None:
            raise RuntimeError("weights file already exists")
        self._commit(weights, None)

    def _commit(self, candidate: Weights, delta) -> None:
        record = {"parent": candidate.parent, "child": candidate.digest(), "step": candidate.step,
                  "delta": delta.digest() if delta else None}
        pre = self.anchor.pre_write(record)                      # may raise AnchorError: nothing written
        previous = None
        if os.path.exists(self.path):
            with open(self.path, "rb") as f:
                previous = f.read()
        try:
            file_sha = save_weights(self.path, candidate, self.codec)
            self.anchor.post_write(record, pre, file_sha)
        except BaseException:
            if previous is None:
                if os.path.exists(self.path):
                    os.remove(self.path)
            else:
                _atomic_write(self.path, previous)               # roll back to last anchored state
            raise
        self.base = candidate

    def _reject(self, reason, delta):
        if self.reject_log:
            with open(self.reject_log, "ab") as f:
                f.write(canon({"reason": reason, "delta": delta.digest(), "step": self.base.step}) + b"\n")

    def step(self) -> StepResult:
        base = self.base
        delta = self.compiler.propose(base)
        candidate = delta.apply(base)
        v = self.critic.evaluate(base, candidate, delta)
        if not v.passed:
            self.compiler.feedback(False)
            self._reject("critic: " + v.reason, delta)
            return StepResult(False, "critic: " + v.reason, v.score, base.digest())
        try:
            self._commit(candidate, delta)
        except AnchorError as e:
            self.compiler.feedback(False)
            self._reject("anchor: %s" % e, delta)
            return StepResult(False, "anchor: %s" % e, v.score, base.digest())
        self.compiler.feedback(True)
        return StepResult(True, v.reason, v.score, candidate.digest())

    def run(self, n: int):
        return [self.step() for _ in range(n)]

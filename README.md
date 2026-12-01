# brick-os-rehearsal

Rehearsal package that pulls together:

| Path | What |
|------|------|
| `b64/` | Clean-room RFC 4648 Base64 for real-mode DOS (`B64.C`) + host tests |
| `wflow/` | Weights-flow pipeline (Base64 codec, sparse deltas, critic, anchor, self-optimizing compiler) |
| `exhume_skills/` | The 16 Exhume Claude skill prompts packaged as importable Python modules |
| `tests/` | Smoke test for wflow |

## FreeDOS / Open Watcom (B64)

```
# On a FreeDOS machine (or DOSBox) with Open Watcom on PATH:
cd b64
BUILD.BAT          # produces B64.EXE
```

Host-side regression (no DOS required):

```
cd b64
make -f MAKEFILE test    # builds b64host with gcc -std=c89 and runs TEST.PY
```

## wflow (Python)

```
cd <this-dir>
python3 -m unittest tests.test_wflow_smoke -v
```

## exhume_skills

```python
from exhume_skills import list_skills, get_skill
print(list_skills())
print(get_skill("match-file").summary(200))
```

## Notes

- FreeDOS is the recommended environment for the 16-bit B64 binary.
- The full BRICK-OS v0.2.0 tree and the larger Exhume/zstd source zips are **not** included here (they were delivered earlier as separate monster zips). Add them as submodules or sibling directories if you need them.
- GitHub write access from this environment is currently limited; push this tree yourself with `git init && git add . && git commit ...`.


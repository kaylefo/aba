#!/usr/bin/env python3
"""Analyze an HPB QA sweep: per-clip latency/fps stats + the resulting identity bank."""
import csv, glob, json, os, sys, base64, struct, math

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
MDIR = sys.argv[1] if len(sys.argv) > 1 else os.path.join(ROOT, "build", "metricsX")
BANK = os.path.join(os.environ["LOCALAPPDATA"], "HPB", "HPB", "users", "index.json")


def pct(xs, p):
    if not xs:
        return 0.0
    xs = sorted(xs)
    k = (len(xs) - 1) * p / 100.0
    f = math.floor(k); c = math.ceil(k)
    if f == c:
        return xs[int(k)]
    return xs[f] * (c - k) + xs[c] * (k - f)


def analyze_csv(path):
    e2e, inf, fps, capq, rq, faces = [], [], [], [], [], []
    backend = "?"
    with open(path, newline="") as f:
        r = csv.DictReader(f)
        for row in r:
            try:
                e2e.append(float(row["e2e_ms"]))
                inf.append(float(row["inference_ms"]))
                fps.append(float(row["capture_fps"]))
                capq.append(float(row["cap_q"]))
                rq.append(float(row["render_q"]))
                faces.append(float(row["faces"]))
                backend = row.get("backend", backend)
            except (KeyError, ValueError):
                continue
    n = len(e2e)
    if n == 0:
        return None
    return dict(
        n=n, backend=backend,
        e2e_p50=pct(e2e, 50), e2e_p95=pct(e2e, 95), e2e_p99=pct(e2e, 99), e2e_max=max(e2e),
        inf_p50=pct(inf, 50), inf_p95=pct(inf, 95),
        fps_med=pct(fps, 50), fps_min=pct(fps, 5),
        capq_max=max(capq), rq_max=max(rq), faces_med=pct(faces, 50), faces_max=max(faces),
    )


print("=" * 92)
print("PER-CLIP TELEMETRY")
print("=" * 92)
print(f"{'clip':38} {'n':>5} {'e2e50':>6} {'e2e95':>6} {'e2e99':>6} {'e2emax':>7} "
      f"{'inf50':>6} {'fps':>5} {'fmax':>4} {'backend':>10}")
for path in sorted(glob.glob(os.path.join(MDIR, "*.csv"))):
    s = analyze_csv(path)
    name = os.path.basename(path)[:-4]
    if not s:
        print(f"{name:38} (no data)")
        continue
    print(f"{name:38} {s['n']:5d} {s['e2e_p50']:6.1f} {s['e2e_p95']:6.1f} {s['e2e_p99']:6.1f} "
          f"{s['e2e_max']:7.1f} {s['inf_p50']:6.1f} {s['fps_med']:5.1f} {int(s['faces_max']):4d} "
          f"{s['backend']:>10}")

print()
print("=" * 92)
print("IDENTITY BANK")
print("=" * 92)
if not os.path.exists(BANK):
    print("NO index.json — bank empty/not written:", BANK)
    sys.exit(0)
with open(BANK, encoding="utf-8") as f:
    data = json.load(f)
users = data.get("users", [])
print(f"nextId={data.get('nextId')}   users={len(users)}")


def emb_of(u):
    out = []
    for b in u.get("embeddings", []):
        raw = base64.b64decode(b)
        n = len(raw) // 4
        out.append(list(struct.unpack(f"{n}f", raw)))
    return out


def cos(a, b):
    d = sum(x * y for x, y in zip(a, b))
    na = math.sqrt(sum(x * x for x in a)); nb = math.sqrt(sum(y * y for y in b))
    return d / (na * nb + 1e-9)


embs = []
for u in users:
    e = emb_of(u)
    embs.append(e)
    print(f"  id={u.get('id'):<4} {u.get('name'):14} embeddings={len(e):2d} "
          f"sightings={len(u.get('sightings', [])):2d}")

# Cross-user centroid similarity — high values between DIFFERENT users => likely same person (dup).
def centroid(e):
    if not e:
        return None
    dim = len(e[0]); c = [0.0] * dim
    for v in e:
        for i in range(dim):
            c[i] += v[i]
    nrm = math.sqrt(sum(x * x for x in c)) + 1e-9
    return [x / nrm for x in c]


cents = [centroid(e) for e in embs]
print()
print("Cross-user centroid cosine (watch for >0.40 between different ids = possible duplicate):")
hi = []
for i in range(len(users)):
    for j in range(i + 1, len(users)):
        if cents[i] and cents[j]:
            s = cos(cents[i], cents[j])
            if s >= 0.30:
                hi.append((s, users[i].get("id"), users[j].get("id")))
for s, a, b in sorted(hi, reverse=True):
    flag = "  <-- LIKELY DUP" if s >= 0.40 else ""
    print(f"  id{a} ~ id{b}: {s:.3f}{flag}")
if not hi:
    print("  (none >= 0.30 — identities are well separated)")

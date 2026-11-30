"""Оценка L1 на официальных TREC DL 2021 (подбор k1, b и веса близости) и 2023 (контроль)."""
import hashlib
import math
from pathlib import Path
import subprocess
import tempfile
import urllib.request

ROOT = Path(__file__).resolve().parents[1]
DATA = ROOT / "data" / "hw02"
SOURCE = "https://raw.githubusercontent.com/castorini/anserini-tools/master"
CHECKSUMS = {
    "21": ("46d863434dda18300f5af33ee29c4b28", "6845b6c128aec71027e72078a960600e"),
    "23": ("7df9e17b47cc9aa5d1c9fd5b313e273c", "4b30e8850b6fba56289b6c177afe959b"),
}


def records(name, checksum):
    path = DATA / Path(name).name
    if path.exists():
        data = path.read_bytes()
    else:
        with urllib.request.urlopen(f"{SOURCE}/{name}", timeout=60) as response:
            data = response.read()
    if hashlib.md5(data).hexdigest() != checksum:
        raise ValueError(f"Контрольная сумма не совпала: {name}")
    if not path.exists():
        path.write_bytes(data)
    return data.decode().splitlines()


def metrics(hits, grades):
    def dcg(values):
        return sum((2 ** g - 1) / math.log2(i + 2) for i, g in enumerate(values))

    ideal = sorted(grades.values(), reverse=True)[:10]
    relevant = sum(g > 0 for g in grades.values())
    gain = dcg([grades.get(d, 0) for d in hits[:10]])
    return gain / dcg(ideal), sum(grades.get(d, 0) > 0 for d in hits[:100]) / relevant


def evaluate(year, models, weights):
    t_hash, q_hash = CHECKSUMS[year]
    topics = dict(line.split("\t", 1) for line in records(f"topics/topics.dl{year}.txt", t_hash))
    judgments = {}
    for line in records(f"qrels/qrels.dl{year}-doc-msmarco-v2.1.txt", q_hash):
        qid, _, doc, grade = line.split()
        judgments.setdefault(qid, {})[doc] = int(grade)
    judged = {q: grades for q, grades in judgments.items() if max(grades.values()) > 0}
    configs = {(k1, b, w): f"l1-{k1:g}-{b:g}-{w:g}" for k1, b in models for w in weights}
    ranked = {tag: {q: [] for q in judged} for tag in configs.values()}
    with tempfile.TemporaryDirectory() as tmp:
        path = Path(tmp) / "queries.tsv"
        path.write_text("".join(f"{q}\t{topics[q]}\n" for q in judged))
        cmd = [ROOT / "build/hw02", "run", ROOT / "build/l1", path, "100"]
        for k1, b in models:
            cmd.extend(["--bm25", str(k1), str(b)])
        cmd.extend(map(str, weights))
        run = subprocess.check_output(cmd, text=True)
    run_lines = {tag: [] for tag in configs.values()}
    for line in run.splitlines():
        qid, _, doc, rank, _, tag = line.split()
        run_lines[tag].append(line)
        hits = ranked[tag][qid]
        if int(rank) != len(hits) + 1 or doc in hits:
            raise ValueError("Неверный порядок или повтор документа в выдаче")
        hits.append(doc)
    print(f"TREC DL 20{year}, запросов {len(judged)}")
    scores = {}
    for config, tag in configs.items():
        k1, b, w = config
        (ROOT / "build" / f"{tag}-dl{year}.run").write_text("".join(line + "\n" for line in run_lines[tag]))
        values = [metrics(ranked[tag][q], grades) for q, grades in judged.items()]
        ndcg, recall = (sum(col) / len(col) for col in zip(*values))
        print(f"k1={k1:g}  b={b:g}  weight={w:g}  nDCG@10={ndcg:.6f}  Recall@100={recall:.6f}", flush=True)
        scores[config] = ndcg
    return scores


if __name__ == "__main__":
    DATA.mkdir(parents=True, exist_ok=True)
    reference = (1.2, 0.75)
    grid = [(k1, b) for k1 in (0.6, 1.2, 1.8) for b in (0.25, 0.5, 0.75)]
    dev = evaluate("21", grid, [0])
    best = max(grid, key=lambda pair: dev[(*pair, 0)])
    weights = [0, 0.25, 0.5, 1, 2]
    dev = evaluate("21", [best], weights)
    weight = max(weights, key=lambda w: dev[(*best, w)])
    print(f"Выбрано на DL 2021: k1={best[0]:g}, b={best[1]:g}, weight={weight:g}", flush=True)
    evaluate("23", sorted({reference, best}), sorted({0, weight}))

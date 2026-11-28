#!/usr/bin/env python3
"""Train/export a compact Random Forest on NOSTRA synthetic cycle scenarios.

Uses NumPy for vectorized CART split scoring and Matplotlib for plots. The LDA
projection is only a supervised visualization; the deployed classifier is the
Random Forest. This generated dataset has no clinical meaning.
"""

from __future__ import annotations

import csv
import json
from dataclasses import dataclass
from pathlib import Path

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt
import numpy as np


ROOT = Path(__file__).resolve().parents[2]
DATA = ROOT / "data" / "cycles"
OUT = Path(__file__).resolve().parent / "artifacts"
HEADER = ROOT / "tools" / "arduino" / "nostra_rf_model.h"
SEED = 20261128
TREE_COUNT = 48
MAX_DEPTH = 7
MIN_SAMPLES_LEAF = 3
MAX_FEATURES = 4
CLASSES = ("Normal_Simulated", "Prediabetes_Simulated", "Diabetes_Simulated")
FOLDERS = ("normal_simulated", "prediabetes_simulated", "diabetes_simulated")
SENSORS = (
    "mq138_acetone_voc_mv",
    "tgs822_acetone_solvent_mv",
    "mq3_ethanol_mv",
    "tgs2602_voc_h2_mv",
    "tgs2620_alcohol_solvent_mv",
    "mq135_voc_mv",
)
FEATURE_NAMES = tuple(
    [f"{sensor.removesuffix('_mv')}_peak_delta_norm" for sensor in SENSORS]
    + [f"{sensor.removesuffix('_mv')}_breathe_mean_delta_norm" for sensor in SENSORS]
    + [f"{sensor.removesuffix('_mv')}_recovery_tail_delta_norm" for sensor in SENSORS]
    + ["rh_breathe_delta_percent", "temp_breathe_delta_c"]
)
COLORS = ("#2f80ed", "#e2a52b", "#d95757")


@dataclass
class Node:
    feature: int
    threshold: float
    left: int
    right: int
    label: int


def read_cycle(path: Path) -> tuple[np.ndarray, int]:
    with path.open(newline="", encoding="utf-8") as stream:
        rows = list(csv.DictReader(stream))
    if len(rows) != 30:
        raise ValueError(f"{path}: expected 30 readings, got {len(rows)}")
    baseline = [row for row in rows if row["phase"] == "BASELINE"]
    breathe = [row for row in rows if row["phase"] == "BREATHE"]
    recovery = [row for row in rows if row["phase"] == "RECOVERY"]
    if (len(baseline), len(breathe), len(recovery)) != (10, 8, 12):
        raise ValueError(f"{path}: invalid phase lengths")
    if any(row["synthetic"] != "true" or row["is_clinical_data"] != "false" for row in rows):
        raise ValueError(f"{path}: expected synthetic-only provenance")

    base = np.array([np.mean([float(row[sensor]) for row in baseline]) for sensor in SENSORS])
    if np.any(base <= 1e-6):
        raise ValueError(f"{path}: non-positive baseline")
    breath = np.array([[float(row[sensor]) for sensor in SENSORS] for row in breathe])
    recovery_tail = np.array([[float(row[sensor]) for sensor in SENSORS] for row in recovery[-3:]])
    peak_delta = np.maximum(np.max(breath - base, axis=0), 0.0) / base
    breathe_delta = np.mean(breath - base, axis=0) / base
    recovery_delta = np.mean(recovery_tail - base, axis=0) / base
    base_rh = np.mean([float(row["rh_percent"]) for row in baseline])
    breath_rh = np.mean([float(row["rh_percent"]) for row in breathe])
    base_temp = np.mean([float(row["temp_c"]) for row in baseline])
    breath_temp = np.mean([float(row["temp_c"]) for row in breathe])
    features = np.concatenate(
        (peak_delta, breathe_delta, recovery_delta, [breath_rh - base_rh, breath_temp - base_temp])
    )
    expected = CLASSES[FOLDERS.index(path.parent.name)]
    labels = {row["scenario_label"] for row in rows}
    if labels != {expected}:
        raise ValueError(f"{path}: unexpected label(s) {labels}")
    return features, CLASSES.index(expected)


def load_data() -> tuple[np.ndarray, np.ndarray, list[str]]:
    features, targets, ids = [], [], []
    for class_index, folder in enumerate(FOLDERS):
        paths = sorted((DATA / folder).glob("cycle_*.csv"))
        if len(paths) != 200:
            raise ValueError(f"{folder}: expected 200 cycles, got {len(paths)}")
        for path in paths:
            row, target = read_cycle(path)
            if target != class_index:
                raise ValueError(f"{path}: class index mismatch")
            features.append(row)
            targets.append(target)
            ids.append(f"{folder}/{path.name}")
    return np.asarray(features, dtype=np.float64), np.asarray(targets, dtype=np.int64), ids


def stratified_holdout(y: np.ndarray) -> tuple[np.ndarray, np.ndarray]:
    rng = np.random.default_rng(SEED)
    train, test = [], []
    for label in range(len(CLASSES)):
        indices = np.flatnonzero(y == label)
        rng.shuffle(indices)
        test_count = max(1, round(len(indices) * 0.20))
        test.extend(indices[:test_count])
        train.extend(indices[test_count:])
    return np.asarray(sorted(train)), np.asarray(sorted(test))


def majority_label(y: np.ndarray) -> int:
    return int(np.bincount(y, minlength=len(CLASSES)).argmax())


def best_split(
    x: np.ndarray, y: np.ndarray, indices: np.ndarray, candidates: np.ndarray
) -> tuple[int, float, float] | None:
    parent_counts = np.bincount(y[indices], minlength=len(CLASSES)).astype(np.float64)
    parent_gini = 1.0 - np.sum((parent_counts / len(indices)) ** 2)
    best: tuple[int, float, float] | None = None
    best_impurity = parent_gini

    for feature in candidates:
        values = x[indices, feature]
        order = np.argsort(values, kind="mergesort")
        sorted_values = values[order]
        sorted_labels = y[indices[order]]
        positions = np.flatnonzero(np.diff(sorted_values) > 1e-12) + 1
        positions = positions[(positions >= MIN_SAMPLES_LEAF) & (positions <= len(indices) - MIN_SAMPLES_LEAF)]
        if positions.size == 0:
            continue
        cumulative = np.stack(
            [np.cumsum(sorted_labels == label, dtype=np.int32) for label in range(len(CLASSES))], axis=1
        )
        left_counts = cumulative[positions - 1].astype(np.float64)
        right_counts = parent_counts - left_counts
        left_sizes = positions.astype(np.float64)
        right_sizes = len(indices) - left_sizes
        left_gini = 1.0 - np.sum((left_counts / left_sizes[:, None]) ** 2, axis=1)
        right_gini = 1.0 - np.sum((right_counts / right_sizes[:, None]) ** 2, axis=1)
        impurities = (left_sizes * left_gini + right_sizes * right_gini) / len(indices)
        local = int(np.argmin(impurities))
        if float(impurities[local]) + 1e-12 < best_impurity:
            pos = int(positions[local])
            threshold = float((sorted_values[pos - 1] + sorted_values[pos]) * 0.5)
            best_impurity = float(impurities[local])
            best = (int(feature), threshold, parent_gini - best_impurity)
    return best


def fit_tree(x: np.ndarray, y: np.ndarray, bootstrap: np.ndarray, rng: np.random.Generator) -> list[Node]:
    nodes: list[Node] = []
    max_features = min(MAX_FEATURES, x.shape[1])

    def grow(indices: np.ndarray, depth: int) -> int:
        node_index = len(nodes)
        label = majority_label(y[indices])
        nodes.append(Node(-1, 0.0, -1, -1, label))
        if depth >= MAX_DEPTH or len(indices) < 2 * MIN_SAMPLES_LEAF or np.unique(y[indices]).size == 1:
            return node_index
        candidates = rng.choice(x.shape[1], size=max_features, replace=False)
        split = best_split(x, y, indices, candidates)
        if split is None or split[2] <= 1e-12:
            return node_index
        feature, threshold, _gain = split
        left_mask = x[indices, feature] <= threshold
        left_indices, right_indices = indices[left_mask], indices[~left_mask]
        if len(left_indices) < MIN_SAMPLES_LEAF or len(right_indices) < MIN_SAMPLES_LEAF:
            return node_index
        left = grow(left_indices, depth + 1)
        right = grow(right_indices, depth + 1)
        nodes[node_index] = Node(feature, threshold, left, right, label)
        return node_index

    grow(bootstrap, 0)
    return nodes


def fit_forest(x: np.ndarray, y: np.ndarray, seed: int) -> list[list[Node]]:
    rng = np.random.default_rng(seed)
    forest = []
    for _ in range(TREE_COUNT):
        bootstrap = rng.integers(0, len(y), size=len(y))
        forest.append(fit_tree(x, y, bootstrap, rng))
    return forest


def predict_forest(forest: list[list[Node]], x: np.ndarray) -> tuple[np.ndarray, np.ndarray]:
    votes = np.zeros((len(x), len(CLASSES)), dtype=np.int32)
    for tree in forest:
        for row_index, row in enumerate(x):
            node_index = 0
            while tree[node_index].feature >= 0:
                node = tree[node_index]
                node_index = node.left if row[node.feature] <= node.threshold else node.right
            votes[row_index, tree[node_index].label] += 1
    return votes.argmax(axis=1), votes


def stratified_folds(y: np.ndarray, fold_count: int = 5) -> list[tuple[np.ndarray, np.ndarray]]:
    rng = np.random.default_rng(SEED + 1)
    assignments = [[] for _ in range(fold_count)]
    for label in range(len(CLASSES)):
        indices = np.flatnonzero(y == label)
        rng.shuffle(indices)
        for position, index in enumerate(indices):
            assignments[position % fold_count].append(int(index))
    all_indices = np.arange(len(y))
    folds = []
    for test in assignments:
        test_idx = np.asarray(sorted(test))
        mask = np.ones(len(y), dtype=bool)
        mask[test_idx] = False
        folds.append((all_indices[mask], test_idx))
    return folds


def make_lda_plot(x: np.ndarray, y: np.ndarray) -> np.ndarray:
    """Supervised LDA projection used for visualization only."""
    means = x.mean(axis=0)
    scales = np.where(x.std(axis=0) < 1e-9, 1.0, x.std(axis=0))
    z = (x - means) / scales
    centered = z - z.mean(axis=0)
    class_means = np.stack([z[y == k].mean(axis=0) for k in range(len(CLASSES))])
    within = np.zeros((z.shape[1], z.shape[1]), dtype=np.float64)
    between = np.zeros_like(within)
    overall = z.mean(axis=0)
    for label, center in enumerate(class_means):
        delta = z[y == label] - center
        within += delta.T @ delta
        diff = (center - overall).reshape(-1, 1)
        between += len(delta) * (diff @ diff.T)
    within /= len(z)
    within += np.eye(within.shape[0]) * 1e-5
    values, vectors = np.linalg.eigh(within)
    inverse_sqrt = vectors @ np.diag(1.0 / np.sqrt(np.maximum(values, 1e-8))) @ vectors.T
    symmetric = inverse_sqrt @ between @ inverse_sqrt
    lda_values, lda_vectors = np.linalg.eigh((symmetric + symmetric.T) * 0.5)
    order = np.argsort(lda_values)[::-1][:2]
    return centered @ (inverse_sqrt @ lda_vectors[:, order])


def plot_projection(points: np.ndarray, y: np.ndarray, title: str, path: Path, variance: tuple[float, float] | None = None) -> None:
    fig, ax = plt.subplots(figsize=(8, 6), constrained_layout=True)
    for label, name in enumerate(CLASSES):
        mask = y == label
        ax.scatter(points[mask, 0], points[mask, 1], s=22, alpha=0.72, color=COLORS[label],
                   edgecolors="white", linewidths=0.25, label=name)
    if variance:
        title += f" (explained variance {variance[0]:.1%}, {variance[1]:.1%})"
    ax.set_title(title)
    ax.set_xlabel("Component 1")
    ax.set_ylabel("Component 2")
    ax.grid(alpha=0.22)
    ax.legend(frameon=True)
    fig.savefig(path, dpi=170)
    plt.close(fig)


def make_plots(x: np.ndarray, y: np.ndarray) -> None:
    z = (x - x.mean(axis=0)) / np.where(x.std(axis=0) < 1e-9, 1.0, x.std(axis=0))
    centered = z - z.mean(axis=0)
    covariance = centered.T @ centered / max(1, len(z) - 1)
    values, vectors = np.linalg.eigh(covariance)
    order = np.argsort(values)[::-1][:2]
    variance = tuple(float(values[i] / max(values.sum(), 1e-12)) for i in order)
    plot_projection(centered @ vectors[:, order], y, "NOSTRA synthetic cycles — PCA", OUT / "pca_projection.png", variance)
    plot_projection(make_lda_plot(x, y), y, "NOSTRA synthetic cycles — LDA projection", OUT / "lda_projection.png")


def write_header(forest: list[list[Node]]) -> int:
    def cpp_float(value: float) -> str:
        rendered = format(float(value), ".9g")
        if "." not in rendered and "e" not in rendered.lower():
            rendered += ".0"
        return rendered + "f"

    offsets = [0]
    flattened: list[Node] = []
    for tree in forest:
        offset = len(flattened)
        flattened.extend(
            Node(node.feature, node.threshold, node.left + offset if node.left >= 0 else -1,
                 node.right + offset if node.right >= 0 else -1, node.label)
            for node in tree
        )
        offsets.append(len(flattened))
    if len(flattened) >= 32767:
        raise ValueError(f"Embedded forest too large: {len(flattened)} nodes")

    lines = [
        "// Generated by tools/ml/train_virtual_random_forest.py. Do not edit by hand.",
        "// Trained only on synthetic NOSTRA cycles; not a clinical model.",
        "#pragma once",
        "#include <stdint.h>",
        "",
        f"static constexpr uint16_t NOSTRA_RF_TREE_COUNT = {len(forest)};",
        f"static constexpr uint16_t NOSTRA_RF_NODE_COUNT = {len(flattened)};",
        "static constexpr uint8_t NOSTRA_RF_CLASS_COUNT = 3;",
        "static constexpr uint8_t NOSTRA_RF_FEATURE_COUNT = 20;",
        "static const char* const NOSTRA_RF_LABELS[NOSTRA_RF_CLASS_COUNT] = {",
        '    "Normal_Simulated", "Prediabetes_Simulated", "Diabetes_Simulated"',
        "};",
        "struct NostraRfNode { int8_t feature; int8_t label; int16_t left; int16_t right; float threshold; };",
        f"static const uint16_t NOSTRA_RF_TREE_OFFSETS[{len(offsets)}] = {{",
        "    " + ", ".join(map(str, offsets)),
        "};",
        "static const NostraRfNode NOSTRA_RF_NODES[NOSTRA_RF_NODE_COUNT] = {",
    ]
    lines.extend(
        f"    {{{node.feature}, {node.label}, {node.left}, {node.right}, {cpp_float(node.threshold)}}},"
        for node in flattened
    )
    lines += [
        "};",
        "",
        "// vote_fraction is a forest vote share, not a calibrated probability.",
        "static inline uint8_t nostra_rf_predict(const float* features, float* vote_fraction = nullptr) {",
        "    uint16_t votes[NOSTRA_RF_CLASS_COUNT] = {0, 0, 0};",
        "    for (uint16_t tree = 0; tree < NOSTRA_RF_TREE_COUNT; ++tree) {",
        "        uint16_t node_index = NOSTRA_RF_TREE_OFFSETS[tree];",
        "        const uint16_t end = NOSTRA_RF_TREE_OFFSETS[tree + 1];",
        "        while (node_index < end && NOSTRA_RF_NODES[node_index].feature >= 0) {",
        "            const NostraRfNode& node = NOSTRA_RF_NODES[node_index];",
        "            node_index = features[static_cast<uint8_t>(node.feature)] <= node.threshold ?",
        "                         static_cast<uint16_t>(node.left) : static_cast<uint16_t>(node.right);",
        "        }",
        "        if (node_index < end) ++votes[static_cast<uint8_t>(NOSTRA_RF_NODES[node_index].label)];",
        "    }",
        "    uint8_t best = 0;",
        "    for (uint8_t c = 1; c < NOSTRA_RF_CLASS_COUNT; ++c) if (votes[c] > votes[best]) best = c;",
        "    if (vote_fraction) for (uint8_t c = 0; c < NOSTRA_RF_CLASS_COUNT; ++c)",
        "        vote_fraction[c] = static_cast<float>(votes[c]) / NOSTRA_RF_TREE_COUNT;",
        "    return best;",
        "}",
        "",
    ]
    HEADER.write_text("\n".join(lines), encoding="utf-8")
    return len(flattened)


def confusion_matrix(actual: np.ndarray, predicted: np.ndarray) -> list[list[int]]:
    matrix = np.zeros((len(CLASSES), len(CLASSES)), dtype=int)
    for truth, guess in zip(actual, predicted):
        matrix[int(truth), int(guess)] += 1
    return matrix.tolist()


def write_markdown_report(report: dict) -> None:
    classes = list(CLASSES)
    matrix = report["holdout_confusion_matrix_rows_actual_columns_predicted"]
    lines = [
        "# NOSTRA synthetic-cycle training report",
        "",
        "> **Scope:** This model was trained and evaluated only on generated sensor cycles. "
        "It does not estimate performance on people and is not a diabetes screening or diagnostic model.",
        "",
        "## Model and data",
        "",
        f"- **Classifier:** {report['model']}",
        f"- **Cycles:** {report['cycles']} total; {report['train_cycles']} train and {report['holdout_cycles']} holdout",
        f"- **Features:** {report['features_per_cycle']} extracted per 30-second cycle",
        f"- **Embedded tree nodes:** {report['embedded_tree_nodes']}",
        f"- **Embedded model:** [`nostra_rf_model.h`](../../arduino/nostra_rf_model.h)",
        f"- **Seed:** `{report['random_seed']}`",
        "",
        "| Scenario label | Cycles |",
        "| --- | ---: |",
    ]
    lines.extend(f"| `{label}` | {report['class_counts'][label]} |" for label in classes)
    lines += [
        "",
        "## Evaluation",
        "",
        "The 80/20 holdout split is performed at cycle level, so rows from one cycle are not split across train and holdout.",
        "",
        f"- **Train accuracy:** {report['train_accuracy']:.1%}",
        f"- **Holdout accuracy:** {report['holdout_accuracy']:.1%} ({report['holdout_cycles']} cycles)",
        f"- **5-fold cycle-level mean:** {report['five_fold_mean_accuracy']:.1%} "
        f"(standard deviation {report['five_fold_std_accuracy']:.1%})",
        f"- **Mean forest vote share on holdout:** {report['holdout_vote_share_mean']:.1%}; this is not a calibrated probability.",
        "",
        "### Holdout confusion matrix",
        "",
        "Rows are actual synthetic scenario labels; columns are predicted labels.",
        "",
        "| Actual \\ Predicted | " + " | ".join(f"`{label}`" for label in classes) + " |",
        "| --- | " + " | ".join("---:" for _ in classes) + " |",
    ]
    for label, row in zip(classes, matrix):
        lines.append(f"| `{label}` | " + " | ".join(str(value) for value in row) + " |")
    lines += [
        "",
        "## Features",
        "",
        "Six peak deltas normalized by baseline, six mean breathe-phase deltas, six mean final-recovery deltas (last three seconds), then relative-humidity and temperature changes during breathe versus baseline.",
        "",
    ]
    lines.extend(f"- `{name}`" for name in report["features"])
    lines += [
        "",
        "## Projection plots",
        "",
        "- [PCA projection](pca_projection.png) — unsupervised projection.",
        "- [LDA projection](lda_projection.png) — supervised projection for visualizing the supplied synthetic labels; LDA is not the deployed classifier.",
        "",
        "## Interpretation limits",
        "",
        "The three scenario ranges were generated with separated signal amplitudes. Perfect train, holdout, and cross-validation scores show that this generator is easy to separate; they do not show generalization to real breath, sensor hardware, patients, or clinical diabetes screening. Do not report these metrics as medical accuracy.",
        "",
    ]
    (OUT / "training_report.md").write_text("\n".join(lines), encoding="utf-8")


def main() -> None:
    OUT.mkdir(parents=True, exist_ok=True)
    x, y, ids = load_data()
    train_idx, test_idx = stratified_holdout(y)
    holdout_forest = fit_forest(x[train_idx], y[train_idx], SEED)
    train_pred, _ = predict_forest(holdout_forest, x[train_idx])
    test_pred, test_votes = predict_forest(holdout_forest, x[test_idx])
    train_accuracy = float(np.mean(train_pred == y[train_idx]))
    test_accuracy = float(np.mean(test_pred == y[test_idx]))

    cv_scores = []
    for fold_number, (fold_train, fold_test) in enumerate(stratified_folds(y), start=1):
        forest = fit_forest(x[fold_train], y[fold_train], SEED + 100 + fold_number)
        prediction, _ = predict_forest(forest, x[fold_test])
        cv_scores.append(float(np.mean(prediction == y[fold_test])))

    final_forest = fit_forest(x, y, SEED + 999)
    node_count = write_header(final_forest)
    make_plots(x, y)
    report = {
        "model": "Random Forest, Gini CART, bootstrap, 48 trees, max_depth=7, min_samples_leaf=3, max_features=4",
        "dataset_status": "synthetic_only_not_clinical",
        "cycles": int(len(y)),
        "features_per_cycle": len(FEATURE_NAMES),
        "train_cycles": int(len(train_idx)),
        "holdout_cycles": int(len(test_idx)),
        "random_seed": SEED,
        "class_counts": {CLASSES[k]: int(np.sum(y == k)) for k in range(len(CLASSES))},
        "features": list(FEATURE_NAMES),
        "train_accuracy": train_accuracy,
        "holdout_accuracy": test_accuracy,
        "holdout_vote_share_mean": float(np.mean(np.max(test_votes / TREE_COUNT, axis=1))),
        "five_fold_cycle_level_accuracy": cv_scores,
        "five_fold_mean_accuracy": float(np.mean(cv_scores)),
        "five_fold_std_accuracy": float(np.std(cv_scores)),
        "holdout_confusion_matrix_rows_actual_columns_predicted": confusion_matrix(y[test_idx], test_pred),
        "lda_projection_note": "LDA is used only for the supervised 2D projection plot, not for embedded inference.",
        "warning": (
            "Metrics measure separation of generated signal scenarios only. They do not estimate performance "
            "on people or diabetes screening. Perfect synthetic accuracy is not evidence of clinical validity."
        ),
        "embedded_tree_nodes": node_count,
        "embedded_model_header": str(HEADER.relative_to(ROOT)).replace("\\", "/"),
        "cycle_ids_in_order": ids,
    }
    (OUT / "training_report.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    write_markdown_report(report)
    print(f"Random Forest: {TREE_COUNT} trees, {node_count} embedded nodes, {len(FEATURE_NAMES)} features")
    print(f"Train accuracy: {train_accuracy:.3f}; held-out cycles: {test_accuracy:.3f}")
    print(f"Five-fold cycle-level accuracy: {np.mean(cv_scores):.3f} +/- {np.std(cv_scores):.3f}")
    print("Holdout confusion matrix (actual rows, predicted columns):")
    for row in confusion_matrix(y[test_idx], test_pred):
        print("  " + " ".join(f"{value:3d}" for value in row))
    print(f"Generated Arduino model: {HEADER}")
    print(f"Generated PCA/LDA plots and report: {OUT}")


if __name__ == "__main__":
    main()

# Synthetic-cycle model training

`train_virtual_random_forest.py` extracts one feature vector per complete
30-second CSV cycle, makes a stratified 80/20 cycle-level holdout split, trains
a compact Random Forest, and exports a header-only C++ classifier. It also
reports five-fold cycle-level accuracy and writes PCA and LDA projection plots.
PCA and LDA are used only for visualization; the deployed classifier is Random
Forest.

The classes are `Normal_Simulated`, `Prediabetes_Simulated`, and
`Diabetes_Simulated`. All underlying data is generated; the class names label
designed signal-amplitude scenarios only. Metrics measure whether the model
separates this generator's scenarios. They do not estimate performance on
people or diabetes screening. Do not change the data or split to force a target
accuracy such as 95%; report measured results and explain their scope.

## Reproduce training

Install the packages in `requirements.txt`, then run from the NOSTRA project
directory:

```powershell
python -m pip install -r tools/ml/requirements.txt
python tools/ml/train_virtual_random_forest.py
```

The script writes:

- `tools/arduino/nostra_rf_model.h` — compact tree nodes and
  `nostra_rf_predict()` inference function; included by the Arduino sketch.
- `tools/ml/artifacts/pca_projection.png` — unsupervised PCA projection.
- `tools/ml/artifacts/lda_projection.png` — supervised LDA projection for
  visualizing labelled groups, not the embedded classifier.
- `tools/ml/artifacts/training_report.json` — train/holdout metrics,
  five-fold results, confusion matrix, and provenance warning.
- `tools/ml/artifacts/training_report.md` — readable summary of the same report.
- `tools/ml/artifacts/training_report.pdf` — formatted report with confusion
  matrix and PCA/LDA figures.

## Feature contract

The model uses 20 features ordered as six peak deltas normalized by baseline,
six mean breathe-phase deltas, six mean final-recovery deltas (last three
seconds), then humidity and temperature changes during breathe relative to
baseline. The Arduino sketch must provide features in the same order and units.
Forest vote share is not a calibrated probability.

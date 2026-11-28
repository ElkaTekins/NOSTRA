# NOSTRA synthetic-cycle training report

> **Scope:** This model was trained and evaluated only on generated sensor cycles. It does not estimate performance on people and is not a diabetes screening or diagnostic model.

## Model and data

- **Classifier:** Random Forest, Gini CART, bootstrap, 48 trees, max_depth=7, min_samples_leaf=3, max_features=4
- **Cycles:** 600 total; 480 train and 120 holdout
- **Features:** 20 extracted per 30-second cycle
- **Embedded tree nodes:** 242
- **Embedded model:** [`nostra_rf_model.h`](../../arduino/nostra_rf_model.h)
- **Seed:** `20261128`

| Scenario label | Cycles |
| --- | ---: |
| `Normal_Simulated` | 200 |
| `Prediabetes_Simulated` | 200 |
| `Diabetes_Simulated` | 200 |

## Evaluation

The 80/20 holdout split is performed at cycle level, so rows from one cycle are not split across train and holdout.

- **Train accuracy:** 100.0%
- **Holdout accuracy:** 100.0% (120 cycles)
- **5-fold cycle-level mean:** 100.0% (standard deviation 0.0%)
- **Mean forest vote share on holdout:** 100.0%; this is not a calibrated probability.

### Holdout confusion matrix

Rows are actual synthetic scenario labels; columns are predicted labels.

| Actual \ Predicted | `Normal_Simulated` | `Prediabetes_Simulated` | `Diabetes_Simulated` |
| --- | ---: | ---: | ---: |
| `Normal_Simulated` | 40 | 0 | 0 |
| `Prediabetes_Simulated` | 0 | 40 | 0 |
| `Diabetes_Simulated` | 0 | 0 | 40 |

## Features

Six peak deltas normalized by baseline, six mean breathe-phase deltas, six mean final-recovery deltas (last three seconds), then relative-humidity and temperature changes during breathe versus baseline.

- `mq138_acetone_voc_peak_delta_norm`
- `tgs822_acetone_solvent_peak_delta_norm`
- `mq3_ethanol_peak_delta_norm`
- `tgs2602_voc_h2_peak_delta_norm`
- `tgs2620_alcohol_solvent_peak_delta_norm`
- `mq135_voc_peak_delta_norm`
- `mq138_acetone_voc_breathe_mean_delta_norm`
- `tgs822_acetone_solvent_breathe_mean_delta_norm`
- `mq3_ethanol_breathe_mean_delta_norm`
- `tgs2602_voc_h2_breathe_mean_delta_norm`
- `tgs2620_alcohol_solvent_breathe_mean_delta_norm`
- `mq135_voc_breathe_mean_delta_norm`
- `mq138_acetone_voc_recovery_tail_delta_norm`
- `tgs822_acetone_solvent_recovery_tail_delta_norm`
- `mq3_ethanol_recovery_tail_delta_norm`
- `tgs2602_voc_h2_recovery_tail_delta_norm`
- `tgs2620_alcohol_solvent_recovery_tail_delta_norm`
- `mq135_voc_recovery_tail_delta_norm`
- `rh_breathe_delta_percent`
- `temp_breathe_delta_c`

## Projection plots

- [PCA projection](pca_projection.png) — unsupervised projection.
- [LDA projection](lda_projection.png) — supervised projection for visualizing the supplied synthetic labels; LDA is not the deployed classifier.

## Interpretation limits

The three scenario ranges were generated with separated signal amplitudes. Perfect train, holdout, and cross-validation scores show that this generator is easy to separate; they do not show generalization to real breath, sensor hardware, patients, or clinical diabetes screening. Do not report these metrics as medical accuracy.

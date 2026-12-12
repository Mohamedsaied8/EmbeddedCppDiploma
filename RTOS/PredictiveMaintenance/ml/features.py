"""
features.py
-----------
Vibration feature extraction for the predictive-maintenance model.

!!! This file MUST stay bit-for-bit equivalent (in math) with the firmware
!!! implementation in Core/Src/vibration_features.cpp. If you change a
!!! feature here, change it there too and re-run train.py (it regenerates
!!! Core/Inc/vibration_model_data.h).

A feature vector is computed from one window of N accelerometer samples
(x, y, z in g, sampled at 50 Hz -> N = 50 => 1 second).

All features are *orientation invariant* (they do not depend on which
physical axis of the sensor points where), so a model trained on the
dataset's sensor mounting still makes sense on your own machine.

    f0  log(total dynamic RMS)            sqrt(var_x + var_y + var_z)
    f1  log(largest  per-axis std)        axis stds sorted high -> low
    f2  log(middle   per-axis std)
    f3  log(smallest per-axis std)
    f4  log(peak dynamic magnitude)       max_k |a_k - mean|
    f5  crest factor                      peak / total RMS
    f6  kurtosis of the dominant axis     E[d^4] / E[d^2]^2
    f7  zero-crossing rate, dominant axis sign changes / (N - 1)
"""

import numpy as np

SAMPLE_RATE_HZ = 50
WINDOW_SIZE = 50          # samples per window (1 s @ 50 Hz)
NUM_FEATURES = 8
LOG_EPS = 1e-4            # avoids log(0) for a perfectly still sensor
VAR_EPS = 1e-12

FEATURE_NAMES = [
    "log_rms_total", "log_std_hi", "log_std_mid", "log_std_lo",
    "log_peak", "crest", "kurtosis_dom", "zcr_dom",
]


def extract(window: np.ndarray) -> np.ndarray:
    """window: (N, 3) float array in g  ->  (NUM_FEATURES,) float32."""
    w = np.asarray(window, dtype=np.float32)
    n = w.shape[0]
    d = w - w.mean(axis=0)                       # remove gravity / DC offset
    var = (d * d).mean(axis=0)                   # per-axis variance
    std = np.sqrt(var)
    rms_total = np.sqrt(var.sum())

    order = np.argsort(-std, kind="stable")      # high -> low
    s_hi, s_mid, s_lo = std[order[0]], std[order[1]], std[order[2]]
    dom = order[0]

    mag = np.sqrt((d * d).sum(axis=1))
    peak = mag.max()
    crest = peak / (rms_total + LOG_EPS)

    dd = d[:, dom]
    v = var[dom]
    kurt = (dd ** 4).mean() / (v * v + VAR_EPS)

    sign = dd >= 0.0
    zcr = np.count_nonzero(sign[1:] != sign[:-1]) / (n - 1)

    return np.array([
        np.log(rms_total + LOG_EPS),
        np.log(s_hi + LOG_EPS),
        np.log(s_mid + LOG_EPS),
        np.log(s_lo + LOG_EPS),
        np.log(peak + LOG_EPS),
        crest,
        kurt,
        zcr,
    ], dtype=np.float32)


def windows(signal: np.ndarray, size: int = WINDOW_SIZE, stride: int = WINDOW_SIZE // 2):
    """Yield consecutive (size, 3) windows from an (M, 3) signal."""
    for start in range(0, signal.shape[0] - size + 1, stride):
        yield start, signal[start:start + size]

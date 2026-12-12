#!/usr/bin/env python3
"""
train.py
--------
Train a tiny MLP (PyTorch) that classifies machine vibration condition and
export it as a C++ header for the STM32F103 firmware.

Dataset (default): UCI #846 "Accelerometer"  (CC BY 4.0)
    https://archive.ics.uci.edu/dataset/846/accelerometer
    Scalabrini Sampaio et al., "Prediction of Motor Failure Time Using an
    Artificial Neural Network", Sensors 2019, 19(19):4342.
    A 12 cm cooler fan with weights on its blades, MMA8452Q accelerometer
    (+-8 g) sampled every 20 ms (50 Hz), 17 speeds (20..100 %), 3 weight
    configurations, 3000 samples per (configuration, speed).

    Label mapping (physical unbalance severity):
        wconfid 3 "green"  weights on opposite blades  -> 0 HEALTHY (balanced)
        wconfid 2 "blue"   weights at 90 degrees       -> 1 MODERATE unbalance
        wconfid 1 "red"    weights on adjacent blades  -> 2 SEVERE unbalance

Your own data (recommended once the rig is built):
    Set kStreamRawSamples = true in Core/Inc/app_config.h, log USART1 to a
    file per machine condition, and train with
        python train.py --device-csv healthy.csv:0 loose.csv:1 bad.csv:2

Outputs:
    ../Core/Inc/vibration_model_data.h   weights + normalisation (generated)
    ml/artifacts/model.pt                PyTorch state dict
    ml/artifacts/test_vectors.csv        windows + expected outputs, used to
                                         verify the C++ port on the host
"""

import argparse
import io
import pathlib
import urllib.request
import zipfile

import numpy as np
import torch
from torch import nn

import features as F

HERE = pathlib.Path(__file__).resolve().parent
PROJECT = HERE.parent
DATA_DIR = HERE / "data"
ART_DIR = HERE / "artifacts"
HEADER_OUT = PROJECT / "Core" / "Inc" / "vibration_model_data.h"

UCI_URL = "https://archive.ics.uci.edu/static/public/846/accelerometer.zip"
CLASS_NAMES = ["HEALTHY", "MODERATE", "SEVERE"]
UCI_LABEL = {3: 0, 2: 1, 1: 2}
HIDDEN = 16
TRAIN_FRACTION = 0.7       # time-ordered split inside every recording


# ---------------------------------------------------------------------------
#  Data loading
# ---------------------------------------------------------------------------
def load_uci():
    """Return list of recordings: (signal (M,3) float32, label, tag)."""
    import pandas as pd
    DATA_DIR.mkdir(exist_ok=True)
    csvs = list(DATA_DIR.glob("*.csv"))
    if not csvs:
        print(f"Downloading {UCI_URL}")
        with urllib.request.urlopen(UCI_URL, timeout=60) as r:
            zipfile.ZipFile(io.BytesIO(r.read())).extractall(DATA_DIR)
        csvs = list(DATA_DIR.glob("*.csv"))
    df = pd.read_csv(csvs[0])
    recs = []
    for (wc, pct), g in df.groupby(["wconfid", "pctid"], sort=True):
        recs.append((g[["x", "y", "z"]].to_numpy(np.float32), UCI_LABEL[int(wc)], f"w{wc}_p{pct}"))
    return recs


def load_device(specs):
    """specs: ['file.csv:label', ...] with raw firmware stream lines 'R,ax_mg,ay_mg,az_mg'."""
    recs = []
    for spec in specs:
        path, label = spec.rsplit(":", 1)
        rows = []
        for line in open(path, errors="ignore"):
            p = line.strip().split(",")
            if len(p) == 4 and p[0] == "R":
                try:
                    rows.append([int(p[1]) / 1000.0, int(p[2]) / 1000.0, int(p[3]) / 1000.0])
                except ValueError:
                    pass
        recs.append((np.asarray(rows, np.float32), int(label), pathlib.Path(path).stem))
        print(f"{path}: {len(rows)} samples -> class {CLASS_NAMES[int(label)]}")
    return recs


def build_windows(recs):
    """Time-ordered split per recording so overlapping windows never leak."""
    Xtr, ytr, Xte, yte, tte, wte = [], [], [], [], [], []
    for sig, label, tag in recs:
        cut = int(len(sig) * TRAIN_FRACTION)
        for start, w in F.windows(sig):
            f = F.extract(w)
            if start + F.WINDOW_SIZE <= cut:
                Xtr.append(f); ytr.append(label)
            elif start >= cut:
                Xte.append(f); yte.append(label); tte.append(tag); wte.append(w)
    return (np.array(Xtr), np.array(ytr), np.array(Xte), np.array(yte), tte, wte)


# ---------------------------------------------------------------------------
#  Model
# ---------------------------------------------------------------------------
class VibrationNet(nn.Module):
    """8 -> 16 -> 16 -> 3  (~500 parameters, ~2 KB of float weights)."""

    def __init__(self, n_in=F.NUM_FEATURES, hidden=HIDDEN, n_out=len(CLASS_NAMES)):
        super().__init__()
        self.net = nn.Sequential(
            nn.Linear(n_in, hidden), nn.ReLU(),
            nn.Linear(hidden, hidden), nn.ReLU(),
            nn.Linear(hidden, n_out),
        )

    def forward(self, x):
        return self.net(x)


def train(Xtr, ytr, Xte, yte, epochs, seed):
    torch.manual_seed(seed)
    np.random.seed(seed)
    mean = Xtr.mean(axis=0)
    std = Xtr.std(axis=0) + 1e-6
    xt = torch.tensor((Xtr - mean) / std, dtype=torch.float32)
    yt = torch.tensor(ytr, dtype=torch.long)
    xv = torch.tensor((Xte - mean) / std, dtype=torch.float32)

    model = VibrationNet()
    counts = np.bincount(ytr, minlength=len(CLASS_NAMES))
    weights = torch.tensor(counts.sum() / (len(counts) * np.maximum(counts, 1)), dtype=torch.float32)
    loss_fn = nn.CrossEntropyLoss(weight=weights)
    opt = torch.optim.Adam(model.parameters(), lr=3e-3, weight_decay=1e-4)
    sched = torch.optim.lr_scheduler.CosineAnnealingLR(opt, epochs)

    for ep in range(epochs):
        model.train()
        perm = torch.randperm(len(xt))
        for i in range(0, len(xt), 64):
            idx = perm[i:i + 64]
            opt.zero_grad()
            loss = loss_fn(model(xt[idx]), yt[idx])
            loss.backward()
            opt.step()
        sched.step()
        if (ep + 1) % 20 == 0 or ep == 0:
            model.eval()
            with torch.no_grad():
                acc = (model(xv).argmax(1).numpy() == yte).mean()
            print(f"epoch {ep + 1:3d}  loss {loss.item():.3f}  test acc {acc:.3f}")
    model.eval()
    return model, mean.astype(np.float32), std.astype(np.float32)


def report(model, mean, std, Xte, yte, tags):
    with torch.no_grad():
        pred = model(torch.tensor((Xte - mean) / std, dtype=torch.float32)).argmax(1).numpy()
    n = len(CLASS_NAMES)
    cm = np.zeros((n, n), int)
    for t, p in zip(yte, pred):
        cm[t, p] += 1
    print("\nConfusion matrix (rows = true, cols = predicted):")
    print("            " + " ".join(f"{c:>9s}" for c in CLASS_NAMES))
    for i, c in enumerate(CLASS_NAMES):
        print(f"{c:>10s}  " + " ".join(f"{v:9d}" for v in cm[i]))
    print(f"Overall test accuracy: {(pred == yte).mean():.3f}")

    # anomaly detection view: healthy vs. any unbalance
    an_true, an_pred = yte > 0, pred > 0
    print(f"Healthy-vs-fault accuracy: {(an_true == an_pred).mean():.3f}")

    speeds = sorted({t.split("_p")[1] for t in tags if "_p" in t}, key=int)
    if speeds:
        print("\nAccuracy per fan speed (low speeds barely vibrate, so they are hard):")
        for s in speeds:
            m = np.array([t.endswith("_p" + s) for t in tags])
            print(f"  {s:>3s}%  {(pred[m] == yte[m]).mean():.2f}")
    return pred


# ---------------------------------------------------------------------------
#  Export
# ---------------------------------------------------------------------------
def c_array(name, arr, per_line=8):
    flat = np.asarray(arr, np.float32).ravel()
    body = ",\n    ".join(
        ", ".join(f"{v: .8e}f" for v in flat[i:i + per_line]) for i in range(0, len(flat), per_line)
    )
    return f"constexpr float {name}[{len(flat)}] = {{\n    {body}\n}};\n"


def export_header(model, mean, std, test_acc, source):
    layers = [m for m in model.net if isinstance(m, nn.Linear)]
    out = []
    out.append("/*\n * vibration_model_data.h\n *\n"
               " *  AUTO-GENERATED by ml/train.py -- do not edit by hand.\n"
               f" *  Training data : {source}\n"
               f" *  Test accuracy : {test_acc:.3f}\n"
               " *  Architecture  : "
               + " -> ".join([str(layers[0].in_features)] + [str(l.out_features) for l in layers])
               + " (ReLU between layers)\n"
               " *  Weights are row-major [out][in], same as torch.nn.Linear.\n */\n\n")
    out.append("#ifndef INC_VIBRATION_MODEL_DATA_H_\n#define INC_VIBRATION_MODEL_DATA_H_\n\n")
    out.append("#include <cstdint>\n\nnamespace ml {\nnamespace model_data {\n\n")
    out.append(f"constexpr uint32_t kNumFeatures = {layers[0].in_features}U;\n")
    out.append(f"constexpr uint32_t kHidden1     = {layers[0].out_features}U;\n")
    out.append(f"constexpr uint32_t kHidden2     = {layers[1].out_features}U;\n")
    out.append(f"constexpr uint32_t kNumClasses  = {layers[2].out_features}U;\n")
    out.append(f"constexpr uint32_t kWindowSize  = {F.WINDOW_SIZE}U;   // samples per window\n")
    out.append(f"constexpr uint32_t kSampleRateHz = {F.SAMPLE_RATE_HZ}U;\n\n")
    out.append("// Feature normalisation: x_norm = (x - kFeatureMean) / kFeatureStd\n")
    out.append(c_array("kFeatureMean", mean))
    out.append(c_array("kFeatureStd", std))
    out.append("\n")
    for i, l in enumerate(layers, 1):
        out.append(c_array(f"kW{i}", l.weight.detach().numpy()))
        out.append(c_array(f"kB{i}", l.bias.detach().numpy()))
        out.append("\n")
    out.append("} // namespace model_data\n} // namespace ml\n\n#endif /* INC_VIBRATION_MODEL_DATA_H_ */\n")
    HEADER_OUT.write_text("".join(out))
    print(f"\nWrote {HEADER_OUT.relative_to(PROJECT)}")


def export_test_vectors(model, mean, std, Xte, wte, n=60):
    """Windows + python features + logits, for checking the C++ port."""
    ART_DIR.mkdir(exist_ok=True)
    rng = np.random.default_rng(0)
    idx = rng.choice(len(wte), size=min(n, len(wte)), replace=False)
    with torch.no_grad():
        logits = model(torch.tensor((Xte[idx] - mean) / std, dtype=torch.float32)).numpy()
    with open(ART_DIR / "test_vectors.csv", "w") as f:
        for k, i in enumerate(idx):
            w = wte[i].ravel()
            f.write(",".join(f"{v:.6f}" for v in np.concatenate([w, Xte[i], logits[k]])) + "\n")
    print(f"Wrote {len(idx)} test vectors to {(ART_DIR / 'test_vectors.csv').relative_to(PROJECT)}")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--device-csv", nargs="*", help="file.csv:label  (raw stream logged from the board)")
    ap.add_argument("--epochs", type=int, default=120)
    ap.add_argument("--seed", type=int, default=1)
    args = ap.parse_args()

    if args.device_csv:
        recs, source = load_device(args.device_csv), "device recordings"
    else:
        recs, source = load_uci(), "UCI #846 Accelerometer (cooler fan unbalance, CC BY 4.0)"

    Xtr, ytr, Xte, yte, tags, wte = build_windows(recs)
    print(f"train windows: {len(Xtr)}   test windows: {len(Xte)}   classes: {np.bincount(ytr)}")

    model, mean, std = train(Xtr, ytr, Xte, yte, args.epochs, args.seed)
    pred = report(model, mean, std, Xte, yte, tags)

    ART_DIR.mkdir(exist_ok=True)
    torch.save({"state_dict": model.state_dict(), "mean": mean, "std": std}, ART_DIR / "model.pt")
    export_header(model, mean, std, (pred == yte).mean(), source)
    export_test_vectors(model, mean, std, Xte, wte)


if __name__ == "__main__":
    main()

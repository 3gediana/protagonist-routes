import argparse
import json
import random
import time
from pathlib import Path

import torch


def build_features(seq, win, wr, bi, br, hidden_dim, internal_ticks, trace_length, micro_dt):
    batch, steps, _ = seq.shape
    device = seq.device
    sync_dim = hidden_dim // 2
    h = torch.zeros(batch, hidden_dim, device=device)
    trace = torch.zeros(batch, trace_length, hidden_dim, device=device)
    trace_pos = 0
    alpha = max(0.0, min(1.0, (micro_dt / max(internal_ticks, 1)) / 0.08))
    feats = []
    for t in range(steps):
        inp = seq[:, t, :] @ win + bi
        if internal_ticks == 0:
            h = torch.tanh(inp)
        for _ in range(internal_ticks):
            target = torch.tanh(inp + h @ wr + br)
            h = h + alpha * (target - h)
            trace[:, trace_pos, :] = h
            trace_pos = (trace_pos + 1) % trace_length
        sync = (trace[:, :, :sync_dim] * trace[:, :, sync_dim:2 * sync_dim]).mean(1)
        feats.append(torch.cat([h, sync], 1))
    return torch.stack(feats, 1)


def ridge_memory_scores(features, cue, delays, max_rows=160000):
    scores = {}
    device = features.device
    for delay in delays:
        if delay >= features.shape[1] - 20:
            continue
        x = features[:, delay:, :].reshape(-1, features.shape[-1])
        y = cue[:, :-delay, 0].reshape(-1) if delay else cue[:, :, 0].reshape(-1)
        rows = x.shape[0]
        if rows > max_rows:
            index = torch.linspace(0, rows - 1, max_rows, device=device).long()
            x = x[index]
            y = y[index]
        n = x.shape[0] // 2
        xtr = torch.cat([x[:n], torch.ones(n, 1, device=device)], 1)
        xte = torch.cat([x[n:], torch.ones(x.shape[0] - n, 1, device=device)], 1)
        ytr = y[:n]
        yte = y[n:]
        reg = 1e-3 * torch.eye(xtr.shape[1], device=device)
        w = torch.linalg.solve(xtr.T @ xtr + reg, xtr.T @ ytr)
        pred = xte @ w
        ssres = ((pred - yte) ** 2).sum()
        sstot = ((yte - yte.mean()) ** 2).sum()
        scores[str(delay)] = float(1 - ssres / sstot)
    return scores


def probe_config(config, seq, cue, weight_cache, delays):
    torch.cuda.reset_peak_memory_stats()
    hidden_dim = config["hidden_dim"]
    if hidden_dim not in weight_cache:
        input_dim = seq.shape[-1]
        weight_cache[hidden_dim] = (
            torch.randn(input_dim, hidden_dim, device=seq.device) / (input_dim ** 0.5),
            torch.randn(hidden_dim, hidden_dim, device=seq.device),
            torch.zeros(hidden_dim, device=seq.device),
            torch.zeros(hidden_dim, device=seq.device),
        )
    win, wr_random, bi, br = weight_cache[hidden_dim]
    wr = wr_random * (config["recurrent_scale"] / (hidden_dim ** 0.5))

    start = torch.cuda.Event(enable_timing=True)
    end = torch.cuda.Event(enable_timing=True)
    torch.cuda.synchronize()
    start.record()
    with torch.no_grad():
        features = build_features(
            seq,
            win,
            wr,
            bi,
            br,
            hidden_dim,
            config["internal_ticks"],
            config["trace_length"],
            config["micro_dt"],
        )
    end.record()
    torch.cuda.synchronize()
    forward_seconds = start.elapsed_time(end) / 1000.0
    with torch.no_grad():
        memory = ridge_memory_scores(features, cue, delays)
    agent_ticks_per_s = seq.shape[0] * seq.shape[1] / max(forward_seconds, 1e-9)
    return {
        **config,
        "memory_r2": memory,
        "forward_agent_ticks_per_s": agent_ticks_per_s,
        "forward_seconds": forward_seconds,
        "peak_memory_mib": torch.cuda.max_memory_allocated() / (1024 * 1024),
    }


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--output", default="logs/ctm_gpu_architecture_probe.jsonl")
    parser.add_argument("--trials", type=int, default=240)
    parser.add_argument("--batch", type=int, default=2048)
    parser.add_argument("--steps", type=int, default=256)
    parser.add_argument("--input-dim", type=int, default=128)
    parser.add_argument("--seed", type=int, default=7)
    args = parser.parse_args()

    torch.backends.cuda.matmul.allow_tf32 = True
    torch.manual_seed(args.seed)
    random.seed(args.seed)
    device = "cuda"
    seq = torch.randn(args.batch, args.steps, args.input_dim, device=device) * 0.15
    cue = (torch.rand(args.batch, args.steps, 1, device=device) > 0.5).float() * 2 - 1
    seq[:, :, 0] = cue[:, :, 0]

    hidden_dims = [64, 96, 128, 192, 256]
    tick_choices = [0, 1, 2, 3, 5, 8]
    trace_choices = [2, 4, 8, 16]
    rec_scales = [0.3, 0.7, 1.0, 1.4]
    micro_dts = [0.04, 0.08, 0.16]
    controls = [{
        "hidden_dim": hidden_dim,
        "internal_ticks": 0,
        "trace_length": 2,
        "recurrent_scale": 0.7,
        "micro_dt": 0.08,
    } for hidden_dim in hidden_dims]
    recurrent_configs = []
    for hidden_dim in hidden_dims:
        for ticks in tick_choices:
            if ticks == 0:
                continue
            for trace in trace_choices:
                for rec_scale in rec_scales:
                    for micro_dt in micro_dts:
                        recurrent_configs.append({
                            "hidden_dim": hidden_dim,
                            "internal_ticks": ticks,
                            "trace_length": trace,
                            "recurrent_scale": rec_scale,
                            "micro_dt": micro_dt,
                        })
    random.shuffle(recurrent_configs)
    selected_controls = controls[:args.trials]
    configs = selected_controls + recurrent_configs[:max(0, args.trials - len(selected_controls))]
    delays = [1, 2, 4, 8, 16, 32]
    weight_cache = {}
    output = Path(args.output)
    output.parent.mkdir(parents=True, exist_ok=True)
    with output.open("a") as f:
        for index, config in enumerate(configs):
            started = time.time()
            result = probe_config(config, seq, cue, weight_cache, delays)
            result["trial"] = index
            result["input_seed"] = args.seed
            result["batch_size"] = args.batch
            result["steps"] = args.steps
            result["input_dim"] = args.input_dim
            result["wall_seconds"] = time.time() - started
            f.write(json.dumps(result) + "\n")
            f.flush()
            print(json.dumps({"trial": index, **config, "mem8": result["memory_r2"].get("8"), "agent_ticks_per_s": round(agent_ticks_per_s := result["forward_agent_ticks_per_s"], 1)}), flush=True)


if __name__ == "__main__":
    main()

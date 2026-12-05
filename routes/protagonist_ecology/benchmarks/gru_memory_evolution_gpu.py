#!/usr/bin/env python3
"""GPU-resident neuroevolution probe for per-agent GRU memory.

This is an experimental architecture/optimization probe, not part of the
production PE training loop. It requires cupy-cuda12x and evaluates every
Genome on shared train/validation episode sets to avoid lucky-sequence
selection.
"""
import argparse, json, time
from pathlib import Path
import cupy as cp

def sigmoid(x):
    return 1.0 / (1.0 + cp.exp(-x))

def make_batch(episodes, seq_len, memory_len, cue_t, bit_width, rng):
    x = cp.zeros((episodes, seq_len, bit_width + 1), dtype=cp.float32)
    bits = rng.randint(0, 2, size=(episodes, memory_len, bit_width), dtype=cp.int32).astype(cp.float32)
    x[:, :memory_len, 0:bit_width] = bits
    x[:, cue_t, bit_width] = 1.0
    target = bits * 2.0 - 1.0
    return x, target.astype(cp.float32)

def forward_multi(params, x, hidden):
    # x: [episodes, population, time, input]. Weights are broadcast over the
    # episode axis, so every genome is tested on the full episode set without
    # copying its large weight tensors.
    episodes, population = x.shape[0], x.shape[1]
    h = cp.zeros((episodes, population, hidden), dtype=cp.float32)
    outputs = []
    wi = params['wi'][None, :, :, :]
    wh = params['wh'][None, :, :, :]
    b = params['b'][None, :]
    wo = params['wo'][None, :, :, :]
    bo = params['bo'][None, :]
    for t in range(x.shape[2]):
        inp = cp.matmul(x[:, :, t, None, :], wi).squeeze(2) + b
        rec = cp.matmul(h[:, :, None, :], wh).squeeze(2)
        z = sigmoid(inp[:, :, 0:hidden] + rec[:, :, 0:hidden])
        r = sigmoid(inp[:, :, hidden:2*hidden] + rec[:, :, hidden:2*hidden])
        cand = cp.tanh(inp[:, :, 2*hidden:] + r * rec[:, :, 2*hidden:])
        h = (1.0 - z) * cand + z * h
        outputs.append(cp.tanh(cp.matmul(h[:, :, None, :], wo).squeeze(2) + bo))
    return cp.stack(outputs, axis=2)

def evaluate(params, x_eps, target_eps, population, hidden, memory_len, cue_t):
    # Every genome is evaluated on the SAME full episode set. Episodes are an
    # extra leading batch dimension rather than a Python-loop replication of
    # weights, which keeps the T4 saturated without sacrificing validity.
    x = cp.broadcast_to(x_eps[:, None, :, :], (x_eps.shape[0], population) + x_eps.shape[1:])
    x = cp.ascontiguousarray(x)
    y = forward_multi(params, x, hidden)
    pred = y[:, :, cue_t + 1:cue_t + 1 + memory_len, :]
    target = target_eps[:, None, :, :]
    per_episode = ((pred - target) ** 2).mean(axis=(2, 3))
    mse = per_episode.mean(axis=0)
    return -mse, mse

def mutate_into(dst, src, parent_idx, sigma, rate, rng):
    for key in dst:
        noise = rng.normal(0.0, sigma, size=src[key].shape, dtype=cp.float32)
        if rate < 1.0:
            noise *= (rng.rand(*src[key].shape) < rate).astype(cp.float32)
        cp.copyto(dst[key], src[key][parent_idx] + noise)

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--population', type=int, default=2048)
    ap.add_argument('--hidden', type=int, default=96)
    ap.add_argument('--generations', type=int, default=300)
    ap.add_argument('--seq-len', type=int, default=80)
    ap.add_argument('--memory-len', type=int, default=10)
    ap.add_argument('--bit-width', type=int, default=2)
    ap.add_argument('--cue-t', type=int, default=50)
    ap.add_argument('--sigma', type=float, default=0.05)
    ap.add_argument('--mutation-rate', type=float, default=0.20)
    ap.add_argument('--train-episodes', type=int, default=4)
    ap.add_argument('--validation-episodes', type=int, default=8)
    ap.add_argument('--elite-frac', type=float, default=0.10)
    ap.add_argument('--seed', type=int, default=901)
    ap.add_argument('--out', type=Path, default=Path('/tmp/gru_memory_evolution_metrics.jsonl'))
    ap.add_argument('--weights-out', type=Path, default=Path('/tmp/gru_memory_evolution_best.npz'))
    args = ap.parse_args()

    if args.cue_t < args.memory_len:
        raise ValueError('cue overlaps the input memory stream')
    if args.cue_t + 1 + args.memory_len > args.seq_len:
        raise ValueError("cue response window exceeds seq_len")
    n, h = args.population, args.hidden
    inp_dim, act_dim = args.bit_width + 1, args.bit_width
    gate_dim = 3 * h
    rng = cp.random.RandomState(args.seed)
    val_rng = cp.random.RandomState(args.seed + 100000)
    val_x, val_target = make_batch(args.validation_episodes, args.seq_len, args.memory_len, args.cue_t, args.bit_width, val_rng)
    scale = 1.0 / cp.sqrt(cp.float32(inp_dim + h))
    params = {
        'wi': (rng.randn(n, inp_dim, gate_dim) * scale).astype(cp.float32),
        'wh': (rng.randn(n, h, gate_dim) * scale).astype(cp.float32),
        'b': cp.zeros((n, gate_dim), dtype=cp.float32),
        'wo': (rng.randn(n, h, act_dim) * (1.0 / cp.sqrt(cp.float32(h)))).astype(cp.float32),
        'bo': cp.zeros((n, act_dim), dtype=cp.float32),
    }
    offspring = {k: cp.empty_like(v) for k, v in params.items()}
    elite_count = max(2, int(n * args.elite_frac))
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.weights_out.parent.mkdir(parents=True, exist_ok=True)

    best_val_overall = -1e9
    start = time.time()
    with args.out.open('w') as log:
        for gen in range(args.generations):
            train_x, train_target = make_batch(args.train_episodes, args.seq_len, args.memory_len, args.cue_t, args.bit_width, rng)
            train_fit, train_mse = evaluate(params, train_x, train_target, n, h, args.memory_len, args.cue_t)
            val_fit, val_mse = evaluate(params, val_x, val_target, n, h, args.memory_len, args.cue_t)
            order = cp.argsort(train_fit)[::-1]
            elite = order[:elite_count]
            val_order = cp.argsort(val_fit)[::-1]
            best_idx = int(val_order[0].get())
            train_best_idx = int(order[0].get())
            row_base = {
                'gen': gen,
                'train_best_mse': float(train_mse[train_best_idx].get()),
                'train_mean_mse': float(train_mse.mean().get()),
                'val_best_mse': float(val_mse[best_idx].get()),
                'val_mean_mse': float(val_mse.mean().get()),
            }
            cp.cuda.Device().synchronize()
            current_val_fit = -row_base['val_best_mse']
            if current_val_fit > best_val_overall:
                best_val_overall = current_val_fit
                cpu_params = {k: cp.asnumpy(v[best_idx]) for k, v in params.items()}
                cp.savez(args.weights_out, **cpu_params)
            if gen % 5 == 0 or gen == args.generations - 1:
                row = {**row_base, 'elapsed_s': time.time() - start, 'population': n, 'hidden': h, 'bit_width': args.bit_width,
                       'mutation_rate': args.mutation_rate, 'sigma': args.sigma}
                log.write(json.dumps(row) + '\n'); log.flush()
                print(json.dumps(row), flush=True)
            if gen == args.generations - 1:
                break
            parent_idx = elite[rng.randint(0, elite_count, size=n)]
            parent_idx[:elite_count] = elite
            mutate_into(offspring, params, parent_idx, args.sigma, args.mutation_rate, rng)
            for key in offspring:
                offspring[key][:elite_count] = params[key][elite]
            params, offspring = offspring, params
    print('done', json.dumps({'best_validation_fitness': best_val_overall,
                              'best_validation_mse': -best_val_overall,
                              'out': str(args.out), 'weights': str(args.weights_out)}), flush=True)

if __name__ == '__main__':
    main()

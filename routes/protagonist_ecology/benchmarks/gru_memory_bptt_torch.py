#!/usr/bin/env python3
"""Supervised backpropagation probe for GRU temporal-memory capacity.

This controlled probe separates memory capacity from neuroevolutionary
optimization difficulty. It requires a CUDA-enabled torch install and is
not used by the production PE runtime.
"""
import argparse, json, time
from pathlib import Path
import torch

def make_batch(batch, seq_len, memory_len, cue_t, width, device, generator=None):
    bits = torch.randint(0, 2, (batch, memory_len, width), device=device, generator=generator, dtype=torch.float32)
    x = torch.zeros((batch, seq_len, width + 1), device=device)
    x[:, :memory_len, :width] = bits
    x[:, cue_t, width] = 1.0
    target = bits * 2.0 - 1.0
    return x, target

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--hidden', type=int, default=128)
    ap.add_argument('--batch', type=int, default=256)
    ap.add_argument('--steps', type=int, default=1500)
    ap.add_argument('--seq-len', type=int, default=80)
    ap.add_argument('--memory-len', type=int, default=10)
    ap.add_argument('--cue-t', type=int, default=40)
    ap.add_argument('--bit-width', type=int, default=1)
    ap.add_argument('--lr', type=float, default=3e-3)
    ap.add_argument('--seed', type=int, default=1001)
    ap.add_argument('--out', type=Path, required=True)
    ap.add_argument('--model-out', type=Path, required=True)
    args = ap.parse_args()
    if args.cue_t < args.memory_len:
        raise ValueError('cue overlaps the input memory stream')
    if args.cue_t + 1 + args.memory_len > args.seq_len:
        raise ValueError('cue response window exceeds seq_len')
    torch.manual_seed(args.seed)
    device = torch.device('cuda' if torch.cuda.is_available() else 'cpu')
    width = args.bit_width
    gru = torch.nn.GRU(width + 1, args.hidden, batch_first=True).to(device)
    head = torch.nn.Linear(args.hidden, width).to(device)
    opt = torch.optim.Adam(list(gru.parameters()) + list(head.parameters()), lr=args.lr)
    val_gen = torch.Generator(device=device); val_gen.manual_seed(args.seed + 999)
    val_x, val_target = make_batch(512, args.seq_len, args.memory_len, args.cue_t, width, device, val_gen)
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.model_out.parent.mkdir(parents=True, exist_ok=True)
    start = time.time()
    best_val = 1e9
    with args.out.open('w') as log:
        for step in range(args.steps):
            x, target = make_batch(args.batch, args.seq_len, args.memory_len, args.cue_t, width, device)
            y, _ = gru(x)
            pred = torch.tanh(head(y[:, args.cue_t + 1:args.cue_t + 1 + args.memory_len, :]))
            loss = torch.nn.functional.mse_loss(pred, target)
            opt.zero_grad(set_to_none=True)
            loss.backward()
            torch.nn.utils.clip_grad_norm_(list(gru.parameters()) + list(head.parameters()), 1.0)
            opt.step()
            if step % 20 == 0 or step == args.steps - 1:
                with torch.no_grad():
                    vy, _ = gru(val_x)
                    vpred = torch.tanh(head(vy[:, args.cue_t + 1:args.cue_t + 1 + args.memory_len, :]))
                    vmse = torch.nn.functional.mse_loss(vpred, val_target)
                    acc = ((vpred > 0).float() == ((val_target + 1) / 2)).float().mean()
                row = {'step': step, 'train_mse': float(loss.detach().cpu()), 'val_mse': float(vmse.cpu()),
                       'val_bit_acc': float(acc.cpu()), 'elapsed_s': time.time() - start,
                       'cue_t': args.cue_t, 'bit_width': width, 'hidden': args.hidden}
                if float(vmse.cpu()) < best_val:
                    best_val = float(vmse.cpu())
                    checkpoint_args = {key: str(value) if isinstance(value, Path) else value
                                       for key, value in vars(args).items()}
                    torch.save({'gru': gru.state_dict(), 'head': head.state_dict(), 'args': checkpoint_args}, args.model_out)
                log.write(json.dumps(row) + '\n'); log.flush()
                print(json.dumps(row), flush=True)
    print('done', json.dumps({'best_val_mse': best_val, 'out': str(args.out), 'model': str(args.model_out)}), flush=True)

if __name__ == '__main__':
    main()

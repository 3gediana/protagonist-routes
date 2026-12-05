#!/usr/bin/env python3
"""Per-agent recurrent-brain prototype benchmark for protagonist_ecology.

This file is deliberately opt-in: it does not change the production runtime.
It measures evolution-style inference where every agent owns a distinct weight
set, unlike standard RL batching where one weight set is shared by the batch.
"""

from __future__ import annotations

import argparse
import csv
import json
import math
import time
from dataclasses import dataclass
from pathlib import Path
from typing import Callable

import torch

try:
    import triton
    import triton.language as tl
except Exception:  # pragma: no cover - CPU-only installs
    triton = None
    tl = None


@dataclass(frozen=True)
class ModelSpec:
    kind: str
    input_dim: int
    hidden_dim: int
    action_dim: int = 13
    interface_dim: int = 0
    backbone_dim: int = 0
    ctm_m: int = 8
    ctm_p: int = 8
    ctm_k: int = 32


MODEL_SPECS: dict[str, ModelSpec] = {
    # Production-shaped dense reference: input 128 sensory + 192 DNC reads,
    # hidden 512, and the 359-wide DNC interface head. It excludes CPU-side
    # DNC/memory-bank work, so it is a lower bound on the current design.
    "current_dense": ModelSpec("dense", input_dim=320, hidden_dim=512, interface_dim=359),
    "mlp_h128": ModelSpec("dense", input_dim=128, hidden_dim=128),
    "ctrnn_h128": ModelSpec("ctrnn", input_dim=128, hidden_dim=128),
    "cfc_lite_h64": ModelSpec("cfc", input_dim=128, hidden_dim=64),
    "cfc_lite_h128": ModelSpec("cfc", input_dim=128, hidden_dim=128),
    "cfc_lite_h256": ModelSpec("cfc", input_dim=128, hidden_dim=256),
    "cfc_backbone_h128": ModelSpec("cfc_backbone", input_dim=128, hidden_dim=128, backbone_dim=64),
    # Faithful CTM-RL shape used as a cost proxy: D=256, M=8, P=8, K=32.
    "ctm_proxy_d256": ModelSpec("ctm", input_dim=128, hidden_dim=256, ctm_m=8, ctm_p=8, ctm_k=32),
}

CORE_VARIANTS = [
    "current_dense",
    "mlp_h128",
    "ctrnn_h128",
    "cfc_lite_h128",
    "cfc_lite_h256",
    "ctm_proxy_d256",
]


def bmv(x: torch.Tensor, w: torch.Tensor, bias: torch.Tensor | None = None) -> torch.Tensor:
    # x [N,K], w [N,K,O] -> [N,O]. This is the simplest batched-GEMV form of
    # per-agent weights and maps directly to the layout used by BatchedDenseGpu.
    y = torch.bmm(x.unsqueeze(1), w).squeeze(1)
    if bias is not None:
        y = y + bias
    return y


def ring_push(trace: torch.Tensor, value: torch.Tensor) -> torch.Tensor:
    return torch.cat((trace[:, :, 1:], value.unsqueeze(2)), dim=2)


class PrototypeBrainBatch:
    def __init__(self, spec: ModelSpec, population: int, device: torch.device, seed: int, impl: str = "eager"):
        self.spec = spec
        self.population = population
        self.device = device
        self.impl = impl
        torch.manual_seed(seed)
        n, i, h, a = population, spec.input_dim, spec.hidden_dim, spec.action_dim
        self.weights: dict[str, torch.Tensor] = {}
        self.state: dict[str, torch.Tensor] = {}

        def rand(shape: tuple[int, ...], fan_in: int) -> torch.Tensor:
            return torch.randn(shape, device=device) / math.sqrt(max(1, fan_in))

        if spec.kind == "dense":
            self.weights["w_xh"] = rand((n, i, h), i)
            self.weights["b_h"] = torch.zeros((n, h), device=device)
            if spec.interface_dim:
                self.weights["w_hi"] = rand((n, h, spec.interface_dim), h)
                self.weights["b_i"] = torch.zeros((n, spec.interface_dim), device=device)
        elif spec.kind == "ctrnn":
            k = i + h
            self.weights["w_c"] = rand((n, k, h), k)
            self.weights["b_c"] = torch.zeros((n, h), device=device)
            self.weights["tau"] = torch.zeros((n, h), device=device)
        elif spec.kind == "cfc":
            k = i + h
            # Eager bmm wants [N,K,4H], while the Triton kernel reads the
            # gate-major layout [N,4,K,H]. Allocate only the layout being
            # benchmarked; converting through a temporary copy can double the
            # peak memory footprint for large populations.
            if impl == "triton":
                self.weights["w4_master"] = rand((n, 4, k, h), k)
                self.weights["b4_master"] = torch.zeros((n, 4, h), device=device)
            else:
                self.weights["w4"] = rand((n, k, 4 * h), k)
                self.weights["b4"] = torch.zeros((n, 4 * h), device=device)
        elif spec.kind == "cfc_backbone":
            k = i + h
            b = spec.backbone_dim
            self.weights["w_backbone"] = rand((n, k, b), k)
            self.weights["b_backbone"] = torch.zeros((n, b), device=device)
            self.weights["w4"] = rand((n, b, 4 * h), b)
            self.weights["b4"] = torch.zeros((n, 4 * h), device=device)
        elif spec.kind == "ctm":
            d, m, p, k_sync = h, spec.ctm_m, spec.ctm_p, spec.ctm_k
            self.weights["w_enc"] = rand((n, i, d), i)
            self.weights["b_enc"] = torch.zeros((n, d), device=device)
            self.weights["w_syn"] = rand((n, 2 * d, d), 2 * d)
            self.weights["b_syn"] = torch.zeros((n, d), device=device)
            self.weights["nlm_w1"] = rand((n, d, p, m), m)
            self.weights["nlm_b1"] = torch.zeros((n, d, p), device=device)
            self.weights["nlm_w2"] = rand((n, d, p), p)
            self.weights["nlm_b2"] = torch.zeros((n, d), device=device)
            left = torch.randint(0, d, (k_sync,), device=device)
            right = torch.randint(0, d, (k_sync,), device=device)
            self.weights["sync_left"] = left
            self.weights["sync_right"] = right
            self.weights["w_act"] = rand((n, d + k_sync, a), d + k_sync)
            self.weights["b_act"] = torch.zeros((n, a), device=device)
        else:
            raise ValueError(f"unknown kind {spec.kind}")

        if spec.kind != "ctm":
            self.weights["w_act"] = rand((n, h, a), h)
            self.weights["b_act"] = torch.zeros((n, a), device=device)
        self.reset()

    def reset(self) -> None:
        n, h, a = self.population, self.spec.hidden_dim, self.spec.action_dim
        z = lambda shape: torch.zeros(shape, device=self.device)
        self.state = {"h": z((n, h)), "y": z((n, a))}
        if self.spec.kind == "cfc" and self.impl == "triton":
            self.state["h_out"] = z((n, h))
        if self.spec.kind == "cfc_backbone" and self.impl == "triton":
            self.state["h_out"] = z((n, h))
            self.state["xb"] = z((n, self.spec.backbone_dim))
        if self.spec.kind == "ctm":
            self.state["a_trace"] = z((n, h, self.spec.ctm_m))
            self.state["z_trace"] = z((n, h, self.spec.ctm_m))

    def parameter_count_per_agent(self) -> int:
        total = 0
        for name, tensor in self.weights.items():
            if name in {"sync_left", "sync_right"} or not tensor.is_floating_point():
                continue
            total += tensor.numel() // self.population
        return total

    def weight_bytes_per_agent(self) -> int:
        total = 0
        for name, tensor in self.weights.items():
            if tensor.is_floating_point():
                total += (tensor.numel() // self.population) * tensor.element_size()
        return total

    def state_floats_per_agent(self) -> int:
        total = 0
        for tensor in self.state.values():
            total += tensor.numel() // self.population
        return total

    def flops_per_agent_tick(self) -> int:
        s = self.spec
        i, h, a = s.input_dim, s.hidden_dim, s.action_dim
        if s.kind == "dense":
            flops = 2 * i * h + 2 * h * a
            if s.interface_dim:
                flops += 2 * h * s.interface_dim
            return flops
        if s.kind == "ctrnn":
            return 2 * (i + h) * h + 2 * h * a
        if s.kind == "cfc":
            return 2 * (i + h) * 4 * h + 2 * h * a
        if s.kind == "cfc_backbone":
            return 2 * (i + h) * s.backbone_dim + 2 * s.backbone_dim * 4 * h + 2 * h * a
        if s.kind == "ctm":
            d, m, p, k = h, s.ctm_m, s.ctm_p, s.ctm_k
            return (2 * i * d + 2 * (2 * d) * d + 2 * d * p * m + 2 * d * p
                    + 2 * k * m + 2 * (d + k) * a)
        raise ValueError(s.kind)

    def step(self, x: torch.Tensor, dt: float) -> torch.Tensor:
        kind = self.spec.kind
        if kind == "dense":
            return self._step_dense(x)
        if kind == "ctrnn":
            return self._step_ctrnn(x, dt)
        if kind == "cfc":
            return self._step_cfc(x, dt)
        if kind == "cfc_backbone":
            return self._step_cfc_backbone(x, dt)
        if kind == "ctm":
            return self._step_ctm(x)
        raise ValueError(kind)

    def _finish_action(self, h: torch.Tensor, alpha: float = 0.45) -> torch.Tensor:
        target = torch.tanh(bmv(h, self.weights["w_act"], self.weights["b_act"]))
        self.state["y"] = self.state["y"] + alpha * (target - self.state["y"])
        self.state["h"] = h
        return self.state["y"]

    def _step_dense(self, x: torch.Tensor) -> torch.Tensor:
        h_target = torch.tanh(bmv(x, self.weights["w_xh"], self.weights["b_h"]))
        h = self.state["h"] + 0.4 * (h_target - self.state["h"])
        if "w_hi" in self.weights:
            _ = bmv(h, self.weights["w_hi"], self.weights["b_i"])
        return self._finish_action(h)

    def _step_ctrnn(self, x: torch.Tensor, dt: float) -> torch.Tensor:
        zin = torch.cat((x, self.state["h"]), dim=1)
        candidate = torch.tanh(bmv(zin, self.weights["w_c"], self.weights["b_c"]))
        tau = torch.nn.functional.softplus(self.weights["tau"]) + 0.02
        alpha = torch.clamp(dt / tau, max=1.0)
        h = self.state["h"] + alpha * (candidate - self.state["h"])
        return self._finish_action(h)

    def _step_cfc(self, x: torch.Tensor, dt: float) -> torch.Tensor:
        if self.impl == "triton":
            return self._step_cfc_triton(x, dt)
        zin = torch.cat((x, self.state["h"]), dim=1)
        h = self.spec.hidden_dim
        g4 = bmv(zin, self.weights["w4"], self.weights["b4"])
        ff1 = torch.tanh(g4[:, 0:h])
        ff2 = torch.tanh(g4[:, h:2 * h])
        ta = g4[:, 2 * h:3 * h]
        tb = g4[:, 3 * h:4 * h]
        ti = torch.sigmoid(ta * dt + tb)
        h_new = ff1 * (1.0 - ti) + ti * ff2
        return self._finish_action(h_new)

    def _step_cfc_backbone(self, x: torch.Tensor, dt: float) -> torch.Tensor:
        if self.impl == "triton":
            return self._step_cfc_backbone_triton(x, dt)
        zin = torch.cat((x, self.state["h"]), dim=1)
        xb = torch.nn.functional.silu(bmv(zin, self.weights["w_backbone"], self.weights["b_backbone"]))
        h = self.spec.hidden_dim
        g4 = bmv(xb, self.weights["w4"], self.weights["b4"])
        ff1 = torch.tanh(g4[:, 0:h])
        ff2 = torch.tanh(g4[:, h:2 * h])
        ta = g4[:, 2 * h:3 * h]
        tb = g4[:, 3 * h:4 * h]
        ti = torch.sigmoid(ta * dt + tb)
        h_new = ff1 * (1.0 - ti) + ti * ff2
        return self._finish_action(h_new)

    def _step_cfc_triton(self, x: torch.Tensor, dt: float) -> torch.Tensor:
        if triton is None or self.device.type != "cuda":
            raise RuntimeError("Triton CUDA implementation is unavailable")
        n, h = self.population, self.spec.hidden_dim
        k = self.spec.input_dim + h
        block_h = 64
        block_k = 64
        grid = (triton.cdiv(h, block_h), n)
        _cfc_fused_kernel[grid](
            x,
            self.state["h"],
            self.weights["w4_master"],
            self.weights["b4_master"],
            self.state["h_out"],
            self.spec.input_dim,
            h,
            k,
            dt,
            BLOCK_H=block_h,
            BLOCK_K=block_k,
            num_warps=4,
        )
        self.state["h"], self.state["h_out"] = self.state["h_out"], self.state["h"]
        target = torch.tanh(bmv(self.state["h"], self.weights["w_act"], self.weights["b_act"]))
        self.state["y"] = self.state["y"] + 0.45 * (target - self.state["y"])
        return self.state["y"]

    def _step_cfc_backbone_triton(self, x: torch.Tensor, dt: float) -> torch.Tensor:
        if triton is None or self.device.type != "cuda":
            raise RuntimeError("Triton CUDA implementation is unavailable")
        n, h, b = self.population, self.spec.hidden_dim, self.spec.backbone_dim
        k = self.spec.input_dim + h
        if b > 128 or k > 256:
            raise RuntimeError("Triton bottleneck-CfC prototype supports backbone<=128 and input+hidden<=256")
        block_b = triton.next_power_of_2(b)
        block_k = triton.next_power_of_2(k)
        _cfc_backbone_kernel[(triton.cdiv(b, block_b), n)](
            x, self.state["h"], self.weights["w_backbone"], self.weights["b_backbone"], self.state["xb"],
            self.spec.input_dim, h, k, b,
            BLOCK_B=block_b, BLOCK_K=block_k, num_warps=4,
        )
        block_h = 64
        _cfc_backbone_gates_kernel[(triton.cdiv(h, block_h), n)](
            self.state["xb"], self.weights["w4"], self.weights["b4"], self.state["h_out"],
            h, b, dt,
            BLOCK_H=block_h, BLOCK_B=block_b, num_warps=4,
        )
        self.state["h"], self.state["h_out"] = self.state["h_out"], self.state["h"]
        target = torch.tanh(bmv(self.state["h"], self.weights["w_act"], self.weights["b_act"]))
        self.state["y"] = self.state["y"] + 0.45 * (target - self.state["y"])
        return self.state["y"]

    def _step_ctm(self, x: torch.Tensor) -> torch.Tensor:
        s = self.spec
        d, m, p = s.hidden_dim, s.ctm_m, s.ctm_p
        o_t = torch.relu(bmv(x, self.weights["w_enc"], self.weights["b_enc"]))
        syn_in = torch.cat((self.state["h"], o_t), dim=1)
        a_t = torch.nn.functional.silu(bmv(syn_in, self.weights["w_syn"], self.weights["b_syn"]))
        a_trace = ring_push(self.state["a_trace"], a_t)

        # Per-neuron NLM, expanded to per-agent weights: for every agent n and
        # neuron d, apply that neuron's private [P,M] temporal filter bank.
        n = self.population
        a_flat = a_trace.reshape(n * d, 1, m)
        w1_flat = self.weights["nlm_w1"].reshape(n * d, p, m).transpose(1, 2)
        nlm_pre = torch.bmm(a_flat, w1_flat).reshape(n, d, p) + self.weights["nlm_b1"]
        nlm_act = torch.nn.functional.silu(nlm_pre)
        z_t = (nlm_act * self.weights["nlm_w2"]).sum(dim=2) + self.weights["nlm_b2"]
        z_trace = ring_push(self.state["z_trace"], z_t)

        zi = z_trace.index_select(1, self.weights["sync_left"])
        zj = z_trace.index_select(1, self.weights["sync_right"])
        sync = (zi * zj).sum(dim=2)
        representation = torch.cat((z_t, sync), dim=1)

        self.state["h"] = z_t
        self.state["a_trace"] = a_trace
        self.state["z_trace"] = z_trace
        target = torch.tanh(bmv(representation, self.weights["w_act"], self.weights["b_act"]))
        self.state["y"] = self.state["y"] + 0.45 * (target - self.state["y"])
        return self.state["y"]


if triton is not None:
    @triton.jit
    def _cfc_fused_kernel(
        x_ptr,
        h_ptr,
        w_ptr,
        b_ptr,
        h_out_ptr,
        I: tl.constexpr,
        H: tl.constexpr,
        K: tl.constexpr,
        dt,
        BLOCK_H: tl.constexpr,
        BLOCK_K: tl.constexpr,
    ):
        pid_h = tl.program_id(0)
        agent = tl.program_id(1).to(tl.int64)
        offs_h = pid_h * BLOCK_H + tl.arange(0, BLOCK_H)
        mask_h = offs_h < H
        acc1 = tl.zeros((BLOCK_H,), dtype=tl.float32)
        acc2 = tl.zeros((BLOCK_H,), dtype=tl.float32)
        accta = tl.zeros((BLOCK_H,), dtype=tl.float32)
        acctb = tl.zeros((BLOCK_H,), dtype=tl.float32)

        for k0 in range(0, K, BLOCK_K):
            offs_k = k0 + tl.arange(0, BLOCK_K)
            mask_k = offs_k < K
            x_mask = mask_k & (offs_k < I)
            h_mask = mask_k & (offs_k >= I)
            xv = tl.load(x_ptr + agent * I + offs_k, mask=x_mask, other=0.0)
            hv = tl.load(h_ptr + agent * H + (offs_k - I), mask=h_mask, other=0.0)
            inp = xv + hv
            mask2 = mask_k[:, None] & mask_h[None, :]
            base = agent * 4 * K * H + offs_k[:, None].to(tl.int64) * H + offs_h[None, :].to(tl.int64)
            w1 = tl.load(w_ptr + base, mask=mask2, other=0.0)
            w2 = tl.load(w_ptr + base + K * H, mask=mask2, other=0.0)
            wta = tl.load(w_ptr + base + 2 * K * H, mask=mask2, other=0.0)
            wtb = tl.load(w_ptr + base + 3 * K * H, mask=mask2, other=0.0)
            acc1 += tl.sum(inp[:, None] * w1, axis=0)
            acc2 += tl.sum(inp[:, None] * w2, axis=0)
            accta += tl.sum(inp[:, None] * wta, axis=0)
            acctb += tl.sum(inp[:, None] * wtb, axis=0)

        bias_base = agent * 4 * H + offs_h
        b1 = tl.load(b_ptr + bias_base, mask=mask_h, other=0.0)
        b2 = tl.load(b_ptr + bias_base + H, mask=mask_h, other=0.0)
        bta = tl.load(b_ptr + bias_base + 2 * H, mask=mask_h, other=0.0)
        btb = tl.load(b_ptr + bias_base + 3 * H, mask=mask_h, other=0.0)
        ff1 = 2.0 * tl.sigmoid(2.0 * (acc1 + b1)) - 1.0
        ff2 = 2.0 * tl.sigmoid(2.0 * (acc2 + b2)) - 1.0
        ti = tl.sigmoid((accta + bta) * dt + acctb + btb)
        h_new = ff1 * (1.0 - ti) + ti * ff2
        tl.store(h_out_ptr + agent * H + offs_h, h_new, mask=mask_h)


if triton is not None:
    @triton.jit
    def _cfc_backbone_kernel(
        x_ptr, h_ptr, w_ptr, b_ptr, xb_ptr,
        I: tl.constexpr, H: tl.constexpr, K: tl.constexpr, B: tl.constexpr,
        BLOCK_B: tl.constexpr, BLOCK_K: tl.constexpr,
    ):
        pid_b = tl.program_id(0)
        agent = tl.program_id(1).to(tl.int64)
        offs_b = pid_b * BLOCK_B + tl.arange(0, BLOCK_B)
        mask_b = offs_b < B
        offs_k = tl.arange(0, BLOCK_K)
        mask_k = offs_k < K
        xv = tl.load(x_ptr + agent * I + offs_k, mask=mask_k & (offs_k < I), other=0.0)
        hv = tl.load(h_ptr + agent * H + (offs_k - I), mask=mask_k & (offs_k >= I), other=0.0)
        inp = xv + hv
        base = agent * K * B + offs_k[:, None].to(tl.int64) * B + offs_b[None, :].to(tl.int64)
        w = tl.load(w_ptr + base, mask=mask_k[:, None] & mask_b[None, :], other=0.0)
        acc = tl.sum(inp[:, None] * w, axis=0)
        bias = tl.load(b_ptr + agent * B + offs_b, mask=mask_b, other=0.0)
        zpre = acc + bias
        z = zpre * tl.sigmoid(zpre)
        tl.store(xb_ptr + agent * B + offs_b, z, mask=mask_b)

    @triton.jit
    def _cfc_backbone_gates_kernel(
        xb_ptr, w_ptr, b_ptr, h_out_ptr,
        H: tl.constexpr, B: tl.constexpr, dt,
        BLOCK_H: tl.constexpr, BLOCK_B: tl.constexpr,
    ):
        pid_h = tl.program_id(0)
        agent = tl.program_id(1).to(tl.int64)
        offs_h = pid_h * BLOCK_H + tl.arange(0, BLOCK_H)
        mask_h = offs_h < H
        offs_b = tl.arange(0, BLOCK_B)
        mask_b = offs_b < B
        z = tl.load(xb_ptr + agent * B + offs_b, mask=mask_b, other=0.0)
        base = agent * B * 4 * H + offs_b[:, None].to(tl.int64) * (4 * H) + offs_h[None, :].to(tl.int64)
        mask2 = mask_b[:, None] & mask_h[None, :]
        w1 = tl.load(w_ptr + base, mask=mask2, other=0.0)
        w2 = tl.load(w_ptr + base + H, mask=mask2, other=0.0)
        wta = tl.load(w_ptr + base + 2 * H, mask=mask2, other=0.0)
        wtb = tl.load(w_ptr + base + 3 * H, mask=mask2, other=0.0)
        acc1 = tl.sum(z[:, None] * w1, axis=0)
        acc2 = tl.sum(z[:, None] * w2, axis=0)
        accta = tl.sum(z[:, None] * wta, axis=0)
        acctb = tl.sum(z[:, None] * wtb, axis=0)
        bias_base = agent * 4 * H + offs_h
        b1 = tl.load(b_ptr + bias_base, mask=mask_h, other=0.0)
        b2 = tl.load(b_ptr + bias_base + H, mask=mask_h, other=0.0)
        bta = tl.load(b_ptr + bias_base + 2 * H, mask=mask_h, other=0.0)
        btb = tl.load(b_ptr + bias_base + 3 * H, mask=mask_h, other=0.0)
        ff1 = 2.0 * tl.sigmoid(2.0 * (acc1 + b1)) - 1.0
        ff2 = 2.0 * tl.sigmoid(2.0 * (acc2 + b2)) - 1.0
        ti = tl.sigmoid((accta + bta) * dt + acctb + btb)
        h_new = ff1 * (1.0 - ti) + ti * ff2
        tl.store(h_out_ptr + agent * H + offs_h, h_new, mask=mask_h)


def synchronize(device: torch.device) -> None:
    if device.type == "cuda":
        torch.cuda.synchronize(device)


def benchmark_one(
    variant: str,
    population: int,
    device: torch.device,
    mode: str,
    impl: str,
    ticks: int,
    warmup: int,
    seed: int,
    dt: float,
    ring_size: int,
) -> dict:
    spec = MODEL_SPECS[variant]
    model = PrototypeBrainBatch(spec, population, device, seed=seed, impl=impl)
    host_inputs = torch.randn((ring_size, population, spec.input_dim), dtype=torch.float32)
    if mode == "device" and device.type == "cuda":
        inputs = host_inputs.to(device)
    else:
        inputs = host_inputs

    def one_step(t: int) -> torch.Tensor:
        x = inputs[t % ring_size]
        if mode == "interactive" and device.type == "cuda":
            x = x.to(device, non_blocking=True)
        return model.step(x, dt)

    with torch.inference_mode():
        for t in range(warmup):
            y = one_step(t)
            if mode == "interactive" and device.type == "cuda":
                _ = y.cpu()
        synchronize(device)

        start = time.perf_counter()
        if device.type == "cuda":
            start_event = torch.cuda.Event(enable_timing=True)
            end_event = torch.cuda.Event(enable_timing=True)
            start_event.record()
        for t in range(warmup, warmup + ticks):
            y = one_step(t)
            if mode == "interactive" and device.type == "cuda":
                _ = y.cpu()
        if device.type == "cuda":
            end_event.record()
            torch.cuda.synchronize(device)
            gpu_ms = start_event.elapsed_time(end_event)
        wall_s = time.perf_counter() - start

    seconds = gpu_ms / 1000.0 if device.type == "cuda" and mode == "device" else wall_s
    agent_ticks = population * ticks
    throughput = agent_ticks / max(seconds, 1e-12)
    weight_bytes = model.weight_bytes_per_agent()
    result = {
        "variant": variant,
        "kind": spec.kind,
        "impl": impl,
        "device": device.type,
        "mode": mode,
        "population": population,
        "input_dim": spec.input_dim,
        "hidden_dim": spec.hidden_dim,
        "action_dim": spec.action_dim,
        "ticks": ticks,
        "seconds": seconds,
        "wall_seconds": wall_s,
        "agent_ticks_per_s": throughput,
        "us_per_agent_tick": seconds * 1e6 / agent_ticks,
        "params_per_agent": model.parameter_count_per_agent(),
        "weight_mib_total": weight_bytes * population / (1024 * 1024),
        "weight_mib_per_agent": weight_bytes / (1024 * 1024),
        "state_floats_per_agent": model.state_floats_per_agent(),
        "flops_per_agent_tick": model.flops_per_agent_tick(),
        "weight_bytes_per_agent_tick": weight_bytes,
        "effective_weight_stream_gb_s": weight_bytes * throughput / 1e9,
        "cuda_memory_allocated_mib": torch.cuda.memory_allocated(device) / (1024 * 1024) if device.type == "cuda" else 0.0,
    }
    del model
    if device.type == "cuda":
        torch.cuda.empty_cache()
    return result


def verify_triton_parity(device: torch.device, seed: int, steps: int = 8) -> dict[str, float]:
    if device.type != "cuda" or triton is None:
        raise RuntimeError("Triton parity check requires CUDA and the triton package")
    spec = MODEL_SPECS["cfc_lite_h128"]
    population = 8
    eager = PrototypeBrainBatch(spec, population, device, seed, impl="eager")
    fused = PrototypeBrainBatch(spec, population, device, seed, impl="triton")
    n, k, four_h = eager.weights["w4"].shape
    h = four_h // 4
    fused.weights["w4_master"] = (
        eager.weights["w4"].reshape(n, k, 4, h).permute(0, 2, 1, 3).contiguous()
    )
    fused.weights["b4_master"] = eager.weights["b4"].reshape(n, 4, h).contiguous()
    fused.weights["w_act"] = eager.weights["w_act"].clone()
    fused.weights["b_act"] = eager.weights["b_act"].clone()

    torch.manual_seed(seed + 1)
    inputs = torch.randn((steps, population, spec.input_dim), device=device)
    max_h_diff = 0.0
    max_y_diff = 0.0
    with torch.inference_mode():
        for t in range(steps):
            y_eager = eager.step(inputs[t], dt=0.1)
            y_fused = fused.step(inputs[t], dt=0.1)
            max_h_diff = max(max_h_diff, (eager.state["h"] - fused.state["h"]).abs().max().item())
            max_y_diff = max(max_y_diff, (y_eager - y_fused).abs().max().item())
    return {"steps": float(steps), "max_hidden_abs_diff": max_h_diff, "max_action_abs_diff": max_y_diff}


def print_table(rows: list[dict]) -> None:
    if not rows:
        return
    headers = ["variant", "impl", "dev", "mode", "N", "ag*ticks/s", "us/ag/tick", "params", "MiB/ag", "GB/s"]
    print("\t".join(headers))
    for r in rows:
        print(
            f"{r['variant']}\t{r['impl']}\t{r['device']}\t{r['mode']}\t{r['population']}\t"
            f"{r['agent_ticks_per_s']:.0f}\t{r['us_per_agent_tick']:.3f}\t"
            f"{r['params_per_agent']}\t{r['weight_mib_per_agent']:.3f}\t{r['effective_weight_stream_gb_s']:.1f}"
        )


def verify_triton_backbone_parity(device: torch.device, seed: int, steps: int = 8) -> dict[str, float]:
    if device.type != "cuda" or triton is None:
        raise RuntimeError("Triton parity check requires CUDA and the triton package")
    spec = MODEL_SPECS["cfc_backbone_h128"]
    population = 8
    eager = PrototypeBrainBatch(spec, population, device, seed, impl="eager")
    fused = PrototypeBrainBatch(spec, population, device, seed, impl="triton")
    for name in ("w_backbone", "b_backbone", "w4", "b4", "w_act", "b_act"):
        fused.weights[name] = eager.weights[name].clone()
    torch.manual_seed(seed + 1)
    inputs = torch.randn((steps, population, spec.input_dim), device=device)
    max_h_diff = 0.0
    max_y_diff = 0.0
    with torch.inference_mode():
        for t in range(steps):
            y_eager = eager.step(inputs[t], dt=0.1)
            y_fused = fused.step(inputs[t], dt=0.1)
            max_h_diff = max(max_h_diff, (eager.state["h"] - fused.state["h"]).abs().max().item())
            max_y_diff = max(max_y_diff, (y_eager - y_fused).abs().max().item())
    return {"steps": float(steps), "max_hidden_abs_diff": max_h_diff, "max_action_abs_diff": max_y_diff}


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--device", choices=["auto", "cpu", "cuda"], default="auto")
    parser.add_argument("--mode", choices=["device", "interactive"], default="device")
    parser.add_argument("--variants", nargs="+", default=CORE_VARIANTS, choices=list(MODEL_SPECS) + ["core"])
    parser.add_argument("--populations", nargs="+", type=int, default=[32, 64, 128, 256, 512])
    parser.add_argument("--ticks", type=int, default=200)
    parser.add_argument("--warmup", type=int, default=20)
    parser.add_argument("--seed", type=int, default=1234)
    parser.add_argument("--dt", type=float, default=0.1)
    parser.add_argument("--ring-size", type=int, default=16)
    parser.add_argument("--impl", choices=["eager", "triton", "both"], default="eager")
    parser.add_argument("--json-out", type=Path, default=None)
    parser.add_argument("--csv-out", type=Path, default=None)
    parser.add_argument("--cpu-threads", type=int, default=0)
    parser.add_argument("--verify-triton", action="store_true", help="run the CfC eager-vs-Triton parity check and exit")
    return parser.parse_args()


def main() -> None:
    args = parse_args()
    if args.cpu_threads > 0:
        torch.set_num_threads(args.cpu_threads)
    if args.device == "auto":
        device = torch.device("cuda" if torch.cuda.is_available() else "cpu")
    else:
        device = torch.device(args.device)
    if device.type == "cuda" and not torch.cuda.is_available():
        raise RuntimeError("CUDA requested but torch.cuda.is_available() is false")
    if args.verify_triton:
        print(json.dumps({"cfc_lite": verify_triton_parity(device, args.seed), "cfc_backbone": verify_triton_backbone_parity(device, args.seed)}, indent=2))
        return

    variants: list[str] = []
    for item in args.variants:
        expanded = CORE_VARIANTS if item == "core" else [item]
        for variant in expanded:
            if variant not in variants:
                variants.append(variant)
    impls = ["eager", "triton"] if args.impl == "both" else [args.impl]
    rows: list[dict] = []
    for impl in impls:
        for variant in variants:
            if impl == "triton" and MODEL_SPECS[variant].kind not in {"cfc", "cfc_backbone"}:
                continue
            for population in args.populations:
                if impl == "triton" and (device.type != "cuda" or triton is None):
                    message = "Triton CUDA implementation is unavailable"
                    rows.append({"variant": variant, "impl": impl, "device": device.type, "mode": args.mode,
                                 "population": population, "error": message})
                    print(f"{variant}/{impl}/N={population}: {message}")
                    continue
                try:
                    row = benchmark_one(
                        variant=variant,
                        population=population,
                        device=device,
                        mode=args.mode,
                        impl=impl,
                        ticks=args.ticks,
                        warmup=args.warmup,
                        seed=args.seed,
                        dt=args.dt,
                        ring_size=args.ring_size,
                    )
                    rows.append(row)
                    print(
                        f"{variant}/{impl}/N={population}: {row['agent_ticks_per_s']:.0f} agent*ticks/s "
                        f"({row['us_per_agent_tick']:.3f} us/agent/tick)"
                    )
                except torch.OutOfMemoryError as exc:
                    rows.append({"variant": variant, "impl": impl, "device": device.type, "mode": args.mode,
                                 "population": population, "error": str(exc)})
                    print(f"{variant}/{impl}/N={population}: CUDA OOM")
                    if device.type == "cuda":
                        torch.cuda.empty_cache()

    successful_rows = [r for r in rows if "error" not in r]
    print_table(successful_rows)
    if args.json_out:
        args.json_out.parent.mkdir(parents=True, exist_ok=True)
        args.json_out.write_text(json.dumps(rows, indent=2), encoding="utf-8")
    if args.csv_out:
        args.csv_out.parent.mkdir(parents=True, exist_ok=True)
        fieldnames = sorted({key for row in rows for key in row.keys()})
        with args.csv_out.open("w", newline="", encoding="utf-8") as stream:
            writer = csv.DictWriter(stream, fieldnames=fieldnames, lineterminator="\n")
            writer.writeheader()
            writer.writerows(rows)
    if not successful_rows:
        raise SystemExit(1)


if __name__ == "__main__":
    main()

---
name: benchmark-checklist
description: "Vet a measured number (speedup, regression, throughput, latency, tokens/s, eval score) before you report or act on it: limiter, tuning, physical limits, errors, repeatability, relevance, and whether the work happened. Use for /benchmark-checklist."
disable-model-invocation: true
---

# Benchmark checklist

Use this when you produce a number: a before and after, a regression claim, a comparison of two tools or configs, a hillclimb harness. Answer each question with evidence from a run, not a guess about the code.

For a quick ballpark the owner asked for, one run is enough. Still check questions 4 and 7, and say that it is one run. A choice between options is never a ballpark.

## Before you run anything

- Write the claim you expect to make, in the words you would ship ("export is 30% faster at p50 on the 60k-row dataset"), the result that would change the decision, and the noise floor you expect. The questions test that sentence.
- Read the measurement script. Note what it times, counts, and ignores.
- Check the machine is quiet. Windows: `Get-Counter '\Processor(_Total)\% Processor Time' -SampleInterval 1 -MaxSamples 5`, `nvidia-smi`, `Get-Process | Sort-Object CPU -Descending | Select -First 10`. Linux: `uptime`, `nproc`, `top`. macOS: `uptime`, `sysctl -n hw.ncpu`, `top -l 1`. If it is busy and you cannot stop what runs, interleave the sides so both see the same noise, and say so.

## The questions

1. **Why not double?** Name the limiter: the resource or code path that bounds the result, from a profile or counters taken during a run (CPU per process, GPU utilization and memory bandwidth, disk throughput, PCIe, a profiler such as `py-spy` or `node --cpu-prof`). A guess from reading the code is not a limiter. Profile in a run you do not report. If a change did not move the number, the limiter explains why.
2. **Was it tuned?** Run every side the way it really runs: release builds, real flags and env, the same context size, cache warmth, versions and data. If one side runs on defaults, you compared configurations, not implementations. Tune it and measure again before you pick a winner.
3. **Did it break limits?** Do the arithmetic. Compare bytes per second with disk, memory and network bandwidth, and operations times cost with your cores. Removing a piece that takes 10% of the run makes it at most about 11% faster. A result past a limit measured something else: a cache, a no-op, or a bug.
4. **Did it error?** Count failures and non-success responses, and check that outputs are correct, not just present. Rejections are fast, timeouts and retries are slow.
5. **Does it reproduce?** Run each side at least 5 times, alternating A, B, A, B, so warmup, caches and drift favor neither. Report the median and range. Explain every outlier or say it is unexplained. A gap smaller than the run-to-run spread is no measurable difference.
6. **Does it matter?** Next to any micro result, measure the end-to-end path a user waits on, with realistic sizes and concurrency, and report the micro result as a share of the whole.
7. **Did it even happen?** Confirm the work ran inside the timed region: the request reached the server, the rows were written, the tokens were generated, the result was used. Lazy code and timeouts produce numbers for work that never happened.

## Report

- Lead with the verdict: faster, slower, no measurable difference, or inconclusive.
- Give the number with its unit, the run count, the range, and the limiter. Example: "p50 41 ms → 33 ms, median of 7 runs per side, range 32 to 35 ms after, bound by JSON parsing on one core."
- Call the verdict inconclusive when you cannot name the limiter, a side ran untuned, or you could not check questions 4 and 7. Name the gap.

Adapted from pstack (cursor/plugins), MIT, see `../LICENSE-pstack`.

# RTLab measurement report

- platform: `qnx`
- period: `1000000` ns
- modes measured: pulse

## Wake-up lateness

| strategy | p50 | p99 | p99.9 | max | ratio to best p99 |
|---|---|---|---|---|---|
| QNX timer pulse | 1.17 ms | 43.61 ms | 49.99 ms | 51.65 ms | 1.0x |

![lateness by strategy](jitter-bars.svg)

![cumulative lateness](jitter-cdf.svg)

# `fp-fma-drift-c17` — IEEE-754 Non-Associativity & FMA Contraction Drift (`ZND-07 v1.2`)

[![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)](LICENSE)
[![DOI](https://zenodo.org/badge/DOI/10.5281/zenodo.25341270.svg)](https://doi.org/10.5281/zenodo.25341270)
[![Standard: ISO C17](https://img.shields.io/badge/Standard-ISO%20C17-00599C.svg)]()
[![ORCID](https://img.shields.io/badge/ORCID-0009--0009--8291--4263-A6CE39.svg)](https://orcid.org/0009-0009-8291-4263)

Reproducible, zero-dependency ISO C17 forensic artifact accompanying **ZND-07 (`v1.2.0`, ACM/USENIX artifact evaluation guidelines)**:
> *IEEE-754 Non-Associativity and FMA Contraction Drift Across Compilers and Optimization Flags*  
> Author: **R. Morbeck** (Merun Labs, Brasília, DF, Brazil · ORCID [`0009-0009-8291-4263`](https://orcid.org/0009-0009-8291-4263))

## Companion Preprints (CC BY 4.0)
- **English:** [`paper/ZND-07_IEEE754_FMA_Contraction_Drift_EN.pdf`](paper/ZND-07_IEEE754_FMA_Contraction_Drift_EN.pdf)
- **Português (PT-BR):** [`paper/ZND-07_Deriva_IEEE754_FMA_Compiladores_PT-BR.pdf`](paper/ZND-07_Deriva_IEEE754_FMA_Compiladores_PT-BR.pdf)

## Dual-Silicon Summary (6 Compiler × Flag Configurations)
| Build Mode | Platform | `fma_probe_f64` | `vfmadd` | `FWD` ULP | `Kahan` ULP | `Q32.32 int64` ULP | `Q32.32` vs. `FWD` |
|---|---|---:|---:|---:|---:|---:|---:|
| MSVC `/fp:precise` | Win11 / Ryzen 9 3950X | `0.0` (100% loss) | `0` | `3,905,536` | `0` | **`0`** | **`1.879×`** (`rIQR 2.21%`) |
| MSVC `/arch:AVX2 /fp:precise` | Win11 / Ryzen 9 3950X | `0.0` (100% loss) | `0` | `3,905,536` | `0` | **`0`** | **`1.856×`** (`rIQR 1.09%`) |
| MSVC `/arch:AVX2 /fp:fast` | Win11 / Ryzen 9 3950X | **`-2^-54`** (exact) | **`1`** | `3,430,400` | **`3,905,536`** | **`0`** | `0.393×` (`rIQR 3.59%`) |
| GCC `-ffp-contract=off` | Ubuntu 26.04 / Core Ultra 9 275HX | `0.0` (100% loss) | `0` | `3,905,536` | `0` | **`0`** | **`1.601×`** (`rIQR 0.65%`) |
| GCC `-mfma -ffp-contract=fast` | Ubuntu 26.04 / Core Ultra 9 275HX | **`-2^-54`** (exact) | **`1`** | `3,905,536` | `0` | **`0`** | **`1.600×`** (`rIQR 0.74%`) |
| GCC `-mfma -ffast-math` | Ubuntu 26.04 / Core Ultra 9 275HX | **`-2^-54`** (exact) | **`1`** | `5,038,080` | **`3,905,536`** | **`0`** | `0.446×` (`rIQR 1.75%`) |

## Build & Reproduce
```bash
# Linux / GCC
make all && make run && make disasm
```
```bat
:: Windows / MSVC x64 Developer Prompt
build_msvc.bat
```

## License & Methodology Note
- Source code: **MIT License** ([`LICENSE`](LICENSE)). Preprints in `paper/`: **CC BY 4.0**.
- *Methodology Note:* Drafting, scripting, and technical verification of this repository were AI-accelerated under human architectural direction and validated directly on bare-metal Windows and Linux hardware.

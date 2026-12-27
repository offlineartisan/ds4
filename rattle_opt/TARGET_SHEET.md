# Target Sheet — `antirez/ds4`

## 1. Repository & Policy Audit
- **Upstream repo:** `antirez/ds4` (MIT License, root `LICENSE`; `ds4_image.c` and `ds4_image.h` inherit MIT, no copyleft headers; `licenses/Apache-2.0.txt` covers vendored components).
- **Copyleft status:** Permissive (`MIT`). `rattle-opt` MAY be pushed to fork after sanitization.
- **AI policy:** No AI ban in `CONTRIBUTING.md`, `README.md`, or `.github/` (absent).
- **CLA / DCO:** None detected in `CONTRIBUTING.md`.
- **PR base branch:** `main`.
- **Formatter / style:** C99 (`-std=c99`), 4-space indent, K&R braces, `snake_case`, `-Wall -Wextra` warning-clean.
- **Overlapping open PRs:** None touch `ds4_image.c` (`gh pr list --repo antirez/ds4 --search ds4_image --state all` returned 0 results).
- **Required checks (`CONTRIBUTING.md`):**
  - Build and run `tests/test_deepseek4_vision_image` and `tests/test_image_decode`.
  - Verify `make cpu` still builds cleanly.
  - Record commands, machine/backend, flags, and measurements.

## 2. Target Kernel & Shipped Callers
- **Target file:** `ds4_image.c` (`ds4_resize_bicubic_rows`, lines 399–452; `ds4_resize_rgb_bicubic`, lines 454–489).
- **Shipped callers:**
  1. `ds4_image_preprocess_glm53` (`ds4_image.c:544`)
  2. `ds4_image_preprocess_qwen4` (`ds4_image.c:660`)
  3. `ds4_image_preprocess_deepseek` (`ds4_image.c:891`, called by both `ds4_image_preprocess_deepseek4` and `ds4_image_preprocess_deepseek41`)
- **Execution backends:** Shared host-CPU preprocessing across **all** backends (CUDA, ROCm, Metal, and CPU — `ds4_image.o` is in both `CORE_OBJS` and `CPU_CORE_OBJS`).
- **Compiler & shipped flags (`Makefile`):**
  - Default Linux Makefile flags: `cc -O3 -ffast-math -g -march=native -Wall -Wextra -std=c99 -D_GNU_SOURCE -fno-finite-math-only`
  - Standard IEEE-754 check flags: `cc -O3 -g -march=native -Wall -Wextra -std=c99 -D_GNU_SOURCE` (and `-ffp-contract=off` for FFI parity).
- **Stack frame budget (`-fstack-usage` baseline):**
  - `ds4_resize_bicubic_rows`: `1608` bytes static
  - `ds4_resize_rgb_bicubic`: `656` bytes static
  - Target: keep stack usage well below baseline (`<= 1608` bytes per function; zero large VLAs or stack arrays).

## 3. Numerical Contract (`Regime C`)
- **Original operation:** 2D Catmull-Rom (`a = -0.5`) bicubic resize of `uint8_t` RGB image `(src_width x src_height x 3)` into `float` canvas `(dst_width x dst_height x 3)` with row stride `dst_stride`:
  - `scale_x = (double)src_width / dst_width`, `scale_y = (double)src_height / dst_height`
  - `filter = scale >= 1.0 ? 1.0 / scale : 1.0`, `support = scale >= 1.0 ? 2.0 * scale : 2.0`
  - `center = scale * (d + 0.5)`, `t0 = max(0, (int)(center - support + 0.5))`, `t1 = min(src_dim, (int)(center + support + 0.5))`
  - Exact 2D sum over `[y0, y1) x [x0, x1)` normalized by `weight_sum`, rounded via `round(...)`, clamped to `[0.0, 255.0]`, stored as `float`.
- **Contract regime:** `Regime C` (algebraic equivalence over `ℚ` between 2D convolution and separable 1D-H + 1D-V convolution with normalized weights, exact constant-image preservation, Catmull-Rom partition of unity & linear ramp reproduction, index/bounds safety, plus IEEE-754 binary64 forward-error bound via `Near`/`Estimate` and `0 ULP` scalar-vs-AVX2 `f64x4` vertical pass parity).
- **Rounding sensitivity:** Because the final output rounds a double-precision weighted average to integer `[0, 255]` via `round()`, the refactored separable `double` computation agrees with the 2D `double` computation to `~1e-13` before `round()` — meaning any difference is at most `1` integer unit (`<= 1/127.5` after normalization) strictly on rare exact half-integer `.5` tie boundaries, and we will measure the exact max pixel diff and tie-break rate against both unmodified upstream and an independent `long double` reference!

## 4. Verification Matrix
- Native x86-64 Linux (`AMD Ryzen 9 7900X3D`, GCC 16.2.1):
  - `tests/test_deepseek4_vision_image` + expanded regression/parity tests
  - `tests/test_image_decode`
  - `make cpu` build verification
  - ASan + UBSan (`-fsanitize=address,undefined`)
  - `-fstack-usage` audit
  - Direct FFI parity & benchmark harness (`libds4_rattle.so` vs upstream vs native backport)
  - Pinned single-core interleaved benchmark (shipped Makefile flags AND standard `-O3`) + multi-threaded end-to-end check
  - Planted-bug checks in both Rattle proofs and native C patch

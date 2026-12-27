# Flow Ledger — `antirez/ds4`

## 1. Repository, Policy & Baseline Audit
- **Upstream repo:** `antirez/ds4`, base branch `main`
- **Effective license:** MIT (root `LICENSE`; `ds4_image.c` and `ds4_image.h` inherit MIT)
- **AI policy:** None (`CONTRIBUTING.md`, `README.md` contain no AI restrictions)
- **CLA / DCO:** None required
- **Overlapping PRs:** None touching `ds4_image.c` (`gh pr list --repo antirez/ds4 --search ds4_image --state all` returned 0)
- **Baseline checks on `upstream/main`:**
  - `make -j2 tests/test_deepseek4_vision_image tests/test_image_decode && ./tests/test_deepseek4_vision_image && ./tests/test_image_decode`: PASS
  - `make -j2 cpu`: PASS (0 warnings in `ds4_image.c`)
  - Baseline `-fstack-usage` (`ds4_image.c`):
    - `ds4_resize_bicubic_rows`: `1608` bytes static
    - `ds4_resize_rgb_bicubic`: `656` bytes static

## 2. Frozen Oracle & Unmodified Baseline (`upstream/main`)
Measured with `rattle_opt/harness/oracle_baseline.c` (20 rounds after 2 warmup, pinned `taskset -c 4`, AMD Ryzen 9 7900X3D, GCC 16.2.1):
- Shipped Makefile flags (`-O3 -ffast-math -g -march=native -Wall -Wextra -std=c99 -D_GNU_SOURCE -fno-finite-math-only`):
  - `ds4_4k_3840x2160` (`3840x2160 -> 1036x583`, pad `1036x588`): `fnv64=ba34f1fbbd3fcf1c`
  - `ds41_1080p_1920x1080` (`1920x1080 -> 1708x961`, pad `1708x966`): `fnv64=ada925a5e36b1711`
  - `qwen4_2048x1536` (`2048x1536 -> 1152x864`): `fnv64=ad77f772a35a8adb`
  - `glm53_1920x1080` (`1920x1080 -> 1176x661`, pad `1176x672`): `fnv64=142e6ec92551e2e1`
  - `ds4_nonsq_1900x137` (`1900x137 -> 1106x140`): `fnv64=40c1768b17b42963`
  - `ds4_upscale_64x48` (`64x48 -> 448x336`): `fnv64=a7f9fb89e3192841`
  - `ds4_tiny_17x9` (`17x9 -> 529x280`, pad `532x280`): `fnv64=d5c16c2ebc02322d`
  - `ds4_edge_1x1` (`1x1 -> 392x392`): `fnv64=076a93c227d965a5`
  - `ds4_edge_1x19` (`1x19 -> 88x1680`, pad `98x1680`): `fnv64=6505beffc8d444c9`
  - `ds4_edge_19x1` (`19x1 -> 1092x140`): `fnv64=0c21b043b4779eb5`
- Standard `-O3 -march=native` (uncontended CPU 4):
  - `ds4_4k_3840x2160`: median `362.412 ms` (`fnv64=8c4820c6c26c9f9b`)
  - `ds41_1080p_1920x1080`: median `121.810 ms` (`fnv64=2a5a2f56e45abd05`)
  - `qwen4_2048x1536`: median `153.084 ms` (`fnv64=9dd7ba462ca9210c`)
  - `glm53_1920x1080`: median `105.103 ms` (`fnv64=991903e408d82871`)
  - `ds4_nonsq_1900x137`: median `13.810 ms` (`fnv64=c0bd1bbb44b979e1`)
  - `ds4_upscale_64x48`: median `9.087 ms` (`fnv64=12ae18eb89b7958f`)
  - `ds4_tiny_17x9`: median `7.968 ms` (`fnv64=b774c5140a27b662`)
  - `ds4_edge_1x1`: median `3.099 ms` (`fnv64=9785991fa6d784a5`)
  - `ds4_edge_1x19`: median `4.913 ms` (`fnv64=85755cd5e2bf8ad9`)
  - `ds4_edge_19x1`: median `3.466 ms` (`fnv64=d7700a46ff5a499d`)
- Note: `-ffast-math` vs `-O3` already produces different `fnv64` digests on unmodified upstream due to occasional `.5` rounding tie-breaks (`Regime C`).

## 3. Proved Rattle Kernels (`rattle_opt/`)
- **Crates:** `//base:ds4_base`, `//opt:ds4_opt`, `//:ds4_bridge`, `//:libds4_rattle.so`
- **All crates:** `#![targets("x86_64-linux")]`, `#![total]`, `proved = True`, **0 axioms**, **0 `unsafe`**
- **Reused `@rattle_dsp_proofs//dsp_core` primitives & lemmas:**
  - Kernels: `add64`, `sub64`, `mul64`, `div64`, `fir_mac_fma64`, `fir_mac_fma_f64x4`, `load_f64x4`, `store_f64x4`
  - Specs & lemmas: `clane_f64`, `lane_f64`, `zero64`, `dot_seq_q`, `fir_mac64`, `fir_mac_fma64`, `q_half`, `Canon`, `SimdLanes.splat_lane_eq`, `SimdLanes64.elem_lane_f64`, `GridIndex.idx2d_lt`, `IntSimdLanes.get_elem_to_get_or`, `R2cFftAlgebra.two_mul_q_half`, `ErrorExamples.fir_mac_fma64_near`, `Near.Near-of-canon`
- **Proved theorems (`opt/proofs/SeparableAlgebra.antt`, 0 axioms):**
  - `wsum2d_row_factor_q`, `wsum2d_eq_prod_q`: 2D weight-sum factorization `sum_{y,x} wx*wy = (sum_y wy)*(sum_x wx)` over `ℚ`
  - `conv2d_row_factor_q`, `conv2d_eq_sep_q`: exact 2D-to-separable 1D equivalence over `ℚ` for arbitrary tap counts `(ny, nx)`
  - `dot_seq_scale_r_q`, `sep_conv_scale_q`, `q_inv_mul`, `norm_sep_eq_norm_2d_q`: exact normalized separable equivalence over `ℚ`
  - `dot_seq_const_q`, `sep_flat_unnorm_q`, `sep_flat_norm_q`: exact constant-image preservation over `ℚ`
  - `catmull_rom_partition_of_unity_q`, `catmull_rom_linear_repro_q`: exact Catmull-Rom (`a = -0.5`) partition of unity and linear ramp reproduction over `ℚ`
  - `rgb_pixel_idx_lt`: RGB 2D buffer index bounds safety
  - `vert_axpy_step_canon_near`: Regime C IEEE-754 binary64 forward-error bound via `Near`
- **Verification commands:**
  - `bazel test --nocache_test_results @rattle_dsp_proofs//dsp_core:dsp_core_test //base/... //opt/...`: **3/3 PASSED**
  - `bazel build //:ds4_bridge //:libds4_rattle.so`: **PASS**
  - `dup_scan.py --min 2 --extra .../rattle_opt`: **0 duplicates** of `dsp_core`
  - Zero-axiom grep across `rattle_opt/` and `proofs/dsp_core/`: **0 axioms**
  - Disassembly (`objdump -d libds4_rattle.so`): 4x-unrolled AVX2 `vfmadd231pd %ymm` in `ds4_opt::vert_axpy_f64_opt`, `ud2_count=0`
- **Planted-bug check (Rattle):**
  - Swapped `va`/`vh` in `fir_mac_fma_f64x4(va, vh, vwy)` -> `bazel test --nocache_test_results //opt/...` FAILED (`exit 1`, `opt/proofs/Lib.antt:48` rejected by AnTT).
  - Restored clean code -> `bazel test --nocache_test_results //opt/...` PASSED.
- **Direct FFI parity & micro-benchmark (`rattle_opt/harness/test_rattle_ffi.c`):**
  - `ds4_rattle_cubic_f64`: 8001 points **0-ULP bit-exact**
  - `ds4_rattle_vert_axpy_base` vs `ds4_rattle_vert_axpy_opt`: 15 lengths (0..259) **0-ULP bit-exact**
  - `ds4_rattle_bicubic_2d_base` vs `ds4_rattle_bicubic_sep_opt` vs `long double` reference across 8 shapes (`1x1`, `1x17`, `17x1`, `17x9`, `64x48`, `320x240`, `257x131`, `640x480`): **0 differing pixels (`max=0.0`)**
  - Direct FFI micro-bench (`640x480 -> 160x120`): `base=7.797 ms`, `opt=1.610 ms` (**4.84x** even with precomputed tables in base)

# K1007-008 Phase 1 — mu mismatch classification

Flagged planets: 21 (all flagged with rel_diff > 0.1).

| planet | a [AU] ±σ | P [d] ±σ | M★ [M☉] ±σ | rel.diff | σ(a,P)→μ1 | σ(masses)→μ2 | 2σ(μ1,μ2) | M_enc(μ1) [M☉] | mixed | classification | notes |
|---|---|---|---|---|---|---|---|---|---|---|---|
| 11 UMi b | 1.53 ±0.07 | 516.22 ±3.2 | 2.78 ±0.69 | 0.358 | 0.138 | 0.247 | 0.566 | 1.793 | no | consistent_within_uncertainty | — |
| HD 145675 c | 20 ±12 | 15732.5 ±2654.17 | 0.97 ±0.04 | 3.411 | 1.831 | 0.041 | 3.664 | 4.312 | YES | explainable_catalog_mismatch_mixed_sources | also within 2-sigma of combined reported sigmas |
| 16 Cyg B b | 1.66 ±0.03 | 798.5 ±1 | 1.08 ±0.04 | 0.115 | 0.054 | 0.037 | 0.131 | 0.957 | no | consistent_within_uncertainty | sy_snum=3 (multi-star host) |
| 2MASS J19383260+4603591 b | 0.92 ±0.02 | 406 ±4 | 0.48 ±— | 0.308 | 0.068 | 0.000 | 0.136 | 0.630 | YES | explainable_catalog_mismatch_mixed_sources | sy_snum=2 (multi-star host) |
| BD+03 2562 b | 1.3 ±0.1 | 481.9 ±2.7 | 1.14 ±0.25 | 0.101 | 0.231 | 0.218 | 0.635 | 1.262 | no | consistent_within_uncertainty | — |
| BD+14 4559 b | 0.78 ±0.05 | 268.94 ±0.99 | 0.49 ±0.33 | 0.783 | 0.192 | 0.672 | 1.398 | 0.875 | no | consistent_within_uncertainty | — |
| BD+48 738 b | 1 ±— | 392.6 ±5.5 | 0.74 ±0.39 | 0.168 | 0.028 | 0.526 | 1.054 | 0.866 | no | consistent_within_uncertainty | a has no reported uncertainty |
| BD+48 740 b | 1.7 ±0.1 | 733 ±5 | 1.09 ±0.16 | 0.118 | 0.177 | 0.147 | 0.460 | 1.220 | no | consistent_within_uncertainty | — |
| BD-10 3166 b | 0.04 ±0 | 3.48777 ±0.00011 | 1.47 ±0.24 | 0.523 | 0.000 | 0.163 | 0.326 | 0.702 | no | unresolved | a reported with zero uncertainty (err1=0); orbit-implied mass 0.702 Msun vs st_mass 1.470 +/- 0.24 (3.2 sigma tension) |
| BD-13 2130 b | 1.66 ±0.12 | 714.3 ±5.3 | 2.12 ±1.47 | 0.438 | 0.217 | 0.690 | 1.448 | 1.196 | no | consistent_within_uncertainty | — |
| BD-14 3065 b | 0.0656 ±0.0026 | 4.28897 ±5.2e-06 | 1.41 ±0.05 | 0.440 | 0.119 | 0.035 | 0.248 | 2.047 | no | explainable_catalog_mismatch_binary_host | sy_snum=3; orbit-implied central mass 2.047 Msun exceeds st_mass 1.410 Msun by 12.5 sigma; st_mass is not the full central mass (circumbinary/multiple-host system) |
| BEBOP-3 b | 1.444 ±0.017 | 547 ±6.2 | 1.083 ±0.026 | 0.239 | 0.042 | 0.024 | 0.097 | 1.342 | no | explainable_catalog_mismatch_binary_host | sy_snum=2; orbit-implied central mass 1.342 Msun exceeds st_mass 1.083 Msun by 10.0 sigma; st_mass is not the full central mass (circumbinary/multiple-host system) |
| BEBOP-4 AB b | 3.634 ±0.011 | 1823.5 ±5.1 | 1.507 ±0.152 | 0.257 | 0.011 | 0.099 | 0.200 | 1.925 | no | explainable_catalog_mismatch_binary_host | sy_snum=2; orbit-implied central mass 1.925 Msun exceeds st_mass 1.507 Msun by 2.6 sigma; st_mass is not the full central mass (circumbinary/multiple-host system); planet designation names the AB component (circumbinary orbit around both stars) |
| CFBDSIR J145829+101343 b | 2.6 ±0.3 | 10037.5 ±2737.5 | 0.021 ±0.009 | 0.250 | 0.646 | 0.321 | 1.443 | 0.023 | no | consistent_within_uncertainty | — |
| HD 125595 b | 0.08 ±0 | 9.6737 ±0.0039 | 0.29 ±0.25 | 1.428 | 0.001 | 0.832 | 1.663 | 0.730 | YES | explainable_catalog_mismatch_mixed_sources | a reported with zero uncertainty (err1=0); also within 2-sigma of combined reported sigmas |
| HD 160691 c | 4.17 ±0.07 | 3947 ±23 | 1.13 ±0.02 | 0.453 | 0.052 | 0.018 | 0.109 | 0.621 | YES | explainable_catalog_mismatch_mixed_sources | — |
| HIP 41378 d | 1.17 ±0.14 | 278.362 ±0.0003 | 1.22 ±0.03 | 1.260 | 0.359 | 0.025 | 0.720 | 2.758 | YES | explainable_catalog_mismatch_mixed_sources | — |
| HIP 41378 e | 0.68 ±0.09 | 393 ±3 | 1.22 ±0.03 | 0.777 | 0.397 | 0.025 | 0.796 | 0.272 | YES | explainable_catalog_mismatch_mixed_sources | also within 2-sigma of combined reported sigmas |
| Kepler-1007 b | 0.048 ±— | 5.185 ±9.325e-06 | 0.73 ±0.032 | 0.248 | 0.000 | 0.044 | 0.088 | 0.549 | YES | explainable_catalog_mismatch_mixed_sources | a has no reported uncertainty |
| Kepler-32 b | 0.05 ±— | 5.90124 ±0.0001 | 0.58 ±0.05 | 0.180 | 0.000 | 0.086 | 0.171 | 0.479 | no | unresolved | a has no reported uncertainty; orbit-implied mass 0.479 Msun vs st_mass 0.580 +/- 0.05 (2.1 sigma tension); reported sigmas do not explain the mismatch: it is 1.05x the combined 2-sigma band (0.171); reconciling would require a ~0.0037 AU (7.3%) 1-sigma uncertainty on a, which is not reported |
| Kepler-32 c | 0.09 ±— | 8.7522 ±0.0003 | 0.58 ±0.05 | 1.187 | 0.000 | 0.086 | 0.172 | 1.270 | no | unresolved | a has no reported uncertainty; orbit-implied mass 1.270 Msun vs st_mass 0.580 +/- 0.05 (13.8 sigma tension); reported sigmas do not explain the mismatch: it is 6.89x the combined 2-sigma band (0.172); reconciling would require a ~0.0163 AU (18.1%) 1-sigma uncertainty on a, which is not reported |

## Reflink detail

- **11 UMi b**: st_mass=STASSUN_ET_AL__2017, a=STASSUN_ET_AL__2017, P=STASSUN_ET_AL__2017, M_pl=STASSUN_ET_AL__2017
- **HD 145675 c**: st_mass=BARDALEZ_GAGLIUFFI_ET_AL_2025, a=BARDALEZ_GAGLIUFFI_ET_AL_2025, P=FENG_ET_AL__2022, M_pl=BARDALEZ_GAGLIUFFI_ET_AL_2025
- **16 Cyg B b**: st_mass=STASSUN_ET_AL__2017, a=STASSUN_ET_AL__2017, P=STASSUN_ET_AL__2017, M_pl=STASSUN_ET_AL__2017
- **2MASS J19383260+4603591 b**: st_mass=ESMER_ET_AL__2022, a=BARAN_ET_AL__2015, P=ESMER_ET_AL__2022, M_pl=BARAN_ET_AL__2015
- **BD+03 2562 b**: st_mass=VILLAVER_ET_AL__2017, a=VILLAVER_ET_AL__2017, P=VILLAVER_ET_AL__2017, M_pl=VILLAVER_ET_AL__2017
- **BD+14 4559 b**: st_mass=STASSUN_ET_AL__2017, a=STASSUN_ET_AL__2017, P=STASSUN_ET_AL__2017, M_pl=STASSUN_ET_AL__2017
- **BD+48 738 b**: st_mass=GETTEL_ET_AL__2012, a=GETTEL_ET_AL__2012, P=GETTEL_ET_AL__2012, M_pl=GETTEL_ET_AL__2012
- **BD+48 740 b**: st_mass=ADAM_OACUTE_W_ET_AL__2018, a=ADAM_OACUTE_W_ET_AL__2018, P=ADAM_OACUTE_W_ET_AL__2018, M_pl=ADAM_OACUTE_W_ET_AL__2018
- **BD-10 3166 b**: st_mass=STASSUN_ET_AL__2017, a=STASSUN_ET_AL__2017, P=STASSUN_ET_AL__2017, M_pl=STASSUN_ET_AL__2017
- **BD-13 2130 b**: st_mass=STASSUN_ET_AL__2017, a=STASSUN_ET_AL__2017, P=STASSUN_ET_AL__2017, M_pl=STASSUN_ET_AL__2017
- **BD-14 3065 b**: st_mass=SUBJAK_ET_AL_2024, a=SUBJAK_ET_AL_2024, P=SUBJAK_ET_AL_2024, M_pl=SUBJAK_ET_AL_2024
- **BEBOP-3 b**: st_mass=BAYCROFT_ET_AL__2025, a=BAYCROFT_ET_AL__2025, P=BAYCROFT_ET_AL__2025, M_pl=BAYCROFT_ET_AL__2025
- **BEBOP-4 AB b**: st_mass=TRIAUD_ET_AL_2025, a=TRIAUD_ET_AL_2025, P=TRIAUD_ET_AL_2025, M_pl=TRIAUD_ET_AL_2025
- **CFBDSIR J145829+101343 b**: st_mass=LIU_ET_AL__2011, a=LIU_ET_AL__2011, P=LIU_ET_AL__2011, M_pl=LIU_ET_AL__2011
- **HD 125595 b**: st_mass=STASSUN_ET_AL__2017, a=STASSUN_ET_AL__2017, P=STASSUN_ET_AL__2017, M_pl=KIEFER_ET_AL__2021
- **HD 160691 c**: st_mass=BENEDICT_ET_AL__2022, a=MCCARTHY_ET_AL__2004, P=BENEDICT_ET_AL__2022, M_pl=BENEDICT_ET_AL__2022
- **HIP 41378 d**: st_mass=LUND_ET_AL_2019, a=LUND_ET_AL_2019, P=GROUFFAL_ET_AL_2026, M_pl=GROUFFAL_ET_AL_2026
- **HIP 41378 e**: st_mass=LUND_ET_AL_2019, a=LUND_ET_AL_2019, P=GROUFFAL_ET_AL_2026, M_pl=GROUFFAL_ET_AL_2026
- **Kepler-1007 b**: st_mass=MORTON_ET_AL__2016, a=Q1_Q17_DR25_KOI_TABLE, P=MORTON_ET_AL__2016, M_pl=CALCULATED_VALUE
- **Kepler-32 b**: st_mass=FABRYCKY_ET_AL__2012, a=FABRYCKY_ET_AL__2012, P=FABRYCKY_ET_AL__2012, M_pl=FABRYCKY_ET_AL__2012
- **Kepler-32 c**: st_mass=FABRYCKY_ET_AL__2012, a=FABRYCKY_ET_AL__2012, P=FABRYCKY_ET_AL__2012, M_pl=FABRYCKY_ET_AL__2012
